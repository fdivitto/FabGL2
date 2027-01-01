# ChordFinder

Listens to a piano (or a guitar, or another polyphonic instrument) with the microphone and shows the chord that is being
played, in real time, with jazz chord symbols: `Dm9`, `G13`, `A7(b9)`, `F#m7(b5)`. It also has a metronome: play a
sequence of chords in time and ChordFinder writes the chord chart, to be saved and exported.

It can also follow a whole song, with drums, many instruments and voices: select **Source: Song** in the options (see
"Instrument or Song" below).

The user interface is made only for the fingers: large buttons, no keyboard, no mouse. It is available in English, Italian,
French and Spanish.

## Screenshots

| | |
|:---:|:---:|
| ![Live: the chord, its notes, the last chords and the keys heard](screenshots/chordfinder_1.webp)<br>Live: the chord, its notes, the last chords and the keys heard | ![Recording: the chart is written while playing with the metronome](screenshots/chordfinder_2.webp)<br>Recording: the chart is written while playing with the metronome |
| ![The chart at the end, here with Italian note names](screenshots/chordfinder_3.webp)<br>The chart at the end, here with Italian note names | ![Tempo, time signature, metronome and count-in](screenshots/chordfinder_4.webp)<br>Tempo, time signature, metronome and count-in |

## What it demonstrates

- `fabgl::Microphone`: sound input, together with the output of `SoundGenerator`
- `fabgl::ChordRecognizer`: recognition of 36 chord qualities on the 12 roots, inversions included, or of the most common ones in a whole song
- a metronome inside a `WaveformGenerator`, whose time is compared with the attack of the chords
- a touch interface made with FabTouch (`touch/fabtouch.h`), with some controls of its own: the chord, the chart that scrolls while
  it is written, the list of the songs
- exporting a chart to text, MusicXML and PDF

## Hardware

An ESP32-S3 board with a TFT touch display and a microphone, or the [FabGL Emulator](../../../Extras/FabGLEmulator)
(it uses the microphone of the Mac: macOS asks for the permission). It doesn't run on the classic ESP32.

| Board | Microphone |
|---|---|
| Freenove ESP32-S3 Display FNK0104S (480x320) | built in. Tested on this board |
| Freenove ESP32-S3 Display FNK0115Q (800x480) | **this board has no microphone**: connect an external one, see below |

The micro SD card is needed only to export the songs; the songs are saved in the flash memory of the board.

### External microphone for the FNK0115Q

The FNK0115Q has only the amplifier of the speaker. Without a microphone the app starts and shows "No microphone". An I2S
microphone module (INMP441 or similar) can be connected to the expansion connectors:

| Microphone | Board |
|---|---|
| SCK | GPIO 12 (connector P3) |
| WS | GPIO 11 (connector P3) |
| SD | GPIO 13 (connector P3) |
| L/R | GND |
| VDD, GND | 3.3 V, GND (connector P5 or P6) |

These are the pins of the SD card slot, the only free ones: **leave the slot empty**. The songs are then exported to the
serial console only, as text. This connection has not been tested yet.

## Usage

Put the instrument near the board. Four pages, selected with the bar at the bottom:

### Live

Shows the chord that is sounding. Below it its notes (the root in orange), the last chords, and a keyboard with the keys
heard (the lowest one in violet). At the top: level of the microphone and tuning of the instrument.

### Record

- **Tempo**: `-` and `+` (keep them pressed to go faster), or slide the finger on the number, or tap the **Tap** button
  in time
- **Time signature**: 2/4, 3/4, 4/4, 5/4, 6/8, 7/8, 12/8
- **Metronome**: volume, five levels (the first one is silent)
- **Count-in**: one bar of metronome before the recording
- **Play** starts the metronome. Play the chords in time: each one is written in the chart at the nearest beat
- **Stop** shows the chart: **Save**, **Export**, **Delete**, **New**. Delete, and New when the song isn't saved, ask for
  a confirmation

The chart has four bars per row, or two when a bar holds many chords, or one when their names are too long. The sign `%` repeats the chord
of the previous bar. Slide the finger to scroll it.

### Songs

The saved songs, the last one first. Touch one to open it.

### Options

| Option | Values |
|---|---|
| Language | English, Italiano, Français, Español |
| Source | Instrument, or Song (see below) |
| Notes | C D E F G, or DO RE MI FA |
| Chords | Complete, or Simplified (see below) |
| Follow the key | off or on (see below) |
| Symbols | `maj7 m7 m7(b5)`, or triangle, minus and half diminished signs |
| Sensitivity | five levels: raise it when the instrument is far or quiet, lower it in a noisy room |

The options are kept when the board is switched off.

## Instrument or Song

| Source | For | Chords |
|---|---|---|
| Instrument | one piano, guitar... played near the board | all the qualities listed below, inversions included, in about a third of a second |
| Song | recorded or live music with many instruments, drums and voices | major, `m`, `7`, `maj7`, `m7`, `dim`, `sus4`, `m7(b5)`, always in root position |

In a song many notes belong to the melody and not to the chord, so the app waits for enough evidence: a change of chord is
shown up to a second later, and it is less precise than with one instrument. Measured with synthesized songs (drums,
bass, guitar or piano, strings, sung melody) played near the board: root and major/minor right for 80-85% of the time. The
seventh is missed more often. A very loud voice, distorted guitars and fast changes make it worse. In the **Record** page
the music must follow the metronome of the app.

## Follow the key

With **Follow the key** on, the app works out the tonality from the last chords, and uses it when it is undecided between two
chords almost equally likely: after `C`, `Am` and `F`, a doubt between `Dm7` and `D7(#9)` becomes `Dm7`.

- A chord out of the key which is heard clearly is shown as it is: secondary dominants, borrowed chords and modulations
  are not "corrected", and the key follows the modulations
- The key is forgotten when a recording starts, and after 10 seconds of silence
- It works with Source: Instrument. A Song always uses the key

The effect is small: with 8 pieces played near the board, 10 of the 255 chords became right and none wrong. In
simulated recordings it also made a few wrong. Leave it off for atonal music, or to play unrelated chords.

## Simplified chords

With **Chords: Simplified** only major, minor and diminished triads and dominant sevenths are shown, without inversions:

| Chord heard | Shown |
|---|---|
| `C6`, `Cmaj7`, `Cmaj9`, `Cadd9`, `Csus4`, `Caug`, `C/E` | `C` |
| `Dm7`, `Dm9`, `Dm6`, `Dm(maj7)` | `Dm` |
| `G9`, `G13`, `G7(b9)`, `G7sus4` | `G7` |
| `Bdim`, `Bdim7`, `Bm7(b5)` | `Bdim` |

It applies to the live chord, to the charts (also the ones already saved) and to the exported files. The songs always keep the
complete chords: go back to Complete to see them again.

## Exported files

Export writes three files into the folder `ChordFinder` of the SD card:

| File | Use |
|---|---|
| `song_001.pdf` | chart to print |
| `song_001.musicxml` | chart for MuseScore, Finale, Sibelius, Dorico... |
| `song_001.txt` | plain text |

Without an SD card the text is written to the serial console.

## Chords

| Family | Qualities |
|---|---|
| Triads | major, `m`, `dim`, `aug`, `sus2`, `sus4`, `5` |
| Sixths | `6`, `m6`, `6/9`, `m6/9` |
| Sevenths | `7`, `maj7`, `m7`, `m(maj7)`, `m7(b5)`, `dim7`, `7(#5)`, `maj7(#5)`, `7(b5)`, `7sus4` |
| Ninths and more | `add9`, `m(add9)`, `9`, `maj9`, `m9`, `9sus4`, `m11`, `13` |
| Altered | `7(b9)`, `7(#9)`, `7(#11)`, `maj7(#11)`, `7(b9,b13)`, `7(#9,b13)`, `13(b9)` |

An inversion is written with its bass note: `C/E`.

Tips and limits:

- Notes from A1 to C7 are heard. A chord needs about a third of a second to be recognized
- Some chords have the same notes (`C6` and `Am7`): the lowest note decides
- The chords can be played legato, also on an organ: no pause is needed between them. With slow attacks (choirs, soft strings) the
  result is less precise
- With Source: Instrument play one instrument at a time: voices and other instruments add notes
- The metronome uses very high tones, which the recognizer ignores
- Rich chords are the hardest: in a noisy room, or far from the instrument, a tension may be missed

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README. The target is already
ESP32-S3 (set by `sdkconfig.defaults`): `idf.py build flash` is enough.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#ChordFinder).

`main/chordfonts.h` (names of the chords) is generated by `tools/make_fonts.py` from the Barlow Semi Condensed fonts (SIL Open Font License, see
`tools/fonts/OFL.txt`).

## Credits

Copyright (c) 2026 Fabrizio Di Vittorio. Made with [FabGL2](https://github.com/fdivitto/FabGL2) (https://www.fabglib.org), available
under the GPL v3 like the library.
