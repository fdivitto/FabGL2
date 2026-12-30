# Input/Output

Terminals, files and network: serial and telnet terminals, a file manager for SD card and SPIFFS, WiFi and HTTP/HTTPS downloads.

Every folder here is a standalone ESP-IDF project with its own README (usage, keys, required hardware).

| App | Description | Uses |
|---|---|---|
| [AnsiTerminal](AnsiTerminal) | Serial VT/ANSI terminal with on-screen configuration (emulations, fonts, resolutions, serial parameters), 256 and true color sequences | - |
| [FileBrowser](FileBrowser) | File manager for SPIFFS and SD card (dark theme), with WiFi setup and HTTP/HTTPS downloads | SD card (optional), WiFi |
| [NetworkTerminal](NetworkTerminal) | WiFi command shell with SSH and telnet clients, ping and network scan | WiFi |

These apps connect the ESP32 to other computers and to storage:

- AnsiTerminal turns the board into a serial VT/ANSI terminal (`Terminal` + `SerialPort`), with an on-screen
  configuration dialog. On ESP32-S3 it uses the 65536 colors of the TFT display and can work through USB. BASIC programs that use its graphics and sound escape sequences are in
  [Extras/Terminal BASIC Programs](../../Extras/Terminal%20BASIC%20Programs).
- NetworkTerminal is a WiFi command shell (`LineEditor`, `WiFiScanner`, `TCPClient`, `ICMP`) with telnet, ping and SSH
  ([FabSSH](https://github.com/fdivitto/FabSSH) library).
- FileBrowser manages the SD card and the SPIFFS partition (`FileBrowser`, `uiFileBrowser`) and downloads files over
  HTTP/HTTPS (`HTTPRequest`).

The apps that use WiFi and HTTPS together with a VGA frame buffer need the memory settings of their
`sdkconfig.defaults` (lwIP task on CPU 0, mbedTLS dynamic buffers): copy them into your own projects.

See [the list of all the apps](../README.md) and [Building the apps](../../README.md#building-the-apps) in the main README.
