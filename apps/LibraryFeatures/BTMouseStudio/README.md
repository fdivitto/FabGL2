# BTMouseStudio

Diagnostic tool for a **Bluetooth LE mouse or touchpad**, the Bluetooth version of
[MouseStudio](../MouseStudio/README.md). It has no video output: everything is printed on the serial console.

The application code is the same as with a PS/2 mouse: Bluetooth input is enabled in `sdkconfig.defaults`
(`CONFIG_FABGL_BLUETOOTH_INPUT` and the NimBLE settings), and `fabgl::PS2Controller` turns the PS/2 ports into
virtual ports fed by the mouse emulator, which converts the HID reports into PS/2 IntelliMouse packets.

## What it demonstrates

- Bluetooth LE (HID over GATT) mice and touchpads through the unchanged `fabgl::PS2Controller` / `fabgl::Mouse` API
- `fabgl::BLEHIDHost`: automatic pairing and reconnection, `connectedDevices()`, `forgetDevices()`
- The PS/2 mouse emulator: IntelliMouse detection (scroll wheel), sample rate, resolution (the HID movements are
  converted to the selected resolution) and scaling commands

## Hardware

- A Bluetooth LE mouse, or a Bluetooth LE keyboard with touchpad. Bluetooth Classic (BR/EDR) devices are not
  supported.
- USB serial connection (115200 baud)

## Usage

Put the mouse in pairing mode: it is paired and connected automatically (the log shows `BLEHID: ... ready: mouse`).
The pairing is saved, so the mouse reconnects by itself at the next boot.

Open a serial monitor on the board port (for example `idf.py -p PORT monitor`). Move the mouse and press its
buttons:

```
deltaX = 3  deltaY = -1  deltaZ = 0  leftBtn = 0  midBtn = 0  rightBtn = 0
```

Commands (single characters typed in the serial monitor):

| Key | Command |
|---|---|
| `h` | Print the help, chip info, connected Bluetooth devices and device identification |
| `r` | Reset the mouse (emulator) |
| `s` | Next sample rate: 10, 20, 40, 60, 80, 100, 200 samples/s (cyclic, default 100) |
| `e` | Next resolution: 1, 2, 4, 8 counts/mm (cyclic, default 4): changes the speed of the movements |
| `c` | Toggle scaling 1:1 / 1:2 |
| `f` | Forget the paired devices (they must be paired again) |

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.
Bluetooth takes about 86 KB of internal RAM: see "Bluetooth keyboard and mouse" in the User Guide.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#BTMouseStudio).
