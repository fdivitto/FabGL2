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
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <memory>

#include "fabgl.h"
#include "fabui.h"
#include "fabutils.h"

#include "mconf.h"


using std::unique_ptr;
using fabgl::uiApp;
using fabgl::uiFrame;
using fabgl::uiButton;
using fabgl::uiTextEdit;
using fabgl::uiComboBox;
using fabgl::uiStaticLabel;
using fabgl::uiPanel;
using fabgl::uiKeyEventInfo;
using fabgl::uiButtonKind;
using fabgl::uiMessageBoxResult;
using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::Point;
using fabgl::Size;
using fabgl::RGB888;
using fabgl::VirtualKey;


// proposed configurations, written when the SD card has no configuration file. Disk names are examples: copy the
// images to the SD card with these names, or edit the configurations
#define NL "\r\n"
static const char DefaultConfFile[] =
  "desc \"Macintosh Plus - System 3.2\"           model plus   ram 1024  fd0 \"System 3.2.dsk\""                     NL
  "desc \"Macintosh Plus 2 MB - System 6.0.8\"    model plus   ram 2048  fd0 \"System 6.0.8.dsk\""                   NL
  "desc \"Macintosh Plus - two drives\"           model plus   ram 1024  fd0 \"System 3.2.dsk\"  fd1 \"Data.dsk\""   NL
  "desc \"Macintosh 512Ke - System 3.2\"          model 512ke  ram 512   fd0 \"System 3.2.dsk\""                     NL
  "desc \"Macintosh 512K - System 2.0\"           model 512k   ram 512   fd0 \"System 2.0.dsk\""                     NL
  "desc \"Macintosh 128K - System 1.1\"           model 128k   ram 128   fd0 \"System 1.1.dsk\""                     NL;



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// models and ROMs


struct ModelInfo {
  char const * name;
  char const * tag;
  bool         ROM64K;
  int          ramSizes[3];
  int          ramCount;
  int          defaultRAM;
  uint32_t     checksums[3];     // ROMs of the model, preferred first
};

static const ModelInfo Models[] = {
  { "Macintosh 128K",  "128k",  true,  { 128, 512 },        2, 128,  { 0x28BA61CE, 0x28BA4E50, 0 } },
  { "Macintosh 512K",  "512k",  true,  { 128, 512 },        2, 512,  { 0x28BA4E50, 0x28BA61CE, 0 } },
  { "Macintosh 512Ke", "512ke", false, { 512, 1024, 2048 }, 3, 512,  { 0x4D1F8172, 0x4D1EEAE1, 0x4D1EEEE1 } },
  { "Macintosh Plus",  "plus",  false, { 512, 1024, 2048 }, 3, 1024, { 0x4D1F8172, 0x4D1EEAE1, 0x4D1EEEE1 } },
};


static ModelInfo const & modelInfo(MacModel model)
{
  return Models[(int) model];
}


char const * modelName(MacModel model)
{
  return modelInfo(model).name;
}


char const * modelTag(MacModel model)
{
  return modelInfo(model).tag;
}


bool modelHas64KROM(MacModel model)
{
  return modelInfo(model).ROM64K;
}


int modelRAMSizes(MacModel model, int const * * sizes)
{
  *sizes = modelInfo(model).ramSizes;
  return modelInfo(model).ramCount;
}


char const * ROMDescription(uint32_t checksum)
{
  switch (checksum) {
    case 0x28BA61CE: return "Macintosh 128K/512K ROM v1";
    case 0x28BA4E50: return "Macintosh 512K ROM v2";
    case 0x4D1EEEE1: return "Macintosh Plus ROM v1";
    case 0x4D1EEAE1: return "Macintosh Plus ROM v2";
    case 0x4D1F8172: return "Macintosh Plus ROM v3";
    default:         return nullptr;
  }
}


void SDPath(char * dest, char const * path)
{
  strlcpy(dest, SD_MOUNT_PATH, MAXPATH);
  strlcat(dest, "/", MAXPATH);
  strlcat(dest, path, MAXPATH);
}


long SDFileSize(char const * path)
{
  char fullpath[MAXPATH];
  SDPath(fullpath, path);
  struct stat st;
  return stat(fullpath, &st) == 0 ? st.st_size : -1;
}


static uint32_t ROMChecksum(char const * fullpath)
{
  uint32_t r = 0;
  auto f = fopen(fullpath, "rb");
  if (f) {
    uint8_t b[4];
    if (fread(b, 1, 4, f) == 4)
      r = (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
    fclose(f);
  }
  return r;
}


bool findROM(MachineConfItem * conf, char * path)
{
  if (conf->rom && conf->rom[0]) {
    SDPath(path, conf->rom);
    struct stat st;
    return stat(path, &st) == 0 && st.st_size >= 65536;
  }

  // search the ".rom" files of the root: the one with the preferred checksum of the model, otherwise any ROM of the
  // right size
  auto const & info = modelInfo(conf->model);
  int bestScore = 0;
  auto dir = opendir(SD_MOUNT_PATH);
  if (dir) {
    while (auto ent = readdir(dir)) {
      auto dot = strrchr(ent->d_name, '.');
      if (ent->d_name[0] == '.' || !dot || strcasecmp(dot, ".rom") != 0)
        continue;
      char fullpath[MAXPATH];
      SDPath(fullpath, ent->d_name);
      struct stat st;
      if (stat(fullpath, &st) != 0)
        continue;
      bool sizeOK = info.ROM64K ? (st.st_size >= 65536 && st.st_size < 131072) : st.st_size >= 131072;
      if (!sizeOK)
        continue;
      int score = 1;
      uint32_t checksum = ROMChecksum(fullpath);
      for (int i = 0; i < 3; ++i)
        if (info.checksums[i] && checksum == info.checksums[i])
          score = 4 - i;
      if (score > bestScore) {
        bestScore = score;
        strcpy(path, fullpath);
      }
    }
    closedir(dir);
  }
  return bestScore > 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineConfItem


MachineConfItem::MachineConfItem()
  : next(nullptr),
    desc(nullptr),
    model(MacModel::MacPlus),
    rom(nullptr),
    ramKB(0),
    disk()
{
}


MachineConfItem::~MachineConfItem()
{
  free(desc);
  free(rom);
  for (int i = 0; i < mac::DRIVES; ++i)
    free(disk[i]);
}


void MachineConfItem::setString(char * * dest, char const * value)
{
  free(*dest);
  *dest = (value && value[0]) ? strdup(value) : nullptr;
}


void MachineConfItem::setModel(char const * value)
{
  for (int i = 0; i < (int) (sizeof(Models) / sizeof(Models[0])); ++i)
    if (strcasecmp(value, Models[i].tag) == 0)
      model = (MacModel) i;
}


int MachineConfItem::RAMKB()
{
  auto const & info = modelInfo(model);
  for (int i = 0; i < info.ramCount; ++i)
    if (ramKB == info.ramSizes[i])
      return ramKB;
  return info.defaultRAM;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MachineConf


#define MAXTAGLENGTH   6


MachineConf::MachineConf()
  : m_itemsList(nullptr)
{
}


MachineConf::~MachineConf()
{
  cleanUp();
}


void MachineConf::cleanUp()
{
  while (deleteItem(0))
    ;
}


bool MachineConf::deleteItem(int index)
{
  MachineConfItem * item = m_itemsList;
  MachineConfItem * prev = nullptr;
  while (item && --index > -1) {
    prev = item;
    item = item->next;
  }
  if (item) {
    if (prev)
      prev->next = item->next;
    else
      m_itemsList = item->next;
    delete item;
  }
  return item != nullptr;
}


MachineConfItem * MachineConf::getItem(int index)
{
  auto item = m_itemsList;
  while (item && --index > -1)
    item = item->next;
  return item;
}


void MachineConf::addItem(MachineConfItem * item)
{
  if (item->isValid()) {
    if (m_itemsList) {
      auto prev = m_itemsList;
      while (prev->next)
        prev = prev->next;
      prev->next = item;
    } else
      m_itemsList = item;
  } else
    delete item;
}


// insertingPoint = -1, append
// insertingPoint = 0, insert before first
// insertingPoint > 0, insert before insertingPoint
void MachineConf::insertItem(int insertingPoint, MachineConfItem * item)
{
  if (insertingPoint == 0 || !m_itemsList) {
    item->next = m_itemsList;
    m_itemsList = item;
  } else if (insertingPoint < 0) {
    addItem(item);
  } else {
    auto prev = getItem(insertingPoint - 1);
    if (!prev) {
      addItem(item);
      return;
    }
    item->next = prev->next;
    prev->next = item;
  }
}


void MachineConf::loadFromFile(FILE * file)
{
  cleanUp();
  auto item  = new MachineConfItem;
  unique_ptr<char[]> value(new char[MAXPATH + 1]);
  char tag[MAXTAGLENGTH + 1];
  int ipos;
  int c = fgetc(file);
  while (c != EOF) {
    while (c != EOF && (isspace(c) || iscntrl(c))) {
      if (c == 0x0a) {
        // new line
        addItem(item);
        item = new MachineConfItem;
      }
      c = fgetc(file);
    }
    // get tag
    ipos = 0;
    while (c != EOF && !isspace(c)) {
      if (ipos < MAXTAGLENGTH)
        tag[ipos++] = c;
      c = fgetc(file);
    }
    tag[ipos] = 0;
    // bypass spaces (not the end of the line)
    while (c != EOF && isspace(c) && c != 0x0a)
      c = fgetc(file);
    // get tag value
    ipos = 0;
    bool quote = false;
    while (c != EOF && (quote || !isspace(c))) {
      if (c == '"')
        quote = !quote;
      else if (ipos < MAXPATH)
        value[ipos++] = c;
      c = fgetc(file);
    }
    value[ipos] = 0;
    // assign tag
    if (strcmp("desc", tag) == 0)
      item->setDesc(value.get());
    else if (strcmp("model", tag) == 0)
      item->setModel(value.get());
    else if (strcmp("rom", tag) == 0)
      item->setROM(value.get());
    else if (strcmp("ram", tag) == 0)
      item->setRAM(value.get());
    else if (strcmp("fd0", tag) == 0)
      item->setDisk(0, value.get());
    else if (strcmp("fd1", tag) == 0)
      item->setDisk(1, value.get());
  }
  addItem(item);
}


void MachineConf::saveToFile(FILE * file)
{
  for (auto item = m_itemsList; item; item = item->next) {
    fprintf(file, "desc \"%s\" model %s ", item->desc, modelTag(item->model));
    if (item->ramKB)
      fprintf(file, "ram %d ", item->RAMKB());
    if (item->rom)
      fprintf(file, "rom \"%s\" ", item->rom);
    for (int d = 0; d < mac::DRIVES; ++d)
      if (item->disk[d])
        fprintf(file, "fd%d \"%s\" ", d, item->disk[d]);
    fputs("\r\n", file);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ConfigDialog


struct ConfigDialog : public uiApp {

  using Style = fabgl::uiThemeStyle;

  MachineConf     * mconf;
  MachineConfItem * item;

  RGB888            backgroundColor;

  uiFrame         * mainFrame;
  uiTextEdit      * descEdit;
  uiComboBox      * modelComboBox;
  uiComboBox      * RAMComboBox;
  uiTextEdit      * ROMPathEdit;
  uiTextEdit      * FD0PathEdit;
  uiTextEdit      * FD1PathEdit;


  void init() {
    theme.apply(this);
    rootWindow()->frameStyle().backgroundColor = backgroundColor;

    rootWindow()->onPaint = [&]() { drawInfo(canvas()); };

    // below the header (over it on short displays, like the 320 lines TFT of the ESP32-S3)
    const int W = rootWindow()->clientSize().width;
    const int H = rootWindow()->clientSize().height;
    mainFrame = new uiFrame(rootWindow(), "Machine Configuration", Point(8, fabgl::imin(58, H - 300 - 4)), Size(W - 16, 300), true, Style::Dialog);
    mainFrame->frameProps().resizeable        = false;
    mainFrame->frameProps().moveable          = false;
    mainFrame->frameProps().hasMaximizeButton = false;
    mainFrame->frameProps().hasMinimizeButton = false;
    mainFrame->frameProps().hasCloseButton    = false;
    mainFrame->onKeyUp = [&](uiKeyEventInfo const & key) {
      if (key.VK == VirtualKey::VK_RETURN || key.VK == VirtualKey::VK_KP_ENTER) {
        saveAndQuit();
      } else if (key.VK == VirtualKey::VK_ESCAPE) {
        justQuit();
      }
    };

    const int cx = mainFrame->clientPos().X;
    const int cy = mainFrame->clientPos().Y;
    const int cw = mainFrame->clientSize().width;

    const int lx = cx + 10;          // labels
    const int ex = cx + 104;         // edits
    const int right = cx + cw - 10;  // right margin
    constexpr int hh = 24;           // controls height
    constexpr int oy = 4;            // label offset
    constexpr int dy = hh + 8;
    constexpr int bw = 28;           // browse buttons width

    int y = cy + 10;

    // description
    new uiStaticLabel(mainFrame, "Description", Point(lx, y + oy));
    descEdit = new uiTextEdit(mainFrame, item->desc, Point(ex, y), Size(right - ex, hh));
    y += dy;

    // model and RAM
    new uiStaticLabel(mainFrame, "Model", Point(lx, y + oy));
    modelComboBox = new uiComboBox(mainFrame, Point(ex, y), Size(170, hh), 100);
    for (auto const & m : Models)
      modelComboBox->items().append(m.name);
    modelComboBox->selectItem((int) item->model);
    modelComboBox->onChange = [&]() { updateRAMSizes(); };

    new uiStaticLabel(mainFrame, "RAM", Point(ex + 186, y + oy));
    RAMComboBox = new uiComboBox(mainFrame, Point(ex + 220, y), Size(right - ex - 220, hh), 76);
    updateRAMSizes();
    y += dy;

    // a path edit with its browse button
    auto pathRow = [&](char const * label, char const * value, uiTextEdit * * edit) {
      new uiStaticLabel(mainFrame, label, Point(lx, y + oy));
      *edit = new uiTextEdit(mainFrame, value ? value : "", Point(ex, y), Size(right - ex - bw - 4, hh));
      auto browse = new uiButton(mainFrame, "...", Point(right - bw, y), Size(bw, hh));
      auto e = *edit;
      browse->onClick = [this, e]() { browseFilename(e); };
    };

    pathRow("ROM", item->rom, &ROMPathEdit);
    y += hh + 2;
    new uiStaticLabel(mainFrame, "Empty: search the .rom files of the SD card by checksum", Point(ex, y), true, Style::LabelDim);
    y += 24;
    pathRow("Internal Drive", item->disk[0], &FD0PathEdit);
    y += dy;
    pathRow("External Drive", item->disk[1], &FD1PathEdit);
    y += hh + 2;
    new uiStaticLabel(mainFrame, "400K disks need a 128K/512K or newer, 800K disks a 512Ke/Plus", Point(ex, y), true, Style::LabelDim);

    // bottom buttons, in the dialog footer
    constexpr int footerH = 44;
    auto footer = new uiPanel(mainFrame, Point(cx - 1, cy + mainFrame->clientSize().height - footerH), Size(cw + 2, footerH), true, Style::DialogFooter);
    const int by = (footerH - 28) / 2;

    auto createImageButton = new uiButton(footer, "Create Disk Image", Point(10, by), Size(130, 28));
    createImageButton->onClick = [&]() { createDiskImage(); };

    auto cancelButton = new uiButton(footer, "Cancel", Point(footer->size().width - 170, by), Size(76, 28));
    cancelButton->onClick = [&]() { justQuit(); };

    auto saveButton = new uiButton(footer, "Save", Point(footer->size().width - 86, by), Size(76, 28), uiButtonKind::Button, true, Style::ButtonAccent);
    saveButton->onClick = [&]() { saveAndQuit(); };

    setActiveWindow(mainFrame);
    setFocusedWindow(descEdit);
  }


  MacModel selectedModel() {
    int m = modelComboBox->selectedItem();
    return m >= 0 ? (MacModel) m : MacModel::MacPlus;
  }


  // the RAM sizes of the selected model, keeping the current size if possible
  void updateRAMSizes() {
    int current = item->RAMKB();
    if (RAMComboBox->items().count() > 0) {
      int const * sizes;
      modelRAMSizes(item->model, &sizes);
      int sel = RAMComboBox->selectedItem();
      if (sel >= 0)
        current = sizes[sel];
    }
    item->model = selectedModel();
    int const * sizes;
    int count = modelRAMSizes(item->model, &sizes);
    RAMComboBox->items().clear();
    RAMComboBox->items().takeStrings();
    int sel = -1;
    for (int i = 0; i < count; ++i) {
      if (sizes[i] < 1024)
        RAMComboBox->items().appendFmt("%d KB", sizes[i]);
      else
        RAMComboBox->items().appendFmt("%d MB", sizes[i] / 1024);
      if (sizes[i] == current)
        sel = i;
    }
    if (sel < 0) {
      item->ramKB = 0;
      int def = item->RAMKB();
      for (int i = 0; i < count; ++i)
        if (sizes[i] == def)
          sel = i;
    }
    RAMComboBox->selectItem(sel);
    RAMComboBox->repaint();
  }


  void browseFilename(uiTextEdit * edit) {
    unique_ptr<char[]> dir(new char[MAXPATH + 1] { '/', 'S', 'D', 0 } );
    unique_ptr<char[]> filename(new char[MAXPATH + 1]);
    strlcpy(filename.get(), edit->text(), MAXPATH);
    // does filename contain a path?
    auto p = strrchr(filename.get(), '/');
    if (p) {
      // yes, move it into "dir"
      strlcat(dir.get(), "/", MAXPATH);
      strncat(dir.get(), filename.get(), imin((int) (p - filename.get()), MAXPATH - (int) strlen(dir.get())));
      memmove(filename.get(), p + 1, strlen(p + 1) + 1);
    }
    if (fileDialog("Select file", dir.get(), MAXPATH, filename.get(), MAXPATH, "OK", "Cancel") == uiMessageBoxResult::ButtonOK) {
      if (strlen(dir.get()) > 4)
        edit->setTextFmt("%s/%s", dir.get() + 4, filename.get()); // bypass "/SD/"
      else
        edit->setText(filename.get());
      edit->repaint();
    }
  }


  void saveAndQuit() {
    item->setDesc(descEdit->text());
    item->model = selectedModel();
    int const * sizes;
    int count = modelRAMSizes(item->model, &sizes);
    int sel = RAMComboBox->selectedItem();
    item->ramKB = (sel >= 0 && sel < count) ? sizes[sel] : 0;
    item->setROM(ROMPathEdit->text());
    item->setDisk(0, FD0PathEdit->text());
    item->setDisk(1, FD1PathEdit->text());

    saveMachineConfiguration(mconf);

    justQuit();
  }


  void justQuit() {
    rootWindow()->frameProps().fillBackground = false;
    quit(0);
  }


  // blank 400K or 800K disk: the Macintosh asks to initialize it
  void createDiskImage() {
    InputBox ib(this);
    int s = ib.menu("Create Disk Image", "Select Disk Size", "400K (single sided);800K (double sided)");
    if (s < 0)
      return;
    unique_ptr<char[]> dir(new char[MAXPATH + 1] { '/', 'S', 'D', 0 } );
    unique_ptr<char[]> filename(new char[MAXPATH + 1]);
    strcpy(filename.get(), "Blank.dsk");
    if (fileDialog("Image Filename", dir.get(), MAXPATH, filename.get(), MAXPATH, "OK", "Cancel") != uiMessageBoxResult::ButtonOK)
      return;
    const int size = s == 0 ? 409600 : 819200;
    auto file = fabgl::FileBrowser(dir.get()).openFile(filename.get(), "wb");
    if (!file) {
      ib.message("Error", "Unable to create the file");
      return;
    }
    unique_ptr<uint8_t[]> buf(new uint8_t[4096]());
    for (int sz = size; sz > 0; )
      sz -= fwrite(buf.get(), 1, imin(4096, sz), file);
    fclose(file);
  }

  static int imin(int a, int b) { return a < b ? a : b; }

};



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// helpers


void loadMachineConfiguration(MachineConf * mconf)
{
  fabgl::FileBrowser fb(SD_MOUNT_PATH);

  // saves a default configuration file if necessary
  if (!fb.exists(MACHINE_CONF_FILENAME, false)) {
    auto confFile = fb.openFile(MACHINE_CONF_FILENAME, "wb");
    if (confFile) {
      fwrite(DefaultConfFile, 1, sizeof(DefaultConfFile) - 1, confFile);
      fclose(confFile);
    }
  }

  auto confFile = fb.openFile(MACHINE_CONF_FILENAME, "rb");
  if (confFile) {
    mconf->loadFromFile(confFile);
    fclose(confFile);
  }
}


void saveMachineConfiguration(MachineConf * mconf)
{
  auto confFile = fabgl::FileBrowser(SD_MOUNT_PATH).openFile(MACHINE_CONF_FILENAME, "wb");
  if (confFile) {
    mconf->saveToFile(confFile);
    fclose(confFile);
  }
}


void editConfigDialog(InputBox * ibox, MachineConf * mconf, int idx)
{
  auto item = mconf->getItem(idx);
  if (!item)
    return;
  ConfigDialog app;
  app.mconf           = mconf;
  app.item            = item;
  app.backgroundColor = ibox->backgroundColor();
  app.run(ibox->getDisplayController());
}


void newConfigDialog(InputBox * ibox, MachineConf * mconf, int idx)
{
  auto newItem = new MachineConfItem;
  newItem->setDesc("New Configuration");
  mconf->insertItem(idx, newItem);

  ConfigDialog app;
  app.mconf           = mconf;
  app.item            = newItem;
  app.backgroundColor = ibox->backgroundColor();
  app.run(ibox->getDisplayController());
}


void delConfigDialog(InputBox * ibox, MachineConf * mconf, int idx)
{
  if (idx > -1 && ibox->message("Please confirm", "Remove Configuration?", "No", "Yes") == InputResult::Enter) {
    mconf->deleteItem(idx);
    saveMachineConfiguration(mconf);
  }
}


void drawInfo(fabgl::Canvas * canvas)
{
  using Ink = fabgl::uiThemeInk;
  const int W = canvas->getWidth();
  canvas->setGlyphOptions(fabgl::GlyphOptions().FillBackground(false).Bold(false).Italic(false).Underline(false).Invert(0));
  // title
  canvas->setPenColor(theme.ink(Ink::White));
  canvas->drawText(fabgl::uiDarkTheme::bigFont(), 12, 8, "Macintosh Emulator");
  // credits
  canvas->setPenColor(theme.ink(Ink::TextDim));
  constexpr char const * Credits = "www.fabgl.com - Fabrizio Di Vittorio";
  canvas->drawText(fabgl::uiDarkTheme::smallFont(), W - canvas->textExtent(fabgl::uiDarkTheme::smallFont(), Credits) - 12, 18, Credits);
  // line below
  canvas->setPenColor(theme.ink(Ink::Accent));
  canvas->drawLine(12, 44, W - 13, 44);
}
