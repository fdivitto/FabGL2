# Music

Musical instruments and sound effects built on SoundGenerator: polyphonic synthesizer, drum machine, songs and retro sound chip effects.

Every folder here is a standalone ESP-IDF project with its own README (usage, keys, required hardware).

| App | Description | Uses |
|---|---|---|
| [DrumMachine](DrumMachine) | Sample based drum machine in the LinnDrum / LM Drum style: 16 instruments, faders, 32 step sequencer, song mode, 32 patterns, 8 kits (acoustic, TR-808, TR-909, CR-78, LM-1, LM-2, DMX style), user WAV sounds from SD card | PSRAM (optional), SD card (optional) |
| [Songs](Songs) | Songs written as text strings, played with a software ADSR sound chip | - |
| [SoundChipSimulator](SoundChipSimulator) | Catalog of retro sound effects (ADSR envelope + frequency sweep) | - |
| [Synth](Synth) | 8-voice polyphonic synthesizer with ADSR, resonant ladder filter (with envelope), LFO, arpeggiator with latch and 64 presets, played from the PS/2 keyboard or a Bluetooth MIDI keyboard | Bluetooth |

The musical apps run their audio engine inside the sound interrupt (`SoundGenerator`), so the timing never
depends on the user interface. Synth and DrumMachine are complete instruments with a themed GUI (`uiKnob`, `uiFader`,
`uiPad`, `uiStepGrid`, `uiPianoKeyboard`...), played from the PS/2 keyboard and the mouse, with presets and patterns
stored in NVS.

- Synth (`PolySynth`) receives notes from a Bluetooth LE MIDI keyboard too (`BLEMIDI`, NimBLE enabled in its
  `sdkconfig.defaults`).
- DrumMachine (`DrumMachine`, `DrumSample`) has 8 sample kits in flash: it needs a 4 MB flash and its own
  `partitions.csv`; user sounds are WAV files on the SD card (loaded into PSRAM when the board has it).
- Both use 16x oversampling of the 8 bit DAC (`SoundGenerator::setOversampling()`) for clean decays.
- Songs and SoundChipSimulator show simpler ways to make music and sound effects for games.

See [the list of all the apps](../README.md) and [Building the apps](../../README.md#building-the-apps) in the main README.
