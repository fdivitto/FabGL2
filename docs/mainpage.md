FabGL2 {#mainpage}
======

<div class="fabgl-hero">
<div class="fabgl-tagline">Graphics, audio, GUI and retro-computing library for the ESP32</div>
<div class="fabgl-lead">
Turn a few dollars of hardware into a complete computer: VGA or composite video, PS/2 or Bluetooth keyboard and mouse,
multi-channel sound, windows and controls, an ANSI terminal and emulators of classic CPUs.
FabGL2 is a native <b>ESP-IDF</b> component (ESP-IDF 6.1 or newer), with no Arduino dependency.
</div>
<div class="fabgl-buttons">
@ref guide_start "Get started"
@ref guide "User Guide"
<a href="FabGL2_Tutorial.pdf">Tutorial (PDF)</a>
<a href="FabGL_Emulator_macOS.zip">Try it on your Mac</a>
<a href="flasher/index.html">Web Flasher</a>
@ref guide_apps "Apps"
<a href="https://github.com/fdivitto/FabGL2">GitHub</a>
<a href="https://www.facebook.com/groups/1140890122094049">Facebook group</a>
</div>
</div>


# Made with FabGL2 {#main_gallery}

Every picture comes from one of the apps included in the repository, captured from a TTGO VGA32 board
(an ESP32 and a handful of resistors), from an ESP32-S3 board or from the FabGL Emulator.

<div class="fabgl-gallery">
<div class="fabgl-shot">
@image html synth_2.webp
<b>@ref app_Synth "FabGL Synth"</b><br>8-voice polyphonic synthesizer: resonant ladder filter, LFO, arpeggiator, 64 presets and Bluetooth MIDI
</div>
<div class="fabgl-shot">
@image html drummachine_1.webp
<b>@ref app_DrumMachine "FabGL Drum"</b><br>Drum machine with 16 instruments, 32 step sequencer, song mode and 8 kits
</div>
<div class="fabgl-shot">
@image html chordfinder_1.webp
<b>@ref app_ChordFinder "ChordFinder"</b><br>Recognizes the chords played on a piano with the microphone and writes the chord chart (ESP32-S3)
</div>
<div class="fabgl-shot">
@image html soundscope_1.webp
<b>@ref app_SoundScope "SoundScope"</b><br>Spectrum analyzer, tuner for synthesizers, guitar and bass, and waveform display, with the microphone (ESP32-S3)
</div>
<div class="fabgl-shot">
@image html songplayer_2.webp
<b>@ref app_SongPlayer "SongPlayer"</b><br>Plays MIDI files and Amiga modules, with a mixer and a page for live performances
</div>
<div class="fabgl-shot">
@image html fabbasic_1.webp
<b>@ref app_FabBASIC "FabBASIC"</b><br>A structured BASIC with its IDE: code editor, Immediate pane, help and examples
</div>
<div class="fabgl-shot">
@image html cpusimulator_1.webp
<b>@ref app_CPUSimulator "CPU Simulator"</b><br>Learn assembly by watching the CPU: 6502, 65C02, 8080, Z80, 8086, 80286 and 68000, step by step
</div>
<div class="fabgl-shot">
@image html pcemulator_4.webp
<b>@ref app_PCEmulator "IBM PC/XT emulator"</b><br>8086 or 80286, optional 8087/80287, with CGA, Hercules or VGA graphics: MS-DOS, Windows 3.0 and 3.1, GEM, GEOS, ELKS
</div>
<div class="fabgl-shot">
@image html macemulator_1.webp
<b>@ref app_MacEmulator "Macintosh emulator"</b><br>Macintosh 128K, 512K or Plus running the original System software up to 6.0.8, MacWrite, MacPaint
</div>
<div class="fabgl-shot">
@image html freedoom_3.webp
<b>@ref app_Freedoom "Freedoom"</b><br>The complete Doom engine with the free Freedoom game data, sound effects and OPL2 music
</div>
<div class="fabgl-shot">
@image html vic20_1.webp
<b>@ref app_VIC20 "Commodore VIC-20 emulator"</b><br>Games and cartridges included, many more downloaded from the Internet
</div>
<div class="fabgl-shot">
@image html zxspectrum_3.webp
<b>@ref app_ZXSpectrum "ZX Spectrum emulator"</b><br>Spectrum 48K and 128K with AY sound, tapes (TAP, TZX), snapshots (SNA, Z80) and 19 included demos and games
</div>
<div class="fabgl-shot">
@image html cpc464_3.webp
<b>@ref app_CPC464 "Amstrad CPC 464 emulator"</b><br>Locomotive BASIC, tapes (CDT, TZX), snapshots (SNA) and 17 included games and programs. In the picture: Sorcerers by Salva Cantero
</div>
<div class="fabgl-shot">
@image html atarist_2.webp
<b>@ref app_AtariST "Atari ST emulator"</b><br>EmuTOS included or the original TOS, floppy and hard disks, MIDI. In the picture: ST BASIC
</div>
<div class="fabgl-shot">
@image html appleii_1.webp
<b>@ref app_AppleII "Apple II emulator"</b><br>Apple II Plus, IIe and IIe Enhanced with a free ROM and 12 included programs, disk images from the SD card or the Internet
</div>
<div class="fabgl-shot">
@image html chip8_2.webp
<b>@ref app_CHIP8 "CHIP-8 emulator"</b><br>CHIP-8, SUPER-CHIP and XO-CHIP with 104 included programs: games, stories, music and demos
</div>
<div class="fabgl-shot">
@image html elmuro_1.webp
<b>@ref app_ElMuro "El Muro"</b><br>A brick-breaker game drawn entirely by a scanline callback, without a frame buffer
</div>
<div class="fabgl-shot">
@image html graphicaluserinterface_3.webp
<b>@ref app_GraphicalUserInterface "Graphical user interface"</b><br>Overlapping windows, mouse, dark theme and a rich set of controls
</div>
<div class="fabgl-shot">
@image html touchui_1.webp
<b>@ref app_TouchUI "Touch user interface"</b><br>FabTouch: pages, controls and themes for touch screens, which work on a VGA monitor with a mouse too
</div>
<div class="fabgl-shot">
@image html pcemulator_6.webp
<b>@ref app_PCEmulator "GEOS on the PC emulator"</b><br>The emulated PC boots from disk images stored on the SD card
</div>
<div class="fabgl-shot">
@image html altair8800_3.webp
<b>@ref app_Altair8800 "Altair 8800 emulator"</b><br>Intel 8080 or Z80 running CP/M, Altair BASIC and DOS
</div>
<div class="fabgl-shot">
@image html ansiterminal_2.webp
<b>@ref app_AnsiTerminal "Serial VT/ANSI terminal"</b><br>A complete terminal for retro computers and serial consoles
</div>
</div>


# Apps {#main_apps}

The `apps/` folder of the repository contains fifty complete ESP-IDF projects, grouped by category.
Each one has a page with its purpose, how to use it and its source code (@ref guide_apps "all the apps").

<div class="fabgl-features">
<div class="fabgl-feature">
<b>@ref apps_emulators "Emulators"</b><br>
IBM PC/XT with DOS and Windows 3.x, Macintosh, Atari ST, Apple II, Commodore VIC-20, ZX Spectrum, Amstrad CPC 464, MSX, Altair 8800, multitasking CP/M, CHIP-8.<br>
@ref app_PCEmulator "PC" &middot; @ref app_MacEmulator "Macintosh" &middot; @ref app_AtariST "Atari ST" &middot; @ref app_AppleII "Apple II" &middot; @ref app_VIC20 "VIC-20" &middot; @ref app_ZXSpectrum "ZX Spectrum" &middot; @ref app_CPC464 "Amstrad CPC 464" &middot; @ref app_MSX "MSX" &middot; @ref app_Altair8800 "Altair 8800" &middot; @ref app_MultitaskingCPM "CP/M" &middot; @ref app_CHIP8 "CHIP-8"
</div>
<div class="fabgl-feature">
<b>@ref apps_games "Games"</b><br>
Arcade and retro games with sprites, collision detection, sampled sounds and scanline rendering, and Doom.<br>
@ref app_SpaceInvaders "Space Invaders" &middot; @ref app_ClassicRacer "Classic Racer" &middot; @ref app_ElMuro "El Muro" &middot; @ref app_Freedoom "Freedoom"
</div>
<div class="fabgl-feature">
<b>@ref apps_music "Music"</b><br>
A polyphonic synthesizer with Bluetooth MIDI, a drum machine, chord recognition, a spectrum analyzer with tuner, a player of MIDI files and modules, songs and retro sound effects.<br>
@ref app_Synth "Synth" &middot; @ref app_DrumMachine "Drum machine" &middot; @ref app_ChordFinder "Chord finder" &middot; @ref app_SoundScope "Spectrum analyzer and tuner" &middot; @ref app_SongPlayer "MIDI and MOD player" (<a href="SongPlayer_Tutorial.pdf">tutorial</a>, <a href="SongPlayer_Tutorial_it.pdf">Italiano</a>) &middot; @ref app_Songs "Songs" &middot; @ref app_SoundChipSimulator "Sound effects"
</div>
<div class="fabgl-feature">
<b>@ref apps_inputoutput "Input/Output"</b><br>
Serial, telnet and SSH terminals, a file manager for SD card and SPIFFS, WiFi and HTTPS downloads.<br>
@ref app_AnsiTerminal "ANSI terminal" &middot; @ref app_NetworkTerminal "Network terminal" &middot; @ref app_FileBrowser "File browser"
</div>
<div class="fabgl-feature">
<b>@ref apps_libraryfeatures "Library features"</b><br>
Small programs, one feature each: GUI, dialogs, terminal, sprites, sound, video modes, keyboard and mouse.<br>
@ref app_GraphicalUserInterface "GUI" &middot; @ref app_TouchUI "Touch UI" &middot; @ref app_InputBox "Dialogs" &middot; @ref app_Sprites "Sprites" &middot; @ref app_HardwareTest "Board test"
</div>
<div class="fabgl-feature">
<b>@ref apps_developing "Developing"</b><br>
Programming on the board: a CPU simulator to learn assembly, FabBASIC, a structured BASIC with an IDE, and a runner that starts a BASIC program at power on.<br>
@ref app_CPUSimulator "CPU Simulator" &middot; @ref app_FabBASIC "FabBASIC IDE" &middot; @ref app_FabBASICRunner "FabBASIC runner" &middot; @ref guide_basic "Scripting"
</div>
</div>


# What is inside {#main_features}

<div class="fabgl-features">
<div class="fabgl-feature">
<b>Video output</b><br>
VGA with 2 to 64 colors and resolutions up to 1280x768 (Linux-style modelines), a low-memory text mode, direct
scanline rendering and PAL/NTSC color composite video from the internal DAC.<br>
@ref guide_display "Display controllers"
</div>
<div class="fabgl-feature">
<b>Graphics</b><br>
Lines, rectangles, ellipses, paths, bitmaps, fonts and scrolling, executed during the vertical retrace (no
flicker), double buffering and unlimited sprites with collision detection.<br>
@ref guide_canvas "Canvas" &middot; @ref guide_sprites "Sprites"
</div>
<div class="fabgl-feature">
<b>Keyboard and mouse</b><br>
PS/2 keyboard with international layouts and PS/2 mouse, handled by the ULP coprocessor: both CPU cores stay
free for the application. Bluetooth LE keyboards, mice and touchpads work through the same API.<br>
@ref guide_input "Keyboard and mouse"
</div>
<div class="fabgl-feature">
<b>Sound</b><br>
Multi-channel mixer with waveform generators and samples, an 8-voice polyphonic synthesizer, a drum machine engine,
players of MIDI files (with SoundFont instruments) and Amiga modules, Bluetooth LE MIDI input.<br>
@ref guide_sound "Sound"
</div>
<div class="fabgl-feature">
<b>Graphical user interface</b><br>
Overlapping windows, mouse support, buttons, edits, lists, sliders, knobs, faders, graphs, an on-screen piano, a
dark theme and ready-made dialogs (InputBox).<br>
@ref guide_gui "GUI"
</div>
<div class="fabgl-feature">
<b>Touch user interface</b><br>
FabTouch: antialiased pages that scroll under the finger, six themes, gauges, wheels, dialogs, on-screen keyboard, charts and long lists,
on touch displays and on VGA monitors.<br>
@ref guide_touch "FabTouch" &middot; <a href="FabTouch_Reference.pdf">Reference (PDF)</a> &middot; @ref app_TouchUI "Demo app" &middot; @ref app_ChordFinder "Chord finder" &middot; @ref app_SoundScope "Sound analyzer" &middot; @ref app_Synth "Synth" &middot; @ref app_DrumMachine "Drum machine" &middot; @ref app_SongPlayer "Song player"
</div>
<div class="fabgl-feature">
<b>Terminal</b><br>
ANSI/VT100 compatible terminal with VT52, ADM-3A, ADM-31, Hazeltine 1500, Osborne I and Kaypro emulations, plus
escape sequences for graphics, sound and GPIOs.<br>
@ref guide_terminal "Terminal"
</div>
<div class="fabgl-feature">
<b>Scripting</b><br>
FabBASIC, a structured BASIC without line numbers (procedures, local variables, modern loops) with graphics, sprites,
sound, files, web server, MQTT and language models (LLM), a code editor control with syntax coloring and a complete IDE app.<br>
@ref guide_basic "FabBASIC" &middot; @ref app_FabBASIC "IDE" &middot;
<a href="FabBASIC_Manual.pdf">Manual (PDF)</a> (<a href="FabBASIC_Manuale.pdf">Italiano</a>)
</div>
<div class="fabgl-feature">
<b>Emulation</b><br>
Intel 8080, Zilog Z80, MOS 6502 and 65C02, Intel 8086/80286 (with the 8087/80287 coprocessor) and Motorola 68000 CPU cores and peripheral chips (VIA 6522,
8250 UART, 8253 PIT, 8259 PIC, 8237 DMA, MC146818 RTC...). The CPU Simulator teaches assembly with the same cores:
<a href="CPUSimulator_Manual.pdf">Manual (PDF)</a> (<a href="CPUSimulator_Manuale.pdf">Italiano</a>).<br>
@ref app_PCEmulator "PC" &middot; @ref app_MacEmulator "Macintosh" &middot; @ref app_AtariST "Atari ST" &middot; @ref app_AppleII "Apple II" &middot; @ref app_VIC20 "VIC-20" &middot; @ref app_ZXSpectrum "ZX Spectrum" &middot; @ref app_CPC464 "Amstrad CPC 464" &middot; @ref app_MSX "MSX" &middot; @ref app_Altair8800 "Altair" &middot; @ref app_CPUSimulator "CPU Simulator"
</div>
<div class="fabgl-feature">
<b>Utilities</b><br>
SD card and SPIFFS file browser, NVS preferences, WiFi, HTTP/HTTPS downloads, TCP and ICMP, web server, MQTT and LLM clients, serial port, I2C,
DS3231 real-time clock and MCP23S17 GPIO expander.<br>
@ref guide_tips "Memory and performance tips"
</div>
</div>


# Hello, VGA {#main_hello}

Add FabGL2 to an ESP-IDF project from the
<a href="https://components.espressif.com/components/fdivitto/fabgl">ESP Component Registry</a>:

```
idf.py add-dependency "fdivitto/fabgl^2.0.0"
```

A complete ESP-IDF application that prints text on a VGA monitor:

```cpp
#include "fabgl.h"

fabgl::VGA16Controller DisplayController;   // 16 colors

extern "C" void app_main()
{
  DisplayController.begin();
  DisplayController.setResolution(VGA_640x480_60Hz);

  fabgl::Canvas cv(&DisplayController);
  cv.clear();
  cv.drawText(10, 10, "Hello from FabGL2!");
}
```

@ref guide_start "Getting started" shows how to add the component to a project and how to continue from here.
The <a href="FabGL2_Tutorial.pdf">FabGL2 Tutorial</a> (PDF, about 100 pages) goes from the installation of ESP-IDF on
macOS, Windows and Linux to complete applications: a game, a GUI application, a synthesizer, a drum machine, a Z80
computer.
Coming from FabGL 1.x? Read the [migration guide](https://github.com/fdivitto/FabGL2/blob/main/docs/MIGRATION.md).


# Try it on your Mac {#main_emulator}

No board yet? <a href="FabGL_Emulator_macOS.zip"><b>FabGL Emulator</b></a> (macOS 13 or newer, Apple silicon and
Intel) runs the apps on the Mac: choose one from the list and it starts in a window that acts as its VGA
monitor, with sound, PS/2 keyboard and mouse, SD card (a folder of the Mac), WiFi and serial console.
The library and the apps are compiled from the same sources that run on the ESP32.

Unzip it and move "FabGL Emulator" to Applications. The app is not notarized: the first time, open it with
right-click ▸ Open, or allow it in System Settings ▸ Privacy & Security ▸ "Open Anyway".
Details, keys and the build from source: [Extras/FabGLEmulator](https://github.com/fdivitto/FabGL2/blob/main/Extras/FabGLEmulator/README.md).


# Hardware {#main_hardware}

FabGL2 runs on the ESP32 (revision 1 or later). Ready-made boards such as the TTGO VGA32 and the Olimex
[ESP32-SBC-FabGL](https://www.olimex.com/Products/Retro-Computers/ESP32-SBC-FabGL/open-source-hardware) have
everything on board; otherwise the circuits are simple:

- **VGA**: a resistor DAC, three 270 Ohm resistors for 8 colors or six for 64 colors (@ref confVGA "schema")
- **PS/2** keyboard and mouse: a few resistors on the GPIOs (@ref confPS2 "schema")
- **Audio**: GPIO 25 through the internal DAC (@ref confAudio "schema")
- **Composite video**: no external components

It also runs on ESP32-S3 boards with a TFT touch display, tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q: @ref start_esp32s3.


# Main classes {#main_classes}

| Area | Classes |
|---|---|
| Display | fabgl::VGAController (64 colors), fabgl::VGA2Controller, fabgl::VGA4Controller, fabgl::VGA8Controller, fabgl::VGA16Controller, fabgl::VGATextController, fabgl::VGADirectController, fabgl::CVBS16Controller, fabgl::TFT16Controller and fabgl::TFTController (ESP32-S3), fabgl::DisplayModes |
| Drawing | fabgl::Canvas, fabgl::Bitmap, fabgl::Sprite, fabgl::Scene |
| Input | fabgl::PS2Controller, fabgl::Keyboard, fabgl::Mouse, fabgl::GameController |
| GUI | fabgl::uiApp, fabgl::uiFrame and the other `ui` controls, fabgl::uiPageSet, fabgl::uiDarkTheme, fabgl::uiMenuBar, fabgl::uiCodeEditor, fabgl::InputBox |
| Touch UI | fabgl::touch::App, fabgl::touch::Page, fabgl::touch::Value, fabgl::touch::Theme and the other classes of `fabgl::touch` (@ref touch "list") |
| Terminal | fabgl::Terminal (see the @ref vttest "vttest score"), fabgl::LineEditor |
| Sound | fabgl::SoundGenerator, fabgl::PolySynth, fabgl::DrumMachine, fabgl::BLEMIDI, fabgl::Microphone, fabgl::ChordRecognizer, fabgl::SampleSynth, fabgl::MIDIPlayer, fabgl::MODPlayer |
| Emulation | fabgl::Z80, fabgl::i8080, fabgl::MOS6502, fabgl::MOS65C02, fabgl::i8086, fabgl::i80286, fabgl::i8087, fabgl::MC68000, fabgl::VIA6522, fabgl::MOS6561, fabgl::IECDrive, fabgl::DiskII, fabgl::Z8530, fabgl::MacIWM, fabgl::MacDiskDriver, fabgl::MacRTC, fabgl::MacKeyboard, fabgl::MITS88Disk, fabgl::MITS88SIO, fabgl::TMS9918, fabgl::AY38910, fabgl::AmstradCPCVideo, fabgl::TapeImage, fabgl::CHIP8, fabgl::MachineLauncher |
| Scripting | fabgl::FabBasic, fabgl::BasicRuntime |
| System | fabgl::FileBrowser, fabgl::Preferences, fabgl::PresetBank, fabgl::SerialPort, fabgl::UARTStream, fabgl::I2C, fabgl::DS3231, fabgl::MCP23S17 |
| Network | fabgl::WiFiScanner, fabgl::WiFiConnection, fabgl::TCPClient, fabgl::HTTPRequest, fabgl::ICMP, fabgl::WiFiManager, fabgl::Downloader, fabgl::WebServer, fabgl::MQTTClient, fabgl::LLMClient |

The "Topics" section groups all the classes by subsystem.


# Community {#main_community}

Questions, news and projects made with FabGL2: join the [Facebook group](https://www.facebook.com/groups/1140890122094049).
Bugs and feature requests: [GitHub issues](https://github.com/fdivitto/FabGL2/issues).


# License {#main_license}

Created by Fabrizio Di Vittorio. Copyright (c) 2019-2026 Fabrizio Di Vittorio. All rights reserved.

FabGL2 is free software released under the GNU General Public License v3. For a commercial license, please contact
fdivitto2013@gmail.com. You can support the development by purchasing the
[ESP32-SBC-FabGL](https://www.olimex.com/Products/Retro-Computers/ESP32-SBC-FabGL/open-source-hardware) board from
Olimex.
