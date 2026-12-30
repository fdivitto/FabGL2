# NetworkTerminal

A **WiFi network terminal** with a small command shell: scan and connect to WiFi networks, ping hosts and open
**SSH** and **telnet** sessions to remote computers, BBSes and servers. It runs in the VGA text mode (80x34, 16 colors), or on the
TFT display of the ESP32-S3 boards with 65536 colors.

At startup it runs `info`, `keyb us` and `scan` automatically, then shows the `>` prompt.

## Screenshots

| | |
|:---:|:---:|
| ![Startup: the info command](screenshots/networkterminal_1.webp)<br>Startup: the info command | ![Connected to the WiFi network: info shows SSID and IP address, then ping](screenshots/networkterminal_2.webp)<br>Connected to the WiFi network: info shows SSID and IP address, then ping |
| ![ASCII art received in a telnet session](screenshots/networkterminal_3.webp)<br>ASCII art received in a telnet session |  |

## Commands

| Command | Description |
|---|---|
| `help` | Shows the list of commands |
| `info` | Shows screen and terminal size, free memory, WiFi SSID and IP address |
| `scan` | Scans the WiFi networks: SSID, signal strength (dBm), channel and encryption |
| `wifi SSID [PASSWORD]` | Connects to a WiFi network and saves it. Without the password asks for it, without showing it: press just `Enter` for open networks, `Ctrl+C` to cancel. Example: `wifi MyWifi` |
| `wifi` | Connects to the saved network, also when it was configured in another FabGL app |
| `telnet HOST [PORT]` | Opens a telnet session with HOST (IP address or host name), default port 23. Example: `telnet towel.blinkenlights.nl` |
| `ssh [USER@]HOST [PORT]` | Opens a secure shell with HOST, default port 22. Example: `ssh pi@192.168.1.10` |
| `sshkey` | Shows the public key of this terminal, to log in without password |
| `ping HOST` | Pings HOST every second until `Ctrl+C` is pressed, then prints the statistics. Example: `ping 8.8.8.8` |
| `keyb LAYOUT` | Sets the keyboard layout: `us`, `uk`, `de`, `it`, `es`, `fr`, `be`, `no` |
| `reboot` | Restarts the board |

The command line supports editing with the arrow keys, `Home`, `End`, `Backspace` and `Delete`
(`fabgl::LineEditor`). The up and down arrow keys recall the previous commands, like in a Unix shell: the last 32 are kept
until the board is switched off or restarted.

During a telnet session every key is sent to the remote host. The session ends (and the prompt comes back) when the
remote host closes the connection. The terminal reports itself as `wsvt25` with a 80x34 window size
(as `xterm-256color` on ESP32-S3).

## SSH

`ssh` uses [FabSSH](https://github.com/fdivitto/FabSSH), an SSH client library for ESP-IDF downloaded automatically by the
build.

- The first time the fingerprint of the server is shown: type `yes` to accept it. It is saved in the flash, and if it
  changes a warning appears, because someone may be intercepting the connection.
- The password is not shown and not saved. `Ctrl+C` cancels.
- To log in without password, type `sshkey` (after `wifi`) and add the line it shows to the file `~/.ssh/authorized_keys` of
  the server. The line is also sent to the serial port, where it can be copied. The private key is created
  the first time and stays in the flash, not encrypted: anyone who has the board can use it.
- The session ends with the remote shell (`exit`). A lost connection is closed after about two minutes.
- The terminal doesn't support UTF-8: the app asks the server for plain ASCII text (`LC_CTYPE=C`), but some servers ignore it.
- The command is not available in the FabGL Emulator.

## What it demonstrates

- `fabgl::Terminal` in local mode + `fabgl::LineEditor` to build a command line interface
- `fabgl::WiFiScanner`, `fabgl::WiFiManager`, `fabgl::TCPClient` (telnet with basic option negotiation),
  `fabgl::ICMP` (ping)
- `fabssh::Session`, `fabssh::Channel` and `fabssh::NVSKnownHosts` (SSH), from the FabSSH component
- `fabgl::VGATextController`: the text mode leaves most of the RAM free for WiFi

## Hardware

- VGA output (default pins)
- PS/2 keyboard on port 0 (CLK = GPIO33, DATA = GPIO32)

## ESP32-S3

The app also runs on ESP32-S3 boards with a TFT display. It is tested on the Freenove ESP32-S3 Display FNK0104S
(480x320); the Freenove FNK0115 (800x480) uses the same firmware, but it is not tested yet.

- The terminal has 80x26 characters on 480x320 (font 6x12), and the largest font with at least 80x25 characters on
  bigger displays.
- `fabgl::TFTController` shows 65536 colors: the programs of the remote computer can use the 256 color and 24 bit color
  sequences. The terminal reports itself as `xterm-256color`.
- The keyboard is a Bluetooth LE one: put it in pairing mode the first time.
- Select the target in the build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)).

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#NetworkTerminal).
