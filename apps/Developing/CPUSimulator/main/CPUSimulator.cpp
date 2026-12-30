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
 * CPU Simulator: learn the assembly language looking at what every instruction does. Editor with an assembler that works
 * while the program is typed, step by step execution, breakpoints, registers, flags, memory and stack always visible.
 * CPUs: 6502, 65C02, 8080, Z80, 8086, 80286, 68000 (the ones emulated by the library)
 *
 * ESP32 with PSRAM, VGA output, PS/2 keyboard and mouse. SD card for the programs: MISO 16 (2 for PICO-D4), MOSI 17 (12
 * for PICO-D4), CLK 14, CS 13.
 * ESP32-S3 with PSRAM (Freenove ESP32-S3 Display FNK0104 / FNK0115): TFT display, Bluetooth LE keyboard and mouse. The
 * panels are arranged for 480x320 (compactLayout) or for the whole larger display.
 */


#include <functional>
#include <string>
#include <vector>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>

#include "fabgl.h"

#include "engine.h"
#include "examples.h"
#include "help.h"
#include "look.h"
#include "panels.h"


#define SDCARD_MOUNT_PATH "/SD"

using fabgl::uiCodeEditor;
using fabgl::uiMenuBar;
using fabgl::uiWindow;
using fabgl::imin;
using fabgl::imax;


static char const * const ProgramExtension = "asm";


Preferences                preferences;
fabgl::Display16Controller DisplayController;
fabgl::PS2Controller       PS2Controller;
Engine                     engine;
Assembler                  assembler;


struct Settings {
  int  cpu         = (int) CPUType::Z80;
  int  scheme      = 0;
  int  speed       = 3;
  int  layout      = 3;       // fabgl::SupportedLayouts (3 = US)
  bool lineNumbers = false;
  bool largeText   = false;
  bool follow      = true;

  void load() {
    cpu         = fabgl::iclamp(preferences.getInt("cpu", cpu), 0, CPUTypesCount - 1);
    scheme      = fabgl::iclamp(preferences.getInt("scheme", scheme), 0, ColorSchemesCount - 1);
    speed       = fabgl::iclamp(preferences.getInt("speed", speed), 0, SpeedsCount - 1);
    layout      = fabgl::iclamp(preferences.getInt("kbd", layout), 0, fabgl::SupportedLayouts::count() - 1);
    lineNumbers = preferences.getInt("linenum", lineNumbers);
    largeText   = preferences.getInt("large", largeText);
    follow      = preferences.getInt("follow", follow);
  }

  void save() {
    preferences.putInt("cpu", cpu);
    preferences.putInt("scheme", scheme);
    preferences.putInt("speed", speed);
    preferences.putInt("kbd", layout);
    preferences.putInt("linenum", lineNumbers);
    preferences.putInt("large", largeText);
    preferences.putInt("follow", follow);
  }

  void applyKeyboard() {
    if (auto kbd = PS2Controller.keyboard())
      kbd->setLayout(fabgl::SupportedLayouts::layouts()[layout]);
  }
} settings;


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


class SimulatorApp : public uiApp {

  static constexpr int RefreshMS  = 50;

  // 640x480 and larger: the column on the right (registers, stack, display) is 210 pixels wide.
  // Compact (480x320): registers or display on the right of the editor, the stack on the right of the memory
  int  LeftWidth;
  int  ToolBarY;
  int  EditorY;
  int  InfoY;
  int  BottomY;
  int  KeysY;

  static constexpr int SideTabsH    = 12;
  static constexpr int StackCompact = 60;

  void setupLayout(Size const & ss) {
    if (compactLayout) {
      LeftWidth = ss.width - 186;
      ToolBarY  = 20;
      EditorY   = ToolBarY + 28;
      KeysY     = ss.height - 12;
      BottomY   = KeysY - 77;
      InfoY     = BottomY - 33;
    } else {
      LeftWidth = ss.width - 212;
      ToolBarY  = 22;
      EditorY   = 56;
      KeysY     = ss.height - 14;
      BottomY   = KeysY - 124;
      InfoY     = BottomY - 36;
    }
  }

  uiFrame *        m_frame;
  uiMenuBar *      m_menu;
  HeaderPanel *    m_header;
  ToolBar *        m_toolBar;
  uiCodeEditor *   m_editor;
  InfoPanel *      m_info;
  BottomPanel *    m_bottom;
  RegistersPanel * m_registers;
  StackPanel *     m_stack;
  MonitorPanel *   m_monitor;
  KeysPanel *      m_keys;
  SideTabs *       m_sideTabs      = nullptr;   // compact layout
  bool             m_autoSide      = true;      // shows the display when the program draws
  bool             m_sideChanged   = false;     // the display has been shown by the program, not by the user

  CPUType          m_cpu;
  char             m_fileName[160];
  char             m_findText[64]  = "";
  std::string      m_message;               // last line of the info panel, when there is no hint
  Ink              m_messageColor  = Ink::TextDim;
  std::string      m_hint;
  bool             m_wasRunning    = false;
  bool             m_moving        = false; // the cursor is moved by the program, not by the user
  bool             m_explainCursor = true;  // NEXT / HELP
  int              m_typedLine     = -1;    // being typed: its error isn't red yet
  bool             m_pending       = false; // text changed, not assembled yet
  int64_t          m_changeTime    = 0;     // us
  int64_t          m_assembleTime  = 0;     // us, last time
  uiTimerHandle    m_timer         = nullptr;

  // programs of the other CPUs
  struct Document {
    bool             valid = false;
    std::string      text;
    std::string      fileName;
    bool             modified = false;
    int              line = 0, column = 0;
    std::vector<int> breakpoints;
  };
  Document         m_documents[CPUTypesCount];


  void init() {
    theme.apply(this);
    appProps().holdDrawingWhilePainting = true;
    rootWindow()->frameStyle().backgroundColor = ink(Ink::Window);

    Size const ss = rootWindow()->size();
    setupLayout(ss);
    m_frame = new uiFrame(rootWindow(), "", Point(0, 0), ss, true, fabgl::uiThemeStyle::Taskbar);
    m_frame->frameProps().resizeable = false;
    m_frame->frameProps().moveable   = false;
    m_frame->frameStyle().backgroundColor = ink(Ink::Window);
    m_frame->windowStyle().borderSize = 0;
    m_frame->onKeyDown = [&](uiKeyEventInfo const & key) {
      if (!m_menu->processKey(key))
        onKey(key);
    };

    createMenu();
    m_header = new HeaderPanel(m_frame, Rect(276, 0, ss.width - 1, 21));

    m_toolBar = new ToolBar(m_frame, Rect(0, ToolBarY, ss.width - 1, EditorY - 1));
    m_toolBar->onClick = [&](ToolButton b) { toolButton(b); };
    m_toolBar->onSpeed = [&](int speed) { setSpeed(speed); };

    m_editor = new uiCodeEditor(m_frame, nullptr, Point(0, EditorY), Size(LeftWidth, InfoY - EditorY));
    m_editor->onHighlight   = [&](char const * line, int length, uint8_t * classes) { Assembler::highlight(m_cpu, line, length, classes); };
    m_editor->onCursorMove  = [&]() { cursorMoved(); };
    m_editor->onChange      = [&]() { textChanged(); };
    m_editor->onPaintMargin = [&](int line, Rect const & rect) { paintMargin(line, rect); };
    m_editor->onMarginClick = [&](int line) { toggleBreakpoint(line); };
    m_editor->codeEditorProps().indentSize     = 8;
    m_editor->codeEditorProps().showHScrollBar = false;
    m_editor->codeEditorProps().caretShape     = fabgl::uiCaretShape::Block;

    m_info = new InfoPanel(m_frame, Rect(0, InfoY, (compactLayout ? ss.width : LeftWidth) - 1, BottomY - 1));

    ProgramText program;
    program.assembler = &assembler;
    program.line      = [&](int line, int * length) {
      *length = m_editor->lineLength(line);
      return m_editor->line(line);
    };
    m_bottom = new BottomPanel(m_frame, Rect(0, BottomY, (compactLayout ? ss.width - StackCompact - 2 : LeftWidth) - 1, KeysY - 1), program);
    m_bottom->onPoke = [&](uint32_t address, uint8_t value) {
      engine.lock();
      engine.machine.poke(address, value);
      engine.unlock();
    };
    m_bottom->onGoTo = [&]() { goToAddress(); };
    m_bottom->setFollow(settings.follow);

    int const x = LeftWidth + 2;
    // the side column: from the tabs to the info panel (compact), or registers, stack and display
    Rect const side(x, EditorY + SideTabsH, ss.width - 1, InfoY - 1);
    int const stackY = EditorY + 196, monitorY = stackY + 79;
    m_registers = new RegistersPanel(m_frame, compactLayout ? side : Rect(x, EditorY, ss.width - 1, stackY - 1));
    m_registers->onChange = [&](int index, uint32_t value) { setRegister(index, value); };
    m_registers->onEdit   = [&](int index) { editRegister(index); };
    m_registers->onHint   = [&](char const * text) { setHint(text); };
    m_stack   = new StackPanel(m_frame, compactLayout ? Rect(ss.width - StackCompact, BottomY, ss.width - 1, KeysY - 1)
                                                      : Rect(x, stackY, ss.width - 1, monitorY - 1));
    m_monitor = new MonitorPanel(m_frame, compactLayout ? side : Rect(x, monitorY, ss.width - 1, KeysY - 1));
    if (compactLayout) {
      m_sideTabs = new SideTabs(m_frame, Rect(x, EditorY, ss.width - 1, EditorY + SideTabsH - 1));
      m_sideTabs->onSelect = [&](int index) { selectSide(index); };
      showWindow(m_monitor, false);
    }

    m_keys = new KeysPanel(m_frame, Rect(0, KeysY, ss.width - 1, ss.height - 1));
    m_keys->onKey = [&](VirtualKey vk) {
      if (vk == fabgl::VK_F10)
        m_menu->openMenu(0);
      else {
        uiKeyEventInfo key = { };
        key.VK = vk;
        onKey(key);
      }
    };

    applyText();
    engine.setSpeed(settings.speed);

    // last program, otherwise the first example of the CPU
    m_cpu = (CPUType) settings.cpu;
    char last[160] = "";
    preferences.getString("file", last, sizeof(last));
    if (!last[0] || !loadFile(last))
      setCPU(m_cpu, true);

    setActiveWindow(m_frame);
    setFocusedWindow(m_editor);

    onTimer = [&](uiTimerHandle timer) {
      if (timer == m_timer)
        refresh();
    };
    m_timer = setTimer(this, RefreshMS);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // menu

  enum Command {
    CmdNew, CmdOpen, CmdSave, CmdSaveAs, CmdExamples,
    CmdUndo, CmdRedo, CmdCut, CmdCopy, CmdPaste, CmdSelectAll, CmdFind, CmdFindNext,
    CmdRun, CmdStep, CmdOver, CmdOut, CmdBack, CmdToCursor, CmdReset, CmdBreakpoint, CmdClearBreakpoints, CmdSlower, CmdFaster,
    CmdMemory, CmdConsole, CmdLabels, CmdTrace, CmdLineNumbers, CmdLargeText, CmdKeyboard, CmdDisplay,
    CmdHelp, CmdInstructions, CmdAbout,
    CmdCPU     = 100,     // + CPUType
    CmdScheme  = 120,     // + index
  };

  enum { MenuFile, MenuEdit, MenuCPU, MenuRun, MenuView, MenuHelp };

  void createMenu() {
    m_menu = new uiMenuBar(m_frame, Point(0, 0), Size(276, ToolBarY));

    m_menu->addMenu("&File");
    m_menu->addItem(MenuFile, CmdNew,      "&New",         "Ctrl+N");
    m_menu->addItem(MenuFile, CmdOpen,     "&Open...",     "Ctrl+O");
    m_menu->addItem(MenuFile, CmdSave,     "&Save",        "Ctrl+S");
    m_menu->addItem(MenuFile, CmdSaveAs,   "Save &As...");
    m_menu->addSeparator(MenuFile);
    m_menu->addItem(MenuFile, CmdExamples, "&Examples...", "F4");

    m_menu->addMenu("&Edit");
    m_menu->addItem(MenuEdit, CmdUndo,      "&Undo",       "Ctrl+Z");
    m_menu->addItem(MenuEdit, CmdRedo,      "&Redo",       "Ctrl+Y");
    m_menu->addSeparator(MenuEdit);
    m_menu->addItem(MenuEdit, CmdCut,       "Cu&t",        "Ctrl+X");
    m_menu->addItem(MenuEdit, CmdCopy,      "&Copy",       "Ctrl+C");
    m_menu->addItem(MenuEdit, CmdPaste,     "&Paste",      "Ctrl+V");
    m_menu->addItem(MenuEdit, CmdSelectAll, "Select &All", "Ctrl+A");
    m_menu->addSeparator(MenuEdit);
    m_menu->addItem(MenuEdit, CmdFind,      "&Find...",    "Ctrl+F");
    m_menu->addItem(MenuEdit, CmdFindNext,  "Find &Next",  "F3");

    m_menu->addMenu("&CPU");
    for (int i = 0; i < CPUTypesCount; ++i)
      m_menu->addItem(MenuCPU, CmdCPU + i, cpuInfo((CPUType) i).name);

    m_menu->addMenu("&Run");
    m_menu->addItem(MenuRun, CmdRun,      "&Run / Pause",       "F5");
    m_menu->addItem(MenuRun, CmdStep,     "&Step",              "F7");
    m_menu->addItem(MenuRun, CmdOver,     "Step &Over",         "F8");
    m_menu->addItem(MenuRun, CmdOut,      "Step O&ut",          "Shift+F8");
    m_menu->addItem(MenuRun, CmdBack,     "Step &Back",         "Shift+F7");
    m_menu->addItem(MenuRun, CmdToCursor, "Run to &Cursor",     "F6");
    m_menu->addItem(MenuRun, CmdReset,    "Rese&t",             "F2");
    m_menu->addSeparator(MenuRun);
    m_menu->addItem(MenuRun, CmdBreakpoint,       "Break&point",         "F9");
    m_menu->addItem(MenuRun, CmdClearBreakpoints, "Remove &Breakpoints");
    m_menu->addSeparator(MenuRun);
    m_menu->addItem(MenuRun, CmdFaster, "&Faster", "Ctrl++");
    m_menu->addItem(MenuRun, CmdSlower, "S&lower", "Ctrl+-");

    m_menu->addMenu("&View");
    m_menu->addItem(MenuView, CmdMemory,  "&Memory");
    m_menu->addItem(MenuView, CmdConsole, "&Console");
    m_menu->addItem(MenuView, CmdLabels,  "&Labels");
    m_menu->addItem(MenuView, CmdTrace,   "&Trace");
    if (compactLayout)
      m_menu->addItem(MenuView, CmdDisplay, "&Display");
    m_menu->addSeparator(MenuView);
    m_menu->addItem(MenuView, CmdLineNumbers, "Line &Numbers");
    m_menu->addItem(MenuView, CmdLargeText,   "Large Te&xt");
    m_menu->addSeparator(MenuView);
    for (int i = 0; i < ColorSchemesCount; ++i)
      m_menu->addItem(MenuView, CmdScheme + i, ColorSchemes[i].name);
    m_menu->addSeparator(MenuView);
    m_menu->addItem(MenuView, CmdKeyboard, "&Keyboard...");

    m_menu->addMenu("&Help");
    m_menu->addItem(MenuHelp, CmdHelp,         "&Contents",        "F1");
    m_menu->addItem(MenuHelp, CmdInstructions, "&Instruction Set");
    m_menu->addSeparator(MenuHelp);
    m_menu->addItem(MenuHelp, CmdAbout, "&About");

    m_menu->onOpen = [&](int menu) {
      engine.lock();
      bool const running = engine.running();
      bool const canBack = engine.machine.historySize() > 0 && !running;
      engine.unlock();
      m_menu->setItemEnabled(CmdUndo,     m_editor->canUndo() && !running);
      m_menu->setItemEnabled(CmdRedo,     m_editor->canRedo() && !running);
      m_menu->setItemEnabled(CmdCut,      m_editor->hasSelection() && !running);
      m_menu->setItemEnabled(CmdCopy,     m_editor->hasSelection());
      m_menu->setItemEnabled(CmdPaste,    !running);
      m_menu->setItemEnabled(CmdFindNext, m_findText[0] != 0);
      m_menu->setItemEnabled(CmdBack,     canBack);
      for (int id : { CmdStep, CmdOver, CmdOut, CmdToCursor })
        m_menu->setItemEnabled(id, !running);
      for (int i = 0; i < CPUTypesCount; ++i)
        m_menu->setItemChecked(CmdCPU + i, i == (int) m_cpu);
      for (int i = 0; i < ColorSchemesCount; ++i)
        m_menu->setItemChecked(CmdScheme + i, i == settings.scheme);
      for (int i = 0; i < 4; ++i)
        m_menu->setItemChecked(CmdMemory + i, i == (int) m_bottom->tab());
      if (compactLayout)
        m_menu->setItemChecked(CmdDisplay, m_sideTabs->selected() == 1);
      m_menu->setItemChecked(CmdLineNumbers, settings.lineNumbers);
      m_menu->setItemChecked(CmdLargeText, settings.largeText);
    };
    m_menu->onSelect = [&](int id) { command(id); };
  }

  void command(int id) {
    flushChanges();
    if (id >= CmdScheme) {
      settings.scheme = id - CmdScheme;
      theme.setScheme(&DisplayController, settings.scheme);
      applyText();
      rootWindow()->repaint();
      settings.save();
      return;
    }
    if (id >= CmdCPU) {
      setCPU((CPUType) (id - CmdCPU));
      return;
    }
    switch (id) {
      case CmdNew:              newFile();                 break;
      case CmdOpen:             openFile();                break;
      case CmdSave:             saveFile(false);           break;
      case CmdSaveAs:           saveFile(true);            break;
      case CmdExamples:         showExamples();            break;
      case CmdUndo:             pause(); m_editor->undo(); break;
      case CmdRedo:             pause(); m_editor->redo(); break;
      case CmdCut:              m_editor->cut();           break;
      case CmdCopy:             m_editor->copy();          break;
      case CmdPaste:            m_editor->paste();         break;
      case CmdSelectAll:        m_editor->selectAll();     break;
      case CmdFind:             find(true);                break;
      case CmdFindNext:         find(false);               break;
      case CmdRun:              runOrPause();              break;
      case CmdStep:             step();                    break;
      case CmdOver:             stepOver();                break;
      case CmdOut:              stepOut();                 break;
      case CmdBack:             stepBack();                break;
      case CmdToCursor:         runToCursor();             break;
      case CmdReset:            reset();                   break;
      case CmdBreakpoint:       toggleBreakpoint(m_editor->cursorLine()); break;
      case CmdClearBreakpoints:
        for (int i = 0; i < m_editor->lineCount(); ++i)
          m_editor->setLineTag(i, 0);
        updateBreakpoints();
        break;
      case CmdSlower:           setSpeed(settings.speed - 1); break;
      case CmdFaster:           setSpeed(settings.speed + 1); break;
      case CmdMemory:
      case CmdConsole:
      case CmdLabels:
      case CmdTrace:            m_bottom->setTab((Tab) (id - CmdMemory)); break;
      case CmdDisplay:          selectSide(1 - m_sideTabs->selected()); break;
      case CmdLineNumbers:
      case CmdLargeText:
        if (id == CmdLineNumbers)
          settings.lineNumbers = !settings.lineNumbers;
        else
          settings.largeText = !settings.largeText;
        settings.save();
        applyText();
        break;
      case CmdKeyboard:
      {
        std::vector<std::string> names;
        for (int i = 0; i < fabgl::SupportedLayouts::count(); ++i)
          names.push_back(fabgl::SupportedLayouts::names()[i]);
        int const r = choose("Keyboard", names, nullptr, settings.layout);
        if (r >= 0) {
          settings.layout = r;
          settings.save();
          settings.applyKeyboard();
        }
        break;
      }
      case CmdHelp:             showHelp(nullptr);         break;
      case CmdInstructions:     showHelp("");              break;
      case CmdAbout:
        messageBox("About", "FabGL CPU Simulator, by Fabrizio Di Vittorio - www.fabglib.org", "OK", nullptr, nullptr, uiMessageBoxIcon::Info);
        setFocusedWindow(m_editor);
        break;
    }
  }

  void toolButton(ToolButton b) {
    flushChanges();
    switch (b) {
      case ToolButton::CPU:    m_menu->openMenu(MenuCPU);     break;
      case ToolButton::Reset:  reset();                       break;
      case ToolButton::Back:   stepBack();                    break;
      case ToolButton::Step:   step();                        break;
      case ToolButton::Over:   stepOver();                    break;
      case ToolButton::Out:    stepOut();                     break;
      case ToolButton::Run:    runOrPause();                  break;
      case ToolButton::Slower: setSpeed(settings.speed - 1);  break;
      case ToolButton::Faster: setSpeed(settings.speed + 1);  break;
      default: break;
    }
  }

  void setSpeed(int value) {
    value = fabgl::iclamp(value, 0, SpeedsCount - 1);
    if (value != settings.speed) {
      settings.speed = value;
      engine.lock();
      engine.setSpeed(value);
      engine.unlock();
      settings.save();
    }
  }

  void applyText() {
    auto const font = settings.largeText ? &fabgl::FONT_8x14 : &fabgl::FONT_6x12;
    m_editor->codeEditorStyle().textFont        = font;
    m_editor->codeEditorStyle().colors[ClassNumber] = m_editor->codeEditorStyle().colors[ClassString] = ink(theme.number);
    bool const light = theme.strong == Ink::Black;
    m_editor->codeEditorStyle().markedLineColor = ink(light ? Ink::Hover : Ink::AccentDark);
    m_editor->codeEditorStyle().selectionColor  = ink(light ? Ink::Border : Ink::Hover);
    m_editor->codeEditorProps().showLineNumbers = settings.lineNumbers;
    m_editor->codeEditorProps().marginWidth     = 80;
    m_editor->styleChanged();
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // editor: address and machine code of every line

  void paintMargin(int line, Rect const & rect) {
    auto cv = canvas();
    if (line < assembler.linesCount() && line < m_editor->lineCount()) {
      auto const & l = assembler.line(line);
      int const cy = (rect.Y1 + rect.Y2) / 2;
      cv->setGlyphOptions(GlyphOptions().FillBackground(false));
      if (l.error) {
        bool const typing = line == m_typedLine;
        cv->setPenColor(ink(typing ? Ink::Amber : Ink::Red));
        cv->drawText(&fabgl::FONT_6x8, rect.X1 + 12, cy - 3, typing ? "..." : "! ERROR");
      } else if (l.length || (m_editor->lineLength(line) && m_editor->line(line)[0] != ' ' && m_editor->line(line)[0] != ';')) {
        char b[24];
        bool const next = line == m_editor->markedLine();
        snprintf(b, sizeof(b), "%04X", l.address);
        cv->setPenColor(ink(next ? Ink::Accent : Ink::TextDim));
        cv->drawText(&fabgl::FONT_5x8, rect.X1 + 11, cy - 3, b);
        int n = 0;
        for (int i = 0; i < l.length && i < 4; ++i)
          n += snprintf(b + n, sizeof(b) - n, "%02X", assembler.image()[(l.address + i) & 0xFFFF]);
        b[n] = 0;
        cv->setPenColor(ink(next ? theme.strong : (l.code ? Ink::Text : Ink::TextDim)));
        cv->drawText(&fabgl::FONT_5x8, rect.X1 + 34, cy - 3, b);
        if (l.length > 4)
          cv->drawText(&fabgl::FONT_5x8, rect.X1 + 74, cy - 3, "+");
      }
      if (m_editor->lineTag(line)) {
        cv->setBrushColor(ink(Ink::Red));
        cv->fillEllipse(rect.X1 + 4, cy, 7, 7);
      } else if (line == m_editor->markedLine()) {
        cv->setPenColor(ink(Ink::Accent));
        for (int i = 0; i < 4; ++i)
          cv->drawLine(rect.X1 + 2 + i, cy - 3 + i, rect.X1 + 2 + i, cy + 3 - i);
      }
    }
    cv->setPenColor(ink(Ink::Border));
    cv->drawLine(rect.X2 - 1, rect.Y1, rect.X2 - 1, rect.Y2);
  }

  static char const * getLine(void * context, int index, int * length) {
    auto editor = (uiCodeEditor *) context;
    *length = editor->lineLength(index);
    return editor->line(index);
  }

  void assemble() {
    int64_t const start = esp_timer_get_time();
    m_pending = false;
    assembler.setCPU(m_cpu);
    assembler.assemble(getLine, m_editor, m_editor->lineCount());
    m_bottom->programChanged();
    m_assembleTime = esp_timer_get_time() - start;
  }

  // the text has been changed by the user. A long program is assembled when the typing stops for a moment
  void textChanged() {
    m_typedLine  = m_editor->cursorLine();
    m_changeTime = esp_timer_get_time();
    m_pending    = true;
    if (m_assembleTime < 25000)
      programChanged();
  }

  void flushChanges() {
    if (m_pending)
      programChanged();
  }

  // the new program replaces the old one, also in the middle of the execution
  void programChanged() {
    assemble();
    engine.lock();
    if (engine.ended())
      engine.reset(assembler);
    else {
      engine.machine.update(assembler);
      if (engine.machine.instructions() == 0)
        engine.machine.setRegister(Machine::registerIndex(m_cpu, RegisterKind::PC), assembler.entry());
    }
    updateBreakpointsLocked();
    engine.unlock();
    m_editor->repaintMargin();
    markNext(false);
    m_explainCursor = true;
    m_message.clear();
    explain();
    updateHeader();
  }

  // new program
  void programLoaded() {
    m_typedLine = -1;
    assemble();
    m_explainCursor = true;
    reset();
    m_editor->repaintMargin();
    updateHeader();
  }

  void cursorMoved() {
    if (m_typedLine >= 0 && m_typedLine != m_editor->cursorLine()) {
      int const old = m_typedLine;
      m_typedLine = -1;
      m_editor->repaintMargin(old, old);
    }
    if (!m_moving) {
      m_explainCursor = true;
      explain();
    }
  }

  void toggleBreakpoint(int line) {
    flushChanges();
    // on the first instruction from here
    while (line < assembler.linesCount() && !assembler.line(line).code)
      ++line;
    if (line >= assembler.linesCount() || line >= m_editor->lineCount())
      return;
    m_editor->setLineTag(line, !m_editor->lineTag(line));
    updateBreakpoints();
  }

  void updateBreakpointsLocked() {
    engine.machine.clearBreakpoints();
    for (int i = 0; i < assembler.linesCount(); ++i)
      if (m_editor->lineTag(i) && assembler.line(i).code)
        engine.machine.setBreakpoint(assembler.line(i).address, true);
  }

  void updateBreakpoints() {
    engine.lock();
    updateBreakpointsLocked();
    engine.unlock();
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // compact layout: registers (0) or simulated display (1)

  void showSide(int index) {
    if (!compactLayout || index == m_sideTabs->selected())
      return;
    bool const focus = programFocused();
    showWindow(index ? (uiWindow *) m_registers : m_monitor, false);
    showWindow(index ? (uiWindow *) m_monitor : m_registers, true);
    m_sideTabs->set(index, false);
    m_monitor->clearDrawn();
    if (focus)
      focusProgram();
  }

  // chosen by the user
  void selectSide(int index) {
    m_autoSide    = false;
    m_sideChanged = false;
    showSide(index);
  }

  // the keys go to the simulated keyboard
  void focusProgram() {
    setFocusedWindow(compactLayout && m_sideTabs->selected() == 0 ? (uiWindow *) m_registers : m_monitor);
  }

  bool programFocused() {
    auto const w = focusedWindow();
    return w == m_monitor || (compactLayout && w == m_registers);
  }

  // a running program that draws shows the display, the next step shows the registers again
  void updateSide(bool running) {
    if (!m_monitor->drawn())
      return;
    m_monitor->clearDrawn();
    if (m_sideTabs->selected() == 1)
      return;
    if (running && m_autoSide) {
      showSide(1);
      m_autoSide    = false;
      m_sideChanged = true;
    } else
      m_sideTabs->set(0, true);
  }

  void restoreSide() {
    if (m_sideChanged) {
      m_sideChanged = false;
      showSide(0);
    }
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // execution

  // false = it can't start
  bool prepare() {
    if (assembler.errors()) {
      int const line = assembler.firstError();
      m_typedLine = -1;
      m_editor->setCursor(line, 0);
      m_editor->repaintMargin(line, line);
      m_explainCursor = true;
      explain();
      return false;
    }
    if (engine.ended())
      engine.reset(assembler);
    return true;
  }

  void start(bool fast) {
    engine.run(fast);
    m_wasRunning = true;
    m_message.clear();
    m_editor->codeEditorProps().readOnly = true;
    focusProgram();
  }

  void runOrPause() {
    engine.lock();
    if (engine.running())
      engine.pause();
    else if (prepare())
      start(false);
    engine.unlock();
    refresh();
  }

  void pause() {
    engine.lock();
    engine.pause();
    engine.unlock();
    refresh();
  }

  void step() {
    restoreSide();
    engine.lock();
    if (engine.running())
      engine.pause();
    else if (engine.ended() && !assembler.errors()) {
      engine.reset(assembler);
      setMessage("Restarted: F7 executes the first instruction", Ink::TextDim);
    } else if (prepare()) {
      engine.step();
      stopped();
    }
    engine.unlock();
    refresh();
  }

  void stepOver() {
    engine.lock();
    if (!engine.running() && prepare()) {
      if (engine.machine.setStepOver())
        start(true);
      else {
        engine.step();
        stopped();
      }
    }
    engine.unlock();
    refresh();
  }

  void stepOut() {
    engine.lock();
    if (!engine.running() && prepare()) {
      engine.machine.setStepOut();
      start(true);
    }
    engine.unlock();
    refresh();
  }

  void stepBack() {
    engine.lock();
    if (!engine.running()) {
      engine.stepBack();
      setMessage("", Ink::TextDim);
    }
    engine.unlock();
    m_explainCursor = false;
    refresh();
    markNext(true);
    explain();
  }

  void runToCursor() {
    engine.lock();
    if (!engine.running() && prepare()) {
      int line = m_editor->cursorLine();
      while (line < assembler.linesCount() && !assembler.line(line).code)
        ++line;
      if (line < assembler.linesCount()) {
        engine.machine.setRunTo(assembler.line(line).address);
        start(true);
      }
    }
    engine.unlock();
    refresh();
  }

  void reset() {
    engine.lock();
    engine.reset(assembler);
    updateBreakpointsLocked();
    engine.unlock();
    m_bottom->consoleReset();
    if (compactLayout) {
      restoreSide();
      m_autoSide = true;
      m_monitor->clearDrawn();
      m_sideTabs->set(m_sideTabs->selected(), false);
    }
    m_message.clear();
    refresh();
    markNext(m_wasRunning);
    explain();
  }

  // the execution stopped (engine locked)
  void stopped() {
    auto & machine = engine.machine;
    char b[120];
    m_explainCursor = false;
    switch (engine.reason()) {
      case StopReason::Breakpoint:
        setMessage("Stopped at a breakpoint. F5 goes on", Ink::Amber);
        break;
      case StopReason::Finished:
        snprintf(b, sizeof(b), "End of the program: %u instructions, %u clock cycles", (unsigned) machine.instructions(), (unsigned) machine.cycles());
        setMessage(b, Ink::Accent);
        break;
      case StopReason::Halted:
        setMessage(machine.message()[0] ? machine.message() : "CPU halted", Ink::Amber);
        break;
      case StopReason::Fault:
        setMessage(machine.message(), Ink::Red);
        break;
      default:
        setMessage("", Ink::TextDim);
        break;
    }
  }

  // line of the next instruction
  void markNext(bool move) {
    engine.lock();
    uint32_t const pc = engine.machine.programCounter();
    bool const ended  = engine.ended();
    engine.unlock();
    int const line = ended ? -1 : assembler.lineAt(pc);
    int const old  = m_editor->markedLine();
    if (line != old) {
      m_editor->setMarkedLine(line);
      // the margin of the two lines too (arrow)
      if (old >= 0)
        m_editor->repaintMargin(old, old);
    }
    if (move && line >= 0 && line != m_editor->cursorLine()) {
      m_moving = true;
      m_editor->setCursor(line, 0);
      m_moving = false;
    }
  }

  // called 20 times per second and after every command
  void refresh() {
    if (m_pending && esp_timer_get_time() - m_changeTime > 150000)
      programChanged();
    engine.lock();
    bool const running = engine.running();
    bool const slow    = engine.slow();
    bool const stop    = m_wasRunning && !running;
    if (stop)
      stopped();
    auto & machine = engine.machine;
    m_toolBar->update(engine, engine.ended());
    m_registers->update(machine, slow, running);
    m_stack->update(machine, assembler);
    m_monitor->update(engine);
    m_bottom->update(machine, slow, running);
    m_keys->update(running);
    uint64_t const instructions = machine.instructions();
    engine.unlock();
    if (compactLayout)
      updateSide(running);

    if (m_bottom->follow() != settings.follow) {
      settings.follow = m_bottom->follow();
      settings.save();
    }

    if (stop) {
      m_wasRunning = false;
      m_editor->codeEditorProps().readOnly = false;
      if (programFocused())
        setFocusedWindow(m_editor);
    }
    if (instructions != m_shown || stop) {
      m_shown = instructions;
      if (running && !slow)
        m_editor->setMarkedLine(-1);
      else
        markNext(instructions != 0);
      if (instructions)
        m_explainCursor = false;
      explain();
    }
  }
  uint64_t m_shown = 0;

  ////////////////////////////////////////////////////////////////////////////////////
  // explanations

  void setMessage(char const * text, Ink color) {
    m_message      = text;
    m_messageColor = color;
  }

  void setHint(char const * text) {
    if (m_hint != text) {
      m_hint = text;
      explain();
    }
  }

  void explain() {
    int const line = m_explainCursor ? m_editor->cursorLine() : m_editor->markedLine();
    char b[160] = "";
    char const * label = m_explainCursor ? "HELP" : "NEXT";
    if (line >= 0 && line < m_editor->lineCount())
      if (auto ins = Assembler::lineInstruction(m_cpu, m_editor->line(line), m_editor->lineLength(line)))
        snprintf(b, sizeof(b), "%s: %s", ins->name, ins->text);
    engine.lock();
    bool const fast = engine.running() && !engine.slow();
    engine.unlock();
    m_info->set(0, b[0] ? label : "", fast ? "" : b, Ink::Text);

    // second line: error of the line, flags of the instruction, or what the last one did
    char const * error = m_explainCursor && line < assembler.linesCount() ? assembler.line(line).error : nullptr;
    if (error)
      m_info->set(1, line == m_typedLine ? "" : "ERROR", error, line == m_typedLine ? Ink::Amber : Ink::Red);
    else if (m_explainCursor) {
      b[0] = 0;
      if (line < m_editor->lineCount())
        if (auto ins = Assembler::lineInstruction(m_cpu, m_editor->line(line), m_editor->lineLength(line)))
          if (ins->flags[0])
            snprintf(b, sizeof(b), "%s", ins->flags);
      m_info->set(1, b[0] ? "FLAGS" : "", b, Ink::Text);
    } else {
      describeChanges(b, sizeof(b));
      m_info->set(1, b[0] ? "DID" : "", fast ? "" : b, Ink::Accent);
    }

    if (!m_hint.empty())
      m_info->set(2, "", m_hint.c_str(), Ink::Text);
    else if (!m_message.empty())
      m_info->set(2, "", m_message.c_str(), m_messageColor);
    else if (assembler.errors()) {
      snprintf(b, sizeof(b), "%d %s, the first at line %d", assembler.errors(), assembler.errors() == 1 ? "error" : "errors", assembler.firstError() + 1);
      m_info->set(2, "", b, Ink::Amber);
    } else {
      snprintf(b, sizeof(b), "Line %d of %d - %d bytes", m_editor->cursorLine() + 1, m_editor->lineCount(), assembler.codeSize());
      m_info->set(2, "", b, Ink::TextDim);
    }
  }

  // registers, flags and memory changed by the last instruction
  void describeChanges(char * buffer, int size) {
    buffer[0] = 0;
    engine.lock();
    auto & machine = engine.machine;
    if (machine.instructions() && machine.historySize()) {
      uint32_t now[Machine::MaxRegisters];
      machine.getRegisters(now);
      auto before = machine.previousRegisters();
      int n = 0;
      auto add = [&](char const * format, auto... args) {
        if (n < size - 24)
          n += snprintf(buffer + n, size - n, format, args...);
      };
      int const flags = Machine::registerIndex(m_cpu, RegisterKind::Flags);
      for (int i = 0; i < Machine::registersCount(m_cpu); ++i) {
        auto const & info = Machine::registerInfo(m_cpu, i);
        if (now[i] != before[i] && i != flags && info.kind != RegisterKind::PC && strcmp(info.name, "R") != 0 && strcmp(info.name, "SSP") != 0)
          add("%s %0*X>%0*X  ", info.name, (info.bits + 3) / 4, (unsigned) before[i], (info.bits + 3) / 4, (unsigned) now[i]);
      }
      int count = 0;
      for (auto const & c : machine.changes())
        if (c.address != DeviceTICKS && c.address != DeviceRND && ++count <= 4)
          add("[%04X] %02X>%02X  ", (unsigned) c.address, c.oldValue, machine.memory()[c.address]);
      if (count > 4)
        add("+%d bytes  ", count - 4);
      for (int i = 0; i < Machine::flagsCount(m_cpu); ++i) {
        auto const & f = Machine::flagInfo(m_cpu, i);
        if ((now[flags] ^ before[flags]) >> f.bit & 1)
          add("%c=%d ", f.letter, (int) (now[flags] >> f.bit & 1));
      }
      int const written = machine.consoleAdded();
      if (written == 1) {
        int const c = (uint8_t) machine.console().back();
        if (c > 32)
          add("console '%c' ", c);
        else
          add("console %d ", c);
      } else if (written > 1)
        add("console %d characters ", written);
      if (n == 0)
        strcpy(buffer, "nothing changed but the program counter");
    }
    engine.unlock();
  }

  void updateHeader() {
    char const * name = strrchr(m_fileName, '/');
    m_header->set(name ? name + 1 : m_fileName, m_editor->modified());
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // changes to the machine

  void setRegister(int index, uint32_t value) {
    engine.lock();
    if (!engine.running())
      engine.machine.setRegister(index, value);
    engine.unlock();
    refresh();
    markNext(false);
  }

  bool parseNumber(char const * s, uint32_t * value) {
    // hexadecimal, or a name of the program
    for (auto const & sym : assembler.symbols())
      if (strcasecmp(sym.name, s) == 0) {
        *value = sym.value;
        return true;
      }
    while (*s == ' ' || *s == '$')
      ++s;
    char * end;
    *value = strtoul(s, &end, 16);
    return end != s && (*end == 0 || *end == 'h' || *end == 'H');
  }

  void editRegister(int index) {
    auto const & info = Machine::registerInfo(m_cpu, index);
    if (info.readOnly)
      return;
    char b[32], title[48];
    snprintf(b, sizeof(b), "%0*X", (info.bits + 3) / 4, (unsigned) m_registers->value(index));
    snprintf(title, sizeof(title), "Register %s", info.name);
    uint32_t v;
    if (inputBox(title, "Value (hexadecimal)", b, sizeof(b), "OK", "Cancel") == uiMessageBoxResult::ButtonOK && parseNumber(b, &v))
      setRegister(index, info.bits < 32 ? v & ((1u << info.bits) - 1) : v);
    setFocusedWindow(m_editor);
  }

  void goToAddress() {
    char b[32] = "";
    uint32_t v;
    if (inputBox("Memory", "Address (hexadecimal) or label", b, sizeof(b), "OK", "Cancel") == uiMessageBoxResult::ButtonOK && parseNumber(b, &v)) {
      m_bottom->showAddress(v, true);
      setFocusedWindow(m_bottom);
    } else
      setFocusedWindow(m_editor);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // CPU

  void setCPU(CPUType cpu, bool force = false) {
    if (cpu == m_cpu && !force)
      return;
    pause();
    if (!force) {
      // the program of the old CPU is kept until the application ends
      auto & d = m_documents[(int) m_cpu];
      char * text = m_editor->getText();
      d.valid    = text != nullptr;
      d.text     = text ? text : "";
      free(text);
      d.fileName = m_fileName;
      d.modified = m_editor->modified();
      d.line     = m_editor->cursorLine();
      d.column   = m_editor->cursorColumn();
      d.breakpoints.clear();
      for (int i = 0; i < m_editor->lineCount(); ++i)
        if (m_editor->lineTag(i))
          d.breakpoints.push_back(i);
    }
    selectCPU(cpu);
    auto & d = m_documents[(int) cpu];
    m_moving = true;
    if (d.valid) {
      strlcpy(m_fileName, d.fileName.c_str(), sizeof(m_fileName));
      m_editor->setText(d.text.c_str());
      m_editor->setModified(d.modified);
      m_editor->setCursor(d.line, d.column);
      for (int line : d.breakpoints)
        if (line < m_editor->lineCount())
          m_editor->setLineTag(line, 1);
      d = Document();
    } else {
      for (auto const & e : Examples)
        if (e.cpu == cpu) {
          setExample(e);
          break;
        }
    }
    m_moving = false;
    programLoaded();
  }

  // registers and memory panels for a CPU, the text doesn't change
  void selectCPU(CPUType cpu) {
    m_cpu = cpu;
    settings.cpu = (int) cpu;
    settings.save();
    engine.lock();
    engine.pause();
    engine.machine.setCPU(cpu);
    engine.unlock();
    m_registers->setCPU(cpu);
    m_stack->setCPU(cpu);
    m_bottom->setCPU(cpu);
  }

  void setExample(ExampleProgram const & e) {
    snprintf(m_fileName, sizeof(m_fileName), "%s/%s_%s", SDCARD_MOUNT_PATH, cpuInfo(e.cpu).id, e.fileName);
    m_editor->setText(e.source);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // keys

  void onKey(uiKeyEventInfo const & key) {
    int const letter = (key.VK >= fabgl::VK_a && key.VK <= fabgl::VK_z) ? 'a' + key.VK - fabgl::VK_a :
                       ((key.VK >= fabgl::VK_A && key.VK <= fabgl::VK_Z) ? 'a' + key.VK - fabgl::VK_A : 0);
    if (key.CTRL && !key.RALT) {
      switch (letter) {
        case 's': saveFile(false); return;
        case 'o': openFile();      return;
        case 'n': newFile();       return;
        case 'f': find(true);      return;
        default: break;
      }
      switch (key.VK) {
        case fabgl::VK_PLUS:
        case fabgl::VK_EQUALS:
        case fabgl::VK_KP_PLUS:  setSpeed(settings.speed + 1); return;
        case fabgl::VK_MINUS:
        case fabgl::VK_UNDERSCORE:
        case fabgl::VK_KP_MINUS: setSpeed(settings.speed - 1); return;
        default: break;
      }
    }
    if (key.VK >= fabgl::VK_F1 && key.VK <= fabgl::VK_F12)
      flushChanges();
    switch (key.VK) {
      case fabgl::VK_F1:
      {
        // on an instruction: its description
        int const line = m_editor->cursorLine();
        auto ins = Assembler::lineInstruction(m_cpu, m_editor->line(line), m_editor->lineLength(line));
        showHelp(ins && focusedWindow() == m_editor ? ins->name : nullptr);
        return;
      }
      case fabgl::VK_F2:  reset();                                     return;
      case fabgl::VK_F3:  find(false);                                 return;
      case fabgl::VK_F4:  showExamples();                              return;
      case fabgl::VK_F5:  runOrPause();                                return;
      case fabgl::VK_F6:  runToCursor();                               return;
      case fabgl::VK_F7:  key.SHIFT ? stepBack() : step();             return;
      case fabgl::VK_F8:  key.SHIFT ? stepOut() : stepOver();          return;
      case fabgl::VK_F9:  toggleBreakpoint(m_editor->cursorLine());    return;
      case fabgl::VK_F11: m_bottom->setTab((Tab) (((int) m_bottom->tab() + 1) % 4)); return;
      case fabgl::VK_F12:
      {
        auto w = focusedWindow();
        if (compactLayout) {
          // editor, memory, display, registers with the editor
          if (w == m_bottom)
            selectSide(1);
          else if (w != m_editor)
            selectSide(0);
        }
        setFocusedWindow(w == m_editor ? (uiWindow *) m_bottom : (w == m_bottom ? (uiWindow *) m_monitor : (uiWindow *) m_editor));
        return;
      }
      default: break;
    }
    if (focusedWindow() == m_bottom)
      m_bottom->key(key);
    else if (programFocused() && !key.CTRL) {
      int code = key.ASCII;
      switch (key.VK) {
        case fabgl::VK_UP:    code = 128; break;
        case fabgl::VK_DOWN:  code = 129; break;
        case fabgl::VK_LEFT:  code = 130; break;
        case fabgl::VK_RIGHT: code = 131; break;
        default: break;
      }
      if (code) {
        engine.lock();
        engine.machine.pressKey(code);
        engine.unlock();
      }
    }
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // files

  // false = cancel
  bool confirmDiscard() {
    pause();
    if (!m_editor->modified())
      return true;
    auto r = messageBox("CPU Simulator", "The program has been changed. Save it?", "Yes", "No", "Cancel", uiMessageBoxIcon::Question);
    setFocusedWindow(m_editor);
    if (r == uiMessageBoxResult::Button1)
      return saveFile(false);
    return r == uiMessageBoxResult::Button2;
  }

  void showError(char const * text) {
    messageBox("CPU Simulator", text, "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
    setFocusedWindow(m_editor);
  }

  bool loadFile(char const * path) {
    if (!FileBrowser::hasExtension(path, ProgramExtension))
      return false;
    FILE * f = fopen(path, "rb");
    if (!f)
      return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * text = size < 256 * 1024 ? (char *) malloc(size + 1) : nullptr;
    if (!text) {
      fclose(f);
      return false;
    }
    size = fread(text, 1, size, f);
    text[size] = 0;
    fclose(f);
    // the CPU directive selects the CPU
    CPUType cpu = m_cpu;
    Assembler::programCPU(text, &cpu);
    selectCPU(cpu);
    strlcpy(m_fileName, path, sizeof(m_fileName));
    m_moving = true;
    m_editor->setText(text);
    m_moving = false;
    free(text);
    preferences.putString("file", m_fileName);
    programLoaded();
    return true;
  }

  bool writeFile(char const * path) {
    char * text = m_editor->getText();
    FILE * f = fopen(path, "wb");
    bool ok = text && f && fwrite(text, 1, strlen(text), f) == strlen(text);
    if (f) {
      if (ok && text[0] && text[strlen(text) - 1] != '\n' && fputc('\n', f) == EOF)
        ok = false;
      if (fclose(f) != 0)
        ok = false;
    }
    free(text);
    if (!ok) {
      showError("Unable to save the file (is the SD card inserted?)");
      return false;
    }
    strlcpy(m_fileName, path, sizeof(m_fileName));
    preferences.putString("file", m_fileName);
    m_editor->setModified(false);
    updateHeader();
    setMessage("Saved", Ink::TextDim);
    explain();
    return true;
  }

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

  int dialogHeight(int height)          { return imin(height, rootWindow()->size().height - 8); }

  bool saveFile(bool ask) {
    // a program not on the SD card yet (example, new): the name must be confirmed
    char saved[160] = "";
    preferences.getString("file", saved, sizeof(saved));
    if (!ask && strcmp(saved, m_fileName) == 0)
      return writeFile(m_fileName);
    char dir[128], name[64];
    splitPath(dir, sizeof(dir), name, sizeof(name));
    auto r = fileDialog("Save program", dir, sizeof(dir), name, sizeof(name), "Save", "Cancel", 320, dialogHeight(320), ProgramExtension);
    setFocusedWindow(m_editor);
    if (r != uiMessageBoxResult::ButtonOK || !name[0])
      return false;
    if (!FileBrowser::hasExtension(name, ProgramExtension))
      strlcat(name, ".asm", sizeof(name));
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return writeFile(path);
  }

  void openFile() {
    if (!confirmDiscard())
      return;
    char dir[128], name[64];
    splitPath(dir, sizeof(dir), name, sizeof(name));
    auto r = fileDialog("Open program", dir, sizeof(dir), name, sizeof(name), "Open", "Cancel", 320, dialogHeight(320), ProgramExtension);
    setFocusedWindow(m_editor);
    if (r != uiMessageBoxResult::ButtonOK || !name[0])
      return;
    if (!strchr(name, '.'))
      strlcat(name, ".asm", sizeof(name));
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    if (!loadFile(path))
      showError("Unable to open the file (only .ASM files)");
  }

  void newFile() {
    if (!confirmDiscard())
      return;
    snprintf(m_fileName, sizeof(m_fileName), "%s/untitled.asm", SDCARD_MOUNT_PATH);
    char b[64];
    snprintf(b, sizeof(b), "; \n        CPU %s\n\nstart:  ", cpuInfo(m_cpu).id);
    m_moving = true;
    m_editor->setText(b);
    m_editor->setCursor(3, 8);
    m_moving = false;
    programLoaded();
  }

  void find(bool ask) {
    if (ask || !m_findText[0]) {
      auto r = inputBox("Find", "Text to find", m_findText, sizeof(m_findText), "Find", "Cancel");
      setFocusedWindow(m_editor);
      if (r != uiMessageBoxResult::ButtonOK || !m_findText[0])
        return;
    }
    setMessage(m_editor->find(m_findText) ? "F3 finds the next one" : "Text not found", Ink::TextDim);
    explain();
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // dialogs

  // list with OK and Cancel, returns the item or -1
  int choose(char const * title, std::vector<std::string> const & items, std::function<char const *(int)> describe, int selected) {
    int const descH = describe ? 24 : 0;
    constexpr int BW = 80, BH = 24, PanelH = 38;
    int const listH = imin(dialogHeight(456) - descH - PanelH - 50, (int) items.size() * 18 + 4);
    auto frame = new uiFrame(rootWindow(), title, UIWINDOW_PARENTCENTER, Size(420, listH + descH + PanelH + 50), false, fabgl::uiThemeStyle::Dialog);
    frame->frameProps().resizeable        = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    Point const cp = frame->clientPos();
    Size  const cs = frame->clientSize();
    auto list = new uiListBox(frame, Point(cp.X + 8, cp.Y + 8), Size(cs.width - 16, cs.height - 16 - descH - PanelH));
    for (auto const & s : items)
      list->items().append(s.c_str());
    list->selectItem(selected);
    uiLabel * desc = nullptr;
    if (describe) {
      desc = new uiLabel(frame, describe(selected), Point(cp.X + 10, cp.Y + cs.height - PanelH - descH - 4), Size(cs.width - 20, 18));
      desc->labelStyle().textColor = ink(Ink::Accent);
      desc->labelStyle().textFont  = &fabgl::FONT_8x14;
    }
    list->onChange = [&]() {
      int const s = list->firstSelectedItem();
      if (s >= 0 && desc) {
        desc->setText(describe(s));
        desc->update();
      }
    };
    list->onDblClick = [&]() { frame->exitModal(1); };
    auto panel = new uiPanel(frame, Point(cp.X, cp.Y + cs.height - PanelH), Size(cs.width, PanelH), true, fabgl::uiThemeStyle::DialogFooter);
    auto ok = new uiButton(panel, "OK", Point(cs.width - 2 * BW - 16, 7), Size(BW, BH));
    ok->onClick = [&]() { frame->exitModal(1); };
    auto cancel = new uiButton(panel, "Cancel", Point(cs.width - BW - 8, 7), Size(BW, BH));
    cancel->onClick = [&]() { frame->exitModal(0); };
    ok->buttonStyle().textFont = cancel->buttonStyle().textFont = &fabgl::FONT_8x14;
    frame->onKeyUp = [&](uiKeyEventInfo const & key) {
      if (key.VK == fabgl::VK_RETURN || key.VK == fabgl::VK_KP_ENTER)
        frame->exitModal(1);
      else if (key.VK == fabgl::VK_ESCAPE)
        frame->exitModal(0);
    };
    frame->onShow = [&]() { setFocusedWindow(list); };
    int const r = showModalWindow(frame);
    int const s = list->firstSelectedItem();
    destroyWindow(frame);
    setFocusedWindow(m_editor);
    return r == 1 ? s : -1;
  }

  void showExamples() {
    pause();
    std::vector<int> index;
    std::vector<std::string> names;
    for (int i = 0; i < ExamplesCount; ++i)
      if (Examples[i].cpu == m_cpu) {
        index.push_back(i);
        names.push_back(std::to_string(names.size() + 1) + "  " + Examples[i].title);
      }
    char title[48];
    snprintf(title, sizeof(title), "Examples - %s", cpuInfo(m_cpu).name);
    int const r = choose(title, names, [&](int i) { return Examples[index[i]].description; }, 0);
    if (r < 0 || !confirmDiscard())
      return;
    m_moving = true;
    setExample(Examples[index[r]]);
    m_moving = false;
    programLoaded();
  }

  // help. nullptr = first topic, otherwise the instruction set at an instruction ("" = from the first one)
  void showHelp(char const * instructionName) {
    pause();
    std::vector<std::string> titles, texts;
    char const * p = HelpGeneral;
    while (*p) {
      char const * eol  = strchr(p, '\n');
      char const * next = strstr(eol, "\n== ");
      titles.push_back(std::string(p + 3, eol));
      texts.push_back(next ? std::string(eol + 1, next) : std::string(eol + 1));
      p = next ? next + 1 : "";
    }
    // the CPU
    std::string cpuText;
    switch (m_cpu) {
      case CPUType::MOS6502:  cpuText = Help6502; break;
      case CPUType::MOS65C02: cpuText = std::string(Help6502) + Help65C02; break;
      case CPUType::I8080:    cpuText = Help8080; break;
      case CPUType::Z80:      cpuText = HelpZ80; break;
      case CPUType::I8086:    cpuText = Help8086; break;
      case CPUType::I80286:   cpuText = std::string(Help8086) + Help80286; break;
      case CPUType::MC68000:  cpuText = Help68000; break;
    }
    cpuText += "\nFlags:\n";
    for (int i = 0; i < Machine::flagsCount(m_cpu); ++i) {
      auto const & f = Machine::flagInfo(m_cpu, i);
      cpuText += std::string(1, f.letter) + "  " + f.name + "\n";
    }
    titles.push_back(std::string(cpuInfo(m_cpu).id) + " programming");
    texts.push_back(cpuText);
    // instruction set
    std::string set;
    int targetLine = 0;
    char b[160];
    for (int i = 0; i < instructionsCount(m_cpu); ++i) {
      auto const & ins = instruction(m_cpu, i);
      if (instructionName && strcmp(ins.name, instructionName) == 0)
        targetLine = i;
      snprintf(b, sizeof(b), " %-7s %-10s %s\n", ins.name, ins.flags, ins.text);
      set += b;
    }
    titles.push_back(std::string(cpuInfo(m_cpu).id) + " instructions");
    texts.push_back(set);

    Size const ss = rootWindow()->size();
    auto frame = new uiFrame(rootWindow(), "Help", Point(4, 4), Size(ss.width - 8, ss.height - 8), false, fabgl::uiThemeStyle::Dialog);
    frame->frameProps().resizeable        = false;
    frame->frameProps().moveable          = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    Point const cp = frame->clientPos();
    Size  const cs = frame->clientSize();
    int const ListH = (compactLayout ? 3 : 6) * 18 + 4;
    auto list = new uiListBox(frame, Point(cp.X + 6, cp.Y + 6), Size(cs.width - 12, ListH));
    for (auto const & t : titles)
      list->items().append(t.c_str());
    auto text = new uiCodeEditor(frame, nullptr, Point(cp.X + 6, cp.Y + 12 + ListH), Size(cs.width - 12, cs.height - ListH - 18));
    text->codeEditorStyle().textFont        = &fabgl::FONT_6x12;
    text->codeEditorProps().readOnly        = true;
    text->codeEditorProps().showLineNumbers = false;
    text->codeEditorProps().showHScrollBar  = compactLayout;
    int const setIndex = (int) titles.size() - 1;
    text->onHighlight = [&](char const * line, int length, uint8_t * classes) {
      if (list->firstSelectedItem() == setIndex) {
        // name and flags
        for (int i = 0; i < length; ++i)
          classes[i] = i < 9 ? ClassKeyword : (i < 20 ? ClassDirective : ClassText);
      } else if (length > 0 && (line[0] == ' ' || strstr(line, " EQU ") || strstr(line, " DB ") || strstr(line, " DS ")))
        Assembler::highlight(m_cpu, line, length, classes);
      else
        memset(classes, ClassText, length);
    };
    int const first = instructionName ? setIndex : 0;
    list->selectItem(first);
    text->setText(texts[first].c_str());
    list->onChange = [&]() {
      int const s = list->firstSelectedItem();
      if (s >= 0)
        text->setText(texts[s].c_str());
    };
    // on key down: the release of the F1 that opened the window must not close it
    frame->onKeyDown = [&](uiKeyEventInfo const & key) {
      if (key.VK == fabgl::VK_ESCAPE || key.VK == fabgl::VK_F1)
        frame->exitModal(0);
    };
    frame->onShow = [&]() {
      if (instructionName) {
        setFocusedWindow(text);
        // some lines below too
        text->setCursor(imin(targetLine + 12, text->lineCount() - 1), 0);
        text->setCursor(targetLine, 0);
        text->setMarkedLine(targetLine);
      } else
        setFocusedWindow(list);
    };
    showModalWindow(frame);
    destroyWindow(frame);
    setFocusedWindow(m_editor);
  }

} app;


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


extern "C" void app_main()
{
  preferences.begin("CPUSimulator", false);
  settings.load();

  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::CreateVirtualKeysQueue);
  settings.applyKeyboard();

  bool const psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 1536 * 1024;
  // the PSRAM can't be read while the flash is accessed: storage mounted before the video
  FileBrowser::mountSDCard(false, SDCARD_MOUNT_PATH);
  if (psram)
    DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  #if FABGL_DISPLAY16_IS_TFT
  fabgl::beginDisplay16(&DisplayController, nullptr);      // the whole panel
  #else
  fabgl::beginDisplay16(&DisplayController, psram ? VGA_640x480_60Hz : VGA_400x300_60Hz);
  #endif
  compactLayout = DisplayController.getViewPortWidth() < 640;
  theme.setupPalette(&DisplayController);

  if (!psram || !assembler.begin() || !engine.begin()) {
    Canvas cv(&DisplayController);
    cv.setBrushColor(ink(Ink::Black));
    cv.clear();
    cv.setPenColor(ink(Ink::White));
    cv.drawText(&fabgl::FONT_8x14, 20, 20, "The CPU Simulator needs a board with PSRAM");
    vTaskDelay(portMAX_DELAY);
  }
  theme.setScheme(&DisplayController, settings.scheme);

  printf("CPU Simulator: screen %dx%d, internal RAM free %u (largest %u), PSRAM free %u\n", DisplayController.getViewPortWidth(),
         DisplayController.getViewPortHeight(), (unsigned) heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
         (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL), (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  app.run(&DisplayController);
}
