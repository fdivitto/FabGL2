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


/*
  Launcher: the start screen of the emulator.

  On the left the machine configurations (with the state of ROM and disks), on the right the details of the selected
  one, below the commands. The selected configuration starts by itself after a few seconds unless a key is pressed or
  the mouse is moved.

  The launcher only chooses: it quits with the selected action (LauncherAction) and app_main() executes it.
*/


#include <sys/stat.h>

#include "mconf.h"


using fabgl::uiApp;
using fabgl::uiListBox;
using fabgl::uiPaintBox;
using fabgl::uiLabel;
using fabgl::uiStaticLabel;
using fabgl::uiPanel;
using fabgl::uiButton;
using fabgl::uiButtonKind;
using fabgl::uiTimerHandle;
using fabgl::uiKeyEventInfo;
using fabgl::uiMessageBoxIcon;
using fabgl::Canvas;
using fabgl::RGB888;
using fabgl::VirtualKey;


enum class LauncherAction {
  Run,
  Edit,
  New,
  Remove,
  Files,
};


// state of a configuration, from the best to the worst
enum class ConfState {
  Ready,
  NoDisk,        // no disk in the internal drive: the Macintosh shows the "?" disk
  DiskMissing,   // a disk image is not on the SD card
  DiskInvalid,   // not a 400K/800K image, or 800K with a 64 KB ROM
  ROMMissing,
};


struct DiskInfo {
  char const * name;     // nullptr = drive empty
  int          size;     // 409600, 819200, 0 = not valid, -1 = not found
};


// a configuration with the state of its ROM and disks, read once when the launcher opens: painting doesn't access the
// SD card (an access between the erase and the redraw of an area makes it flicker)
struct LauncherItem {
  MachineConfItem * conf;
  char              ROMPath[MAXPATH];   // empty = not found
  char              ROMDesc[40];
  int               ROMSize;
  DiskInfo          disks[mac::DRIVES];
  ConfState         state;

  void load(MachineConfItem * conf_)
  {
    conf = conf_;

    // ROM
    ROMSize    = 0;
    ROMDesc[0] = 0;
    if (findROM(conf, ROMPath)) {
      struct stat st;
      if (stat(ROMPath, &st) == 0)
        ROMSize = st.st_size >= 131072 ? 131072 : 65536;
      uint8_t b[4] = { };
      if (auto f = fopen(ROMPath, "rb")) {
        fread(b, 1, 4, f);
        fclose(f);
      }
      auto desc = ROMDescription((b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]);
      snprintf(ROMDesc, sizeof(ROMDesc), "%s", desc ? desc : (ROMSize == 65536 ? "64 KB ROM" : "128 KB ROM"));
    } else
      ROMPath[0] = 0;

    state = ROMPath[0] ? ConfState::Ready : ConfState::ROMMissing;

    // disks
    for (int i = 0; i < mac::DRIVES; ++i) {
      disks[i].name = conf->disk[i];
      disks[i].size = 0;
      ConfState s = ConfState::Ready;
      if (!disks[i].name) {
        s = i == 0 ? ConfState::NoDisk : ConfState::Ready;
      } else if (SDFileSize(disks[i].name) < 0) {
        disks[i].size = -1;
        s = ConfState::DiskMissing;
      } else {
        char path[MAXPATH];
        SDPath(path, disks[i].name);
        disks[i].size = mac::Machine::diskImageSize(path);
        if (disks[i].size == 0 || (disks[i].size == 819200 && ROMSize == 65536))
          s = ConfState::DiskInvalid;
      }
      if ((int) s > (int) state)
        state = s;
    }
  }
};


struct LauncherApp : public uiApp {

  using Ink   = fabgl::uiThemeInk;
  using Style = fabgl::uiThemeStyle;

  static constexpr int ItemHeight = 36;
  static constexpr int MaxItems   = 64;

  MachineConf *    mconf;
  int              selected;          // in: initial selection, out: selected configuration
  int              autoRunSeconds;    // 0 = don't start by itself
  LauncherAction   action;

  int              itemsCount;
  LauncherItem *   items;             // MaxItems, on the heap

  uiListBox *      list;
  uiPaintBox *     details;
  uiLabel *        hintLabel;
  uiTimerHandle    timer;


  LauncherApp(MachineConf * mconf_, int selected_, int autoRunSeconds_)
    : mconf(mconf_),
      selected(selected_),
      autoRunSeconds(autoRunSeconds_),
      action(LauncherAction::Run),
      itemsCount(0),
      items(new LauncherItem[MaxItems]),
      timer(nullptr)
  {
  }

  ~LauncherApp()
  {
    delete [] items;
  }


  void init()
  {
    theme.apply(this);
    rootWindow()->onPaint = [&]() { drawInfo(canvas()); };

    const int W = rootWindow()->clientSize().width;
    const int H = rootWindow()->clientSize().height;

    // machine configurations
    for (auto conf = mconf->getFirstItem(); conf && itemsCount < MaxItems; conf = conf->next)
      items[itemsCount++].load(conf);
    selected = itemsCount > 0 ? fabgl::iclamp(selected, 0, itemsCount - 1) : -1;

    constexpr int Top = 58;
    const int listW   = 250;
    const int listH   = H - Top - 64;

    new uiStaticLabel(rootWindow(), "Machines", Point(12, Top - 2), true, Style::LabelDim);
    list = new uiListBox(rootWindow(), Point(12, Top + 14), Size(listW, listH - 14));
    list->listBoxStyle().itemHeight = ItemHeight;
    for (int i = 0; i < itemsCount; ++i)
      list->items().append(items[i].conf->desc);
    if (selected >= 0)
      list->selectItem(selected);
    list->onPaintItem = [&](int index, Rect const & r, bool isSelected) { paintItem(index, r, isSelected); };
    list->onChange    = [&]() {
      stopCountdown();
      int sel = list->firstSelectedItem();
      if (sel != selected) {
        selected = sel;
        details->repaint();
      }
    };
    list->onDblClick  = [&]() { quitWith(LauncherAction::Run); };
    list->onKeyUp     = [&](uiKeyEventInfo const & key) { handleKey(key); };

    // details of the selected configuration
    new uiStaticLabel(rootWindow(), "Details", Point(listW + 22, Top - 2), true, Style::LabelDim);
    auto card = new uiPanel(rootWindow(), Point(listW + 22, Top + 14), Size(W - listW - 34, listH - 14), true, Style::Card);
    details = new uiPaintBox(card, Point(1, 1), Size(card->size().width - 2, card->size().height - 2));
    details->paintBoxStyle().backgroundColor = card->panelStyle().backgroundColor;
    details->onPaint = [&](Rect const & r) { paintDetails(); };

    // commands
    struct Command { char const * text; int width; LauncherAction action; };
    static const Command Commands[] = {
      { "Run",    84, LauncherAction::Run },
      { "Edit",   64, LauncherAction::Edit },
      { "New",    64, LauncherAction::New },
      { "Remove", 72, LauncherAction::Remove },
      { "Files",  64, LauncherAction::Files },
    };
    int x = 12;
    const int y = Top + listH + 8;
    for (auto const & cmd : Commands) {
      auto button = new uiButton(rootWindow(), cmd.text, Point(x, y), Size(cmd.width, 28), uiButtonKind::Button, true,
                                 cmd.action == LauncherAction::Run ? Style::ButtonAccent : Style::Button);
      auto a = cmd.action;
      button->onClick = [this, a]() { quitWith(a); };
      x += cmd.width + 6;
    }

    hintLabel = new uiLabel(rootWindow(), "", Point(12, H - 18), Size(W - 24, 16), true, Style::LabelDim);
    showHints();

    // start by itself?
    if (autoRunSeconds > 0 && selected >= 0) {
      timer = setTimer(rootWindow(), 1000);
      rootWindow()->onTimer = [&](uiTimerHandle t) { countdownTick(); };
      showCountdown();
    }

    setActiveWindow(rootWindow());
    setFocusedWindow(list);
  }


  void quitWith(LauncherAction value)
  {
    if (itemsCount == 0 && (value == LauncherAction::Run || value == LauncherAction::Edit || value == LauncherAction::Remove)) {
      messageBox("Machines", "There are no machine configurations: create one with New", "OK", nullptr, nullptr, uiMessageBoxIcon::Info);
      return;
    }
    if (value == LauncherAction::Run && !checkRunnable())
      return;
    stopCountdown();
    action = value;
    rootWindow()->frameProps().fillBackground = false;
    quit(0);
  }


  // explains why the selected configuration can't start
  bool checkRunnable()
  {
    auto const & it = items[selected];
    char const * msg = nullptr;
    switch (it.state) {
      case ConfState::ROMMissing:
        msg = modelHas64KROM(it.conf->model) ? "ROM not found: copy a 64 KB Macintosh 128K/512K ROM (.rom) to the SD card"
                                             : "ROM not found: copy a 128 KB Macintosh Plus ROM (.rom) to the SD card";
        break;
      case ConfState::DiskMissing:
        msg = "A disk image is not on the SD card: copy it or edit the configuration";
        break;
      case ConfState::DiskInvalid:
        msg = "A disk image is not valid: 400K/800K images only, 800K disks need a 512Ke/Plus";
        break;
      default:
        return true;
    }
    stopCountdown();
    messageBox("Cannot start", msg, "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
    return false;
  }


  void handleKey(uiKeyEventInfo const & key)
  {
    switch (key.VK) {
      case VirtualKey::VK_RETURN:
      case VirtualKey::VK_KP_ENTER:
        quitWith(LauncherAction::Run);
        break;
      case VirtualKey::VK_F2:
        quitWith(LauncherAction::Edit);
        break;
      case VirtualKey::VK_INSERT:
      case VirtualKey::VK_KP_INSERT:
        quitWith(LauncherAction::New);
        break;
      case VirtualKey::VK_DELETE:
      case VirtualKey::VK_KP_DELETE:
        quitWith(LauncherAction::Remove);
        break;
      case VirtualKey::VK_F3:
        quitWith(LauncherAction::Files);
        break;
      default:
        stopCountdown();
        break;
    }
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
    if (--autoRunSeconds <= 0) {
      stopCountdown();
      quitWith(LauncherAction::Run);
    } else
      showCountdown();
  }

  void showCountdown()
  {
    hintLabel->labelStyle().textColor = theme.ink(Ink::Accent);
    hintLabel->setTextFmt("Starting in %d s - press a key to stay here", autoRunSeconds);
  }

  void stopCountdown()
  {
    if (timer) {
      killTimer(timer);
      timer = nullptr;
      showHints();
    }
  }

  void showHints()
  {
    hintLabel->labelStyle().textColor = theme.ink(Ink::TextDim);
    hintLabel->setText("Enter run  F2 edit  Ins new  Del remove  F3 files  (F12 menu while running)");
  }


  ////////////////////////////////////////////////////////
  // painting

  static RGB888 stateColor(ConfState state)
  {
    switch (state) {
      case ConfState::Ready:       return theme.ink(Ink::Green);
      case ConfState::NoDisk:      return theme.ink(Ink::Amber);
      default:                     return theme.ink(Ink::Red);
    }
  }

  static char const * stateText(ConfState state)
  {
    switch (state) {
      case ConfState::Ready:       return "Ready";
      case ConfState::NoDisk:      return "Ready, no startup disk";
      case ConfState::DiskMissing: return "Disk image missing";
      case ConfState::DiskInvalid: return "Disk image not valid";
      default:                     return "ROM missing";
    }
  }

  static void formatRAM(char * buf, size_t len, int KB)
  {
    if (KB < 1024)
      snprintf(buf, len, "%d KB", KB);
    else
      snprintf(buf, len, "%d MB", KB / 1024);
  }

  // small compact Macintosh icon
  void paintMacIcon(Canvas * cv, int x, int y, RGB888 color)
  {
    cv->setPenColor(color);
    cv->drawRectangle(x, y, x + 13, y + 17);
    cv->drawRectangle(x + 2, y + 2, x + 11, y + 9);      // screen
    cv->drawLine(x + 7, y + 13, x + 11, y + 13);         // floppy slot
    cv->drawLine(x + 1, y + 18, x + 12, y + 18);         // base
  }

  void paintItem(int index, Rect const & r, bool isSelected)
  {
    auto cv    = list->canvas();
    auto conf  = items[index].conf;
    bool light = isSelected && list->hasFocus();   // on the accent background everything is white
    RGB888 textColor = light ? theme.ink(Ink::White) : theme.ink(Ink::Text);
    RGB888 dimColor  = light ? theme.ink(Ink::White) : theme.ink(Ink::TextDim);

    cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(false).Italic(false).Underline(false).Invert(0));

    paintMacIcon(cv, r.X1 + 9, r.Y1 + 8, dimColor);

    cv->setPenColor(textColor);
    cv->drawTextWithEllipsis(fabgl::uiDarkTheme::normalFont(), r.X1 + 34, r.Y1 + 3, conf->desc, r.X2 - 4);

    auto state = items[index].state;
    cv->setPenColor(light ? theme.ink(Ink::White) : stateColor(state));
    cv->setBrushColor(light ? theme.ink(Ink::White) : stateColor(state));
    cv->fillRectangle(r.X1 + 34, r.Y1 + 23, r.X1 + 38, r.Y1 + 27);
    cv->drawText(fabgl::uiDarkTheme::smallFont(), r.X1 + 44, r.Y1 + 19, stateText(state));
  }

  // draws text in up to maxLines lines, breaking at the spaces. Returns the height used
  int drawWrapped(Canvas * cv, fabgl::FontInfo const * font, int x, int y, int maxX, char const * text, int maxLines)
  {
    int lines = 0;
    while (*text && lines < maxLines) {
      // longest part that fits
      int len = strlen(text), fit = 0;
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
      if (fit == 0 || lines == maxLines - 1) {
        cv->drawTextWithEllipsis(font, x, y, text, maxX);
        ++lines;
        break;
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
    return lines * (font->height + 2);
  }

  // "label  value" row
  int paintField(Canvas * cv, int y, char const * label, char const * value, RGB888 valueColor, int maxX)
  {
    const auto smallFont = fabgl::uiDarkTheme::smallFont();
    cv->setPenColor(theme.ink(Ink::TextDim));
    cv->drawText(smallFont, 10, y, label);
    cv->setPenColor(valueColor);
    cv->drawTextWithEllipsis(smallFont, 62, y, value, maxX);
    return smallFont->height + 4;
  }

  void paintDetails()
  {
    auto cv = details->canvas();
    cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(false).Italic(false).Underline(false).Invert(0));
    const int maxX = details->clientSize().width - 10;
    const auto smallFont  = fabgl::uiDarkTheme::smallFont();
    const auto normalFont = fabgl::uiDarkTheme::normalFont();

    if (selected < 0) {
      cv->setPenColor(theme.ink(Ink::TextDim));
      cv->drawText(normalFont, 10, 10, "No machine selected");
      return;
    }
    auto const & it = items[selected];
    auto conf = it.conf;

    int y = 8;
    cv->setPenColor(theme.ink(Ink::White));
    y += drawWrapped(cv, normalFont, 10, y, maxX, conf->desc, 2) + 6;

    char ram[16];
    formatRAM(ram, sizeof(ram), conf->RAMKB());
    y += paintField(cv, y, "Model", modelName(conf->model), theme.ink(Ink::Accent), maxX);
    y += paintField(cv, y, "RAM", ram, theme.ink(Ink::Accent), maxX);
    if (it.ROMPath[0]) {
      y += paintField(cv, y, "ROM", it.ROMDesc, theme.ink(Ink::Accent), maxX);
      y += paintField(cv, y, "", it.ROMPath + strlen(SD_MOUNT_PATH) + 1, theme.ink(Ink::TextDim), maxX);
    } else
      y += paintField(cv, y, "ROM", conf->rom ? conf->rom : "not found on the SD card", theme.ink(Ink::Red), maxX);
    y += 4;

    cv->setPenColor(theme.ink(Ink::Border));
    cv->drawLine(10, y, maxX, y);
    y += 8;

    static char const * DriveName[mac::DRIVES] = { "INT", "EXT" };
    for (int i = 0; i < mac::DRIVES; ++i) {
      auto const & info = it.disks[i];

      // drive badge
      cv->setBrushColor(i == 0 ? theme.ink(Ink::AccentDark) : theme.ink(Ink::Hover));
      cv->fillRectangle(10, y, 37, y + 17);
      cv->setPenColor(theme.ink(Ink::White));
      cv->drawText(smallFont, 13, y + 3, DriveName[i]);

      // image name
      cv->setPenColor(info.name ? theme.ink(Ink::Text) : theme.ink(Ink::TextDim));
      cv->drawTextWithEllipsis(normalFont, 44, y + 1, info.name ? info.name : "(empty)", maxX);
      y += normalFont->height + 4;

      if (info.name) {
        char const * status;
        RGB888 color = theme.ink(Ink::Green);
        if (info.size == -1) {
          status = "Not found on SD card";
          color  = theme.ink(Ink::Red);
        } else if (info.size == 0) {
          status = "Not a 400K/800K disk image";
          color  = theme.ink(Ink::Red);
        } else if (info.size == 819200 && it.ROMSize == 65536) {
          status = "800K disk: needs a 512Ke/Plus";
          color  = theme.ink(Ink::Red);
        } else
          status = info.size == 819200 ? "On SD card, 800K" : "On SD card, 400K";
        cv->setPenColor(color);
        cv->drawTextWithEllipsis(smallFont, 44, y, status, maxX);
        y += smallFont->height + 2;
      }
      y += 8;
    }
  }

};
