# DrumMachine

**FabGL Drum**: a sample based drum machine in the style of the classic early eighties drum machines, the LinnDrum
and its modern recreation, the Behringer LM Drum. 16 instruments with level faders, tuning and decay, a 32 step
sequencer with three velocities and swing, real time recording with quantization, pattern chaining and song mode.
It comes with 8 factory kits (a recorded acoustic kit and kits in the style of the TR-808, TR-909, CR-78, LM-1,
LinnDrum LM-2 and DMX) and 32 factory patterns; user sounds (WAV files) are loaded from the micro SD card.

## Screenshots

| | |
|:---:|:---:|
| ![The step grid while the pattern FUNK 1 plays, on the 480x320 display](screenshots/drummachine_1.webp)<br>The step grid while the pattern FUNK 1 plays, on the 480x320 display | ![The 16 pads: lit when their instrument plays](screenshots/drummachine_2.webp)<br>The 16 pads: lit when their instrument plays |
| ![Mixer: a finger moves the level of an instrument](screenshots/drummachine_3.webp)<br>Mixer: a finger moves the level of an instrument | ![Sound of an instrument: kit, level, tuning and decay](screenshots/drummachine_4.webp)<br>Sound of an instrument: kit, level, tuning and decay |
| ![Song: the list of the patterns, with the one being played](screenshots/drummachine_5.webp)<br>Song: the list of the patterns, with the one being played | ![Pads and grid of all the instruments on a VGA monitor, with the keys of the PS/2 keyboard on the pads](screenshots/drummachine_6.webp)<br>Pads and grid of all the instruments on a VGA monitor, with the keys of the PS/2 keyboard on the pads |
| ![Load WAV: the sounds on the micro SD card](screenshots/drummachine_7.webp)<br>Load WAV: the sounds on the micro SD card |  |

## Screen

The same program draws 640x480 on a VGA monitor, 800x480 and 480x320 on the touch displays. At the top there are always:

- **Play / stop** and **Record** (red while recording)
- **Pattern**: number and name. A dot at the right tells that the pattern has been changed and not saved. Touch the name for
  the list of the patterns, the arrows for the previous and the next one
- **Tempo** of the pattern (30-300 beats per minute): hold `-` or `+` to change it quickly
- A line with what is happening (the song position, the pattern that waits, Rec, Erase) and a light for each of the 16 steps

The buttons at the bottom choose the page. At 480x320 the pages are seven:

- **Pads**: the 16 instruments. A pad plays as soon as it is touched, two fingers play two pads, and the last pad touched is the
  selected instrument (the one of the page Sound). The pads light up when their instrument plays
- **Grid**: a row for each instrument, a column for each step. The cells are red (normal), white (accent) or small and red (soft).
  The buttons at the right choose the steps (1-16 or 17-32) and the instruments shown (1-8, 9-16 or all)
- **Mixer**: the level of the 16 instruments. The faders move as much as the finger, two at a time; two taps give the initial
  level. Touch the name below a fader to mute the instrument (the sequencer skips it, the pads still play it)
- **Sound**: the selected instrument and the kit, the name and the length of the sound, **Load WAV**, **Kit sound** (back
  to the sound of the kit), **Mute**, and three knobs: Level, Tune (-12..+12 semitones), Decay (Full = the whole sound, lower
  values fade it out sooner)
- **Pattern**: **Save**, **Clear** (removes all the hits, with Undo), **Metronome** (a click on every beat, accented on the first
  step), **Song mode**, and the knobs Tempo, Swing (50-75 %) and Steps (the length of the pattern, 1-32)
- **Song**: see below
- **Setup**: volume, **Save kit**, **Factory reset**

On the larger screens the pages are five: Drums (pads and grid together), Mixer, Edit (Sound and Pattern together), Song, Setup.
On the VGA monitor the grid starts with all the 16 instruments and the pads show their key.

Knobs: drag up or down (or right and left), or use the mouse wheel; two taps or a double click restore the initial value.

## Grid editing

| Finger | Mouse | Action |
|---|---|---|
| Tap an empty cell | Click | Adds a normal hit. Slide to add more hits |
| Tap a hit | Click | Removes it. Slide to remove more hits |
| Long press on a cell | Right click, or wheel | Changes the velocity: soft, normal, accent |
| Tap the name of an instrument | Click | Selects the instrument and plays it |
| Long press on the name | Right click | Mutes / unmutes the instrument |

## Keys

PS/2 keyboard, or Bluetooth LE keyboard on ESP32-S3:

| Key | Action |
|---|---|
| `1` ... `8` | Pads 1-8: Bass, Snare, Rim, Claps, Closed hat, Open hat, Crash, Ride |
| `Q` `W` `E` `R` `T` `Y` `U` `I` | Pads 9-16: Hi tom, Mid tom, Lo tom, Hi conga, Lo conga, Cowbell, Tamb, Cabasa |
| `SHIFT` / `CTRL` + pad key | Accented / soft hit |
| `SPACE` | Play / stop |
| `F1` | Record on / off |
| `F2` | Song mode on / off |
| `F3` | Metronome on / off |
| `F4` | Next factory kit |
| `F5`, `F6`... | Pages, from the first one |
| `PGUP` / `PGDN` | Previous / next pattern |
| `LEFT` / `RIGHT` | Steps 1-16 / 17-32 in the grid |
| `+` / `-` | Tempo |
| `BACKSPACE` + pad key | While recording: erases the instrument while the playhead passes (keep both keys pressed) |

## Playing and recording

Play starts the selected pattern from the first step (in song mode: the song from the first entry). Selecting
another pattern while playing queues it: it starts at the end of the current pattern (the status line shows
`Next nn`), so patterns can be chained live, like on the hardware drum machines.

While recording, every hit on a pad (finger, mouse or keyboard) is written in the pattern at the nearest 1/16 step
(quantization) and played immediately; a hit recorded just before a step is not played twice. Turn on the metronome to hear
the beats. Hold `BACKSPACE` and a pad key to erase that instrument as the playhead passes. The grid follows the recording.

Swing delays the even 1/16 notes (the second and the fourth of every beat): 50 % is straight, 66 % is a triplet
feel. Tempo and swing are stored in each pattern. The shuffle patterns are programmed in 1/8 notes at half tempo.

The hi-hats are a choke group: the closed hi-hat stops the open hi-hat, like on a real hi-hat.

## Patterns and kit settings

64 patterns: the first 32 are the factory patterns, the others are empty. Changes are kept in memory while the application runs
(a dot marks the changed patterns) until you save them:

- **Save** (page Pattern) opens a dialog: choose where to save it (by default the current place) and write the name (up to 15
  characters, stored in upper case). Saving to another place copies the pattern there, and the original pattern
  goes back to its stored version. The kit settings are saved too: levels, tuning, decay, mutes, volume,
  metronome and the user sounds
- **Save kit** (page Setup) saves only the kit settings
- **Factory reset** (page Setup) restores the factory patterns, the factory song and the factory kit: the stored data is erased

Everything is stored in the NVS flash partition (namespace `drums`) and survives power off. Erasing the flash
(`idf.py erase-flash`) also restores the factory data.

| # | Patterns |
|---|---|
| 01-05 | ROCK 1, ROCK 2, ROCK RIDE, HARD ROCK, ROCK FILL |
| 06-08 | POP 1, POP 2, BALLAD |
| 09-13 | DISCO 1, DISCO 2, FUNK 1, FUNK 2, FUNK 3 |
| 14-16 | NEW WAVE, SYNTH POP, ELECTRO |
| 17-19 | HIP HOP 1, HIP HOP 2, R&B |
| 20-22 | SHUFFLE, BLUES, REGGAE |
| 23-27 | BOSSA NOVA, SAMBA, SALSA, CHA CHA, LATIN PERC |
| 28-30 | MOTOWN, MARCH, DANCE |
| 31-32 | TOM FILL, SNARE ROLL |

The factory patterns are defined as text in `main/patterns.h` (one string per instrument, `.` = no hit, `-` = soft,
`x` = normal, `X` = accent).

## Song

A song is a list of up to 64 patterns. In the page Song choose a pattern with `-` and `+`, then **Insert** it before the selected
line (the last line, End, adds it at the end) or **Replace** the selected one; **Delete** removes the selected line, **Clear** all
of them. The song is saved by itself two seconds after the last change. In song mode (button, or `F2`) Play plays the
song once from the beginning; the selected pattern follows the song, so the name and the grid are the ones of the
playing pattern. The factory song plays ROCK 1 (3 times), ROCK FILL, ROCK 2 (3 times), TOM FILL, ROCK RIDE
(3 times) and SNARE ROLL.

## Sounds

Every factory kit has the 16 instruments of the classic kit: bass drum, snare, rimshot, claps, closed and open
hi-hat, crash, ride, three toms, two congas, cowbell, tambourine and cabasa. Where a machine didn't have an
instrument, the kit has the closest sound of that machine (for example maracas and claves on the TR-808).

| # | Kit | Sounds |
|---|---|---|
| 1 | FD-16 | Synthesized, in the style of the early eighties sampling drum machines (LinnDrum, LM Drum) |
| 2 | ACOUSTIC | Recorded acoustic kit: close and overhead microphones mixed, auxiliary percussion |
| 3 | TR-808 | Synthesized like the Roland TR-808 analog circuits: long bass drum, snappy snare, six oscillator metallic hi-hats and cymbal, cowbell, claps, maracas (TAMB), claves (CABASA) |
| 4 | TR-909 | Synthesized analog drums like the Roland TR-909 (bass drum with a fast pitch sweep, noisy snare), hi-hats and cymbals sampled at 6 bit like on the original |
| 5 | CR-78 | Synthesized like the Roland CompuRhythm CR-78: short soft drums, bongos and conga on the toms, cowbell, tambourine, maracas |
| 6 | LM-1 | Recorded drums processed in the style of the Linn LM-1: tuned, tight, band limited, deep toms, big claps |
| 7 | LM-2 | Recorded drums processed in the style of the LinnDrum LM-2: snare with gated room, full cymbals |
| 8 | DMX | Recorded drums processed in the style of the Oberheim DMX: compressed and saturated, gated snare |

The kits only recall those machines: no sample of the original machines is used. The selected kit is stored by
Save; the instruments with a user sound keep it when the kit changes (Kit sound restores the sound of the kit).

The kits (`main/kit.h`) are generated by `tools/make_kit.py` and stored at 22050 Hz as 16 bit samples (3 MB of
flash: the app has its own partition tables, `partitions.csv` with a 3.9 MB app partition on the 4 MB flash and
`partitions_16mb.csv` for ESP32-S3; flashing takes about 80 seconds). The recorded kits use samples of
[Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums) by Versilian Studios and Karoryfer Samples
(CC0 1.0, public domain). To change the kits: `tools/fetch_samples.sh <dir>` downloads the 31 files used (12 MB),
`python3 tools/make_kit.py --samples <dir>` writes `main/kit.h` (it needs `sox`; `--wav <dir>` also writes every
sound as a WAV file, `--kits fd16,tr808` generates only some kits, `--mulaw` makes 8 bit mu-law kits: half the size,
but the quantization noise is audible on the tails).

The drum machine mixes with 16 bit resolution and the sound generator runs the DAC at 352.8 kHz (16 times the sample
rate) with a noise shaper: the DAC has only 8 bits, and without it the quiet tails of the sounds get a buzzing
distortion at their pitch.

### User sounds from the micro SD card

Load WAV (page Sound) shows the folders and the WAV files of the SD card:

- touch a file to load it into the selected instrument and hear it: several sounds can be tried one after the other
- **Folder as kit** loads, from the current folder, every file named like an instrument:

| Instrument | File | Instrument | File |
|---|---|---|---|
| Bass | `kick.wav` | Tom hi | `tomhi.wav` |
| Snare | `snare.wav` | Tom mid | `tommid.wav` |
| Rimshot | `rimshot.wav` | Tom lo | `tomlo.wav` |
| Claps | `clap.wav` | Conga hi | `congahi.wav` |
| Cl hat | `closedhat.wav` | Conga lo | `congalo.wav` |
| Op hat | `openhat.wav` | Cowbell | `cowbell.wav` |
| Crash | `crash.wav` | Tamb | `tambourine.wav` |
| Ride | `ride.wav` | Cabasa | `cabasa.wav` |

Instruments without a file keep their sound. Any WAV file works: PCM 8, 16, 24 or 32 bit, 32 bit float, mono or
stereo (mixed to mono), any sample rate (converted to 22050 Hz). Sounds are normalized and truncated to 4 seconds.
They are loaded into PSRAM when the board has it (without PSRAM only short sounds fit in memory). The file names
are stored with the kit settings and the sounds are loaded again at startup (when the SD card is present); Kit sound
restores the sound of the selected kit.

## What it demonstrates

- `fabgl::DrumMachine`: 16 sample based instruments played by 24 voices (tuning by resampling with linear
  interpolation, decay envelope, choke groups, click-free retrigger, 16 bit mix) and a sequencer running inside the sound
  generator (exact timing, swing, pattern queue, song, quantized real time recording, erase), in fixed point
- 8 factory kits selected at run time (`DrumMachine::setSample()` while playing)
- `fabgl::DrumSample` (16 bit or mu-law samples from flash or loaded from WAV files, with sample rate conversion) and
  `fabgl::DrumPattern` (32 steps, 3 velocities, text definitions)
- A user interface made with FabTouch (`touch/fabtouch.h`): `Pads` and `StepGrid`, pages that change with the size of the display,
  a theme with its own colors, dialogs with lists, shortcuts with `App::onKey()` and `onKeyUp()`; the faders are a control made for
  the app (`main/views.h`)
- An application split in parts: `main/studio.h` has what the drum machine does, without user interface; `main/pages.h` the user
  interface, without hardware; `main/DrumMachine.cpp` display, sound, SD card and flash memory
- Data stored in NVS with `fabgl::PresetBank` and `fabgl::Preferences`
- The oversampled output of `fabgl::SoundGenerator` (`setOversampling(16)`): 16 bit resolution on the 8 bit DAC

## Hardware

- VGA output (default pins)
- Audio output on GPIO25
- PS/2 keyboard on port 0 and PS/2 mouse on port 1
- Micro SD card (optional, user sounds). Default connections (TTGO VGA32 slot): MISO = GPIO16 (2 on PICO-D4 boards),
  MOSI = GPIO17 (12 on PICO-D4), CLK = GPIO14, CS = GPIO13
- PSRAM (optional): with it the picture is 640x480, without it 480x320 in the middle of the screen. The user sounds longer than a
  few hundred milliseconds need it too

### ESP32-S3

The app also runs on ESP32-S3 boards (tested on the Freenove ESP32-S3 Display FNK0104S, 480x320, and FNK0115Q, 800x480, same build):
touch screen, sound through the I2S output of the board (ES8311 codec or NS4168 amplifier), micro SD card, optional
Bluetooth LE keyboard and mouse (`sdkconfig.defaults.esp32s3`). It needs 16 MB of flash. The 16x oversampling is used only with the
ESP32 DAC (the codec is 16 bit).

The touch controllers of these boards follow two fingers. On the FNK0104S two fingers one above the other are seen as one:
play two pads that are side by side.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#DrumMachine).

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2).
