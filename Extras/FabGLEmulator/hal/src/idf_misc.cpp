// FabGL Emulator - miscellaneous ESP-IDF services: log, system, chip info, esp_timer, heap_caps,
// watchdog, and the drivers of peripherals that are not emulated (SPI, I2C, ADC, sigma-delta, ULP).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <malloc/malloc.h>
#include <mach/mach_time.h>

#include <mutex>
#include <condition_variable>
#include <vector>
#include <thread>
#include <chrono>
#include <algorithm>
#include <random>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "emu_idf.h"

#include "emu_internal.h"


using Clock = std::chrono::steady_clock;
static Clock::time_point const s_bootTime = Clock::now();


///////////////////////////////////////////////////////////////////////////////////////////////////
// log

static esp_log_level_t s_logLevel = ESP_LOG_INFO;


extern "C" void esp_log_write(esp_log_level_t level, const char * tag, const char * format, ...)
{
  if (level > s_logLevel)
    return;
  va_list args;
  va_start(args, format);
  vfprintf(stdout, format, args);
  va_end(args);
}


extern "C" esp_log_level_t esp_log_level_get(const char * tag)
{
  return (esp_log_level_t) s_logLevel;
}


extern "C" void esp_log_level_set(const char * tag, esp_log_level_t level)
{
  if (tag && strcmp(tag, "*") == 0)
    s_logLevel = level;
}


extern "C" uint32_t esp_log_timestamp(void)
{
  return (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - s_bootTime).count();
}


extern "C" const char * esp_err_to_name(esp_err_t code)
{
  switch (code) {
    case ESP_OK:                 return "ESP_OK";
    case ESP_FAIL:               return "ESP_FAIL";
    case ESP_ERR_NO_MEM:         return "ESP_ERR_NO_MEM";
    case ESP_ERR_INVALID_ARG:    return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE:  return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_INVALID_SIZE:   return "ESP_ERR_INVALID_SIZE";
    case ESP_ERR_NOT_FOUND:      return "ESP_ERR_NOT_FOUND";
    case ESP_ERR_NOT_SUPPORTED:  return "ESP_ERR_NOT_SUPPORTED";
    case ESP_ERR_TIMEOUT:        return "ESP_ERR_TIMEOUT";
    case ESP_ERR_NVS_NOT_FOUND:  return "ESP_ERR_NVS_NOT_FOUND";
    default:                     return "ERROR";
  }
}


extern "C" int esp_rom_printf(const char * fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  int r = vfprintf(stdout, fmt, args);
  va_end(args);
  return r;
}


extern "C" void esp_rom_delay_us(uint32_t us)
{
  // busy wait like the ROM function (short delays)
  auto end = Clock::now() + std::chrono::microseconds(us);
  if (us > 2000)
    std::this_thread::sleep_for(std::chrono::microseconds(us));
  else
    while (Clock::now() < end)
      ;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// system

extern "C" esp_err_t esp_register_shutdown_handler(shutdown_handler_t handle)
{
  return ESP_OK;
}


extern "C" uint32_t esp_random(void)
{
  static std::mutex mutex;
  static std::mt19937 gen { std::random_device{}() };
  std::lock_guard<std::mutex> lock(mutex);
  return gen();
}


extern "C" void esp_fill_random(void * buf, size_t len)
{
  auto p = (uint8_t *) buf;
  for (size_t i = 0; i < len; ++i)
    p[i] = esp_random();
}


extern "C" const char * esp_get_idf_version(void)
{
  return "v6.1.1 (FabGL Emulator)";
}


extern "C" void esp_chip_info(esp_chip_info_t * out_info)
{
  memset(out_info, 0, sizeof(esp_chip_info_t));
  out_info->model         = CHIP_ESP32;
  out_info->features      = CHIP_FEATURE_WIFI_BGN | CHIP_FEATURE_BLE | CHIP_FEATURE_BT | CHIP_FEATURE_EMB_FLASH;
  out_info->revision      = 300;  // MXX format (v3.0): no PSRAM cache bug workarounds
  out_info->full_revision = 300;
  out_info->cores         = 2;
}


extern "C" uint32_t esp_efuse_get_pkg_ver(void)
{
  return 5;   // ESP32-PICO-D4, the chip of the TTGO VGA32 board
}


extern "C" esp_err_t esp_efuse_mac_get_default(uint8_t * mac)
{
  static uint8_t const m[6] = { 0x24, 0x0A, 0xC4, 0xFA, 0xB6, 0x10 };
  memcpy(mac, m, 6);
  return ESP_OK;
}


extern "C" esp_err_t esp_read_mac(uint8_t * mac, int type)
{
  esp_efuse_mac_get_default(mac);
  mac[5] += type;
  return ESP_OK;
}


extern "C" int esp_clk_cpu_freq(void)  { return 240000000; }
extern "C" int esp_clk_apb_freq(void)  { return 80000000; }
extern "C" int esp_clk_xtal_freq(void) { return 40000000; }


extern "C" uint32_t emu_getCycleCount(void)
{
  static mach_timebase_info_data_t tb = { 0, 0 };
  if (tb.denom == 0)
    mach_timebase_info(&tb);
  uint64_t ns = mach_absolute_time() * tb.numer / tb.denom;
  return (uint32_t) (ns * 240 / 1000);
}


extern "C" bool spi_flash_cache_enabled(void)
{
  return true;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// newlib extensions

static char * itoaGeneric(unsigned long long value, bool negative, char * str, int base)
{
  char tmp[72];
  int i = 0;
  if (base < 2 || base > 36) {
    str[0] = 0;
    return str;
  }
  do {
    int d = value % base;
    tmp[i++] = d < 10 ? '0' + d : 'a' + d - 10;
    value /= base;
  } while (value);
  int j = 0;
  if (negative)
    str[j++] = '-';
  while (i)
    str[j++] = tmp[--i];
  str[j] = 0;
  return str;
}


extern "C" char * itoa(int value, char * str, int base)
{
  if (base == 10 && value < 0)
    return itoaGeneric((unsigned long long) -(long long) value, true, str, base);
  return itoaGeneric((unsigned) value, false, str, base);
}


extern "C" char * utoa(unsigned value, char * str, int base)
{
  return itoaGeneric(value, false, str, base);
}


extern "C" char * ltoa(long value, char * str, int base)
{
  if (base == 10 && value < 0)
    return itoaGeneric((unsigned long long) -(long long) value, true, str, base);
  return itoaGeneric((unsigned long) value, false, str, base);
}


extern "C" char * ultoa(unsigned long value, char * str, int base)
{
  return itoaGeneric(value, false, str, base);
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// esp_timer (callbacks run in the "esp_timer" thread)

struct esp_timer {
  esp_timer_cb_t    callback;
  void *            arg;
  std::string       name;
  bool              active   = false;
  bool              periodic = false;
  uint64_t          period   = 0;   // us
  Clock::time_point expiry;
};

static std::mutex                s_etMutex;
static std::condition_variable   s_etCV;
static std::vector<esp_timer *>  s_etTimers;
static esp_timer *               s_etRunning = nullptr;
static bool                      s_etStarted = false;


static void esp_timer_task(void *)
{
  std::unique_lock<std::mutex> lock(s_etMutex);
  while (true) {
    auto now = Clock::now();
    esp_timer * due = nullptr;
    auto next = Clock::time_point::max();
    for (auto t : s_etTimers)
      if (t->active) {
        if (t->expiry <= now && (!due || t->expiry < due->expiry))
          due = t;
        next = std::min(next, t->expiry);
      }
    if (due) {
      if (due->periodic) {
        due->expiry += std::chrono::microseconds(std::max<uint64_t>(due->period, 50));
        if (due->expiry < now - std::chrono::milliseconds(100))
          due->expiry = now;
      } else
        due->active = false;
      s_etRunning = due;
      lock.unlock();
      due->callback(due->arg);
      lock.lock();
      s_etRunning = nullptr;
      s_etCV.notify_all();
      continue;
    }
    if (next == Clock::time_point::max())
      s_etCV.wait(lock);
    else
      s_etCV.wait_until(lock, next);
  }
}


extern "C" int64_t esp_timer_get_time(void)
{
  return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - s_bootTime).count();
}


extern "C" esp_err_t esp_timer_init(void)
{
  return ESP_OK;
}


extern "C" esp_err_t esp_timer_create(const esp_timer_create_args_t * args, esp_timer_handle_t * out_handle)
{
  auto t = new esp_timer;
  t->callback = args->callback;
  t->arg      = args->arg;
  t->name     = args->name ? args->name : "";
  std::lock_guard<std::mutex> lock(s_etMutex);
  if (!s_etStarted) {
    s_etStarted = true;
    xTaskCreatePinnedToCore(esp_timer_task, "esp_timer", 8192, nullptr, 22, nullptr, 0);
  }
  s_etTimers.push_back(t);
  *out_handle = t;
  return ESP_OK;
}


static esp_err_t timerStart(esp_timer_handle_t t, uint64_t us, bool periodic)
{
  std::lock_guard<std::mutex> lock(s_etMutex);
  t->active   = true;
  t->periodic = periodic;
  t->period   = us;
  t->expiry   = Clock::now() + std::chrono::microseconds(us);
  s_etCV.notify_all();
  return ESP_OK;
}


extern "C" esp_err_t esp_timer_start_once(esp_timer_handle_t timer, uint64_t timeout_us)  { return timerStart(timer, timeout_us, false); }
extern "C" esp_err_t esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t period)  { return timerStart(timer, period, true); }
extern "C" esp_err_t esp_timer_restart(esp_timer_handle_t timer, uint64_t timeout_us)     { return timerStart(timer, timeout_us, timer->periodic); }


extern "C" esp_err_t esp_timer_stop(esp_timer_handle_t timer)
{
  std::lock_guard<std::mutex> lock(s_etMutex);
  bool was = timer->active;
  timer->active = false;
  return was ? ESP_OK : ESP_ERR_INVALID_STATE;
}


extern "C" esp_err_t esp_timer_delete(esp_timer_handle_t timer)
{
  std::unique_lock<std::mutex> lock(s_etMutex);
  timer->active = false;
  if (s_etRunning == timer)
    s_etCV.wait_for(lock, std::chrono::milliseconds(500), [&] { return s_etRunning != timer; });
  s_etTimers.erase(std::remove(s_etTimers.begin(), s_etTimers.end(), timer), s_etTimers.end());
  return ESP_OK;
}


extern "C" bool esp_timer_is_active(esp_timer_handle_t timer)
{
  std::lock_guard<std::mutex> lock(s_etMutex);
  return timer->active;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// heap (every capability comes from the host heap; the reported free sizes are large enough to never limit
// the examples)

static constexpr size_t EMU_INTERNAL_FREE = 4 * 1024 * 1024;
static constexpr size_t EMU_PSRAM_SIZE    = 4 * 1024 * 1024;


extern "C" void * heap_caps_malloc(size_t size, uint32_t caps)
{
  return malloc(size ? size : 1);
}


extern "C" void * heap_caps_calloc(size_t n, size_t size, uint32_t caps)
{
  return calloc(n ? n : 1, size ? size : 1);
}


extern "C" void * heap_caps_realloc(void * ptr, size_t size, uint32_t caps)
{
  return realloc(ptr, size);
}


extern "C" void * heap_caps_aligned_alloc(size_t alignment, size_t size, uint32_t caps)
{
  void * p = nullptr;
  if (posix_memalign(&p, std::max<size_t>(alignment, sizeof(void *)), size ? size : 1) != 0)
    return nullptr;
  return p;
}


extern "C" void * heap_caps_malloc_prefer(size_t size, size_t num, ...)
{
  return malloc(size ? size : 1);
}


extern "C" void heap_caps_free(void * ptr)          { free(ptr); }
extern "C" void heap_caps_aligned_free(void * ptr)  { free(ptr); }


extern "C" size_t heap_caps_get_free_size(uint32_t caps)
{
  return caps & MALLOC_CAP_SPIRAM ? EMU_PSRAM_SIZE : EMU_INTERNAL_FREE;
}


extern "C" size_t heap_caps_get_total_size(uint32_t caps)           { return heap_caps_get_free_size(caps) + 65536; }
extern "C" size_t heap_caps_get_largest_free_block(uint32_t caps)   { return heap_caps_get_free_size(caps); }
extern "C" void   heap_caps_malloc_extmem_enable(size_t limit)       { }
extern "C" size_t heap_caps_get_minimum_free_size(uint32_t caps)    { return heap_caps_get_free_size(caps); }
extern "C" void   heap_caps_dump_all(void)                          { }
extern "C" bool   heap_caps_check_integrity_all(bool print_errors)  { return true; }
extern "C" uint32_t esp_get_free_heap_size(void)                    { return EMU_INTERNAL_FREE; }
extern "C" uint32_t esp_get_minimum_free_heap_size(void)            { return EMU_INTERNAL_FREE; }

extern "C" bool   esp_psram_is_initialized(void)                    { return true; }
extern "C" size_t esp_psram_get_size(void)                          { return EMU_PSRAM_SIZE; }
alignas(4096) uint8_t emu_psram[4 * 1024 * 1024];

extern "C" bool   esp_ptr_external_ram(const void * p)              { return (uintptr_t) p >= SOC_EXTRAM_DATA_LOW && (uintptr_t) p < SOC_EXTRAM_DATA_HIGH; }
extern "C" bool   esp_ptr_internal(const void * p)                  { return !esp_ptr_external_ram(p); }
extern "C" bool   esp_ptr_dma_capable(const void * p)               { return true; }
extern "C" bool   esp_ptr_in_dram(const void * p)                   { return true; }


///////////////////////////////////////////////////////////////////////////////////////////////////
// task watchdog (not emulated)

extern "C" esp_err_t esp_task_wdt_init(const esp_task_wdt_config_t * config)         { return ESP_OK; }
extern "C" esp_err_t esp_task_wdt_reconfigure(const esp_task_wdt_config_t * config)  { return ESP_OK; }
extern "C" esp_err_t esp_task_wdt_add(void * task_handle)                            { return ESP_OK; }
extern "C" esp_err_t esp_task_wdt_delete(void * task_handle)                         { return ESP_OK; }
extern "C" esp_err_t esp_task_wdt_reset(void)                                        { return ESP_OK; }


///////////////////////////////////////////////////////////////////////////////////////////////////
// DAC (the DMA output is decoded by the I2S0 device in i2s.cpp, that plays also the oneshot output), ADC, sigma-delta, ULP

extern "C" void dac_ll_pad_set_data_source(dac_channel_t chan, dac_data_source_t source) { }
extern "C" void dac_ll_dma_clk_inv(bool inv) { }
extern "C" void dac_ll_pad_power_on(dac_channel_t chan) { }
extern "C" void dac_ll_pad_power_down(dac_channel_t chan) { }
extern "C" void dac_ll_sync_by_adc(bool enable) { }
extern "C" void dac_ll_update_output_value(dac_channel_t chan, uint8_t value) { }

extern "C" esp_err_t dac_oneshot_new_channel(const dac_oneshot_config_t * cfg, dac_oneshot_handle_t * ret_handle)  { *ret_handle = (dac_oneshot_handle_t) (uintptr_t) (cfg->chan_id + 1); return ESP_OK; }
extern "C" esp_err_t dac_oneshot_del_channel(dac_oneshot_handle_t handle)                                        { return ESP_OK; }

extern "C" esp_err_t dac_oneshot_output_voltage(dac_oneshot_handle_t handle, uint8_t digi_value)
{
  if (handle == (dac_oneshot_handle_t) (uintptr_t) (DAC_CHAN_0 + 1))  // GPIO 25 = speaker
    emu_dacWrite(digi_value);
  return ESP_OK;
}

extern "C" esp_err_t adc_oneshot_io_to_channel(int io_num, adc_unit_t * unit_id, adc_channel_t * channel)
{
  static int8_t const map[8] = { 36, 37, 38, 39, 32, 33, 34, 35 };
  for (int i = 0; i < 8; ++i)
    if (map[i] == io_num) {
      *unit_id = ADC_UNIT_1;
      *channel = (adc_channel_t) i;
      return ESP_OK;
    }
  return ESP_ERR_INVALID_ARG;
}

extern "C" esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t * cfg, adc_oneshot_unit_handle_t * ret_unit)  { *ret_unit = (adc_oneshot_unit_handle_t) 1; return ESP_OK; }
extern "C" esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t h, adc_channel_t c, const adc_oneshot_chan_cfg_t * cfg) { return ESP_OK; }
extern "C" esp_err_t adc_oneshot_read(adc_oneshot_unit_handle_t h, adc_channel_t chan, int * out_raw)   { *out_raw = 2048; return ESP_OK; }
extern "C" esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t h)                                  { return ESP_OK; }

extern "C" esp_err_t sdm_new_channel(const sdm_config_t * config, sdm_channel_handle_t * ret_chan)  { *ret_chan = (sdm_channel_handle_t) 1; return ESP_OK; }
extern "C" esp_err_t sdm_del_channel(sdm_channel_handle_t chan)                                    { return ESP_OK; }
extern "C" esp_err_t sdm_channel_enable(sdm_channel_handle_t chan)                                 { return ESP_OK; }
extern "C" esp_err_t sdm_channel_disable(sdm_channel_handle_t chan)                                { return ESP_OK; }
extern "C" esp_err_t sdm_channel_set_pulse_density(sdm_channel_handle_t chan, int8_t density)      { return ESP_OK; }

extern "C" esp_err_t ulp_process_macros_and_load(uint32_t load_addr, const ulp_insn_t * program, size_t * psize) { return ESP_OK; }
extern "C" esp_err_t ulp_run(uint32_t entry_point)                                    { return ESP_OK; }
extern "C" esp_err_t ulp_isr_register(intr_handler_t fn, void * arg)                  { return ESP_OK; }
extern "C" esp_err_t ulp_isr_deregister(intr_handler_t fn, void * arg)                { return ESP_OK; }
extern "C" esp_err_t ulp_set_wakeup_period(size_t period_index, uint32_t period_us)   { return ESP_OK; }


///////////////////////////////////////////////////////////////////////////////////////////////////
// SPI and I2C: no device is connected (MCP23S17, DS3231, touch screens are not found)

extern "C" esp_err_t spi_bus_initialize(spi_host_device_t host_id, const spi_bus_config_t * bus_config, spi_dma_chan_t dma_chan) { return ESP_OK; }
extern "C" esp_err_t spi_bus_free(spi_host_device_t host_id)                                                                    { return ESP_OK; }
extern "C" esp_err_t spi_bus_add_device(spi_host_device_t host_id, const spi_device_interface_config_t * cfg, spi_device_handle_t * handle)
{
  *handle = (spi_device_handle_t) calloc(1, 16);
  return ESP_OK;
}
extern "C" esp_err_t spi_bus_remove_device(spi_device_handle_t handle)                       { free(handle); return ESP_OK; }

static esp_err_t spiTransfer(spi_transaction_t * t)
{
  // nothing answers: MISO floats high
  size_t bytes = (std::max(t->rxlength, t->length) + 7) / 8;
  if (t->flags & SPI_TRANS_USE_RXDATA)
    memset(t->rx_data, 0xff, 4);
  else if (t->rx_buffer)
    memset(t->rx_buffer, 0xff, bytes);
  return ESP_OK;
}

extern "C" esp_err_t spi_device_transmit(spi_device_handle_t handle, spi_transaction_t * t)          { return spiTransfer(t); }
extern "C" esp_err_t spi_device_polling_transmit(spi_device_handle_t handle, spi_transaction_t * t)  { return spiTransfer(t); }
extern "C" esp_err_t spi_device_acquire_bus(spi_device_handle_t device, TickType_t wait)             { return ESP_OK; }
extern "C" void      spi_device_release_bus(spi_device_handle_t dev)                                 { }

extern "C" esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t * cfg, i2c_master_bus_handle_t * ret)       { *ret = (i2c_master_bus_handle_t) calloc(1, 16); return ESP_OK; }
extern "C" esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t bus)                                              { free(bus); return ESP_OK; }
extern "C" esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus, const i2c_device_config_t * cfg, i2c_master_dev_handle_t * ret) { *ret = (i2c_master_dev_handle_t) calloc(1, 16); return ESP_OK; }
extern "C" esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t handle)                                    { free(handle); return ESP_OK; }
extern "C" esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d, const uint8_t * w, size_t ws, int t)          { return ESP_FAIL; }
extern "C" esp_err_t i2c_master_receive(i2c_master_dev_handle_t d, uint8_t * r, size_t rs, int t)                 { return ESP_FAIL; }
extern "C" esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d, const uint8_t * w, size_t ws, uint8_t * r, size_t rs, int t) { return ESP_FAIL; }
extern "C" esp_err_t i2c_master_probe(i2c_master_bus_handle_t bus, uint16_t address, int t)                       { return ESP_ERR_NOT_FOUND; }
