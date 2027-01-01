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


#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>

#include "fabgl.h"

#include "options.h"


static char const * SetListFile = "/SD/SongPlayer/setlist.txt";


////////////////////////////////////////////////////////////////////////////////////////////////////
// Options


void Options::load()
{
  fabgl::Preferences p;
  p.begin("songplayer", true);
  atEnd     = fabgl::iclamp(p.getInt("atend", atEnd), 0, 3);
  countIn   = fabgl::iclamp(p.getInt("countin", countIn), 0, 2);
  metronome = p.getInt("click", metronome) != 0;
  reverb    = fabgl::iclamp(p.getInt("reverb", reverb), 0, 200);
  chorus    = fabgl::iclamp(p.getInt("chorus", chorus), 0, 200);
  master    = fabgl::iclamp(p.getInt("master", master), 10, 100);
  char txt[256] = "";
  if (p.getString("bank", txt, sizeof(txt)))
    bank = txt;
  txt[0] = 0;
  if (p.getString("song", txt, sizeof(txt)))
    song = txt;
}


void Options::save()
{
  fabgl::Preferences p;
  p.begin("songplayer");
  p.putInt("atend",   atEnd);
  p.putInt("countin", countIn);
  p.putInt("click",   metronome);
  p.putInt("reverb",  reverb);
  p.putInt("chorus",  chorus);
  p.putInt("master",  master);
  p.putString("bank", bank.c_str());
  p.putString("song", song.c_str());
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SD card


bool mountSD()
{
  return fabgl::FileBrowser::mountedSDCard() || fabgl::FileBrowser::mountSDCard(false, SDPath, 6);
}


std::vector<DirEntry> readFolder(std::string const & path, char const * extensions, bool folders)
{
  std::vector<DirEntry> r;
  auto dir = opendir(path.c_str());
  if (!dir)
    return r;
  while (auto e = readdir(dir)) {
    if (e->d_name[0] == '.' || r.size() >= 1000)
      continue;
    bool folder = e->d_type == DT_DIR;
    if (folder ? folders && strcasecmp(e->d_name, "System Volume Information") != 0 : fabgl::FileBrowser::hasExtension(e->d_name, extensions))
      r.push_back({ e->d_name, folder });
  }
  closedir(dir);
  std::sort(r.begin(), r.end(), [](DirEntry const & a, DirEntry const & b) {
    return a.folder != b.folder ? a.folder : strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
  });
  return r;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SetList


void SetList::load()
{
  songs.clear();
  if (auto f = fabgl::FileBrowser::mountedSDCard() ? fopen(SetListFile, "r") : nullptr) {
    char line[300];
    while (fgets(line, sizeof(line), f))
      add(line);
    fclose(f);
    return;
  }
  fabgl::Preferences p;
  p.begin("songplayer", true);
  std::vector<char> txt(3000, 0);
  if (p.getString("setlist", txt.data(), txt.size()))
    for (auto s = strtok(txt.data(), "\n"); s; s = strtok(nullptr, "\n"))
      add(s);
}


bool SetList::save()
{
  std::string all;
  for (auto & s : songs)
    all += s + "\n";
  if (fabgl::FileBrowser::mountedSDCard()) {
    mkdir("/SD/SongPlayer", 0777);
    auto f = fopen(SetListFile, "w");
    if (!f)
      return false;
    bool ok = fwrite(all.data(), 1, all.size(), f) == all.size();
    return fclose(f) == 0 && ok;
  }
  fabgl::Preferences p;
  p.begin("songplayer");
  return all.size() < 3000 && p.putString("setlist", all.c_str());
}


int SetList::find(std::string const & path) const
{
  auto i = std::find(songs.begin(), songs.end(), path);
  return i == songs.end() ? -1 : i - songs.begin();
}


void SetList::add(char const * line)
{
  std::string s = line;
  while (!s.empty() && (uint8_t) s.back() <= ' ')
    s.pop_back();
  if (s.empty() || s[0] == '#')
    return;
  if (s[0] != '/' && s[0] != '@')
    s = std::string(SDPath) + "/" + s;        // relative to the root of the card
  songs.push_back(s);
}
