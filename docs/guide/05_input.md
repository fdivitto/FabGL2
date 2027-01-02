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

## Mouse restarts {#input_mouse_recovery}

A PS/2 mouse that restarts by itself (plugged in again, or reset by a dip of the 5V supply) comes back with data
reporting disabled and stays silent until it is initialized again. The radio calibration of WiFi and Bluetooth draws
a current peak that may cause such a dip on some boards and mice. The library handles both cases:

- the mouse task recognizes the self test result (`AA 00`) that a restarted mouse sends and calls Mouse::reset();
- after starting the radio (fabgl::WiFiScanner, fabgl::WiFiConnection, fabgl::BLEMIDI, fabgl::BLEHIDHost) the
  library calls PS2Controller::recoverMouse(): one second later the mouse task asks the mouse for its status
  (Mouse::recover()) and initializes it again when reporting is disabled or the mouse doesn't answer.

An application that starts the radio by itself, or does something else that may restart the mouse, can call
`PS2Controller::recoverMouse()` too. After a restart the resolution and the scaling go back to the mouse defaults.
A capacitor on the 5V line of the PS/2 connectors (for example 100 uF) removes the cause.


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

## Bluetooth gamepads {#input_bluetooth_gamepad}

BLEHIDHost also reads Bluetooth LE gamepads and joysticks (HID Game Pad or Joystick, for example the Xbox Wireless
Controller with its Bluetooth LE firmware). They are opt-in: call BLEHIDHost::setGamepadEnabled(true) before
PS2Controller::begin(), or create a fabgl::GameControllerBLE (see @ref input_games), which enables them. Put the
gamepad in pairing mode the first time; like keyboards and mice it is bonded and reconnects by itself. Without the
option a gamepad in pairing mode is not connected.

```cpp
fabgl::BLEHIDHost::setGamepadEnabled(true);
PS2Controller.begin(PS2Preset::KeyboardPort0, KbdMode::GenerateVirtualKeys);
...
fabgl::BLEGamepadState gp;
if (fabgl::BLEHIDHost::getGamepadState(&gp)) {
  // gp.x, gp.y: left stick (-32767..32767), gp.dpad: GamepadUp/Down/Left/Right, gp.buttons: bit 0 = button 1
}
```

fabgl::BLEGamepadState holds both sticks, the two triggers, the D-pad (hat switch or D-pad usages), buttons 1..32
and the Home / Back buttons (consumer AC Home / AC Back). The right stick is read from the Z/Rz axes (the triggers
then come from Rx/Ry or from the Brake/Accelerator usages) or, when the gamepad has no Z/Rz, from Rx/Ry. Button
numbers are those of the HID descriptor: their position on the gamepad depends on the model (the
@ref app_BTKeyboardScanCodes "BTKeyboardScanCodes" app prints the state, useful to find them). Only the first
gamepad is read.

Connections: the gamepad takes one of the `CONFIG_BT_NIMBLE_MAX_CONNECTIONS` connections (2 in
`sdkconfig.bluetooth`). A keyboard and a gamepad fit; a keyboard, a mouse and a gamepad need 3
(`CONFIG_BT_NIMBLE_MAX_CONNECTIONS=3` and `CONFIG_BTDM_CTRL_BLE_MAX_CONN=3`, more internal RAM).

With the PS/2 ports the gamepad can still use Bluetooth: with PS2Controller::setBluetoothFallback() and gamepads
enabled, begin() starts the Bluetooth host for the gamepad when PS/2 devices are found (instead of giving back the
Bluetooth memory); with plain PS/2 input call BLEHIDHost::begin() after PS2Controller::begin(). NimBLE must be
configured as in `sdkconfig.bluetooth`, without `CONFIG_FABGL_BLUETOOTH_INPUT`.


# Game controllers {#input_games}

fabgl::GameController gives games the same interface for every input device: isLeft(), isRight(), isUp(),
isDown(), isButtonA(), isButtonB() and, for relative devices, getDX() / getDY(). Call update() before reading.

| Class | Device |
|---|---|
| fabgl::GameControllerKeys | keyboard: one virtual key per direction and button (PS/2 or Bluetooth) |
| fabgl::GameControllerJoystick | GPIOs, active high with the internal pull-down |
| fabgl::GameControllerMouse | mouse: relative movements (mode RelativePos), left button = A, right button = B |
| fabgl::GameControllerBLE | Bluetooth LE gamepad: D-pad or left stick, buttons A and B chosen by HID number (see @ref input_bluetooth_gamepad) |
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

`active` says whether the device was found (keyboard or mouse present, Bluetooth gamepad connected: updated by
GameControllerBLE::update()). See @ref app_ClassicRacer (each player
picks a controller in the menu) and @ref app_ElMuro.


# Touch screen {#input_touch}

fabgl::TouchScreen is the base of the capacitive touch controllers (I2C, up to two touch points):
- fabgl::FT6336 (FT6336U, Freenove ESP32-S3 Display FNK0104S): a task polls it every 16 ms while the INT line says
  the screen is touched;
- fabgl::GT911 (Freenove FNK0115Q, 800x480): polled every 16 ms (on that board its INT pin is also the I2S word
  select of the amplifier).

fabgl::TouchScreenConfig gives the pins (TouchScreenConfig::board() = those of the board detected by fabgl::Board).
TouchScreen::setTransform() maps the native panel coordinates to the display: with a TFT controller the calibrated
mapping of the board is used. fabgl::beginTouchScreen() creates the controller of the board.

## Touch GUI (pointer-less) {#input_touch_gui}

A uiApp takes the fingers of the touch screen started by fabgl::beginTouchScreen() (or set with
uiApp::setTouchScreen()): there is no pointer to move, each finger works the control it touches.

- A finger that touches a *touchable* window (uiWindowProps::touchable) belongs to it until it leaves the screen,
  even when it slides outside. The window gets UIEVT_TOUCHDOWN, UIEVT_TOUCHMOVE and UIEVT_TOUCHUP
  (uiEvent::params.touch: window coordinates, finger slot, double tap on down, duration on up). Two fingers work two
  controls at the same time: two notes, a note and a knob, two pads, two faders.
- Touchable controls: uiKnob (drag up/right or down/left from where it was touched, the value never jumps; double tap
  = default), uiFader (the cap moves by the distance the finger slides; double tap = default), uiPad (pressed while a
  finger holds it), uiStepGrid (tap toggles, slide paints, long press on a full cell changes its value, long press on
  a label = right click), uiPianoKeyboard (a key per finger, glissando).
- The first finger that touches any other window (buttons, lists, combo boxes, dialogs) acts as the mouse left
  button, so every control works. A modal window accepts only its own controls.
- The mouse pointer is hidden while the touch screen is used and comes back when a mouse moves (uiApp::isPointerHidden(),
  uiApp::setMouseCursor()).

An application window becomes touchable with `windowProps().touchable = true` and handles the three events in its
processEvent().

Limit of the FT6336U panels (seen on the FNK0104): two fingers on the same line of the panel sensor (in landscape: about
the same horizontal position, one above the other) are reported as one touch, whose position slides toward the finger
that moves, plus short "ghost" points. The second finger is lost: a note on the piano and a knob straight above it
can't be used together. Fingers about 50 pixels apart horizontally are tracked separately.

## Touch screen as mouse {#input_touch_mouse}

Without a uiApp the touch screen can drive the mouse: TouchScreen::attachMouse() moves the pointer to the touched point and
presses the left button while the finger is down (Mouse::setAbsoluteStatus()), so every Mouse user works with it. On
ESP32-S3 the mouse is the virtual one of PS2Controller (see @ref input_bluetooth): it exists even when no Bluetooth
device is used. While a uiApp runs it takes the fingers instead (TouchScreen::attachApp()).

```cpp
fabgl::TFT16Controller DisplayController;
fabgl::PS2Controller   PS2Controller;
fabgl::FT6336          Touch;

void app_main()
{
  PS2Controller.begin();
  DisplayController.begin();
  DisplayController.setResolution(TFT_480x320);
  if (Touch.begin()) {                            // TouchScreenConfig::FreenoveFNK0104() pins
    Touch.setTransform(&DisplayController);
    Touch.attachMouse(PS2Controller.mouse());
  }
  ...
}
```

With a fabgl::Display16Controller the same is one call: `fabgl::beginTouchScreen(&DisplayController)` (see
@ref display_16).

Without a mouse, TouchScreen::touched() and TouchScreen::touches() return the current touch points.

Raw fingers: TouchScreen::onTouch receives a fabgl::TouchEvent for every finger (Down, Move, Up, finger slot 0 or 1 kept
from Down to Up), in the touch task. On Down the handler can set TouchEvent::claim: a claimed finger never reaches the
uiApp or the mouse, the application handles it (post it to the uiApp task with uiApp::postEvent() and UIEVT_USER).
`fabgl::touchScreen()` returns the controller started by beginTouchScreen(). Most applications don't need this: the
touchable controls get their fingers from uiApp.

On the FNK0104S the controller shares I2C bus 0 with the ES8311 codec: both get it from fabgl::I2C::shared(). A touch
screen has no right button and no wheel: the touchable controls use long presses and double taps instead (see
@ref app_GraphicalUserInterface).
Apps with touch: @ref app_TFTTest (command `o`), @ref app_Synth, @ref app_DrumMachine, @ref app_ChordFinder, @ref app_SoundScope, @ref app_SongPlayer (more fingers at a time: the faders of the mixer).
