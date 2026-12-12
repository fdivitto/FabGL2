/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fabgl.h"


// UART0 (console) stream
fabgl::UARTStream Console;

#include "esp_chip_info.h"


static int chipRevision()
{
  esp_chip_info_t info;
  esp_chip_info(&info);
  return info.revision;
}


#if FABGL_HAS_VGA
// the output goes also to a VGA text screen (ESP32-S3 has no VGA: serial console only)
fabgl::VGATextController DisplayController;
fabgl::Terminal          Terminal;
#endif
fabgl::PS2Controller     PS2Controller;


void xprintf(const char * format, ...)
{
  va_list ap;
  va_start(ap, format);
  int size = vsnprintf(nullptr, 0, format, ap) + 1;
  if (size > 0) {
    va_end(ap);
    va_start(ap, format);
    char buf[size + 1];
    vsnprintf(buf, size, format, ap);
    printf("%s", buf);
    #if FABGL_HAS_VGA
    Terminal.write(buf);
    #endif
  }
  va_end(ap);
}


void printInfo();


// last printed gamepad state
fabgl::BLEGamepadState gamepad;


void printHelp()
{
  xprintf("\e[93m\n\nBluetooth Keyboard Scancodes\r\n");
  xprintf("Chip Revision: %d   Chip Frequency: %d MHz\r\n", chipRevision(), (int) fabgl::getCPUFrequencyMHz());

  printInfo();

  xprintf("Commands:\r\n");
  xprintf("  q = Scancode set 1  w = Scancode set 2\r\n");
  xprintf("  l = Test LEDs       r = Reset keyboard\r\n");
  xprintf("  f = Forget paired devices\r\n");
  xprintf("Various:\r\n");
  xprintf("  h = Print This help\r\n\n");
  xprintf("Use the serial monitor (idf.py monitor) to issue commands\r\n\n");
}


void printInfo()
{
  auto keyboard = PS2Controller.keyboard();

  xprintf("Connected Bluetooth devices: %d (put the keyboard or the gamepad in pairing mode to pair it)\r\n", fabgl::BLEHIDHost::connectedDevices());
  xprintf("Gamepad: %s\r\n", fabgl::BLEHIDHost::getGamepadState(&gamepad) ? "connected" : "not connected");

  if (keyboard->isKeyboardAvailable()) {
    xprintf("Device Id = ");
    switch (keyboard->identify()) {
      case PS2DeviceType::OldATKeyboard:
        xprintf("\"Old AT Keyboard\"");
        break;
      case PS2DeviceType::MouseStandard:
        xprintf("\"Standard Mouse\"");
        break;
      case PS2DeviceType::MouseWithScrollWheel:
        xprintf("\"Mouse with scroll wheel\"");
        break;
      case PS2DeviceType::Mouse5Buttons:
        xprintf("\"5 Buttons Mouse\"");
        break;
      case PS2DeviceType::MF2KeyboardWithTranslation:
        xprintf("\"MF2 Keyboard with translation\"");
        break;
      case PS2DeviceType::M2Keyboard:
        xprintf("\"MF2 keyboard\"");
        break;
      default:
        xprintf("\"Unknown\"");
        break;
    }
    xprintf("\r\n", keyboard->getLayout()->name);
  } else
    xprintf("Keyboard Error!\r\n");
}



void setup()
{
  Console.begin();

  vTaskDelay(pdMS_TO_TICKS(500));  // avoid garbage into the UART
  printf("%s", "\r\n\nReset\r\n");

  #if FABGL_HAS_VGA
  DisplayController.begin();
  DisplayController.setResolution();

  Terminal.begin(&DisplayController);
  Terminal.enableCursor(true);
  #endif

  // a Bluetooth gamepad too (keyboard + gamepad = the two connections of sdkconfig.defaults)
  fabgl::BLEHIDHost::setGamepadEnabled(true);

  PS2Controller.begin(PS2Preset::KeyboardPort0, KbdMode::NoVirtualKeys);

  printHelp();
}




void loop()
{
  static int clen = 1;
  auto keyboard = PS2Controller.keyboard();

  if (Console.available() > 0) {
    char c = Console.read();
    switch (c) {
      case 'h':
        printHelp();
        break;
      case 'r':
        keyboard->reset();
        printInfo();
        break;
      case 'f':
        fabgl::BLEHIDHost::forgetDevices();
        xprintf("Paired devices removed\r\n");
        break;
      case 'l':
        for (int i = 0; i < 8; ++i) {
          keyboard->setLEDs(i & 1, i & 2, i & 4);
          vTaskDelay(pdMS_TO_TICKS(1000));
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
        if (keyboard->setLEDs(0, 0, 0))
          xprintf("OK\r\n");
        break;
      case 'q':
        keyboard->setScancodeSet(1);
        xprintf("Scancode Set = %d\r\n", keyboard->scancodeSet());
        break;
      case 'w':
        keyboard->setScancodeSet(2);
        xprintf("Scancode Set = %d\r\n", keyboard->scancodeSet());
        break;
    }
  }

  // gamepad: checked every 20 ms, the state is printed when it changes
  static TickType_t lastGamepadCheck = 0;
  fabgl::BLEGamepadState state;
  if (xTaskGetTickCount() - lastGamepadCheck >= pdMS_TO_TICKS(20)) {
    lastGamepadCheck = xTaskGetTickCount();
    fabgl::BLEHIDHost::getGamepadState(&state);
  } else
    state = gamepad;
  if (memcmp(&state, &gamepad, sizeof(state)) != 0) {
    gamepad = state;
    if (state.connected)
      xprintf("Gamepad L(%6d,%6d) R(%6d,%6d) LT %5d RT %5d DPad %c%c%c%c Buttons %08lX%s%s\r\n",
              state.x, state.y, state.rx, state.ry, state.leftTrigger, state.rightTrigger,
              state.dpad & fabgl::GamepadUp ? 'U' : '-', state.dpad & fabgl::GamepadDown ? 'D' : '-',
              state.dpad & fabgl::GamepadLeft ? 'L' : '-', state.dpad & fabgl::GamepadRight ? 'R' : '-',
              (unsigned long) state.buttons, state.home ? " HOME" : "", state.back ? " BACK" : "");
    else
      xprintf("Gamepad disconnected\r\n");
  }

  if (keyboard->scancodeAvailable()) {
    int scode = keyboard->getNextScancode();
    xprintf("%02X ", scode);
    if (scode == 0xF0 || scode == 0xE0) ++clen;
    --clen;
    if (clen == 0) {
      clen = 1;
      xprintf("\r\n");
    }
  }

}


extern "C" void app_main()
{
  setup();
  while (true)
    loop();
}
