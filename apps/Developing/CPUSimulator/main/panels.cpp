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
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"

#include "panels.h"


using fabgl::FONT_6x8;
using fabgl::FONT_8x8;
using fabgl::FONT_8x14;
using fabgl::FONT_6x10;


void hexNumber(CPUType cpu, char * buffer, int size, uint32_t value, int digits)
{
  auto const & info = cpuInfo(cpu);
  snprintf(buffer, size, "%s%0*X%s", info.hexPrefix, digits, (unsigned) value, info.hexSuffix);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ToolBar

enum { StateReady, StateRunning, StateWaiting, StateBreak, StateDone, StateHalted, StateError, StatePaused };
static char const * const StateNames[] = { "READY", "RUN", "WAIT INT", "BREAK", "DONE", "HALTED", "ERROR", "PAUSE" };

static constexpr int ButtonsCount = 9;
static char const * const ButtonNames[ButtonsCount] = { "", "RESET", "BACK", "STEP", "OVER", "OUT", "RUN", "", "" };

struct ToolBarLayout {
  struct { int x, w; } buttons[ButtonsCount];
  int speedX, speedStep, speedEnd;      // bars
  int stateX;
};

static ToolBarLayout const ToolBarFull = {
  { { 2, 82 }, { 88, 40 }, { 130, 40 }, { 172, 40 }, { 214, 40 }, { 256, 40 }, { 298, 50 }, { 354, 16 }, { 506, 16 } },
  374, 13, 505, 526
};
static ToolBarLayout const ToolBarCompact = {
  { { 1, 72 }, { 75, 35 }, { 112, 35 }, { 149, 35 }, { 186, 35 }, { 223, 35 }, { 260, 37 }, { 300, 13 }, { 398, 13 } },
  316, 8, 397, 412
};

static ToolBarLayout const & toolBarLayout()   { return compactLayout ? ToolBarCompact : ToolBarFull; }


ToolBar::ToolBar(uiWindow * parent, Rect const & rect)
  : View(parent, rect),
    m_cpu(CPUType::MOS6502),
    m_running(false),
    m_canBack(false),
    m_speed(0),
    m_state(StateReady),
    m_hover(ToolButton::None),
    m_down(ToolButton::None)
{
}


Rect ToolBar::rectOf(ToolButton b)
{
  auto const & t = toolBarLayout().buttons[(int) b];
  return Rect(t.x, 2, t.x + t.w - 1, height() - 4);
}


Rect ToolBar::speedRect()    { return Rect(toolBarLayout().speedX, 0, toolBarLayout().speedEnd, height() - 1); }
Rect ToolBar::stateRect()    { return Rect(toolBarLayout().stateX, 0, width() - 1, height() - 1); }


ToolButton ToolBar::at(int x, int y)
{
  for (int i = 0; i < ButtonsCount; ++i)
    if (hit(rectOf((ToolButton) i), x, y))
      return (ToolButton) i;
  return ToolButton::None;
}


void ToolBar::setHover(ToolButton b)
{
  if (b != m_hover) {
    auto old = m_hover;
    m_hover = b;
    for (auto t : { old, b })
      if (t != ToolButton::None)
        repaint(rectOf(t));
  }
}


void ToolBar::mouseDown(int x, int y, int button)
{
  if (button != 1)
    return;
  m_down = at(x, y);
  int const SpeedX = toolBarLayout().speedX, SpeedStep = toolBarLayout().speedStep;
  if (m_down != ToolButton::None)
    repaint(rectOf(m_down));
  else if (x >= SpeedX && x < SpeedX + SpeedsCount * SpeedStep)
    onSpeed((x - SpeedX) / SpeedStep);
}


void ToolBar::mouseUp(int x, int y)
{
  auto b = m_down;
  m_down = ToolButton::None;
  if (b != ToolButton::None) {
    repaint(rectOf(b));
    if (at(x, y) == b)
      onClick(b);
  }
}


void ToolBar::mouseMove(int x, int y)    { setHover(at(x, y)); }
void ToolBar::mouseLeave()               { setHover(ToolButton::None); }


void ToolBar::wheel(int delta)
{
  onSpeed(fabgl::iclamp(m_speed - delta, 0, SpeedsCount - 1));
}


void ToolBar::update(Engine & engine, bool ended)
{
  auto & machine = engine.machine;
  int state = StateReady;
  if (engine.running())
    state = machine.waiting() ? StateWaiting : StateRunning;
  else
    switch (engine.reason()) {
      case StopReason::Breakpoint: state = StateBreak;  break;
      case StopReason::Finished:   state = StateDone;   break;
      case StopReason::Halted:     state = StateHalted; break;
      case StopReason::Fault:      state = StateError;  break;
      default:                     state = machine.instructions() ? StatePaused : StateReady; break;
    }
  if (machine.CPU() != m_cpu) {
    m_cpu = machine.CPU();
    repaint(rectOf(ToolButton::CPU));
  }
  if (engine.running() != m_running) {
    m_running = engine.running();
    for (auto b : { ToolButton::Back, ToolButton::Step, ToolButton::Over, ToolButton::Out, ToolButton::Run })
      repaint(rectOf(b));
  }
  if ((machine.historySize() > 0) != m_canBack) {
    m_canBack = !m_canBack;
    repaint(rectOf(ToolButton::Back));
  }
  if (engine.speed() != m_speed) {
    m_speed = engine.speed();
    repaint(speedRect());
  }
  if (state != m_state) {
    m_state = state;
    repaint(stateRect());
  }
}


void ToolBar::paintButton(ToolButton b)
{
  Rect const r = rectOf(b);
  bool const disabled = (b == ToolButton::Back && (!m_canBack || m_running)) ||
                        (m_running && (b == ToolButton::Step || b == ToolButton::Over || b == ToolButton::Out));
  bool const down  = m_down == b && !disabled;
  bool const hover = m_hover == b && !disabled;
  Ink const back = down ? Ink::AccentDark : Ink::Window;
  Ink const fore = disabled ? Ink::Border : (down ? Ink::White : (hover ? theme.strong : Ink::Accent));
  fill(r.X1 + 1, r.Y1 + 1, r.X2 - 1, r.Y2 - 1, back);
  box(r.X1, r.Y1, r.X2, r.Y2, hover ? Ink::Accent : Ink::Border);
  int const cx = (r.X1 + r.X2) / 2;
  int const y  = r.Y1 + (compactLayout ? 2 : 4);
  auto tri = [&](int x, int dir) {     // filled triangle, 11 pixels tall
    for (int i = 0; i < 6; ++i)
      line(x + dir * i, y + i, x + dir * i, y + 10 - i, fore);
  };
  switch (b) {
    case ToolButton::CPU:
    {
      // a chip with its pins
      box(r.X1 + 6, r.Y1 + 7, r.X1 + 15, r.Y2 - 7, fore);
      for (int i = 0; i < (compactLayout ? 2 : 4); ++i) {
        line(r.X1 + 3, r.Y1 + 9 + i * 4, r.X1 + 5, r.Y1 + 9 + i * 4, fore);
        line(r.X1 + 16, r.Y1 + 9 + i * 4, r.X1 + 18, r.Y1 + 9 + i * 4, fore);
      }
      text(&FONT_8x14, r.X1 + (compactLayout ? 21 : 23), r.Y1 + (compactLayout ? 5 : 8), cpuInfo(m_cpu).id, down ? Ink::White : theme.strong, back);
      int const x = r.X2 - (compactLayout ? 7 : 9), cy = (r.Y1 + r.Y2) / 2;
      for (int i = 0; i < 3; ++i)
        line(x + i, cy - 1 + i, x + 4 - i, cy - 1 + i, fore);
      return;
    }
    case ToolButton::Slower:
    case ToolButton::Faster:
      text(&FONT_8x14, r.X1 + (r.X2 - r.X1 - 7) / 2, r.Y1 + (r.Y2 - r.Y1 - 13) / 2, b == ToolButton::Slower ? "-" : "+", fore, back);
      return;
    case ToolButton::Reset:
      tri(cx + 4, -1);
      fill(cx - 5, y, cx - 3, y + 10, fore);
      break;
    case ToolButton::Back:
      tri(cx - 1, -1);
      tri(cx + 5, -1);
      break;
    case ToolButton::Step:
      tri(cx - 5, 1);
      fill(cx + 3, y, cx + 5, y + 10, fore);
      break;
    case ToolButton::Over:
      line(cx - 9, y + 5, cx - 9, y + 3, fore);
      line(cx - 9, y + 3, cx - 6, y, fore);
      line(cx - 6, y, cx + 4, y, fore);
      line(cx + 4, y, cx + 7, y + 3, fore);
      line(cx + 7, y + 3, cx + 7, y + 6, fore);
      for (int i = 0; i < 4; ++i)
        line(cx + 3 + i, y + 6 + i, cx + 11 - i, y + 6 + i, fore);
      fill(cx - 4, y + 7, cx - 1, y + 10, fore);
      break;
    case ToolButton::Out:
      for (int i = 0; i < 5; ++i)
        line(cx - i, y + i, cx + i, y + i, fore);
      fill(cx - 1, y + 5, cx + 1, y + 10, fore);
      break;
    case ToolButton::Run:
      if (m_running) {
        fill(cx - 5, y, cx - 2, y + 10, fore);
        fill(cx + 2, y, cx + 5, y + 10, fore);
      } else
        tri(cx - 2, 1);
      break;
    default:
      break;
  }
  char const * name = b == ToolButton::Run && m_running ? "PAUSE" : ButtonNames[(int) b];
  text(&FONT_6x8, cx - (int) strlen(name) * 3 + 1, r.Y2 - (compactLayout ? 8 : 10), name, disabled ? Ink::Border : (down ? Ink::White : (hover ? theme.strong : Ink::Text)), back);
}


void ToolBar::paintSpeed()
{
  auto const & l = toolBarLayout();
  int const base = compactLayout ? 13 : 16;           // bottom of the bars
  int const textY = compactLayout ? 16 : 21;
  // a bar for each speed, taller and taller
  for (int i = 0; i < SpeedsCount; ++i) {
    int const h = (compactLayout ? 3 : 5) + i;
    int const x = l.speedX + i * l.speedStep;
    fill(x, 2, x + l.speedStep - 1, textY - 1, Ink::Window);
    fill(x, base + 1 - h, x + l.speedStep - (compactLayout ? 3 : 4), base, i <= m_speed ? (i >= SpeedRealTime ? Ink::Amber : Ink::Accent) : Ink::Border);
  }
  char b[24];
  fill(l.speedX, textY + 8, l.speedEnd, height() - 4, Ink::Window);
  fill(l.speedX + SpeedsCount * l.speedStep - 2, 2, l.speedEnd, textY + 7, Ink::Window);
  snprintf(b, sizeof(b), "%s %s", compactLayout ? "SPD" : "SPEED", Speeds[m_speed].name);
  if (compactLayout)
    textPad(&FONT_6x8, l.speedX, textY, 13, b, Ink::Text);
  else
    textPad(&FONT_8x8, l.speedX, textY, 16, b, Ink::Text);
}


void ToolBar::paintState()
{
  static Ink const colors[] = { Ink::TextDim, Ink::Green, Ink::Amber, Ink::Red, Ink::Accent, Ink::Amber, Ink::Red, Ink::Accent };
  int const x0 = toolBarLayout().stateX;
  Ink const color = m_state == StateReady ? Ink::TextDim : theme.strong;
  fill(x0, 2, width() - 1, height() - 4, Ink::Window);
  // lamp
  canvas()->setBrushColor(ink(colors[m_state]));
  if (compactLayout) {
    box(x0, 2, width() - 1, height() - 4, Ink::Border);
    canvas()->fillEllipse(x0 + 9, height() / 2 - 1, 9, 9);
    textPad(&FONT_6x8, x0 + 17, height() / 2 - 5, 8, StateNames[m_state], color);
  } else {
    int const x = x0 + 2;
    box(x, 2, width() - 3, height() - 4, Ink::Border);
    canvas()->fillEllipse(x + 15, height() / 2 - 1, 13, 13);
    textPad(&FONT_8x14, x + 28, height() / 2 - 8, 9, StateNames[m_state], color);
  }
}


void ToolBar::paint(Rect const & clip)
{
  auto const & l = toolBarLayout();
  // around the buttons, when something was over them (menus, dialogs)
  fill(0, 0, width() - 1, 1, Ink::Window);
  fill(0, height() - 3, width() - 1, height() - 1, Ink::Window);
  line(0, height() - 2, width() - 1, height() - 2, Ink::Border);
  fill(0, 2, 1, height() - 4, Ink::Window);
  for (int i = 0; i < ButtonsCount; ++i) {
    int const x = l.buttons[i].x + l.buttons[i].w;
    int const next = i == ButtonsCount - 2 ? l.speedX : (i == ButtonsCount - 1 ? l.stateX : l.buttons[i + 1].x);
    if (clip.X1 < next && clip.X2 >= x)
      fill(x, 2, next - 1, height() - 4, Ink::Window);
  }
  for (int i = 0; i < ButtonsCount; ++i)
    if (overlap(clip, rectOf((ToolButton) i)))
      paintButton((ToolButton) i);
  if (overlap(clip, speedRect()))
    paintSpeed();
  if (overlap(clip, stateRect()))
    paintState();
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// RegistersPanel


RegistersPanel::RegistersPanel(uiWindow * parent, Rect const & rect)
  : View(parent, rect),
    m_changed(0),
    m_changedFlags(0)
{
  memset(m_values, 0, sizeof(m_values));
  windowProps().focusable = compactLayout;    // it takes the focus of the display when the program runs
  setCPU(CPUType::MOS6502);
}


void RegistersPanel::setCPU(CPUType cpu)
{
  m_cpu           = cpu;
  m_count         = Machine::registersCount(cpu);
  m_flagsCount    = Machine::flagsCount(cpu);
  m_flagsRegister = Machine::registerIndex(cpu, RegisterKind::Flags);
  m_selected      = 0;
  m_changed       = 0;
  m_changedFlags  = 0;
  repaint();
}


// from top to bottom, then the second column
Rect RegistersPanel::registerRect(int index)
{
  int const w = width() / 2;
  int const x = index / rows() * w;
  int const y = RegistersY + index % rows() * rowHeight();
  return Rect(x, y, x + w - 1, y + rowHeight() - 1);
}


Rect RegistersPanel::flagRect(int index)
{
  int const w = width() / m_flagsCount;
  return Rect(index * w, FlagsY, index * w + w - 3, FlagsY + (compactLayout ? 15 : 24));
}


Rect RegistersPanel::bitRect(int bit)
{
  int const bits = Machine::registerInfo(m_cpu, m_selected).bits;
  int const step = compactLayout ? (bits > 16 ? 5 : 11) : (bits > 16 ? 6 : 12);
  int const pos  = bits - 1 - bit;
  int const x    = 2 + pos * step + pos / 8 * 3;
  return Rect(x, BitsY + (compactLayout ? 11 : 14), x + step - 2, BitsY + (compactLayout ? 20 : 24));
}


int RegistersPanel::registerAt(int x, int y)
{
  for (int i = 0; i < m_count; ++i)
    if (hit(registerRect(i), x, y))
      return i;
  return -1;
}


int RegistersPanel::flagAt(int x, int y)
{
  for (int i = 0; i < m_flagsCount; ++i)
    if (hit(flagRect(i), x, y))
      return i;
  return -1;
}


int RegistersPanel::bitAt(int x, int y)
{
  int const bits = Machine::registerInfo(m_cpu, m_selected).bits;
  for (int i = 0; i < bits; ++i)
    if (hit(bitRect(i), x, y))
      return i;
  return -1;
}


// the program counter and R change at every instruction: not worth to be highlighted
bool RegistersPanel::alwaysChanging(int index)
{
  auto const & info = Machine::registerInfo(m_cpu, index);
  return info.kind == RegisterKind::PC || strcmp(info.name, "R") == 0;
}


void RegistersPanel::update(Machine & machine, bool slow, bool running)
{
  uint32_t v[Machine::MaxRegisters];
  machine.getRegisters(v);
  // what is new after the last step, or after the last picture when it runs fast
  uint32_t const * prev = running && !slow ? m_values : machine.previousRegisters();
  uint32_t changed = 0;
  if (machine.instructions())
    for (int i = 0; i < m_count; ++i)
      if (v[i] != prev[i] && !alwaysChanging(i))
        changed |= 1u << i;
  uint32_t const changedFlags = machine.instructions() ? v[m_flagsRegister] ^ prev[m_flagsRegister] : 0;
  uint32_t const oldFlags = m_values[m_flagsRegister];
  for (int i = 0; i < m_count; ++i)
    if (v[i] != m_values[i] || ((changed ^ m_changed) >> i & 1)) {
      bool const newValue = v[i] != m_values[i];
      m_values[i] = v[i];
      repaint(registerRect(i));
      if (i == m_selected && newValue)
        repaint(Rect(0, BitsY, width() - 1, height() - 1));
    }
  for (int i = 0; i < m_flagsCount; ++i) {
    int const b = Machine::flagInfo(m_cpu, i).bit;
    if (((v[m_flagsRegister] ^ oldFlags) >> b & 1) || ((changedFlags ^ m_changedFlags) >> b & 1))
      repaint(flagRect(i));
  }
  m_changed      = changed;
  m_changedFlags = changedFlags;
}


void RegistersPanel::paintRegister(int index)
{
  auto const & info = Machine::registerInfo(m_cpu, index);
  Rect const r = registerRect(index);
  bool const changed = m_changed >> index & 1;
  bool const narrow = compactLayout && m_cpu == CPUType::MC68000;       // 8 digits
  auto const font = narrow ? &FONT_6x8 : (rowHeight() >= 15 ? &FONT_8x14 : &FONT_8x8);
  int const y = r.Y1 + (rowHeight() - font->height) / 2;
  int const digits = (info.bits + 3) / 4;
  char b[16];
  snprintf(b, sizeof(b), "%0*X", digits, (unsigned) m_values[index]);
  fill(r.X1, r.Y1, r.X2, r.Y2, Ink::Window);
  text(font, r.X1 + 4, y, info.name, index == m_selected ? Ink::Accent : Ink::TextDim);
  if (index == m_selected)
    fill(r.X1, r.Y1 + 1, r.X1 + 1, r.Y2 - 1, Ink::Accent);
  int const nameW = narrow ? 28 : (m_cpu == CPUType::MC68000 ? 32 : 48);
  int const x = r.X1 + nameW;
  if (changed)
    fill(x - 2, y - 1, x + digits * font->width + 1, y + font->height - 1, Ink::AccentDark);
  text(font, x, y, b, changed ? Ink::White : Ink::Text, changed ? Ink::AccentDark : Ink::Window);
}


void RegistersPanel::paintFlag(int index)
{
  auto const & info = Machine::flagInfo(m_cpu, index);
  Rect const r = flagRect(index);
  bool const on      = m_values[m_flagsRegister] >> info.bit & 1;
  bool const changed = m_changedFlags >> info.bit & 1;
  Ink const back = on ? Ink::Accent : Ink::Window;
  fill(r.X1 + 1, r.Y1 + 1, r.X2 - 1, r.Y1 + 14, back);
  box(r.X1, r.Y1, r.X2, r.Y1 + 15, changed ? theme.strong : Ink::Border);
  char const s[2] = { info.letter, 0 };
  text(&FONT_8x8, (r.X1 + r.X2) / 2 - 3, r.Y1 + 4, s, on ? Ink::Window : Ink::TextDim, back);
  if (!compactLayout)
    text(&FONT_6x8, (r.X1 + r.X2) / 2 - 2, r.Y1 + 17, on ? "1" : "0", changed ? theme.strong : Ink::TextDim);
}


void RegistersPanel::paintBits()
{
  auto const & info = Machine::registerInfo(m_cpu, m_selected);
  uint32_t const v = m_values[m_selected];
  fill(0, BitsY, width() - 1, height() - 1, Ink::Window);
  char b[64], h[16];
  hexNumber(m_cpu, h, sizeof(h), v, (info.bits + 3) / 4);
  int32_t const s = info.bits >= 32 ? (int32_t) v : (v >> (info.bits - 1) & 1 ? (int32_t) v - (1 << info.bits) : (int32_t) v);
  if (s < 0 && info.bits >= 8)
    snprintf(b, sizeof(b), "%s=%s %u %d", info.name, h, (unsigned) v, (int) s);
  else
    snprintf(b, sizeof(b), "%s=%s %u", info.name, h, (unsigned) v);
  if (v >= 32 && v < 127) {
    int const n = strlen(b);
    snprintf(b + n, sizeof(b) - n, " '%c'", (char) v);
  }
  text(compactLayout ? &FONT_6x8 : &FONT_6x10, 2, BitsY + 1, b, Ink::Text);
  for (int i = 0; i < info.bits; ++i) {
    Rect const r = bitRect(i);
    led(r.X1, r.Y1, r.X2 - r.X1 + 1, r.Y2 - r.Y1 + 1, v >> i & 1);
  }
}


void RegistersPanel::paint(Rect const & clip)
{
  if (compactLayout)
    fill(0, 0, width() - 1, RegistersY - 1, Ink::Window);
  else if (clip.Y1 < RegistersY)
    title(RegistersY, "REGISTERS");
  if (clip.Y2 >= RegistersY && clip.Y1 < FlagsY) {
    for (int i = 0; i < m_count; ++i)
      if (overlap(clip, registerRect(i)))
        paintRegister(i);
    fill(0, RegistersY + rows() * rowHeight(), width() - 1, FlagsY - 1, Ink::Window);
    if (m_count & 1) {
      Rect const r = registerRect(m_count);
      fill(r.X1, r.Y1, r.X2, r.Y2, Ink::Window);
    }
  }
  if (clip.Y2 >= FlagsY && clip.Y1 < BitsY)
    fill(clip.X1, std::max<int>(clip.Y1, FlagsY), clip.X2, std::min<int>(clip.Y2, BitsY - 1), Ink::Window);
  for (int i = 0; i < m_flagsCount; ++i)
    if (overlap(clip, flagRect(i)))
      paintFlag(i);
  if (clip.Y2 >= BitsY)
    paintBits();
}


void RegistersPanel::select(int index)
{
  if (index != m_selected) {
    int const old = m_selected;
    m_selected = index;
    repaint(registerRect(old));
    repaint(registerRect(index));
    repaint(Rect(0, BitsY, width() - 1, height() - 1));
  }
}


void RegistersPanel::mouseDown(int x, int y, int button)
{
  int i = registerAt(x, y);
  if (i >= 0) {
    select(i);
    if (button == 3)
      onEdit(i);
    return;
  }
  i = flagAt(x, y);
  if (i >= 0) {
    select(m_flagsRegister);
    onChange(m_flagsRegister, m_values[m_flagsRegister] ^ (1u << Machine::flagInfo(m_cpu, i).bit));
    return;
  }
  i = bitAt(x, y);
  if (i >= 0 && !Machine::registerInfo(m_cpu, m_selected).readOnly)
    onChange(m_selected, m_values[m_selected] ^ (1u << i));
}


void RegistersPanel::doubleClick(int x, int y)
{
  int const i = registerAt(x, y);
  if (i >= 0)
    onEdit(i);
}


void RegistersPanel::mouseMove(int x, int y)
{
  char b[80] = "";
  int i = flagAt(x, y);
  if (i >= 0)
    snprintf(b, sizeof(b), "Flag %c: %s", Machine::flagInfo(m_cpu, i).letter, Machine::flagInfo(m_cpu, i).name);
  else if ((i = bitAt(x, y)) >= 0)
    snprintf(b, sizeof(b), "%s bit %d, value %u. Click changes it", Machine::registerInfo(m_cpu, m_selected).name, i, (unsigned) (1u << i));
  else if (registerAt(x, y) >= 0)
    snprintf(b, sizeof(b), "Double click changes the register");
  onHint(b);
}


void RegistersPanel::mouseLeave()
{
  onHint("");
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// StackPanel


StackPanel::StackPanel(uiWindow * parent, Rect const & rect)
  : View(parent, rect),
    m_cpu(CPUType::MOS6502),
    m_valid(false)
{
  memset(m_rows, 0, sizeof(m_rows));
}


void StackPanel::update(Machine & machine, Assembler const & program)
{
  bool const m6502 = m_cpu == CPUType::MOS6502 || m_cpu == CPUType::MOS65C02;
  int const  item  = m6502 ? 1 : 2;
  bool const x86   = m_cpu == CPUType::I8086 || m_cpu == CPUType::I80286;
  uint32_t const top  = machine.stackPointer();
  uint32_t const size = machine.memorySize();
  uint8_t const * mem = machine.memory();
  // the bottom of the stack: what the program finds there (the return address) is shown, not what is below
  uint32_t const bottom = m6502 ? 0x200 : (x86 && top >= StackTop ? size : StackTop);
  for (int i = 0; i < Rows; ++i) {
    Row r;
    memset(&r, 0, sizeof(r));
    r.address = top + i * item;
    r.used    = r.address + item <= bottom && r.address + item <= size;
    if (r.used) {
      r.value = mem[r.address];
      if (item == 2)
        r.value = cpuInfo(m_cpu).bigEndian ? r.value << 8 | mem[r.address + 1] : r.value | mem[r.address + 1] << 8;
      // a return address?
      uint32_t v = r.value;
      if (m6502 && r.address + 1 < bottom)
        v = (mem[r.address] | mem[r.address + 1] << 8) + 1;
      if (v == ExitAddress)
        strcpy(r.label, "end");
      else {
        int const line = program.lineAt(v);
        if (line > 0) {
          // only when the previous instruction is there: the return address of a call
          int const before = program.lineAt(v - 3) >= 0 ? 3 : (program.lineAt(v - 2) >= 0 ? 2 : (program.lineAt(v - 4) >= 0 ? 4 : 0));
          if (before)
            snprintf(r.label, sizeof(r.label), "line %d", fabgl::imin(line + 1, 99999));
        }
      }
    }
    if (!m_valid || !(r == m_rows[i])) {
      m_rows[i] = r;
      repaint(Rect(0, 13 + i * RowHeight, width() - 1, 12 + (i + 1) * RowHeight));
    }
  }
  m_valid = true;
}


void StackPanel::paint(Rect const & clip)
{
  if (clip.Y1 < 13)
    title(13, "STACK");
  bool const m6502 = m_cpu == CPUType::MOS6502 || m_cpu == CPUType::MOS65C02;
  for (int i = 0; i < Rows; ++i) {
    int const y = 13 + i * RowHeight;
    if (clip.Y1 > y + RowHeight - 1 || clip.Y2 < y)
      continue;
    auto const & r = m_rows[i];
    fill(0, y, width() - 1, y + RowHeight - 1, Ink::Window);
    if (compactLayout && r.used) {
      // address and value only: a return address has another color
      char b[24];
      bool const x86 = m_cpu == CPUType::I8086 || m_cpu == CPUType::I80286;
      snprintf(b, sizeof(b), "%0*X", x86 ? 5 : 4, (unsigned) r.address);
      text(&FONT_6x8, 0, y, b, Ink::TextDim);
      snprintf(b, sizeof(b), "%0*X", m6502 ? 2 : 4, (unsigned) r.value);
      text(&FONT_6x8, 35, y, b, r.label[0] ? Ink::Amber : (i == 0 ? theme.strong : Ink::Text));
    } else if (r.used) {
      char b[24];
      snprintf(b, sizeof(b), "%0*X", m_cpu == CPUType::I8086 || m_cpu == CPUType::I80286 ? 5 : 4, (unsigned) r.address);
      text(&FONT_8x8, 4, y + 1, b, Ink::TextDim);
      snprintf(b, sizeof(b), "%0*X", m6502 ? 2 : 4, (unsigned) r.value);
      text(&FONT_8x8, 56, y + 1, b, i == 0 ? theme.strong : Ink::Text);
      if (r.label[0])
        text(&FONT_6x8, 134, y + 1, r.label, Ink::Amber);
      if (i == 0)
        text(&FONT_6x8, 98, y + 1, "< SP", Ink::Accent);
    } else if (i == 0 || m_rows[i - 1].used)
      text(&FONT_6x8, 4, y + (compactLayout ? 0 : 1), "(empty)", Ink::Border);
  }
  fill(0, 13 + Rows * RowHeight, width() - 1, height() - 1, Ink::Window);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MonitorPanel


MonitorPanel::MonitorPanel(uiWindow * parent, Rect const & rect)
  : View(parent, rect),
    m_leds(0),
    m_key(0),
    m_timer(0),
    m_instructions(0),
    m_cycles(0),
    m_kHz(0),
    m_measureCycles(0),
    m_measureTime(0),
    m_drawn(false)
{
  windowProps().focusable = true;
  memset(m_screen, 0, sizeof(m_screen));
  m_pixels = (uint8_t *) heap_caps_malloc(Side * Side, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!m_pixels)
    m_pixels = (uint8_t *) malloc(Side * Side);
  for (int i = 0; i < 16; ++i)
    for (int j = 0; j < 2; ++j) {
      fabgl::RGB888 const c = ink(j ? DisplayColors[i].b : DisplayColors[i].a);
      m_colors[i][j] = 0xC0 | (c.B >> 6) << 4 | (c.G >> 6) << 2 | c.R >> 6;
    }
  for (int i = 0; i < ScreenSize; ++i) {
    m_bitmaps[i] = new Bitmap(Side, Scale, m_pixels + i * Scale * Side, PixelFormat::RGBA2222);
    renderRow(i);
  }
}


MonitorPanel::~MonitorPanel()
{
  for (auto b : m_bitmaps)
    delete b;
  heap_caps_free(m_pixels);
}


void MonitorPanel::renderRow(int row)
{
  uint8_t const * src = m_screen + row * ScreenSize;
  uint8_t * dst = m_pixels + row * Scale * Side;
  for (int y = 0; y < Scale; ++y)
    for (int x = 0; x < Side; ++x)
      *dst++ = m_colors[src[x / Scale] & 15][(x ^ y) & 1];
}


void MonitorPanel::update(Engine & engine)
{
  auto & machine = engine.machine;
  uint8_t const * mem = machine.memory();
  for (int i = 0; i < ScreenSize; ++i)
    if (memcmp(m_screen + i * ScreenSize, mem + ScreenAddress + i * ScreenSize, ScreenSize) != 0) {
      memcpy(m_screen + i * ScreenSize, mem + ScreenAddress + i * ScreenSize, ScreenSize);
      renderRow(i);
      m_drawn = m_drawn || machine.instructions() > 0;
      repaint(Rect(2, 2 + i * Scale, 1 + Side, 1 + i * Scale + Scale));
    }
  // measured speed, twice per second
  int64_t const now = esp_timer_get_time();
  uint32_t kHz = m_kHz;
  if (!engine.running()) {
    kHz = 0;
    m_measureTime = 0;
  } else if (m_measureTime == 0 || machine.cycles() < m_measureCycles) {
    m_measureTime   = now;
    m_measureCycles = machine.cycles();
  } else if (now - m_measureTime > 500000) {
    kHz = (machine.cycles() - m_measureCycles) * 1000 / (now - m_measureTime);
    m_measureTime   = now;
    m_measureCycles = machine.cycles();
  }
  uint8_t const leds = mem[DeviceLEDS], key = mem[DeviceKEY], timer = mem[DeviceTIMER];
  if (leds != m_leds || key != m_key || timer != m_timer || machine.instructions() != m_instructions || machine.cycles() != m_cycles || kHz != m_kHz) {
    m_leds         = leds;
    m_key          = key;
    m_timer        = timer;
    m_instructions = machine.instructions();
    m_cycles       = machine.cycles();
    m_kHz          = kHz;
    repaint(Rect(Side + 5, 0, width() - 1, height() - 1));
  }
}


void MonitorPanel::mouseDown(int x, int y, int button)
{
  app()->setFocusedWindow(this);
}


void MonitorPanel::paintInfo()
{
  int const x = Side + (compactLayout ? 7 : 8);
  int const cols = (width() - x) / 6;
  auto const font = compactLayout ? &FONT_6x8 : &FONT_8x8;
  char b[32];
  auto number = [&](int y, char const * label, uint64_t v) {
    textPad(&FONT_6x8, x, y, cols, label, Ink::TextDim);
    if (v >= 100000000ULL)
      snprintf(b, sizeof(b), "%uM", (unsigned) (v / 1000000));
    else
      snprintf(b, sizeof(b), "%u", (unsigned) v);
    textPad(font, x, y + 9, (width() - x) / font->width, b, Ink::Text);
  };
  text(&FONT_6x8, x, 2, "LEDS", Ink::TextDim);
  snprintf(b, sizeof(b), "%02X", m_leds);
  text(&FONT_6x8, x + (compactLayout ? 36 : 60), 2, b, Ink::Text);
  for (int i = 0; i < 8; ++i)
    led(x + i * (compactLayout ? 6 : 9), 12, compactLayout ? 5 : 8, 9, m_leds >> (7 - i) & 1, Ink::Red);
  number(27, compactLayout ? "INSTRUCT" : "INSTRUCTIONS", m_instructions);
  number(48, compactLayout ? "CYCLES" : "CLOCK CYCLES", m_cycles);
  textPad(&FONT_6x8, x, 69, cols, "SPEED", Ink::TextDim);
  if (m_kHz >= 1000)
    snprintf(b, sizeof(b), compactLayout ? "%u.%02uM" : "%u.%02u MHz", (unsigned) (m_kHz / 1000), (unsigned) (m_kHz % 1000 / 10));
  else if (m_kHz > 0)
    snprintf(b, sizeof(b), "%u kHz", (unsigned) m_kHz);
  else
    strcpy(b, "-");
  textPad(font, x, 78, (width() - x) / font->width, b, Ink::Text);
  snprintf(b, sizeof(b), compactLayout ? "KEY %02X %c" : "KEY   %02X %c", m_key, m_key >= 32 && m_key < 127 ? m_key : ' ');
  textPad(&FONT_6x8, x, 93, cols, b, Ink::TextDim);
  snprintf(b, sizeof(b), "TIMER %02X", m_timer);
  textPad(&FONT_6x8, x, 103, cols, b, Ink::TextDim);
  textPad(&FONT_6x8, x, 119, cols, hasFocus() ? (compactLayout ? "KEYS>KEY" : "KEYS > KEY") : "", Ink::Accent);
}


void MonitorPanel::paint(Rect const & clip)
{
  bool const focus = hasFocus();
  if (clip.X1 < 2 || clip.Y1 < 2 || clip.X2 > Side + 1 || clip.Y2 > Side + 1) {
    box(0, 0, Side + 3, Side + 3, focus ? Ink::Accent : Ink::Border);
    box(1, 1, Side + 2, Side + 2, Ink::Black);
  }
  for (int i = 0; i < ScreenSize; ++i) {
    int const y = 2 + i * Scale;
    if (clip.X1 <= Side + 1 && clip.Y1 <= y + Scale - 1 && clip.Y2 >= y)
      canvas()->drawBitmap(2, y, m_bitmaps[i]);
  }
  if (clip.X2 >= Side + 5) {
    if (clip.X1 < Side + 5)
      fill(Side + 4, 0, width() - 1, height() - 1, Ink::Window);
    paintInfo();
  }
  if (Side + 4 < height())
    fill(0, Side + 4, Side + 3, height() - 1, Ink::Window);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SideTabs

static struct { int x, w; char const * name; } const SideNames[] = { { 0, 84, "REGISTERS" }, { 88, 68, "DISPLAY" } };


void SideTabs::set(int selected, bool newPicture)
{
  if (selected != m_selected || newPicture != m_new) {
    m_selected = selected;
    m_new      = newPicture;
    repaint();
  }
}


void SideTabs::paint(Rect const & clip)
{
  fill(0, 0, width() - 1, height() - 1, Ink::Window);
  line(0, height() - 1, width() - 1, height() - 1, Ink::Border);
  for (int i = 0; i < 2; ++i) {
    auto const & t = SideNames[i];
    bool const sel = i == m_selected;
    Ink const back = sel ? Ink::AccentDark : Ink::Window;
    fill(t.x, 0, t.x + t.w - 1, height() - 2, back);
    text(&FONT_8x8, t.x + 6, 2, t.name, sel ? Ink::White : (i == 1 && m_new ? Ink::Amber : Ink::TextDim), back);
  }
}


void SideTabs::mouseDown(int x, int y, int button)
{
  for (int i = 0; i < 2; ++i)
    if (x >= SideNames[i].x && x < SideNames[i].x + SideNames[i].w)
      onSelect(i);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// BottomPanel

static char const * const TabNames[] = { "MEMORY", "CONSOLE", "LABELS", "TRACE" };
static constexpr int TabsCount = 4;


BottomPanel::BottomPanel(uiWindow * parent, Rect const & rect, ProgramText const & program)
  : View(parent, rect),
    Rows(std::min(MaxRows, (rect.height() - Top) / RowHeight)),
    m_program(program),
    m_cpu(CPUType::MOS6502),
    m_tab(Tab::Memory),
    m_size(65536),
    m_address(0),
    m_cursor(0),
    m_highNibble(true),
    m_follow(true),
    m_reload(true),
    m_consoleVersion(0),
    m_autoConsole(true),
    m_consoleNew(false),
    m_firstLabel(0),
    m_traceCount(0),
    m_traceInstructions(0)
{
  windowProps().focusable = true;
  memset(m_bytes, 0, sizeof(m_bytes));
  memset(m_marks, 0, sizeof(m_marks));
}


void BottomPanel::setCPU(CPUType cpu)
{
  m_cpu         = cpu;
  m_size        = cpu == CPUType::I8086 || cpu == CPUType::I80286 ? 1024 * 1024 : 65536;
  m_address     = cpuInfo(cpu).org & ~15;
  m_cursor      = m_address;
  m_highNibble  = true;
  m_firstLabel  = 0;
  m_reload      = true;
  repaint();
}


Rect BottomPanel::tabRect(int tab)
{
  int x = 0;
  for (int i = 0; i < tab; ++i)
    x += strlen(TabNames[i]) * 8 + 14;
  return Rect(x, 0, x + (int) strlen(TabNames[tab]) * 8 + 11, 12);
}


void BottomPanel::setTab(Tab tab)
{
  if (tab == Tab::Console)
    m_consoleNew = false;
  if (tab != m_tab) {
    m_tab = tab;
    repaint();
  }
}


void BottomPanel::showAddress(uint32_t address, bool cursor)
{
  address = std::min(address, m_size - 1);
  if (cursor) {
    m_cursor     = address;
    m_highNibble = true;
  }
  if (address < m_address || address >= m_address + Rows * 16) {
    int64_t const a = (int64_t) (address & ~15) - (cursor ? 0 : 3 * 16);
    m_address = fabgl::tclamp<int64_t>(a, 0, m_size - Rows * 16);
    m_reload  = true;
  }
  if (cursor) {
    setTab(Tab::Memory);
    m_reload = true;
  }
}


void BottomPanel::programChanged()
{
  m_labels.clear();
  for (auto const & s : m_program.assembler->symbols())
    if (s.line >= 0 && s.defined) {
      Label l;
      memset(&l, 0, sizeof(l));
      strlcpy(l.name, s.name, sizeof(l.name));
      l.value = s.value;
      l.label = s.label;
      m_labels.push_back(l);
    }
  m_firstLabel = std::max(0, std::min(m_firstLabel, (int) (m_labels.size() + 1) / 2 - Rows));
  if (m_tab == Tab::Labels || m_tab == Tab::Trace)
    repaint();
}


void BottomPanel::update(Machine & machine, bool slow, bool running)
{
  uint8_t const * mem = machine.memory();
  bool const detailed = slow || !running;

  // console
  if (machine.consoleVersion() != m_consoleVersion) {
    m_consoleVersion = machine.consoleVersion();
    auto const & s = machine.console();
    bool const more = s.size() > m_console.size();
    // the last lines
    m_console = s.size() > 3000 ? s.substr(s.size() - 3000) : s;
    if (more && m_autoConsole) {
      m_autoConsole = false;
      setTab(Tab::Console);
    }
    if (m_tab == Tab::Console)
      repaint(Rect(0, Top, width() - 1, height() - 1));
    else if (more && !m_consoleNew) {
      m_consoleNew = true;
      repaint(tabRect((int) Tab::Console));
    }
  }

  // memory
  uint32_t const pc = machine.programCounter(), sp = machine.stackPointer();
  if (detailed) {
    m_changed.clear();
    if (machine.instructions()) {
      for (auto const & c : machine.changes())
        if (m_changed.size() < 4096)
          m_changed.push_back(c.address);
      std::sort(m_changed.begin(), m_changed.end());
    }
    if (m_follow)
      // to the last write, but not to the stack, the display and the devices: they have their panels
      for (auto a : m_changed)
        if (!(a >= sp - 64 && a <= sp + 64) && !(a >= ScreenAddress && a < ScreenAddress + 0x1100)) {
          showAddress(a, false);
          break;
        }
  }
  if (m_tab == Tab::Memory) {
    for (int r = 0; r < Rows; ++r) {
      int first = 16, last = -1;
      for (int c = 0; c < 16; ++c) {
        int const i = r * 16 + c;
        uint32_t const a = m_address + i;
        uint8_t const v = a < m_size ? mem[a] : 0;
        uint8_t mark = detailed ? std::binary_search(m_changed.begin(), m_changed.end(), a) : v != m_bytes[i] && !m_reload;
        if (a == pc)
          mark |= 2;
        if (a == sp)
          mark |= 4;
        if (v != m_bytes[i] || mark != m_marks[i]) {
          m_bytes[i] = v;
          m_marks[i] = mark;
          first = std::min(first, c);
          last  = c;
        }
      }
      if (last >= 0 && !m_reload) {
        int const y = Top + r * RowHeight;
        repaint(Rect(byteX(first) - 1, y, byteX(last) + 13, y + RowHeight - 1));
        repaint(Rect(charX(first), y, charX(last) + 5, y + RowHeight - 1));
      }
    }
    if (m_reload)
      repaint(Rect(0, Top, width() - 1, height() - 1));
  }
  m_reload = false;

  // labels
  if (m_tab == Tab::Labels) {
    bool changed = false;
    for (auto & l : m_labels)
      if (l.label && memcmp(l.bytes, mem + (l.value & 0xFFFF), 4) != 0) {
        memcpy(l.bytes, mem + (l.value & 0xFFFF), 4);
        changed = true;
      }
    if (changed)
      repaint(Rect(0, Top, width() - 1, height() - 1));
  }

  // trace
  if (m_tab == Tab::Trace && (machine.instructions() != m_traceInstructions || machine.traceCount() < m_traceCount)) {
    m_traceInstructions = machine.instructions();
    m_traceCount = std::min(Rows, machine.traceCount());
    for (int i = 0; i < m_traceCount; ++i)
      m_trace[i] = machine.trace(i);
    repaint(Rect(0, Top, width() - 1, height() - 1));
  } else if (m_tab != Tab::Trace)
    m_traceInstructions = ~0ULL;
}


void BottomPanel::paintTabs()
{
  fill(0, 0, width() - 1, Top - 1, Ink::Window);
  line(0, Top - 2, width() - 1, Top - 2, Ink::Border);
  for (int i = 0; i < TabsCount; ++i) {
    Rect const r = tabRect(i);
    bool const sel = i == (int) m_tab;
    Ink const back = sel ? (hasFocus() ? Ink::Accent : Ink::AccentDark) : Ink::Window;
    fill(r.X1, r.Y1, r.X2, r.Y2 - 1, back);
    Ink const fore = sel ? (hasFocus() ? Ink::Window : Ink::White) : (i == (int) Tab::Console && m_consoleNew ? Ink::Amber : Ink::TextDim);
    text(&FONT_8x8, r.X1 + 6, 2, TabNames[i], fore, back);
  }
  if (m_tab == Tab::Memory) {
    Rect r = goToRect();
    text(&FONT_6x8, r.X1, 2, "[GO TO]", Ink::Accent);
    r = followRect();
    led(r.X1, 2, 8, 8, m_follow);
    text(&FONT_6x8, r.X1 + 12, 2, "FOLLOW", Ink::TextDim);
  }
}


void BottomPanel::paintMemory(Rect const & clip)
{
  char b[8];
  for (int r = 0; r < Rows; ++r) {
    int const y = Top + r * RowHeight;
    if (clip.Y1 > y + RowHeight - 1 || clip.Y2 < y)
      continue;
    if (clip.X1 < BytesX - 1) {
      snprintf(b, sizeof(b), "%0*X", m_size > 65536 ? 5 : 4, (unsigned) (m_address + r * 16));
      textPad(&FONT_6x8, 2, y, 6, b, Ink::TextDim);
    }
    for (int c = 0; c < 16; ++c) {
      int const x = byteX(c), cx = charX(c);
      bool const bytes = clip.X1 <= x + 15 && clip.X2 >= x - 1, chars = clip.X1 <= cx + 5 && clip.X2 >= cx;
      if (!bytes && !chars)
        continue;
      int const i = r * 16 + c;
      uint8_t const v = m_bytes[i], mark = m_marks[i];
      bool const cursor = hasFocus() && m_address + i == m_cursor;
      Ink const back = cursor ? Ink::Accent : (mark & 1 ? Ink::AccentDark : Ink::Window);
      Ink const fore = cursor ? Ink::Window : (mark & 1 ? Ink::White : (mark & 2 ? Ink::Amber : (mark & 4 ? Ink::Accent : (v ? Ink::Text : Ink::TextDim))));
      if (bytes) {
        fill(x - 1, y, x + 12, y + RowHeight - 1, back);
        snprintf(b, sizeof(b), "%02X", v);
        text(&FONT_6x8, x, y, b, fore, back);
        if (mark & 6)
          line(x, y + 8, x + 10, y + 8, mark & 2 ? Ink::Amber : Ink::Accent);
      }
      if (chars) {
        b[0] = v >= 32 && v < 127 ? v : '.';
        b[1] = 0;
        text(&FONT_6x8, cx, y, b, v >= 32 && v < 127 ? fore : (cursor || (mark & 1) ? fore : Ink::Border), back);
      }
    }
  }
}


void BottomPanel::paintConsole()
{
  // lines that fit, wrapped
  int const cols = (width() - 4) / 6;
  std::vector<std::pair<int, int>> lines;    // start, length
  int start = 0, n = 0;
  int const size = m_console.size();
  for (int i = 0; i < size; ++i) {
    char const c = m_console[i];
    if (c == '\n' || n == cols) {
      lines.push_back({ start, n });
      start = c == '\n' ? i + 1 : i;
      n = c == '\n' ? 0 : 1;
    } else
      ++n;
  }
  lines.push_back({ start, n });
  int const rows = (height() - Top) / 9;
  int const first = std::max(0, (int) lines.size() - rows);
  char b[100];
  for (int r = 0; r < rows; ++r) {
    b[0] = 0;
    if (first + r < (int) lines.size()) {
      auto const & l = lines[first + r];
      int const len = std::min(l.second, (int) sizeof(b) - 2);
      memcpy(b, m_console.data() + l.first, len);
      for (int i = 0; i < len; ++i)
        if ((uint8_t) b[i] < 32)
          b[i] = ' ';
      b[len] = 0;
      if (first + r == (int) lines.size() - 1 && len < cols)
        strcpy(b + len, "_");
    }
    textPad(&FONT_6x8, 2, Top + r * 9, cols, b, Ink::Accent);
    fill(0, Top + r * 9 + 8, width() - 1, Top + r * 9 + 8, Ink::Window);
  }
}


void BottomPanel::paintLabels()
{
  int const w = width() / 2;
  int const rows = Rows;
  fill(0, Top, width() - 1, height() - 1, Ink::Window);
  if (m_labels.empty())
    text(&FONT_6x8, 4, Top + 2, "The program has no labels", Ink::TextDim);
  for (int i = 0; i < rows * 2; ++i) {
    int const n = m_firstLabel * 2 + i;
    if (n >= (int) m_labels.size())
      break;
    auto const & l = m_labels[n];
    int const x = 4 + (i & 1) * w, y = Top + i / 2 * 9;
    char b[40], h[16];
    snprintf(b, sizeof(b), "%-14.14s", l.name);
    text(&FONT_6x8, x, y, b, l.label ? Ink::Text : Ink::TextDim);
    hexNumber(m_cpu, h, sizeof(h), l.value & 0xFFFF, l.value > 255 || l.label ? 4 : 2);
    text(&FONT_6x8, x + 86, y, h, l.label ? Ink::Accent : Ink::TextDim);
    if (l.label) {
      snprintf(b, sizeof(b), "%02X %02X %02X %02X", l.bytes[0], l.bytes[1], l.bytes[2], l.bytes[3]);
      text(&FONT_6x8, x + 124, y, b, Ink::Text);
    }
  }
}


void BottomPanel::paintTrace()
{
  for (int r = 0; r < Rows; ++r) {
    // the last one at the bottom
    int const i = Rows - 1 - r;
    char b[108] = "";
    if (i < m_traceCount) {
      int const line = m_program.assembler->lineAt(m_trace[i]);
      int length = 0;
      char const * s = line >= 0 ? m_program.line(line, &length) : "";
      snprintf(b, sizeof(b), "%04X  %4d  %.*s", (unsigned) m_trace[i], line + 1, std::min(length, 80), s);
    }
    textPad(&FONT_6x8, 2, Top + r * 9, (width() - 4) / 6, b, i == 0 ? theme.strong : Ink::Text);
    fill(0, Top + r * 9 + 8, width() - 1, Top + r * 9 + 8, Ink::Window);
  }
}


void BottomPanel::paint(Rect const & clip)
{
  if (clip.Y1 < Top)
    paintTabs();
  if (clip.Y2 < Top)
    return;
  if (m_tab != Tab::Memory || clip.X1 < 2)
    fill(0, Top + Rows * RowHeight, width() - 1, height() - 1, Ink::Window);
  if (m_tab == Tab::Console || m_tab == Tab::Trace) {
    // on the left and on the right of the text
    fill(0, Top, 1, height() - 1, Ink::Window);
    fill(2 + (width() - 4) / 6 * 6, Top, width() - 1, height() - 1, Ink::Window);
  }
  switch (m_tab) {
    case Tab::Memory:
      if (clip.X1 < 2)
        fill(0, Top, width() - 1, height() - 1, Ink::Window);
      paintMemory(clip);
      break;
    case Tab::Console: paintConsole(); break;
    case Tab::Labels:  paintLabels();  break;
    case Tab::Trace:   paintTrace();   break;
  }
}


int BottomPanel::memoryCell(int x, int y)
{
  int const r = (y - Top) / RowHeight;
  if (y < Top || r >= Rows)
    return -1;
  for (int c = 0; c < 16; ++c)
    if ((x >= byteX(c) - 2 && x < byteX(c) + 15) || (x >= charX(c) && x < charX(c) + 6))
      return r * 16 + c;
  return -1;
}


void BottomPanel::setCursor(uint32_t address)
{
  m_cursor     = std::min(address, m_size - 1);
  m_highNibble = true;
  if (m_cursor < m_address)
    m_address = m_cursor & ~15;
  else if (m_cursor >= m_address + Rows * 16)
    m_address = (m_cursor & ~15) - (Rows - 1) * 16;
  else {
    repaint(Rect(0, Top, width() - 1, height() - 1));
    return;
  }
  m_reload = true;
}


void BottomPanel::scroll(int lines)
{
  if (m_tab == Tab::Memory) {
    m_address = fabgl::tclamp<int64_t>((int64_t) m_address + lines * 16, 0, m_size - Rows * 16);
    m_reload  = true;
  } else if (m_tab == Tab::Labels) {
    int const n = std::max(0, std::min(m_firstLabel + lines, (int) (m_labels.size() + 1) / 2 - Rows));
    if (n != m_firstLabel) {
      m_firstLabel = n;
      repaint();
    }
  }
}


void BottomPanel::wheel(int delta)
{
  scroll(delta * 3);
}


void BottomPanel::mouseDown(int x, int y, int button)
{
  if (button != 1)
    return;
  for (int i = 0; i < TabsCount; ++i)
    if (hit(tabRect(i), x, y)) {
      setTab((Tab) i);
      return;
    }
  if (m_tab == Tab::Memory) {
    if (hit(goToRect(), x, y)) {
      onGoTo();
      return;
    }
    if (hit(followRect(), x, y)) {
      setFollow(!m_follow);
      return;
    }
    int const c = memoryCell(x, y);
    if (c >= 0) {
      setCursor(m_address + c);
      app()->setFocusedWindow(this);
    }
  } else if (m_tab == Tab::Labels && y >= Top) {
    int const n = (m_firstLabel + (y - Top) / 9) * 2 + (x >= width() / 2);
    if (n < (int) m_labels.size())
      showAddress(m_labels[n].value & 0xFFFF, true);
  }
}


bool BottomPanel::key(uiKeyEventInfo const & key)
{
  int const page = (Rows - 1) * 16;
  if (m_tab != Tab::Memory) {
    switch (key.VK) {
      case fabgl::VK_UP:       scroll(-1);    return true;
      case fabgl::VK_DOWN:     scroll(1);     return true;
      case fabgl::VK_PAGEUP:   scroll(-Rows); return true;
      case fabgl::VK_PAGEDOWN: scroll(Rows);  return true;
      default:                 return false;
    }
  }
  auto move = [&](int64_t d) { setCursor(fabgl::tclamp<int64_t>((int64_t) m_cursor + d, 0, m_size - 1)); };
  switch (key.VK) {
    case fabgl::VK_LEFT:     move(-1);    return true;
    case fabgl::VK_RIGHT:    move(1);     return true;
    case fabgl::VK_UP:       move(-16);   return true;
    case fabgl::VK_DOWN:     move(16);    return true;
    case fabgl::VK_PAGEUP:   move(-page); return true;
    case fabgl::VK_PAGEDOWN: move(page);  return true;
    default: break;
  }
  int const c = key.ASCII >= '0' && key.ASCII <= '9' ? key.ASCII - '0' :
                ((key.ASCII | 32) >= 'a' && (key.ASCII | 32) <= 'f' ? (key.ASCII | 32) - 'a' + 10 : -1);
  if (c < 0 || key.CTRL || m_cursor < m_address || m_cursor >= m_address + Rows * 16)
    return false;
  uint8_t const old = m_bytes[m_cursor - m_address];
  if (m_highNibble) {
    onPoke(m_cursor, c << 4 | (old & 15));
    m_highNibble = false;
  } else {
    onPoke(m_cursor, (old & 0xF0) | c);
    move(1);
  }
  return true;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// InfoPanel


void InfoPanel::set(int line, char const * label, char const * text, Ink color)
{
  if (m_labels[line] != label || m_text[line] != text || m_colors[line] != color) {
    m_labels[line] = label;
    m_text[line]   = text;
    m_colors[line] = color;
    repaint(Rect(0, 1 + line * 11, width() - 1, 11 + line * 11));
  }
}


void InfoPanel::paint(Rect const & clip)
{
  fill(clip.X1, clip.Y1, clip.X2, clip.Y2, Ink::Window);
  for (int i = 0; i < 3; ++i) {
    int const y = 1 + i * 11;
    if (clip.Y1 > y + 10 || clip.Y2 < y)
      continue;
    textPad(&FONT_6x10, 2, y + 1, 6, m_labels[i].c_str(), Ink::TextDim);
    textPad(&FONT_6x10, 38, y + 1, (width() - 38) / 6, m_text[i].c_str(), m_colors[i]);
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// HeaderPanel


void HeaderPanel::set(char const * name, bool modified)
{
  char b[sizeof(m_name)];
  snprintf(b, sizeof(b), "%.28s%s", name, modified ? "*" : "");
  if (strcmp(b, m_name) != 0) {
    strcpy(m_name, b);
    repaint();
  }
}


void HeaderPanel::paint(Rect const & clip)
{
  fill(0, 0, width() - 1, height() - 1, Ink::Window);
  if (compactLayout) {
    // the name of the application is in the About window
    text(&FONT_6x8, width() - (int) strlen(m_name) * 6 - 4, 6, m_name, Ink::Accent);
    return;
  }
  char const * s = "FabGL CPU SIMULATOR";
  int const x = width() - (int) strlen(s) * 8 - 6;
  fill(x - 6, 3, width() - 1, height() - 4, Ink::AccentDark);
  text(&FONT_8x14, x, 4, s, Ink::White, Ink::AccentDark);
  // narrow font for the long names
  int const length = strlen(m_name);
  if (length <= 22)
    text(&FONT_8x8, x - 14 - length * 8, 7, m_name, Ink::Accent);
  else
    text(&FONT_6x8, x - 14 - length * 6, 7, m_name, Ink::Accent);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// KeysPanel

struct KeyName { char const * key; char const * name; VirtualKey vk; };

static KeyName const KeysFull[] = {
  { "F1", "Help",  fabgl::VK_F1 }, { "F2", "Reset", fabgl::VK_F2 }, { "F4", "Examples", fabgl::VK_F4 }, { "F5", "Run  ", fabgl::VK_F5 },
  { "F6", "To cursor", fabgl::VK_F6 }, { "F7", "Step", fabgl::VK_F7 }, { "F8", "Over", fabgl::VK_F8 }, { "F9", "Breakpoint", fabgl::VK_F9 },
  { "F10", "Menu", fabgl::VK_F10 }, { }
};
static KeyName const KeysCompact[] = {
  { "F1", "Help",  fabgl::VK_F1 }, { "F2", "Reset", fabgl::VK_F2 }, { "F4", "Examples", fabgl::VK_F4 }, { "F5", "Run  ", fabgl::VK_F5 },
  { "F7", "Step", fabgl::VK_F7 }, { "F8", "Over", fabgl::VK_F8 }, { "F9", "Break", fabgl::VK_F9 }, { "F10", "Menu", fabgl::VK_F10 },
  { "F12", "Panel", fabgl::VK_F12 }, { }
};

static KeyName const * keyNames()       { return compactLayout ? KeysCompact : KeysFull; }
static int keyWidth(KeyName const & k)  { return strlen(k.key) * (compactLayout ? 6 : 8) + (compactLayout ? 3 : 4); }
static int nameWidth(KeyName const & k) { return strlen(k.name) * 6 + (compactLayout ? 7 : 13); }
static int firstKeyX()                  { return compactLayout ? 3 : 6; }


void KeysPanel::update(bool running)
{
  if (running != m_running) {
    m_running = running;
    repaint();
  }
}


void KeysPanel::paint(Rect const & clip)
{
  fill(0, 0, width() - 1, height() - 1, Ink::AccentDark);
  int x = firstKeyX();
  int const y = compactLayout ? 2 : 3;
  for (auto k = keyNames(); k->key; ++k) {
    text(compactLayout ? &FONT_6x8 : &FONT_8x8, x, y, k->key, theme.accentBar, Ink::AccentDark);
    x += keyWidth(*k);
    char const * name = k->vk == fabgl::VK_F5 && m_running ? "Pause" : k->name;
    text(&FONT_6x8, x, y, name, Ink::White, Ink::AccentDark);
    x += nameWidth(*k);
  }
}


void KeysPanel::mouseDown(int mx, int my, int button)
{
  int x = firstKeyX();
  for (auto k = keyNames(); k->key; ++k) {
    int const w = keyWidth(*k) + nameWidth(*k);
    if (mx >= x - 3 && mx < x + w - 5) {
      onKey(k->vk);
      return;
    }
    x += w;
  }
}
