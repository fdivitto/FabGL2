// FabGL Emulator - the emulated board: process entry point, link with the frontend, interrupt matrix,
// GPIO matrix, clocks (APLL, DPORT clock gating of the I2S modules).

#include <stdio.h>
#include <mach-o/dyld.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/sysctl.h>

#include <mutex>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "emu_idf.h"

#include "emu_internal.h"


extern "C" void app_main(void);


///////////////////////////////////////////////////////////////////////////////////////////////////
// configuration

static EmuConfig s_config;


EmuConfig const & emu_config()
{
  return s_config;
}


static std::string envString(char const * name, char const * defValue = "")
{
  auto v = getenv(name);
  return v ? v : defValue;
}


static void loadConfig()
{
  std::string home = envString("HOME", "/tmp");
  s_config.exampleName = envString("FABGL_EMU_EXAMPLE");
  if (s_config.exampleName.empty()) {
    // executable name
    char path[1024];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) == 0) {
      char const * n = strrchr(path, '/');
      s_config.exampleName = n ? n + 1 : path;
    } else
      s_config.exampleName = "example";
  }
  std::string base = home + "/Library/Application Support/FabGLEmulator";
  s_config.dataFolder  = envString("FABGL_EMU_DATA", (base + "/" + s_config.exampleName).c_str());
  s_config.sharedFolder = getenv("FABGL_EMU_DATA") ? s_config.dataFolder : base;   // tests with their own data stay isolated
  s_config.sdFolder    = envString("FABGL_EMU_SD", (home + "/Documents/FabGLEmulator/SD").c_str());
  s_config.serialMode  = envString("FABGL_EMU_SERIAL", "shell");
  s_config.screenshot  = envString("FABGL_EMU_SCREENSHOT");
  s_config.exitAfterMS = atoi(envString("FABGL_EMU_EXIT_AFTER", "0").c_str());
  s_config.keys        = envString("FABGL_EMU_KEYS");
  std::string cmd = "mkdir -p '" + s_config.dataFolder + "' '" + s_config.sdFolder + "'";
  system(cmd.c_str());
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// link with the frontend

static emulink::Shared * s_link = nullptr;


emulink::Shared * emu_link()
{
  return s_link;
}


void emu_setStatus(uint32_t bits, bool value)
{
  if (value)
    s_link->status.fetch_or(bits);
  else
    s_link->status.fetch_and(~bits);
}


static bool s_linked = false;   // shared memory of the frontend

static void initLink()
{
  auto shmName = getenv("FABGL_EMU_SHM");
  if (shmName) {
    int fd = shm_open(shmName, O_RDWR, 0600);
    if (fd >= 0) {
      void * p = mmap(nullptr, emulink::sharedSize(), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
      close(fd);
      if (p != MAP_FAILED) {
        s_link   = (emulink::Shared *) p;
        s_linked = true;
      }
    }
    if (!s_link)
      fprintf(stderr, "FabGL Emulator: unable to open the shared memory \"%s\", running headless\n", shmName);
  }
  if (!s_link) {
    // headless: private memory, nobody reads it
    void * p = mmap(nullptr, emulink::sharedSize(), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    s_link = (emulink::Shared *) p;
    s_link->magic       = emulink::MAGIC;
    s_link->version     = emulink::VERSION;
    s_link->structSize  = sizeof(emulink::Shared);
    s_link->frameLatest = 0xffffffff;
    s_link->frameReading = 3;
  }
}


// input events from the frontend
static void inputPumpThread()
{
  pthread_setname_np("emu input");
  auto link = s_link;
  int heartbeatCount = 0;
  while (true) {
    uint32_t r = link->inputRead.load();
    while (r != link->inputWrite.load()) {
      emulink::InputEvent ev = link->input[r & (emulink::INPUT_RING_SIZE - 1)];
      ++r;
      link->inputRead.store(r);
      emu_ps2Input(ev);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    if (++heartbeatCount == 50) {
      heartbeatCount = 0;
      link->heartbeat.fetch_add(1);
      // started by the frontend and the frontend is gone: end the board
      if (s_linked && getppid() == 1)
        _exit(0);
    }
  }
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// interrupt matrix

struct emu_intr_handle {
  int            source;
  intr_handler_t handler;
  void *         arg;
  int            core;
  bool           enabled;
};

static std::mutex                        s_intrMutex;
static std::vector<emu_intr_handle *>    s_intrHandlers;


extern "C" esp_err_t esp_intr_alloc(int source, int flags, intr_handler_t handler, void * arg, intr_handle_t * ret_handle)
{
  auto h = new emu_intr_handle { source, handler, arg, (int) xPortGetCoreID(), !(flags & ESP_INTR_FLAG_INTRDISABLED) };
  {
    std::lock_guard<std::mutex> lock(s_intrMutex);
    s_intrHandlers.push_back(h);
  }
  if (ret_handle)
    *ret_handle = h;
  return ESP_OK;
}


extern "C" esp_err_t esp_intr_free(intr_handle_t handle)
{
  if (handle) {
    // the handler may be running: freeing happens under the critical lock, which the ISRs hold while running
    emu_enterCritical();
    {
      std::lock_guard<std::mutex> lock(s_intrMutex);
      for (auto it = s_intrHandlers.begin(); it != s_intrHandlers.end(); ++it)
        if (*it == handle) {
          s_intrHandlers.erase(it);
          break;
        }
    }
    emu_exitCritical();
    delete handle;
  }
  return ESP_OK;
}


extern "C" esp_err_t esp_intr_enable(intr_handle_t handle)
{
  if (handle)
    handle->enabled = true;
  return ESP_OK;
}


extern "C" esp_err_t esp_intr_disable(intr_handle_t handle)
{
  if (handle)
    handle->enabled = false;
  return ESP_OK;
}


void emu_raiseInterrupt(int source)
{
  emu_intr_handle handlers[4];
  int count = 0;
  {
    std::lock_guard<std::mutex> lock(s_intrMutex);
    for (auto h : s_intrHandlers)
      if (h->source == source && h->enabled && count < 4)
        handlers[count++] = *h;
  }
  for (int i = 0; i < count; ++i) {
    // the handler may have been freed in the meantime: check again under the critical lock
    emu_enterCritical();
    bool stillThere = false;
    {
      std::lock_guard<std::mutex> lock(s_intrMutex);
      for (auto h : s_intrHandlers)
        if (h->handler == handlers[i].handler && h->arg == handlers[i].arg && h->enabled)
          stillThere = true;
    }
    if (stillThere)
      emu_runISR(handlers[i].handler, handlers[i].arg, handlers[i].core);
    emu_exitCritical();
  }
}


extern "C" esp_err_t esp_ipc_call_blocking(uint32_t cpu_id, esp_ipc_func_t func, void * arg)
{
  // runs on the calling thread, "as" the requested core (esp_intr_alloc() records it)
  int prev = xPortGetCoreID();
  emu_setThreadCore(cpu_id);
  func(arg);
  emu_setThreadCore(prev);
  return ESP_OK;
}


extern "C" esp_err_t esp_ipc_call(uint32_t cpu_id, esp_ipc_func_t func, void * arg)
{
  return esp_ipc_call_blocking(cpu_id, func, arg);
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// GPIO matrix and levels

static std::atomic<int> s_gpioOutSignal[GPIO_NUM_MAX];
static std::atomic<int> s_gpioLevel[GPIO_NUM_MAX];
static std::atomic<int> s_gpioMatrixVersion { 0 };

uint32_t emu_gpio_pin_mux_reg[40];


static struct GPIOInit {
  GPIOInit() {
    for (int i = 0; i < GPIO_NUM_MAX; ++i) {
      s_gpioOutSignal[i] = -1;
      s_gpioLevel[i]     = 1;
    }
  }
} s_gpioInit;


int emu_gpioOutSignal(int gpio)
{
  return gpio >= 0 && gpio < GPIO_NUM_MAX ? s_gpioOutSignal[gpio].load() : -1;
}


int emu_gpioMatrixVersion()
{
  return s_gpioMatrixVersion;
}


extern "C" void esp_rom_gpio_connect_out_signal(uint32_t gpio_num, uint32_t signal_idx, bool out_inv, bool oen_inv)
{
  if (gpio_num < GPIO_NUM_MAX) {
    s_gpioOutSignal[gpio_num] = signal_idx;
    ++s_gpioMatrixVersion;
  }
}


extern "C" void esp_rom_gpio_connect_in_signal(uint32_t gpio_num, uint32_t signal_idx, bool inv) { }
extern "C" void esp_rom_gpio_pad_select_gpio(uint32_t iopad_num)
{
  if (iopad_num < GPIO_NUM_MAX) {
    s_gpioOutSignal[iopad_num] = -1;
    ++s_gpioMatrixVersion;
  }
}
extern "C" void esp_rom_gpio_pad_pullup_only(uint32_t iopad_num) { }
extern "C" void esp_rom_gpio_pad_set_drv(uint32_t iopad_num, uint32_t drv) { }

extern "C" esp_err_t gpio_config(const gpio_config_t * cfg)                          { return ESP_OK; }
extern "C" esp_err_t gpio_reset_pin(gpio_num_t gpio_num)                              { esp_rom_gpio_pad_select_gpio(gpio_num); return ESP_OK; }
extern "C" esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode)        { return ESP_OK; }
extern "C" esp_err_t gpio_set_pull_mode(gpio_num_t gpio_num, gpio_pull_mode_t pull)   { return ESP_OK; }
extern "C" esp_err_t gpio_pullup_en(gpio_num_t gpio_num)                              { return ESP_OK; }
extern "C" esp_err_t gpio_pullup_dis(gpio_num_t gpio_num)                             { return ESP_OK; }
extern "C" esp_err_t gpio_pulldown_en(gpio_num_t gpio_num)                            { return ESP_OK; }
extern "C" esp_err_t gpio_pulldown_dis(gpio_num_t gpio_num)                           { return ESP_OK; }
extern "C" esp_err_t gpio_set_intr_type(gpio_num_t gpio_num, gpio_int_type_t t)       { return ESP_OK; }
extern "C" esp_err_t gpio_install_isr_service(int intr_alloc_flags)                   { return ESP_OK; }
extern "C" esp_err_t gpio_isr_handler_add(gpio_num_t gpio_num, gpio_isr_t h, void * a) { return ESP_OK; }
extern "C" esp_err_t gpio_isr_handler_remove(gpio_num_t gpio_num)                     { return ESP_OK; }
extern "C" esp_err_t gpio_intr_enable(gpio_num_t gpio_num)                            { return ESP_OK; }
extern "C" esp_err_t gpio_intr_disable(gpio_num_t gpio_num)                           { return ESP_OK; }


extern "C" esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level)
{
  if (gpio_num >= 0 && gpio_num < GPIO_NUM_MAX)
    s_gpioLevel[gpio_num] = level ? 1 : 0;
  return ESP_OK;
}


extern "C" int gpio_get_level(gpio_num_t gpio_num)
{
  return gpio_num >= 0 && gpio_num < GPIO_NUM_MAX ? s_gpioLevel[gpio_num].load() : 0;
}


// RTC GPIO: the PS/2 ports use them through the ULP, which is not emulated
extern "C" bool      rtc_gpio_is_valid_gpio(gpio_num_t gpio_num)                      { return gpio_num == 0 || gpio_num == 2 || gpio_num == 4 || (gpio_num >= 12 && gpio_num <= 15) || (gpio_num >= 25 && gpio_num <= 27) || gpio_num >= 32; }
extern "C" int       rtc_io_number_get(gpio_num_t gpio_num)                           { return 0; }
extern "C" esp_err_t rtc_gpio_init(gpio_num_t gpio_num)                               { return ESP_OK; }
extern "C" esp_err_t rtc_gpio_deinit(gpio_num_t gpio_num)                             { return ESP_OK; }
extern "C" esp_err_t rtc_gpio_set_direction(gpio_num_t gpio_num, rtc_gpio_mode_t m)   { return ESP_OK; }
extern "C" esp_err_t rtc_gpio_set_level(gpio_num_t gpio_num, uint32_t level)          { return gpio_set_level(gpio_num, level); }
extern "C" uint32_t  rtc_gpio_get_level(gpio_num_t gpio_num)                          { return gpio_get_level(gpio_num); }
extern "C" esp_err_t rtc_gpio_pullup_en(gpio_num_t gpio_num)                          { return ESP_OK; }
extern "C" esp_err_t rtc_gpio_pullup_dis(gpio_num_t gpio_num)                         { return ESP_OK; }
extern "C" esp_err_t rtc_gpio_pulldown_en(gpio_num_t gpio_num)                        { return ESP_OK; }
extern "C" esp_err_t rtc_gpio_pulldown_dis(gpio_num_t gpio_num)                       { return ESP_OK; }

const rtc_io_desc_t rtc_io_desc[18] = { };
const int           rtc_io_num_map[GPIO_NUM_MAX] = { };


///////////////////////////////////////////////////////////////////////////////////////////////////
// clocks

static std::atomic<bool>   s_apllEnabled { false };
static std::atomic<double> s_apllFreq    { 0 };


extern "C" void rtc_clk_apll_enable(bool enable)
{
  s_apllEnabled = enable;
}


extern "C" void rtc_clk_apll_coeff_set(uint32_t o_div, uint32_t sdm0, uint32_t sdm1, uint32_t sdm2)
{
  // ESP32: f = XTAL * (4 + sdm2 + sdm1 / 256 + sdm0 / 65536) / (2 * (o_div + 2))
  s_apllFreq = 40000000.0 * (4.0 + sdm2 + sdm1 / 256.0 + sdm0 / 65536.0) / (2.0 * (o_div + 2));
}


extern "C" uint32_t rtc_clk_apll_coeff_calc(uint32_t freq, uint32_t * o_div, uint32_t * sdm0, uint32_t * sdm1, uint32_t * sdm2)
{
  return 0;
}


double emu_apllFrequency()
{
  return s_apllEnabled ? s_apllFreq.load() : 0.0;
}


static std::atomic<uint32_t> s_dportClkEn  { 0 };
static std::atomic<uint32_t> s_dportRstEn  { 0 };
static std::atomic<int>      s_i2sGeneration[2];


static bool i2sEnabledFrom(uint32_t clk, uint32_t rst, int i2s)
{
  uint32_t mask = i2s == 0 ? DPORT_I2S0_CLK_EN : DPORT_I2S1_CLK_EN;
  return (clk & mask) && !(rst & mask);
}


bool emu_i2sModuleEnabled(int i2s)
{
  return i2sEnabledFrom(s_dportClkEn, s_dportRstEn, i2s);
}


int emu_i2sModuleGeneration(int i2s)
{
  return s_i2sGeneration[i2s & 1];
}


static void dportChanged(uint32_t oldClk, uint32_t oldRst)
{
  for (int i = 0; i < 2; ++i) {
    bool was = i2sEnabledFrom(oldClk, oldRst, i);
    bool now = emu_i2sModuleEnabled(i);
    uint32_t mask = i == 0 ? DPORT_I2S0_RST : DPORT_I2S1_RST;
    bool resetPulse = (s_dportRstEn & mask) && !(oldRst & mask);
    if ((was && !now) || resetPulse) {
      ++s_i2sGeneration[i];
      emu_i2sModuleChanged(i);
    }
  }
}


extern "C" void emu_dportSet(uint32_t reg, uint32_t mask)
{
  uint32_t oldClk = s_dportClkEn, oldRst = s_dportRstEn;
  if (reg == DPORT_PERIP_CLK_EN_REG)
    s_dportClkEn |= mask;
  else if (reg == DPORT_PERIP_RST_EN_REG)
    s_dportRstEn |= mask;
  dportChanged(oldClk, oldRst);
}


extern "C" void emu_dportClear(uint32_t reg, uint32_t mask)
{
  uint32_t oldClk = s_dportClkEn, oldRst = s_dportRstEn;
  if (reg == DPORT_PERIP_CLK_EN_REG)
    s_dportClkEn &= ~mask;
  else if (reg == DPORT_PERIP_RST_EN_REG)
    s_dportRstEn &= ~mask;
  dportChanged(oldClk, oldRst);
}


extern "C" void periph_module_enable(periph_module_t periph)
{
  if (periph == PERIPH_I2S0_MODULE || periph == PERIPH_I2S1_MODULE) {
    uint32_t m = periph == PERIPH_I2S0_MODULE ? DPORT_I2S0_CLK_EN : DPORT_I2S1_CLK_EN;
    emu_dportSet(DPORT_PERIP_CLK_EN_REG, m);
    emu_dportClear(DPORT_PERIP_RST_EN_REG, m);
  }
}


extern "C" void periph_module_disable(periph_module_t periph)
{
  if (periph == PERIPH_I2S0_MODULE || periph == PERIPH_I2S1_MODULE) {
    uint32_t m = periph == PERIPH_I2S0_MODULE ? DPORT_I2S0_CLK_EN : DPORT_I2S1_CLK_EN;
    emu_dportClear(DPORT_PERIP_CLK_EN_REG, m);
    emu_dportSet(DPORT_PERIP_RST_EN_REG, m);
  }
}


extern "C" void periph_module_reset(periph_module_t periph)
{
}


i2s_dev_t I2S0;
i2s_dev_t I2S1;


///////////////////////////////////////////////////////////////////////////////////////////////////
// restart

extern "C" void esp_restart(void)
{
  fflush(stdout);
  fflush(stderr);
  // exit code 3: the frontend starts the example again
  _exit(3);
}


extern "C" esp_reset_reason_t esp_reset_reason(void)
{
  return getenv("FABGL_EMU_RESTARTED") ? ESP_RST_SW : ESP_RST_POWERON;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// entry point

static bool debuggerAttached()
{
  int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid() };
  struct kinfo_proc info = { };
  size_t size = sizeof(info);
  sysctl(mib, 4, &info, &size, nullptr, 0);
  return (info.kp_proc.p_flag & P_TRACED) != 0;
}


static void mainTask(void *)
{
  app_main();
  // like ESP-IDF: returning from app_main() deletes the main task, the other tasks keep running
  vTaskDelete(nullptr);
}


static void testTimerThread()
{
  pthread_setname_np("emu test timer");
  if (!s_config.keys.empty()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    emu_ps2TypeKeys(s_config.keys.c_str());
  }
  if (s_config.exitAfterMS > 0) {
    std::this_thread::sleep_until(std::chrono::steady_clock::now() + std::chrono::milliseconds(s_config.exitAfterMS));
    if (!s_config.screenshot.empty())
      emu_writeScreenshot(s_config.screenshot.c_str());
    fflush(stdout);
    _exit(0);
  }
}


int main(int argc, char * argv[])
{
  // stdout/stderr are the UART0 console: unbuffered like the ESP32 console
  setvbuf(stdout, nullptr, _IONBF, 0);
  setvbuf(stderr, nullptr, _IONBF, 0);
  signal(SIGPIPE, SIG_IGN);

  loadConfig();
  initLink();

  if (getenv("FABGL_EMU_WAIT_DEBUGGER")) {
    fprintf(stderr, "FabGL Emulator: waiting for a debugger (pid %d)...\n", getpid());
    while (!debuggerAttached())
      usleep(100000);
  }

  emu_i2sInit();
  emu_ps2Init();

  std::thread(inputPumpThread).detach();
  if (s_config.exitAfterMS > 0 || !s_config.keys.empty())
    std::thread(testTimerThread).detach();

  // main task: core 1, like the examples (CONFIG_ESP_MAIN_TASK_AFFINITY_CPU1)
  xTaskCreatePinnedToCore(mainTask, "main", CONFIG_ESP_MAIN_TASK_STACK_SIZE, nullptr, 1, nullptr, 1);

  while (true)
    pause();
}
