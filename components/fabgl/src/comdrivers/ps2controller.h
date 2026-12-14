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


#pragma once



/**
 * @file
 *
 * @brief This file contains the fabgl::PS2Controller definition.
 */


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#include "fabutils.h"
#include "fabglconf.h"
#include "ps2virtual.h"


namespace fabgl {


/** \ingroup Enumerations
 * @brief Devices connected to the PS/2 ports
 */
enum class PS2Preset {
  KeyboardPort0_MousePort1,   /**< Keyboard on port 0 and mouse on port 1 */
  KeyboardPort1_MousePort0,   /**< Keyboard on port 1 and mouse on port 0 */
  KeyboardPort0,              /**< Keyboard on port 0 (no mouse) */
  KeyboardPort1,              /**< Keyboard on port 1 (no mouse) */
  MousePort0,                 /**< Mouse on port 0 (no keyboard) */
  MousePort1,                 /**< Mouse on port 1 (no keyboard) */
};


/** \ingroup Enumerations
 * @brief Keyboard virtual key handling modes
 */
enum class KbdMode {
  NoVirtualKeys,           /**< No virtual keys are generated */
  GenerateVirtualKeys,     /**< Virtual keys are generated. Only Keyboard::isVKDown() can be used. */
  CreateVirtualKeysQueue,  /**< Virtual keys are generated and put into a queue. Keyboard::isVKDown(), Keyboard::virtualKeyAvailable() and Keyboard::getNextVirtualKey() can be used. */
};


class Keyboard;
class Mouse;


/**
 * @brief PS/2 device controller.
 *
 * The PS/2 controller uses the ULP coprocessor and RTC slow memory to communicate with up to two PS/2 devices.<br>
 * The ULP coprocessor continuously monitors the CLK and DATA lines for incoming data, and can also send commands to the PS/2 devices.
 *
 * @see @ref guide_input
 *
 * @ingroup input
 */
class PS2Controller {

public:

  PS2Controller();
  ~PS2Controller();

  // unwanted methods
  PS2Controller(PS2Controller const&)   = delete;
  void operator=(PS2Controller const&)  = delete;

  /**
  * @brief Initializes the PS/2 device controller.
  *
  * Initializes the PS/2 controller, assigning GPIOs to the DATA and CLK lines.
  *
  * Since the PS/2 ports are handled by the ULP coprocessor, only a few GPIOs can be used:
  * GPIO_NUM_2, GPIO_NUM_4, GPIO_NUM_12 (with some limitations), GPIO_NUM_13, GPIO_NUM_14, GPIO_NUM_15, GPIO_NUM_25, GPIO_NUM_26, GPIO_NUM_27, GPIO_NUM_32 and GPIO_NUM_33.
  *
  * @param port0_clkGPIO GPIO of the clock line of PS/2 port 0.
  * @param port0_datGPIO GPIO of the data line of PS/2 port 0.
  * @param port1_clkGPIO GPIO of the clock line of PS/2 port 1 (GPIO_UNUSED to disable).
  * @param port1_datGPIO GPIO of the data line of PS/2 port 1 (GPIO_UNUSED to disable).
  *
  * When Bluetooth input is selected (see setBluetoothInput()) the GPIOs are ignored: both ports become virtual ports
  * fed by Bluetooth LE keyboards and mice.
  */
  static void begin(gpio_num_t port0_clkGPIO, gpio_num_t port0_datGPIO, gpio_num_t port1_clkGPIO = GPIO_UNUSED, gpio_num_t port1_datGPIO = GPIO_UNUSED);

  /**
  * @brief Initializes the PS/2 device controller using the default GPIOs.
  *
  * Initializes the PS/2 controller, assigning:
  *   - GPIO_NUM_33 (CLK) and GPIO_NUM_32 (DATA) to PS/2 port 0
  *   - GPIO_NUM_26 (CLK) and GPIO_NUM_27 (DATA) to PS/2 port 1
  *
  * @param preset Devices connected to the PS/2 ports (mouse, keyboard or both).
  * @param keyboardMode How keyboard virtual keys are handled.
  *
  * Example:
  *
  *     // Keyboard connected to port 0 and mouse to port 1
  *     PS2Controller::begin(PS2Preset::KeyboardPort0_MousePort1);
  */
  static void begin(PS2Preset preset = PS2Preset::KeyboardPort0_MousePort1, KbdMode keyboardMode = KbdMode::CreateVirtualKeysQueue);

  static void end();

  static bool initialized() { return s_initDone; }

  /**
   * @brief Selects Bluetooth LE keyboard and mouse instead of the PS/2 ports
   *
   * Must be called before begin(). The default is the value of the Kconfig option CONFIG_FABGL_BLUETOOTH_INPUT
   * ("FabGL" menu), so applications don't need to call it. With Bluetooth input the two ports are virtual: fabgl::Keyboard
   * and fabgl::Mouse work as with PS/2 devices (same scancodes, packets and commands), the data comes from Bluetooth LE
   * HID devices (see fabgl::BLEHIDHost). PS/2 and Bluetooth devices can't be used at the same time.
   *
   * Requires NimBLE (CONFIG_BT_NIMBLE_ENABLED) configured as central: see components/fabgl/sdkconfig.bluetooth.
   *
   * On ESP32-S3 there are no PS/2 ports (FABGL_HAS_PS2_PORTS = 0): Bluetooth input is always used.
   *
   * @param value True to use Bluetooth LE devices, false to use the PS/2 ports.
   */
  static void setBluetoothInput(bool value)   { s_bluetoothInput = value; }

  /**
   * @brief Determines whether Bluetooth LE keyboard and mouse are used instead of the PS/2 ports
   *
   * @return True when Bluetooth input is selected
   */
  static bool bluetoothInput()                { return s_bluetoothInput; }

  /**
   * @brief Uses Bluetooth LE keyboard and mouse when no PS/2 device is connected
   *
   * Must be called before begin(PS2Preset, KbdMode). When enabled, begin() first configures the PS/2 ports; if no device
   * of the preset answers (neither keyboard nor mouse), it switches to Bluetooth input (see setBluetoothInput()).
   * If at least one PS/2 device answers the PS/2 ports are kept and, on ESP32, the memory reserved by the Bluetooth
   * controller is given back to the heap (Bluetooth can't be started any more), unless gamepads are enabled
   * (BLEHIDHost::setGamepadEnabled()): then the Bluetooth host is started for the gamepad only.
   * The choice is made once, at begin(): a device connected later is not detected. The keyboard and mouse resets
   * are tried twice instead of three times, with a short acknowledge timeout: without PS/2 devices Bluetooth starts
   * about 2.5 seconds after begin() is called.
   *
   * Requires NimBLE (CONFIG_BT_NIMBLE_ENABLED) configured as central, without CONFIG_FABGL_BLUETOOTH_INPUT: copy the
   * NimBLE lines of components/fabgl/sdkconfig.bluetooth. Ignored without PS/2 ports (Bluetooth is always used).
   *
   * @param value True to fall back to Bluetooth input when no PS/2 device is found.
   */
  static void setBluetoothFallback(bool value) { s_bluetoothFallback = value; }

  /**
   * @brief Determines whether begin() is probing the PS/2 devices for the Bluetooth fallback
   *
   * While probing the keyboard and mouse drivers make fewer reset attempts with a shorter acknowledge timeout.
   *
   * @return True while probing.
   */
  static bool isProbing() { return s_bluetoothFallback; }

  /**
   * @brief Determines whether a port is virtual (fed by a device emulator) or physical
   *
   * @param PS2Port PS/2 port number (0 or 1).
   *
   * @return True if the port is virtual
   */
  static bool isVirtualPort(int PS2Port)      { return s_portVirtual[PS2Port]; }

  /**
   * @brief Attaches a device emulator to a virtual port (called by Keyboard and Mouse, nothing done on physical ports)
   *
   * @param PS2Port PS/2 port number (0 or 1).
   * @param kind Kind of emulated device.
   */
  static void attachVirtualDevice(int PS2Port, PS2VirtualDeviceKind kind);

  /**
   * @brief Sends bytes from a virtual device to the host (all or none)
   *
   * @param PS2Port PS/2 port number (0 or 1).
   * @param data Bytes to send.
   * @param count Number of bytes.
   * @param front If true the bytes are queued before the pending ones (replies to commands).
   *
   * @return False if the port queue has not room for all the bytes
   */
  static bool virtualPortWrite(int PS2Port, uint8_t const * data, int count, bool front = false);

  /**
   * @brief Discards the bytes queued on a virtual port and not yet read
   *
   * @param PS2Port PS/2 port number (0 or 1).
   */
  static void virtualPortClear(int PS2Port);

  /**
   * @brief Returns the keyboard emulator attached to a virtual port, nullptr if none
   */
  static PS2VirtualKeyboard * virtualKeyboard();

  /**
   * @brief Returns the mouse emulator attached to a virtual port, nullptr if none
   */
  static PS2VirtualMouse * virtualMouse();

  /**
   * @brief Determines whether a byte has been received from the specified port
   *
   * @param PS2Port PS/2 port number (0 or 1).
   *
   * @return True if a byte is available
   */
  static bool dataAvailable(int PS2Port);

  /**
   * @brief Gets a scancode from the queue.
   *
   * @param PS2Port PS/2 port number (0 or 1).
   * @param timeOutMS Timeout in milliseconds. -1 = wait forever.
   *
   * @return The first scancode in the queue (-1 if no data is available).
   */
  static int getData(int PS2Port, int timeOutMS);

  /**
   * @brief Sends a command to the device.
   *
   * @param data Byte to send to the PS/2 device.
   * @param PS2Port PS/2 port number (0 or 1).
   */
  static void sendData(uint8_t data, int PS2Port);

  /**
   * @brief Disables input from a PS/2 port by driving the CLK line low
   *
   * Use enableRX() to release the CLK line.
   *
   * @param PS2Port PS/2 port number (0 or 1).
   */
  static void disableRX(int PS2Port);

  /**
   * @brief Enables input from a PS/2 port by releasing the CLK line
   *
   * Use disableRX() to disable input from the PS/2 port.
   *
   * @param PS2Port PS/2 port number (0 or 1).
   */
  static void enableRX(int PS2Port);

  /**
   * @brief Returns the Keyboard object automatically created by PS2Controller.
   *
   * @return A pointer to a Keyboard object
   */
  static Keyboard * keyboard()                { return s_keyboard; }

  static void setKeyboard(Keyboard * value)   { s_keyboard = value; }

  /**
   * @brief Returns the Mouse object automatically created by PS2Controller.
   *
   * @return A pointer to a Mouse object
   */
  static Mouse * mouse()                      { return s_mouse; }

  static void setMouse(Mouse * value)         { s_mouse = value; }

  /**
   * @brief Asks the mouse to check, after the specified time, that it is still initialized.
   *
   * Calls Mouse::requestRecovery() of the mouse of the controller, if any. The library calls it after starting
   * WiFi or Bluetooth: the radio calibration may make a PS/2 mouse restart (current peak on the 5V supply),
   * and a restarted mouse stays silent until it is initialized again.
   *
   * @param delayMS Time to wait before the check, in milliseconds.
   */
  static void recoverMouse(int delayMS = 1000);

  /**
   * @brief Returns the singleton instance of the PS2Controller class
   *
   * @return A pointer to the PS2Controller singleton
   */
  static PS2Controller * instance()           { return s_instance; }

  static bool parityError(int PS2Port)        { return s_parityError[PS2Port]; }

  static bool syncError(int PS2Port)          { return s_syncError[PS2Port]; }

  static bool CLKTimeOutError(int PS2Port)    { return s_CLKTimeOutError[PS2Port]; }

  /**
   * @brief Gets exclusive access to the specified PS/2 port
   *
   * @param PS2Port PS/2 port number (0 or 1).
   * @param timeOutMS Maximum time to wait, in milliseconds.
   *
   * @return True if the device has been locked.
   */
  static bool lock(int PS2Port, int timeOutMS);

  /**
   * @brief Releases the exclusive access to a port.
   *
   * @param PS2Port PS/2 port number (0 or 1).
   */
  static void unlock(int PS2Port);


private:


  static void IRAM_ATTR ULPWakeISR(void * arg);

  static void beginVirtual();
  static void beginPreset(PS2Preset preset, KbdMode keyboardMode);
  static void stopPhysicalPorts();

  static PS2Controller *    s_instance;

  // Keyboard and Mouse instances can be created by PS2Controller in one of the begin() calls, or can be
  // set using setKeyboard() and setMouse() calls.
  static Keyboard *         s_keyboard;
  static Mouse *            s_mouse;

  static bool               s_keyboardAllocated;
  static bool               s_mouseAllocated;

  static bool               s_portEnabled[2];


  // true if last call to getData() had a parity, sync error (start or stop missing bits) or CLK timeout
  static bool               s_parityError[2];
  static bool               s_syncError[2];
  static bool               s_CLKTimeOutError[2];

  // one word queue (contains just the last received word)
  static QueueHandle_t      s_dataIn[2];

  static SemaphoreHandle_t  s_portLock[2];

  static intr_handle_t      s_ULPWakeISRHandle;
  static bool               s_initDone;

  // virtual ports (Bluetooth input)
  static bool               s_bluetoothInput;
  static bool               s_bluetoothFallback;
  static bool               s_portVirtual[2];
  static PS2VirtualDevice * s_virtualDevice[2];

};


struct PS2PortAutoDisableRX {
  PS2PortAutoDisableRX(int PS2Port) : port(PS2Port) {
    PS2Controller::disableRX(port);
  }
  ~PS2PortAutoDisableRX() {
    PS2Controller::enableRX(port);
  }
private:
  int port;
};




} // end of namespace






