# Music

Musical instruments and sound effects built on SoundGenerator: polyphonic synthesizer, drum machine, chord recognition, sound analysis, player of MIDI files and modules, songs and retro sound chip effects.

Every folder here is a standalone ESP-IDF project with its own README (usage, keys, required hardware).

| App | Description | Uses |
|---|---|---|
| [ChordFinder](ChordFinder) | Real time chord recognition with the microphone: jazz chord symbols, metronome, chord charts exported to PDF, MusicXML and text, touch interface in four languages (ESP32-S3 only) | ESP32-S3 board with TFT, microphone (built in the FNK0104S; the FNK0115Q has none: external one, not tested), SD card (optional) |
| [DrumMachine](DrumMachine) | Sample based drum machine in the LinnDrum / LM Drum style: 16 instruments, faders, 32 step sequencer, song mode, 32 patterns, 8 kits (acoustic, TR-808, TR-909, CR-78, LM-1, LM-2, DMX style), user WAV sounds from SD card | PSRAM (optional), SD card (optional) |
| [SongPlayer](SongPlayer) | Player of MIDI files (SoundFont instruments) and Amiga modules: mixer with volume, mute, solo, reverb, chorus and filter for every track, tempo and key, page for live performances with parts, lyrics and set list, touch interface | PSRAM, SD card (optional) |
| [Songs](Songs) | Songs written as text strings, played with a software ADSR sound chip | - |
| [SoundChipSimulator](SoundChipSimulator) | Catalog of retro sound effects (ADSR envelope + frequency sweep) | - |
| [SoundScope](SoundScope) | Spectrum analyzer (bars, line, sonogram, cascade, harmonics), tuner for synthesizers, guitar and bass, and waveform display (scope, envelope, phase) with the microphone, touch interface in four languages (ESP32-S3 only) | ESP32-S3 board with TFT, microphone (built in the FNK0104S; the FNK0115Q has none: external one, not tested) |
| [Synth](Synth) | 8-voice polyphonic synthesizer with ADSR, resonant ladder filter (with envelope), LFO, arpeggiator with latch and 64 presets, played from the PS/2 keyboard or a Bluetooth MIDI keyboard | Bluetooth |

Synth, DrumMachine and the simpler apps run their audio engine inside the sound interrupt (`SoundGenerator`), so the timing never
depends on the user interface. Synth and DrumMachine are complete instruments, played from the PS/2 keyboard and the mouse or with the
fingers, with presets and patterns stored in NVS. The user interface of DrumMachine is made with the windows of the library (`uiFader`, `uiPad`, `uiStepGrid`...), the one of
Synth with FabTouch (`touch/fabtouch.h`).

- Synth (`PolySynth`) receives notes from a Bluetooth LE MIDI keyboard too (`BLEMIDI`, NimBLE enabled in its
  `sdkconfig.defaults`).
- DrumMachine (`DrumMachine`, `DrumSample`) has 8 sample kits in flash: it needs a 4 MB flash and its own
  `partitions.csv`; user sounds are WAV files on the SD card (loaded into PSRAM when the board has it).
- Synth and DrumMachine use 16x oversampling of the 8 bit DAC (`SoundGenerator::setOversampling()`) for clean decays.
- ChordFinder (`Microphone`, `ChordRecognizer`) and SoundScope (`Microphone`) listen instead of playing: they run on ESP32-S3
  boards with a microphone and in the FabGL Emulator. Their user interface is made with FabTouch (`touch/fabtouch.h`).
- SongPlayer ([tutorial, PDF](../../docs/songplayer/SongPlayer_Tutorial.pdf), [Italiano](../../docs/songplayer/SongPlayer_Tutorial_it.pdf); `SoundFont`, `SampleSynth`, `MIDIPlayer`, `MODPlayer`) prepares the sound in a task, with the FPU, and gives it to the interrupt
  through `StreamGenerator`. Its sounds take up to 6 MB of flash and it needs PSRAM.
- Songs and SoundChipSimulator show simpler ways to make music and sound effects for games.

See [the list of all the apps](../README.md) and [Building the apps](../../README.md#building-the-apps) in the main README.
