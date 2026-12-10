Keyboard and mouse {#guide_input}
==================

[TOC]

# Initializing the PS/2 ports {#input_init}

fabgl::PS2Controller handles up to two PS/2 ports and creates the fabgl::Keyboard and fabgl::Mouse objects.
Call `begin()` once, before using the keyboard or the mouse:

```cpp
fabgl::PS2Controller PS2Controller;

PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1);   // port 0: GPIO 33/32, port 1: GPIO 26/27

fabgl::Keyboard * keyboard = PS2Controller.keyboard();
fabgl::Mouse *    mouse    = PS2Controller.mouse();
```

The preset tells what is connected to each port (see fabgl::PS2Preset). The second parameter (fabgl::KbdMode)
selects how keyboard events are processed:

| KbdMode | What you can use |
|---|---|
| KbdMode::NoVirtualKeys | raw scancodes only (Keyboard::getNextScancode()) |
| KbdMode::GenerateVirtualKeys | Keyboard::isVKDown(), events delivered to uiApp and Terminal |
| KbdMode::CreateVirtualKeysQueue (default) | everything above, plus the virtual key queue (Keyboard::getNextVirtualKey()) |

Devices are detected during `begin()`: use Keyboard::isKeyboardAvailable() and Mouse::isMouseAvailable() to
check that they are present. Custom GPIOs can be assigned with the other PS2Controller::begin() overload; see
@ref confPS2 for the connection circuit.


# Reading the keyboard {#input_keyboard}

The keyboard driver translates scancodes into *virtual keys* (fabgl::VirtualKey, such as `fabgl::VK_a`,
`fabgl::VK_RETURN`, `fabgl::VK_LEFT`), independent of the keyboard layout, and, when possible, into ASCII characters:

```cpp
VirtualKeyItem item;
while (true) {
  if (keyboard->getNextVirtualKey(&item)) {        // waits for the next key event
    if (item.down) {
      if (item.ASCII)
        printf("character '%c'\n", item.ASCII);
      else if (item.vk == fabgl::VK_F1)
        printf("F1 pressed\n");
      if (item.CTRL && item.vk == fabgl::VK_c)
        printf("CTRL-C\n");
    }
  }
}
```

fabgl::VirtualKeyItem also reports the state of SHIFT, CTRL, ALT, GUI and the lock keys at the time of the event.
To test whether a key is currently held down (useful in games), use `keyboard->isVKDown(fabgl::VK_SPACE)`.

The default layout is US. Select another one with Keyboard::setLayout():

```cpp
keyboard->setLayout(&fabgl::ItalianLayout);   // also UK, German, Spanish, French, Belgian, Norwegian, Japanese
```

The keyboard LEDs are controlled with Keyboard::setLEDs(), and the typematic rate with Keyboard::setTypematicRateAndDelay().


# Reading the mouse {#input_mouse}

The mouse reports relative movements (fabgl::MouseDelta):

```cpp
MouseDelta delta;
if (mouse->getNextDelta(&delta, 0))                // 0 = do not wait
  printf("dx = %d dy = %d wheel = %d left = %d\n",
         delta.deltaX, delta.deltaY, delta.deltaZ, delta.buttons.left);
```

Most applications prefer an absolute position on the screen. setupAbsolutePositioner() converts the movements
into a position inside the given area and, when a display controller is passed, moves the mouse pointer
automatically:

```cpp
mouse->setupAbsolutePositioner(DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(),
                               false, &DisplayController);
DisplayController.setMouseCursor(CursorName::CursorPointerShadowed);

auto & status = mouse->status();                  // updated in the background
printf("x = %d y = %d\n", status.X, status.Y);
```

When the `createAbsolutePositionsQueue` parameter is true, each change of position or buttons is also queued
and can be read with Mouse::getNextStatus().

uiApp sets up the absolute positioner by itself: GUI applications do not need any of the code above.


# Bluetooth keyboard and mouse {#input_bluetooth}

Bluetooth LE (HID over GATT) keyboards, mice and keyboards with touchpad can replace the PS/2 devices. The
application code does not change: PS2Controller::begin() turns the two ports into *virtual ports*, and
fabgl::Keyboard and fabgl::Mouse receive the same data they get from PS/2 devices (scancode set 2, IntelliMouse
packets, replies to their commands). fabgl::BLEHIDHost converts the HID reports of the Bluetooth devices, and the
emulators fabgl::PS2VirtualKeyboard and fabgl::PS2VirtualMouse add what PS/2 devices do by themselves, such as the
typematic repeat. PS/2 and Bluetooth devices can't be used at the same time.

Bluetooth input is a build option. Add `components/fabgl/sdkconfig.bluetooth` (NimBLE as central with bonding, and
the Kconfig option `CONFIG_FABGL_BLUETOOTH_INPUT`) after the project defaults, starting from a new sdkconfig:

```sh
rm sdkconfig
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;<path to components/fabgl>/sdkconfig.bluetooth" build flash
```

The apps @ref app_BTKeyboardScanCodes "BTKeyboardScanCodes" and @ref app_BTMouseStudio "BTMouseStudio"
have Bluetooth input enabled in their `sdkconfig.defaults` (the settings of `sdkconfig.bluetooth` copied there).

PS2Controller::setBluetoothInput() selects the input at runtime, before PS2Controller::begin() (NimBLE must be
configured anyway).

PS2Controller::setBluetoothFallback() lets the board decide at boot: PS2Controller::begin(PS2Preset, KbdMode) first
configures the PS/2 ports and switches to Bluetooth only when no PS/2 device of the preset answers. Configure NimBLE
as in `sdkconfig.bluetooth` but without `CONFIG_FABGL_BLUETOOTH_INPUT`. When a PS/2 device is found the memory
reserved by the Bluetooth controller is given back to the heap. Without PS/2 devices the detection waits for the
keyboard and mouse reset timeouts (two attempts each, short acknowledge timeout while probing): Bluetooth starts
about 2.5 seconds after begin().
@ref app_GraphicalUserInterface "GraphicalUserInterface" works this way (`sdkconfig.defaults.esp32`):

```cpp
PS2Controller.setBluetoothFallback(true);
PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);
printf("input: %s\n", PS2Controller.bluetoothInput() ? "Bluetooth" : "PS/2");
```

Pairing: put the keyboard or mouse in pairing mode. FabGL scans, connects the first HID device that advertises
in pairing mode, pairs it (Just Works, no passkey) and saves the keys in NVS. Bonded devices reconnect by
themselves when they are turned on or a key is pressed. A keyboard and a separate mouse can be connected at the
same time; a keyboard with touchpad is a single device. BLEHIDHost::forgetDevices() removes the bonds.

Notes:
- Keyboard::isKeyboardAvailable() and Mouse::isMouseAvailable() are true even before a device connects: the
  emulators always answer.
- Movements are converted to the PS/2 resolution set with Mouse::setResolution() (default 4 counts/mm), assuming
  16 counts/mm for the Bluetooth device: PS2VirtualMouse::setHIDResolution() adjusts it (PS2Controller::virtualMouse()).
- Keyboard LEDs are sent to the keyboard as HID output reports (many compact keyboards don't have status LEDs).
- Bluetooth needs about 86 KB of internal RAM (measured: 53 KB reserved at boot by the controller and the stack,
  33 KB allocated by NimBLE with a device connected), and the largest free block drops from 176 KB to 107 KB. The
  VGA frame buffers live in internal RAM too: with Bluetooth a 640x480 16 colors screen gets only about half of its
  lines (check `getViewPortHeight()`), use a smaller resolution such as 512x384, or put the frame buffer in PSRAM
  (see @ref display_psram).
- fabgl::BLEMIDI and Bluetooth input can't run together (both own the NimBLE host).


# Game controllers {#input_games}

fabgl::GameController gives games the same interface for every input device: isLeft(), isRight(), isUp(),
isDown(), isButtonA(), isButtonB() and, for relative devices, getDX() / getDY(). Call update() before reading.

| Class | Device |
|---|---|
| fabgl::GameControllerKeys | keyboard: one virtual key per direction and button (PS/2 or Bluetooth) |
| fabgl::GameControllerJoystick | GPIOs, active high with the internal pull-down |
| fabgl::GameControllerMouse | mouse: relative movements (mode RelativePos), left button = A, right button = B |
| fabgl::GameController | no device ("no player") when created with GameControllerMode::None |

```cpp
PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);

GameControllerKeys  arrows(1, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_SPACE, VK_ESCAPE);
GameControllerMouse mouse(2);                   // after PS2Controller.begin()
GameController *    controllers[] = { &arrows, &mouse };

for (auto c : controllers) {
  c->update();
  if (c->mode == GameControllerMode::RelativePos)
    paddleX += c->getDX();
  else if (c->isLeft())
    paddleX -= 4;
  else if (c->isRight())
    paddleX += 4;
}
```

`active` says whether the device was found (keyboard or mouse present). See @ref app_ClassicRacer (each player
picks a controller in the menu) and @ref app_ElMuro.


# Touch screen {#input_touch}

fabgl::FT6336 reads the FT6336U capacitive touch controller (I2C, up to two touch points), found next to
many TFT panels (tested on the Freenove ESP32-S3 Display FNK0104S, whose pins are the defaults). A task polls the controller every 16 ms while the INT line says the
screen is touched. FT6336::setTransform() maps the native panel coordinates to the display orientation: with a
TFT controller the calibrated mapping of the board is used.

The touch screen can drive the mouse: FT6336::attachMouse() moves the pointer to the touched point and presses the
left button while the finger is down (Mouse::setAbsoluteStatus()), so the GUI controls work without changes. On
ESP32-S3 the mouse is the virtual one of PS2Controller (see @ref input_bluetooth): it exists even when no Bluetooth
device is used.

```cpp
fabgl::TFT16Controller DisplayController;
fabgl::PS2Controller   PS2Controller;
fabgl::FT6336          Touch;

void app_main()
{
  PS2Controller.begin();
  DisplayController.begin();
  DisplayController.setResolution(TFT_480x320);
  if (Touch.begin()) {                            // FT6336Config::FreenoveFNK0104() pins
    Touch.setTransform(&DisplayController);
    Touch.attachMouse(PS2Controller.mouse());
  }
  ...
}
```

With a fabgl::Display16Controller the same is one call: `fabgl::beginTouchScreen(&DisplayController)` (see
@ref display_16).

Without a mouse, FT6336::touched() and FT6336::touches() return the current touch points.

Multitouch: FT6336::onTouch receives a fabgl::TouchEvent for every finger (Down, Move, Up, finger slot 0 or 1 kept
from Down to Up). On Down the handler can set TouchEvent::claim: a claimed finger never drives the mouse, the mouse
follows the first unclaimed finger. The delegate runs in the touch task: post the event to the uiApp task
(uiApp::postEvent() with UIEVT_USER). uiPianoKeyboard::touchPress() and uiPianoKeyboard::touchRelease() play the keys
under the fingers (glissando included). `fabgl::touchScreen()` returns the controller started by beginTouchScreen().
@ref app_Synth claims the fingers that touch its piano, so two fingers play two notes, or one holds a note while the
other turns a knob:

```cpp
if (auto touch = fabgl::touchScreen()) {
  fabgl::Rect piano = pianoKeyboard->rect(fabgl::uiOrigin::Screen);
  touch->onTouch = [&, piano](fabgl::TouchEvent & e) {
    if (e.type == fabgl::TouchEventType::Down)
      e.claim = piano.contains(e.X, e.Y);
    if (e.claim) {
      // post e to the application (UIEVT_USER), which calls:
      //   Up:         pianoKeyboard->touchRelease(e.finger)
      //   Down, Move: pianoKeyboard->touchPress(e.finger, e.X, e.Y)
    }
  };
}
```
 The controller shares
I2C bus 0 with the ES8311 codec of the board: both get it from fabgl::I2C::shared(). A touch screen has no right
button and no wheel: apps for both VGA and TFT offer another way for those actions (see @ref app_DrumMachine).
Apps with touch: @ref app_TFTTest (command `o`), @ref app_Synth, @ref app_DrumMachine.
