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
#include <strings.h>

#include "sdkconfig.h"

#include "songs.h"


#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunknown-warning-option"
#pragma GCC diagnostic ignored "-Wc23-extensions"
#pragma GCC diagnostic ignored "-Wpedantic"


// Reduced versions of MuseScore_General (see banks/LICENSE.md), made by tools/make_bank.py
alignas(4) static const uint8_t Bank[] = {
#if CONFIG_IDF_TARGET_ESP32S3
  #embed "banks/gm_large.sf2"
#else
  #embed "banks/gm_small.sf2"
#endif
};

uint8_t const * IncludedBank     = Bank;
size_t const    IncludedBankSize = sizeof(Bank);


static const uint8_t NightDrive[] = {
  #embed "songs/night_drive.mid"
};
static const uint8_t CornerCafe[] = {
  #embed "songs/corner_cafe.mid"
};
static const uint8_t CopperSky[] = {
  #embed "songs/copper_sky.mod"
};
static const uint8_t PocketRobot[] = {
  #embed "songs/pocket_robot.mod"
};
static const uint8_t PineappleRag[] = {
  #embed "songs/pineapple_rag.mid"
};
static const uint8_t EliteSyncopations[] = {
  #embed "songs/elite_syncopations.mid"
};
static const uint8_t Sheep[] = {
  #embed "songs/sheep_may_safely_graze.mid"
};
static const uint8_t MountainKing[] = {
  #embed "songs/mountain_king.mid"
};


// sources and licenses: songs/README.md
IncludedSong const IncludedSongs[] = {
  { "Night Drive",                   "Fabrizio Di Vittorio",         NightDrive,        sizeof(NightDrive),        false },
  { "Corner Cafe",                   "Fabrizio Di Vittorio",         CornerCafe,        sizeof(CornerCafe),        false },
  { "Copper Sky",                    "Fabrizio Di Vittorio",         CopperSky,         sizeof(CopperSky),         true  },
  { "Pocket Robot",                  "Fabrizio Di Vittorio",         PocketRobot,       sizeof(PocketRobot),       true  },
  { "Pineapple Rag",                 "Scott Joplin",                 PineappleRag,      sizeof(PineappleRag),      false },
  { "Elite Syncopations",            "Scott Joplin",                 EliteSyncopations, sizeof(EliteSyncopations), false },
  { "Sheep May Safely Graze",        "Johann Sebastian Bach",        Sheep,             sizeof(Sheep),             false },
  { "In the Hall of the Mountain King", "Edvard Grieg",              MountainKing,      sizeof(MountainKing),      false },
};

int const IncludedSongsCount = sizeof(IncludedSongs) / sizeof(IncludedSongs[0]);


std::string songPath(IncludedSong const & song)
{
  std::string r = "@";
  for (auto p = song.title; *p; ++p)
    if (*p != ' ')
      r += *p;
  return r;
}


IncludedSong const * includedSong(std::string const & path)
{
  if (!path.empty() && path[0] == '@')
    for (auto & s : IncludedSongs)
      if (songPath(s) == path)
        return &s;
  return nullptr;
}


std::string songTitle(std::string const & path)
{
  if (auto s = includedSong(path))
    return s->title;
  auto slash = path.rfind('/');
  auto name  = slash == std::string::npos ? path : path.substr(slash + 1);
  auto dot   = name.rfind('.');
  if (dot != std::string::npos && dot > 0)
    name.resize(dot);
  for (auto & c : name)
    if (c == '_')
      c = ' ';
  return cleanText(name.c_str());
}


bool isModule(std::string const & path)
{
  if (auto s = includedSong(path))
    return s->module;
  auto dot = path.rfind('.');
  return dot != std::string::npos && strcasecmp(path.c_str() + dot, ".mod") == 0;
}


std::string cleanText(char const * text)
{
  // already UTF-8?
  bool utf8 = true;
  for (auto p = (uint8_t const *) text; *p && utf8; ++p)
    if (*p >= 0x80) {
      int n = *p >= 0xC2 && *p < 0xE0 ? 1 : (*p >= 0xE0 && *p < 0xF0 ? 2 : (*p >= 0xF0 && *p < 0xF5 ? 3 : 0));
      utf8  = n > 0;
      for (; utf8 && n > 0; --n)
        utf8 = (*++p & 0xC0) == 0x80;
    }
  std::string r;
  for (auto p = (uint8_t const *) text; *p; ++p) {
    if (*p < 32)
      r += ' ';
    else if (*p < 0x80 || utf8)
      r += (char) *p;
    else {
      r += (char) (0xC0 | (*p >> 6));
      r += (char) (0x80 | (*p & 0x3F));
    }
  }
  size_t a = r.find_first_not_of(' ');
  if (a == std::string::npos)
    return "";
  return r.substr(a, r.find_last_not_of(' ') - a + 1);
}
