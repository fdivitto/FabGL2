# SoundScope

Listens to the microphone and shows the sound in real time: spectrum analyzer, tuner for synthesizers, guitar and bass, and
waveform display. Useful to tune an instrument, to see what a filter or an oscillator does, and to look for resonances and
hum in a room.

The user interface is made for the fingers with [FabTouch](../../LibraryFeatures/TouchUI), like the one of [ChordFinder](../ChordFinder). It is available in English,
Italian, French and Spanish.

## Screenshots

| | |
|:---:|:---:|
| ![Spectrum of a sawtooth wave, with its harmonics](screenshots/soundscope_1.webp)<br>Spectrum of a sawtooth wave, with its harmonics | ![Sonogram of a frequency sweep](screenshots/soundscope_2.webp)<br>Sonogram of a frequency sweep |
| ![Tuner: a guitar string 12 cents flat](screenshots/soundscope_3.webp)<br>Tuner: a guitar string 12 cents flat | ![Oscilloscope: a square wave](screenshots/soundscope_4.webp)<br>Oscilloscope: a square wave |
| ![Level of the harmonics of a note](screenshots/soundscope_5.webp)<br>Level of the harmonics of a note | ![Cascade: the spectra of the last seconds](screenshots/soundscope_6.webp)<br>Cascade: the spectra of the last seconds |
| ![Bands of a third of octave: pink noise is flat](screenshots/soundscope_7.webp)<br>Bands of a third of octave: pink noise is flat | ![Envelope of a plucked string, in dB](screenshots/soundscope_8.webp)<br>Envelope of a plucked string, in dB |

## What it demonstrates

- `fabgl::Microphone` at 48 kHz, read by its own task
- real time FFT on ESP32-S3, with the working memory inside the chip, and pitch detection with autocorrelation
- a touch interface made with FabTouch (`touch/fabtouch.h`), with some controls of its own: spectrum, tuner and waveform, drawn
  25 times per second with antialiased curves

## Hardware

An ESP32-S3 board with a TFT touch display and a microphone, or the [FabGL Emulator](../../../Extras/FabGLEmulator)
(it uses the microphone of the Mac: macOS asks for the permission). It doesn't run on the classic ESP32.

| Board | Microphone |
|---|---|
| Freenove ESP32-S3 Display FNK0104S (480x320) | built in. Tested on this board |
| Freenove ESP32-S3 Display FNK0115Q (800x480) | **this board has no microphone**: an external one is needed, connected as described in the README of [ChordFinder](../ChordFinder). Not tested |

## Usage

At the top there are the level of the microphone and the **Hold** button, that freezes the sound: a frozen sound can still be
examined with the other views and time scales. The bar at the bottom selects the page. A finger that slides
sideways does it too, except on the graph of the spectrum, where it reads a point.

### Spectrum

| View | Shows |
|---|---|
| Bars | bands of a fraction of octave, as the analyzers used in acoustics: pink noise is a flat line |
| Line | the spectrum from 20 Hz to 20 kHz |
| Both | the line over the bars |
| Sonogram | the last 17 seconds: time from left to right, frequency upwards, level as color |
| Cascade | the spectra of the last 3 seconds one behind the other: which frequencies fade first |
| Harmonics | level of the first 16 harmonics of a note, in dB from the strongest, and total harmonic distortion |

The first line shows frequency, note and level of the highest peak. Touch the graph to read another point.

### Tuner

- **Synth**: every note from C1 to C8. Below the scale, the deviation in the last seconds: an oscillator that drifts, or a vibrato
- **Guitar** (E A D G B E) and **Bass** (E A D G): the nearest string. Touch a string to listen only to that one, for a string
  very far from its note; touch it again to go back

The note is green within 3 cents. `-` and `+` change the reference, from A4 = 415 to 466 Hz.

### Waveform

| View | Shows | `-` `+` |
|---|---|---|
| Scope | the wave, held still by a trigger that follows its shape | time per division, 0.1 to 20 ms; gain, automatic or x1 to x200 |
| Envelope | peak (dark) and RMS (light) level in time: attack, decay, reverberation | seconds, 1 to 10; dB or linear scale |
| Phase | the wave against itself delayed: a closed figure that depends on the timbre, a circle for a sine | delay, in fractions of the period; gain |

The first line shows note, peak and RMS levels, and crest factor (peak minus RMS: 0 dB = square wave, 3 dB = sine, more
than 10 dB = percussive sounds).

### Options

| Option | Values |
|---|---|
| Language | English, Italiano, Français, Español |
| Notes | C D E, or DO RE MI |
| Microphone | gain, five levels: lower it when the level goes to the red |
| Response | time of the average of the spectrum |
| Resolution | distance of the lines of the FFT: 3 Hz separates the low notes better, 12 Hz follows the fast sounds |
| Bars/octave | 1, 3, 6 or 12 |
| Weighting | Z (none), A or C, for the spectrum |
| Peak hold | shows the highest levels of the last second |
| Range | height of the scale of the spectrum |
| Top level | follows the sound, or always 0 dB |

The options are kept when the board is switched off.

## Precision and limits

- The levels are in dB from the maximum of the microphone (dBFS): they are **not** sound pressure levels (dB SPL), which need a
  calibrated microphone
- The response of the built in microphone isn't flat: compare sounds with each other, more than reading absolute values
- Tuner: within 0.1 cents with steady synthesized waves, also when they are played by a speaker near the board. It hears one note at a time
- Two frequencies nearer than about two lines of the FFT are seen as one
- The hum of the mains (50 or 60 Hz) is often visible in a quiet room. The tuner ignores it

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README. The target is already
ESP32-S3 (set by `sdkconfig.defaults`): `idf.py build flash` is enough.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#SoundScope).

`main/notefonts.h` (notes of the tuner, sharp sign) is generated by `tools/make_fonts.py` from the Barlow Semi Condensed fonts (SIL Open Font License, see
`tools/fonts/OFL.txt`).

## Credits

Copyright (c) 2026 Fabrizio Di Vittorio. Made with [FabGL2](https://github.com/fdivitto/FabGL2) (https://www.fabglib.org), available
under the GPL v3 like the library.
