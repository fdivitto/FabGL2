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
 * @brief This file contains the fabgl::Preferences definition (key/value storage in NVS flash).
 */


#include <stdint.h>
#include <stddef.h>

#include "nvs.h"

#include "fabutils.h"


namespace fabgl {


/**
 * @brief Simple key/value storage in non-volatile flash (NVS).
 *
 * A thin wrapper over the ESP-IDF NVS API. Each Preferences object works on one NVS namespace.
 * nvs_flash_init() is called automatically when needed.
 *
 * Example:
 *
 *     fabgl::Preferences preferences;
 *     preferences.begin("MyApp");
 *     int value = preferences.getInt("counter", 0);
 *     preferences.putInt("counter", value + 1);
 *
 * @ingroup storage
 */
class Preferences {

public:

  Preferences();
  ~Preferences();

  /**
   * @brief Opens the specified namespace
   *
   * @param name Namespace name (max 15 characters)
   * @param readOnly If true, the namespace is opened in read-only mode
   *
   * @return True on success
   */
  bool begin(char const * name, bool readOnly = false);

  /**
   * @brief Commits changes and closes the namespace
   */
  void end();

  /**
   * @brief Removes all keys of the namespace
   */
  bool clear();

  /**
   * @brief Removes the specified key
   */
  bool remove(char const * key);

  /**
   * @brief Determines whether the specified key exists
   */
  bool isKey(char const * key);

  bool    putInt(char const * key, int32_t value);
  int32_t getInt(char const * key, int32_t defaultValue = 0);

  bool     putUInt(char const * key, uint32_t value);
  uint32_t getUInt(char const * key, uint32_t defaultValue = 0);

  bool putBool(char const * key, bool value);
  bool getBool(char const * key, bool defaultValue = false);

  bool putString(char const * key, char const * value);

  /**
   * @brief Gets a string
   *
   * @param key Key name
   * @param value Destination buffer
   * @param maxLen Destination buffer size (including the terminating zero)
   *
   * @return Number of bytes copied (including the terminating zero), 0 if the key does not exist
   */
  size_t getString(char const * key, char * value, size_t maxLen);

  bool   putBytes(char const * key, void const * value, size_t len);
  size_t getBytes(char const * key, void * buffer, size_t maxLen);


private:

  nvs_handle_t m_handle;
  bool         m_opened;
  bool         m_readOnly;
};


/**
 * @brief A bank of fixed size records (presets, patterns...) stored in NVS, each one replacing a factory default
 *
 * The application owns the array of records (any trivially copyable type). load() fills it with the factory
 * records and replaces the ones saved to NVS, save() stores one record. Every record is a blob named
 * keyPrefix + two digit index ("p00", "p01"...) in the NVS namespace, next to an integer key "version": change the
 * version when the record layout changes. Records saved with an older layout can be accepted (acceptVersion()) and
 * fixed in onLoad; the next save() rewrites them in the current layout. The namespace can hold other keys of the
 * application.
 *
 * Example:
 *
 *     struct Preset { char name[16]; int volume; };
 *     Preset presets[32];
 *     fabgl::PresetBank bank("myapp", 1, presets, sizeof(Preset), 32, FactoryPresets);
 *     bank.load();
 *     presets[3].volume = 80;
 *     bank.save(3);
 *
 * @ingroup storage
 */
class PresetBank {

public:

  /**
   * @brief Creates an instance of the object
   *
   * @param nameSpace NVS namespace (max 15 characters)
   * @param version Version of the record layout
   * @param items Array of the records (count elements of itemSize bytes), owned by the application
   * @param itemSize Size of a record in bytes
   * @param count Number of records (max 100)
   * @param factory Factory records (count elements), nullptr = filled by onFactory
   * @param keyPrefix Prefix of the record keys (max 12 characters)
   */
  PresetBank(char const * nameSpace, int version, void * items, size_t itemSize, int count, void const * factory = nullptr, char const * keyPrefix = "p");

  /**
   * @brief Accepts the records saved with an older layout
   *
   * A stored record of an accepted version is loaded only when its size matches: its bytes replace the first
   * itemSize bytes of the factory record (fields added at the end keep the factory value). Up to 4 versions.
   *
   * @param version Old version
   * @param itemSize Size of a record in that version
   */
  void acceptVersion(int version, size_t itemSize);

  /**
   * @brief Fills the records with the factory ones, then replaces those saved to NVS
   *
   * @return Number of records loaded from NVS
   */
  int load();

  /**
   * @brief Saves a record to NVS
   *
   * When the stored records have an older (accepted) layout, the ones present are rewritten in the current layout.
   *
   * @param index Record index
   *
   * @return True on success
   */
  bool save(int index);

  /**
   * @brief Reloads a record: the version saved to NVS, or the factory one
   *
   * @param index Record index
   *
   * @return True if the record has been loaded from NVS
   */
  bool restore(int index);

  /**
   * @brief Removes a record from NVS and restores the factory one
   *
   * @param index Record index
   */
  void remove(int index);

  /**
   * @brief Erases the whole NVS namespace (also the other keys of the application) and restores the factory records
   */
  void clear();

  /**
   * @brief Determines whether a record is saved to NVS
   *
   * @param index Record index
   *
   * @return True if the record is saved to NVS (in any accepted layout)
   */
  bool isStored(int index);

  /**
   * @brief Gets the version of the stored records
   *
   * @return Version saved to NVS, 0 = nothing stored
   */
  int storedVersion();

  /**
   * @brief Gets a record
   *
   * @param index Record index
   *
   * @return Pointer to the record
   */
  void * item(int index) { return (uint8_t *) m_items + index * m_itemSize; }

  /**
   * @brief Loaded record delegate
   *
   * Called for every record loaded from NVS (load(), restore()). Parameters: record index and the version it was
   * saved with. Use it to fix the record (terminate strings, set the fields missing in an older layout...).
   */
  Delegate<int, int> onLoad;

  /**
   * @brief Factory record delegate
   *
   * Called to fill a record with its factory content when no factory array has been given. Parameter: record index.
   */
  Delegate<int> onFactory;

private:

  static constexpr int MAX_ACCEPTED = 4;

  void factoryItem(int index);
  void makeKey(char * key, int index);
  size_t acceptedSize(int version);
  bool readItem(Preferences & prefs, int index, int version);

  char         m_nameSpace[16];
  char         m_keyPrefix[13];
  int          m_version;
  void *       m_items;
  size_t       m_itemSize;
  int          m_count;
  void const * m_factory;
  int          m_acceptedCount;
  int          m_acceptedVersion[MAX_ACCEPTED];
  size_t       m_acceptedSize[MAX_ACCEPTED];
};



} // end of namespace
