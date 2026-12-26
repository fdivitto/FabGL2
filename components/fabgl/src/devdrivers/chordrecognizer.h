/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::ChordRecognizer: real time recognition of the chords in a sound
 */


#include <stdint.h>
#include <stddef.h>


namespace fabgl {


/** \ingroup Enumerations
 * @brief Quality of a chord recognized by ChordRecognizer (see ChordRecognizer::suffix() for the names)
 */
enum class ChordType : uint8_t {
  Major, Minor, Diminished, Augmented, Sus2, Sus4, Power,
  Six, MinorSix, SixNine, MinorSixNine,
  Seven, MajorSeven, MinorSeven, MinorMajorSeven, HalfDiminished, DiminishedSeven,
  SevenSharpFive, MajorSevenSharpFive, SevenFlatFive, SevenSus4,
  Add9, MinorAdd9,
  Nine, MajorNine, MinorNine, NineSus4,
  SevenFlatNine, SevenSharpNine, SevenSharpEleven, MajorSevenSharpEleven,
  SevenFlatNineFlatThirteen, SevenSharpNineFlatThirteen, SevenFlatNineThirteen,
  MinorEleven, Thirteen,
  Count
};


/** \ingroup Enumerations
 * @brief Style of the chord symbols
 */
enum class ChordStyle : uint8_t {
  Text,       /**< maj7, m7, m7(b5), dim7 */
  Symbols,    /**< Triangle, minus, half diminished and degree signs (see ChordRecognizer::suffix()) */
};


/** \ingroup Enumerations
 * @brief Kind of sound listened by ChordRecognizer
 */
enum class ChordSource : uint8_t {
  Instrument,   /**< One polyphonic instrument (piano, guitar...): all the qualities, inversions, fast response */
  Song,         /**< Many instruments, drums and voices: only the most common qualities, no inversions, slower response */
};


/**
 * @brief A chord: root, quality and bass note
 *
 * @ingroup audio
 */
struct Chord {
  int8_t    root = -1;                  /**< Pitch class of the root (0 = C ... 11 = B), -1 = no chord */
  ChordType type = ChordType::Major;    /**< Quality */
  int8_t    bass = -1;                  /**< Pitch class of the bass note (same as root when not inverted) */

  /** @brief True when there is a chord */
  bool valid() const { return root >= 0; }

  bool operator==(Chord const & c) const { return root == c.root && (root < 0 || (type == c.type && bass == c.bass)); }
  bool operator!=(Chord const & c) const { return !(*this == c); }
};


/**
 * @brief Recognizes the chord played by a polyphonic instrument (piano, guitar...) from its sound, in real time
 *
 * It has no hardware dependency: feed it with mono 16 bit samples, for example those of fabgl::Microphone.
 *
 * How it works, about 16 times per second:
 * - spectrum of the last half second (FFT, 8192 points). After the attack of a new chord only the sound that follows
 *   the attack is used, so two chords are never mixed. Chords played legato on an organ or with strings have no
 *   attack: their start is where new partials appear
 * - the partials (peaks of the spectrum) are explained as a sum of piano notes (non negative least squares), which
 *   tells the notes from their harmonics
 * - every quality on every root is scored against the notes found, the lowest note decides between chords made of the
 *   same notes (C6 and Am7). With setUseKey() the chords foreign to the tonality of the last ones get a small cost
 * - a chord is reported when it wins consecutive analyses. The notes of a held chord fade at different speeds and beat: the
 *   chord changes only when a note becomes louder than it was, or when the sound heard from its start agrees
 *
 * With ChordSource::Song the notes found are not taken one by one, because many of them belong to the melody: each new
 * analysis adds evidence to 8 qualities (major, m, 7, maj7, m7, dim, sus4, m7(b5)) on every root, and changing chord has a
 * cost. The bass and the notes heard in the last seconds (the key) help the choice.
 *
 * Example:
 *
 *     fabgl::ChordRecognizer recognizer;
 *     recognizer.begin(16000);
 *
 *     int16_t buf[256];
 *     while (true) {
 *       microphone.read(buf, 256);
 *       if (recognizer.write(buf, 256) && recognizer.chord().valid()) {
 *         char name[32];
 *         recognizer.format(recognizer.chord(), name, sizeof(name));
 *         printf("%s\n", name);
 *       }
 *     }
 *
 * @ingroup audio
 */
class ChordRecognizer {

public:

  /** @brief Lowest note recognized (MIDI number, A1) */
  static constexpr int FIRST_NOTE  = 33;

  /** @brief Number of notes recognized (A1 to C7) */
  static constexpr int NOTES_COUNT = 64;

  ChordRecognizer();

  ~ChordRecognizer();

  /**
   * @brief Allocates the buffers (about 220 KB, in PSRAM when available) and prepares the tables
   *
   * @param sampleRate Sample rate of the sound: 16000 is a good choice (accepted: 11025 to 24000)
   *
   * @return False when there isn't enough memory
   */
  bool begin(int sampleRate = 16000);

  /**
   * @brief Frees the buffers
   */
  void end();

  /**
   * @brief Selects the kind of sound: one instrument (default) or a whole song
   *
   * The current chord is forgotten. Call it from the task that calls write().
   */
  void setSource(ChordSource value);

  /** @brief Kind of sound selected by setSource() */
  ChordSource source() const { return m_source; }

  /**
   * @brief Uses the tonality of the last chords to choose between two chords almost equally likely (default: false)
   *
   * Only for ChordSource::Instrument (a song always uses it). A chord heard clearly is recognized also when it is foreign to
   * the key, and the key follows the modulations. It is forgotten by resetKey() and after 10 seconds of silence.
   */
  void setUseKey(bool value) { m_useKey = value; }

  /** @brief Returns the value set by setUseKey() */
  bool useKey() const { return m_useKey; }

  /** @brief Forgets the tonality: call it when another piece begins, from the task that calls write() */
  void resetKey();

  /**
   * @brief Forgets the sound received and the current chord
   */
  void reset();

  /**
   * @brief Adds sound samples and, when enough samples have been received, analyzes them
   *
   * An analysis takes some milliseconds: call it from a task that can wait.
   *
   * @param samples Mono 16 bit samples
   * @param count Number of samples
   *
   * @return True when a new analysis has been done (chord(), notes() and level() may have changed)
   */
  bool write(int16_t const * samples, int count);

  /**
   * @brief Gets the chord that is sounding now (not valid with silence or when no chord is recognized)
   */
  Chord chord() const { return m_chord; }

  /**
   * @brief Gets how much the notes heard match the chord
   *
   * @return 0 to 100
   */
  int confidence() const { return m_confidence; }

  /**
   * @brief Position of the attack of the current chord
   *
   * With ChordSource::Song it is the estimated position of the change of chord, that can precede the previous chord
   * reported: in this case the previous one was wrong.
   *
   * @return Index of the first sample of the chord, counted from begin() or reset()
   */
  int64_t chordStart() const { return m_chordStart; }

  /** @brief Samples received from begin() or reset() */
  int64_t position() const { return m_position; }

  /**
   * @brief Determines whether a note is sounding
   *
   * @param midiNote MIDI note number (60 = middle C)
   */
  bool noteOn(int midiNote) const {
    int n = midiNote - FIRST_NOTE;
    return n >= 0 && n < NOTES_COUNT && ((m_notes >> n) & 1);
  }

  /** @brief Notes sounding: bit N = MIDI note FIRST_NOTE + N */
  uint64_t notes() const { return m_notes; }

  /** @brief True when a sound louder than the background noise is heard */
  bool active() const { return m_active; }

  /** @brief Sound level, 0 to 100 (logarithmic) */
  int level() const { return m_level; }

  /** @brief Tuning of the instrument measured from its partials, in cents from A4 = 440 Hz (-50 to 50) */
  float tuning() const { return m_tuning * 100.0f; }

  /**
   * @brief Sets the lowest level considered as sound
   *
   * @param value 0 (very sensitive) to 100 (only loud sounds). Default 50
   */
  void setThreshold(int value);

  /**
   * @brief Suffix of a chord quality in jazz notation
   *
   * With ChordStyle::Symbols four characters stand for symbols that are not in the ASCII set: '^' = major seventh
   * triangle, '-' = minor, '%' = half diminished (slashed o), '*' = diminished (degree sign).
   *
   * @param type Chord quality
   * @param style Style of the symbols
   *
   * @return For example "m7(b5)", empty for a major triad
   */
  static char const * suffix(ChordType type, ChordStyle style = ChordStyle::Text);

  /**
   * @brief Name of a note
   *
   * @param pitchClass 0 (C) to 11 (B)
   * @param italian True for DO, RE, MI..., false for C, D, E...
   * @param flats True to write the black keys as flats, false as sharps
   *
   * @return The name, with '#' or 'b' for the accidental
   */
  static char const * noteName(int pitchClass, bool italian = false, bool flats = true);

  /**
   * @brief True when a chord is usually written with flats (Db, Eb, Ab, Bb), false with sharps (F#, C#m, G#m)
   */
  static bool usesFlats(Chord const & chord);

  /**
   * @brief Writes the name of a chord, for example "Bbm7(b5)", "MI7(b9)", "C/E"
   *
   * @param chord The chord
   * @param buffer Destination (32 characters are always enough)
   * @param size Size of the destination
   * @param italian True for DO, RE, MI..., false for C, D, E...
   * @param style Style of the symbols
   */
  static void format(Chord const & chord, char * buffer, size_t size, bool italian = false, ChordStyle style = ChordStyle::Text);

  /**
   * @brief Reduces a chord to the simplest one: major, minor or diminished triad, or dominant seventh, without inversions
   *
   * Sixths, major sevenths, ninths and tensions are removed (Cmaj9 -> C, Dm7 -> Dm, G13 -> G7), suspended and augmented
   * chords become major (Gsus4 -> G, G7sus4 -> G7), Bdim7 and Bm7(b5) become Bdim.
   *
   * @return A chord of type ChordType::Major, Minor, Diminished or Seven, not valid when the chord isn't
   */
  static Chord simplify(Chord const & chord);

  /**
   * @brief Notes of a chord quality
   *
   * @return Bit N = the note N semitones above the root
   */
  static uint16_t intervals(ChordType type);

private:

  void analyze();
  void detectOnset(int16_t const * samples, int count);
  void detectChange();
  void spectrum(int length);
  void findPartials();
  void findNotes();
  Chord classify(int * confidence);
  void findLevels();
  bool noteAdded(int length);
  Chord classifyMean(int length);
  void updateChord(Chord const & candidate, int confidence, int length);
  void resetSong();
  void followKey();
  void followSong();

  static constexpr int FFTSIZE = 8192;
  static constexpr int HOP     = 1024;    // samples between two analyses
  static constexpr int BLOCK   = 128;     // samples of an onset detection step
  static constexpr int CHANGEBANDS = 48;  // semitones compared by detectChange(), from note 45
  static constexpr int CHANGEHOPS  = 5;   // analyses remembered by detectChange()
  static constexpr int BINS    = 228;     // 3 per semitone, from note 32
  static constexpr int WEAK    = 27;      // low notes with a second template (weak fundamental)
  static constexpr int TEMPLATES = NOTES_COUNT + WEAK;
  static constexpr int SONGTYPES = 8;     // qualities recognized in a song
  static constexpr int SONGCHORDS = 12 * SONGTYPES;

  ChordSource m_source;
  int       m_sampleRate;
  int16_t * m_ring;            // last FFTSIZE samples
  float *   m_re;              // FFT work area (FFTSIZE / 2 complex numbers)
  float *   m_im;
  float *   m_mag;             // magnitude of the spectrum
  float *   m_cos;             // FFT twiddles, FFTSIZE / 2 steps of a half turn
  float *   m_sin;
  float *   m_dict;            // partials of every note, TEMPLATES x BINS
  float *   m_gram;            // dict x dict'
  float *   m_bins;            // partials heard, 3 per semitone
  float *   m_act;             // activation of each note

  int64_t   m_position;
  int       m_hopCount;
  int64_t   m_onset;           // sample of the last attack

  // onset detector
  float     m_lp[4];
  float     m_hp;
  float     m_blockEnergy;
  int       m_blockCount;
  float     m_env[8];          // energies of the last blocks
  float     m_slowEnergy;
  float     m_noise;
  float     m_threshold;

  // legato: notes that start without an attack
  float     m_bands[CHANGEHOPS][CHANGEBANDS];   // last short spectra, 0 = the newest
  int64_t   m_attack;          // last attack found by detectOnset()
  float     m_change;          // value of the change being followed, 0 = none
  int64_t   m_changePosition;  // where it has been found

  // held chords
  bool      m_weakOnset;       // m_onset has to be confirmed by noteAdded()...
  int64_t   m_strongOnset;     // ...otherwise this one is still right
  float     m_noteLevel[NOTES_COUNT];   // level of the fundamental of each note
  float     m_notePeak[NOTES_COUNT];    // highest level from the start of the chord, slowly forgotten
  float     m_mean[NOTES_COUNT];        // mean of m_act from the start of the chord
  float     m_meanWeight;
  Chord     m_meanChord;       // chord made by m_mean
  Chord     m_previous;        // chord before the last attack

  // tonality of the last chords: 0..11 major, 12..23 minor
  bool      m_useKey;
  float     m_keyScore[24];    // evidence of each key, 0 = the best one
  uint8_t   m_keyCost[(int)ChordType::Count][12];   // cost of each chord, 255 = foreign to a key which is sure
  Chord     m_keyChord;        // last chord counted
  int64_t   m_keyOnset;        // attack of the chord being heard
  int64_t   m_silence;         // since when nothing is played, -1 = playing

  // ChordSource::Song
  float     m_songScore[SONGCHORDS + 1];   // evidence of each chord, 0 = the best one. The last one is "no chord"
  int64_t   m_songStart[SONGCHORDS + 1];   // since when, if it is the right one
  float     m_songKey[12];                 // notes of the last seconds

  // result
  Chord     m_chord;
  Chord     m_candidate;
  int       m_candidateCount;
  int       m_missCount;
  int64_t   m_candidateStart;
  int       m_confidence;
  int64_t   m_chordStart;
  uint64_t  m_notes;
  int       m_lowestNote;
  float     m_chroma[12];
  bool      m_active;
  int       m_level;
  float     m_tuning;          // semitones
  float     m_fit;             // share of the partials explained by the notes, 0 to 1
};


} // namespace fabgl
