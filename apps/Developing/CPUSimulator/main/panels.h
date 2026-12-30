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


// Panels of the main window. Each one keeps a copy of what it shows: update() compares it with the machine and repaints
// only the differences. update() is called with the engine locked


#pragma once


#include <functional>
#include <string>
#include <vector>

#include "engine.h"
#include "look.h"


// Value of a number in the notation of the CPU: 1Fh, $1F
void hexNumber(CPUType cpu, char * buffer, int size, uint32_t value, int digits);


enum class ToolButton { CPU, Reset, Back, Step, Over, Out, Run, Slower, Faster, None };

class ToolBar : public View {
public:
  ToolBar(uiWindow * parent, Rect const & rect);
  std::function<void(ToolButton)> onClick;
  std::function<void(int)>        onSpeed;
  void update(Engine & engine, bool ended);
protected:
  void paint(Rect const & clip) override;
  void mouseDown(int x, int y, int button) override;
  void mouseUp(int x, int y) override;
  void mouseMove(int x, int y) override;
  void mouseLeave() override;
  void wheel(int delta) override;
private:
  Rect rectOf(ToolButton b);
  ToolButton at(int x, int y);
  void setHover(ToolButton b);
  void paintButton(ToolButton b);
  void paintSpeed();
  void paintState();
  Rect speedRect();
  Rect stateRect();
  CPUType    m_cpu;
  bool       m_running;
  bool       m_canBack;
  int        m_speed;
  int        m_state;       // StateNames
  ToolButton m_hover;
  ToolButton m_down;
};


// Registers, flags and bits of the selected register
class RegistersPanel : public View {
public:
  RegistersPanel(uiWindow * parent, Rect const & rect);
  std::function<void(int, uint32_t)> onChange;     // register, new value
  std::function<void(int)>           onEdit;       // double click on a register
  void setCPU(CPUType cpu);
  void update(Machine & machine, bool slow, bool running);
  uint32_t value(int index) const                  { return m_values[index]; }
  int selected() const                             { return m_selected; }
  std::function<void(char const *)> onHint;        // text about the item under the mouse
protected:
  void paint(Rect const & clip) override;
  void mouseDown(int x, int y, int button) override;
  void mouseMove(int x, int y) override;
  void mouseLeave() override;
  void doubleClick(int x, int y) override;
private:
  // compact: no title (there are the tabs), flags without their digits
  int const RegistersY = compactLayout ? 1 : 14;
  int const RegistersH = compactLayout ? 98 : 120;
  int const FlagsY     = compactLayout ? 100 : 138;
  int const BitsY      = compactLayout ? 117 : 168;
  void select(int index);
  int  rows() const                                { return (m_count + 1) / 2; }
  int  rowHeight() const                           { return std::min(20, RegistersH / rows()); }
  bool alwaysChanging(int index);
  Rect registerRect(int index);
  Rect flagRect(int index);
  Rect bitRect(int bit);
  int  registerAt(int x, int y);
  int  flagAt(int x, int y);
  int  bitAt(int x, int y);
  void paintRegister(int index);
  void paintFlag(int index);
  void paintBits();
  CPUType  m_cpu;
  int      m_count;
  int      m_flagsCount;
  int      m_flagsRegister;
  int      m_selected;
  uint32_t m_values[Machine::MaxRegisters];
  uint32_t m_changed;            // bit = register
  uint32_t m_changedFlags;       // bits of the flags register
};


class StackPanel : public View {
public:
  StackPanel(uiWindow * parent, Rect const & rect);
  void setCPU(CPUType cpu)                         { m_cpu = cpu; m_valid = false; repaint(); }
  void update(Machine & machine, Assembler const & program);
protected:
  void paint(Rect const & clip) override;
private:
  static constexpr int MaxRows = 7;
  int const Rows      = compactLayout ? 7 : 6;
  int const RowHeight = compactLayout ? 9 : 10;
  struct Row {
    uint32_t address;
    uint32_t value;
    char     label[14];
    bool     used;
    bool operator==(Row const & o) const           { return address == o.address && value == o.value && used == o.used && strcmp(label, o.label) == 0; }
  };
  CPUType m_cpu;
  bool    m_valid;
  Row     m_rows[MaxRows];
};


// Display, leds and counters
class MonitorPanel : public View {
public:
  MonitorPanel(uiWindow * parent, Rect const & rect);
  ~MonitorPanel();
  void update(Engine & engine);
  bool drawn() const                               { return m_drawn; }     // the program wrote to the display
  void clearDrawn()                                { m_drawn = false; }
protected:
  void paint(Rect const & clip) override;
  void mouseDown(int x, int y, int button) override;
private:
  static constexpr int Scale = 4;
  static constexpr int Side  = ScreenSize * Scale;
  void renderRow(int row);
  void paintInfo();
  uint8_t    m_screen[ScreenSize * ScreenSize];
  uint8_t *  m_pixels;           // RGBA2222
  Bitmap *   m_bitmaps[ScreenSize];
  uint8_t    m_colors[16][2];
  uint8_t    m_leds;
  uint8_t    m_key;
  uint8_t    m_timer;
  uint64_t   m_instructions;
  uint64_t   m_cycles;
  uint32_t   m_kHz;              // measured
  uint64_t   m_measureCycles;
  int64_t    m_measureTime;
  bool       m_drawn;
};


// Compact layout: selects what is shown on the right, registers or simulated display
class SideTabs : public View {
public:
  SideTabs(uiWindow * parent, Rect const & rect) : View(parent, rect), m_selected(0), m_new(false) { }
  std::function<void(int)> onSelect;
  void set(int selected, bool newPicture);
  int  selected() const                            { return m_selected; }
protected:
  void paint(Rect const & clip) override;
  void mouseDown(int x, int y, int button) override;
private:
  int  m_selected;
  bool m_new;            // the display has something new
};


enum class Tab { Memory, Console, Labels, Trace };

// What the bottom panel needs to know about the program
struct ProgramText {
  Assembler const * assembler;
  std::function<char const *(int line, int * length)> line;
};

class BottomPanel : public View {
public:
  BottomPanel(uiWindow * parent, Rect const & rect, ProgramText const & program);
  std::function<void(uint32_t, uint8_t)> onPoke;
  std::function<void()>                  onGoTo;
  void setCPU(CPUType cpu);
  void setTab(Tab tab);
  Tab  tab() const                                 { return m_tab; }
  void showAddress(uint32_t address, bool cursor);
  void update(Machine & machine, bool slow, bool running);
  void programChanged();
  bool key(uiKeyEventInfo const & key);            // true = used
  void setFollow(bool value)                       { m_follow = value; repaint(); }
  bool follow() const                              { return m_follow; }
  void consoleReset()                              { m_autoConsole = true; }
  std::function<void(char const *)> onHint;
protected:
  void paint(Rect const & clip) override;
  void mouseDown(int x, int y, int button) override;
  void wheel(int delta) override;
private:
  static constexpr int MaxRows   = 12;
  static constexpr int RowHeight = 9;
  static constexpr int Top       = 14;
  static constexpr int BytesX    = 40;
  static constexpr int ASCIIX    = BytesX + 16 * 17 + 10;
  int Rows;                                        // the ones that fit
  static int byteX(int column)                     { return BytesX + column * 17 + (column >= 8 ? 4 : 0); }
  static int charX(int column)                     { return ASCIIX + column * 6; }
  int  memoryCell(int x, int y);                   // -1 = none
  void scroll(int lines);
  void setCursor(uint32_t address);
  void paintTabs();
  void paintMemory(Rect const & clip);
  void paintConsole();
  void paintLabels();
  void paintTrace();
  void refill();
  Rect tabRect(int tab);
  Rect goToRect()                                  { return Rect(width() - 136, 0, width() - 81, 12); }
  Rect followRect()                                { return Rect(width() - 74, 0, width() - 1, 12); }

  ProgramText          m_program;
  CPUType              m_cpu;
  Tab                  m_tab;
  // memory
  uint32_t             m_size;
  uint32_t             m_address;                  // first row
  uint32_t             m_cursor;
  bool                 m_highNibble;
  bool                 m_follow;
  bool                 m_reload;
  uint8_t              m_bytes[MaxRows * 16];
  uint8_t              m_marks[MaxRows * 16];         // bit 0 = changed, 1 = next instruction, 2 = top of the stack
  BigVector<uint32_t> m_changed;                 // sorted addresses
  // console
  std::string          m_console;
  uint32_t             m_consoleVersion;
  bool                 m_autoConsole;              // shows the console when the program writes to it
  bool                 m_consoleNew;
  // labels
  struct Label { char name[20]; uint32_t value; bool label; uint8_t bytes[4]; };
  std::vector<Label>   m_labels;
  int                  m_firstLabel;
  // trace
  uint32_t             m_trace[MaxRows];
  int                  m_traceCount;
  uint64_t             m_traceInstructions;
};


// Explains the next instruction, what the last one did and the errors
class InfoPanel : public View {
public:
  InfoPanel(uiWindow * parent, Rect const & rect) : View(parent, rect), m_colors { Ink::Text, Ink::Text, Ink::TextDim } { }
  void set(int line, char const * label, char const * text, Ink color);
protected:
  void paint(Rect const & clip) override;
private:
  std::string m_labels[3];
  std::string m_text[3];
  Ink         m_colors[3];
};


// Name of the application and of the program, on the right of the menu
class HeaderPanel : public View {
public:
  HeaderPanel(uiWindow * parent, Rect const & rect) : View(parent, rect) { }
  void set(char const * name, bool modified);
protected:
  void paint(Rect const & clip) override;
private:
  char m_name[40] = "";
};


// Last line: keys. Clicks work too
class KeysPanel : public View {
public:
  KeysPanel(uiWindow * parent, Rect const & rect) : View(parent, rect), m_running(false) { }
  std::function<void(VirtualKey)> onKey;
  void update(bool running);
protected:
  void paint(Rect const & clip) override;
  void mouseDown(int x, int y, int button) override;
private:
  bool m_running;
};
