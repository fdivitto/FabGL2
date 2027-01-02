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


#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <memory>

#include "esp_timer.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#include "fabutils.h"
#include "machinelauncher.h"
#include "network/downloader.h"



namespace fabgl {



static constexpr int MAXTAGLENGTH   = 15;
static constexpr int MAXVALUELENGTH = 256;


static char * dupString(char const * value)
{
  return value ? strdup(value) : nullptr;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineConfItem


MachineConfItem::MachineConfItem(MachineConf * conf)
  : m_conf(conf),
    m_pairs(nullptr),
    m_count(0),
    m_packed(nullptr),
    m_builtIn(false)
{
}


MachineConfItem::~MachineConfItem()
{
  for (int i = 0; i < m_count; ++i) {
    free(m_pairs[i].tag);
    free(m_pairs[i].value);
  }
  free(m_pairs);
}


// next string of a packed configuration
static char const * nextPacked(char const * s)
{
  return s + strlen(s) + 1;
}


// copies the tags of a packed (built in) configuration to the item, before changing it
void MachineConfItem::unpack()
{
  if (auto p = m_packed) {
    m_packed = nullptr;
    for (; *p; p = nextPacked(nextPacked(p)))
      set(p, nextPacked(p));
  }
}


int MachineConfItem::find(char const * tag) const
{
  for (int i = 0; i < m_count; ++i)
    if (strcmp(m_pairs[i].tag, tag) == 0)
      return i;
  return -1;
}


char const * MachineConfItem::desc() const
{
  auto d = get("desc");
  return d ? d : "";
}


char const * MachineConfItem::get(char const * tag) const
{
  if (m_packed) {
    for (auto p = m_packed; *p; p = nextPacked(nextPacked(p)))
      if (strcmp(p, tag) == 0) {
        auto value = nextPacked(p);
        return value[0] ? value : nullptr;
      }
    return nullptr;
  }
  int i = find(tag);
  return i >= 0 && m_pairs[i].value[0] ? m_pairs[i].value : nullptr;
}


int MachineConfItem::getInt(char const * tag, int defaultValue) const
{
  auto v = get(tag);
  return v ? atoi(v) : defaultValue;
}


int MachineConfItem::getInts(char const * tag, int * values, int count) const
{
  for (int i = 0; i < count; ++i)
    values[i] = 0;
  auto v = get(tag);
  int found = 0;
  while (v && *v && found < count) {
    values[found++] = atoi(v);
    v = strchr(v, ',');
    if (v)
      ++v;
  }
  return found;
}


int MachineConfItem::choice(char const * tag) const
{
  auto field = m_conf->field(tag);
  if (!field || !field->options)
    return 0;
  int r = MachineConf::matchOption(field->options, get(tag));
  return r >= 0 ? r : m_conf->defaultOption(field);
}


void MachineConfItem::set(char const * tag, char const * value)
{
  unpack();
  bool empty = !value || !value[0];
  if (empty && strcmp(tag, "desc") == 0) {
    value = "";
    empty = false;
  }
  int i = find(tag);
  if (empty) {
    if (i >= 0) {
      free(m_pairs[i].tag);
      free(m_pairs[i].value);
      memmove(&m_pairs[i], &m_pairs[i + 1], (m_count - i - 1) * sizeof(Pair));
      --m_count;
    }
  } else if (i >= 0) {
    free(m_pairs[i].value);
    m_pairs[i].value = strdup(value);
  } else {
    m_pairs = (Pair *) realloc(m_pairs, (m_count + 1) * sizeof(Pair));
    m_pairs[m_count].tag   = strdup(tag);
    m_pairs[m_count].value = strdup(value);
    ++m_count;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineConf


MachineConf::MachineConf(MachineConfField const * fields, int fieldsCount, char const * baseDirectory, char const * filename, char const * defaultContent)
  : m_fields(fields),
    m_fieldsCount(fieldsCount),
    m_baseDir(strdup(baseDirectory)),
    m_filename(strdup(filename)),
    m_defaultContent(defaultContent),
    m_builtInContent(nullptr),
    m_items(nullptr),
    m_count(0)
{
}


MachineConf::~MachineConf()
{
  clear();
  free(m_baseDir);
  free(m_filename);
}


void MachineConf::clear()
{
  for (int i = 0; i < m_count; ++i)
    delete m_items[i];
  free(m_items);
  m_items = nullptr;
  m_count = 0;
}


MachineConfField const * MachineConf::field(char const * tag) const
{
  for (int i = 0; i < m_fieldsCount; ++i)
    if (strcmp(m_fields[i].tag, tag) == 0)
      return &m_fields[i];
  return nullptr;
}


// tag name used in memory: the aliases ("dska") become the field tag ("fd0")
char const * MachineConf::canonicalTag(char const * tag) const
{
  for (int i = 0; i < m_fieldsCount; ++i) {
    auto aliases = m_fields[i].aliases;
    if (!aliases)
      continue;
    int len = strlen(tag);
    for (auto p = aliases; *p; ) {
      auto e = strchr(p, '|');
      int alen = e ? e - p : strlen(p);
      if (alen == len && strncmp(p, tag, len) == 0)
        return m_fields[i].tag;
      p += alen + (e ? 1 : 0);
    }
  }
  return tag;
}


bool MachineConf::addLoaded(MachineConfItem * item)
{
  if (item->m_packed ? !item->get("desc") : item->find("desc") < 0) {
    delete item;
    return false;
  }
  m_items = (MachineConfItem * *) realloc(m_items, (m_count + 1) * sizeof(MachineConfItem *));
  m_items[m_count++] = item;
  return true;
}


void MachineConf::fullPath(char const * path, char * dest, size_t destSize) const
{
  snprintf(dest, destSize, "%s/%s", m_baseDir, path);
}


int64_t MachineConf::fileSize(char const * path) const
{
  int len = strlen(m_baseDir) + strlen(path) + 2;
  char full[len];
  fullPath(path, full, len);
  struct stat st;
  return stat(full, &st) == 0 ? st.st_size : -1;
}


bool MachineConf::load()
{
  clear();

  bool ok = false;

  // built in configurations: the items point to the packed text, no copy
  if (auto p = m_builtInContent) {
    while (*p) {
      auto item = new MachineConfItem(this);
      item->m_packed  = p;
      item->m_builtIn = true;
      addLoaded(item);
      while (*p)
        p = nextPacked(nextPacked(p));
      ++p;
    }
    ok = true;
  }

  int len = strlen(m_baseDir) + strlen(m_filename) + 2;
  char path[len];
  fullPath(m_filename, path, len);

  // a default configurations file if necessary
  struct stat st;
  if (m_defaultContent && stat(path, &st) != 0) {
    if (auto f = fopen(path, "wb")) {
      fwrite(m_defaultContent, 1, strlen(m_defaultContent), f);
      fclose(f);
    }
  }

  if (auto file = fopen(path, "rb")) {
    parse(file);
    fclose(file);
    ok = true;
  }

  return ok;
}


// reads the configurations of a file, one per line
void MachineConf::parse(FILE * file)
{
  std::unique_ptr<char[]> value(new char[MAXVALUELENGTH + 1]);
  char tag[MAXTAGLENGTH + 1];
  auto item = new MachineConfItem(this);
  int c = fgetc(file);
  while (c != EOF) {
    while (c != EOF && (isspace(c) || iscntrl(c))) {
      if (c == 0x0a) {
        // new line
        addLoaded(item);
        item = new MachineConfItem(this);
      }
      c = fgetc(file);
    }
    if (c == EOF)
      break;
    // tag
    int ipos = 0;
    while (c != EOF && !isspace(c)) {
      if (ipos < MAXTAGLENGTH)
        tag[ipos++] = c;
      c = fgetc(file);
    }
    tag[ipos] = 0;
    // spaces, not the end of the line
    while (c != EOF && isspace(c) && c != 0x0a)
      c = fgetc(file);
    // value
    ipos = 0;
    bool quote = false;
    while (c != EOF && (quote || !isspace(c))) {
      if (c == '"')
        quote = !quote;
      else if (ipos < MAXVALUELENGTH)
        value[ipos++] = c;
      c = fgetc(file);
    }
    value[ipos] = 0;
    item->set(canonicalTag(tag), value.get());
  }
  addLoaded(item);
}


bool MachineConf::save()
{
  int len = strlen(m_baseDir) + strlen(m_filename) + 2;
  char path[len];
  fullPath(m_filename, path, len);
  auto file = fopen(path, "wb");
  if (!file)
    return false;
  for (int i = 0; i < m_count; ++i) {
    auto item = m_items[i];
    if (item->isBuiltIn())
      continue;
    fprintf(file, "desc \"%s\" ", item->desc());
    for (int p = 0; p < item->m_count; ++p) {
      auto const & pair = item->m_pairs[p];
      if (strcmp(pair.tag, "desc") == 0)
        continue;
      if (strpbrk(pair.value, " \t"))
        fprintf(file, "%s \"%s\" ", pair.tag, pair.value);
      else
        fprintf(file, "%s %s ", pair.tag, pair.value);
    }
    fputs("\r\n", file);
  }
  fclose(file);
  return true;
}


MachineConfItem * MachineConf::insert(int index, char const * desc)
{
  auto item = new MachineConfItem(this);
  item->set("desc", desc);
  if (index < 0 || index > m_count)
    index = m_count;
  m_items = (MachineConfItem * *) realloc(m_items, (m_count + 1) * sizeof(MachineConfItem *));
  memmove(&m_items[index + 1], &m_items[index], (m_count - index) * sizeof(MachineConfItem *));
  m_items[index] = item;
  ++m_count;
  return item;
}


int MachineConf::clone(int index)
{
  auto src = item(index);
  if (!src)
    return -1;
  std::unique_ptr<char[]> desc(new char[MAXVALUELENGTH + 1]);
  snprintf(desc.get(), MAXVALUELENGTH + 1, "Copy of %s", src->desc());
  const int newIndex = src->isBuiltIn() ? m_count : index + 1;
  auto copy = insert(newIndex, desc.get());
  auto copyTag = [&](char const * tag, char const * value) {
    if (strcmp(tag, "desc") != 0)
      copy->set(tag, value);
  };
  if (src->m_packed) {
    for (auto p = src->m_packed; *p; p = nextPacked(nextPacked(p)))
      copyTag(p, nextPacked(p));
  } else {
    for (int i = 0; i < src->m_count; ++i)
      copyTag(src->m_pairs[i].tag, src->m_pairs[i].value);
  }
  return newIndex;
}


void MachineConf::remove(int index)
{
  if (index >= 0 && index < m_count) {
    delete m_items[index];
    memmove(&m_items[index], &m_items[index + 1], (m_count - index - 1) * sizeof(MachineConfItem *));
    --m_count;
  }
}


bool MachineConf::isURL(char const * value)
{
  return value && (strncmp("http://", value, 7) == 0 || strncmp("https://", value, 8) == 0);
}


MachineImageInfo MachineConf::imageInfo(char const * value) const
{
  MachineImageInfo info = { MachineImageState::None, -1, "", false };
  if (!value || !value[0])
    return info;
  info.remote = isURL(value);
  if (info.remote)
    Downloader::fileNameFromURL(value, info.name, sizeof(info.name));
  else
    snprintf(info.name, sizeof(info.name), "%s", value);
  info.size   = fileSize(info.name);
  if (info.size >= 0) {
    info.state = MachineImageState::Ready;
  } else if (info.remote) {
    char partname[strlen(info.name) + 6];
    sprintf(partname, "%s.part", info.name);
    info.size  = fileSize(partname);
    info.state = info.size >= 0 ? MachineImageState::Resume : MachineImageState::Download;
  } else
    info.state = MachineImageState::Missing;
  return info;
}


// options: "value|alias=Label;value=Label;value"


// start of the option "index", nullptr if not found. *len = length up to ';' or the end
static char const * findOption(char const * options, int index, int * len)
{
  auto p = options;
  for (int i = 0; p && *p; ++i) {
    auto e = strchr(p, ';');
    int l  = e ? e - p : strlen(p);
    if (i == index) {
      *len = l;
      return p;
    }
    p = e ? e + 1 : nullptr;
  }
  return nullptr;
}


int MachineConf::optionsCount(char const * options)
{
  int count = 0, len;
  while (findOption(options, count, &len))
    ++count;
  return count;
}


int MachineConf::matchOption(char const * options, char const * value)
{
  if (!options || !value)
    return -1;
  int vlen = strlen(value), len;
  for (int i = 0; auto p = findOption(options, i, &len); ++i) {
    auto eq  = (char const *) memchr(p, '=', len);
    auto end = eq ? eq : p + len;
    // aliases
    while (p < end) {
      auto bar = (char const *) memchr(p, '|', end - p);
      auto aend = bar ? bar : end;
      if (aend - p == vlen && strncasecmp(p, value, vlen) == 0)
        return i;
      p = aend + 1;
    }
  }
  return -1;
}


void MachineConf::optionValue(char const * options, int index, char * dest, size_t destSize)
{
  int len;
  auto p = findOption(options, index, &len);
  dest[0] = 0;
  if (p && destSize > 0) {
    int l = 0;
    while (l < len && p[l] != '=' && p[l] != '|')
      ++l;
    l = imin(l, (int) destSize - 1);
    memcpy(dest, p, l);
    dest[l] = 0;
  }
}


void MachineConf::optionLabel(char const * options, int index, char * dest, size_t destSize)
{
  int len;
  auto p = findOption(options, index, &len);
  dest[0] = 0;
  if (p && destSize > 0) {
    auto eq = (char const *) memchr(p, '=', len);
    if (eq) {
      len -= eq + 1 - p;
      p = eq + 1;
    } else {
      // no label: the first value
      int l = 0;
      while (l < len && p[l] != '|')
        ++l;
      len = l;
    }
    len = imin(len, (int) destSize - 1);
    memcpy(dest, p, len);
    dest[len] = 0;
  }
}


int MachineConf::defaultOption(MachineConfField const * field) const
{
  int r = field->defaultValue ? matchOption(field->options, field->defaultValue) : 0;
  return r >= 0 ? r : 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineLauncherItem


MachineLauncherItem::MachineLauncherItem()
  : conf(nullptr),
    icon(LauncherIcon::Computer),
    m_stateText(nullptr),
    m_stateColor(LauncherColor::Dim),
    m_cannotRun(nullptr),
    m_notes(nullptr),
    m_worstImage(MachineImageState::None),
    m_fields(nullptr),
    m_fieldsCount(0),
    m_drives(nullptr),
    m_drivesCount(0)
{
}


MachineLauncherItem::~MachineLauncherItem()
{
  reset();
}


// frees everything, before onLoadItem is called again
void MachineLauncherItem::reset()
{
  freeDetails();
  free(m_stateText);
  free(m_cannotRun);
  m_stateText  = nullptr;
  m_cannotRun  = nullptr;
  m_stateColor = LauncherColor::Dim;
  m_worstImage = MachineImageState::None;
  icon         = LauncherIcon::Computer;
}


// frees what only the details show (fields, drives, notes), the list keeps icon and state
void MachineLauncherItem::freeDetails()
{
  free(m_notes);
  m_notes = nullptr;
  for (int i = 0; i < m_fieldsCount; ++i) {
    free(m_fields[i].label);
    free(m_fields[i].value);
  }
  free(m_fields);
  m_fields      = nullptr;
  m_fieldsCount = 0;
  for (int i = 0; i < m_drivesCount; ++i) {
    free(m_drives[i].badge);
    free(m_drives[i].name);
    free(m_drives[i].status);
    free(m_drives[i].extra);
  }
  free(m_drives);
  m_drives      = nullptr;
  m_drivesCount = 0;
}


void MachineLauncherItem::setState(LauncherColor color, char const * text)
{
  free(m_stateText);
  m_stateText  = dupString(text);
  m_stateColor = color;
}


void MachineLauncherItem::setCannotRun(char const * message)
{
  free(m_cannotRun);
  m_cannotRun = dupString(message);
}


void MachineLauncherItem::setNotes(char const * text)
{
  free(m_notes);
  m_notes = dupString(text);
}


void MachineLauncherItem::addField(char const * label, char const * value, LauncherColor color)
{
  if (!m_fields)
    m_fields = (Field *) calloc(MaxFields, sizeof(Field));
  if (m_fields && m_fieldsCount < MaxFields) {
    auto & f = m_fields[m_fieldsCount++];
    f.label = dupString(label ? label : "");
    f.value = dupString(value ? value : "");
    f.color = color;
  }
}


void MachineLauncherItem::addDrive(char const * badge, bool primary, char const * name, char const * status, LauncherColor statusColor, char const * extra)
{
  if (!m_drives)
    m_drives = (Drive *) calloc(MaxDrives, sizeof(Drive));
  if (m_drives && m_drivesCount < MaxDrives) {
    auto & d = m_drives[m_drivesCount++];
    d.badge       = dupString(badge ? badge : "");
    d.name        = dupString(name);
    d.status      = dupString(status);
    d.extra       = dupString(extra);
    d.statusColor = statusColor;
    d.primary     = primary;
  }
}


static void formatSize(char * buf, size_t len, int64_t size)
{
  if (size >= 1048576)
    snprintf(buf, len, "%.1f MB", size / 1048576.0);
  else
    snprintf(buf, len, "%d KB", (int) (size / 1024));
}


MachineImageState MachineLauncherItem::addImage(char const * badge, bool primary, char const * value, char const * extra)
{
  auto info = conf->conf()->imageInfo(value);
  if (info.state == MachineImageState::None)
    return info.state;
  char size[16] = "";
  if (info.size >= 0)
    formatSize(size, sizeof(size), info.size);
  char status[64];
  LauncherColor color;
  switch (info.state) {
    case MachineImageState::Ready:
      snprintf(status, sizeof(status), "On SD card, %s", size);
      color = LauncherColor::Good;
      break;
    case MachineImageState::Download:
      snprintf(status, sizeof(status), "Downloaded at start");
      color = LauncherColor::Accent;
      break;
    case MachineImageState::Resume:
      snprintf(status, sizeof(status), "Partial (%s), resumed at start", size);
      color = LauncherColor::Warning;
      break;
    default:
      snprintf(status, sizeof(status), "Not found on SD card");
      color = LauncherColor::Error;
      break;
  }
  addDrive(badge, primary, info.name, status, color, extra);
  if ((int) info.state > (int) m_worstImage)
    m_worstImage = info.state;
  return info.state;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineLauncherApp: the start screen


namespace {

enum LauncherAction {
  ActionRun,
  ActionEdit,
  ActionNew,
  ActionClone,
  ActionRemove,
  ActionFiles,
  ActionCommand,   // + index of the command
};

}


class MachineLauncherApp : public uiApp {

public:

  using Ink   = uiThemeInk;
  using Style = uiThemeStyle;

  static constexpr int ItemHeight = 36;
  static constexpr int MaxGroups  = 16;

  MachineLauncher *     m_launcher;
  int                   m_selected;       // index of the configuration (not of the list row)
  int                   m_autoRunSeconds;
  int                   m_action;
  int                   m_itemsCount;
  MachineLauncherItem * m_items;
  uiListBox *           m_list;
  uiPaintBox *          m_details;
  uiLabel *             m_hintLabel;
  uiTimerHandle         m_timer;
  char                  m_hints[160];

  // rows of the list: a configuration (index >= 0) or a group header (-1 - group index)
  int *                 m_rows;
  int                   m_rowsCount;
  int                   m_lastRow;
  bool                  m_adjusting;
  char                  m_groups[MaxGroups][40];
  int                   m_groupsCount;


  MachineLauncherApp(MachineLauncher * launcher, int selected, int autoRunSeconds)
    : m_launcher(launcher),
      m_selected(selected),
      m_autoRunSeconds(autoRunSeconds),
      m_action(ActionRun),
      m_itemsCount(launcher->m_conf->count()),
      m_items(new MachineLauncherItem[launcher->m_conf->count() + 1]),
      m_timer(nullptr),
      m_rows(nullptr),
      m_rowsCount(0),
      m_lastRow(0),
      m_adjusting(false),
      m_groupsCount(0)
  {
  }

  ~MachineLauncherApp()
  {
    delete [] m_items;
    delete [] m_rows;
  }

  // the rows of the list (groups when MachineLauncher::setGroupTag() was called)
  void buildRows()
  {
    auto conf     = m_launcher->m_conf;
    auto groupTag = m_launcher->m_groupTag;
    m_rows      = new int[m_itemsCount + MaxGroups + 1];
    m_rowsCount = 0;
    if (!groupTag) {
      for (int i = 0; i < m_itemsCount; ++i)
        m_rows[m_rowsCount++] = i;
      return;
    }
    // group of each configuration
    std::unique_ptr<int[]> group(new int[m_itemsCount + 1]);
    auto field  = conf->field(groupTag);
    bool choice = field && field->type == MachineConfFieldType::Choice && field->options;
    int groupsCount = 0;
    if (choice) {
      groupsCount = imin(MaxGroups, MachineConf::optionsCount(field->options));
      for (int g = 0; g < groupsCount; ++g)
        MachineConf::optionLabel(field->options, g, m_groups[g], sizeof(m_groups[g]));
      for (int i = 0; i < m_itemsCount; ++i)
        group[i] = imin(m_items[i].conf->choice(groupTag), groupsCount - 1);
    } else {
      for (int i = 0; i < m_itemsCount; ++i) {
        auto value = m_items[i].conf->get(groupTag);
        if (!value)
          value = "";
        int g = 0;
        while (g < groupsCount && strcmp(m_groups[g], value) != 0)
          ++g;
        if (g == groupsCount) {
          if (groupsCount == MaxGroups)
            g = MaxGroups - 1;
          else
            strlcpy(m_groups[groupsCount++], value, sizeof(m_groups[0]));
        }
        group[i] = g;
      }
    }
    m_groupsCount = groupsCount;
    // a header and the configurations of each group that is not empty
    for (int g = 0; g < groupsCount; ++g) {
      bool header = false;
      for (int i = 0; i < m_itemsCount; ++i)
        if (group[i] == g) {
          if (!header) {
            m_rows[m_rowsCount++] = -1 - g;
            header = true;
          }
          m_rows[m_rowsCount++] = i;
        }
    }
  }

  // row of a configuration, -1 if not found
  int itemRow(int item)
  {
    for (int r = 0; r < m_rowsCount; ++r)
      if (m_rows[r] == item)
        return r;
    return -1;
  }

  // a row was selected: a header moves the selection to the nearest configuration in the direction of the movement
  void rowSelected(int row)
  {
    if (row >= 0 && row < m_rowsCount && m_rows[row] < 0) {
      int dir = row >= m_lastRow ? 1 : -1;
      int r = row + dir;
      while (r >= 0 && r < m_rowsCount && m_rows[r] < 0)
        r += dir;
      if (r < 0 || r >= m_rowsCount) {
        r = row - dir;
        while (r >= 0 && r < m_rowsCount && m_rows[r] < 0)
          r -= dir;
      }
      if (r >= 0 && r < m_rowsCount) {
        m_adjusting = true;
        m_list->selectItem(r);
        m_adjusting = false;
        row = r;
        if (row < m_lastRow && row > 0 && m_rows[row - 1] < 0)
          m_list->makeItemVisible(row - 1);   // the header of the group stays visible
      }
    }
    m_lastRow = row;
    int sel = row >= 0 && row < m_rowsCount && m_rows[row] >= 0 ? m_rows[row] : -1;
    if (sel != m_selected && sel >= 0) {
      if (m_selected >= 0)
        m_items[m_selected].freeDetails();
      m_selected = sel;
      loadItem(sel, true);
      m_details->repaint();
    }
  }

  RGB888 ink(Ink value)                     { return m_launcher->m_theme->ink(value); }

  RGB888 color(LauncherColor value)
  {
    switch (value) {
      case LauncherColor::Dim:      return ink(Ink::TextDim);
      case LauncherColor::Accent:   return ink(Ink::Accent);
      case LauncherColor::Good:     return ink(Ink::Green);
      case LauncherColor::Warning:  return ink(Ink::Amber);
      case LauncherColor::Error:    return ink(Ink::Red);
      default:                      return ink(Ink::Text);
    }
  }


  // calls onLoadItem for a configuration. Only the selected item keeps the details (fields, drives, notes): with
  // many configurations they don't fit in RAM
  void loadItem(int index, bool details)
  {
    auto & item = m_items[index];
    item.reset();
    item.conf = m_launcher->m_conf->item(index);
    if (m_launcher->onLoadItem) {
      m_launcher->onLoadItem(&item);
      if (!item.m_stateText) {
        // state from the worst disk image
        switch (item.m_worstImage) {
          case MachineImageState::Ready:    item.setState(LauncherColor::Good,    "Ready");                break;
          case MachineImageState::Download: item.setState(LauncherColor::Accent,  "Download needed");      break;
          case MachineImageState::Resume:   item.setState(LauncherColor::Warning, "Download incomplete");  break;
          case MachineImageState::Missing:  item.setState(LauncherColor::Error,   "Disk image missing");   break;
          default:                          item.setState(LauncherColor::Dim,     "No disks");             break;
        }
      }
    }
    if (!details)
      item.freeDetails();
  }


  void loadItems()
  {
    for (int i = 0; i < m_itemsCount; ++i)
      loadItem(i, i == m_selected);
  }


  void init()
  {
    ESP_LOGD("launcher", "free heap %d bytes, largest block %d bytes", (int) heap_caps_get_free_size(MALLOC_CAP_8BIT), (int) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));

    m_launcher->m_theme->apply(this);
    rootWindow()->onPaint = [&]() { m_launcher->paintHeader(canvas()); };

    const int W = rootWindow()->clientSize().width;
    const int H = rootWindow()->clientSize().height;

    m_selected = m_itemsCount > 0 ? iclamp(m_selected, 0, m_itemsCount - 1) : -1;
    loadItems();

    constexpr int Top = uiDarkTheme::HeaderHeight;
    const int listW   = m_launcher->m_listWidth;
    const int listH   = H - Top - 64;

    // configurations
    buildRows();

    new uiStaticLabel(rootWindow(), m_launcher->m_listTitle, Point(12, Top - 2), true, Style::LabelDim);
    m_list = new uiListBox(rootWindow(), Point(12, Top + 14), Size(listW, listH - 14));
    m_list->listBoxStyle().itemHeight = ItemHeight;
    for (int r = 0; r < m_rowsCount; ++r)
      m_list->items().append(m_rows[r] >= 0 ? m_items[m_rows[r]].conf->desc() : m_groups[-1 - m_rows[r]]);
    m_list->onPaintItem = [&](int index, Rect const & r, bool isSelected) { paintItem(index, r, isSelected); };
    m_list->onChange    = [&]() {
      if (!m_adjusting) {
        stopCountdown();
        rowSelected(m_list->firstSelectedItem());
      }
    };
    m_list->onDblClick  = [&]() { quitWith(ActionRun); };
    m_list->onKeyUp     = [&](uiKeyEventInfo const & key) { handleKey(key); };

    // details of the selected configuration
    new uiStaticLabel(rootWindow(), "Details", Point(listW + 22, Top - 2), true, Style::LabelDim);
    auto card = new uiPanel(rootWindow(), Point(listW + 22, Top + 14), Size(W - listW - 34, listH - 14), true, Style::Card);
    m_details = new uiPaintBox(card, Point(1, 1), Size(card->size().width - 2, card->size().height - 2));
    m_details->paintBoxStyle().backgroundColor = card->panelStyle().backgroundColor;
    m_details->onPaint = [&](Rect const & r) { paintDetails(); };

    if (m_selected >= 0) {
      int row = itemRow(m_selected);
      m_lastRow = row;
      m_adjusting = true;
      m_list->selectItem(row);
      m_adjusting = false;
      if (row > 0 && m_rows[row - 1] < 0)
        m_list->makeItemVisible(row - 1);
    }

    // commands
    struct Command { char const * text; int action; };
    static const Command Commands[] = {
      { "Run",    ActionRun },
      { "Edit",   ActionEdit },
      { "New",    ActionNew },
      { "Clone",  ActionClone },
      { "Remove", ActionRemove },
      { "Files",  ActionFiles },
    };
    constexpr int CommandsCount = sizeof(Commands) / sizeof(Commands[0]);
    constexpr int ButtonsGap    = 6;
    auto font = uiDarkTheme::normalFont();
    const int buttonsCount = CommandsCount + m_launcher->m_commandsCount;
    auto button = [&](int i) { return i < CommandsCount ? Commands[i] : Command { m_launcher->m_commands[i - CommandsCount].label, ActionCommand + i - CommandsCount }; };
    // widths: when they don't fit in the screen the widest buttons are reduced first, down to their text
    int textW[CommandsCount + MachineLauncher::MaxCommands];
    int width[CommandsCount + MachineLauncher::MaxCommands];
    int total = (buttonsCount - 1) * ButtonsGap;
    for (int i = 0; i < buttonsCount; ++i) {
      textW[i] = canvas()->textExtent(font, button(i).text);
      width[i] = imax(button(i).action == ActionRun ? 84 : 64, textW[i] + 24);
      total   += width[i];
    }
    while (total > W - 24) {
      int widest = -1;
      for (int i = 0; i < buttonsCount; ++i)
        if (width[i] > textW[i] + 8 && (widest < 0 || width[i] > width[widest]))
          widest = i;
      if (widest < 0)
        break;
      --width[widest];
      --total;
    }
    int x = 12;
    for (int i = 0; i < buttonsCount; ++i) {
      const int action = button(i).action;
      auto btn = new uiButton(rootWindow(), button(i).text, Point(x, Top + listH + 8), Size(width[i], 28), uiButtonKind::Button, true,
                              action == ActionRun ? Style::ButtonAccent : Style::Button);
      btn->onClick = [this, action]() { quitWith(action); };
      x += width[i] + ButtonsGap;
    }

    // status line: hints or countdown on the left, status text on the right
    auto status = m_launcher->m_statusText;
    const int statusW = status ? 160 : 0;
    m_hintLabel = new uiLabel(rootWindow(), "", Point(12, H - 18), Size(W - 24 - (status ? statusW + 6 : 0), 16), true, Style::LabelDim);
    if (status) {
      auto statusLabel = new uiLabel(rootWindow(), status, Point(W - 12 - statusW, H - 18), Size(statusW, 16), true, Style::LabelDim);
      statusLabel->labelStyle().textAlign = uiHAlign::Right;
    }
    if (m_launcher->m_hints) {
      strlcpy(m_hints, m_launcher->m_hints, sizeof(m_hints));
    } else {
      strlcpy(m_hints, "Enter run  F2 edit  Ins new  F5 clone  Del remove  F3 files", sizeof(m_hints));
      for (int i = 0; i < m_launcher->m_commandsCount; ++i) {
        auto const & cmd = m_launcher->m_commands[i];
        int len = strlen(m_hints);
        snprintf(m_hints + len, sizeof(m_hints) - len, "  %s %s", cmd.keyName, cmd.label);
      }
    }
    showHints();

    // start by itself?
    if (m_autoRunSeconds > 0 && m_selected >= 0) {
      m_timer = setTimer(rootWindow(), 1000);
      rootWindow()->onTimer = [&](uiTimerHandle t) { countdownTick(); };
      showCountdown();
    }

    setActiveWindow(rootWindow());
    setFocusedWindow(m_list);
  }


  void quitWith(int action)
  {
    if (m_itemsCount == 0 && (action == ActionRun || action == ActionEdit || action == ActionClone || action == ActionRemove)) {
      messageBox("Machines", "There are no machine configurations: create one with New", "OK", nullptr, nullptr, uiMessageBoxIcon::Info);
      return;
    }
    if ((action == ActionEdit || action == ActionRemove) && m_selected >= 0 && m_items[m_selected].conf->isBuiltIn()) {
      stopCountdown();
      auto desc = m_items[m_selected].conf->desc();
      if (action == ActionRemove) {
        messageBox(desc, "This configuration is built in: it can't be removed", "OK", nullptr, nullptr, uiMessageBoxIcon::Info);
        return;
      }
      if (messageBox(desc, "This configuration is built in. Edit a copy of it?", "Clone", "Cancel") != uiMessageBoxResult::Button1)
        return;
      action = ActionClone;
    }
    if (action == ActionRun && m_selected >= 0 && m_items[m_selected].m_cannotRun) {
      stopCountdown();
      messageBox("Cannot start", m_items[m_selected].m_cannotRun, "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
      return;
    }
    stopCountdown();
    m_action = action;
    rootWindow()->frameProps().fillBackground = false;
    quit(0);
  }


  void handleKey(uiKeyEventInfo const & key)
  {
    switch (key.VK) {
      case VirtualKey::VK_RETURN:
      case VirtualKey::VK_KP_ENTER:
        quitWith(ActionRun);
        return;
      case VirtualKey::VK_F2:
        quitWith(ActionEdit);
        return;
      case VirtualKey::VK_INSERT:
      case VirtualKey::VK_KP_INSERT:
        quitWith(ActionNew);
        return;
      case VirtualKey::VK_DELETE:
      case VirtualKey::VK_KP_DELETE:
        quitWith(ActionRemove);
        return;
      case VirtualKey::VK_F3:
        quitWith(ActionFiles);
        return;
      case VirtualKey::VK_F5:
        quitWith(ActionClone);
        return;
      default:
        break;
    }
    for (int i = 0; i < m_launcher->m_commandsCount; ++i)
      if (key.VK == m_launcher->m_commands[i].key) {
        quitWith(ActionCommand + i);
        return;
      }
    stopCountdown();
  }


  ////////////////////////////////////////////////////////
  // countdown

  void countdownTick()
  {
    // the user did something: stop
    int now = (int) (esp_timer_get_time() / 1000);
    if (lastUserActionTime() + 900 > now) {
      stopCountdown();
      return;
    }
    if (--m_autoRunSeconds <= 0) {
      stopCountdown();
      quitWith(ActionRun);
    } else
      showCountdown();
  }

  void showCountdown()
  {
    m_hintLabel->labelStyle().textColor = ink(Ink::Accent);
    m_hintLabel->setTextFmt("Starting in %d s - press a key to stay here", m_autoRunSeconds);
  }

  void stopCountdown()
  {
    if (m_timer) {
      killTimer(m_timer);
      m_timer = nullptr;
      showHints();
    }
  }

  void showHints()
  {
    m_hintLabel->labelStyle().textColor = ink(Ink::TextDim);
    m_hintLabel->setText(m_hints);
  }


  ////////////////////////////////////////////////////////
  // painting

  void paintIcon(Canvas * cv, LauncherIcon icon, int x, int y, RGB888 color)
  {
    cv->setPenColor(color);
    switch (icon) {
      case LauncherIcon::Floppy:
        cv->drawRectangle(x, y + 1, x + 15, y + 16);
        cv->drawRectangle(x + 4, y + 1, x + 11, y + 6);      // shutter
        cv->drawRectangle(x + 3, y + 10, x + 12, y + 16);    // label
        break;
      case LauncherIcon::HardDisk:
        cv->drawRectangle(x, y + 4, x + 17, y + 13);
        cv->drawLine(x + 2, y + 10, x + 9, y + 10);
        cv->setBrushColor(color);
        cv->fillRectangle(x + 13, y + 9, x + 15, y + 10);    // led
        break;
      case LauncherIcon::Computer:
        cv->drawRectangle(x + 1, y, x + 14, y + 17);
        cv->drawRectangle(x + 3, y + 2, x + 12, y + 9);      // screen
        cv->drawLine(x + 8, y + 13, x + 12, y + 13);         // floppy slot
        cv->drawLine(x + 2, y + 18, x + 13, y + 18);         // base
        break;
      default:
        break;
    }
  }

  void paintGroupHeader(int group, Rect const & r)
  {
    auto cv = m_list->canvas();
    cv->setBrushColor(m_list->listBoxStyle().backgroundColor);
    cv->fillRectangle(r);
    cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(true).Italic(false).Underline(false).Invert(0));
    auto font = uiDarkTheme::smallFont();
    int y = r.Y2 - font->height - 6;
    cv->setPenColor(ink(Ink::Accent));
    cv->drawTextWithEllipsis(font, r.X1 + 8, y, m_groups[group], r.X2 - 4);
    cv->setPenColor(ink(Ink::Border));
    cv->drawLine(r.X1 + 8, r.Y2 - 2, r.X2 - 8, r.Y2 - 2);
  }

  void paintItem(int row, Rect const & r, bool isSelected)
  {
    if (row < 0 || row >= m_rowsCount)
      return;
    if (m_rows[row] < 0) {
      paintGroupHeader(-1 - m_rows[row], r);
      return;
    }
    int index  = m_rows[row];
    auto cv    = m_list->canvas();
    auto & it  = m_items[index];
    bool light = isSelected && m_list->hasFocus();   // on the accent background everything is white
    RGB888 textColor = light ? ink(Ink::White) : ink(Ink::Text);
    RGB888 dimColor  = light ? ink(Ink::White) : ink(Ink::TextDim);

    cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(false).Italic(false).Underline(false).Invert(0));

    const int tx = it.icon == LauncherIcon::None ? r.X1 + 8 : r.X1 + 34;
    paintIcon(cv, it.icon, r.X1 + 8, r.Y1 + 8, dimColor);

    cv->setPenColor(textColor);
    cv->drawTextWithEllipsis(uiDarkTheme::normalFont(), tx, r.Y1 + 3, it.conf->desc(), r.X2 - 4);

    if (it.m_stateText) {
      RGB888 stateColor = light ? ink(Ink::White) : color(it.m_stateColor);
      cv->setPenColor(stateColor);
      cv->setBrushColor(stateColor);
      cv->fillRectangle(tx, r.Y1 + 23, tx + 4, r.Y1 + 27);
      cv->drawText(uiDarkTheme::smallFont(), tx + 10, r.Y1 + 19, it.m_stateText);
    }
  }

  // draws text in up to maxLines lines, breaking at the spaces (a new line character starts a paragraph). Returns
  // the height used
  int drawWrapped(Canvas * cv, FontInfo const * font, int x, int y, int maxX, char const * text, int maxLines)
  {
    const int startY = y;
    int lines = 0;
    while (*text && lines < maxLines) {
      if (*text == '\n') {
        // new paragraph: a small gap
        ++text;
        if (lines > 0)
          y += 4;
        continue;
      }
      // longest part that fits (up to the end of the paragraph)
      auto nl = strchr(text, '\n');
      int len = nl ? nl - text : strlen(text), fit = 0;
      for (int i = 1; i <= len; ++i) {
        if (i < len && text[i] != ' ')
          continue;
        char part[i + 1];
        memcpy(part, text, i);
        part[i] = 0;
        if (x + cv->textExtent(font, part) > maxX)
          break;
        fit = i;
      }
      if (fit == 0 || (lines == maxLines - 1 && fit < len)) {
        // a word longer than the line, or the last line: cut with ellipsis
        char part[len + 1];
        memcpy(part, text, len);
        part[len] = 0;
        cv->drawTextWithEllipsis(font, x, y, part, maxX);
        y += font->height + 2;
        ++lines;
        if (lines == maxLines)
          break;
        text += len;
        continue;
      }
      char part[fit + 1];
      memcpy(part, text, fit);
      part[fit] = 0;
      cv->drawText(font, x, y, part);
      text += fit;
      while (*text == ' ')
        ++text;
      y += font->height + 2;
      ++lines;
    }
    return y - startY;
  }

  void paintDetails()
  {
    auto cv = m_details->canvas();
    cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(false).Italic(false).Underline(false).Invert(0));
    const int maxX = m_details->clientSize().width - 10;
    const auto smallFont  = uiDarkTheme::smallFont();
    const auto normalFont = uiDarkTheme::normalFont();

    if (m_selected < 0) {
      cv->setPenColor(ink(Ink::TextDim));
      cv->drawText(normalFont, 10, 10, "No machine selected");
      return;
    }
    auto const & it = m_items[m_selected];

    int y = 8;
    cv->setPenColor(ink(Ink::White));
    y += drawWrapped(cv, normalFont, 10, y, maxX, it.conf->desc(), 2) + 6;

    // fields: labels column as wide as the longest label
    int valueX = 0;
    for (int i = 0; i < it.m_fieldsCount; ++i)
      valueX = imax(valueX, cv->textExtent(smallFont, it.m_fields[i].label));
    valueX += 10 + 12;
    for (int i = 0; i < it.m_fieldsCount; ++i) {
      auto const & f = it.m_fields[i];
      cv->setPenColor(ink(Ink::TextDim));
      cv->drawText(smallFont, 10, y, f.label);
      cv->setPenColor(color(f.color));
      cv->drawTextWithEllipsis(smallFont, valueX, y, f.value, maxX);
      y += smallFont->height + 4;
    }

    if (it.m_drivesCount > 0) {
      y += 4;
      cv->setPenColor(ink(Ink::Border));
      cv->drawLine(10, y, maxX, y);
      y += 8;

      // drives: badges as wide as the widest one
      int badgeW = 22;
      for (int i = 0; i < it.m_drivesCount; ++i)
        badgeW = imax(badgeW, cv->textExtent(smallFont, it.m_drives[i].badge) + 8);
      const int nameX = 10 + badgeW + 7;
      for (int i = 0; i < it.m_drivesCount; ++i) {
        auto const & d = it.m_drives[i];

        cv->setBrushColor(d.primary ? ink(Ink::AccentDark) : ink(Ink::Hover));
        cv->fillRectangle(10, y, 10 + badgeW - 1, y + 17);
        cv->setPenColor(ink(Ink::White));
        cv->drawText(smallFont, 10 + (badgeW - cv->textExtent(smallFont, d.badge)) / 2, y + 3, d.badge);

        cv->setPenColor(d.name ? ink(Ink::Text) : ink(Ink::TextDim));
        cv->drawTextWithEllipsis(normalFont, nameX, y + 1, d.name ? d.name : "(empty)", maxX);
        y += normalFont->height + 4;

        if (d.status) {
          cv->setPenColor(color(d.statusColor));
          cv->drawTextWithEllipsis(smallFont, nameX, y, d.status, maxX);
          y += smallFont->height + 2;
        }
        if (d.extra) {
          cv->setPenColor(ink(Ink::TextDim));
          cv->drawTextWithEllipsis(smallFont, nameX, y, d.extra, maxX);
          y += smallFont->height + 2;
        }
        y += 8;
      }
    }

    // notes: as many lines as fit
    if (it.m_notes) {
      y += 4;
      cv->setPenColor(ink(Ink::Border));
      cv->drawLine(10, y, maxX, y);
      y += 8;
      int lines = (m_details->clientSize().height - 4 - y) / (smallFont->height + 2);
      if (lines > 0) {
        cv->setPenColor(ink(Ink::Text));
        drawWrapped(cv, smallFont, 10, y, maxX, it.m_notes, lines);
      }
    }
  }

};



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineConfDialog: the configuration editor


class MachineConfDialog : public uiApp, public MachineConfEditor {

public:

  using Style = uiThemeStyle;

  static constexpr int MaxFields  = 24;
  static constexpr int MaxNumbers = 4;

  struct Control {
    MachineConfField const * field;
    uiTextEdit *             edit;
    uiComboBox *             combo;
    uiTextEdit *             numbers[MaxNumbers];
    int                      numbersCount;
    char *                   options;      // set by setChoices(), nullptr = field->options
  };

  MachineLauncher *  m_launcher;
  MachineConfItem *  m_item;
  uiFrame *          m_frame;
  Control            m_controls[MaxFields];
  int                m_controlsCount;
  bool               m_notifying;
  bool               m_saved;
  char               m_value[MAXVALUELENGTH + 1];


  MachineConfDialog(MachineLauncher * launcher, MachineConfItem * item)
    : m_launcher(launcher),
      m_item(item),
      m_controlsCount(0),
      m_notifying(false),
      m_saved(false)
  {
  }

  ~MachineConfDialog()
  {
    for (int i = 0; i < m_controlsCount; ++i)
      free(m_controls[i].options);
  }


  Control * control(char const * tag)
  {
    for (int i = 0; i < m_controlsCount; ++i)
      if (strcmp(m_controls[i].field->tag, tag) == 0)
        return &m_controls[i];
    return nullptr;
  }

  char const * options(Control * c)                { return c->options ? c->options : c->field->options; }

  static int numbersCount(MachineConfField const * f)
  {
    return iclamp(f->options ? atoi(f->options) : 1, 1, MaxNumbers);
  }


  void init()
  {
    auto conf = m_launcher->m_conf;
    m_launcher->m_theme->apply(this);
    rootWindow()->onPaint = [&]() { m_launcher->paintHeader(canvas()); };

    const int W = rootWindow()->clientSize().width;
    const int H = rootWindow()->clientSize().height;

    constexpr int hh      = 24;          // controls height
    constexpr int oy      = 4;           // label offset
    int           dy      = hh + 8;      // rows distance
    constexpr int hintH   = 18;          // hint below a row
    constexpr int bw      = 28;          // browse buttons width
    constexpr int nw      = 40;          // number edits width
    constexpr int footerH = 44;

    auto font = uiDarkTheme::normalFont();

    // fields shown in the editor
    for (int i = 0; i < conf->fieldsCount() && m_controlsCount < MaxFields; ++i)
      if (conf->fields()[i].label) {
        auto & c = m_controls[m_controlsCount++];
        memset(&c, 0, sizeof(Control));
        c.field = &conf->fields()[i];
      }

    // height of the rows
    int rowsH = 0, rows = 0, labelW = 0;
    for (int i = 0; i < m_controlsCount; ++i) {
      auto f = m_controls[i].field;
      if (i == 0 || !f->sameRow) {
        rowsH += dy;
        ++rows;
        labelW = imax(labelW, canvas()->textExtent(font, f->label));
      }
    }
    // hints: one line below each row that has at least one
    const int noHintsH = rowsH;
    for (int i = 0; i < m_controlsCount; ) {
      int e = rowEnd(i);
      for (int j = i; j < e; ++j)
        if (m_controls[j].field->hint) {
          rowsH += hintH - 6;
          break;
        }
      i = e;
    }

    m_frame = new uiFrame(rootWindow(), "Machine Configuration", Point(8, 0), Size(W - 16, 200), true, Style::Dialog);
    m_frame->frameProps().resizeable        = false;
    m_frame->frameProps().moveable          = false;
    m_frame->frameProps().hasMaximizeButton = false;
    m_frame->frameProps().hasMinimizeButton = false;
    m_frame->frameProps().hasCloseButton    = false;
    m_frame->onKeyUp = [&](uiKeyEventInfo const & key) {
      // the frame receives a copy of the keys: Enter on a button is only for the button, which may have opened a dialog
      if (activeWindow() != m_frame || (key.VK != VirtualKey::VK_ESCAPE && focusedWindow() && focusedWindow()->objectType().uiButton))
        return;
      if (key.VK == VirtualKey::VK_RETURN || key.VK == VirtualKey::VK_KP_ENTER) {
        saveAndQuit();
      } else if (key.VK == VirtualKey::VK_ESCAPE) {
        justQuit();
      }
    };

    // size from the content, below the header (over it on short displays)
    const int decorationH = m_frame->size().height - m_frame->clientSize().height;
    const int extraH      = decorationH + 10 + 4 + footerH;
    // short displays: without hints, then with closer rows
    const bool showHints  = extraH + rowsH <= H - 8;
    if (!showHints) {
      rowsH = noHintsH;
      while (extraH + rowsH > H - 8 && dy > hh + 2) {
        --dy;
        rowsH -= rows;
      }
    }
    const int frameH      = imin(H - 8, extraH + rowsH);
    const int frameY      = imax(0, imin(uiDarkTheme::HeaderHeight, H - frameH - 4));
    reshapeWindow(m_frame, Rect(8, frameY, W - 9, frameY + frameH - 1));

    // the new size is applied later: client area from the computed height
    const int cx    = m_frame->clientPos().X;
    const int cy    = m_frame->clientPos().Y;
    const int cw    = m_frame->clientSize().width;
    const int ch    = frameH - decorationH;
    const int lx    = cx + 10;                       // labels
    const int ex    = lx + imax(84, labelW + 12);    // controls
    const int right = cx + cw - 10;                  // right margin

    int y = cy + 10;
    for (int i = 0; i < m_controlsCount; ) {
      int e = rowEnd(i);

      // widths: fixed ones, then the rest to the flexible fields
      int fixedW = 0, flexCount = 0;
      bool hasHint = false;
      for (int j = i; j < e; ++j) {
        auto f = m_controls[j].field;
        int w = controlWidth(f, nw);
        if (w)
          fixedW += w;
        else
          ++flexCount;
        if (j > i)
          fixedW += 12 + (f->label[0] ? canvas()->textExtent(font, f->label) + 8 : 0);
        hasHint |= showHints && f->hint != nullptr;
      }
      const int flexW = flexCount ? imax(40, (right - ex - fixedW) / flexCount) : 0;

      new uiStaticLabel(m_frame, m_controls[i].field->label, Point(lx, y + oy));
      int x = ex;
      char const * hint = nullptr;
      for (int j = i; j < e; ++j) {
        auto & c = m_controls[j];
        auto f   = c.field;
        if (j > i) {
          x += 12;
          if (f->label[0]) {
            new uiStaticLabel(m_frame, f->label, Point(x, y + oy));
            x += canvas()->textExtent(font, f->label) + 8;
          }
        }
        int w = controlWidth(f, nw);
        if (!w)
          w = flexW;
        auto value = m_item->get(f->tag);
        switch (f->type) {
          case MachineConfFieldType::File:
          {
            c.edit = new uiTextEdit(m_frame, value ? value : "", Point(x, y), Size(w - bw - 4, hh));
            auto browse = new uiButton(m_frame, "...", Point(x + w - bw, y), Size(bw, hh));
            auto edit = c.edit;
            browse->onClick = [this, edit]() { browseFilename(edit); };
            break;
          }
          case MachineConfFieldType::Choice:
          {
            c.combo = new uiComboBox(m_frame, Point(x, y), Size(w, hh), 24);
            c.combo->onChange = [this, j]() { notifyChange(m_controls[j].field->tag); };
            int sel = m_item->choice(f->tag);
            fillChoices(&c, sel);
            break;
          }
          case MachineConfFieldType::Numbers:
          {
            c.numbersCount = numbersCount(f);
            int values[MaxNumbers];
            m_item->getInts(f->tag, values, c.numbersCount);
            for (int n = 0; n < c.numbersCount; ++n) {
              c.numbers[n] = new uiTextEdit(m_frame, "", Point(x + n * (nw + 4), y), Size(nw, hh));
              c.numbers[n]->setTextFmt("%d", values[n]);
            }
            break;
          }
          default:
            c.edit = new uiTextEdit(m_frame, value ? value : "", Point(x, y), Size(w, hh));
            break;
        }
        if (f->hint && !hint)
          hint = f->hint;
        x += w;
      }
      if (hasHint) {
        new uiStaticLabel(m_frame, hint, Point(ex, y + hh + 2), true, Style::LabelDim);
        y += hintH - 6;
      }
      y += dy;
      i = e;
    }

    // buttons in the footer
    auto footer = new uiPanel(m_frame, Point(cx - 1, cy + ch - footerH), Size(cw + 2, footerH), true, Style::DialogFooter);
    const int by = (footerH - 28) / 2;

    if (m_launcher->m_imageFormatsCount > 0) {
      auto createImageButton = new uiButton(footer, "Create Disk Image", Point(10, by), Size(130, 28));
      createImageButton->onClick = [&]() {
        InputBox ib(this);
        m_launcher->createDiskImage(&ib);
      };
    }

    auto cancelButton = new uiButton(footer, "Cancel", Point(footer->size().width - 170, by), Size(76, 28));
    cancelButton->onClick = [&]() { justQuit(); };

    auto saveButton = new uiButton(footer, "Save", Point(footer->size().width - 86, by), Size(76, 28), uiButtonKind::Button, true, Style::ButtonAccent);
    saveButton->onClick = [&]() { saveAndQuit(); };

    // dependencies between fields
    if (m_launcher->onEditorChange) {
      m_notifying = true;
      m_launcher->onEditorChange(this, nullptr);
      m_notifying = false;
    }

    setActiveWindow(m_frame);
    for (int i = 0; i < m_controlsCount; ++i)
      if (m_controls[i].edit) {
        setFocusedWindow(m_controls[i].edit);
        break;
      }
  }

  // end (excluded) of the row starting at the field i
  int rowEnd(int i)
  {
    int e = i + 1;
    while (e < m_controlsCount && m_controls[e].field->sameRow)
      ++e;
    return e;
  }

  static int controlWidth(MachineConfField const * f, int nw)
  {
    if (f->width)
      return f->width;
    if (f->type == MachineConfFieldType::Numbers)
      return numbersCount(f) * (nw + 4) - 4;
    return 0;
  }

  void fillChoices(Control * c, int select)
  {
    auto opts  = options(c);
    int  count = MachineConf::optionsCount(opts);
    c->combo->items().clear();
    c->combo->items().takeStrings();
    char label[64];
    for (int i = 0; i < count; ++i) {
      MachineConf::optionLabel(opts, i, label, sizeof(label));
      c->combo->items().append(label);
    }
    c->combo->setListHeight(imax(1, imin(count, 6)) * 24);
    c->combo->selectItem(iclamp(select, 0, count - 1));
    c->combo->repaint();
  }

  void notifyChange(char const * tag)
  {
    if (!m_notifying && m_launcher->onEditorChange) {
      m_notifying = true;
      m_launcher->onEditorChange(this, tag);
      m_notifying = false;
    }
  }


  ////////////////////////////////////////////////////////
  // MachineConfEditor

  MachineConfItem * item()                         { return m_item; }

  char const * value(char const * tag)
  {
    m_value[0] = 0;
    auto c = control(tag);
    if (c) {
      switch (c->field->type) {
        case MachineConfFieldType::Choice:
          MachineConf::optionValue(options(c), c->combo->selectedItem(), m_value, sizeof(m_value));
          break;
        case MachineConfFieldType::Numbers:
        {
          bool nonZero = false;
          for (int n = 0; n < c->numbersCount; ++n) {
            int v = atoi(c->numbers[n]->text());
            nonZero |= v != 0;
            int len = strlen(m_value);
            snprintf(m_value + len, sizeof(m_value) - len, n ? ",%d" : "%d", v);
          }
          if (!nonZero)
            m_value[0] = 0;
          break;
        }
        default:
          strlcpy(m_value, c->edit->text(), sizeof(m_value));
          break;
      }
    } else if (auto v = m_item->get(tag)) {
      strlcpy(m_value, v, sizeof(m_value));
    }
    return m_value;
  }

  void setChoices(char const * tag, char const * newOptions, char const * selectValue)
  {
    auto c = control(tag);
    if (c && c->combo) {
      free(c->options);
      c->options = strdup(newOptions);
      fillChoices(c, imax(0, MachineConf::matchOption(c->options, selectValue)));
    }
  }


  ////////////////////////////////////////////////////////
  // actions

  void browseFilename(uiTextEdit * edit)
  {
    auto baseDir = m_launcher->m_conf->baseDirectory();
    const int baseLen = strlen(baseDir);
    std::unique_ptr<char[]> dir(new char[MAXVALUELENGTH + 1]);
    std::unique_ptr<char[]> filename(new char[MAXVALUELENGTH + 1]);
    strlcpy(dir.get(), baseDir, MAXVALUELENGTH + 1);
    strlcpy(filename.get(), edit->text(), MAXVALUELENGTH + 1);
    if (!MachineConf::isURL(filename.get())) {
      // does the filename contain a path? Move it into "dir"
      auto p = strrchr(filename.get(), '/');
      if (p) {
        strlcat(dir.get(), "/", MAXVALUELENGTH + 1);
        int dlen = strlen(dir.get());
        int plen = imin((int) (p - filename.get()), MAXVALUELENGTH - dlen);
        memcpy(dir.get() + dlen, filename.get(), plen);
        dir[dlen + plen] = 0;
        memmove(filename.get(), p + 1, strlen(p + 1) + 1);
      }
    } else
      filename[0] = 0;
    if (fileDialog("Select file", dir.get(), MAXVALUELENGTH, filename.get(), MAXVALUELENGTH, "OK", "Cancel") == uiMessageBoxResult::ButtonOK) {
      if ((int) strlen(dir.get()) > baseLen)
        edit->setTextFmt("%s/%s", dir.get() + baseLen + 1, filename.get()); // relative to the base directory
      else
        edit->setText(filename.get());
      edit->repaint();
    }
  }

  void saveAndQuit()
  {
    for (int i = 0; i < m_controlsCount; ++i) {
      auto f = m_controls[i].field;
      auto v = value(f->tag);
      // a Choice set to its default value is not added (a value already in the file is kept)
      if (f->type == MachineConfFieldType::Choice && f->defaultValue && f->options && !m_controls[i].options && !m_item->get(f->tag) &&
          MachineConf::matchOption(f->options, v) == MachineConf::matchOption(f->options, f->defaultValue))
        v = nullptr;
      m_item->set(f->tag, v);
    }
    if (!m_launcher->m_conf->save()) {
      messageBox("Error", "Unable to save the configuration: check the SD card", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
      return;
    }
    m_saved = true;
    justQuit();
  }

  void justQuit()
  {
    rootWindow()->frameProps().fillBackground = false;
    quit(0);
  }

};



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineLauncher


MachineLauncher::MachineLauncher(InputBox * inputBox, uiDarkTheme * theme, MachineConf * conf, char const * title, char const * subtitle)
  : m_ibox(inputBox),
    m_theme(theme),
    m_conf(conf),
    m_title(title),
    m_subtitle(subtitle),
    m_selected(0),
    m_autoRun(0),
    m_listWidth(270),
    m_listTitle("Machines"),
    m_groupTag(nullptr),
    m_hints(nullptr),
    m_statusText(nullptr),
    m_commandsCount(0),
    m_imageFormats(nullptr),
    m_imageFormatsCount(0),
    m_imageFilename(nullptr)
{
}


MachineLauncher::~MachineLauncher()
{
  free(m_statusText);
}


void MachineLauncher::setStatusText(char const * text)
{
  free(m_statusText);
  m_statusText = dupString(text);
}


void MachineLauncher::setDiskImageFormats(DiskImageFormat const * formats, int count, char const * defaultFilename)
{
  m_imageFormats      = formats;
  m_imageFormatsCount = count;
  m_imageFilename     = defaultFilename;
}


void MachineLauncher::paintHeader(Canvas * canvas)
{
  m_theme->paintHeader(canvas, m_title, m_subtitle);
}


MachineConfItem * MachineLauncher::run(int selectedIndex)
{
  int selected = selectedIndex;
  int autoRun  = m_autoRun;

  while (true) {

    m_conf->load();

    int action;
    {
      MachineLauncherApp app(this, selected, autoRun);
      app.run(m_ibox->getDisplayController());
      selected = app.m_selected;
      action   = app.m_action;
    }
    autoRun = 0;

    switch (action) {
      case ActionRun:
        m_selected = imax(selected, 0);
        return m_conf->item(m_selected);
      case ActionEdit:
        edit(m_conf->item(selected));
        break;
      case ActionNew:
      {
        // after the built in configurations, that always come first. Selected only if saved
        int index = imax(selected, 0);
        while (m_conf->item(index) && m_conf->item(index)->isBuiltIn())
          ++index;
        if (edit(m_conf->insert(index, "New Configuration")))
          selected = index;
        break;
      }
      case ActionClone:
      {
        bool builtIn = selected > -1 && m_conf->item(selected)->isBuiltIn();
        int index = m_conf->clone(selected);
        if (index < 0)
          break;
        // the groups of the built in configurations are theirs: the copy goes with the ones of the user
        if (builtIn && m_groupTag)
          m_conf->item(index)->set(m_groupTag, nullptr);
        if (edit(m_conf->item(index)))
          selected = index;
        break;
      }
      case ActionRemove:
        if (selected > -1 && m_ibox->message("Please confirm", "Remove Configuration?", "No", "Yes") == InputResult::Enter) {
          m_conf->remove(selected);
          m_conf->save();
        }
        break;
      case ActionFiles:
        m_ibox->folderBrowser("Browse Files", m_conf->baseDirectory());
        break;
      default:
        m_commands[action - ActionCommand].action();
        break;
    }
  }
}


// returns true if the configuration has been saved
bool MachineLauncher::edit(MachineConfItem * item)
{
  if (!item)
    return false;
  MachineConfDialog dialog(this, item);
  dialog.run(m_ibox->getDisplayController());
  return dialog.m_saved;
}


void MachineLauncher::createDiskImage(InputBox * ib)
{
  // menu of the formats
  StringList menuItems;
  for (int i = 0; i < m_imageFormatsCount; ++i)
    menuItems.append(m_imageFormats[i].name);
  int s = ib->menu("Create Disk Image", "Select Disk Size", &menuItems);
  if (s < 0 || s >= m_imageFormatsCount)
    return;
  auto const & format = m_imageFormats[s];

  int64_t size = (int64_t) format.sizeKB * 1024;
  if (format.sizeKB == 0) {
    // hard disk size
    char str[5] = "10";
    if (ib->textInput("Hard Disk Size", "Specify Hard Disk size in Megabytes", str, 4) != InputResult::Enter)
      return;
    int MB = atoi(str);
    if (MB <= 0 || MB > 2048) {
      ib->message("Error", "Invalid Hard Disk Size!");
      return;
    }
    size = (int64_t) MB * 1048576;
  }

  // filename
  std::unique_ptr<char[]> dir(new char[MAXVALUELENGTH + 1]);
  std::unique_ptr<char[]> filename(new char[MAXVALUELENGTH + 1]);
  strlcpy(dir.get(), m_conf->baseDirectory(), MAXVALUELENGTH + 1);
  strlcpy(filename.get(), m_imageFilename ? m_imageFilename : "newimage.img", MAXVALUELENGTH + 1);
  if (ib->fileSelector("Image Filename", "Filename", dir.get(), MAXVALUELENGTH, filename.get(), MAXVALUELENGTH) != InputResult::Enter || !filename[0])
    return;
  std::unique_ptr<char[]> path(new char[2 * MAXVALUELENGTH + 2]);
  snprintf(path.get(), 2 * MAXVALUELENGTH + 2, "%s/%s", dir.get(), filename.get());

  bool ok;
  if (format.create)
    ok = format.create(path.get(), size, ib);
  else
    ok = format.FAT12 ? createFAT12FloppyImage(path.get(), format.sizeKB, ib) : createBlankImage(path.get(), size, ib);
  if (!ok)
    ib->message("Error", "Unable to create the disk image");
}


bool MachineLauncher::createBlankImage(char const * filename, int64_t size, InputBox * inputBox)
{
  auto file = fopen(filename, "wb");
  if (!file)
    return false;
  constexpr int BUFSIZE = 4096;
  std::unique_ptr<uint8_t[]> buf(new uint8_t[BUFSIZE]());
  bool ok = true;
  auto write = [&](ProgressForm * form) {
    for (int64_t done = 0; done < size; ) {
      int n = fwrite(buf.get(), 1, (int) (size - done < BUFSIZE ? size - done : BUFSIZE), file);
      if (n <= 0) {
        ok = false;
        break;
      }
      done += n;
      if (form && !form->update((int) (done * 100 / size), "Writing (%lld / %lld bytes)", (long long) done, (long long) size)) {
        ok = false;
        break;
      }
    }
  };
  if (inputBox)
    inputBox->progressBox("", "Abort", true, 380, write);
  else
    write(nullptr);
  fclose(file);
  return ok;
}


bool MachineLauncher::createFAT12FloppyImage(char const * filename, int sizeKB, InputBox * inputBox)
{
  // boot sector for: 320K, 360K, 720K, 1440K, 2880K
  static const uint8_t BOOTSECTOR_WIN[512] = {
    0xeb, 0x3c, 0x90, 0x4d, 0x53, 0x57, 0x49, 0x4e, 0x34, 0x2e, 0x31, 0x00, 0x02, 0x01, 0x01, 0x00, 0x02, 0xe0, 0x00, 0x40, 0x0b, 0xf0, 0x09, 0x00,
    0x12, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x29, 0x00, 0x00, 0x00, 0x00, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x46, 0x41, 0x54, 0x31, 0x32, 0x20, 0x20, 0x20, 0x33, 0xc9, 0x8e, 0xd1, 0xbc, 0xfc, 0x7b, 0x16, 0x07, 0xbd,
    0x78, 0x00, 0xc5, 0x76, 0x00, 0x1e, 0x56, 0x16, 0x55, 0xbf, 0x22, 0x05, 0x89, 0x7e, 0x00, 0x89, 0x4e, 0x02, 0xb1, 0x0b, 0xfc, 0xf3, 0xa4, 0x06,
    0x1f, 0xbd, 0x00, 0x7c, 0xc6, 0x45, 0xfe, 0x0f, 0x38, 0x4e, 0x24, 0x7d, 0x20, 0x8b, 0xc1, 0x99, 0xe8, 0x7e, 0x01, 0x83, 0xeb, 0x3a, 0x66, 0xa1,
    0x1c, 0x7c, 0x66, 0x3b, 0x07, 0x8a, 0x57, 0xfc, 0x75, 0x06, 0x80, 0xca, 0x02, 0x88, 0x56, 0x02, 0x80, 0xc3, 0x10, 0x73, 0xed, 0x33, 0xc9, 0xfe,
    0x06, 0xd8, 0x7d, 0x8a, 0x46, 0x10, 0x98, 0xf7, 0x66, 0x16, 0x03, 0x46, 0x1c, 0x13, 0x56, 0x1e, 0x03, 0x46, 0x0e, 0x13, 0xd1, 0x8b, 0x76, 0x11,
    0x60, 0x89, 0x46, 0xfc, 0x89, 0x56, 0xfe, 0xb8, 0x20, 0x00, 0xf7, 0xe6, 0x8b, 0x5e, 0x0b, 0x03, 0xc3, 0x48, 0xf7, 0xf3, 0x01, 0x46, 0xfc, 0x11,
    0x4e, 0xfe, 0x61, 0xbf, 0x00, 0x07, 0xe8, 0x28, 0x01, 0x72, 0x3e, 0x38, 0x2d, 0x74, 0x17, 0x60, 0xb1, 0x0b, 0xbe, 0xd8, 0x7d, 0xf3, 0xa6, 0x61,
    0x74, 0x3d, 0x4e, 0x74, 0x09, 0x83, 0xc7, 0x20, 0x3b, 0xfb, 0x72, 0xe7, 0xeb, 0xdd, 0xfe, 0x0e, 0xd8, 0x7d, 0x7b, 0xa7, 0xbe, 0x7f, 0x7d, 0xac,
    0x98, 0x03, 0xf0, 0xac, 0x98, 0x40, 0x74, 0x0c, 0x48, 0x74, 0x13, 0xb4, 0x0e, 0xbb, 0x07, 0x00, 0xcd, 0x10, 0xeb, 0xef, 0xbe, 0x82, 0x7d, 0xeb,
    0xe6, 0xbe, 0x80, 0x7d, 0xeb, 0xe1, 0xcd, 0x16, 0x5e, 0x1f, 0x66, 0x8f, 0x04, 0xcd, 0x19, 0xbe, 0x81, 0x7d, 0x8b, 0x7d, 0x1a, 0x8d, 0x45, 0xfe,
    0x8a, 0x4e, 0x0d, 0xf7, 0xe1, 0x03, 0x46, 0xfc, 0x13, 0x56, 0xfe, 0xb1, 0x04, 0xe8, 0xc2, 0x00, 0x72, 0xd7, 0xea, 0x00, 0x02, 0x70, 0x00, 0x52,
    0x50, 0x06, 0x53, 0x6a, 0x01, 0x6a, 0x10, 0x91, 0x8b, 0x46, 0x18, 0xa2, 0x26, 0x05, 0x96, 0x92, 0x33, 0xd2, 0xf7, 0xf6, 0x91, 0xf7, 0xf6, 0x42,
    0x87, 0xca, 0xf7, 0x76, 0x1a, 0x8a, 0xf2, 0x8a, 0xe8, 0xc0, 0xcc, 0x02, 0x0a, 0xcc, 0xb8, 0x01, 0x02, 0x80, 0x7e, 0x02, 0x0e, 0x75, 0x04, 0xb4,
    0x42, 0x8b, 0xf4, 0x8a, 0x56, 0x24, 0xcd, 0x13, 0x61, 0x61, 0x72, 0x0a, 0x40, 0x75, 0x01, 0x42, 0x03, 0x5e, 0x0b, 0x49, 0x75, 0x77, 0xc3, 0x03,
    0x18, 0x01, 0x27, 0x0d, 0x0a, 0x49, 0x6e, 0x76, 0x61, 0x6c, 0x69, 0x64, 0x20, 0x73, 0x79, 0x73, 0x74, 0x65, 0x6d, 0x20, 0x64, 0x69, 0x73, 0x6b,
    0xff, 0x0d, 0x0a, 0x44, 0x69, 0x73, 0x6b, 0x20, 0x49, 0x2f, 0x4f, 0x20, 0x65, 0x72, 0x72, 0x6f, 0x72, 0xff, 0x0d, 0x0a, 0x52, 0x65, 0x70, 0x6c,
    0x61, 0x63, 0x65, 0x20, 0x74, 0x68, 0x65, 0x20, 0x64, 0x69, 0x73, 0x6b, 0x2c, 0x20, 0x61, 0x6e, 0x64, 0x20, 0x74, 0x68, 0x65, 0x6e, 0x20, 0x70,
    0x72, 0x65, 0x73, 0x73, 0x20, 0x61, 0x6e, 0x79, 0x20, 0x6b, 0x65, 0x79, 0x0d, 0x0a, 0x00, 0x00, 0x49, 0x4f, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x53, 0x59, 0x53, 0x4d, 0x53, 0x44, 0x4f, 0x53, 0x20, 0x20, 0x20, 0x53, 0x59, 0x53, 0x7f, 0x01, 0x00, 0x41, 0xbb, 0x00, 0x07, 0x60, 0x66, 0x6a,
    0x00, 0xe9, 0x3b, 0xff, 0x00, 0x00, 0x55, 0xaa };

  // boot sector for: 1200K
  static const uint8_t BOOTSECTOR_MSDOS5[512] = {
    0xeb, 0x3c, 0x90, 0x4d, 0x53, 0x44, 0x4f, 0x53, 0x35, 0x2e, 0x30, 0x00, 0x02, 0x01, 0x01, 0x00, 0x02, 0xe0, 0x00, 0x60, 0x09, 0xf9, 0x08, 0x00,
    0x0f, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x29, 0xd1, 0x40, 0x38, 0xda, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x46, 0x41, 0x54, 0x31, 0x32, 0x20, 0x20, 0x20, 0xfa, 0x33, 0xc0, 0x8e, 0xd0, 0xbc, 0x00, 0x7c, 0x16, 0x07,
    0xbb, 0x78, 0x00, 0x36, 0xc5, 0x37, 0x1e, 0x56, 0x16, 0x53, 0xbf, 0x3e, 0x7c, 0xb9, 0x0b, 0x00, 0xfc, 0xf3, 0xa4, 0x06, 0x1f, 0xc6, 0x45, 0xfe,
    0x0f, 0x8b, 0x0e, 0x18, 0x7c, 0x88, 0x4d, 0xf9, 0x89, 0x47, 0x02, 0xc7, 0x07, 0x3e, 0x7c, 0xfb, 0xcd, 0x13, 0x72, 0x79, 0x33, 0xc0, 0x39, 0x06,
    0x13, 0x7c, 0x74, 0x08, 0x8b, 0x0e, 0x13, 0x7c, 0x89, 0x0e, 0x20, 0x7c, 0xa0, 0x10, 0x7c, 0xf7, 0x26, 0x16, 0x7c, 0x03, 0x06, 0x1c, 0x7c, 0x13,
    0x16, 0x1e, 0x7c, 0x03, 0x06, 0x0e, 0x7c, 0x83, 0xd2, 0x00, 0xa3, 0x50, 0x7c, 0x89, 0x16, 0x52, 0x7c, 0xa3, 0x49, 0x7c, 0x89, 0x16, 0x4b, 0x7c,
    0xb8, 0x20, 0x00, 0xf7, 0x26, 0x11, 0x7c, 0x8b, 0x1e, 0x0b, 0x7c, 0x03, 0xc3, 0x48, 0xf7, 0xf3, 0x01, 0x06, 0x49, 0x7c, 0x83, 0x16, 0x4b, 0x7c,
    0x00, 0xbb, 0x00, 0x05, 0x8b, 0x16, 0x52, 0x7c, 0xa1, 0x50, 0x7c, 0xe8, 0x92, 0x00, 0x72, 0x1d, 0xb0, 0x01, 0xe8, 0xac, 0x00, 0x72, 0x16, 0x8b,
    0xfb, 0xb9, 0x0b, 0x00, 0xbe, 0xe6, 0x7d, 0xf3, 0xa6, 0x75, 0x0a, 0x8d, 0x7f, 0x20, 0xb9, 0x0b, 0x00, 0xf3, 0xa6, 0x74, 0x18, 0xbe, 0x9e, 0x7d,
    0xe8, 0x5f, 0x00, 0x33, 0xc0, 0xcd, 0x16, 0x5e, 0x1f, 0x8f, 0x04, 0x8f, 0x44, 0x02, 0xcd, 0x19, 0x58, 0x58, 0x58, 0xeb, 0xe8, 0x8b, 0x47, 0x1a,
    0x48, 0x48, 0x8a, 0x1e, 0x0d, 0x7c, 0x32, 0xff, 0xf7, 0xe3, 0x03, 0x06, 0x49, 0x7c, 0x13, 0x16, 0x4b, 0x7c, 0xbb, 0x00, 0x07, 0xb9, 0x03, 0x00,
    0x50, 0x52, 0x51, 0xe8, 0x3a, 0x00, 0x72, 0xd8, 0xb0, 0x01, 0xe8, 0x54, 0x00, 0x59, 0x5a, 0x58, 0x72, 0xbb, 0x05, 0x01, 0x00, 0x83, 0xd2, 0x00,
    0x03, 0x1e, 0x0b, 0x7c, 0xe2, 0xe2, 0x8a, 0x2e, 0x15, 0x7c, 0x8a, 0x16, 0x24, 0x7c, 0x8b, 0x1e, 0x49, 0x7c, 0xa1, 0x4b, 0x7c, 0xea, 0x00, 0x00,
    0x70, 0x00, 0xac, 0x0a, 0xc0, 0x74, 0x29, 0xb4, 0x0e, 0xbb, 0x07, 0x00, 0xcd, 0x10, 0xeb, 0xf2, 0x3b, 0x16, 0x18, 0x7c, 0x73, 0x19, 0xf7, 0x36,
    0x18, 0x7c, 0xfe, 0xc2, 0x88, 0x16, 0x4f, 0x7c, 0x33, 0xd2, 0xf7, 0x36, 0x1a, 0x7c, 0x88, 0x16, 0x25, 0x7c, 0xa3, 0x4d, 0x7c, 0xf8, 0xc3, 0xf9,
    0xc3, 0xb4, 0x02, 0x8b, 0x16, 0x4d, 0x7c, 0xb1, 0x06, 0xd2, 0xe6, 0x0a, 0x36, 0x4f, 0x7c, 0x8b, 0xca, 0x86, 0xe9, 0x8a, 0x16, 0x24, 0x7c, 0x8a,
    0x36, 0x25, 0x7c, 0xcd, 0x13, 0xc3, 0x0d, 0x0a, 0x4e, 0x6f, 0x6e, 0x2d, 0x53, 0x79, 0x73, 0x74, 0x65, 0x6d, 0x20, 0x64, 0x69, 0x73, 0x6b, 0x20,
    0x6f, 0x72, 0x20, 0x64, 0x69, 0x73, 0x6b, 0x20, 0x65, 0x72, 0x72, 0x6f, 0x72, 0x0d, 0x0a, 0x52, 0x65, 0x70, 0x6c, 0x61, 0x63, 0x65, 0x20, 0x61,
    0x6e, 0x64, 0x20, 0x70, 0x72, 0x65, 0x73, 0x73, 0x20, 0x61, 0x6e, 0x79, 0x20, 0x6b, 0x65, 0x79, 0x20, 0x77, 0x68, 0x65, 0x6e, 0x20, 0x72, 0x65,
    0x61, 0x64, 0x79, 0x0d, 0x0a, 0x00, 0x49, 0x4f, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x53, 0x59, 0x53, 0x4d, 0x53, 0x44, 0x4f, 0x53, 0x20, 0x20,
    0x20, 0x53, 0x59, 0x53, 0x00, 0x00, 0x55, 0xaa };

  static const struct {
    int             sizeKB;
    uint8_t const * bootSector;
    uint8_t         geometry[16];   // offset 0x0c
    uint8_t         FATID;
    uint8_t         FAT1Size;       // 512 byte sectors
    uint8_t         FAT2Size;
  } Formats[] = {
    {  320, BOOTSECTOR_WIN,    { 0x02, 0x02, 0x01, 0x00, 0x02, 0x70, 0x00, 0x80, 0x02, 0xFF, 0x01, 0x00, 0x08, 0x00, 0x02, 0x00 }, 0xff, 1,  8 },
    {  360, BOOTSECTOR_WIN,    { 0x02, 0x02, 0x01, 0x00, 0x02, 0x70, 0x00, 0xD0, 0x02, 0xFD, 0x02, 0x00, 0x09, 0x00, 0x02, 0x00 }, 0xfd, 2,  9 },
    {  720, BOOTSECTOR_WIN,    { 0x02, 0x02, 0x01, 0x00, 0x02, 0x70, 0x00, 0xA0, 0x05, 0xF9, 0x03, 0x00, 0x09, 0x00, 0x02, 0x00 }, 0xf9, 3, 10 },
    { 1200, BOOTSECTOR_MSDOS5, { 0x02, 0x01, 0x01, 0x00, 0x02, 0xE0, 0x00, 0x60, 0x09, 0xF9, 0x08, 0x00, 0x0F, 0x00, 0x02, 0x00 }, 0xf9, 8, 22 },
    { 1440, BOOTSECTOR_WIN,    { 0x02, 0x01, 0x01, 0x00, 0x02, 0xE0, 0x00, 0x40, 0x0B, 0xF0, 0x09, 0x00, 0x12, 0x00, 0x02, 0x00 }, 0xf0, 9, 23 },
    { 2880, BOOTSECTOR_WIN,    { 0x02, 0x02, 0x01, 0x00, 0x02, 0xF0, 0x00, 0x80, 0x16, 0xF0, 0x09, 0x00, 0x24, 0x00, 0x02, 0x00 }, 0xf0, 9, 24 },
  };

  int f = -1;
  for (int i = 0; i < (int) (sizeof(Formats) / sizeof(Formats[0])); ++i)
    if (Formats[i].sizeKB == sizeKB)
      f = i;
  if (f < 0)
    return false;
  auto const & format = Formats[f];

  auto file = fopen(filename, "wb");
  if (!file)
    return false;

  uint8_t sectbuf[512];
  const int size = sizeKB * 1024;

  // fill the entire size with 0xf6
  memset(sectbuf, 0xf6, 512);
  auto fill = [&](ProgressForm * form) {
    for (int i = 0; i < size; i += 512) {
      fwrite(sectbuf, 1, 512, file);
      if (form && !form->update(i * 100 / size, "Formatting (%d / %d bytes)", i, size))
        break;
    }
  };
  if (inputBox)
    inputBox->progressBox("", "Abort", true, 380, fill);
  else
    fill(nullptr);

  // boot sector
  fseek(file, 0, SEEK_SET);
  fwrite(format.bootSector, 1, 512, file);

  // disk geometry
  fseek(file, 0x0c, SEEK_SET);
  fwrite(format.geometry, 1, 16, file);

  // volume serial number
  const uint32_t volSN = rand();
  fseek(file, 0x27, SEEK_SET);
  fwrite(&volSN, 1, 4, file);

  // FAT
  memset(sectbuf, 0x00, 512);
  fseek(file, 0x200, SEEK_SET);
  for (int i = 0; i < format.FAT1Size + format.FAT2Size; ++i)
    fwrite(sectbuf, 1, 512, file);
  sectbuf[0] = format.FATID;
  sectbuf[1] = 0xff;
  sectbuf[2] = 0xff;
  fseek(file, 0x200, SEEK_SET);
  fwrite(sectbuf, 1, 3, file);
  fseek(file, 0x200 + format.FAT1Size * 512, SEEK_SET);
  fwrite(sectbuf, 1, 3, file);

  fclose(file);
  return true;
}



} // end of namespace
