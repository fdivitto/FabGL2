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


// What the application remembers: options, files of the SD card, set list. Both don't depend on the user interface

#pragma once

#include <string>
#include <vector>

#include "engine.h"


struct Options {
  int         atEnd     = (int) AtEnd::Next;
  int         countIn   = 0;
  int         metronome = 0;
  int         reverb    = 100;
  int         chorus    = 100;
  int         master    = 75;
  std::string bank;
  std::string song;

  void load();
  void save();
};


constexpr char const * SDPath         = "/SD";
constexpr char const * SongExtensions = "mid;midi;kar;rmi;mod";


// true when the card can be used
bool mountSD();


struct DirEntry {
  std::string name;
  bool        folder;
};


// folders and files with one of the extensions, sorted
std::vector<DirEntry> readFolder(std::string const & path, char const * extensions, bool folders);


// Set list: a text file with a path for each line (it can be written on a computer), or the NVS without SD card
class SetList {

public:

  std::vector<std::string> songs;

  void load();
  bool save();

  // -1 = it isn't there
  int find(std::string const & path) const;

private:

  void add(char const * line);
};
