# BTKeyboardScanCodes

Diagnostic tool that shows the **raw scancodes** of a **Bluetooth LE keyboard**, the Bluetooth version of
[KeyboardScanCodes](../KeyboardScanCodes/README.md).

The application code is the same as with a PS/2 keyboard: Bluetooth input is enabled in `sdkconfig.defaults`
(`CONFIG_FABGL_BLUETOOTH_INPUT` and the NimBLE settings), and `fabgl::PS2Controller` turns the PS/2 port into a
virtual port fed by the keyboard emulator, which converts the HID reports of the Bluetooth keyboard into PS/2
scancode set 2. Every key event is printed in hexadecimal, one per line, on the VGA screen (80x34 text mode) and
on the serial console. A Bluetooth LE gamepad can be connected too: its state is printed when it changes.

## What it demonstrates

- Bluetooth LE (HID over GATT) keyboards through the unchanged `fabgl::PS2Controller` / `fabgl::Keyboard` API
- `fabgl::BLEHIDHost`: automatic pairing and reconnection, `connectedDevices()`, `forgetDevices()`
- Bluetooth LE gamepads: `BLEHIDHost::setGamepadEnabled()`, `BLEHIDHost::getGamepadState()`
- The PS/2 keyboard emulator: make/break codes, `E0` extended keys, typematic repeat, replies to the keyboard
  commands (identification, reset, scancode set, LEDs)
- `fabgl::VGATextController` with a `fabgl::Terminal`, `fabgl::UARTStream` for the serial commands

## Hardware

- VGA output (default pins)
- A Bluetooth LE keyboard (a keyboard with touchpad works too). Bluetooth Classic (BR/EDR) keyboards are not
  supported.
- Optional: a Bluetooth LE gamepad (for example an Xbox Wireless Controller with Bluetooth LE firmware)
- USB serial connection (115200 baud) to send commands

## Usage

Put the keyboard in pairing mode (usually by holding its connect key until the LED blinks): it is paired and
connected automatically, and the log shows `BLEHID: ... ready: keyboard`. The pairing is saved, so the keyboard
reconnects by itself at the next boot (press a key to wake it up).

Open a serial monitor on the board port (for example `idf.py -p PORT monitor`) and type one of these
single-character commands (no Enter needed):

| Key | Command |
|---|---|
| `h` | Print the help, chip info, connected Bluetooth devices, gamepad and keyboard identification |
| `q` | Select scancode set 1 |
| `w` | Select scancode set 2 |
| `l` | Test the keyboard LEDs (cycles through all 8 combinations, one per second, then turns them off) |
| `r` | Reset the keyboard (emulator) and print its identification |
| `f` | Forget the paired devices (they must be paired again) |

Then press keys on the keyboard: pressing and releasing `A` prints `1C` and `F0 1C`. Holding a key repeats its
make code (500 ms delay, about 11 per second). Many compact Bluetooth keyboards have no status LEDs: the `l`
command is sent to them anyway.

Gamepad: put it in pairing mode (the log shows `BLEHID: ... ready: gamepad`). Every change is printed as one line
with the left and right sticks (-32767..32767), the triggers (0..32767), the D-pad, the pressed buttons as a
bit mask (bit 0 = HID button 1) and Home/Back. Use it to find the button numbers of your gamepad for
`fabgl::GameControllerBLE`. The keyboard and the gamepad take the two Bluetooth connections of `sdkconfig.defaults`.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.
Bluetooth takes about 86 KB of internal RAM: see "Bluetooth keyboard and mouse" in the User Guide.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#BTKeyboardScanCodes).

### ESP32-S3

The app also builds for ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q). There is no VGA
output on ESP32-S3: the scancodes are printed only on the serial console. `sdkconfig.defaults.esp32s3` (applied
automatically for this target) writes the console to UART0 (the USB-UART chip of the FNK0115Q) and to the
USB-Serial/JTAG port (the native USB of the FNK0104S; commands are read from it when a USB host is connected) and
enables the octal PSRAM. Select the target in the build command (see
[ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)):

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32.
