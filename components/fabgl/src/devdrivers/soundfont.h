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
 * @brief This file contains fabgl::SoundFont: reads the instruments of a SoundFont 2 bank
 */


#include <stdint.h>
#include <stddef.h>
#include <stdio.h>


namespace fabgl {


/** \ingroup Enumerations
 * @brief Generators of the SoundFont 2 format used by the library (SFGenerator of the specification)
 */
enum SFGen : uint8_t {
  SFGenStartOffset          = 0,
  SFGenEndOffset            = 1,
  SFGenStartLoopOffset      = 2,
  SFGenEndLoopOffset        = 3,
  SFGenStartOffsetCoarse    = 4,
  SFGenModLFOToPitch        = 5,
  SFGenVibLFOToPitch        = 6,
  SFGenModEnvToPitch        = 7,
  SFGenFilterFc             = 8,
  SFGenFilterQ              = 9,
  SFGenModLFOToFilterFc     = 10,
  SFGenModEnvToFilterFc     = 11,
  SFGenEndOffsetCoarse      = 12,
  SFGenModLFOToVolume       = 13,
  SFGenChorusSend           = 15,
  SFGenReverbSend           = 16,
  SFGenPan                  = 17,
  SFGenDelayModLFO          = 21,
  SFGenFreqModLFO           = 22,
  SFGenDelayVibLFO          = 23,
  SFGenFreqVibLFO           = 24,
  SFGenDelayModEnv          = 25,
  SFGenAttackModEnv         = 26,
  SFGenHoldModEnv           = 27,
  SFGenDecayModEnv          = 28,
  SFGenSustainModEnv        = 29,
  SFGenReleaseModEnv        = 30,
  SFGenKeyToModEnvHold      = 31,
  SFGenKeyToModEnvDecay     = 32,
  SFGenDelayVolEnv          = 33,
  SFGenAttackVolEnv         = 34,
  SFGenHoldVolEnv           = 35,
  SFGenDecayVolEnv          = 36,
  SFGenSustainVolEnv        = 37,
  SFGenReleaseVolEnv        = 38,
  SFGenKeyToVolEnvHold      = 39,
  SFGenKeyToVolEnvDecay     = 40,
  SFGenInstrument           = 41,
  SFGenKeyRange             = 43,
  SFGenVelRange             = 44,
  SFGenStartLoopOffsetCoarse = 45,
  SFGenKeyNum               = 46,
  SFGenVelocity             = 47,
  SFGenAttenuation          = 48,
  SFGenEndLoopOffsetCoarse  = 50,
  SFGenCoarseTune           = 51,
  SFGenFineTune             = 52,
  SFGenSampleID             = 53,
  SFGenSampleModes          = 54,
  SFGenScaleTuning          = 56,
  SFGenExclusiveClass       = 57,
  SFGenRootKey              = 58,
  SFGenCount                = 60,
};


/** \ingroup Enumerations
 * @brief Format of the samples in memory
 */
enum class SFSampleFormat : uint8_t {
  PCM16,    /**< 16 bit */
  Block8,   /**< 8 bit, with a scale every 32 samples (about 43 dB of signal to noise ratio, 8.25 bits per sample) */
};


/**
 * @ingroup audio
 *
 * @brief A sample of the bank
 */
struct SFSample {
  uint8_t const * volatile data;  /**< First sample. nullptr = not loaded */
  uint8_t const * scales;         /**< Block8: a scale every 32 samples */
  uint8_t *       allocated;      /**< Memory to free */
  uint32_t        length;         /**< Number of samples */
  uint32_t        loopStart;      /**< First sample of the loop */
  uint32_t        loopEnd;        /**< First sample after the loop */
  uint32_t        rate;           /**< Sample rate in Hertz */
  uint32_t        fileStart;      /**< Position in the sample pool */
  float           loopDecay;      /**< Compressed samples: attenuation for each sample played in the loop, in dB */
  float           loopDecayMax;   /**< Compressed samples: maximum attenuation, in dB */
  uint8_t         rootKey;        /**< MIDI note of the recording */
  int8_t          correction;     /**< Pitch correction in cents */
  SFSampleFormat  format;         /**< Format of the samples */
  bool            right;          /**< Right half of a stereo recording: not used (the output is mono) */
  bool            left;           /**< Left half of a stereo recording */
  bool            wanted;         /**< Marked by SoundFont::want() */

  static constexpr int BLOCK = 32;

  /** @brief Copies (and decodes) some samples. start + count must not be above length */
  void read(uint32_t start, int count, int16_t * dest) const;
};


/**
 * @ingroup audio
 *
 * @brief The parameters of a sample for a note: the generators of the preset and of the instrument added together
 */
struct SFRegion {
  SFSample * sample;
  int32_t    gen[SFGenCount];
};


/**
 * @ingroup audio
 *
 * @brief Reads the instruments of a SoundFont 2 bank (.sf2)
 *
 * The bank can be in memory (flash), and the samples are played from there, or in a file: then the description of the
 * instruments (some hundreds of KB) is kept in memory and the samples are loaded only when they are needed: see want()
 * and loadWanted().
 *
 * Stereo recordings are played with the left half only: the sound output of the library is mono.
 *
 * Besides the standard 16 bit samples (chunk "smpl") a bank can contain compressed samples (chunks "sb08" and
 * "sbsc"), written by apps/Music/SongPlayer/tools/make_bank.py.
 */
class SoundFont {

public:

  /** @brief Bank number of the drum kits */
  static constexpr int DRUM_BANK = 128;

  /** @brief Maximum number of samples played together by a note */
  static constexpr int MAX_REGIONS = 8;

  SoundFont();
  ~SoundFont();
  SoundFont(SoundFont const &) = delete;
  SoundFont & operator=(SoundFont const &) = delete;

  /**
   * @brief Opens a bank already in memory
   *
   * @param data Content of the .sf2 file: must be 4 bytes aligned and remain valid
   * @param size Size in bytes
   *
   * @return False when it isn't a valid bank
   */
  bool open(uint8_t const * data, size_t size);

  /**
   * @brief Opens a bank on a file
   *
   * @param filename Full path of the .sf2 file
   *
   * @return False when it isn't a valid bank, or there isn't enough memory
   */
  bool open(char const * filename);

  /** @brief Closes the bank. No note can be playing */
  void close();

  bool isOpen() const           { return m_presetsCount > 0; }

  /** @brief Name of the bank */
  char const * name() const     { return m_name; }

  int presetsCount() const      { return m_presetsCount; }

  /**
   * @brief Finds a preset
   *
   * @param bank Bank number (DRUM_BANK for the drum kits)
   * @param program Program, 0..127
   *
   * @return Index of the preset, -1 = not found
   */
  int findPreset(int bank, int program) const;

  /** @brief Copies the name of a preset (at least 21 characters) */
  void presetName(int preset, char * dest) const;

  /**
   * @brief Gets the samples to play for a note
   *
   * @param preset Index of the preset
   * @param key MIDI note
   * @param velocity MIDI velocity
   * @param regions Receives the regions
   * @param maxRegions Size of the array
   *
   * @return Number of regions
   */
  int regions(int preset, int key, int velocity, SFRegion * regions, int maxRegions = MAX_REGIONS);

  /** @brief Forgets the samples marked by want() */
  void clearWanted();

  /** @brief Marks the samples needed by a note. Does nothing when the bank is in memory */
  void want(int preset, int key, int velocity);

  /** @brief Memory needed by the marked samples, in bytes, with the given format */
  size_t wantedSize(SFSampleFormat format) const;

  /**
   * @brief Loads the marked samples and frees the ones not marked
   *
   * No note of this bank can be playing when "freeOthers" is true.
   *
   * @param format PCM16, or Block8 to use half the memory
   * @param freeOthers False to add the marked samples to the ones already loaded
   * @param progress Called with the percentage, can be nullptr. Returns false to stop loading
   * @param context First parameter of progress
   *
   * @return False when some sample hasn't been loaded (no memory, or read error)
   */
  bool loadWanted(SFSampleFormat format, bool freeOthers, bool (*progress)(void * context, int percent) = nullptr, void * context = nullptr);

private:

  struct Chunk {
    uint8_t const * data = nullptr;
    int             count = 0;        // number of records
  };

  bool parse(bool inMemory);
  bool readAt(uint32_t offset, void * dest, size_t size);
  bool parseSamples();
  void resetSample(SFSample & s);
  bool loadSample(SFSample & s, SFSampleFormat format);
  int  zoneGenerators(Chunk const & gens, int first, int last, int32_t * gen, bool add, int * keyRange, int * velRange, int * link);
  void zoneModulators(Chunk const & mods, Chunk const & bags, int globalZone, int zone, int key, int velocity, int32_t * gen, bool * velToAttenuation);

  uint8_t const * m_memory = nullptr;   // bank in memory
  size_t          m_size   = 0;
  FILE *          m_file   = nullptr;
  uint8_t *       m_pdta   = nullptr;   // description of the instruments loaded from the file

  Chunk           m_phdr, m_pbag, m_pmod, m_pgen, m_inst, m_ibag, m_imod, m_igen, m_shdr;
  uint32_t        m_poolOffset  = 0;    // samples: position in the file or in the memory
  uint32_t        m_poolSize    = 0;
  uint32_t        m_pool8Size   = 0;
  uint32_t        m_scalesSize  = 0;
  uint32_t        m_pool8Offset = 0;
  uint32_t        m_scalesOffset = 0;

  SFSample *      m_samples      = nullptr;
  int             m_samplesCount = 0;
  int             m_presetsCount = 0;
  char            m_name[64]     = "";
};


} // end of namespace
