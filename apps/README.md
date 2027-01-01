# FabGL2 apps

This folder contains 48 complete ESP-IDF projects built with FabGL2: emulators of retro computers, games, musical
instruments, terminals and file tools, small programs that show one feature of the library at a time and a BASIC
programming environment. They run on
the TTGO VGA32 board (or any ESP32 wired the same way: VGA through resistors, two PS/2 ports, audio on GPIO 25, SD
card), and most of them also run on the Mac in the [FabGL Emulator](../Extras/FabGLEmulator/README.md).
They can be installed from the browser, without building them, with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/) (Chrome or Edge).

## Categories

| Category | What it contains | Apps |
|---|---|---|
| [Emulators](Emulators) | Retro computers emulated on the ESP32 with the CPU cores and peripheral chips of the library: launchers, disk images on SD card, downloads from the Internet. | [Altair8800](Emulators/Altair8800), [AppleII](Emulators/AppleII), [AtariST](Emulators/AtariST), [CPC464](Emulators/CPC464), [CHIP8](Emulators/CHIP8), [MacEmulator](Emulators/MacEmulator), [MSX](Emulators/MSX), [MultitaskingCPM](Emulators/MultitaskingCPM), [PCEmulator](Emulators/PCEmulator), [VIC20](Emulators/VIC20), [ZXSpectrum](Emulators/ZXSpectrum) |
| [Games](Games) | Complete games: sprites and collision detection, sampled sounds, joystick and mouse input, a game drawn line by line without a frame buffer, and Doom. | [ClassicRacer](Games/ClassicRacer), [ElMuro](Games/ElMuro), [Freedoom](Games/Freedoom), [SpaceInvaders](Games/SpaceInvaders) |
| [Music](Music) | Musical instruments and sound effects built on SoundGenerator: polyphonic synthesizer, drum machine, chord recognition, sound analysis, player of MIDI files and modules, songs and retro sound chip effects. | [ChordFinder](Music/ChordFinder), [DrumMachine](Music/DrumMachine), [SongPlayer](Music/SongPlayer), [Songs](Music/Songs), [SoundChipSimulator](Music/SoundChipSimulator), [SoundScope](Music/SoundScope), [Synth](Music/Synth) |
| [Input/Output](InputOutput) | Terminals, files and network: serial and telnet terminals, a file manager for SD card and SPIFFS, WiFi and HTTP/HTTPS downloads. | [AnsiTerminal](InputOutput/AnsiTerminal), [FileBrowser](InputOutput/FileBrowser), [NetworkTerminal](InputOutput/NetworkTerminal) |
| [Library features](LibraryFeatures) | Small programs focused on one part of the library (display controllers, graphics, sprites, GUI, terminal, keyboard and mouse, sound, video modes, board test): good starting points for your own code. | [Audio](LibraryFeatures/Audio), [BTKeyboardScanCodes](LibraryFeatures/BTKeyboardScanCodes), [BTMouseStudio](LibraryFeatures/BTMouseStudio), [CollisionDetection](LibraryFeatures/CollisionDetection), [CompositeBaseExample](LibraryFeatures/CompositeBaseExample), [DirectVGA](LibraryFeatures/DirectVGA), [DoubleBuffer](LibraryFeatures/DoubleBuffer), [GraphicalUserInterface](LibraryFeatures/GraphicalUserInterface), [HardwareTest](LibraryFeatures/HardwareTest), [InputBox](LibraryFeatures/InputBox), [KeyboardScanCodes](LibraryFeatures/KeyboardScanCodes), [KeyboardVirtualKeys](LibraryFeatures/KeyboardVirtualKeys), [LoopbackTerminal](LibraryFeatures/LoopbackTerminal), [ModelineStudio](LibraryFeatures/ModelineStudio), [MouseOnScreen](LibraryFeatures/MouseOnScreen), [MouseStudio](LibraryFeatures/MouseStudio), [SimpleTerminalOut](LibraryFeatures/SimpleTerminalOut), [SimpleTextTerminalOut](LibraryFeatures/SimpleTextTerminalOut), [Sprites](LibraryFeatures/Sprites), [TerminalCharSet](LibraryFeatures/TerminalCharSet), [TFTTest](LibraryFeatures/TFTTest), [TouchUI](LibraryFeatures/TouchUI) |
| [Developing](Developing) | Programming on the board: a CPU simulator to learn assembly, FabBASIC, a structured BASIC with its IDE (code editor, Immediate pane, help, examples), and a runner that starts a BASIC program at power on. | [CPUSimulator](Developing/CPUSimulator), [FabBASIC](Developing/FabBASIC), [FabBASICRunner](Developing/FabBASICRunner) |

## Layout of an app

```
apps/<Category>/<Name>/
  CMakeLists.txt           ESP-IDF project
  sdkconfig.defaults       options the app needs (applied when sdkconfig is created)
  partitions.csv           only when the app needs a larger application partition or a SPIFFS partition
  README.md                purpose, required hardware, usage (keys, commands, files)
  screenshots/             pictures shown in the README and in the documentation (some apps)
  main/
    CMakeLists.txt
    idf_component.yml      takes FabGL2 (fdivitto/fabgl), from this repository through override_path
    <Name>.cpp             main source (app_main())
```

An app with variants (for example for different displays or input devices) can have one more level:
`apps/<Category>/<Name>/<Variant>/`, each variant being a complete project as above.

## Building

```
. $IDF_PATH/export.sh
cd apps/Games/SpaceInvaders
idf.py build flash monitor
```

Inside this repository each app uses the local `components/fabgl` (the `override_path` line of
`main/idf_component.yml`); copied elsewhere, remove that line and the library is downloaded from the
[ESP Component Registry](https://components.espressif.com/components/fdivitto/fabgl). Any app can also be created
directly from the registry (where the apps are published as examples of the component):

```
idf.py create-project-from-example "fdivitto/fabgl:SpaceInvaders"
```

`tools/build_apps.sh [filter]` builds all the apps (or those whose path contains the filter, e.g. `Emulators/`) and
`tools/clean_apps.sh` removes the build output. See [Building the apps](../README.md#building-the-apps) in the main
README, and the [documentation](https://www.fabglib.org) for a page about each app with its source code.

Questions, or something to show? Join the [Facebook group](https://www.facebook.com/groups/1140890122094049).

## Default pins

All the apps use the pins of the TTGO VGA32 board: VGA red 22/21, green 19/18, blue 5/4, HSync 23, VSync 15; PS/2
keyboard CLK 33 / DATA 32, mouse CLK 26 / DATA 27; audio (DAC) 25; SD card MISO 16, MOSI 17, CLK 14, CS 13 (MISO 2, MOSI 12 on the ESP32-PICO-D4 of the
TTGO VGA32).
