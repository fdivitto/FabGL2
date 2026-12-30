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


/*
 * FabBASIC IDE: editor with syntax coloring (fabgl::uiCodeEditor) and the FabBASIC interpreter
 * (fabgl::BasicRuntime): graphics, sprites, sound, files on the SD card and network from BASIC.
 *
 * SD card (ESP32): MISO 16 (2 for PICO-D4), MOSI 17 (12 for PICO-D4), CLK 14, CS 13.
 * ESP32-S3 (Freenove ESP32-S3 Display FNK0104 / FNK0115): TFT display, Bluetooth LE keyboard and mouse.
 */


#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "fabgl.h"
#include "network/downloader.h"
#include "scripting/basicruntime.h"

#include "examples.h"
#include "help.h"


#define SDCARD_MOUNT_PATH  "/SD"

// extension of the programs shown and loaded by Open (FileBrowser filter syntax)
static char const * const ProgramExtension = "bas";
#define DEFAULT_FILE       SDCARD_MOUNT_PATH "/untitled.bas"


using fabgl::uiCodeEditor;
using fabgl::uiSplitter;
using fabgl::uiMenuBar;
using fabgl::BasicResult;
using fabgl::imin;
using fabgl::imax;
using fabgl::FontInfo;
using fabgl::uiWindow;
using fabgl::DisplayMode;


Preferences                preferences;
fabgl::WiFiManager         wifi(&preferences);   // WiFi credentials, shared by the FabGL apps

// 16 colors: VGA (ESP32) or TFT (ESP32-S3)
fabgl::Display16Controller DisplayController;
fabgl::DisplayModes        screenModes(&DisplayController);   // resolution of the IDE (Options) and of the programs
fabgl::PS2Controller       PS2Controller;
fabgl::SoundGenerator      soundGenerator;

fabgl::uiDarkTheme         theme;
fabgl::BasicRuntime        runtime;



////////////////////////////////////////////////////////////////////////////////////
// settings (Options dialog), saved in the preferences


// internal RAM left free by the frame buffer, else it goes to PSRAM: the IDE keeps more for WiFi and HTTPS, the modes set
// by a program are faster in internal RAM
static constexpr int IDEReserve     = 160 * 1024;
static constexpr int ProgramReserve = 60 * 1024;

static char const * const ThemeNames[]  = { "Light", "Dark", "Blue" };
static char const * const AccentNames[] = { "Orange", "Cyan", "Violet", "Green" };
static char const * const CaretNames[]  = { "Vertical line", "Underscore", "Block" };

// Editor fonts, each size from the smallest. The proportions change with the size (4x6 is narrow, 8x8 is square, 9x18 is
// tall): on a monitor that stretches the picture the best one for the eye is not the same
static constexpr int MaxFontSizes = 14;

struct EditorFont {
  char const *     name;
  char const *     id;                      // in the preferences, followed by the size: "mono 8x13"
  FontInfo const * sizes[MaxFontSizes];     // nullptr = end

  int count() const {
    int n = 0;
    while (n < MaxFontSizes && sizes[n])
      ++n;
    return n;
  }

  // size with the most similar height
  int nearest(int height) const {
    int r = 0;
    for (int i = 1, n = count(); i < n; ++i)
      if (abs(sizes[i]->height - height) < abs(sizes[r]->height - height))
        r = i;
    return r;
  }
};

static const EditorFont EditorFonts[] = {
  { "Sans (proportional)", "sans",     { &fabgl::FONT_std_12, &fabgl::FONT_std_14, &fabgl::FONT_std_15, &fabgl::FONT_std_16,
                                         &fabgl::FONT_std_17, &fabgl::FONT_std_18, &fabgl::FONT_std_22, &fabgl::FONT_std_24 } },
  { "Mono",                "mono",     { &fabgl::FONT_5x7,  &fabgl::FONT_5x8,  &fabgl::FONT_6x9,  &fabgl::FONT_6x10, &fabgl::FONT_6x12,
                                         &fabgl::FONT_6x13, &fabgl::FONT_7x13, &fabgl::FONT_8x13, &fabgl::FONT_7x14, &fabgl::FONT_9x15,
                                         &fabgl::FONT_9x18, &fabgl::FONT_10x20 } },
  { "Classic (VGA)",       "vga",      { &fabgl::FONT_4x6,  &fabgl::FONT_6x8,  &fabgl::FONT_8x8,  &fabgl::FONT_8x9,  &fabgl::FONT_8x14,
                                         &fabgl::FONT_8x16, &fabgl::FONT_8x19 } },
  { "Sans (fixed)",        "sansfix",  { &fabgl::FONT_SANSERIF_8x14, &fabgl::FONT_SANSERIF_8x16 } },
  { "Serif",               "serif",    { &fabgl::FONT_BIGSERIF_8x14, &fabgl::FONT_BIGSERIF_8x16 } },
  { "Courier",             "courier",  { &fabgl::FONT_COURIER_8x14 } },
  { "Computer",            "computer", { &fabgl::FONT_COMPUTER_8x14 } },
  { "LCD",                 "lcd",      { &fabgl::FONT_LCD_8x14 } },
};

static constexpr int EditorFontsCount = sizeof(EditorFonts) / sizeof(EditorFonts[0]);

static const fabgl::uiThemeVariant ThemeVariants[] = { fabgl::uiThemeVariant::Light, fabgl::uiThemeVariant::Dark, fabgl::uiThemeVariant::Blue };


struct Settings {
  int  colors      = 0;      // ThemeNames
  int  accent      = 1;      // AccentNames
  int  font        = 2;      // EditorFonts (2 = Classic VGA)
  int  size        = 2;      // EditorFont::sizes (2 = 8x8)
  bool lineNumbers = false;
  bool autoIndent  = true;
  int  indent      = 2;      // spaces
  bool immediate   = true;   // Immediate pane visible
  int  layout      = 3;      // fabgl::SupportedLayouts (3 = US)
  int  caret       = 0;      // CaretNames (fabgl::uiCaretShape)

  void load() {
    colors      = fabgl::iclamp(preferences.getInt("theme", colors), 0, 2);
    accent      = fabgl::iclamp(preferences.getInt("accent", accent), 0, 3);
    loadFont();
    lineNumbers = preferences.getBool("linenum", lineNumbers);
    autoIndent  = preferences.getBool("autoind", autoIndent);
    indent      = preferences.getInt("indent", indent) == 4 ? 4 : 2;
    immediate   = preferences.getBool("immed", immediate);
    layout      = fabgl::iclamp(preferences.getInt("kbd", layout), 0, fabgl::SupportedLayouts::count() - 1);
    caret       = fabgl::iclamp(preferences.getInt("caret", caret), 0, 2);
  }

  void save() {
    preferences.putInt("theme", colors);
    preferences.putInt("accent", accent);
    char s[24];
    snprintf(s, sizeof(s), "%s %dx%d", EditorFonts[font].id, editorFont()->width, editorFont()->height);
    preferences.putString("edfont", s);
    preferences.putBool("linenum", lineNumbers);
    preferences.putBool("autoind", autoIndent);
    preferences.putInt("indent", indent);
    preferences.putBool("immed", immediate);
    preferences.putInt("kbd", layout);
    preferences.putInt("caret", caret);
  }

  // the name and the size are saved, so new fonts don't change the saved one
  void loadFont() {
    char s[24] = "", id[12] = "";
    int w = 0, h = 0;
    preferences.getString("edfont", s, sizeof(s));
    if (!s[0]) {
      // previous versions: "font" and "fsize" (small, medium, large)
      static char const * const old[3][3] = { { "sans 0x12",  "sans 0x14",  "sans 0x16"  },
                                              { "mono 6x13",  "mono 8x13",  "mono 9x15"  },
                                              { "vga 8x8",    "vga 8x14",   "vga 8x16"   } };
      snprintf(s, sizeof(s), "%s", old[fabgl::iclamp(preferences.getInt("font", 2), 0, 2)][fabgl::iclamp(preferences.getInt("fsize", 0), 0, 2)]);
    }
    if (sscanf(s, "%11s %dx%d", id, &w, &h) != 3)
      return;
    for (int f = 0; f < EditorFontsCount; ++f)
      if (strcmp(EditorFonts[f].id, id) == 0)
        for (int i = 0, n = EditorFonts[f].count(); i < n; ++i)
          if (EditorFonts[f].sizes[i]->width == w && EditorFonts[f].sizes[i]->height == h) {
            font = f;
            size = i;
          }
  }

  // resolution of the IDE, saved only when confirmed. Width 0 = the default one of the board
  static DisplayMode loadScreen() {
    char s[24] = "";
    preferences.getString("screen", s, sizeof(s));
    int w = 0, h = 0, c = 0;
    if (sscanf(s, "%dx%dx%d", &w, &h, &c) != 3)
      w = h = c = 0;
    return { (int16_t) w, (int16_t) h, (int16_t) c };
  }

  static void saveScreen(DisplayMode const & mode) {
    if (mode.width == 0) {
      preferences.remove("screen");
      return;
    }
    char s[24];
    snprintf(s, sizeof(s), "%dx%dx%d", mode.width, mode.height, mode.colors);
    preferences.putString("screen", s);
  }

  FontInfo const * editorFont() { return EditorFonts[font].sizes[size]; }

  void applyTheme() {
    theme.setVariant(ThemeVariants[colors]);
    theme.setAccent((fabgl::uiThemeAccent) accent);
  }

  void applyKeyboard() {
    if (auto kbd = PS2Controller.keyboard())
      kbd->setLayout(fabgl::SupportedLayouts::layouts()[layout]);
  }
} settings;



////////////////////////////////////////////////////////////////////////////////////
// the IDE


class IDEApp : public uiApp {

  static constexpr int HistorySize    = 16;
  static constexpr int ImmediateLines = 200;   // lines kept in the Immediate output
  static constexpr int TrialSeconds   = 15;    // time to confirm a new resolution
  static constexpr int MaxScreens     = 16;    // resolutions in the Options

  uiFrame *      m_frame;
  uiCodeEditor * m_editor;
  uiLabel *      m_immTitle;
  uiCodeEditor * m_immOut;
  uiLabel *      m_immPrompt;
  uiTextEdit *   m_immIn;
  uiSplitter *   m_immSplitter;     // drag to resize the Immediate pane
  uiMenuBar *    m_menuBar;
  int            m_immOutH;         // height of the Immediate output in pixels (0 = default)
  int            m_immOutStartH;    // m_immOutH when the drag began
  uiLabel *      m_status;
  uiLabel *      m_message;
  char           m_fileName[160];
  char           m_findText[64];
  bool           m_programDirty;               // the editor text changed after the last compile
  char           m_history[HistorySize][128];  // Immediate lines
  int            m_historyCount;
  int            m_historyPos;
  char *         m_output;                     // text written while running in the Immediate pane, not shown yet
  int            m_outputLength;
  int64_t        m_lastFlush;                  // time m_output was last shown

  static constexpr int OutputSize = 2048;

  // resolution. To change it the application is closed and started again on the new display: applyScreen()
  DisplayMode    m_screen     = { 0, 0, 0 };   // current one, width 0 = default
  DisplayMode    m_prevScreen = { 0, 0, 0 };   // before the trial
  DisplayMode    m_nextScreen = { 0, 0, 0 };   // to set when the application has been closed
  bool           m_trial       = false;        // the new resolution must be confirmed
  char const *   m_screenError = nullptr;      // message to show at start
  uiTimerHandle  m_startTimer  = nullptr;

  // what is kept through a change of the resolution (m_fileName, m_history and m_findText too)
  struct {
    bool   valid = false;
    char * text  = nullptr;
    char * output = nullptr;   // Immediate pane
    bool   modified = false;
    int    line = 0, column = 0;
  } m_session;

  void init() {
    theme.apply(this);
    m_programDirty = true;
    if (!m_session.valid) {
      m_findText[0]  = 0;
      m_historyCount = 0;
      m_historyPos   = 0;
    }
    m_output       = nullptr;
    m_outputLength = 0;
    m_lastFlush    = 0;

    Size ss = rootWindow()->size();

    m_frame = new uiFrame(rootWindow(), "FabBASIC", Point(0, 0), ss);
    m_frame->frameProps().resizeable        = false;
    m_frame->frameProps().moveable          = false;
    m_frame->frameProps().hasCloseButton    = false;
    m_frame->frameProps().hasMaximizeButton = false;
    m_frame->frameProps().hasMinimizeButton = false;
    m_frame->onKeyDown = [&](uiKeyEventInfo const & key) {
      if (!m_menuBar->processKey(key))   // ALT + letter, F10
        onKey(key);
    };

    Point cp = m_frame->clientPos();
    Size  cs = m_frame->clientSize();

    // menu bar
    createMenuBar(cp, cs.width);

    // editor
    m_editor = new uiCodeEditor(m_frame, nullptr, Point(cp.X, cp.Y + MenuBarHeight + 1), Size(cs.width, 100));
    m_editor->onHighlight  = [&](char const * line, int length, uint8_t * classes) { runtime.basic().highlight(line, length, classes); };
    m_editor->onCursorMove = [&]() { updateStatus(); };
    m_editor->onChange     = [&]() { m_programDirty = true; updateTitle(); };

    // Immediate pane: output (read only editor) and input line
    m_immOutH   = imax(0, preferences.getInt("immh", 0));
    m_immSplitter = new uiSplitter(m_frame, fabgl::uiOrientation::Horizontal, Point(cp.X, 0), Size(cs.width, 6));
    m_immSplitter->onMoveBegin = [&]() {
      m_immOutStartH = m_immOut->size().height;
      int minH, maxH;
      immOutLimits(&minH, &maxH);
      m_immSplitter->setLimits(m_immOutStartH - maxH, m_immOutStartH - minH);
    };
    m_immSplitter->onMove      = [&](int delta) { m_immOutH = imax(1, m_immOutStartH - delta); layout(); };  // > 0 = set by the user
    m_immSplitter->onMoveEnd   = [&]() { preferences.putInt("immh", m_immOutH); };
    m_immTitle  = new uiLabel(m_frame, "Immediate", Point(cp.X + 4, 0), Size(cs.width - 8, 16), true, fabgl::uiThemeStyle::LabelDim);
    m_immOut    = new uiCodeEditor(m_frame, nullptr, Point(cp.X, 0), Size(cs.width, 40));
    m_immOut->codeEditorProps().readOnly        = true;
    m_immOut->codeEditorProps().showLineNumbers = false;
    m_immOut->codeEditorProps().showHScrollBar  = false;
    m_immOut->windowProps().focusable           = false;
    m_immPrompt = new uiLabel(m_frame, ">", Point(cp.X + 4, 0), Size(10, 18), true, fabgl::uiThemeStyle::LabelTitle);
    m_immIn     = new uiTextEdit(m_frame, "", Point(cp.X + 16, 0), Size(cs.width - 16, 20));

    // status bar
    m_status  = new uiLabel(m_frame, "", Point(cp.X + 4, 0), Size(160, 14), true, fabgl::uiThemeStyle::LabelDim);
    m_message = new uiLabel(m_frame, "", Point(cp.X + 168, 0), Size(cs.width - 172, 14), true, fabgl::uiThemeStyle::LabelDim);

    applySettings();

    // last saved or opened file, otherwise the first example (Hello World)
    char last[160] = "";
    preferences.getString("file", last, sizeof(last));
    if (m_session.valid)
      restoreSession();
    else if (!last[0] || !loadFile(last))
      loadDefaultProgram();
    setMessage("F5 run, F1 help, F4 examples, F9 options", false);

    // the frame gets a copy of the keys typed in the editor (shortcuts) only when it is the active window
    setActiveWindow(m_frame);
    setFocusedWindow(m_editor);

    // dialogs only after init()
    if (m_trial || m_screenError) {
      onTimer = [&](uiTimerHandle timer) {
        if (timer == m_startTimer) {
          killTimer(m_startTimer);
          m_startTimer = nullptr;
          if (m_screenError) {
            auto text = m_screenError;
            m_screenError = nullptr;
            messageBox("Screen resolution", text, "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
            setFocusedWindow(m_editor);
          } else
            confirmScreen();
        }
      };
      m_startTimer = setTimer(this, 100);
    }
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // resolution of the IDE

  // Resolutions for the IDE, the first one is the default (width 0). For each size the theme uses 16 colors, else 4,
  // else 2
  int collectScreens(DisplayMode * screens) {
    screens[0] = { 0, 0, 0 };
    int count = 1;
    int const baseW = screenModes.startWidth(), baseH = screenModes.startHeight();
    int lastW = 0, lastH = 0;
    for (int i = 0, n = screenModes.count(); i < n && count < MaxScreens; ++i) {
      auto mode = screenModes.get(i);   // from the most colors
      if (mode.width < 400 || mode.height < 300 || mode.colors == 8 || (mode.width == lastW && mode.height == lastH) ||
          (mode.width == baseW && mode.height == baseH))
        continue;
      lastW = mode.width;
      lastH = mode.height;
      screens[count++] = mode;
    }
    return count;
  }

  static void screenName(DisplayMode const & mode, char * text, int size) {
    if (mode.width == 0)
      snprintf(text, size, "Default (%dx%d)", screenModes.startWidth(), screenModes.startHeight());
    else
      snprintf(text, size, "%dx%d, %d colors", mode.width, mode.height, mode.colors);
  }

  // closes the application, applyScreen() changes the resolution and app_main() starts it again
  bool changeScreen(DisplayMode mode, bool trial) {
    if (!saveSession()) {
      messageBox("FabBASIC", "Not enough memory", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
      return false;
    }
    m_prevScreen = m_screen;
    m_nextScreen = mode;
    m_trial      = trial;
    quit(0);
    return true;
  }

  // CTRL+F9: also without seeing the screen (another monitor)
  void resetScreen() {
    if (m_screen.width) {
      settings.saveScreen({ 0, 0, 0 });
      changeScreen({ 0, 0, 0 }, false);
    }
  }

  // The new resolution is kept only when confirmed: if the monitor doesn't show it the default one comes back
  void confirmScreen() {
    m_trial = false;
    int const w = 300, h = 160;
    auto frame = new uiFrame(rootWindow(), "Screen resolution", UIWINDOW_PARENTCENTER, Size(w, h), false, fabgl::uiThemeStyle::Dialog);
    frame->frameProps().resizeable        = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    frame->frameProps().hasCloseButton    = false;
    Point cp = frame->clientPos();
    Size  cs = frame->clientSize();
    char name[40];
    screenName(m_screen, name, sizeof(name));
    new uiStaticLabel(frame, name, Point(cp.X + 12, cp.Y + 8), true, fabgl::uiThemeStyle::LabelTitle);
    new uiStaticLabel(frame, "Keep this resolution?", Point(cp.X + 12, cp.Y + 34));
    auto label = new uiLabel(frame, "", Point(cp.X + 12, cp.Y + 56), Size(cs.width - 24, 18));

    constexpr int BW = 80, BH = 24;
    int panelH = BH + 12;
    auto panel = new uiPanel(frame, Point(cp.X, cp.Y + cs.height - panelH), Size(cs.width, panelH), true, fabgl::uiThemeStyle::DialogFooter);
    auto okButton = new uiButton(panel, "OK", Point(cs.width - 2 * BW - 16, 6), Size(BW, BH), uiButtonKind::Button, true, fabgl::uiThemeStyle::ButtonAccent);
    okButton->onClick = [&]() { frame->exitModal(1); };
    auto cancelButton = new uiButton(panel, "Cancel", Point(cs.width - BW - 8, 6), Size(BW, BH));
    cancelButton->onClick = [&]() { frame->exitModal(2); };
    frame->onKeyUp = [&](uiKeyEventInfo const & key) {
      if (key.VK == fabgl::VK_ESCAPE)
        frame->exitModal(2);
    };
    frame->onShow = [&]() { setFocusedWindow(okButton); };

    int64_t const end = esp_timer_get_time() + TrialSeconds * 1000000LL;
    int shown = -1;
    auto update = [&]() {
      int const left = imax(0, (int) ((end - esp_timer_get_time() + 999999) / 1000000));
      if (left != shown) {
        shown = left;
        label->setTextFmt("Back to the default one in %d second%s", left, left == 1 ? "" : "s");
        label->update();
      }
      return left;
    };
    update();
    bool expired = false;
    frame->onTimer = [&](uiTimerHandle) {
      if (update() == 0 && !expired) {
        expired = true;
        frame->exitModal(3);
      }
    };
    auto timer = setTimer(frame, 200);
    int r = showModalWindow(frame);
    killTimer(timer);
    destroyWindow(frame);
    setFocusedWindow(m_editor);

    if (r == 1) {
      settings.saveScreen(m_screen);
      setMessage("Resolution saved (CTRL+F9 goes back to the default one)", false);
    } else if (r == 2)
      changeScreen(m_prevScreen, false);
    else {
      settings.saveScreen({ 0, 0, 0 });
      changeScreen({ 0, 0, 0 }, false);
    }
  }

  bool saveSession() {
    char * text = m_editor->getText();
    if (!text)
      return false;
    m_session.text     = text;
    m_session.output   = m_immOut->getText();
    m_session.modified = m_editor->modified();
    m_session.line     = m_editor->cursorLine();
    m_session.column   = m_editor->cursorColumn();
    m_session.valid    = true;
    return true;
  }

  void restoreSession() {
    m_editor->setText(m_session.text);
    m_editor->setModified(m_session.modified);
    m_editor->setCursor(m_session.line, m_session.column);
    if (m_session.output)
      m_immOut->appendText(m_session.output, ImmediateLines);
    free(m_session.text);
    free(m_session.output);
    m_session.text = m_session.output = nullptr;
    m_session.valid = false;
    updateTitle();
    updateStatus();
  }

public:

  // sets the resolution asked by changeScreen(), or at the start the saved one. The application must not be running
  void applyScreen() {
    m_screen = m_nextScreen;
    if (m_screen.width == 0)
      screenModes.restore();
    else if (!screenModes.set(m_screen.width, m_screen.height, m_screen.colors)) {
      m_screen      = { 0, 0, 0 };
      m_trial       = false;
      m_screenError = "Not enough memory for this resolution";
    }
    theme.setupPalette(&screenModes);
  }

  void setStartScreen(DisplayMode const & mode) { m_nextScreen = mode; }

private:

  ////////////////////////////////////////////////////////////////////////////////////
  // menu bar

  static constexpr int MenuBarHeight = 22;

  enum Command {
    CmdNew, CmdOpen, CmdSave, CmdSaveAs, CmdExamples,
    CmdUndo, CmdRedo, CmdCut, CmdCopy, CmdPaste, CmdSelectAll, CmdFind, CmdFindNext, CmdGoto,
    CmdImmediate, CmdLineNumbers, CmdSwitchPane,
    CmdRun,
    CmdOptions,
    CmdHelp, CmdAbout,
  };

  enum { MenuFile, MenuEdit, MenuView, MenuRun, MenuTools, MenuHelp };

  void createMenuBar(Point const & pos, int width) {
    m_menuBar = new uiMenuBar(m_frame, pos, Size(width, MenuBarHeight));

    m_menuBar->addMenu("&File");
    m_menuBar->addItem(MenuFile, CmdNew,      "&New",           "Ctrl+N");
    m_menuBar->addItem(MenuFile, CmdOpen,     "&Open...",       "Ctrl+O");
    m_menuBar->addItem(MenuFile, CmdSave,     "&Save",          "Ctrl+S");
    m_menuBar->addItem(MenuFile, CmdSaveAs,   "Save &As...",    "F2");
    m_menuBar->addSeparator(MenuFile);
    m_menuBar->addItem(MenuFile, CmdExamples, "&Examples...",   "F4");

    m_menuBar->addMenu("&Edit");
    m_menuBar->addItem(MenuEdit, CmdUndo,      "&Undo",          "Ctrl+Z");
    m_menuBar->addItem(MenuEdit, CmdRedo,      "&Redo",          "Ctrl+Y");
    m_menuBar->addSeparator(MenuEdit);
    m_menuBar->addItem(MenuEdit, CmdCut,       "Cu&t",           "Ctrl+X");
    m_menuBar->addItem(MenuEdit, CmdCopy,      "&Copy",          "Ctrl+C");
    m_menuBar->addItem(MenuEdit, CmdPaste,     "&Paste",         "Ctrl+V");
    m_menuBar->addItem(MenuEdit, CmdSelectAll, "Select &All",    "Ctrl+A");
    m_menuBar->addSeparator(MenuEdit);
    m_menuBar->addItem(MenuEdit, CmdFind,      "&Find...",       "Ctrl+F");
    m_menuBar->addItem(MenuEdit, CmdFindNext,  "Find &Next",     "F3");
    m_menuBar->addItem(MenuEdit, CmdGoto,      "&Go to Line...", "Ctrl+G");

    m_menuBar->addMenu("&View");
    m_menuBar->addItem(MenuView, CmdImmediate,   "&Immediate Pane");
    m_menuBar->addItem(MenuView, CmdLineNumbers, "&Line Numbers");
    m_menuBar->addSeparator(MenuView);
    m_menuBar->addItem(MenuView, CmdSwitchPane,  "&Switch Pane", "F6");

    m_menuBar->addMenu("&Run");
    m_menuBar->addItem(MenuRun, CmdRun, "&Run Program", "F5");

    m_menuBar->addMenu("&Tools");
    m_menuBar->addItem(MenuTools, CmdOptions, "&Options...", "F9");

    m_menuBar->addMenu("&Help");
    m_menuBar->addItem(MenuHelp, CmdHelp,  "&Contents", "F1");
    m_menuBar->addSeparator(MenuHelp);
    m_menuBar->addItem(MenuHelp, CmdAbout, "&About FabBASIC");

    m_menuBar->onOpen = [&](int menu) {
      bool canEdit = !m_editor->codeEditorProps().readOnly;
      m_menuBar->setItemEnabled(CmdUndo,       m_editor->canUndo());
      m_menuBar->setItemEnabled(CmdRedo,       m_editor->canRedo());
      m_menuBar->setItemEnabled(CmdCut,        canEdit && m_editor->hasSelection());
      m_menuBar->setItemEnabled(CmdCopy,       m_editor->hasSelection());
      m_menuBar->setItemEnabled(CmdFindNext,   m_findText[0] != 0);
      m_menuBar->setItemEnabled(CmdSwitchPane, settings.immediate);
      m_menuBar->setItemChecked(CmdImmediate,   settings.immediate);
      m_menuBar->setItemChecked(CmdLineNumbers, settings.lineNumbers);
    };
    m_menuBar->onSelect = [&](int id) { command(id); };
  }

  void command(int id) {
    switch (id) {
      case CmdNew:         newFile();                     break;
      case CmdOpen:        openFile();                    break;
      case CmdSave:        saveFile(false);               break;
      case CmdSaveAs:      saveFile(true);                break;
      case CmdExamples:    showExamples();                break;
      case CmdUndo:        m_editor->undo();              break;
      case CmdRedo:        m_editor->redo();              break;
      case CmdCut:         m_editor->cut();               break;
      case CmdCopy:        m_editor->copy();              break;
      case CmdPaste:       m_editor->paste();             break;
      case CmdSelectAll:   m_editor->selectAll();         break;
      case CmdFind:        find(true);                    break;
      case CmdFindNext:    find(false);                   break;
      case CmdGoto:        gotoLine();                    break;
      case CmdSwitchPane:  switchPane();                  break;
      case CmdRun:         runProgram();                  break;
      case CmdOptions:     showOptions();                 break;
      case CmdHelp:        showHelp();                    break;
      case CmdAbout:       showAbout();                   break;
      case CmdImmediate:
      case CmdLineNumbers:
        if (id == CmdImmediate)
          settings.immediate = !settings.immediate;
        else
          settings.lineNumbers = !settings.lineNumbers;
        settings.save();
        applySettings();
        break;
    }
  }

  void showAbout() {
    auto prevFocus = focusedWindow();
    messageBox("About FabBASIC", "FabBASIC, structured BASIC of FabGL2 by Fabrizio Di Vittorio", "OK", nullptr, nullptr, uiMessageBoxIcon::Info);
    restoreFocus(prevFocus);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // layout and settings

  // allowed heights of the Immediate output: at least one line, the editor keeps at least 4 lines
  void immOutLimits(int * minH, int * maxH) {
    Point cp = m_frame->clientPos();
    Size  cs = m_frame->clientSize();
    auto font = settings.editorFont();
    int inH   = imax(20, font->height + 6);
    int bottom = cp.Y + cs.height - 18;   // status bar
    *minH = font->height + 4;
    *maxH = imax(*minH, bottom - 2 - inH - 1 - 17 - 6 - (cp.Y + MenuBarHeight + 1) - (font->height * 4 + 24));
  }

  void layout() {
    Point cp = m_frame->clientPos();
    Size  cs = m_frame->clientSize();
    auto font   = settings.editorFont();
    int statusH = 18;
    int bottom  = cp.Y + cs.height - statusH;
    reshapeWindow(m_status,  Rect(cp.X + 4, bottom + 2, cp.X + 4 + 159, bottom + statusH - 2));
    reshapeWindow(m_message, Rect(cp.X + 168, bottom + 2, cp.X + cs.width - 5, bottom + statusH - 2));
    int editorBottom = bottom - 2;
    if (settings.immediate) {
      int inH  = imax(20, font->height + 6);
      int outH = font->height * (cs.height > 400 ? 5 : 3) + 4;
      if (m_immOutH > 0) {
        // set by the splitter
        int minH, maxH;
        immOutLimits(&minH, &maxH);
        outH = fabgl::iclamp(m_immOutH, minH, maxH);
      }
      int y    = bottom - 2 - inH;
      reshapeWindow(m_immIn,     Rect(cp.X + 18, y, cp.X + cs.width - 1, y + inH - 1));
      reshapeWindow(m_immPrompt, Rect(cp.X + 4, y + (inH - 18) / 2, cp.X + 15, y + (inH - 18) / 2 + 17));
      y -= outH + 1;
      reshapeWindow(m_immOut,    Rect(cp.X, y, cp.X + cs.width - 1, y + outH - 1));
      y -= 17;
      reshapeWindow(m_immTitle,  Rect(cp.X + 4, y, cp.X + cs.width - 5, y + 15));
      y -= 6;
      reshapeWindow(m_immSplitter, Rect(cp.X, y, cp.X + cs.width - 1, y + 5));
      editorBottom = y - 1;
    }
    for (uiWindow * w : { (uiWindow *) m_immSplitter, (uiWindow *) m_immTitle, (uiWindow *) m_immOut, (uiWindow *) m_immPrompt, (uiWindow *) m_immIn })
      showWindow(w, settings.immediate);
    reshapeWindow(m_editor, Rect(cp.X, cp.Y + MenuBarHeight + 1, cp.X + cs.width - 1, editorBottom));
  }

  void applySettings() {
    for (auto e : { m_editor, m_immOut }) {
      e->codeEditorStyle().textFont = settings.editorFont();
      e->styleChanged();
    }
    m_editor->codeEditorProps().showLineNumbers = settings.lineNumbers;
    m_editor->codeEditorProps().autoIndent      = settings.autoIndent;
    m_editor->codeEditorProps().indentSize      = settings.indent;
    m_editor->codeEditorProps().caretShape      = (fabgl::uiCaretShape) settings.caret;
    m_immIn->textEditProps().caretShape         = (fabgl::uiCaretShape) settings.caret;
    m_editor->styleChanged();
    m_immIn->textEditStyle().textFont = settings.editorFont();
    layout();
    if (!settings.immediate && focusedWindow() == m_immIn)
      setFocusedWindow(m_editor);
    rootWindow()->repaint();
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // status

  void updateTitle() {
    char const * name = strrchr(m_fileName, '/');
    name = name ? name + 1 : m_fileName;
    m_frame->setTitleFmt("FabBASIC - %s%s", name, m_editor->modified() ? " *" : "");
  }

  void updateStatus() {
    m_status->setTextFmt("Ln %d, Col %d / %d", m_editor->cursorLine() + 1, m_editor->cursorColumn() + 1, m_editor->lineCount());
    m_status->update();
  }

  void setMessage(char const * text, bool error) {
    m_message->labelStyle().textColor = theme.ink(error ? fabgl::uiThemeInk::Red : fabgl::uiThemeInk::TextDim);
    m_message->setText(text);
    m_message->update();
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // keys

  void onKey(uiKeyEventInfo const & key) {
    if (focusedWindow() == m_immIn)
      immediateKey(key);
    int letter = (key.VK >= fabgl::VK_a && key.VK <= fabgl::VK_z) ? 'a' + key.VK - fabgl::VK_a : ((key.VK >= fabgl::VK_A && key.VK <= fabgl::VK_Z) ? 'a' + key.VK - fabgl::VK_A : 0);
    if (key.CTRL && key.VK == fabgl::VK_F9) {
      resetScreen();
      return;
    }
    if (key.CTRL) {
      switch (letter) {
        case 'r': runProgram();   return;
        case 's': saveFile(false); return;
        case 'o': openFile();     return;
        case 'n': newFile();      return;
        case 'f': find(true);     return;
        case 'g': gotoLine();     return;
        default: break;
      }
    }
    switch (key.VK) {
      case fabgl::VK_F1: showHelp();       break;
      case fabgl::VK_F2: saveFile(true);   break;
      case fabgl::VK_F3: find(false);      break;
      case fabgl::VK_F4: showExamples();   break;
      case fabgl::VK_F5: runProgram();     break;
      case fabgl::VK_F6: switchPane();     break;
      case fabgl::VK_F9: showOptions();    break;
      default: break;
    }
  }

  // F6: editor <-> Immediate pane
  void switchPane() {
    if (settings.immediate)
      setFocusedWindow(focusedWindow() == m_immIn ? (uiWindow *) m_editor : (uiWindow *) m_immIn);
  }

  // focus back after a dialog
  void restoreFocus(uiWindow * prev) {
    setFocusedWindow(prev == m_immIn && settings.immediate ? (uiWindow *) m_immIn : (uiWindow *) m_editor);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // files

  // false = cancel
  bool confirmDiscard() {
    if (!m_editor->modified())
      return true;
    auto r = messageBox("FabBASIC", "The program has been changed. Save it?", "Yes", "No", "Cancel", uiMessageBoxIcon::Question);
    if (r == uiMessageBoxResult::Button1)
      return saveFile(false);
    return r == uiMessageBoxResult::Button2;
  }
  // only programs with the .bas extension (case insensitive) are listed and loaded
  bool loadFile(char const * path) {
    if (!FileBrowser::hasExtension(path, ProgramExtension))
      return false;
    FILE * f = fopen(path, "rb");
    if (!f)
      return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * text = (char *) malloc(size + 1);
    if (!text) {
      fclose(f);
      messageBox("FabBASIC", "Not enough memory", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
      return false;
    }
    size = fread(text, 1, size, f);
    text[size] = 0;
    fclose(f);
    m_editor->setText(text);
    free(text);
    strlcpy(m_fileName, path, sizeof(m_fileName));
    preferences.putString("file", m_fileName);
    updateTitle();
    return true;
  }

  // the first example (Hello World)
  void loadDefaultProgram() {
    strcpy(m_fileName, DEFAULT_FILE);
    m_editor->setText(Examples[0].source);
    updateTitle();
  }

  bool writeFile(char const * path) {
    char * text = m_editor->getText();
    FILE * f = fopen(path, "wb");
    bool ok = text && f && fwrite(text, 1, strlen(text), f) == strlen(text);
    if (f) {
      if (fputc('\n', f) == EOF)
        ok = false;
      if (fclose(f) != 0)
        ok = false;
    }
    free(text);
    if (!ok) {
      messageBox("FabBASIC", "Unable to save the file (is the SD card inserted?)", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
      return false;
    }
    strlcpy(m_fileName, path, sizeof(m_fileName));
    preferences.putString("file", m_fileName);
    m_editor->setModified(false);
    updateTitle();
    setMessage("Saved", false);
    return true;
  }

  // splits m_fileName in folder and name
  void splitPath(char * dir, int dirSize, char * name, int nameSize) {
    char const * p = strrchr(m_fileName, '/');
    if (p && p != m_fileName) {
      int n = imin(dirSize - 1, (int) (p - m_fileName));
      memcpy(dir, m_fileName, n);
      dir[n] = 0;
      strlcpy(name, p + 1, nameSize);
    } else {
      strlcpy(dir, SDCARD_MOUNT_PATH, dirSize);
      strlcpy(name, p ? p + 1 : m_fileName, nameSize);
    }
  }

  // asks the name when "ask" is true or the program has never been saved
  bool saveFile(bool ask) {
    if (!ask && strcmp(m_fileName, DEFAULT_FILE) != 0)
      return writeFile(m_fileName);
    char dir[128], name[64];
    splitPath(dir, sizeof(dir), name, sizeof(name));
    Size ss = rootWindow()->size();
    if (fileDialog("Save program", dir, sizeof(dir), name, sizeof(name), "Save", "Cancel", imin(300, ss.width - 20), imin(300, ss.height - 40), ProgramExtension) != uiMessageBoxResult::ButtonOK || !name[0])
      return false;
    if (!FileBrowser::hasExtension(name, ProgramExtension))
      strlcat(name, ".bas", sizeof(name));
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return writeFile(path);
  }

  void openFile() {
    if (!confirmDiscard())
      return;
    char dir[128], name[64];
    splitPath(dir, sizeof(dir), name, sizeof(name));
    Size ss = rootWindow()->size();
    if (fileDialog("Open program", dir, sizeof(dir), name, sizeof(name), "Open", "Cancel", imin(300, ss.width - 20), imin(300, ss.height - 40), ProgramExtension) != uiMessageBoxResult::ButtonOK || !name[0])
      return;
    if (!strchr(name, '.'))
      strlcat(name, ".bas", sizeof(name));
    else if (!FileBrowser::hasExtension(name, ProgramExtension)) {
      messageBox("FabBASIC", "Only programs with the .BAS extension can be opened", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
      return;
    }
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    if (!loadFile(path))
      messageBox("FabBASIC", "Unable to open the file", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
    else
      setMessage("", false);
  }

  void newFile() {
    if (!confirmDiscard())
      return;
    m_editor->setText("");
    strcpy(m_fileName, DEFAULT_FILE);
    updateTitle();
    setMessage("New program", false);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // find, go to

  void find(bool ask) {
    if (ask || !m_findText[0]) {
      if (inputBox("Find", "Text to find", m_findText, sizeof(m_findText), "Find", "Cancel") != uiMessageBoxResult::ButtonOK || !m_findText[0])
        return;
    }
    if (m_editor->find(m_findText))
      setMessage("F3 finds the next one", false);
    else
      setMessage("Text not found", true);
  }

  void gotoLine() {
    char buf[12] = "";
    if (inputBox("Go to line", "Line number", buf, sizeof(buf), "Go", "Cancel") == uiMessageBoxResult::ButtonOK && buf[0])
      m_editor->gotoLine(atoi(buf) - 1);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // examples

  void showExamples() {
    Size ss = rootWindow()->size();
    int w = imin(420, ss.width - 16);
    int h = imin(330, ss.height - 16);
    auto frame = new uiFrame(rootWindow(), "Examples", UIWINDOW_PARENTCENTER, Size(w, h), false);
    frame->frameProps().resizeable        = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    Point cp = frame->clientPos();
    Size  cs = frame->clientSize();
    constexpr int BW = 70, BH = 22;
    int panelH = BH + 12;
    int descH  = 32;
    int listH  = cs.height - panelH - descH - 12;
    auto list = new uiListBox(frame, Point(cp.X + 6, cp.Y + 6), Size(cs.width - 12, listH));
    for (int i = 0; i < ExamplesCount; ++i)
      list->items().append(Examples[i].title);
    list->selectItem(0);
    auto desc = new uiLabel(frame, Examples[0].description, Point(cp.X + 6, cp.Y + 10 + listH), Size(cs.width - 12, descH));
    list->onChange = [&]() {
      int s = list->firstSelectedItem();
      if (s >= 0) {
        desc->setText(Examples[s].description);
        desc->update();
      }
    };
    list->onDblClick = [&]() { frame->exitModal(1); };
    auto panel = new uiPanel(frame, Point(cp.X, cp.Y + cs.height - panelH), Size(cs.width, panelH));
    auto openButton = new uiButton(panel, "Open", Point(cs.width - 2 * BW - 16, 6), Size(BW, BH));
    openButton->onClick = [&]() { frame->exitModal(1); };
    auto cancelButton = new uiButton(panel, "Cancel", Point(cs.width - BW - 8, 6), Size(BW, BH));
    cancelButton->onClick = [&]() { frame->exitModal(0); };
    frame->onKeyUp = [&](uiKeyEventInfo const & key) {
      if (key.VK == fabgl::VK_RETURN || key.VK == fabgl::VK_KP_ENTER)
        frame->exitModal(1);
      else if (key.VK == fabgl::VK_ESCAPE)
        frame->exitModal(0);
    };
    frame->onShow = [&]() { setFocusedWindow(list); };
    int r = showModalWindow(frame);
    int sel = list->firstSelectedItem();
    destroyWindow(frame);
    if (r == 1 && sel >= 0 && confirmDiscard()) {
      m_editor->setText(Examples[sel].source);
      snprintf(m_fileName, sizeof(m_fileName), "%s/%s", SDCARD_MOUNT_PATH, Examples[sel].fileName);
      updateTitle();
      setMessage("Example loaded: F5 runs it", false);
    }
    setFocusedWindow(m_editor);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // help: topics on the left, text on the right

  struct HelpTopic {
    char         title[32];
    char const * text;
    int          length;
  };

  static int helpTopics(HelpTopic * topics, int maxTopics) {
    // a topic starts with a line "' ---- Title ----": the text before the first one is the introduction
    int count = 0;
    char const * p = HelpText;
    topics[0] = { "Introduction", p, 0 };
    while (*p) {
      char const * eol = strchr(p, '\n');
      if (!eol)
        eol = p + strlen(p);
      if (strncmp(p, "' ---- ", 7) == 0 && count + 1 < maxTopics) {
        topics[count].length = (int) (p - topics[count].text);
        ++count;
        char const * t = p + 7;
        char const * e = strstr(t, " -");
        int n = imin((int) sizeof(topics[count].title) - 1, (int) ((e && e < eol ? e : eol) - t));
        memcpy(topics[count].title, t, n);
        topics[count].title[n] = 0;
        topics[count].text = *eol ? eol + 1 : eol;
      }
      p = *eol ? eol + 1 : eol;
    }
    topics[count].length = (int) (p - topics[count].text);
    return count + 1;
  }

  static constexpr int HelpColumns = 74;   // longest line of the help (after the indentation of the code)

  void showHelp() {
    auto prevFocus = focusedWindow();
    static HelpTopic topics[40];
    int count = helpTopics(topics, 40);

    Size ss = rootWindow()->size();
    auto frame = new uiFrame(rootWindow(), "FabBASIC Help", Point(4, 4), Size(ss.width - 8, ss.height - 8), false, fabgl::uiThemeStyle::Dialog);
    frame->frameProps().resizeable        = false;
    frame->frameProps().moveable          = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    Point cp = frame->clientPos();
    Size  cs = frame->clientSize();
    int listW = imin(150, cs.width / 3);
    auto list = new uiListBox(frame, Point(cp.X + 6, cp.Y + 6), Size(listW, cs.height - 12));
    for (int i = 0; i < count; ++i)
      list->items().append(topics[i].title);
    constexpr int TitleH = 24;
    auto title = new uiLabel(frame, topics[0].title, Point(cp.X + listW + 14, cp.Y + 6), Size(cs.width - listW - 20, TitleH), true, fabgl::uiThemeStyle::LabelTitle);
    title->labelStyle().textFont = &fabgl::FONT_std_17;
    auto text = new uiCodeEditor(frame, nullptr, Point(cp.X + listW + 12, cp.Y + 8 + TitleH), Size(cs.width - listW - 18, cs.height - 14 - TitleH));
    // fixed width font: the descriptions after the syntax are aligned in a column
    text->codeEditorStyle().textFont = &fabgl::FONT_6x13;
    text->codeEditorProps().readOnly        = true;
    text->codeEditorProps().showLineNumbers = false;
    text->codeEditorProps().showHScrollBar  = text->clientSize().width < HelpColumns * 6;
    text->onHighlight = [&](char const * line, int length, uint8_t * classes) {
      if (length > 0 && line[0] == ' ')
        runtime.basic().highlight(line, length, classes);
      else
        memset(classes, 0, length);
    };
    // comment lines ("' text") become plain text, the code lines are indented and highlighted
    auto showTopic = [&](int i) {
      char * t = (char *) malloc(topics[i].length * 5 + 1);   // up to 4 spaces added per line
      if (!t)
        return;
      char const * src = topics[i].text;
      char const * end = src + topics[i].length;
      char * d = t;
      while (src < end) {
        char const * eol = (char const *) memchr(src, '\n', end - src);
        if (!eol)
          eol = end;
        if (*src == '\'') {
          for (++src; src < eol && *src == ' '; ++src)
            ;
        } else if (src < eol) {
          memcpy(d, "    ", 4);
          d += 4;
        }
        memcpy(d, src, eol - src);
        d += eol - src;
        *d++ = '\n';
        src = eol + 1;
      }
      // no empty lines at the end
      while (d > t && (d[-1] == '\n' || d[-1] == ' '))
        --d;
      *d = 0;
      text->setText(t);
      free(t);
    };
    list->selectItem(0);
    showTopic(0);
    list->onChange = [&]() {
      int s = list->firstSelectedItem();
      if (s >= 0) {
        title->setText(topics[s].title);
        title->update();
        showTopic(s);
      }
    };
    // on key down: the release of the F1 that opened the window must not close it
    frame->onKeyDown = [&](uiKeyEventInfo const & key) {
      if (key.VK == fabgl::VK_ESCAPE || key.VK == fabgl::VK_F1)
        frame->exitModal(0);
    };
    frame->onShow = [&]() { setFocusedWindow(list); };
    showModalWindow(frame);
    destroyWindow(frame);
    restoreFocus(prevFocus);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // options

  // fills the list of the sizes: height in points and, for the fixed width fonts, the size of a character
  static void fillSizes(uiComboBox * combo, EditorFont const & font, int selected) {
    combo->items().clear();
    for (int i = 0, n = font.count(); i < n; ++i) {
      auto f = font.sizes[i];
      if (f->width)
        combo->items().appendFmt("%d pt (%dx%d)", f->height, f->width, f->height);
      else
        combo->items().appendFmt("%d pt", f->height);
    }
    combo->setListHeight(imin(font.count(), 6) * 20 + 4);
    combo->selectItem(selected);
  }

  void showOptions() {
    auto prevFocus = focusedWindow();
    Size ss = rootWindow()->size();
    bool small = ss.height < 400;
    constexpr int RH = 24;   // row height
    int titleH = small ? 20 : 22;
    int w = imin(460, ss.width - 16);
    int previewH = small ? 0 : 32;   // sample of the editor font
    int h = imin(3 * titleH + 6 * RH + previewH + 24 + 36 + 28, ss.height - 12);   // sections, rows, gaps, buttons, frame
    auto frame = new uiFrame(rootWindow(), "Options", UIWINDOW_PARENTCENTER, Size(w, h), false, fabgl::uiThemeStyle::Dialog);
    frame->frameProps().resizeable        = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    Point cp = frame->clientPos();
    Size  cs = frame->clientSize();
    int x0 = cp.X + 10, y = cp.Y + 6;
    int labelW = 70;
    int half   = (cs.width - 20) / 2;
    int comboW = half - labelW - 8;

    auto title = [&](char const * text) {
      new uiStaticLabel(frame, text, Point(x0, y), true, fabgl::uiThemeStyle::LabelTitle);
      y += titleH;
    };
    auto combo = [&](int x, char const * label, char const * const * items, int count, int selected, int width) {
      new uiStaticLabel(frame, label, Point(x, y + 4));
      auto c = new uiComboBox(frame, Point(x + labelW, y), Size(width, RH - 4), imin(count, 6) * 20 + 4);
      for (int i = 0; i < count; ++i)
        c->items().append(items[i]);
      c->selectItem(selected);
      return c;
    };
    auto check = [&](int x, char const * label, bool checked) {
      auto c = new uiCheckBox(frame, Point(x, y + 3), Size(16, 16));
      c->setChecked(checked);
      new uiStaticLabel(frame, label, Point(x + 22, y + 4));
      return c;
    };

    title("Appearance");
    auto themeCombo  = combo(x0, "Theme", ThemeNames, 3, settings.colors, comboW);
    auto accentCombo = combo(x0 + half, "Accent", AccentNames, 4, settings.accent, comboW);
    y += RH;
    DisplayMode screens[MaxScreens];
    char        screenNames[MaxScreens][32];
    char const * screenItems[MaxScreens];
    int const screensCount = collectScreens(screens);
    int screenIndex = 0;
    for (int i = 0; i < screensCount; ++i) {
      screenName(screens[i], screenNames[i], sizeof(screenNames[i]));
      screenItems[i] = screenNames[i];
      if (screens[i] == m_screen)
        screenIndex = i;
    }
    auto screenCombo = combo(x0, "Screen", screenItems, screensCount, screenIndex, comboW);
    auto immediate   = check(x0 + half, "Immediate pane", settings.immediate);
    y += RH + 4;

    title("Editor");
    char const * fontNames[EditorFontsCount];
    for (int i = 0; i < EditorFontsCount; ++i)
      fontNames[i] = EditorFonts[i].name;
    auto fontCombo = combo(x0, "Font", fontNames, EditorFontsCount, settings.font, comboW);
    auto sizeCombo = combo(x0 + half, "Size", nullptr, 0, -1, comboW);
    fillSizes(sizeCombo, EditorFonts[settings.font], settings.size);
    y += RH;
    uiLabel * preview = nullptr;
    if (previewH) {
      new uiStaticLabel(frame, "Preview", Point(x0, y + 8));
      preview = new uiLabel(frame, "", Point(x0 + labelW, y + 2), Size(cs.width - 20 - labelW - 8, 26));
      y += previewH;
    }
    int fontIndex = settings.font;   // font of the list of the sizes
    auto selectedFont = [&]() {
      return EditorFonts[fontIndex].sizes[fabgl::iclamp(sizeCombo->selectedItem(), 0, EditorFonts[fontIndex].count() - 1)];
    };
    auto showPreview = [&]() {
      if (preview) {
        preview->labelStyle().textFont = selectedFont();
        preview->setText("for i = 1 to 20 : print \"Hello\"");
      }
    };
    showPreview();
    fontCombo->onChange = [&]() {
      int const f = fontCombo->selectedItem();
      if (f >= 0 && f != fontIndex) {
        // keeps a similar size
        int const height = selectedFont()->height;
        fontIndex = f;
        fillSizes(sizeCombo, EditorFonts[f], EditorFonts[f].nearest(height));
        sizeCombo->repaint();
        showPreview();
      }
    };
    sizeCombo->onChange = [&]() { showPreview(); };
    auto lineNumbers = check(x0, "Line numbers", settings.lineNumbers);
    auto autoIndent  = check(x0 + half, "Automatic indentation", settings.autoIndent);
    y += RH;
    static char const * const IndentNames[] = { "2 spaces", "4 spaces" };
    auto indentCombo = combo(x0, "Indent", IndentNames, 2, settings.indent == 4 ? 1 : 0, comboW);
    auto caretCombo  = combo(x0 + half, "Cursor", CaretNames, 3, settings.caret, comboW);
    y += RH + 4;

    title("Keyboard and network");
    auto layoutCombo = combo(x0, "Keyboard", fabgl::SupportedLayouts::names(), fabgl::SupportedLayouts::count(), settings.layout, comboW);
    new uiStaticLabel(frame, "WiFi", Point(x0 + half, y + 4));
    auto wifiButton = new uiButton(frame, wifi.connected() ? "Connected" : "Setup...", Point(x0 + half + labelW, y), Size(comboW, RH - 4));
    wifiButton->onClick = [&]() {
      if (wifi.configure(this)) {
        wifiButton->setText("Connected");
        wifiButton->repaint();
      }
    };

    // buttons
    constexpr int BW = 80, BH = 24;
    int panelH = BH + 12;
    auto panel = new uiPanel(frame, Point(cp.X, cp.Y + cs.height - panelH), Size(cs.width, panelH), true, fabgl::uiThemeStyle::DialogFooter);
    auto okButton = new uiButton(panel, "OK", Point(cs.width - 2 * BW - 16, 6), Size(BW, BH), uiButtonKind::Button, true, fabgl::uiThemeStyle::ButtonAccent);
    okButton->onClick = [&]() { frame->exitModal(1); };
    auto cancelButton = new uiButton(panel, "Cancel", Point(cs.width - BW - 8, 6), Size(BW, BH));
    cancelButton->onClick = [&]() { frame->exitModal(0); };
    // Defaults: puts the default values in the controls (applied with OK, like any change; WiFi credentials are kept).
    // OK then also resets the height of the Immediate pane and the program (Hello World, now and at the next start)
    bool resetAll = false;
    auto defaultsButton = new uiButton(panel, "Defaults", Point(8, 6), Size(BW, BH));
    defaultsButton->onClick = [&]() {
      Settings d;
      themeCombo->selectItem(d.colors);
      accentCombo->selectItem(d.accent);
      fontCombo->selectItem(d.font);
      fontIndex = d.font;
      fillSizes(sizeCombo, EditorFonts[d.font], d.size);
      showPreview();
      lineNumbers->setChecked(d.lineNumbers);
      autoIndent->setChecked(d.autoIndent);
      indentCombo->selectItem(d.indent == 4 ? 1 : 0);
      immediate->setChecked(d.immediate);
      caretCombo->selectItem(d.caret);
      layoutCombo->selectItem(d.layout);
      screenCombo->selectItem(0);
      for (uiWindow * c : { (uiWindow *) themeCombo, (uiWindow *) accentCombo, (uiWindow *) fontCombo, (uiWindow *) sizeCombo,
                            (uiWindow *) lineNumbers, (uiWindow *) autoIndent, (uiWindow *) indentCombo, (uiWindow *) immediate,
                            (uiWindow *) caretCombo, (uiWindow *) layoutCombo, (uiWindow *) screenCombo })
        c->repaint();
      resetAll = true;
    };
    frame->onKeyUp = [&](uiKeyEventInfo const & key) {
      if (key.VK == fabgl::VK_ESCAPE)
        frame->exitModal(0);
    };
    frame->onShow = [&]() { setFocusedWindow(okButton); };

    int r = showModalWindow(frame);
    DisplayMode newScreen = m_screen;
    if (r == 1) {
      newScreen            = screens[imax(0, screenCombo->selectedItem())];
      settings.colors      = imax(0, themeCombo->selectedItem());
      settings.accent      = imax(0, accentCombo->selectedItem());
      settings.font        = fontIndex;
      settings.size        = imax(0, sizeCombo->selectedItem());
      settings.lineNumbers = lineNumbers->checked();
      settings.autoIndent  = autoIndent->checked();
      settings.indent      = indentCombo->selectedItem() == 1 ? 4 : 2;
      settings.immediate   = immediate->checked();
      settings.layout      = imax(0, layoutCombo->selectedItem());
      settings.caret       = imax(0, caretCombo->selectedItem());
      if (resetAll) {
        m_immOutH = 0;   // default height of the Immediate pane
        preferences.putInt("immh", 0);
      }
    }
    destroyWindow(frame);
    if (r == 1) {
      settings.save();
      settings.applyKeyboard();
      settings.applyTheme();
      theme.setupPalette(&screenModes);
      applySettings();
      // Cancel in the "Save it?" question keeps the current program
      if (resetAll && confirmDiscard()) {
        preferences.remove("file");
        loadDefaultProgram();
      }
      setMessage("Options saved", false);
      if (!(newScreen == m_screen)) {
        // the default resolution is known to work, the others must be confirmed
        bool const trial = newScreen.width != 0;
        if (!trial)
          settings.saveScreen(newScreen);
        if (changeScreen(newScreen, trial))
          return;
      }
    }
    restoreFocus(prevFocus);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // run

  // message at the bottom-right corner of the program screen
  void cornerMessage(char const * text, RGB888 const & color) {
    auto cv = runtime.canvas();
    auto font = &fabgl::FONT_std_14;
    // few colors (screen command): black text on white, the colors could become the same
    bool const plain = runtime.screenColors() < 16;
    int w = cv->textExtent(font, text) + 8;
    int h = font->height + 6;
    int x = cv->getWidth() - w - 2, y = cv->getHeight() - h - 2;
    cv->setBrushColor(plain ? RGB888(255, 255, 255) : color);
    cv->fillRectangle(x, y, x + w - 1, y + h - 1);
    cv->setPenColor(plain ? RGB888(0, 0, 0) : RGB888(255, 255, 255));
    cv->setGlyphOptions(GlyphOptions().FillBackground(false));
    cv->drawText(font, x + 4, y + 3, text);
  }

  // runs the compiled program (restart = true) or the statements of FabBasic::execute() on the whole screen
  BasicResult runOnScreen(bool restart) {
    auto & basic = runtime.basic();
    auto prevFocus = focusedWindow();

    // the program takes the screen, the keyboard and the mouse
    showCaret(nullptr);
    enableKeyboardAndMouseEvents(false);
    // it starts with the resolution and the colors of the IDE: the monitor synchronizes again only if the program
    // changes them
    screenModes.setInternalReserve(ProgramReserve);
    runtime.begin();
    if (restart)
      basic.restart();
    BasicResult r = basic.run();
    if (r == BasicResult::Error) {
      char msg[160];
      if (restart)
        snprintf(msg, sizeof(msg), "Line %d: %s", basic.errorLine(), basic.errorMessage());
      else
        snprintf(msg, sizeof(msg), "%s", basic.errorMessage());
      runtime.print("\n");
      runtime.print(msg);
      runtime.print("\n");
    }
    if (r != BasicResult::Stopped) {
      runtime.updateSprites();
      cornerMessage(r == BasicResult::Error ? "Error - press a key" : "Press a key", r == BasicResult::Error ? RGB888(170, 0, 0) : RGB888(0, 0, 170));
      runtime.waitKey();
    }
    screenModes.setInternalReserve(IDEReserve);
    runtime.end();

    // back to the IDE, in its resolution (the display may be another object)
    bool const screenLost = m_screen.width && !(screenModes.current() == m_screen);
    setDisplayController(screenModes.display());
    theme.setupPalette(&screenModes);
    enableKeyboardAndMouseEvents(true);
    if (screenLost) {
      // not enough memory: the IDE starts again with the default resolution
      m_screenError = "Not enough memory for this resolution";
      changeScreen({ 0, 0, 0 }, false);
      return r;
    }
    rootWindow()->repaint();
    showCaret(prevFocus);
    return r;
  }

  void runProgram() {
    char * src = m_editor->getText();
    if (!src)
      return;
    bool ok = runtime.compile(src);
    free(src);
    auto & basic = runtime.basic();
    if (!ok) {
      m_editor->setMarkedLine(basic.errorLine() - 1);
      m_editor->setCursor(basic.errorLine() - 1, imax(0, basic.errorColumn() - 1));
      char msg[160];
      snprintf(msg, sizeof(msg), "Line %d: %s", basic.errorLine(), basic.errorMessage());
      setMessage(msg, true);
      return;
    }
    m_programDirty = false;
    BasicResult r;
    bool inPane = basic.graphicsOff();
    if (inPane) {
      // GRAPHICS OFF: the program runs in the Immediate pane
      if (!settings.immediate) {
        settings.immediate = true;
        settings.save();
        applySettings();
      }
      immediateOutput("> RUN\n");
      setMessage("Running... (CTRL+C stops)", false);
      r = runInPane(true);
    } else
      r = runOnScreen(true);
    if (r == BasicResult::Error) {
      int errorLine = basic.errorLine();
      char msg[160];
      snprintf(msg, sizeof(msg), "Line %d: %s", errorLine, basic.errorMessage());
      m_editor->gotoLine(errorLine - 1);
      m_editor->setMarkedLine(errorLine - 1);
      setMessage(msg, true);
      if (inPane) {
        immediateOutput(msg);
        immediateOutput("\n");
      }
    } else {
      setMessage(r == BasicResult::Stopped ? "Stopped (CTRL+C)" : "Program ended", false);
      if (inPane && r == BasicResult::Stopped)
        immediateOutput("Stopped\n");
    }
  }

  // shows the text written by the program running in the Immediate pane
  void flushOutput() {
    if (m_output && m_outputLength > 0) {
      m_output[m_outputLength] = 0;
      m_outputLength = 0;
      immediateOutput(m_output);
    }
    processEvents();    // repaints (keyboard and mouse events are disabled while running)
    m_lastFlush = esp_timer_get_time();
  }

  // INPUT of a program running in the Immediate pane: the line is typed in the input box
  bool paneReadLine(char * buffer, int size) {
    flushOutput();
    auto kbd = PS2Controller.keyboard();
    int len = 0;
    buffer[0] = 0;
    m_immIn->setText("");
    setFocusedWindow(m_immIn);
    showCaret(m_immIn);
    m_immIn->repaint();
    bool result = false;
    while (kbd) {
      processEvents();
      VirtualKeyItem item;
      if (!kbd->getNextVirtualKey(&item, 50)) {
        if (!runtime.poll())   // CTRL+C, network service
          break;
        continue;
      }
      if (!item.down)
        continue;
      if (item.CTRL && (item.vk == fabgl::VK_c || item.vk == fabgl::VK_C))
        break;
      if (item.vk == fabgl::VK_RETURN || item.vk == fabgl::VK_KP_ENTER) {
        result = true;
        break;
      }
      if (item.vk == fabgl::VK_BACKSPACE) {
        if (len > 0)
          --len;
      } else if (item.vk == fabgl::VK_ESCAPE)
        len = 0;
      else if (item.ASCII >= 0x20 && item.ASCII != 0x7f && len < size - 1)
        buffer[len++] = item.ASCII;
      else
        continue;
      buffer[len] = 0;
      m_immIn->setText(buffer);
      m_immIn->repaint();
    }
    buffer[len] = 0;
    if (result) {
      immediateOutput(buffer);    // the typed line stays after the prompt
      immediateOutput("\n");
    }
    m_immIn->setText("");
    m_immIn->repaint();
    showCaret(nullptr);
    flushOutput();
    return result;
  }

  // runs the compiled program (restart = true, it has GRAPHICS OFF) or the statements of FabBasic::execute() in the
  // Immediate pane: the text appears while it runs, INPUT reads the line in the input box, CLS clears the pane
  BasicResult runInPane(bool restart) {
    auto & basic = runtime.basic();
    auto prevFocus = focusedWindow();
    m_output       = (char *) malloc(OutputSize);
    m_outputLength = 0;
    m_lastFlush    = esp_timer_get_time();
    runtime.onOutput = [&](char const * text, int length) {
      while (m_output && length > 0) {
        int n = imin(length, OutputSize - 1 - m_outputLength);
        memcpy(m_output + m_outputLength, text, n);
        m_outputLength += n;
        text   += n;
        length -= n;
        if (m_outputLength == OutputSize - 1)
          flushOutput();
      }
    };
    runtime.onPoll = [&]() {
      if (esp_timer_get_time() - m_lastFlush > 100000)
        flushOutput();
    };
    runtime.onClear = [&]() {
      m_outputLength = 0;
      m_immOut->setText("");
      m_immOut->repaint();
      flushOutput();
    };
    runtime.onReadLine = [&](char * buffer, int size, bool * ok) {
      *ok = paneReadLine(buffer, size);
    };
    showCaret(nullptr);
    enableKeyboardAndMouseEvents(false);
    runtime.setOutputCodePage(settings.editorFont()->codepage);
    runtime.begin(false, !restart);
    if (restart)
      basic.restart();
    BasicResult r = basic.run();
    if (restart)
      runtime.end();    // closes the files, stops the network and the hardware used by the program
    flushOutput();
    if (m_immOut->lineLength(m_immOut->lineCount() - 1) > 0)
      immediateOutput("\n");
    runtime.onOutput.clear();
    runtime.onPoll.clear();
    runtime.onClear.clear();
    runtime.onReadLine.clear();
    free(m_output);
    m_output = nullptr;
    enableKeyboardAndMouseEvents(true);
    if (focusedWindow() != prevFocus)
      setFocusedWindow(prevFocus);    // INPUT moved it to the input line
    showCaret(prevFocus);
    return r;
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // Immediate pane

  void immediateKey(uiKeyEventInfo const & key) {
    switch (key.VK) {
      case fabgl::VK_RETURN:
      case fabgl::VK_KP_ENTER:
      {
        char line[128];
        strlcpy(line, m_immIn->text(), sizeof(line));
        m_immIn->setText("");
        m_immIn->repaint();
        executeImmediate(line);
        break;
      }
      case fabgl::VK_UP:
      case fabgl::VK_KP_UP:
      case fabgl::VK_DOWN:
      case fabgl::VK_KP_DOWN:
        if (m_historyCount > 0) {
          bool up = key.VK == fabgl::VK_UP || key.VK == fabgl::VK_KP_UP;
          m_historyPos = fabgl::iclamp(m_historyPos + (up ? -1 : 1), 0, m_historyCount);
          m_immIn->setText(m_historyPos < m_historyCount ? m_history[m_historyPos] : "");
          m_immIn->repaint();
        }
        break;
      default:
        break;
    }
  }

  void addHistory(char const * line) {
    if (m_historyCount > 0 && strcmp(m_history[m_historyCount - 1], line) == 0) {
      m_historyPos = m_historyCount;
      return;
    }
    if (m_historyCount == HistorySize) {
      memmove(m_history[0], m_history[1], sizeof(m_history[0]) * (HistorySize - 1));
      --m_historyCount;
    }
    strlcpy(m_history[m_historyCount++], line, sizeof(m_history[0]));
    m_historyPos = m_historyCount;
  }

  void immediateOutput(char const * text) {
    m_immOut->appendText(text, ImmediateLines);
  }

  void executeImmediate(char const * line) {
    while (*line == ' ')
      ++line;
    if (!*line)
      return;
    addHistory(line);
    immediateOutput("> ");
    immediateOutput(line);
    immediateOutput("\n");

    auto & basic = runtime.basic();

    // the program of the editor (compiled, not run) gives its SUBs, FUNCTIONs and CONSTs
    if (m_programDirty) {
      char * src = m_editor->getText();
      bool ok = src && runtime.compile(src);
      free(src);
      if (!ok) {
        char msg[160];
        snprintf(msg, sizeof(msg), "(the program has an error at line %d: its SUBs are not available)\n", basic.errorLine());
        immediateOutput(msg);
        runtime.compile("");
      }
      m_programDirty = false;
    }

    if (!basic.execute(line)) {
      char msg[160];
      snprintf(msg, sizeof(msg), "Error: %s\n", basic.errorMessage());
      immediateOutput(msg);
      return;
    }

    BasicResult r;
    if (basic.usedNativeFlags() & fabgl::BasicUsesGraphics)
      r = runOnScreen(false);   // draws: on the whole screen, like a program
    else
      r = runInPane(false);     // the text (and INPUT) in the pane
    if (r == BasicResult::Error) {
      char msg[160];
      snprintf(msg, sizeof(msg), "Error: %s\n", basic.errorMessage());
      immediateOutput(msg);
    } else if (r == BasicResult::Stopped)
      immediateOutput("Stopped\n");
  }

} app;



// SD card: SPI on ESP32, SDMMC or SPI on ESP32-S3 (pins of the detected board). Never formatted
static void mountStorage()
{
  FileBrowser::mountSDCard(false, SDCARD_MOUNT_PATH);
}


void setup()
{
  preferences.begin("FabBASIC", false);
  settings.load();
  settings.applyTheme();

  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::CreateVirtualKeysQueue);
  settings.applyKeyboard();

  // VGA: 640x480 with the frame buffer in PSRAM (sdkconfig.defaults.esp32), else 400x300 in internal RAM (room for
  // WiFi and HTTPS). TFT: the whole panel
  #if FABGL_DISPLAY16_IS_TFT
  mountStorage();
  fabgl::beginDisplay16(&DisplayController, nullptr);   // nullptr: the whole panel (480x320, 800x480)
  #else
  bool const psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 256 * 1024;
  // the PSRAM can't be read while the flash is accessed: storage mounted before the video
  mountStorage();
  if (psram)
    DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  fabgl::beginDisplay16(&DisplayController, psram ? VGA_640x480_60Hz : VGA_400x300_60Hz);
  #endif
  printf("FabBASIC: screen %dx%d, internal RAM free %u (largest %u)\n", DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(),
         heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
  screenModes.setInternalReserve(IDEReserve);
  app.setStartScreen(settings.loadScreen());

  // the interpreter: display, input devices, sound, network
  runtime.setDisplay(&DisplayController);
  runtime.setPaletteDisplay(&DisplayController);
  runtime.setDisplayModes(&screenModes);     // screen command
  runtime.setKeyboard(PS2Controller.keyboard());
  runtime.setMouse(PS2Controller.mouse());
  runtime.setSoundGenerator(&soundGenerator);
  runtime.setWiFiManager(&wifi);
  runtime.setBasePath(SDCARD_MOUNT_PATH);
}


extern "C" void app_main()
{
  setup();
  while (true) {
    app.applyScreen();    // the application ends only to change the resolution
    app.run(screenModes.display());
  }
}
