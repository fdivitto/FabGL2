# SongPlayer

Plays MIDI files, with recorded instruments, and Amiga modules (MOD). Every track has its own strip in a mixer: volume, mute, solo
and level. Tempo and key can be changed while playing, and the Live page is made for playing on a stage over MIDI backing tracks: large
buttons, parts of the song to jump to, lyrics, count-in, set list.

Everything can be done with the fingers only, on the boards with a touch display, or with mouse and keyboard.

**Tutorial (PDF):** the [SongPlayer Tutorial](../../../docs/songplayer/SongPlayer_Tutorial.pdf) starts from the first song and goes on with practicing,
mixer, effects, playing live, and a MIDI player in your own program. Italian translation: [Tutorial di SongPlayer](../../../docs/songplayer/SongPlayer_Tutorial_it.pdf).

## Screenshots

| | |
|:---:|:---:|
| ![Player: the notes of a MIDI file](screenshots/songplayer_1.webp)<br>Player: the notes of a MIDI file | ![Mixer: volume, mute and solo of every track](screenshots/songplayer_2.webp)<br>Mixer: volume, mute and solo of every track |
| ![Live: bar, beats, lyrics and parts of the song](screenshots/songplayer_3.webp)<br>Live: bar, beats, lyrics and parts of the song | ![Player: the patterns of an Amiga module](screenshots/songplayer_4.webp)<br>Player: the patterns of an Amiga module |
| ![Songs: included, on the SD card, set list](screenshots/songplayer_5.webp)<br>Songs: included, on the SD card, set list | ![Mixer on a VGA monitor, 640x480 with 16 colors](screenshots/songplayer_6.webp)<br>Mixer on a VGA monitor, 640x480 with 16 colors |
| ![FX: reverb, chorus and filter of a track](screenshots/songplayer_7.webp)<br>FX: reverb, chorus and filter of a track | |

## What it demonstrates

- `fabgl::SoundFont`: SoundFont 2 banks, from flash or from the SD card (only the samples needed by the song are loaded)
- `fabgl::SampleSynth`: 16 channel synthesizer driven by MIDI messages, with filters, envelopes, reverb and chorus. `fabgl::TrackFilter` and `fabgl::SendEffects`: effects for each track
- `fabgl::MIDIFile`, `fabgl::MIDIPlayer` and `fabgl::MODPlayer`: players of Standard MIDI Files and of modules
- `fabgl::StreamGenerator`: sound prepared by a task and played by `SoundGenerator`
- a complete application made with FabTouch (`fabgl::touch`), for fingers (more than one at a time), mouse and keyboard: the same pages at 480x320, 640x480 and
  800x480, with controls of its own (`main/views.h`): notes and patterns that scroll, mixer strips, list of the songs, large digits

## Hardware

| Board | Screen | Sound |
|---|---|---|
| ESP32 with PSRAM (TTGO VGA32) | VGA 640x480 | 22050 Hz, 32 voices |
| Freenove ESP32-S3 Display FNK0104S | 480x320, touch | 32000 Hz, 48 voices, larger bank of sounds |
| Freenove ESP32-S3 Display FNK0115Q | 800x480, touch | the same. **Not tested on the board yet**, only its screen layout in the FabGL Emulator |

- PSRAM is required, and 4 MB of flash (ESP32) or 16 MB (ESP32-S3)
- Micro SD card, optional: songs, SoundFont banks, mixer settings and set list
- Keyboard and mouse, optional with a touch display: PS/2 on ESP32, Bluetooth on ESP32-S3

It runs in the [FabGL Emulator](../../../Extras/FabGLEmulator) too.

## Usage

The transport bar is always visible: previous, play / pause, stop, next and the time line (touch or drag it to move in the song; the marks are the parts of a
MIDI file). The pages are on the left.

### Songs

**Included** (8 songs), **SD card** (every folder of the card: `.mid`, `.midi`, `.kar`, `.mod`) and **Set list**. Touch a song to play it: it
starts at once. From the set list it is only prepared, and the Live page opens; while another song is playing the set list asks for a second touch: a wrong
touch doesn't stop the music.

`+` adds the song to the set list. In the Set list, **Edit** shows the buttons to change the order and to remove the songs. The set list is saved on the SD
card (`/SD/SongPlayer/setlist.txt`, a path for each line), or in the flash when there is no card.

### Player

The notes of the MIDI file, or the patterns of the module, scroll while playing.

- **Tempo**: beats per minute. Touch the value to return to the original
- **Key**: transposition in semitones, up to two octaves. The drums don't change: in the modules they are recognized by the app, see Mixer
- **Loop A-B**: the first touch sets the start, the second one the end, the third one removes the repetition (MIDI files only)
- **Click**: metronome (MIDI files only)

### Mixer

A strip for each MIDI channel or module channel in use, plus the master.

- **M** silences the track, **S** leaves only the tracks in solo
- the fader moves from where it is: no jumps when it is touched. A double touch returns to 0 dB. The mouse wheel works too
- touch the name of the instrument (MIDI files) to select another one of the 128 General MIDI instruments; **Original** goes back to the one of the song
- in a module (MOD) touch the name of the sample to see all its samples: the ones marked **Drum** don't follow the key. A module doesn't tell which samples are drums, so the
  app looks at their names and at how they are played; touch a sample to correct it, **Auto** goes back to the automatic choice
- **FX** opens the effects of the track, see below. It is highlighted when the track has effects different from the ones of the song
- **All on** removes mutes and solos, **Reset mix**, after a confirmation, brings everything back as in the file

The effects of a track (**FX**), for MIDI files and modules:

- **Reverb**, **Chorus**: how much of the track is sent to the two effects. "song" = the amount written in the MIDI file, that can change while it plays; a module has none
- **No filter**, **Low pass** (removes the high notes and the brightness), **High pass** (removes the bass), with **Frequency** (50 Hz - 12.8 kHz) and **Resonance**
- a double touch on a slider goes back to its initial value, **Original** removes the changes of the track. The arrows select the other tracks

The amounts of reverb and chorus in Setup apply to all the tracks together.

The mixer, the effects, the instruments, the drums of the modules, the tempo and the key are saved for each song: the next time it plays in the same way. Songs of the SD card are saved in `/SD/SongPlayer`,
the included ones in the flash. They are written when the song isn't playing.

### Live

- bar and beats, large enough to be read from a distance
- lyrics, when the file has them, else the next song
- the **parts** of the song (markers of the MIDI file: Verse, Chorus...): touch one to jump there at the end of the current bar, always in time. A file without markers is divided
  in parts of 4 bars, or 8, 16... when it is long
- **Loop part** repeats the part, until it is touched again
- **Click**, **Count-in** (off, 1 or 2 bars)
- **Silence** stops the notes that are sounding, also when a file leaves one on

### Setup

- **Sounds**: the included bank, or a SoundFont (`.sf2`) of the SD card, in the root or in `/SD/SoundFonts`. Large banks work too (tried in the FabGL Emulator with one of 206 MB): only the samples of the
  song are loaded, so with a bank on the SD card a song takes a second or two to load. When they don't fit in the memory the missing ones come from the included bank
- **At the end**: stop, prepare the next song without starting it, play the next one, repeat
- **Count-in**, amount of reverb and chorus
- **State**: voices in use, load of the processor, free memory, interruptions of the sound

### Keyboard

| Key | Function |
|---|---|
| F1 ... F5 | Songs, Player, Mixer, Live, Setup |
| Space or Page Up | Play / pause |
| Page Down | Next song |
| Backspace or Home | Stop |
| Left, Right | Previous / next bar |
| Up, Down, Enter | Select a song and play it |
| 1 ... 9 | Mute of a track. With CTRL: solo |
| + - | Tempo |
| [ ] | Key |
| L | Loop part |
| C | Click |
| P | Silence |
| Delete | Remove the selected song (set list, **Edit**) |
| Tab | Choose a control: then the arrows and Enter act on it, Esc leaves it |
| Esc | Back |

The Bluetooth pedals for page turning send Page Up and Page Down, or the arrows: they should start and change the songs without hands (not tried).

## Limits

- The sound is mono
- MIDI files: General MIDI (with the drum kits and the main GS / XG messages). MIDI input from an instrument is not supported
- Modules: ProTracker and compatible, 4 to 32 channels, 31 samples. Not XM, S3M or IT

## Sources

- `main/SongPlayer.cpp`: start, loading task, timer of the pages
- `main/pages.h`: the pages and what their commands do; `main/views.h`: the controls of this app
- `main/engine.h`: loaded song, synthesizer and sound task; `main/songs.h`: included songs and sounds; `main/options.h`: options and set list

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#SongPlayer).

- `main/banks/*.sf2` are made by `tools/make_bank.py` from MuseScore_General.sf2
- `main/songs`: `tools/make_songs.py` writes the original songs
- `main/digits.h` (large digits of the Live page) is made by `tools/make_digits.py` from the Barlow Semi Condensed fonts (SIL Open Font License, see `tools/fonts/OFL.txt`)

## Credits

Copyright (c) 2026 Fabrizio Di Vittorio. Made with [FabGL2](https://github.com/fdivitto/FabGL2) (https://www.fabglib.org), available
under the GPL v3 like the library.

- Sounds: reduced versions of MuseScore_General.sf2 (MIT license) by S. Christian Collins, from FluidR3Mono by Michael Cowgill and FluidR3 by Frank Wen. Temple blocks by Ethan
  Winer, drumline cymbals by Michael Schorsch. See [main/banks/LICENSE.md](main/banks/LICENSE.md)
- Songs: Night Drive, Corner Cafe, Copper Sky and Pocket Robot by Fabrizio Di Vittorio; pieces of Scott Joplin, Johann Sebastian Bach and Edvard Grieg from the Mutopia Project (Public
  Domain). See [main/songs/README.md](main/songs/README.md)
