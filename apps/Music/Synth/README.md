# Synth

**FabGL Synth**: an 8-voice polyphonic synthesizer played with the fingers on a touch display, with the mouse on the
on-screen piano, with the PS/2 keyboard (like a piano) or from a MIDI keyboard over Bluetooth LE (BLE-MIDI). Each voice
has its own ADSR envelopes and resonant low-pass filter, all computed in fixed point inside the sound generator
interrupt. An arpeggiator with latch plays the held notes one at a time. 64 presets with classic synthesizer sounds can
be edited and saved.

## Screenshots

| | |
|:---:|:---:|
| ![Oscillator and LFO on the 480x320 display](screenshots/synth_1.webp)<br>Oscillator and LFO on the 480x320 display | ![Playing a chord while a finger moves cutoff and resonance on the response of the filter](screenshots/synth_2.webp)<br>Playing a chord while a finger moves cutoff and resonance on the response of the filter |
| ![The two envelopes: the points of the graphs can be dragged](screenshots/synth_3.webp)<br>The two envelopes: the points of the graphs can be dragged | ![Arpeggiator](screenshots/synth_4.webp)<br>Arpeggiator |
| ![List of the presets](screenshots/synth_5.webp)<br>List of the presets | ![The whole sound in one page on a VGA monitor, with the keys of the PS/2 keyboard on the piano](screenshots/synth_6.webp)<br>The whole sound in one page on a VGA monitor, with the keys of the PS/2 keyboard on the piano |

## Screen

The same program draws 640x480 on a VGA monitor, 800x480 and 480x320 on the touch displays. At the top there are the
preset and the buttons of the pages, at the bottom the piano, always there. On the larger screens the pages are three:
Sound (oscillator, amplitude envelope, filter), Modulation (LFO, filter envelope, arpeggiator) and Setup. At 480x320
they are five: Osc, Env, Filter, Arp, Setup.

- **Preset**: number and name. A dot at the right tells that the sound has been changed. Touch the name for the list of
  the presets, the arrows for the previous and the next one
- **Oscillator**: the waveform: sine, square, pulse 25%, triangle, sawtooth
- **LFO** (low frequency oscillator, shared by all the voices): the waveform (triangle, sine, square, sawtooth, random)
  and three knobs: Rate (0.1-20 Hz, logarithmic), Filter (0-100 %: how much the LFO moves the filter cutoff; 100 % = up
  and down by half the cutoff range, about 3.5 octaves), Amp (0-100 %: tremolo depth; 100 % = from full level down to
  silence)
- **Amp envelope** and **Filter envelope** (ADSR): Attack (0-1000 ms), Decay (0-1000 ms), Sustain (0-100 %), Release
  (0-2000 ms). Drag the points of the graph, or turn the knobs
- **Low-pass filter** (4-pole ladder, 24 dB/octave): the frequency response, an on/off switch and three knobs: Cutoff
  (50-7000 Hz, logarithmic), Resonance (0-100 %; above about 93 % the filter self-oscillates and sings at the cutoff
  frequency), Envelope (-100..+100 %: how much the filter envelope moves the cutoff; 100 % = the whole range, about 7
  octaves; negative values move it down). A finger on the graph moves the cutoff (left, right) and the resonance (up, down)
- **Arpeggiator**: see below
- **Setup**: volume, Save preset, Factory sound (see Presets)
- **Piano**: two octaves plus the final C; the arrows at its left move it one octave up and down (from C1 to C6). The
  keys pressed by a finger, by the PS/2 keyboard and by MIDI are lit. Above it, the MIDI dot is green while a BLE-MIDI
  device is connected, and eight dots show the voices (green = playing, yellow = releasing)

All the controls change the sound while you play, and the graphs follow them.

Knobs: drag up or down (or right and left), or use the mouse wheel; two taps or a double click restore the initial value.

## Keys

The PS/2 keyboard works like a piano keyboard (two rows of keys, the upper row gives the black keys):

```
  W E   T Y U   O P   ]          black keys:  C# D#  F# G# A#  C# D#  F#
 A S D F G H J K L ; '           white keys: C  D  E  F  G  A  B  C  D  E  F
```

| Key | Action |
|---|---|
| `A` `W` `S` `E` `D` `F` `T` `G` `Y` `H` `U` `J` `K` `O` `L` `P` `;` `'` `]` | Notes, from C to F# of the next octave (on the Italian layout `ò`, `à`, `+` replace `;`, `'`, `]`) |
| `Z` / `X` | Octave down / up |
| `1` ... `5` | Select the waveform |
| `PGUP` / `PGDN` | Previous / next preset |
| `F1` | Arpeggiator on / off |
| `F2` | Arpeggiator latch on / off |

With the mouse or with a finger, press a key of the on-screen piano, and slide to the other notes (glissando).

When more than 8 notes are requested, the synth reuses a voice that is releasing, otherwise the oldest one.

## MIDI over Bluetooth

The synth is a Bluetooth LE MIDI device named **FabGL Synth**. Any BLE-MIDI central can play it:

- a MIDI keyboard through a BLE-MIDI adapter, like CME WIDI (Master, Jack, Uhost): the adapter finds the synth and
  connects automatically. If it doesn't, check that the adapter is not paired with a phone or tablet (turn off
  their Bluetooth) or pair them once with the WIDI app (Group Auto Learn)
- an iPad, iPhone or Mac with a MIDI app that connects to Bluetooth MIDI devices (on the Mac: Audio MIDI Setup,
  MIDI Studio, Bluetooth Configuration)

Notes are received on any channel: Note On / Note Off (velocity is ignored), All Notes Off and All Sound Off
(controllers 123 and 120). MIDI notes play like the PS/2 keys: with the arpeggiator on they are arpeggiated. Notes
inside the two octaves shown light the keys of the on-screen piano. When the device disconnects the notes it was holding are
released. One device at a time.

## Arpeggiator

When the arpeggiator is on, the held keys are not played together: the arpeggiator plays them one at a time, in a loop, at the
tempo. Keys pressed while others are held are added to the arpeggio, released keys are removed.

| Control | Values |
|---|---|
| Arpeggiator | On / off (`F1`). Turning it on while keys are held starts the arpeggio from them |
| Latch | On / off (`F2`). On: the notes keep playing after the keys are released; the next key pressed after releasing all keys starts a new arpeggio. Turning it off stops the notes whose keys are not held |
| Mode | Up (low to high), Down (high to low), Up / down (the top and bottom notes are not repeated), Random, As played (in the order the keys were pressed) |
| Octave | 1-4: the notes are repeated one octave higher for each octave |
| Tempo | 30-300 BPM (beats, quarter notes, per minute) |
| Step | Length of a step: 1/4, 1/8, 1/8T (triplet), 1/16, 1/16T, 1/32 of a whole note |
| Gate | 5-100 %: how much of the step the note sounds (100 % = legato) |

The arpeggio starts as soon as the first key is pressed. Up to 16 notes are arpeggiated. The arpeggiator runs inside
the sound generator interrupt, so its timing doesn't depend on the user interface.

## Presets

A preset stores all the controls: waveform, both envelopes, filter (switch, cutoff, resonance, envelope amount),
LFO (waveform, rate, depths) and arpeggiator (all its controls, on/off and latch included). Selecting a preset sets the controls; then every control can be changed, and a
dot after the preset name shows that the sound differs from the stored one. Changes are lost when another preset is
selected, unless they are saved.

- **Save preset** (page Setup) opens a dialog: choose the destination preset with - and + (by default the current one),
  type the name (up to 16 characters, stored in upper case), then touch Save. The sound is stored in the NVS flash partition
  and survives power off.
- **Factory sound** loads the factory sound of the current preset into the controls (it is not stored until you save it: select
  the preset again to get back the saved sound).

Presets saved by an older version of the app (without arpeggiator) are loaded with the arpeggiator off.
The synth starts with preset 01. Erasing the flash (`idf.py erase-flash`) restores all the factory
presets. The factory sounds are defined in `main/presets.h`:

| # | Group | Presets |
|---|---|---|
| 01-08 | Brass | BRASS SECTION, SYNTH BRASS, SOFT HORNS, TRUMPET, BRASS STAB, POLY BRASS, FANFARE, LOW BRASS |
| 09-18 | Strings and pads | STRING ENSEMBLE, SLOW STRINGS, WARM PAD, GLASS PAD, SWEEP PAD, CHOIR, DARK PAD, PWM PAD, SPACE PAD, VOX HUMANA |
| 19-28 | Leads | SAW LEAD, SQUARE LEAD, RESO LEAD, MINI LEAD, SINE WHISTLE, FLUTE, OBOE, CLARINET, SCREAM LEAD, ACID LEAD |
| 29-38 | Bass | MOOG BASS, ACID BASS, SUB BASS, SQUARE BASS, PLUCK BASS, FAT BASS, WOBBLE BASS, RUBBER BASS, FUNK BASS, DEEP BASS |
| 39-46 | Keys and organs | ORGAN, JAZZ ORGAN, ELECTRIC PIANO, CLAVINET, HARPSICHORD, SYNTH PIANO, VIBES, ACCORDION |
| 47-54 | Plucks and bells | PLUCK, HARP, KOTO, MARIMBA, BELL, MUSIC BOX, STEEL DRUM, PIZZICATO |
| 55-64 | Sequencer sounds and effects | ARP SYNTH, BLIP, SAMPLE AND HOLD, TREMOLO KEYS, WAH SYNTH, SIREN, SPACE WIND, SCI-FI DRONE, HELICOPTER, INIT |

ARP SYNTH (55) and BLIP (56) have the arpeggiator on, with latch: hold a chord and release it.

The oscillator has no pitch modulation: "vibrato" presets use a light tremolo, and the "wind" and "drone"
sounds use the filter resonance instead of noise.

## What it demonstrates

- `fabgl::PolySynth`: a pool of `SynthVoice` objects (band-limited oscillator, resonant low-pass filter, amplitude
  and filter ADSR envelopes) and a shared `SynthLFO`, mixed into one `fabgl::SoundGenerator` channel, with shared `ADSREnvelope` and
  `ResonantLowPassFilter` parameters. The DSP runs in 16 bit fixed point inside the sound generator interrupt
  (Q28 four-pole zero-delay-feedback ladder)
- The oversampled DAC output (`SoundGenerator::setOversampling(16)`: 16 KHz x 16 with noise shaping), so the 16
  bit mix of the synth keeps its resolution on the 8 bit DAC (no buzz on quiet sounds and release tails)
- `fabgl::SynthArpeggiator` (`PolySynth::arpeggiator()`): arpeggiator with latch, timed inside the sound generator
- [FabTouch](https://www.fabglib.org/guide_touch.html) (`touch/fabtouch.h`), the user interface for touch displays, also with mouse and keyboard: `Piano` played
  by two fingers, by the keyboard and by MIDI, `Knob`, pages that change with the size of the display, a theme of its own (`Pages::setTheme()`), dialogs with
  `ListView` and `TextField`
- Controls made by the application (`views.h`): graphs whose points are moved by the finger, choices with pictures
- Keys of a real keyboard held as on an instrument: `App::onKey()` and `App::onKeyUp()`
- A program divided in parts: `player.*` (sound and notes, without a user interface), `pages.*` and `views.*` (user interface, without hardware), `Synth.cpp`
  (display, sound, Bluetooth, flash)
- Data stored in NVS with `fabgl::PresetBank`, with the version of the records
- `fabgl::BLEMIDI`: MIDI input over Bluetooth LE (NimBLE). The Bluetooth task asks the task of the user interface to play the messages with `App::post()`
- The memory settings for Bluetooth: `BLEMIDI::releaseClassicBTMemory()` before the display, reduced NimBLE pools in `sdkconfig.defaults`

## Hardware

- VGA output (default pins)
- Audio output on GPIO25
- PS/2 keyboard on port 0 and PS/2 mouse on port 1
- PSRAM (TTGO VGA32 v1.4, ESP32-SBC-FabGL...) for the 640x480 screen. Without PSRAM the app shows the pages of the 480x320 display in the
  middle of the screen: Bluetooth doesn't leave enough internal memory for more
- Optional: a BLE-MIDI central (the ESP32 Bluetooth is used, no extra hardware on the board)

### ESP32-S3

The app also runs on ESP32-S3 boards with a touch display: Freenove ESP32-S3 Display FNK0104S (480x320, tested) and FNK0115Q
(800x480), same build. The sound comes from the I2S output of the board (ES8311 codec or NS4168 amplifier, `sdkconfig.defaults.esp32s3`).

Two fingers on the piano play two notes, and while one finger holds a note the other one works the controls, for example the cutoff. Knobs follow the
finger from where it touched: the value never jumps. The touch controller of the FNK0104S can't tell apart two fingers one above the other (same horizontal
position): hold a note away from the knob you turn.

Input is the touch screen and BLE-MIDI: the Bluetooth keyboard host can't run together with BLE-MIDI, so a Bluetooth keyboard can't be used here.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#Synth).

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2).
