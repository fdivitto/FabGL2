# Synth

**FabGL Synth**: an 8-voice polyphonic synthesizer played with the PS/2 keyboard (like a piano), with the mouse
on an on-screen keyboard or from a MIDI keyboard over Bluetooth LE (BLE-MIDI). Each voice has its own ADSR envelopes and resonant low-pass filter, all computed in
fixed point inside the sound generator interrupt. An arpeggiator with latch plays the held notes one at a time.
64 presets with classic synthesizer sounds can be edited and saved.

## Screenshots

| | |
|:---:|:---:|
| ![Oscillator, envelope and filter panels, presets, arpeggiator and piano keyboard (preset 01 BRASS SECTION)](screenshots/synth_1.webp)<br>Oscillator, envelope and filter panels, presets, arpeggiator and piano keyboard (preset 01 BRASS SECTION) | ![Playing a chord: the pressed keys are highlighted and the VOICES leds show the active voices](screenshots/synth_2.webp)<br>Playing a chord: the pressed keys are highlighted and the VOICES leds show the active voices |

## Screen

A dark "hardware synth" panel with a custom 16-color palette in a 640x480 video mode. With PSRAM the frame buffer
goes there and has all the 480 lines (taller piano). Without PSRAM it has 400 lines, centered (black bands at the top
and at the bottom: Bluetooth doesn't leave enough internal memory for 480 lines):

- **Header**: the MIDI led is green while a BLE-MIDI device is connected; eight leds show the voices activity
  (green = playing, amber = releasing)
- **Oscillator**: the OSC / LFO selector chooses the page.
  - OSC: the selected waveform and one tile for each waveform (Sine, Square, Pulse 25%, Triangle, Sawtooth)
  - LFO (low frequency oscillator, shared by all voices): one tile for each LFO waveform (Triangle, Sine, Square,
    Sawtooth, Random) and three knobs: Rate (0.1-20 Hz, logarithmic), Cutoff (0-100 %: how much the LFO moves the
    filter cutoff; 100 % = up and down by half the cutoff range, about 3.5 octaves), Amp (0-100 %: tremolo depth;
    100 % = from full level down to silence)
- **Envelope (ADSR)**: the AMP / FILTER selector chooses the envelope to edit: the amplitude envelope or the filter
  envelope (it moves the cutoff frequency). Envelope shape and four knobs: Attack (0-1000 ms), Decay (0-1000 ms),
  Sustain (0-100 %), Release (0-2000 ms)
- **Low-pass filter** (4-pole ladder, 24 dB/octave): the filter frequency response, the On/Off switch and three
  knobs: Cutoff (50-7000 Hz, logarithmic), Resonance (0-100 %; above about 93 % the filter self-oscillates and
  sings at the cutoff frequency), Env Amt (-100..+100 %: how much the filter envelope moves the cutoff; 100 % =
  the whole range, about 7 octaves; negative values move it down)
- **Preset**: number and name of the selected preset (a `*` follows the name when the sound has been changed),
  the arrow buttons select the previous / next preset, SAVE and RESET (see Presets below)
- **Octave**: the arrow buttons move the keyboard down and up one octave (from C1 to C6)
- **Master volume**: a segmented level bar
- **Arpeggiator** (see Arpeggiator below): ARP and LATCH switches, MODE and OCT tiles, TEMPO bar, RATE tiles,
  GATE bar
- **On-screen keyboard**: two octaves plus the final C. Keys pressed from the PS/2 keyboard, from the mouse and from
  MIDI are highlighted; the letters of the PS/2 keys are drawn on the keys

All the controls change the sound while you play, and the graphs follow them.

Knobs: drag up or down with the mouse button pressed, or use the mouse wheel; double click restores the initial
value. Master volume, tempo and gate: click or drag on the bar, or use the mouse wheel.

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

With the mouse, click a key of the on-screen keyboard; drag with the button pressed to slide between notes
(glissando).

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
inside the two octaves shown light up the on-screen keys. When the device disconnects the notes it was holding are
released. One device at a time.

## Arpeggiator

When ARP is on, the held keys are not played together: the arpeggiator plays them one at a time, in a loop, at the
tempo. Keys pressed while others are held are added to the arpeggio, released keys are removed.

| Control | Values |
|---|---|
| ARP | On / off (`F1`). Turning it on while keys are held starts the arpeggio from them |
| LATCH | On / off (`F2`). On: the notes keep playing after the keys are released; the next key pressed after releasing all keys starts a new arpeggio. Turning it off stops the notes whose keys are not held |
| MODE | UP (low to high), DOWN (high to low), UP/DN (up then down, the top and bottom notes are not repeated), RAND (random), ORDER (in the order the keys were pressed) |
| OCT | 1-4: the notes are repeated one octave higher for each octave |
| TEMPO | 30-300 BPM (beats, quarter notes, per minute) |
| RATE | Length of a step: 1/4, 1/8, 1/8T (triplet), 1/16, 1/16T, 1/32 of a whole note |
| GATE | 5-100 %: how much of the step the note sounds (100 % = legato) |

The arpeggio starts as soon as the first key is pressed. Up to 16 notes are arpeggiated. The arpeggiator runs inside
the sound generator interrupt, so its timing doesn't depend on the user interface.

## Presets

A preset stores all the controls: waveform, both envelopes, filter (switch, cutoff, resonance, envelope amount),
LFO (waveform, rate, depths) and arpeggiator (all its controls, ARP and LATCH included). Selecting a preset sets the controls; then every control can be changed, and a
`*` after the preset name shows that the sound differs from the stored one. Changes are lost when another preset is
selected, unless they are saved.

- **SAVE** opens a dialog: choose the destination preset with the arrows (by default the current one) and type the
  name (up to 16 characters, stored in upper case), then press SAVE. The sound is stored in the NVS flash partition
  and survives power off.
- **RESET** loads the factory sound of the current preset into the controls (it is not stored until SAVE: select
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
- The synth controls of the GUI: `uiKnob`, `uiToggleSwitch`, `uiLevelBar`, `uiLedBar`, `uiStepper`,
  `uiTileSelector` (with tiles painted by the application), `uiGraph` (with overlays painted by the application)
  and `uiPianoKeyboard`
- A `uiStyle` that themes all the controls through style class IDs
- A modal dialog (`uiFrame`, `uiStepper`, `uiTextEdit`, `uiButton`) and data stored in NVS with `fabgl::Preferences`
- A custom palette on `VGA16Controller` (`setPaletteItem()`)
- Key down / key up handling with virtual keys: the PS/2 keyboard and the mouse press the same piano keys
- `fabgl::BLEMIDI`: MIDI input over Bluetooth LE (NimBLE). The Bluetooth task wakes the GUI with a `UIEVT_USER`
  event (`uiApp::postEvent()`): the frame reads the messages and plays them in the GUI task
- A viewport smaller than the video mode (`setResolution(VGA_640x480_60Hz, 640, 400)`) and the memory settings for
  Bluetooth with a VGA frame buffer (`BLEMIDI::releaseClassicBTMemory()` before the display, reduced NimBLE pools in
  `sdkconfig.defaults`, drawing queue of 1024 primitives): about 18 KB of internal RAM stay free
- The frame buffer in PSRAM when the board has it (`setFrameBufferCaps()`, `sdkconfig.defaults.esp32`): 640x480 and
  about 130 KB of internal RAM free

## Hardware

- VGA output (default pins)
- Audio output on GPIO25
- PS/2 keyboard on port 0 and PS/2 mouse on port 1
- Optional PSRAM (TTGO VGA32 v1.4, ESP32-SBC-FabGL...): full 640x480 screen
- Optional: a BLE-MIDI central (the ESP32 Bluetooth is used, no extra hardware on the board)

### ESP32-S3

The app also runs on ESP32-S3 boards (tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q, same build): TFT
with touch screen, sound through the I2S output of the board (ES8311 codec or NS4168 amplifier,
`sdkconfig.defaults.esp32s3`). On the 800x480 panel of the FNK0115Q the VGA layout (640x480, all the panels) is shown
centered. On the 480x320 screen of the FNK0104S the panels are split in three pages, chosen by the OSC/ENV, FILTER
and ARP tabs in the header; the piano stays at the bottom:

- OSC/ENV: oscillator (and LFO) and envelope panels
- FILTER: filter panel, presets (selector, SAVE / RESET), octave and master volume
- ARP: the arpeggiator

The touch screen is multitouch (two fingers, the limit of the FT6336U controller): two fingers on the piano play two
notes, and a finger that slides along the keys changes note. While one finger holds a note, the other one works the
controls (for example the CUTOFF knob in the FILTER page): there is no pointer, each finger works the control it
touches. Knobs follow the finger up/right or down/left from where it touched (the value never jumps), a double tap
restores the default value. Tabs, buttons and selectors react to a tap. The touch controller can't tell apart two
fingers one above the other (same horizontal position): hold a note away from the knob you turn (for example the
higher keys while turning a knob on the left). Input is the touch screen and BLE-MIDI: the Bluetooth
keyboard host can't run together with BLE-MIDI, so there is no keyboard on this board.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#Synth).

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2).
