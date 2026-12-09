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


#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "nvs_flash.h"

#include "preferences.h"


namespace fabgl {


Preferences::Preferences()
  : m_handle(0),
    m_opened(false),
    m_readOnly(false)
{
}


Preferences::~Preferences()
{
  end();
}


bool Preferences::begin(char const * name, bool readOnly)
{
  end();

  auto r = nvs_flash_init();
  if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    r = nvs_flash_init();
  }
  if (r != ESP_OK)
    return false;

  m_readOnly = readOnly;
  m_opened   = (nvs_open(name, readOnly ? NVS_READONLY : NVS_READWRITE, &m_handle) == ESP_OK);
  return m_opened;
}


void Preferences::end()
{
  if (m_opened) {
    if (!m_readOnly)
      nvs_commit(m_handle);
    nvs_close(m_handle);
    m_opened = false;
  }
}


bool Preferences::clear()
{
  return m_opened && !m_readOnly && nvs_erase_all(m_handle) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


bool Preferences::remove(char const * key)
{
  return m_opened && !m_readOnly && nvs_erase_key(m_handle, key) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


bool Preferences::isKey(char const * key)
{
  return m_opened && nvs_find_key(m_handle, key, nullptr) == ESP_OK;
}


bool Preferences::putInt(char const * key, int32_t value)
{
  return m_opened && !m_readOnly && nvs_set_i32(m_handle, key, value) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


int32_t Preferences::getInt(char const * key, int32_t defaultValue)
{
  int32_t value = defaultValue;
  if (m_opened)
    nvs_get_i32(m_handle, key, &value);
  return value;
}


bool Preferences::putUInt(char const * key, uint32_t value)
{
  return m_opened && !m_readOnly && nvs_set_u32(m_handle, key, value) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


uint32_t Preferences::getUInt(char const * key, uint32_t defaultValue)
{
  uint32_t value = defaultValue;
  if (m_opened)
    nvs_get_u32(m_handle, key, &value);
  return value;
}


bool Preferences::putBool(char const * key, bool value)
{
  return m_opened && !m_readOnly && nvs_set_u8(m_handle, key, value ? 1 : 0) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


bool Preferences::getBool(char const * key, bool defaultValue)
{
  uint8_t value = defaultValue ? 1 : 0;
  if (m_opened)
    nvs_get_u8(m_handle, key, &value);
  return value != 0;
}


bool Preferences::putString(char const * key, char const * value)
{
  return m_opened && !m_readOnly && nvs_set_str(m_handle, key, value) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


size_t Preferences::getString(char const * key, char * value, size_t maxLen)
{
  size_t len = maxLen;
  if (m_opened && value && maxLen > 0 && nvs_get_str(m_handle, key, value, &len) == ESP_OK)
    return len;
  return 0;
}


bool Preferences::putBytes(char const * key, void const * value, size_t len)
{
  return m_opened && !m_readOnly && nvs_set_blob(m_handle, key, value, len) == ESP_OK && nvs_commit(m_handle) == ESP_OK;
}


size_t Preferences::getBytes(char const * key, void * buffer, size_t maxLen)
{
  size_t len = maxLen;
  if (m_opened && nvs_get_blob(m_handle, key, buffer, &len) == ESP_OK)
    return len;
  return 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// PresetBank


PresetBank::PresetBank(char const * nameSpace, int version, void * items, size_t itemSize, int count, void const * factory, char const * keyPrefix)
  : m_version(version),
    m_items(items),
    m_itemSize(itemSize),
    m_count(count),
    m_factory(factory),
    m_acceptedCount(0)
{
  strlcpy(m_nameSpace, nameSpace, sizeof(m_nameSpace));
  strlcpy(m_keyPrefix, keyPrefix, sizeof(m_keyPrefix));
}


void PresetBank::acceptVersion(int version, size_t itemSize)
{
  if (m_acceptedCount < MAX_ACCEPTED && itemSize <= m_itemSize) {
    m_acceptedVersion[m_acceptedCount] = version;
    m_acceptedSize[m_acceptedCount]    = itemSize;
    ++m_acceptedCount;
  }
}


void PresetBank::makeKey(char * key, int index)
{
  // prefix (max 12 characters) + two digits
  int len = strlen(m_keyPrefix);
  memcpy(key, m_keyPrefix, len);
  key[len]     = '0' + (index / 10) % 10;
  key[len + 1] = '0' + index % 10;
  key[len + 2] = 0;
}


// record size of a version, 0 = not accepted
size_t PresetBank::acceptedSize(int version)
{
  if (version == m_version)
    return m_itemSize;
  for (int i = 0; i < m_acceptedCount; ++i)
    if (m_acceptedVersion[i] == version)
      return m_acceptedSize[i];
  return 0;
}


void PresetBank::factoryItem(int index)
{
  if (m_factory)
    memcpy(item(index), (uint8_t const *) m_factory + index * m_itemSize, m_itemSize);
  else
    onFactory(index);
}


// the stored record replaces the first bytes of the (factory) record when it has the size of its version
bool PresetBank::readItem(Preferences & prefs, int index, int version)
{
  size_t size = acceptedSize(version);
  if (size == 0)
    return false;
  char key[16];
  makeKey(key, index);
  auto buffer = malloc(m_itemSize);
  if (!buffer)
    return false;
  bool loaded = prefs.getBytes(key, buffer, m_itemSize) == size;
  if (loaded) {
    memcpy(item(index), buffer, size);
    onLoad(index, version);
  }
  free(buffer);
  return loaded;
}


int PresetBank::load()
{
  for (int i = 0; i < m_count; ++i)
    factoryItem(i);
  int loaded = 0;
  Preferences prefs;
  if (prefs.begin(m_nameSpace, true)) {
    int version = prefs.getInt("version", 0);
    if (acceptedSize(version))
      for (int i = 0; i < m_count; ++i)
        loaded += readItem(prefs, i, version);
    prefs.end();
  }
  return loaded;
}


bool PresetBank::save(int index)
{
  Preferences prefs;
  if (!prefs.begin(m_nameSpace))
    return false;
  // records saved with an older layout: rewritten in the current one (they are all loaded in the array)
  int version = prefs.getInt("version", m_version);
  bool upgrade = version != m_version;
  bool r = true;
  char key[16];
  for (int i = 0; i < m_count; ++i) {
    makeKey(key, i);
    if (i == index || (upgrade && prefs.isKey(key)))
      r = prefs.putBytes(key, item(i), m_itemSize) && r;
  }
  r = prefs.putInt("version", m_version) && r;
  prefs.end();
  return r;
}


bool PresetBank::restore(int index)
{
  factoryItem(index);
  bool loaded = false;
  Preferences prefs;
  if (prefs.begin(m_nameSpace, true)) {
    loaded = readItem(prefs, index, prefs.getInt("version", 0));
    prefs.end();
  }
  return loaded;
}


void PresetBank::remove(int index)
{
  Preferences prefs;
  if (prefs.begin(m_nameSpace)) {
    char key[16];
    makeKey(key, index);
    prefs.remove(key);
    prefs.end();
  }
  factoryItem(index);
}


void PresetBank::clear()
{
  Preferences prefs;
  if (prefs.begin(m_nameSpace)) {
    prefs.clear();
    prefs.end();
  }
  for (int i = 0; i < m_count; ++i)
    factoryItem(i);
}


bool PresetBank::isStored(int index)
{
  bool stored = false;
  Preferences prefs;
  if (prefs.begin(m_nameSpace, true)) {
    char key[16];
    makeKey(key, index);
    stored = acceptedSize(prefs.getInt("version", 0)) && prefs.isKey(key);
    prefs.end();
  }
  return stored;
}


int PresetBank::storedVersion()
{
  int version = 0;
  Preferences prefs;
  if (prefs.begin(m_nameSpace, true)) {
    version = prefs.getInt("version", 0);
    prefs.end();
  }
  return version;
}



} // end of namespace
