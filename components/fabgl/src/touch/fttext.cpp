/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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


#include <math.h>
#include <string.h>
#include <algorithm>

#include "ftapp.h"
#include "fttext.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b)              { return a < b ? a : b; }
static inline int maxOf(int a, int b)              { return a > b ? a : b; }
static inline int limit(int v, int lo, int hi)     { return v > hi ? maxOf(hi, lo) : v < lo ? lo : v; }


// bytes of the UTF-8 character that starts at s
static int charLength(char const * s)
{
  int n = 1;
  while ((s[n] & 0xc0) == 0x80)
    ++n;
  return n;
}


static int charCount(std::string const & text, int end = -1)
{
  int n = 0;
  for (int i = 0, size = end < 0 ? text.size() : end; i < size; ++i)
    n += (text[i] & 0xc0) != 0x80;
  return n;
}


static std::string charAt(std::string const & text, int index)
{
  for (size_t i = 0; i < text.size(); ) {
    int n = charLength(&text[i]);
    if (index-- == 0)
      return text.substr(i, n);
    i += n;
  }
  return std::string();
}


// capital letters, for the characters of the fonts
static std::string upper(std::string text)
{
  for (size_t i = 0; i < text.size(); ++i) {
    uint8_t c = text[i], before = i ? text[i - 1] : 0;
    if (c >= 'a' && c <= 'z')
      text[i] = c - 0x20;
    else if (before == 0xc3 && c >= 0xa0 && c <= 0xbe && c != 0xb7)
      text[i] = c - 0x20;
  }
  return text;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// KeyboardLayouts


#define SYMBOLS "1 2 3 4 5 6 7 8 9 0\n@ # € _ & - + ( ) /\n{more:1.5} * \" ' : ; ! ? {back:1.5}\n{abc:1.5} {hide} , {space:4} . {enter:1.5}"
#define MORE    "~ ` | ÷ × ¶ § ° ^ …\n£ ¥ $ ¢ = { } [ ] \\\n{123:1.5} % © ® < > ¡ ¿ {back:1.5}\n{abc:1.5} {hide} « {space:4} » {enter:1.5}"
#define BOTTOM  "\n{123:1.5} {hide} , {space:4} . {enter:1.5}"
#define SIGNS   " .…?!:; ,;'\" -–— '‘’ \"“”„ ?¿ !¡ $€£¥ 1¹½¼ 2² 3³¾ 0° +± /\\ (<[{ )>]}"

KeyboardLayout const KeyboardLayouts::English = { "English",
  "q w e r t y u i o p\na s d f g h j k l\n{shift:1.5} z x c v b n m {back:1.5}" BOTTOM, SYMBOLS, MORE,
  "q1 w2 e3éèêë r4 t5 y6ý u7úùûü i8íìîï o9óòôöõø p0 aáàâäãåæ sß cç nñ" SIGNS };

KeyboardLayout const KeyboardLayouts::Italian = { "Italiano",
  "q w e r t y u i o p\na s d f g h j k l\n{shift:1.5} z x c v b n m {back:1.5}" BOTTOM, SYMBOLS, MORE,
  "q1 w2 eèé3êë r4 t5 y6 uùú7ûü iìí8îï oòó9ôö p0 aàáâäæ sß cç nñ" SIGNS };

KeyboardLayout const KeyboardLayouts::French = { "Français",
  "a z e r t y u i o p\nq s d f g h j k l m\n{shift:1.5} w x c v b n ' {back:1.5}" BOTTOM, SYMBOLS, MORE,
  "aàâæ1ä z2 eéèêë3 r4 t5 y6ÿ uùûü7 iîï8 oôö9ø p0 cç nñ" SIGNS };

KeyboardLayout const KeyboardLayouts::German = { "Deutsch",
  "q w e r t z u i o p ü\na s d f g h j k l ö ä\n{shift:1.5} y x c v b n m ß {back:1.5}\n{123:1.5} {hide} , {space:5} . {enter:1.5}", SYMBOLS, MORE,
  "q1 w2 e3éèêë r4 t5 z6 u7úùû i8íìîï o9óòôø p0 aáàâæå cç nñ" SIGNS };

KeyboardLayout const KeyboardLayouts::Spanish = { "Español",
  "q w e r t y u i o p\na s d f g h j k l ñ\n{shift:1.5} z x c v b n m {back:1.5}" BOTTOM, SYMBOLS, MORE,
  "q1 w2 eé3èêë r4 t5 y6 uúü7ùû ií8ìîï oó9òôöº p0 aá1àâäæª cç" SIGNS };

KeyboardLayout const KeyboardLayouts::Integer = { "",
  "1 2 3 {back}\n4 5 6 -\n7 8 9 {hide}\n{left} 0 {right} {enter}", nullptr, nullptr, nullptr };

KeyboardLayout const KeyboardLayouts::Decimal = { "",
  "1 2 3 {back}\n4 5 6 -\n7 8 9 {hide}\n{left} 0 . {enter}", nullptr, nullptr, nullptr };

#undef SYMBOLS
#undef MORE
#undef BOTTOM
#undef SIGNS



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Keyboard


static constexpr float HOLD_TIME   = .4f;      // s, before the other characters or the repetitions
static constexpr float REPEAT_TIME = .07f;


Keyboard::Keyboard(KeyboardLayout const & layout)
{
  m_layouts = { &layout };
  parse();
}


void Keyboard::setLayouts(std::vector<KeyboardLayout const *> layouts, KeyboardLayout const * first)
{
  if (layouts == m_layouts || layouts.empty())
    return;
  auto i = std::find(layouts.begin(), layouts.end(), first);
  release();
  m_current = i == layouts.end() ? 0 : i - layouts.begin();
  m_layouts = std::move(layouts);
  m_shift   = 0;
  m_page    = 0;
  parse();
  requestLayout();
  invalidate();
}


// makes the keys of the page
void Keyboard::parse()
{
  auto const & l = keys();
  m_caps.clear();
  m_rows    = 0;
  m_columns = 1;
  auto s = m_page == 2 ? l.more : m_page == 1 ? l.symbols : l.letters;
  float x = 0;
  size_t first = 0;
  while (s) {
    if (*s == ' ') {
      ++s;
      continue;
    }
    if (*s == '\n' || *s == 0) {
      for (size_t i = first; i < m_caps.size(); ++i)
        m_caps[i].row = m_rows;
      m_columns = fmaxf(m_columns, x);
      first = m_caps.size();
      x     = 0;
      ++m_rows;
      if (!*s++)
        break;
      continue;
    }
    std::string token(s, strcspn(s, " \n"));
    s += token.size();
    Cap cap = { Action::Text, 0, token, x, 1, 0, Area() };
    if (token.size() > 1 && token[0] == '{') {
      auto colon = token.find(':');
      auto name  = token.substr(1, (colon == std::string::npos ? token.size() - 1 : colon) - 1);
      if (colon != std::string::npos)
        cap.width = strtof(&token[colon + 1], nullptr);
      cap.text.clear();
      static struct { char const * name; Action action; uint8_t page; } const ACTIONS[] = {
        { "shift", Action::Shift, 0 }, { "back", Action::Back, 0 },  { "enter", Action::Enter, 0 }, { "space", Action::Space, 0 },
        { "hide", Action::Hide, 0 },   { "left", Action::Left, 0 },  { "right", Action::Right, 0 }, { "abc", Action::Page, 0 },
        { "123", Action::Page, 1 },    { "more", Action::Page, 2 },
      };
      cap.action = Action::None;
      for (auto const & a : ACTIONS)
        if (name == a.name) {
          cap.action = a.action;
          cap.page   = a.page;
        }
      if (cap.action == Action::Page)
        cap.text = cap.page == 0 ? "ABC" : cap.page == 1 ? "123" : "{ }";
    }
    x += cap.width;
    m_caps.push_back(std::move(cap));
  }
}


Size Keyboard::measure(int width)
{
  return Size { width, m_rows * dp(37) + 2 * dp(4) };
}


// positions of the keys
void Keyboard::arrange()
{
  int const margin = dp(4);
  float cell = fminf((m_area.w - 2 * margin) / m_columns, dp(96));
  float rowHeight = (float) (m_area.h - 2 * margin) / m_rows;
  for (size_t i = 0; i < m_caps.size(); ) {
    // rows with less keys: in the middle
    size_t end = i;
    float  sum = 0;
    while (end < m_caps.size() && m_caps[end].row == m_caps[i].row)
      sum += m_caps[end++].width;
    float left = (m_area.w - sum * cell) / 2;
    for (; i < end; ++i) {
      auto & c = m_caps[i];
      int x1 = (int) (left + c.x * cell), x2 = (int) (left + (c.x + c.width) * cell);
      int y1 = margin + (int) (c.row * rowHeight), y2 = margin + (int) ((c.row + 1) * rowHeight);
      c.area = Area(x1, y1, x2 - x1, y2 - y1);
    }
  }
}


std::string Keyboard::label(Cap const & cap) const
{
  return cap.action == Action::Text && m_page == 0 && m_shift && charCount(cap.text) == 1 ? upper(cap.text) : cap.text;
}


// other characters of a key
std::string Keyboard::alternatives(Cap const & cap) const
{
  auto s = keys().alternatives;
  while (s && *s && cap.action == Action::Text) {
    int size = strcspn(s, " ");
    int n    = charLength(s);
    if (size > n && cap.text.compare(0, std::string::npos, s, n) == 0) {
      std::string t(s + n, size - n);
      return m_shift && m_page == 0 ? upper(t) : t;
    }
    s += size;
    while (*s == ' ')
      ++s;
  }
  return std::string();
}


void Keyboard::drawCap(Painter & painter, int index)
{
  auto & a = app();
  auto const & cap = m_caps[index];
  if (cap.action == Action::None || !painter.visible(cap.area))
    return;
  bool const vga = a.isVGA(), down = index == m_key;
  int  gap = maxOf(dp(2), 1);
  Area r(cap.area.x + gap, cap.area.y + gap, cap.area.w - 2 * gap, cap.area.h - 2 * gap);
  int  radius = minOf(dp(a.theme().radius), dp(7));
  auto card = a.color(Role::Card), raised = a.color(Role::Raised), fore = a.color(Role::Text);
  bool const letter = cap.action == Action::Text || cap.action == Action::Space;
  // commands: the color of the page, or only a line when the keyboard has the same color
  auto back = letter ? raised : a.color(Role::Background);
  bool filled = letter || (!vga && back != card);
  if (cap.action == Action::Enter || (cap.action == Action::Shift && m_shift == 2)) {
    back   = a.color(Role::Accent);
    fore   = a.color(Role::OnAccent);
    filled = true;
  } else if (cap.action == Action::Shift && m_shift == 1)
    fore = a.color(Role::Accent);
  if (down) {
    if (vga) {
      back = a.color(Role::Accent);
      fore = a.color(Role::OnAccent);
    } else
      back = mix(back, fore, 9);
    filled = true;
  }
  if (filled)
    painter.fillRound(r, radius, back);
  else
    painter.frameRound(r, radius, maxOf(dp(1), 1), raised);

  auto icon = Icon::None;
  switch (cap.action) {
    case Action::Shift: icon = Icon::Shift;        break;
    case Action::Back:  icon = Icon::Backspace;    break;
    case Action::Enter: icon = Icon::Return;       break;
    case Action::Hide:  icon = Icon::KeyboardDown; break;
    case Action::Left:  icon = Icon::Back;         break;
    case Action::Right: icon = Icon::Forward;      break;
    default: break;
  }
  if (icon != Icon::None) {
    int size = dp(20);
    painter.icon(r.x + (r.w - size) / 2, r.y + (r.h - size) / 2, icon, size, fore);
  } else if (cap.action == Action::Space) {
    std::string name = keys().name;
    if (m_layouts.size() > 1)
      name = "‹ " + name + " ›";
    painter.textIn(r, name.c_str(), a.font(TextStyle::Small), down || vga ? fore : a.color(Role::Dim), Align::Center);
  } else
    painter.textIn(r, label(cap).c_str(), a.font(cap.action == Action::Text ? TextStyle::Title : TextStyle::Strong), fore, Align::Center);
}


void Keyboard::draw(Painter & painter)
{
  for (size_t i = 0; i < m_caps.size(); ++i)
    drawCap(painter, i);
}


// the key under the finger, or the nearest one
int Keyboard::find(int x, int y) const
{
  int best = -1, distance = INT32_MAX;
  for (size_t i = 0; i < m_caps.size(); ++i) {
    auto const & r = m_caps[i].area;
    int dx = x < r.x ? r.x - x : x >= r.right() ? x - r.right() + 1 : 0;
    int dy = y < r.y ? r.y - y : y >= r.bottom() ? y - r.bottom() + 1 : 0;
    if (dx + dy < distance && m_caps[i].action != Action::None) {
      distance = dx + dy;
      best     = i;
    }
  }
  return best;
}


void Keyboard::setPage(int page)
{
  auto const & l = keys();
  if ((page == 1 && !l.symbols) || (page == 2 && !l.more) || page == m_page)
    return;
  m_page = page;
  int rows = m_rows;
  parse();
  arrange();
  if (rows != m_rows)
    requestLayout();
  invalidate();
}


void Keyboard::setShift(int value)
{
  if (value != m_shift) {
    m_shift = value;
    if (m_page == 0)
      invalidate();
  }
}


void Keyboard::send(std::string const & text)
{
  if (auto f = m_onKey)
    f(text.c_str());
  else if (auto editor = app().editor()) {
    if (text == "\b")
      editor->editKey(Key::Backspace, false);
    else if (text == "\n")
      editor->editKey(Key::Enter, false);
    else
      editor->insert(text);
  }
}


void Keyboard::act(Cap const & cap)
{
  switch (cap.action) {
    case Action::Text:
      send(label(cap));
      if (m_shift == 1)
        setShift(0);
      break;
    case Action::Space:
      send(" ");
      setPage(0);
      break;
    case Action::Enter:
      send("\n");
      break;
    case Action::Shift: {
      bool twice = m_shift == 1 && app().time() - m_shiftTime < 400;
      m_shiftTime = app().time();
      setShift(twice ? 2 : m_shift ? 0 : 1);
      break;
    }
    case Action::Hide:
      if (!m_onKey)
        app().edit(nullptr);
      break;
    case Action::Left:
    case Action::Right:
      if (auto editor = app().editor(); editor && !m_onKey)
        editor->editKey(cap.action == Action::Left ? Key::Left : Key::Right, false);
      break;
    case Action::Page:
      setPage(cap.page);
      break;
    default:
      break;
  }
}


void Keyboard::showPreview()
{
  if (!m_preview || m_key < 0)
    return;
  auto const & cap = m_caps[m_key];
  if (cap.action != Action::Text) {
    m_preview->hide();
    return;
  }
  auto a = screenArea();
  if (m_choices.empty())
    m_preview->show(cap.area.moved(a.x, a.y), label(cap), -1, dp(36));
  else
    m_preview->show(cap.area.moved(a.x, a.y), m_choices, m_choice, dp(34));
}


void Keyboard::pressed(int x, int y)
{
  release();
  m_key = find(x, y);
  if (m_key < 0)
    return;
  auto const & cap = m_caps[m_key];
  m_time    = 0;
  m_repeats = 0;
  m_sliding = false;
  m_startX  = m_slideX = x;
  invalidate(cap.area);
  if (cap.action == Action::Back) {
    m_repeats = 1;
    send("\b");
  }
  showPreview();
  startAnimation();
}


// character of the row of the other characters in front of the finger
int Keyboard::choiceAt(int x) const
{
  int const cell = m_preview->cell(), count = charCount(m_choices);
  auto const & r = m_preview->area();
  return limit((x + screenArea().x - r.x - (r.w - count * cell) / 2) / cell, 0, count - 1);
}


void Keyboard::moved(int x, int y)
{
  if (m_key < 0)
    return;
  if (!m_choices.empty()) {
    int c = choiceAt(x);
    if (c != m_choice) {
      m_choice = c;
      showPreview();
    }
    return;
  }
  auto action = m_caps[m_key].action;
  if (action == Action::Space) {
    if (!m_sliding && abs(x - m_startX) > dp(12)) {
      m_sliding = true;
      m_slideX  = x;
    }
    int const step = dp(9);
    auto editor = m_onKey ? nullptr : app().editor();
    for (; m_sliding && abs(x - m_slideX) >= step; m_slideX += x > m_slideX ? step : -step)
      if (editor)
        editor->editKey(x > m_slideX ? Key::Right : Key::Left, false);
    return;
  }
  // a letter touched by mistake: the finger goes to the right one
  int k = find(x, y);
  if (action == Action::Text && k != m_key && k >= 0 && m_caps[k].action == Action::Text) {
    invalidate(m_caps[m_key].area);
    m_key  = k;
    m_time = 0;
    invalidate(m_caps[m_key].area);
    showPreview();
  }
}


void Keyboard::released(int, int)
{
  if (m_key < 0)
    return;
  auto cap     = m_caps[m_key];
  auto chosen  = charAt(m_choices, m_choice);
  bool sliding = m_sliding;
  release();
  if (!chosen.empty()) {
    send(chosen);
    if (m_shift == 1)
      setShift(0);
  } else if (!sliding)
    act(cap);
}


void Keyboard::release()
{
  if (m_key < 0)
    return;
  invalidate(m_caps[m_key].area);
  m_key     = -1;
  m_sliding = false;
  m_choices.clear();
  if (m_preview)
    m_preview->hide();
}


bool Keyboard::animate(float seconds)
{
  if (m_key < 0)
    return false;
  m_time += seconds;
  auto const & cap = m_caps[m_key];
  if (cap.action == Action::Back)
    while (m_time > HOLD_TIME + m_repeats * REPEAT_TIME) {
      ++m_repeats;
      send("\b");
      if (m_key < 0)
        return false;
    }
  else if (m_time > HOLD_TIME && m_choices.empty()) {
    if (cap.action == Action::Space && m_layouts.size() > 1 && !m_sliding) {
      release();
      m_current = (m_current + 1) % m_layouts.size();
      if (m_preview)
        app().m_language = m_layouts[m_current];       // also the next time that the keyboard opens
      m_page    = 0;
      parse();
      arrange();
      requestLayout();
      invalidate();
      return false;
    }
    if (m_preview) {
      m_choices = alternatives(cap);
      m_choice  = 0;
      if (!m_choices.empty()) {
        // the first one is above the finger. Near the right border of the screen: in the opposite order
        int count = charCount(m_choices), cell = dp(34);
        auto a = screenArea();
        if (a.x + cap.area.x + cap.area.w / 2 - cell / 2 + count * cell + dp(8) > app().width()) {
          std::string reversed;
          for (int i = count - 1; i >= 0; --i)
            reversed += charAt(m_choices, i);
          m_choices = reversed;
          m_choice  = count - 1;
        }
        showPreview();
      }
    }
  }
  return true;
}


void KeyPreview::show(Area const & key, std::string const & text, int selected, int cell)
{
  int const margin = dp(5), count = charCount(text);
  int w = count * cell + 2 * margin, h = dp(42);
  int center = key.x + key.w / 2, x;
  if (selected < 0)
    x = center - w / 2;
  else if (center - cell / 2 + count * cell + dp(8) <= app().width())
    x = center - cell / 2 - margin;
  else
    x = center + cell / 2 + margin - w;
  x = limit(x, 0, app().width() - w);
  m_text     = text;
  m_selected = selected;
  m_cell     = cell;
  if (!m_visible)
    m_visible = true;
  Area a(x, maxOf(key.y - h - dp(2), 0), w, h);
  if (a == m_area)
    invalidate();
  else {
    invalidate();
    m_area = a;
    invalidate();
  }
}


void KeyPreview::draw(Painter & painter)
{
  auto & a = app();
  Area r(0, 0, m_area.w, m_area.h);
  int radius = minOf(dp(a.theme().radius), dp(9)), margin = dp(5);
  painter.fillRound(r, radius, a.color(Role::Accent));
  auto const & f = a.font(TextStyle::Title);
  auto back = a.color(Role::Accent), fore = a.color(Role::OnAccent);
  for (int i = 0, count = charCount(m_text); i < count; ++i) {
    Area c(margin + i * m_cell, 0, m_cell, m_area.h);
    if (i == m_selected)
      painter.fillRound(c.inset(dp(3)), minOf(radius, dp(6)), fore);
    painter.textIn(c, charAt(m_text, i).c_str(), f, i == m_selected ? back : fore, Align::Center);
  }
}


KeyboardLayer::KeyboardLayer()
  : Layer(false, false)
{
  m_side        = Side::Bottom;
  m_dismissable = false;
  m_panel->setPadding(0);
  m_keys = &m_panel->add<Keyboard>();
  auto preview = new KeyPreview;
  append(preview);
  m_keys->m_preview = preview;
}


Area KeyboardLayer::panelArea()
{
  int h = panelSize(m_area.w).h;
  return Area(0, m_area.h - h, m_area.w, h);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TextField


static constexpr char DOT[] = "•";


TextField::TextField(char const * placeholder, TextKind kind)
  : m_placeholder(placeholder), m_kind(kind)
{
  onDoubleTap([this] { selectWord(); });
  onLongPress([this] { showMenu(); });
  m_lines.push_back({ 0, 0 });
}


Font const & TextField::font() const
{
  return app().font(TextStyle::Body);
}


int TextField::boxHeight() const
{
  return m_rows == 1 ? dp(40) : m_rows * font().lineHeight + 2 * dp(10);
}


Size TextField::measure(int width)
{
  return Size { width, boxHeight() + (m_error.empty() ? 0 : app().font(TextStyle::Small).lineHeight + dp(4)) };
}


void TextField::layout()
{
  breakLines();
  reveal();
}


bool TextField::hasButton() const
{
  return m_kind == TextKind::Password || (m_rows == 1 && m_editing && !m_text.empty());
}


// where the text is
Area TextField::textArea() const
{
  int left = dp(12) + (m_icon != Icon::None ? dp(28) : 0), right = hasButton() ? dp(36) : dp(12);
  int pad  = m_rows == 1 ? (boxHeight() - font().lineHeight) / 2 : dp(10);
  return Area(left, pad, maxOf(m_area.w - left - right, 1), boxHeight() - 2 * pad);
}


std::string TextField::shownText() const
{
  if (m_kind != TextKind::Password || m_readable)
    return m_text;
  std::string s;
  for (int i = charCount(m_text); i > 0; --i)
    s += DOT;
  return s;
}


int TextField::toShown(int position) const
{
  return m_kind != TextKind::Password || m_readable ? position : charCount(m_text, position) * (int) (sizeof(DOT) - 1);
}


int TextField::fromShown(int position) const
{
  if (m_kind != TextKind::Password || m_readable)
    return position;
  int p = 0;
  for (int n = position / (int) (sizeof(DOT) - 1); n > 0 && p < (int) m_text.size(); --n)
    p = after(p);
  return p;
}


void TextField::breakLines()
{
  m_lines.clear();
  auto text = shownText();
  if (m_rows > 1) {
    int const width = textArea().w;
    for (char const * s = text.c_str(); s; ) {
      char const * next;
      int length = font().lineLength(s, width, &next);
      m_lines.push_back({ (int) (s - text.c_str()), length });
      s = next;
    }
  } else
    m_lines.push_back({ 0, (int) text.size() });
}


int TextField::lineOf(int position) const
{
  int line = 0;
  while (line + 1 < (int) m_lines.size() && m_lines[line + 1].start <= position)
    ++line;
  return line;
}


Area TextField::caretArea() const
{
  auto const & f = font();
  auto a    = textArea();
  auto text = shownText();
  int  p    = toShown(m_caret), line = lineOf(p);
  auto const & l = m_lines[line];
  int  x    = f.textWidth(text.c_str() + l.start, minOf(p - l.start, l.length));
  return Area(a.x + x - m_scrollX, a.y + line * f.lineHeight - m_scrollY, maxOf(dp(1.6f), 1), f.lineHeight);
}


// moves the text so that the cursor is visible
void TextField::reveal()
{
  auto a = textArea(), c = caretArea();
  auto const & f = font();
  int width = 0;
  if (m_rows == 1)
    width = f.textWidth(shownText().c_str()) + c.w;
  int x = m_scrollX, y = m_scrollY;
  if (c.x < a.x)
    x -= a.x - c.x;
  else if (c.right() > a.right())
    x += c.right() - a.right();
  if (c.y < a.y)
    y -= a.y - c.y;
  else if (c.bottom() > a.bottom())
    y += c.bottom() - a.bottom();
  m_scrollX = m_rows == 1 ? limit(x, 0, maxOf(width - a.w, 0)) : 0;
  m_scrollY = m_rows == 1 ? 0 : limit(y, 0, maxOf((int) m_lines.size() * f.lineHeight - a.h, 0));
}


void TextField::draw(Painter & painter)
{
  auto & a = app();
  Area box(0, 0, m_area.w, boxHeight());
  int  radius = minOf(dp(a.theme().radius), box.h / 2);
  bool const on = active();
  painter.fillRound(box, radius, a.color(Role::Background));
  auto line = !m_error.empty() ? Role::Danger : m_editing ? Role::Accent : m_hovered && on ? Role::Text : Role::Border;
  painter.frameRound(box, radius, maxOf(dp(m_editing || !m_error.empty() ? 2 : 1), 1), a.color(line));
  if (!m_error.empty())
    painter.textIn(Area(dp(12), box.h + dp(4), m_area.w - dp(24), m_area.h - box.h - dp(4)), m_error.c_str(), a.font(TextStyle::Small), a.color(Role::Danger));

  int const size = dp(20), middle = dp(40);
  if (m_icon != Icon::None)
    painter.icon(dp(11), (middle - size) / 2, m_icon, size, a.color(m_editing ? Role::Accent : Role::Dim));
  if (hasButton())
    painter.icon(m_area.w - dp(10) - size, (middle - size) / 2, m_kind == TextKind::Password ? Icon::Eye : Icon::Close, size,
                 a.color(m_kind == TextKind::Password && m_readable ? Role::Accent : Role::Dim));

  auto const & f = font();
  auto r     = textArea();
  auto state = painter.state();
  painter.clip(Area(r.x - 1, r.y - 1, r.w + 2, r.h + 2));
  if (m_text.empty()) {
    painter.textIn(Area(r.x, r.y, r.w, f.lineHeight), m_placeholder.c_str(), f, a.color(Role::Dim));
  } else {
    auto text  = shownText();
    int  from  = toShown(first()), to = toShown(last());
    auto color = a.color(on ? Role::Text : Role::Dim);
    auto back  = a.isVGA() ? a.color(Role::Raised) : mix(a.color(Role::Background), a.color(Role::Accent), 13);
    int  y     = r.y - m_scrollY;
    for (auto const & l : m_lines) {
      if (painter.visible(Area(r.x, y, r.w, f.lineHeight))) {
        auto s = text.c_str() + l.start;
        int  b = limit(from - l.start, 0, l.length), e = limit(to - l.start, 0, l.length);
        if (e > b && m_editing) {
          int x1 = f.textWidth(s, b), x2 = f.textWidth(s, e);
          painter.fill(Area(r.x - m_scrollX + x1, y, x2 - x1, f.lineHeight), back);
        }
        painter.text(r.x - m_scrollX, y, s, f, color, l.length);
      }
      y += f.lineHeight;
    }
  }
  if (m_caretOn && m_editing)
    painter.fill(caretArea(), a.color(Role::Accent));
  painter.setState(state);
}


void TextField::setError(char const * message)
{
  if (m_error != message) {
    if (m_error.empty() != !*message)
      requestLayout();
    m_error = message;
    invalidate();
  }
}


void TextField::bind(Value<std::string> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setText(value); });
  setText(value);
}


void TextField::setText(std::string const & value)
{
  if (value == m_text)
    return;
  m_text   = value;
  m_caret  = m_anchor = value.size();
  m_column = -1;
  textChanged();
}


void TextField::textChanged()
{
  breakLines();
  reveal();
  m_caretOn = m_editing;
  invalidate();
}


void TextField::changed()
{
  setError("");
  m_column = -1;
  textChanged();
  if (m_source)
    m_source->set(m_text);
  if (auto f = m_onChange)
    f(m_text);
}


// text = what remains without the selection
bool TextField::accepts(std::string const & text, char c) const
{
  if (m_kind != TextKind::Integer && m_kind != TextKind::Decimal)
    return true;
  bool negative = !text.empty() && text[0] == '-';
  if (c >= '0' && c <= '9')
    return m_caret > 0 || !negative;
  if (c == '-')
    return m_caret == 0 && !negative;
  return c == '.' && m_kind == TextKind::Decimal && text.find('.') == std::string::npos;
}


void TextField::insert(std::string const & text)
{
  auto result = m_text;
  result.erase(first(), last() - first());
  int old = m_caret, oldAnchor = m_anchor;
  m_caret = m_anchor = first();
  int count = charCount(result);
  for (size_t i = 0; i < text.size(); ) {
    int  n = charLength(&text[i]);
    auto c = text.substr(i, n);
    i += n;
    if (c == "," && m_kind == TextKind::Decimal)
      c = ".";
    bool control = (uint8_t) c[0] < 0x20;
    if (control && !(c == "\n" && m_rows > 1)) {
      if (c != "\n" && c != "\t")
        continue;
      c = " ";
    }
    if (!accepts(result, c[0]) || (m_maxLength && count >= m_maxLength))
      continue;
    result.insert(m_caret, c);
    m_caret += n;
    m_anchor = m_caret;
    ++count;
  }
  if (result == m_text && m_caret == old) {
    m_anchor = oldAnchor;
    return;
  }
  m_text = result;
  changed();
}


int TextField::before(int position) const
{
  if (position > 0)
    --position;
  while (position > 0 && (m_text[position] & 0xc0) == 0x80)
    --position;
  return position;
}


int TextField::after(int position) const
{
  return position < (int) m_text.size() ? position + charLength(&m_text[position]) : position;
}


void TextField::moveCaret(int position, bool selecting)
{
  m_caret = position;
  if (!selecting)
    m_anchor = position;
  reveal();
  m_caretOn = m_editing;
  invalidate();
}


void TextField::select(int start, int end)
{
  // never in the middle of a character
  auto fix = [this] (int p) { p = limit(p, 0, m_text.size()); return p < (int) m_text.size() && (m_text[p] & 0xc0) == 0x80 ? before(p) : p; };
  m_anchor = fix(start);
  moveCaret(fix(end), true);
}


void TextField::selectWord()
{
  auto word = [this] (int p) { uint8_t c = m_text[p]; return c >= 0x80 || isalnum(c) || c == '_'; };
  int start = m_caret, end = m_caret, size = m_text.size();
  while (start > 0 && word(start - 1))
    --start;
  while (end < size && word(end))
    ++end;
  if (start == end)
    end = after(end);
  m_column = -1;
  select(start, end);
}


// position of the text nearest to a point
int TextField::positionAt(int x, int y) const
{
  auto const & f = font();
  auto a    = textArea();
  auto text = shownText();
  int  line = m_rows == 1 ? 0 : limit((y - a.y + m_scrollY) / f.lineHeight, 0, m_lines.size() - 1);
  auto const & l = m_lines[line];
  x -= a.x - m_scrollX;
  auto s = text.c_str() + l.start;
  int  p = 0, left = 0;
  while (p < l.length) {
    int n = charLength(s + p), w = f.textWidth(s + p, n);
    if (x < left + w / 2)
      break;
    left += w;
    p    += n;
  }
  return fromShown(l.start + p);
}


void TextField::pressed(int x, int y)
{
  m_dragging = m_editing && !(hasButton() && x > m_area.w - dp(36));
  if (m_dragging) {
    m_column = -1;
    moveCaret(positionAt(x, y));
  }
}


void TextField::moved(int x, int y)
{
  if (m_dragging) {
    int p = positionAt(x, y);
    if (p != m_caret)
      moveCaret(p, true);
  }
}


void TextField::released(int x, int y)
{
  bool dragged = m_dragging;
  m_dragging = false;
  if (hasButton() && !dragged && x > m_area.w - dp(36)) {
    if (m_kind == TextKind::Password) {
      m_readable = !m_readable;
      textChanged();
    } else {
      m_text.clear();
      m_caret = m_anchor = 0;
      changed();
    }
    return;
  }
  if (!m_editing) {
    app().edit(this);
    moveCaret(positionAt(x, y));
  } else
    app().edit(this);            // the keyboard may have been closed
}


void TextField::setEditing(bool value)
{
  m_editing  = value;
  m_caretOn  = value;
  m_dragging = false;
  m_anchor   = m_caret;
  m_column   = -1;
  textChanged();                 // the button needs some room
}


void TextField::blink()
{
  m_caretOn = !m_caretOn;
  invalidate(caretArea());
}


std::vector<KeyboardLayout const *> TextField::keyboards(std::vector<KeyboardLayout const *> const & layouts) const
{
  if (m_layout)
    return { m_layout };
  if (m_kind == TextKind::Integer)
    return { &KeyboardLayouts::Integer };
  if (m_kind == TextKind::Decimal)
    return { &KeyboardLayouts::Decimal };
  if (layouts.empty())
    return { &KeyboardLayouts::English };
  return layouts;
}


bool TextField::keyPressed(Key key)
{
  if (key != Key::Enter)
    return false;
  app().edit(this, false);
  return true;
}


void TextField::submit()
{
  if (auto f = m_onSubmit) {
    f(m_text);
    // with a real keyboard the user goes on writing
    if (app().editor() == this && app().keyboardShown())
      app().edit(nullptr);
  } else if (!app().editNext() && app().keyboardShown())
    app().edit(nullptr);
}


bool TextField::editKey(Key key, bool shift)
{
  bool const selected = m_caret != m_anchor;
  if (key != Key::Up && key != Key::Down)
    m_column = -1;
  switch (key) {

    case Key::Left:
      moveCaret(selected && !shift ? first() : before(m_caret), shift);
      return true;

    case Key::Right:
      moveCaret(selected && !shift ? last() : after(m_caret), shift);
      return true;

    case Key::Up:
    case Key::Down: {
      if (m_rows == 1)
        return false;
      int line = lineOf(toShown(m_caret)) + (key == Key::Up ? -1 : 1);
      if (line < 0 || line >= (int) m_lines.size())
        return false;
      auto c = caretArea();
      if (m_column < 0)
        m_column = c.x;
      int column = m_column;
      moveCaret(positionAt(column, c.y + (key == Key::Up ? -c.h : c.h) + c.h / 2), shift);
      return true;
    }

    case Key::Home:
    case Key::End: {
      auto const & l = m_lines[lineOf(toShown(m_caret))];
      moveCaret(fromShown(key == Key::Home ? l.start : l.start + l.length), shift);
      return true;
    }

    case Key::Backspace:
    case Key::Delete: {
      int from = first(), to = last();
      if (!selected) {
        if (key == Key::Backspace)
          from = before(m_caret);
        else
          to = after(m_caret);
      }
      if (from < to) {
        m_text.erase(from, to - from);
        m_caret = m_anchor = from;
        changed();
      }
      return true;
    }

    case Key::Enter:
      if (m_rows > 1)
        insert("\n");
      else
        submit();
      return true;

    case Key::SelectAll:
      select(0, m_text.size());
      return true;

    case Key::Copy:
    case Key::Cut:
      if (selected && m_kind != TextKind::Password) {
        app().setClipboard(selection());
        if (key == Key::Cut)
          insert("");
      }
      return true;

    case Key::Paste:
      insert(app().clipboard());
      return true;

    default:
      return false;
  }
}


void TextField::showMenu()
{
  auto & a = app();
  a.edit(this);
  if (m_text.empty() && a.clipboard().empty())
    return;
  a.m_keepEditing = true;
  auto & menu = a.show<Menu>(*this);
  a.m_keepEditing = false;
  // the field may be removed while the menu is open
  auto add = [&menu] (char const * text, Key key) {
    menu.addItem(text, [key] { if (auto f = app().editor()) f->editKey(key, false); });
  };
  if (m_caret != m_anchor && m_kind != TextKind::Password) {
    add("Cut", Key::Cut);
    add("Copy", Key::Copy);
  }
  if (!a.clipboard().empty())
    add("Paste", Key::Paste);
  if (!m_text.empty())
    add("Select all", Key::SelectAll);
}


} } // end of namespaces
