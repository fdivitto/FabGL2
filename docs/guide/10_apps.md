Apps {#guide_apps}
====

The `apps/` folder contains complete ESP-IDF projects built with the library, grouped by category: emulators of retro
computers, games, musical instruments, terminals and file tools, and small programs that show one feature of the
library at a time. Each app has its own page with its purpose, what it demonstrates, the required hardware and how to
use it (commands, keys, disk images...). The page of each app ends with its source code.

To try an app without building it, install it from the browser with the
<a href="flasher/index.html">FabGL2 Web Flasher</a> (Chrome or Edge on a desktop computer, Web Serial): connect the
board with a USB cable, pick the app and press Install. The ESP32 images use the pins of the TTGO VGA32, the ESP32-S3
images run on the Freenove ESP32-S3 Display boards (FNK0104S, FNK0115Q).

| Category | Folder | Apps |
|---|---|---|
| @ref apps_emulators "Emulators" | `apps/Emulators` | @ref app_Altair8800 "Altair8800", @ref app_AppleII "AppleII", @ref app_AtariST "AtariST", @ref app_CPC464 "CPC464", @ref app_CHIP8 "CHIP8", @ref app_MacEmulator "MacEmulator", @ref app_MSX "MSX", @ref app_MultitaskingCPM "MultitaskingCPM", @ref app_PCEmulator "PCEmulator", @ref app_VIC20 "VIC20", @ref app_ZXSpectrum "ZXSpectrum" |
| @ref apps_games "Games" | `apps/Games` | @ref app_ClassicRacer "ClassicRacer", @ref app_ElMuro "ElMuro", @ref app_Freedoom "Freedoom", @ref app_SpaceInvaders "SpaceInvaders" |
| @ref apps_music "Music" | `apps/Music` | @ref app_ChordFinder "ChordFinder", @ref app_DrumMachine "DrumMachine", @ref app_SongPlayer "SongPlayer", @ref app_Songs "Songs", @ref app_SoundChipSimulator "SoundChipSimulator", @ref app_SoundScope "SoundScope", @ref app_Synth "Synth" |
| @ref apps_inputoutput "Input/Output" | `apps/InputOutput` | @ref app_AnsiTerminal "AnsiTerminal", @ref app_FileBrowser "FileBrowser", @ref app_NetworkTerminal "NetworkTerminal" |
| @ref apps_libraryfeatures "Library features" | `apps/LibraryFeatures` | @ref app_Audio "Audio", @ref app_BTKeyboardScanCodes "BTKeyboardScanCodes", @ref app_BTMouseStudio "BTMouseStudio", @ref app_CollisionDetection "CollisionDetection", @ref app_CompositeBaseExample "CompositeBaseExample", @ref app_DirectVGA "DirectVGA", @ref app_DoubleBuffer "DoubleBuffer", @ref app_GraphicalUserInterface "GraphicalUserInterface", @ref app_HardwareTest "HardwareTest", @ref app_InputBox "InputBox", @ref app_KeyboardScanCodes "KeyboardScanCodes", @ref app_KeyboardVirtualKeys "KeyboardVirtualKeys", @ref app_LoopbackTerminal "LoopbackTerminal", @ref app_ModelineStudio "ModelineStudio", @ref app_MouseOnScreen "MouseOnScreen", @ref app_MouseStudio "MouseStudio", @ref app_SimpleTerminalOut "SimpleTerminalOut", @ref app_SimpleTextTerminalOut "SimpleTextTerminalOut", @ref app_Sprites "Sprites", @ref app_TerminalCharSet "TerminalCharSet", @ref app_TFTTest "TFTTest", @ref app_TouchUI "TouchUI" |
| @ref apps_developing "Developing" | `apps/Developing` | @ref app_CPUSimulator "CPUSimulator", @ref app_FabBASIC "FabBASIC", @ref app_FabBASICRunner "FabBASICRunner" |


# Building the apps {#apps_build}

Every folder under `apps/` that contains an `sdkconfig.defaults` file is a standalone ESP-IDF project
(ESP-IDF 6.1 or newer), at `apps/<Category>/<Name>` (an app with more versions, for example for different displays
or input devices, may have one more level: `apps/<Category>/<Name>/<Version>`):

```
. $IDF_PATH/export.sh
cd apps/Games/SpaceInvaders
idf.py build flash monitor
```

Each app takes the library from its `main/idf_component.yml`: inside the repository `override_path` selects the
local `components/fabgl`. To build an app copied outside the repository, remove the `override_path` line (the
component is then downloaded from the ESP Component Registry) or change it to the path of your `components/fabgl`.
An app can also be created directly from the registry (the registry calls them examples):

```
idf.py create-project-from-example "fdivitto/fabgl:SpaceInvaders"
```

To build or clean several apps at once:

```
tools/build_apps.sh                # all apps
tools/build_apps.sh Emulators/     # the apps of one category
tools/clean_apps.sh                # remove the build output of all apps
```

## ESP32 or ESP32-S3 {#apps_build_s3}

The chip an app is built for is the ESP-IDF *target*; display, input and sound follow from it (see
@ref start_esp32s3). The `sdkconfig.defaults` of every app sets `CONFIG_IDF_TARGET="esp32"`, so a plain
`idf.py build flash` builds for the classic ESP32 (VGA, PS/2, DAC: TTGO VGA32, Olimex ESP32-SBC-FabGL...).

The apps with a `sdkconfig.defaults.esp32s3` file also run on ESP32-S3 boards with a TFT, touch screen,
I2S audio, SD card and Bluetooth LE keyboard and mouse. They are tested on the Freenove ESP32-S3 Display FNK0104S (built-in 4"
480x320 touch display, ES8311 codec) and FNK0115Q (5" 800x480 RGB touch panel, NS4168 amplifier): the same build runs on
both, the board is detected at startup (fabgl::Board) and its pins are the defaults, as the TTGO VGA32 pins are the ESP32 defaults:
@ref app_TFTTest, @ref app_ChordFinder and @ref app_SoundScope (ESP32-S3 only),
@ref app_GraphicalUserInterface, @ref app_TouchUI, @ref app_FileBrowser, @ref app_BTKeyboardScanCodes, @ref app_MacEmulator, @ref app_PCEmulator, @ref app_ZXSpectrum, @ref app_MSX, @ref app_CHIP8,
@ref app_Synth, @ref app_DrumMachine, @ref app_SongPlayer and @ref app_FabBASIC. ChordFinder and SoundScope need a microphone: the FNK0104S
has it, the FNK0115Q needs an external one (not tested). @ref app_AppleII, @ref app_AtariST, @ref app_CPC464, @ref app_VIC20, @ref app_Freedoom, @ref app_FabBASICRunner, @ref app_CPUSimulator, @ref app_AnsiTerminal, @ref app_NetworkTerminal, @ref app_Altair8800, @ref app_MultitaskingCPM and @ref app_SpaceInvaders
run on ESP32-S3 too: they are tested only on the FNK0104S. With the `esp32s3` target ESP-IDF applies `sdkconfig.defaults` and then
`sdkconfig.defaults.esp32s3`. Select the target in the same command that builds and flashes, inside the app folder:

```
idf.py set-target esp32s3 build flash      # ESP32-S3 (TFT)
idf.py set-target esp32 build flash        # classic ESP32 (VGA, PS/2)
```

Changing the target recreates `build/` and `sdkconfig` from the defaults of the new target; after that a plain
`idf.py build flash` keeps the selected target. The other apps build only for the classic ESP32;
`tools/build_apps.sh` builds each app for the target of its `sdkconfig.defaults`.

Some apps ship a `partitions.csv` file (larger application partition, SPIFFS partition for files): it is used
automatically by `idf.py`.

Default pins (as on the TTGO VGA32 board), used by all the apps:

| Signal | GPIO |
|---|---|
| VGA Red (MSB, LSB) | 22, 21 |
| VGA Green (MSB, LSB) | 19, 18 |
| VGA Blue (MSB, LSB) | 5, 4 |
| VGA HSync, VSync | 23, 15 |
| PS/2 port 0 (keyboard) CLK, DATA | 33, 32 |
| PS/2 port 1 (mouse) CLK, DATA | 26, 27 |
| Audio output (DAC) | 25 (23 with composite video, sigma-delta) |
| Composite video output | 25 |

The "default pins" mentioned in the app pages are the ones of this table.



# Emulators {#apps_emulators}

Retro computers emulated on the ESP32 with the CPU cores and peripheral chips of the library: launchers, disk images on SD card, downloads from the Internet. Folder `apps/Emulators`.

| App | Description |
|---|---|
| @subpage app_Altair8800 "Altair8800" | Altair 8800 emulator (i8080/Z80) running CP/M 1.4, 2.2, 3, Altair BASIC and DOS from the included disk images |
| @subpage app_AppleII "AppleII" | Apple II Plus, IIe and IIe Enhanced emulator (6502/65C02, Disk II, 80 columns, up to 1 MB) with a free ROM and 12 free programs included; disk images (dsk, po, woz...) from the SD card or the Internet, your own ROMs |
| @subpage app_AtariST "AtariST" | Atari ST emulator (68000 faster than the original, YM2149 sound, mouse, color or monochrome monitor) with the free EmuTOS included, original TOS downloaded on request; floppy and hard disk images, MIDI through USB or GPIO (prototype, requires PSRAM) |
| @subpage app_CPC464 "CPC464" | Amstrad CPC 464 emulator (Z80, Gate Array and CRTC emulated microsecond by microsecond, AY-3-8912 sound) starting in Locomotive BASIC, with 17 free games and programs included; CDT/TZX tapes and SNA snapshots from the SD card, the ROM is downloaded on request |
| @subpage app_CHIP8 "CHIP8" | CHIP-8, SUPER-CHIP and XO-CHIP emulator with the 104 public domain programs of the Chip8 Community Archive included, grouped by kind (games, stories, music, demos, tools); BLE gamepad |
| @subpage app_MacEmulator "MacEmulator" | Apple Macintosh 128K/512K/Plus emulator (68000, floppy and hard disk images with disk swap, sound, mouse) running the original System software up to 6.0.8 (requires PSRAM, SD card and a Macintosh ROM image) |
| @subpage app_MSX "MSX" | MSX1 emulator (Z80, TMS9918A video, AY-3-8910 sound) with the free C-BIOS and 7 free games included; cartridge images (plain and MegaROM) from the SD card, optional MSX-BASIC BIOS and cassettes |
| @subpage app_MultitaskingCPM "MultitaskingCPM" | Up to 12 concurrent CP/M 3 compatible Z80 sessions, with WiFi, telnet and ping |
| @subpage app_PCEmulator "PCEmulator" | IBM PC/XT emulator (8086 or 80286, optional 8087/80287 coprocessor, CGA/Hercules or VGA) running DOS, Windows 3.0 and 3.1 (Standard Mode on the 80286), ELKS, GEM... (requires PSRAM and SD card) |
| @subpage app_VIC20 "VIC20" | Commodore VIC-20 emulator with included games, cartridges and Internet downloads |
| @subpage app_ZXSpectrum "ZXSpectrum" | Sinclair ZX Spectrum 48K/128K emulator (Z80, AY-3-8912 sound, Kempston joystick) loading TAP/TZX tapes and SNA/Z80 snapshots from the SD card, Sinclair ROMs and 19 original demos and games included |

# Games {#apps_games}

Complete games: sprites and collision detection, sampled sounds, joystick and mouse input, a game drawn line by line without a frame buffer, and Doom. Folder `apps/Games`.

| App | Description |
|---|---|
| @subpage app_ClassicRacer "ClassicRacer" | Two-player retro racing game (keyboard, mouse or joystick) |
| @subpage app_ElMuro "ElMuro" | Brick-breaker game rendered line by line with `VGADirectController` |
| @subpage app_Freedoom "Freedoom" | Doom (PrBoom engine) with the Freedoom game data: VGA (65536 colors on the TFT displays), keyboard and mouse, sound effects and OPL2 music |
| @subpage app_SpaceInvaders "SpaceInvaders" | Arcade shoot-'em-up game with sprites and sampled sounds |

# Music {#apps_music}

Musical instruments and sound effects built on SoundGenerator: polyphonic synthesizer, drum machine, chord recognition, player of MIDI files and modules, songs and retro sound chip effects. Folder `apps/Music`.

| App | Description |
|---|---|
| @subpage app_ChordFinder "ChordFinder" | Real time chord recognition with the microphone: jazz chord symbols, metronome, chord charts exported to PDF, MusicXML and text, touch interface in four languages (ESP32-S3 only) |
| @subpage app_DrumMachine "DrumMachine" | Sample based drum machine in the LinnDrum / LM Drum style: 16 instruments, faders, 32 step sequencer, song mode, 32 patterns, 8 kits (acoustic, TR-808, TR-909, CR-78, LM-1, LM-2, DMX style), user WAV sounds from SD card |
| @subpage app_SongPlayer "SongPlayer" | Player of MIDI files (SoundFont instruments) and Amiga modules: mixer with volume, mute, solo, reverb, chorus and filter for every track, tempo and key, page for live performances with parts, lyrics and set list, touch interface |
| @subpage app_Songs "Songs" | Songs written as text strings, played with a software ADSR sound chip |
| @subpage app_SoundChipSimulator "SoundChipSimulator" | Catalog of retro sound effects (ADSR envelope + frequency sweep) |
| @subpage app_SoundScope "SoundScope" | Spectrum analyzer (bars, line, sonogram, cascade, harmonics), tuner for synthesizers, guitar and bass, and waveform display (scope, envelope, phase) with the microphone, touch interface in four languages (ESP32-S3 only) |
| @subpage app_Synth "Synth" | 8-voice polyphonic synthesizer with ADSR, resonant ladder filter (with envelope), LFO, arpeggiator with latch and 64 presets, played from the PS/2 keyboard or a Bluetooth MIDI keyboard |

The <a href="SongPlayer_Tutorial.pdf">SongPlayer Tutorial</a> (PDF, in Italian: <a href="SongPlayer_Tutorial_it.pdf">Tutorial di SongPlayer</a>) teaches how to
practice with a song, use the mixer and the effects, and play live.

# Input/Output {#apps_inputoutput}

Terminals, files and network: serial and telnet terminals, a file manager for SD card and SPIFFS, WiFi and HTTP/HTTPS downloads. Folder `apps/InputOutput`.

| App | Description |
|---|---|
| @subpage app_AnsiTerminal "AnsiTerminal" | Serial VT/ANSI terminal with on-screen configuration (emulations, fonts, resolutions, serial parameters) |
| @subpage app_FileBrowser "FileBrowser" | File manager for SPIFFS and SD card (dark theme), with WiFi setup and HTTP/HTTPS downloads |
| @subpage app_NetworkTerminal "NetworkTerminal" | WiFi command shell with SSH and telnet clients, ping and network scan |

# Library features {#apps_libraryfeatures}

Small programs focused on one part of the library (display controllers, graphics, sprites, GUI, terminal, keyboard and mouse, sound, video modes, board test): good starting points for your own code. Folder `apps/LibraryFeatures`.

| App | Description |
|---|---|
| @subpage app_Audio "Audio" | Multi-channel sound mixer GUI (dark theme): waveform generators and sampled sounds |
| @subpage app_BTKeyboardScanCodes "BTKeyboardScanCodes" | Shows the raw scancodes of a Bluetooth LE keyboard (PS/2 keyboard emulation) |
| @subpage app_BTMouseStudio "BTMouseStudio" | Bluetooth LE mouse and touchpad diagnostics on the serial console |
| @subpage app_CollisionDetection "CollisionDetection" | Sprites and pixel-precise collision detection with `Scene` |
| @subpage app_CompositeBaseExample "CompositeBaseExample" | PAL/NTSC composite video test screen with mode selection |
| @subpage app_DirectVGA "DirectVGA" | Minimal direct scanline rendering with `VGADirectController` |
| @subpage app_DoubleBuffer "DoubleBuffer" | Double-buffered animation benchmark (balls, polygons, sprites, FPS) |
| @subpage app_GraphicalUserInterface "GraphicalUserInterface" | Tour of the GUI with a modern dark flat theme: windows, all the controls (knobs, faders, pads, step grid, code editor, menu bar...), dialogs, timers |
| @subpage app_HardwareTest "HardwareTest" | Board test (dark theme): colors, keyboard, sound, SD card, GPIOs, MCP23S17, WiFi |
| @subpage app_InputBox "InputBox" | Ready-made dialogs: messages, menus, text input, progress bars, file selector, WiFi wizard |
| @subpage app_KeyboardScanCodes "KeyboardScanCodes" | Shows the raw PS/2 keyboard scancodes |
| @subpage app_KeyboardVirtualKeys "KeyboardVirtualKeys" | Shows the virtual keys and ASCII codes generated by the keyboard, for each layout |
| @subpage app_LoopbackTerminal "LoopbackTerminal" | Terminal connected to itself, to try the escape sequences from the keyboard |
| @subpage app_ModelineStudio "ModelineStudio" | Find and tune VGA modelines from the serial console |
| @subpage app_MouseOnScreen "MouseOnScreen" | Mouse pointer, cursor shapes and drawing with the mouse |
| @subpage app_MouseStudio "MouseStudio" | PS/2 mouse diagnostics on the serial console |
| @subpage app_SimpleTerminalOut "SimpleTerminalOut" | Terminal output showcase: colors, styles, graphics, animations |
| @subpage app_SimpleTextTerminalOut "SimpleTextTerminalOut" | The same showcase with the text-only VGA controller |
| @subpage app_Sprites "Sprites" | The simplest sprite example, with the supported bitmap formats |
| @subpage app_TerminalCharSet "TerminalCharSet" | Shows the terminal character set with codes |
| @subpage app_TFTTest "TFTTest" | ESP32-S3 TFT display test: controller speed, colors, orientation, touch screen and BLE mouse pointer |
| @subpage app_TouchUI "TouchUI" | Tour of FabTouch, the touch user interface: seven pages with all its controls (buttons, gauges, wheels, dialogs, text fields with on-screen keyboard, charts, lists) and six themes, on VGA and touch displays |

# Developing {#apps_developing}

Programming on the board: a CPU simulator to learn assembly, FabBASIC, a structured BASIC with its IDE (code editor, Immediate pane, help, examples), and a runner that starts a BASIC program at power on. Folder `apps/Developing`.

| App | Description |
|---|---|
| @subpage app_CPUSimulator "CPUSimulator" | CPU simulator to learn assembly: 6502, 65C02, 8080, Z80, 8086, 80286 and 68000 programs assembled while you type, run step by step (also backwards) or at any speed, with registers, flags, stack and memory always on the screen |
| @subpage app_FabBASIC "FabBASIC" | IDE with a code editor with syntax coloring and a structured BASIC (no line numbers): graphics, sprites, sound, SD card, network |
| @subpage app_FabBASICRunner "FabBASICRunner" | Runs a FabBASIC program at power on, without the editor (Snaker, the snake game); shows how to load it from the SD card and give the program the SD card and WiFi |

The <a href="CPUSimulator_Manual.pdf">CPU Simulator Manual</a> (PDF, in Italian: <a href="CPUSimulator_Manuale.pdf">Manuale CPU Simulator</a>) is
the guide to the simulator, an assembly course and the reference of the instructions of its CPUs. The manual of FabBASIC
is described in @ref guide_basic.
