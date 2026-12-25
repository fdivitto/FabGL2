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

#include <algorithm>

#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fabgl.h"

#include "storage.h"


static constexpr char const * SONGS_PATH  = "/spiffs";
static constexpr char const * SD_PATH     = "/SD";
static constexpr char const * EXPORT_PATH = "/SD/ChordFinder";


void Storage::begin()
{
  // the first mount formats the partition
  m_mounted = FileBrowser::mountSPIFFS(true, SONGS_PATH);
  if (!m_mounted)
    return;
  if (auto dir = opendir(SONGS_PATH)) {
    while (auto entry = readdir(dir)) {
      int number;
      if (sscanf(entry->d_name, "song_%d.txt", &number) == 1 && number > 0)
        m_songs.push_back(number);
    }
    closedir(dir);
  }
  std::sort(m_songs.begin(), m_songs.end(), [](int a, int b) { return a > b; });
}


void Storage::path(char * buffer, size_t size, int number)
{
  snprintf(buffer, size, "%s/song_%03d.txt", SONGS_PATH, number);
}


bool Storage::save(Song & song)
{
  if (!m_mounted)
    return false;
  int number = song.number ? song.number : (m_songs.empty() ? 1 : m_songs.front() + 1);
  char name[48];
  path(name, sizeof(name), number);
  auto file = fopen(name, "w");
  if (!file)
    return false;
  bool ok = song.write(file);
  ok = fclose(file) == 0 && ok;
  if (!ok) {
    unlink(name);     // flash memory full
    return false;
  }
  if (!song.number) {
    song.number = number;
    m_songs.insert(m_songs.begin(), number);
  }
  return true;
}


bool Storage::load(int number, Song & song)
{
  char name[48];
  path(name, sizeof(name), number);
  auto file = fopen(name, "r");
  if (!file)
    return false;
  bool ok = song.read(file);
  fclose(file);
  song.number = number;
  return ok;
}


bool Storage::remove(int number)
{
  char name[48];
  path(name, sizeof(name), number);
  if (unlink(name) != 0)
    return false;
  m_songs.erase(std::remove(m_songs.begin(), m_songs.end(), number), m_songs.end());
  return true;
}


ExportResult Storage::exportSong(Song const & song, char const * title, bool italian, bool useCard)
{
  // mounted only for the export: the card can be inserted or removed at any time
  if (!useCard || !FileBrowser::mountSDCard(false, SD_PATH)) {
    // without a card the text goes to the serial console
    printf("\n");
    song.writeText(stdout, title, italian);
    printf("\n");
    fflush(stdout);
    return ExportResult::NoCard;
  }
  mkdir(EXPORT_PATH, 0777);
  bool ok = true;
  static char const * const Extensions[] = { "txt", "musicxml", "pdf" };
  for (int i = 0; i < 3; ++i) {
    char name[64];
    snprintf(name, sizeof(name), "%s/song_%03d.%s", EXPORT_PATH, song.number, Extensions[i]);
    auto file = fopen(name, "wb");
    if (!file) {
      ok = false;
      break;
    }
    switch (i) {
      case 0: song.writeText(file, title, italian);  break;
      case 1: song.writeMusicXML(file, title);       break;
      case 2: song.writePDF(file, title, italian);   break;
    }
    ok = !ferror(file) && ok;
    ok = fclose(file) == 0 && ok;
  }
  FileBrowser::unmountSDCard();
  return ok ? ExportResult::Done : ExportResult::Error;
}
