// FabGL Emulator - PS/2 controller and devices.
//
// Replaces comdrivers/ps2controller.cpp (which runs a ULP program on the ESP32): the same PS2Controller API is
// implemented on top of two emulated PS/2 devices, connected like the connectors of the TTGO VGA32 board:
//   CLK GPIO 33 / DAT GPIO 32 -> keyboard
//   CLK GPIO 26 / DAT GPIO 27 -> mouse
// The devices answer the commands of the FabGL drivers (reset, identify, LEDs, typematic, sample rate, resolution,
// IntelliMouse detection...) and send scan codes (set 2) and mouse packets made from the events of the frontend.
// Keyboard and Mouse classes of the library run unchanged.

#include <string.h>
#include <deque>
#include <mutex>
#include <thread>
#include <chrono>
#include <vector>
#include <algorithm>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "fabutils.h"
#include "comdrivers/ps2controller.h"
#include "devdrivers/keyboard.h"
#include "devdrivers/mouse.h"

#include "emu_internal.h"


using Clock = std::chrono::steady_clock;


///////////////////////////////////////////////////////////////////////////////////////////////////
// emulated devices

namespace {


struct PS2DeviceModel {
  std::deque<uint8_t> out;            // bytes to send to the host
  uint8_t             lastSent = 0;
  int                 pendingCmd = -1; // command waiting for its argument
  bool                enabled = true;  // scanning / data reporting

  virtual ~PS2DeviceModel() { }
  virtual void command(uint8_t b) = 0;
  virtual void tick(Clock::time_point now) { }

  void reply(std::initializer_list<uint8_t> bytes)
  {
    // the output was cleared when the command arrived (PS2Controller::sendData())
    out.insert(out.end(), bytes.begin(), bytes.end());
  }
};


struct KeyboardModel : PS2DeviceModel {
  uint8_t leds = 0;

  void command(uint8_t b) override
  {
    if (pendingCmd >= 0) {
      int cmd = pendingCmd;
      pendingCmd = -1;
      switch (cmd) {
        case 0xED:  // LEDs: bit 0 scroll, 1 num, 2 caps
          leds = b & 7;
          emu_setStatus(emulink::STATUS_LED_SCROLL, leds & 1);
          emu_setStatus(emulink::STATUS_LED_NUM,    leds & 2);
          emu_setStatus(emulink::STATUS_LED_CAPS,   leds & 4);
          reply({ 0xFA });
          return;
        case 0xF0:  // scan code set
          if (b == 0)
            reply({ 0xFA, 0x02 });
          else
            reply({ 0xFA });
          return;
        case 0xF3:  // typematic
          reply({ 0xFA });
          return;
        default:
          break;
      }
    }
    switch (b) {
      case 0xFF:  // reset
        out.clear();
        enabled = true;
        leds = 0;
        emu_setStatus(emulink::STATUS_LED_SCROLL | emulink::STATUS_LED_NUM | emulink::STATUS_LED_CAPS, false);
        reply({ 0xFA, 0xAA });
        break;
      case 0xFE:  // resend
        reply({ lastSent });
        break;
      case 0xF2:  // identify: MF2 keyboard
        reply({ 0xFA, 0xAB, 0x83 });
        break;
      case 0xEE:  // echo
        reply({ 0xEE });
        break;
      case 0xED:
      case 0xF0:
      case 0xF3:
        pendingCmd = b;
        reply({ 0xFA });
        break;
      case 0xF4:
        enabled = true;
        reply({ 0xFA });
        break;
      case 0xF5:
        enabled = false;
        out.clear();
        reply({ 0xFA });
        break;
      case 0xF6:
        enabled = true;
        reply({ 0xFA });
        break;
      default:
        reply({ 0xFA });
        break;
    }
  }

  // code: 0xXX, 0xE0XX (extended), 0xE07C (print screen), 0xE114 (pause)
  void key(uint16_t code, bool down)
  {
    if (!enabled)
      return;
    if (code == 0xE114) {
      if (down)
        for (uint8_t c : { 0xE1, 0x14, 0x77, 0xE1, 0xF0, 0x14, 0xF0, 0x77 })
          out.push_back(c);
      return;
    }
    if (code == 0xE07C) {
      if (down)
        for (uint8_t c : { 0xE0, 0x12, 0xE0, 0x7C })
          out.push_back(c);
      else
        for (uint8_t c : { 0xE0, 0xF0, 0x7C, 0xE0, 0xF0, 0x12 })
          out.push_back(c);
      return;
    }
    if ((code & 0xff00) == 0xE000)
      out.push_back(0xE0);
    if (!down)
      out.push_back(0xF0);
    out.push_back(code & 0xff);
  }
};


struct MouseModel : PS2DeviceModel {
  int      id          = 0;     // 0 = standard, 3 = wheel, 4 = 5 buttons
  int      sampleRate  = 100;
  int      rateHistory[3] = { 0, 0, 0 };
  int      dx = 0, dy = 0, dz = 0;
  uint8_t  buttons     = 0;
  uint8_t  sentButtons = 0;
  Clock::time_point lastPacket;

  void command(uint8_t b) override
  {
    if (pendingCmd >= 0) {
      int cmd = pendingCmd;
      pendingCmd = -1;
      if (cmd == 0xF3) {
        sampleRate = b ? b : 100;
        rateHistory[0] = rateHistory[1];
        rateHistory[1] = rateHistory[2];
        rateHistory[2] = b;
        if (rateHistory[0] == 200 && rateHistory[1] == 100 && rateHistory[2] == 80 && id == 0)
          id = 3;
        else if (rateHistory[0] == 200 && rateHistory[1] == 200 && rateHistory[2] == 80 && id == 3)
          id = 4;
      }
      reply({ 0xFA });
      return;
    }
    switch (b) {
      case 0xFF:  // reset
        out.clear();
        enabled = false;
        id = 0;
        sampleRate = 100;
        dx = dy = dz = 0;
        sentButtons = buttons;
        emu_setStatus(emulink::STATUS_MOUSE, false);
        reply({ 0xFA, 0xAA, 0x00 });
        break;
      case 0xFE:
        reply({ lastSent });
        break;
      case 0xF2:  // identify
        reply({ 0xFA, (uint8_t) id });
        break;
      case 0xF3:  // sample rate
      case 0xE8:  // resolution
        pendingCmd = b;
        reply({ 0xFA });
        break;
      case 0xE9:  // status request
        reply({ 0xFA, (uint8_t)((enabled ? 0x20 : 0) | (buttons & 7)), 0x02, (uint8_t) sampleRate });
        break;
      case 0xEB: { // read data
        std::vector<uint8_t> p = packet();
        out.insert(out.begin(), p.begin(), p.end());
        reply({ 0xFA });
        break;
      }
      case 0xF4:
        enabled = true;
        lastPacket = Clock::now();
        emu_setStatus(emulink::STATUS_MOUSE, true);
        reply({ 0xFA });
        break;
      case 0xF5:
        enabled = false;
        emu_setStatus(emulink::STATUS_MOUSE, false);
        reply({ 0xFA });
        break;
      case 0xF6:
        sampleRate = 100;
        reply({ 0xFA });
        break;
      default:    // E6/E7 scaling, EA stream mode, F0 remote mode...
        reply({ 0xFA });
        break;
    }
  }

  std::vector<uint8_t> packet()
  {
    int px = std::clamp(dx, -255, 255);
    int py = std::clamp(-dy, -255, 255);    // PS/2: positive Y = up
    int pz = std::clamp(dz, -8, 7);
    dx -= px;
    dy += py;
    dz -= pz;
    std::vector<uint8_t> p;
    p.push_back(0x08 | (buttons & 7) | (px < 0 ? 0x10 : 0) | (py < 0 ? 0x20 : 0));
    p.push_back(px & 0xff);
    p.push_back(py & 0xff);
    if (id == 3)
      p.push_back(pz & 0xff);
    else if (id == 4)
      p.push_back((pz & 0x0f) | ((buttons & 0x18) << 1));
    sentButtons = buttons;
    return p;
  }

  void tick(Clock::time_point now) override
  {
    if (!enabled || out.size() > 8)
      return;
    if (now - lastPacket < std::chrono::microseconds(1000000 / std::max(sampleRate, 10)))
      return;
    if (dx || dy || dz || buttons != sentButtons) {
      auto p = packet();
      out.insert(out.end(), p.begin(), p.end());
      lastPacket = now;
    }
  }

  // test helper: the mouse restarts by itself (hot plug, supply dip), with or without its self test result
  void powerCycle(bool sendSelfTest)
  {
    out.clear();
    pendingCmd = -1;
    enabled = false;
    id = 0;
    sampleRate = 100;
    dx = dy = dz = 0;
    sentButtons = buttons;
    emu_setStatus(emulink::STATUS_MOUSE, false);
    if (sendSelfTest)
      reply({ 0xAA, 0x00 });
  }

  void event(int mdx, int mdy, int mdz, uint8_t mbuttons)
  {
    dx += mdx;
    dy += mdy;
    dz += mdz;
    buttons = mbuttons;
    // limit the accumulated movement (no reporting)
    dx = std::clamp(dx, -2048, 2048);
    dy = std::clamp(dy, -2048, 2048);
    dz = std::clamp(dz, -64, 64);
  }
};


struct Port {
  bool              enabled   = false;
  bool              rxEnabled = true;
  PS2DeviceModel *  device    = nullptr;
};


std::recursive_mutex s_mutex;
KeyboardModel        s_keyboardModel;
MouseModel           s_mouseModel;
Port                 s_ports[2];
bool                 s_pumpStarted = false;
QueueHandle_t *      s_dataInQueues = nullptr;   // PS2Controller::s_dataIn (private, taken in begin())


PS2DeviceModel * deviceForClock(gpio_num_t clk)
{
  if (clk == GPIO_NUM_33)
    return &s_keyboardModel;
  if (clk == GPIO_NUM_26)
    return &s_mouseModel;
  return nullptr;
}


} // anonymous namespace


///////////////////////////////////////////////////////////////////////////////////////////////////
// PS2Controller (same interface as comdrivers/ps2controller.cpp)

namespace fabgl {


PS2Controller *    PS2Controller::s_instance = nullptr;
Keyboard *         PS2Controller::s_keyboard = nullptr;
Mouse *            PS2Controller::s_mouse    = nullptr;
bool               PS2Controller::s_keyboardAllocated = false;
bool               PS2Controller::s_mouseAllocated    = false;
bool               PS2Controller::s_portEnabled[2];
bool               PS2Controller::s_parityError[2];
bool               PS2Controller::s_syncError[2];
bool               PS2Controller::s_CLKTimeOutError[2];
QueueHandle_t      PS2Controller::s_dataIn[2];
SemaphoreHandle_t  PS2Controller::s_portLock[2];
intr_handle_t      PS2Controller::s_ULPWakeISRHandle;
bool               PS2Controller::s_initDone = false;

// virtual ports (Bluetooth input) are not emulated: the Mac keyboard and mouse are the PS/2 devices
bool               PS2Controller::s_bluetoothInput   = false;
bool               PS2Controller::s_bluetoothFallback = false;   // emulated PS/2 devices are always present
bool               PS2Controller::s_portVirtual[2]   = { false, false };
PS2VirtualDevice * PS2Controller::s_virtualDevice[2] = { nullptr, nullptr };


// moves the device bytes to the controller, one at a time (a PS/2 byte takes about 1 ms)
static void pumpThread()
{
  pthread_setname_np("emu PS/2");
  while (true) {
    auto now = Clock::now();
    {
      std::lock_guard<std::recursive_mutex> lock(s_mutex);
      for (int p = 0; p < 2; ++p) {
        auto & port = s_ports[p];
        if (!port.enabled || !port.device)
          continue;
        port.device->tick(now);
        if (port.rxEnabled && !port.device->out.empty() && uxQueueMessagesWaiting(s_dataInQueues[p]) == 0) {
          uint16_t b = port.device->out.front();
          port.device->out.pop_front();
          port.device->lastSent = b;
          xQueueSend(s_dataInQueues[p], &b, 0);
        }
      }
    }
    std::this_thread::sleep_for(std::chrono::microseconds(700));
  }
}


PS2Controller::PS2Controller()
{
  if (!s_instance)
    s_instance = this;
}


PS2Controller::~PS2Controller()
{
  end();
  if (this == s_instance)
    s_instance = nullptr;
}


void PS2Controller::begin(gpio_num_t port0_clkGPIO, gpio_num_t port0_datGPIO, gpio_num_t port1_clkGPIO, gpio_num_t port1_datGPIO)
{
  std::lock_guard<std::recursive_mutex> lock(s_mutex);

  s_dataInQueues = s_dataIn;

  gpio_num_t clk[2] = { port0_clkGPIO, port1_clkGPIO };
  gpio_num_t dat[2] = { port0_datGPIO, port1_datGPIO };

  for (int p = 0; p < 2; ++p) {
    bool enabled = (clk[p] != GPIO_UNUSED && dat[p] != GPIO_UNUSED);
    if (!s_initDone) {
      s_dataIn[p]   = xQueueCreate(1, sizeof(uint16_t));
      s_portLock[p] = xSemaphoreCreateRecursiveMutex();
    } else {
      xQueueReset(s_dataIn[p]);
    }
    s_portEnabled[p] = enabled;
    s_parityError[p] = s_syncError[p] = s_CLKTimeOutError[p] = false;
    s_ports[p].enabled   = enabled;
    s_ports[p].rxEnabled = true;
    s_ports[p].device    = enabled ? deviceForClock(clk[p]) : nullptr;
    if (s_ports[p].device)
      s_ports[p].device->out.clear();
  }

  emu_setStatus(emulink::STATUS_KEYBOARD, s_ports[0].device == &s_keyboardModel || s_ports[1].device == &s_keyboardModel);

  if (!s_pumpStarted) {
    s_pumpStarted = true;
    std::thread(pumpThread).detach();
  }

  s_initDone = true;
}


void PS2Controller::begin(PS2Preset preset, KbdMode keyboardMode)
{
  end();

  bool generateVirtualKeys = (keyboardMode == KbdMode::GenerateVirtualKeys || keyboardMode == KbdMode::CreateVirtualKeysQueue);
  bool createVKQueue       = (keyboardMode == KbdMode::CreateVirtualKeysQueue);
  switch (preset) {
    case PS2Preset::KeyboardPort0_MousePort1:
      begin(GPIO_NUM_33, GPIO_NUM_32, GPIO_NUM_26, GPIO_NUM_27);
      setKeyboard(new Keyboard);
      keyboard()->begin(generateVirtualKeys, createVKQueue, 0);
      setMouse(new Mouse);
      mouse()->begin(1);
      s_keyboardAllocated = s_mouseAllocated = true;
      break;
    case PS2Preset::KeyboardPort1_MousePort0:
      // the user swapped the connectors: keyboard on port 1, mouse on port 0
      begin(GPIO_NUM_33, GPIO_NUM_32, GPIO_NUM_26, GPIO_NUM_27);
      {
        std::lock_guard<std::recursive_mutex> lock(s_mutex);
        s_ports[0].device = &s_mouseModel;
        s_ports[1].device = &s_keyboardModel;
      }
      setMouse(new Mouse);
      mouse()->begin(0);
      setKeyboard(new Keyboard);
      keyboard()->begin(generateVirtualKeys, createVKQueue, 1);
      s_keyboardAllocated = s_mouseAllocated = true;
      break;
    case PS2Preset::KeyboardPort0:
      (new Keyboard)->begin(GPIO_NUM_33, GPIO_NUM_32, generateVirtualKeys, createVKQueue);
      s_keyboardAllocated = true;
      break;
    case PS2Preset::KeyboardPort1:
      (new Keyboard)->begin(GPIO_NUM_26, GPIO_NUM_27, generateVirtualKeys, createVKQueue);
      {
        // keyboard plugged into the second connector
        std::lock_guard<std::recursive_mutex> lock(s_mutex);
        s_ports[0].device = &s_keyboardModel;
      }
      s_keyboardAllocated = true;
      break;
    case PS2Preset::MousePort0:
      (new Mouse)->begin(GPIO_NUM_33, GPIO_NUM_32);
      {
        std::lock_guard<std::recursive_mutex> lock(s_mutex);
        s_ports[0].device = &s_mouseModel;
      }
      s_mouseAllocated = true;
      break;
    case PS2Preset::MousePort1:
      (new Mouse)->begin(GPIO_NUM_26, GPIO_NUM_27);
      s_mouseAllocated = true;
      break;
  };

  // setBluetoothFallback(): the emulated PS/2 devices always answer, the probe is over (like the library, which
  // clears it after probing: isProbing() would keep the short reset/ACK timeouts forever)
  s_bluetoothFallback = false;
}


void PS2Controller::end()
{
  if (s_initDone) {
    if (s_keyboardAllocated)
      delete s_keyboard;
    s_keyboard = nullptr;

    if (s_mouseAllocated)
      delete s_mouse;
    s_mouse = nullptr;

    s_keyboardAllocated = s_mouseAllocated = false;

    for (int p = 0; p < 2; ++p)
      disableRX(p);
  }
}


void PS2Controller::disableRX(int PS2Port)
{
  std::lock_guard<std::recursive_mutex> lock(s_mutex);
  s_ports[PS2Port & 1].rxEnabled = false;
}


void PS2Controller::enableRX(int PS2Port)
{
  std::lock_guard<std::recursive_mutex> lock(s_mutex);
  s_ports[PS2Port & 1].rxEnabled = true;
}


bool PS2Controller::dataAvailable(int PS2Port)
{
  return s_dataIn[PS2Port] && uxQueueMessagesWaiting(s_dataIn[PS2Port]);
}


int PS2Controller::getData(int PS2Port, int timeOutMS)
{
  if (!s_dataIn[PS2Port])
    return -1;
  s_parityError[PS2Port] = s_syncError[PS2Port] = s_CLKTimeOutError[PS2Port] = false;
  uint16_t w;
  if (xQueueReceive(s_dataIn[PS2Port], &w, msToTicks(timeOutMS))) {
    return w & 0xff;
  }
  return -1;
}


void PS2Controller::sendData(uint8_t data, int PS2Port)
{
  std::lock_guard<std::recursive_mutex> lock(s_mutex);
  auto & port = s_ports[PS2Port & 1];
  if (!port.enabled || !port.device)
    return;   // no device: commands time out, like an empty connector
  // the host takes the bus: like a real device, the byte in flight and the pending output are dropped (e.g. the
  // 00 after FA AA of a mouse reset, which the driver doesn't read, or the rest of a movement packet)
  uint16_t w;
  xQueueReceive(s_dataIn[PS2Port], &w, 0);
  port.device->out.clear();
  port.device->command(data);
  port.rxEnabled = true;
}


bool PS2Controller::lock(int PS2Port, int timeOutMS)
{
  return s_portEnabled[PS2Port] ? xSemaphoreTakeRecursive(s_portLock[PS2Port], msToTicks(timeOutMS)) : true;
}


void PS2Controller::unlock(int PS2Port)
{
  if (s_portEnabled[PS2Port])
    xSemaphoreGiveRecursive(s_portLock[PS2Port]);
}


void IRAM_ATTR PS2Controller::ULPWakeISR(void * arg)
{
}


void PS2Controller::beginVirtual()
{
}


void PS2Controller::attachVirtualDevice(int PS2Port, PS2VirtualDeviceKind kind)
{
}


bool PS2Controller::virtualPortWrite(int PS2Port, uint8_t const * data, int count, bool front)
{
  return false;
}


void PS2Controller::virtualPortClear(int PS2Port)
{
}


PS2VirtualKeyboard * PS2Controller::virtualKeyboard()
{
  return nullptr;
}


PS2VirtualMouse * PS2Controller::virtualMouse()
{
  return nullptr;
}


} // namespace fabgl


///////////////////////////////////////////////////////////////////////////////////////////////////
// frontend events

void emu_ps2Init()
{
}


void emu_ps2Input(emulink::InputEvent const & ev)
{
  std::lock_guard<std::recursive_mutex> lock(s_mutex);
  switch (ev.type) {
    case emulink::InputType::KeyDown:
      s_keyboardModel.key(ev.code, true);
      break;
    case emulink::InputType::KeyUp:
      s_keyboardModel.key(ev.code, false);
      break;
    case emulink::InputType::Mouse:
      s_mouseModel.event(ev.dx, ev.dy, ev.dz, ev.buttons);
      break;
    case emulink::InputType::ReleaseAll:
      s_mouseModel.event(0, 0, 0, 0);
      break;
  }
}


// test helper: types ASCII text (US layout). "\n" = Enter, "\e" = Esc, "\t" = Tab, "\b" = Backspace,
// "~X" = a special key: ~U ~D ~L ~R arrows, ~1..~9 F1..F9, ~0 F10, ~- F11, ~= F12, ~~ = '~'
// ~Kc = key c (unshifted) with CTRL held, or a function key with c = 1..9 0 - =
// ~Ac = c (unshifted key) with left ALT held, ~Gc = c with right ALT (AltGr), ~Hc = c with SHIFT + right ALT, ~W = wait 1 s, ~Mdx,dy; = mouse movement (right/down positive), ~Bn; = mouse buttons (bit 0 left, 1 right)
void emu_ps2TypeKeys(char const * keys)
{
  static char const * const row = "`1234567890-=qwertyuiop[]\\asdfghjkl;'zxcvbnm,./ ";
  static uint8_t const codes[] = {
    0x0E, 0x16, 0x1E, 0x26, 0x25, 0x2E, 0x36, 0x3D, 0x3E, 0x46, 0x45, 0x4E, 0x55,
    0x15, 0x1D, 0x24, 0x2D, 0x2C, 0x35, 0x3C, 0x43, 0x44, 0x4D, 0x54, 0x5B, 0x5D,
    0x1C, 0x1B, 0x23, 0x2B, 0x34, 0x33, 0x3B, 0x42, 0x4B, 0x4C, 0x52,
    0x1A, 0x22, 0x21, 0x2A, 0x32, 0x31, 0x3A, 0x41, 0x49, 0x4A, 0x29 };
  static char const * const shifted = "~!@#$%^&*()_+QWERTYUIOP{}|ASDFGHJKL:\"ZXCVBNM<>? ";

  auto press = [](uint16_t code, bool shift) {
    if (shift)
      emu_ps2Input({ emulink::InputType::KeyDown, 0, 0x12 });
    emu_ps2Input({ emulink::InputType::KeyDown, 0, code });
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    emu_ps2Input({ emulink::InputType::KeyUp, 0, code });
    if (shift)
      emu_ps2Input({ emulink::InputType::KeyUp, 0, 0x12 });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  };

  for (auto p = keys; *p; ++p) {
    char c = *p;
    if (c == '~' && p[1]) {
      ++p;
      static char const * const sk = "UDLR1234567890-=";
      static uint16_t const sc[] = { 0xE075, 0xE072, 0xE06B, 0xE074, 0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A, 0x01, 0x09, 0x78, 0x07 };
      if (auto q = strchr(sk, *p))
        press(sc[q - sk], false);
      else if (*p == '~')
        press(0x0E, true);
      else if (*p == 'K' && p[1]) {
        ++p;
        auto f = strchr(sk + 4, *p);
        auto q = strchr(row, *p);
        if (f || q) {
          emu_ps2Input({ emulink::InputType::KeyDown, 0, 0x14 });
          press(f ? sc[f - sk] : codes[q - row], false);
          emu_ps2Input({ emulink::InputType::KeyUp, 0, 0x14 });
          std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
      }
      else if (*p == 'A' && p[1]) {
        ++p;
        if (auto q = strchr(row, *p)) {
          emu_ps2Input({ emulink::InputType::KeyDown, 0, 0x11 });
          press(codes[q - row], false);
          emu_ps2Input({ emulink::InputType::KeyUp, 0, 0x11 });
          std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
      }
      else if ((*p == 'G' || *p == 'H') && p[1]) {
        bool shift = *p == 'H';
        ++p;
        if (auto q = strchr(row, *p)) {
          emu_ps2Input({ emulink::InputType::KeyDown, 0, 0xE011 });
          press(codes[q - row], shift);
          emu_ps2Input({ emulink::InputType::KeyUp, 0, 0xE011 });
          std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
      }
      else if (*p == 'W')
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
      else if (*p == 'P' || *p == 'Q') {
        // ~P restarts the mouse (it sends AA 00), ~Q restarts it silently (self test result lost)
        std::lock_guard<std::recursive_mutex> lock(s_mutex);
        s_mouseModel.powerCycle(*p == 'P');
      }
      else if (*p == 'M' || *p == 'B') {
        // ~Mdx,dy; moves the mouse (steps of up to 4 counts every 10 ms, like a hand moved mouse)
        // ~Bn;      sets the mouse buttons (bit 0 left, 1 right, 2 middle)
        bool move = *p == 'M';
        int a = 0, b = 0;
        char * end;
        a = strtol(p + 1, &end, 10);
        if (move && *end == ',')
          b = strtol(end + 1, &end, 10);
        p = (*end == ';') ? end : end - 1;
        static uint8_t s_testButtons = 0;
        if (move) {
          while (a || b) {
            int sx = std::clamp(a, -4, 4), sy = std::clamp(b, -4, 4);
            emu_ps2Input({ emulink::InputType::Mouse, s_testButtons, 0, (int16_t) sx, (int16_t) sy, 0 });
            a -= sx;
            b -= sy;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
          }
        } else {
          s_testButtons = a;
          emu_ps2Input({ emulink::InputType::Mouse, s_testButtons, 0, 0, 0, 0 });
          std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
      }
      continue;
    }
    if (c == '\n') { press(0x5A, false); continue; }
    if (c == '\x1b') { press(0x76, false); continue; }
    if (c == '\t') { press(0x0D, false); continue; }
    if (c == '\b') { press(0x66, false); continue; }
    if (auto q = strchr(row, c))
      press(codes[q - row], false);
    else if (auto q = strchr(shifted, c))
      press(codes[q - shifted], true);
  }
}
