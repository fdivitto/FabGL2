Sound {#guide_sound}
=====

[TOC]

# Sound generator and channels {#sound_generator}

fabgl::SoundGenerator produces a mono audio signal, either with the internal DAC (GPIO 25 or 26) or with
sigma-delta modulation (almost any GPIO). By default it chooses the DAC on GPIO 25 when the video output is
VGA, and sigma-delta on GPIO 23 when it is composite (which uses the DAC for video). On ESP32-S3 (no DAC) it plays
through an external I2S codec (@ref sound_i2s). Only one SoundGenerator can exist.

The generator mixes any number of *waveform generators* (channels), all derived from fabgl::WaveformGenerator:

| Generator | Sound |
|---|---|
| fabgl::SineWaveformGenerator | sine wave |
| fabgl::SquareWaveformGenerator | square wave with adjustable duty cycle |
| fabgl::TriangleWaveformGenerator | triangle wave |
| fabgl::SawtoothWaveformGenerator | sawtooth wave |
| fabgl::NoiseWaveformGenerator | white noise |
| fabgl::VICNoiseGenerator | noise of the Commodore VIC-20 sound chip |
| fabgl::SamplesGenerator | 8-bit signed samples (sampled sounds) |

See @ref confAudio for the output circuit.


# Playing a sound {#sound_play}

The simplest way to play a note is playSound(): it creates a temporary channel that is destroyed when the
sound ends, and returns immediately.

```cpp
SoundGenerator soundGenerator;

soundGenerator.playSound(SineWaveformGenerator(), 440, 500);         // 440 Hz for 500 ms
soundGenerator.playSound(SquareWaveformGenerator(), 880, 200, 60);   // volume 60 (0..127)
```

Sampled sounds (for example converted from WAV files with `tools/wav2header`) are played with playSamples():

```cpp
soundGenerator.playSamples(explosion_samples, sizeof(explosion_samples), 100);
```

Samples must have the same sample rate as the sound generator (16384 Hz by default).

Game sounds (clicks, bounces, explosions with a falling pitch) are played with playEffect(): a fabgl::SoundEffect
is a short tone with an ADSR envelope and an optional frequency sweep. Each effect runs in a short-lived task and
gets its own channel, so effects overlap:

```cpp
soundGenerator.play(true);
// attack, decay, sustain, release, wave, volume, duration, start Hz, end Hz, sweep
soundGenerator.playEffect({ 2, 1, 127, 3, SoundEffectWave::Square,   127, 12,  977, 0,   SoundEffectSweep::None });   // click
soundGenerator.playEffect({ 5, 0, 127, 39, SoundEffectWave::Triangle, 127, 44, 352, 275, SoundEffectSweep::ToEnd });  // "tuc"
```

See @ref app_ClassicRacer and @ref app_ElMuro.


# Permanent channels {#sound_channels}

For music and sound effects that change over time, attach your own channels and control them directly:

```cpp
SineWaveformGenerator  sine;
SquareWaveformGenerator square;

soundGenerator.attach(&sine);
soundGenerator.attach(&square);

sine.setFrequency(262);   sine.setVolume(80);   sine.enable(true);
square.setFrequency(392); square.setVolume(40); square.enable(true);

soundGenerator.play(true);          // start the output
// ...
square.enable(false);               // mute one channel
soundGenerator.play(false);         // stop the output
```

Channels are disabled when created: call enable(true) to hear them. The overall volume is set with
SoundGenerator::setVolume(). The `Audio`, `Songs`, `SoundChipSimulator`, `Synth` and `DrumMachine` apps show more
complete uses.


# Oversampled output {#sound_oversampling}

The DAC has 8 bits (256 levels). Loud sounds are fine, but the tail of a quiet or decaying sound uses only a few
levels: the rounding error follows the waveform and becomes a buzzing distortion at the pitch of the sound (an
"echo" of the note at the end of a drum or a piano note). SoundGenerator::setOversampling() runs the DAC faster than
the sample rate (with factor 16 and 22050 Hz: 352.8 kHz): every sample is mixed with 16 bit resolution
(WaveformGenerator::getSample16()), interpolated, and converted to 8 bit by a second order noise shaper that moves the
rounding error above the audio band. The audible error drops by about 50 dB: the 8 bit DAC sounds like a 16 bit one.

```cpp
SoundGenerator soundGenerator(22050, GPIO_NUM_25, SoundGenMethod::DAC);

soundGenerator.setOversampling(16);   // before the first play()
```

It is off by default (factor 1: the output is the same as without it). It works only in DAC mode and costs CPU time
in the sound interrupt (about 20 cycles per output sample) and DMA memory (2 * 128 * factor bytes). Only the
generators that override getSample16() gain resolution (fabgl::DrumMachine and fabgl::PolySynth do it); the others are interpolated
from their 8 bit samples, which still removes the steps of the 8 bit output at the sample rate.


# I2S codec output (ESP32-S3) {#sound_i2s}

On ESP32-S3 `SoundGenMethod::Auto` (and `SoundGenMethod::I2S`) send the mix to an external I2S DAC or codec as 16 bit
stereo with MCLK = 256 x sample rate. fabgl::SoundI2SConfig gives the pins, the codec to configure through I2C and the
amplifier enable pin; the default is the one of the board detected by fabgl::Board (SoundI2SConfig::board()):
SoundI2SConfig::FreenoveFNK0104() (ES8311 codec, see fabgl::ES8311) or SoundI2SConfig::FreenoveFNK0115() (NS4168 I2S
amplifier: no codec, no MCLK, no volume control). Applications don't change: the same SoundGenerator code plays on
both targets.

```cpp
// other boards: before the first play()
fabgl::SoundI2SConfig cfg;
cfg.MCLK = 4; cfg.BCLK = 5; cfg.WS = 7; cfg.DOUT = 8;
cfg.codec = fabgl::SoundCodec::ES8311; cfg.I2CSDA = 16; cfg.I2CSCL = 15;
cfg.ampEnable = 1; cfg.ampActiveHigh = false;
fabgl::SoundGenerator::setI2SConfig(cfg);

fabgl::SoundGenerator soundGenerator(22050);
soundGenerator.setCodecVolume(80);     // ES8311 volume, 0..100 (100 = 0 dB)
```

The samples are mixed with 16 bit resolution (WaveformGenerator::getSample16()) by a task on
CoreUsage::quietCore() instead of an interrupt, so the 8 bit quantization of the DAC doesn't exist and
setOversampling() is ignored. `FABGL_HAS_I2S_CODEC` (`fabglconf.h`) tells whether this output is available.


# Microphone (ESP32-S3) {#sound_microphone}

fabgl::Microphone reads the sound input as 16 bit mono samples, at the sample rate of the SoundGenerator. Input and
output work at the same time.

```cpp
fabgl::SoundGenerator soundGenerator(16000);
fabgl::Microphone     microphone;

if (microphone.begin(&soundGenerator)) {        // before the first play()
  int16_t samples[256];
  int count = microphone.read(samples, 256);    // waits for the samples
}
```

The default fabgl::MicrophoneConfig is the one of the board detected by fabgl::Board:

- Freenove FNK0104S: built-in microphone, connected to the ES8311 codec
- Freenove FNK0115Q: the board has **no microphone**. MicrophoneConfig::FreenoveFNK0115External() gives the pins for an
  external I2S microphone, shared with the SD card slot (not tested yet)
- other boards: a configuration with `MicrophoneType::I2S` and the pins of an I2S microphone (INMP441 and similar)
- FabGL Emulator: the microphone of the Mac, or the audio file named by `FABGL_EMU_MIC`

On the classic ESP32 begin() returns false.


# Chord recognition {#sound_chords}

fabgl::ChordRecognizer tells which chord a piano, or another polyphonic instrument, is playing: 36 qualities on the 12
roots, with inversions. It has no hardware dependency: give it the samples with write(), from the microphone or from a
file.

```cpp
fabgl::ChordRecognizer recognizer;
recognizer.begin(16000);                        // about 220 KB, in PSRAM

while (true) {
  int count = microphone.read(samples, 256);
  if (recognizer.write(samples, count) && recognizer.chord().valid()) {
    char name[32];
    fabgl::ChordRecognizer::format(recognizer.chord(), name, sizeof(name));    // "Bbm7(b5)"
    printf("%s  %d%%\n", name, recognizer.confidence());
  }
}
```

For music with many instruments, drums and voices call `recognizer.setSource(fabgl::ChordSource::Song)`: it recognizes only
the 8 most common qualities, without inversions, and answers more slowly (up to about a second), but the melody and the
drums don't disturb it. In this mode chordStart() is the estimated time of the change, that can precede the
previous chord reported, when that one was wrong.

setUseKey() makes the tonality of the last chords decide when two chords are almost equally likely (`Am7` or `A7(#9)`). A foreign chord heard
clearly is still recognized and the key follows the modulations. Call resetKey() when another piece begins. It is off by default.

noteOn() tells the single notes, chordStart() when the chord was attacked (or changed, when it is played legato), tuning() how far the instrument is from 440 Hz.
format() writes the names also in Italian (`SIbm7(b5)`). simplify() reduces a chord to a major, minor or diminished
triad or a dominant seventh (Dm9 -> Dm, G13 -> G7, Bm7(b5) -> Bdim). On ESP32-S3 it takes about 20% of a core: call it from its own
task. The @ref app_ChordFinder app uses both classes; @ref app_SoundScope is a spectrum analyzer,
tuner and oscilloscope made with the microphone.


# Polyphonic synthesizer {#sound_synth}

fabgl::PolySynth plays notes with a pool of voices (8 by default). Each voice (fabgl::SynthVoice) is an oscillator
(sine, square, 25% pulse, triangle or sawtooth) followed by a resonant low-pass filter and shaped by an ADSR
envelope. The filter is a four-pole (24 dB/octave) ladder, like the classic analog synthesizer filters: high
resonance values emphasize the cutoff frequency, the maximum values make it self-oscillate. A second ADSR envelope
(PolySynth::filterEnvelope()) moves the cutoff of each voice, by the amount set with
ResonantLowPassFilter::setEnvelopeAmount(): the classic synth "sweep". A low frequency oscillator
(PolySynth::lfo(), fabgl::SynthLFO: triangle, sine, square, sawtooth or random) modulates the cutoff of all voices
(wah) and the amplitude (tremolo). All voices share
one fabgl::ADSREnvelope and one fabgl::ResonantLowPassFilter, whose parameters can be changed while notes are
playing. When all voices are busy, a new note steals a releasing voice, otherwise the
oldest one.

The voices work at 16 bit resolution: square, pulse and sawtooth are band-limited (PolyBLEP), so their harmonics
above half the sample rate don't fold back as non-harmonic tones. PolySynth mixes the voices into one
SoundGenerator channel (PolySynth::channel()) with an automatic gain of 1 / sqrt(sum of the envelope levels): the
loudness stays about the same when more notes play together and changes smoothly when notes start or end. A soft
limiter bends the peaks instead of clipping them. The mix has 16 bit resolution: with the oversampled output
(SoundGenerator::setOversampling(), see @ref sound_oversampling) quiet sounds, like release tails and low cutoff
settings, don't get the buzz of the 8 bit DAC quantization. Oversampling doesn't change the aliasing of the
oscillators: it is set by the sample rate of the sound generator.

```cpp
SoundGenerator soundGenerator;
PolySynth      synth;

synth.begin(&soundGenerator);            // attaches the voices and starts playing
synth.setWaveform(SynthWaveform::Sawtooth);

synth.envelope().setAttack(10);          // ms
synth.envelope().setDecay(200);          // ms
synth.envelope().setSustain(70);         // percent
synth.envelope().setRelease(300);        // ms

synth.filter().setCutoff(1500);          // Hz (50..7000)
synth.filter().setResonance(0.6f);       // 0 = no resonance .. 1 (self-oscillation above ~0.93)

synth.filterEnvelope().setDecay(400);    // the filter envelope moves the cutoff of each voice...
synth.filterEnvelope().setSustain(20);
synth.filter().setEnvelopeAmount(50);    // ...by up to 50% of the cutoff range (-100..100)

synth.lfo().setWaveform(LFOWaveform::Sine);
synth.lfo().setRate(5.0f);               // Hz (0.1..20)
synth.lfo().setCutoffDepth(20);          // percent: wah
synth.lfo().setAmpDepth(30);             // percent: tremolo

synth.noteOn(60);                        // MIDI note: 60 = C4, 69 = A4 (440 Hz)
// ...
synth.noteOff(60);
```

Envelope and filter run in fixed point inside the sound generator interrupt (the FPU cannot be used there). The
filter coefficients are calculated in floating point when a parameter changes. For user interfaces:
ResonantLowPassFilter::responseDB() returns the filter response at a frequency, cutoffFromPosition() and
resonanceFromPosition() map a 0..100 control to the cutoff (logarithmic scale) and to the resonance,
SynthLFO::rateFromPosition() to the LFO rate, SynthVoice::waveformShape() and SynthLFO::waveformShape() return
the shape of a waveform, fabgl::midiNoteName() and PolySynth::noteFrequency() convert MIDI note numbers.

The arpeggiator (PolySynth::arpeggiator(), fabgl::SynthArpeggiator) plays the held notes one at a time. When it is
enabled, noteOn() and noteOff() add and remove notes of the arpeggio instead of playing them. The mode (fabgl::ArpMode:
up, down, up-down, random, as played) sets the order, the notes are repeated over 1-4 octaves, every step lasts a
division of the beat (fabgl::ArpDivision: 1/4 to 1/32, with triplets) at the tempo, and the gate sets how much of the
step the note sounds. With latch on, the notes keep playing after the keys are released: the next key pressed after
releasing all keys starts a new arpeggio. The arpeggiator runs inside the sound generator interrupt (16 sample
resolution), so the timing doesn't depend on the application.

```cpp
auto & arp = synth.arpeggiator();
arp.setMode(ArpMode::UpDown);
arp.setOctaves(2);
arp.setTempo(120);                       // BPM
arp.setDivision(ArpDivision::Sixteenth);
arp.setGate(50);                         // percent of the step
arp.setLatch(true);
arp.setEnabled(true);

synth.noteOn(60);                        // C major chord, arpeggiated
synth.noteOn(64);
synth.noteOn(67);
```
The @ref app_Synth app is a complete instrument made with it, with a user interface for the fingers and for the mouse (see @ref guide_touch).


# MIDI input over Bluetooth {#sound_blemidi}

fabgl::BLEMIDI makes the ESP32 a Bluetooth LE MIDI device (BLE-MIDI peripheral): it advertises the standard
BLE-MIDI service, a central (an iPad, a Mac, a BLE-MIDI adapter like CME WIDI connected to a MIDI keyboard) connects
to it and sends MIDI messages. The packets are decoded (timestamps, running status, several messages per packet;
system exclusive and Active Sensing are discarded) and the messages (fabgl::MIDIMessage) are queued, read with
BLEMIDI::getMessage(). When the central disconnects an "All Notes Off" (controller 123) is queued for every channel.
BLEMIDI::onMessages is called in the Bluetooth task when new messages are queued: use it to wake the task that reads
them, for example posting a `UIEVT_USER` event to a window (see @ref gui_events), or with fabgl::touch::App::post() (see @ref guide_touch).

```cpp
fabgl::BLEMIDI midi;

extern "C" void app_main() {
  fabgl::BLEMIDI::releaseClassicBTMemory();   // first: before the display allocates its frame buffer
  ...
  midi.begin("FabGL Synth");
  ...
  fabgl::MIDIMessage msg;
  while (midi.getMessage(&msg))
    if ((msg.status & 0xF0) == 0x90 && msg.data2)      // note on (velocity 0 = note off)
      synth.noteOn(msg.data1);
}
```

The NimBLE host must be enabled in the application sdkconfig (`CONFIG_BT_ENABLED`, `CONFIG_BT_NIMBLE_ENABLED`,
`CONFIG_BTDM_CTRL_MODE_BLE_ONLY`; the class documentation lists the suggested options), otherwise BLEMIDI::begin()
returns false. Bluetooth needs a lot of internal RAM: about 23 KB reserved at boot (after releaseClassicBTMemory())
plus 13 KB of static data, then 30-40 KB allocated by NimBLE and the controller (less with smaller NimBLE pools: the
@ref app_Synth sdkconfig.defaults uses about 80 KB in all). The reserved area also splits the internal RAM, so
large buffers get smaller blocks. With a VGA16Controller at 640x480 (150 KB frame buffer) there is not enough
memory: put the frame buffer in PSRAM (see @ref display_psram), or use a smaller viewport.


# Drum machine {#sound_drum}

fabgl::DrumMachine is a sample based drum machine with a step sequencer, in the style of the classic early eighties
drum machines. It plays 16 instruments with 24 voices; every instrument has a sound (fabgl::DrumSample), a level, a
tuning (resampling with linear interpolation, up to one octave up or down), a decay (shortens the sound) and a mute.
Instruments of the same choke group cut each other (the closed hi-hat stops the open hi-hat). A new hit of a
sounding instrument fades the previous one out in a few samples, so retriggering doesn't click.

Sounds are 16 bit linear samples (DrumSampleFormat::PCM16) or 8 bit mu-law samples (DrumSampleFormat::MuLaw, the
companding of the original machines): mu-law takes half the memory, but its quantization noise (about 37 dB below the
signal) follows the waveform and is audible on the tails of the tones with the oversampled output. A DrumSample
refers to constant data (a sound in flash) or loads a WAV file with DrumSample::loadWAV(): PCM 8/16/24/32 bit or
float, mono or stereo, any sample rate (converted to the rate of the sound generator), normalized, stored in the
requested format (16 bit by default). Loaded sounds go to PSRAM when available.

The sequencer runs inside the sound generator, so the timing is exact (16 sample resolution) whatever the
application is doing. A fabgl::DrumPattern has up to 32 steps (1/16 notes); every step stores the velocity of each
instrument (0 = none, 1 = soft, 2 = normal, 3 = accent), plus tempo, swing and name. Patterns can be written as
text (DrumPattern::setRow()).

```cpp
SoundGenerator soundGenerator(22050);
DrumMachine    drums;
DrumSample     kick(kickData, sizeof(kickData) / 2, 22050);   // int16_t data in flash
DrumSample     snare;
DrumPattern    pattern;

drums.begin(&soundGenerator);
drums.setSample(0, &kick);
snare.loadWAV("/sdcard/snare.wav", soundGenerator.sampleRate());
drums.setSample(1, &snare);
drums.setLevel(1, 80);                  // 0..100
drums.setTune(1, -200);                 // cents
drums.setDecay(1, 70);                  // 100 = the whole sound

pattern.setRow(0, "X.......X.x.....");  // '.' none, '-' soft, 'x' normal, 'X' accent
pattern.setRow(1, "....X.......X...");
pattern.tempo = 112;
pattern.swing = 54;                     // 50 = straight .. 75
drums.setPattern(&pattern);
drums.play();

drums.trigger(1, 3);                    // plays an accented snare now
drums.queuePattern(&otherPattern);      // starts at the end of the current pattern
drums.recordHit(1, 2);                  // records at the nearest step (and plays it)
```

DrumMachine::setSong() and playSong() play a list of patterns, setErase() removes the hits of instruments while the
playhead passes, setMetronome() adds a click on every beat. step(), songPosition(), hitCount() and outputLevel()
are polled by the user interface (displays, playhead, pad activity, meters). Like the synthesizer, the drum machine
mixes into one SoundGenerator channel (DrumMachine::channel(): its volume is the master volume) with a soft limiter.
The mix has 16 bit resolution: enable the oversampled output (see @ref sound_oversampling) to keep it on the 8 bit DAC,
otherwise the tails of the tones (bass drum, toms) become a buzzing square wave at their pitch. Without oversampling a
noise gate (DrumMachine::setNoiseGate()) stops a voice when its tail falls to the last steps of the output.
The @ref app_DrumMachine app is a complete drum machine with a user interface made with FabTouch (see
@ref guide_touch); the windows of the GUI have drum controls too (@ref gui_drum_controls).


# MIDI files, SoundFont banks and modules {#sound_midi}

These classes aren't included by `fabgl.h`: include `devdrivers/songplayer.h` (it includes `devdrivers/samplesynth.h` and
`devdrivers/soundfont.h`).

- fabgl::SoundFont opens a SoundFont 2 bank (`.sf2`), in memory (flash) or in a file. The samples of a bank in memory are used where they are; the ones of a file
  are loaded only for the notes asked with want()
- fabgl::SampleSynth plays the instruments of a bank: 16 MIDI channels, volume and modulation envelopes, filters, LFO, reverb and chorus
- fabgl::MIDIFile loads a Standard MIDI File and tells its bars, tempos, markers and lyrics; fabgl::MIDIPlayer plays it
- fabgl::MODPlayer plays the modules of the Amiga (ProTracker and compatible, up to 32 channels)
- fabgl::StreamGenerator is the channel of the SoundGenerator that plays samples made by a task

SampleSynth and MODPlayer use the FPU, that an interrupt can't use: they run in a task, and StreamGenerator::write() waits until there is
room for the samples.

```cpp
#include "devdrivers/songplayer.h"

fabgl::SoundGenerator  soundGenerator(22050);
fabgl::StreamGenerator stream;
fabgl::SoundFont       bank;
fabgl::SampleSynth     synth;
fabgl::MIDIFile        file;
fabgl::MIDIPlayer      player(&synth);

bank.open(bankData, bankSize);                  // const array in flash
synth.begin(22050, 24);                         // sample rate, voices
synth.setFont(&bank);

stream.begin(2048);
soundGenerator.setOversampling(16);             // ESP32: 16 bit resolution on the 8 bit DAC
soundGenerator.attach(&stream);
stream.enable(true);
soundGenerator.play(true);

file.open("/SD/song.mid");
player.setFile(&file);
player.play();

int16_t samples[fabgl::SampleSynth::BLOCK];
while (player.isPlaying()) {                    // in a task of its own, with a high priority
  player.render(samples);
  stream.write(samples, fabgl::SampleSynth::BLOCK);
}
```

Every track has a fabgl::MixerStrip (`player.strip(n)`): gain, mute, solo, level, amounts sent to the reverb and to the chorus, filter. setSpeed() changes the tempo and
SampleSynth::setTranspose() the key. MIDIPlayer::jumpAtBar() continues from another position at the end of the bar, setLoop() repeats a part, setCountIn() and
setMetronome() add the clicks. MODPlayer has the same base class, fabgl::SongPlayer.

MODPlayer::setTranspose() doesn't change the drums. A module doesn't tell which samples are drums: open() recognizes them by their name, or because they are
short sounds always played at the same pitch (detectedDrumSamples()); setDrumSamples() corrects the choice.

The effects of a track can be changed while it plays, without clicks:

```cpp
auto & strip = player.strip(2);
strip.reverb = 90;                              // 0..127, -1 = as asked by the song
strip.filter.set(fabgl::TrackFilterType::LowPass, 800, 2);      // Hz, resonance

modPlayer.setEffects(&synth.effects());         // a module has no reverb of its own: here it uses the one of the synthesizer
```

With a bank in a file, before playing:

```cpp
bank.open("/SD/bank.sf2");
bank.clearWanted();
for (int i = 0; i < file.eventsCount(); ++i) {
  // bank.want(preset, key, velocity) for each note: see Engine::prepareBank() in the SongPlayer app
}
bank.loadWanted(fabgl::SFSampleFormat::PCM16, true);
```

The @ref app_SongPlayer app plays a full arrangement (25-32 voices) with 30-40% of a core on ESP32 at 22050 Hz, and 35-60% with up to 48 voices
on ESP32-S3 at 32000 Hz. Its `linker.lf` puts the code that makes the samples in IRAM: from flash the load depends on how the code shares the cache with the rest
(up to 70% measured on ESP32 for the same song).
