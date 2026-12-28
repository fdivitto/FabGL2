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


#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include "uicodeeditor.h"
#include "devdrivers/keyboard.h"


namespace fabgl {


// maximum memory used by the undo list (texts + items)
static constexpr int UNDO_MAX_BYTES = 24576;
static constexpr int UNDO_ITEM_COST = 32;


char * uiCodeEditor::s_clipboard = nullptr;


static bool isWordChar(char c)
{
  return isalnum((uint8_t)c) || c == '_' || c == '$' || (uint8_t)c >= 0x80;
}


static int letterKey(VirtualKey vk)
{
  if (vk >= VK_a && vk <= VK_z)
    return 'a' + (vk - VK_a);
  if (vk >= VK_A && vk <= VK_Z)
    return 'a' + (vk - VK_A);
  return 0;
}


uiCodeEditor::uiCodeEditor(uiWindow * parent, char const * text, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiScrollableControl(parent, pos, size, visible, 0),
    m_curLine(0),
    m_curCol(0),
    m_selLine(0),
    m_selCol(0),
    m_wantCol(0),
    m_topLine(0),
    m_leftCol(0),
    m_maxWidth(0),
    m_wantX(0),
    m_wantXLine(-1),
    m_wantXCol(-1),
    m_markedLine(-1),
    m_modified(false),
    m_selecting(false),
    m_gutterWidth(0),
    m_classes(nullptr),
    m_classesSize(0),
    m_codepage(nullptr),
    m_undoGroup(1),
    m_undoBytes(0),
    m_lastWasTyping(false)
{
  objectType().uiCodeEditor = true;

  windowProps().focusable = true;

  windowStyle().defaultCursor = CursorName::CursorTextInput;
  windowStyle().borderColor   = RGB888(64, 64, 64);
  windowStyle().borderSize    = 1;

  if (app()) {
    m_codeEditorStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  setText(text);
}


uiCodeEditor::~uiCodeEditor()
{
  clearLines();
  clearUndo(m_undo);
  clearUndo(m_redo);
  free(m_classes);
}


void uiCodeEditor::setClipboard(char const * text)
{
  free(s_clipboard);
  s_clipboard = text ? strdup(text) : nullptr;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// text storage


void uiCodeEditor::clearLines()
{
  for (auto & l : m_lines)
    free(l.text);
  m_lines.clear();
}


void uiCodeEditor::ensureCapacity(Line & l, int length)
{
  if (length + 1 > l.capacity || l.text == nullptr) {
    int cap = (length + 1 + 15) & ~15;
    auto p = (char *) realloc(l.text, cap);
    if (p) {
      l.text     = p;
      l.capacity = cap;
    }
  }
}


// expands TABs, removes CR and the other control characters (LF kept), returns a malloc'ed buffer
static char * normalizeText(char const * text, int length, int startCol, int tabSize, int * outLength)
{
  if (tabSize < 1)
    tabSize = 1;
  // compute size
  int size = 0;
  for (int i = 0, col = startCol; i < length; ++i) {
    char c = text[i];
    if (c == '\n') {
      ++size;
      col = 0;
    } else if (c == '\t') {
      int n = tabSize - (col % tabSize);
      size += n;
      col  += n;
    } else if ((uint8_t)c >= 0x20 && c != 0x7f) {
      ++size;
      ++col;
    }
  }
  auto r = (char *) malloc(size + 1);
  if (!r) {
    *outLength = 0;
    return nullptr;
  }
  int j = 0;
  for (int i = 0, col = startCol; i < length; ++i) {
    char c = text[i];
    if (c == '\n') {
      r[j++] = c;
      col = 0;
    } else if (c == '\t') {
      int n = tabSize - (col % tabSize);
      while (n--) {
        r[j++] = ' ';
        ++col;
      }
    } else if ((uint8_t)c >= 0x20 && c != 0x7f) {
      r[j++] = c;
      ++col;
    }
  }
  r[j] = 0;
  *outLength = j;
  return r;
}


// inserts normalized text (only LF and printable characters)
void uiCodeEditor::rawInsert(int line, int col, char const * text, int length, int * endLine, int * endCol)
{
  int startLine = line;

  // detach the tail of the line
  Line * cur = &m_lines[line];
  int tailLength = cur->length - col;
  char * tail = nullptr;
  if (tailLength > 0) {
    tail = (char *) malloc(tailLength);
    if (tail)
      memcpy(tail, cur->text + col, tailLength);
    else
      tailLength = 0;
  }
  cur->length = col;

  int start = 0;
  for (int i = 0; i <= length; ++i) {
    if (i == length || text[i] == '\n') {
      int n = i - start;
      if (n > 0) {
        cur = &m_lines[line];
        ensureCapacity(*cur, cur->length + n);
        if (cur->length + n < cur->capacity) {
          memcpy(cur->text + cur->length, text + start, n);
          cur->length += n;
        }
      }
      if (i < length) {
        // new line
        Line nl = { nullptr, 0, 0 };
        ensureCapacity(nl, 0);
        nl.text[0] = 0;
        m_lines.insert(m_lines.begin() + line + 1, nl);
        ++line;
      }
      start = i + 1;
    }
  }

  *endLine = line;
  *endCol  = m_lines[line].length;

  // lines inserted above a line: its tag moves down with the text
  if (col == 0 && line > startLine && tailLength > 0) {
    m_lines[line].tag      = m_lines[startLine].tag;
    m_lines[startLine].tag = 0;
  }

  // reattach the tail
  if (tailLength > 0) {
    cur = &m_lines[line];
    ensureCapacity(*cur, cur->length + tailLength);
    if (cur->length + tailLength < cur->capacity) {
      memcpy(cur->text + cur->length, tail, tailLength);
      cur->length += tailLength;
    }
  }
  free(tail);
  for (int i = startLine; i <= *endLine; ++i)
    m_lines[i].text[m_lines[i].length] = 0;
}


// deletes from line1,col1 (included) to line2,col2 (excluded), returns the deleted text (malloc'ed)
char * uiCodeEditor::rawDelete(int line1, int col1, int line2, int col2, int * length)
{
  // size of the removed text
  int size = 0;
  if (line1 == line2)
    size = col2 - col1;
  else {
    size = m_lines[line1].length - col1 + 1;
    for (int i = line1 + 1; i < line2; ++i)
      size += m_lines[i].length + 1;
    size += col2;
  }
  char * r = (char *) malloc(size + 1);
  int j = 0;
  if (r) {
    if (line1 == line2) {
      memcpy(r, m_lines[line1].text + col1, size);
      j = size;
    } else {
      int n = m_lines[line1].length - col1;
      memcpy(r + j, m_lines[line1].text + col1, n);
      j += n;
      r[j++] = '\n';
      for (int i = line1 + 1; i < line2; ++i) {
        memcpy(r + j, m_lines[i].text, m_lines[i].length);
        j += m_lines[i].length;
        r[j++] = '\n';
      }
      memcpy(r + j, m_lines[line2].text, col2);
      j += col2;
    }
    r[j] = 0;
  }
  *length = j;

  // remove
  Line & l1 = m_lines[line1];
  if (line1 == line2) {
    memmove(l1.text + col1, l1.text + col2, l1.length - col2);
    l1.length -= col2 - col1;
  } else {
    Line & l2 = m_lines[line2];
    int tail = l2.length - col2;
    ensureCapacity(l1, col1 + tail);
    memcpy(l1.text + col1, l2.text + col2, tail);
    l1.length = col1 + tail;
    if (col1 == 0)
      l1.tag = l2.tag;      // the whole line1 has been removed
    for (int i = line1 + 1; i <= line2; ++i)
      free(m_lines[i].text);
    m_lines.erase(m_lines.begin() + line1 + 1, m_lines.begin() + line2 + 1);
  }
  m_lines[line1].text[m_lines[line1].length] = 0;
  return r;
}


void uiCodeEditor::setText(char const * text)
{
  clearLines();
  Line l = { nullptr, 0, 0 };
  ensureCapacity(l, 0);
  l.text[0] = 0;
  m_lines.push_back(l);
  if (text) {
    int len;
    char * norm = normalizeText(text, strlen(text), 0, m_codeEditorProps.indentSize, &len);
    if (norm) {
      int el, ec;
      rawInsert(0, 0, norm, len, &el, &ec);
      free(norm);
    }
  }
  m_lines.shrink_to_fit();
  clearUndo(m_undo);
  clearUndo(m_redo);
  m_curLine = m_curCol = m_selLine = m_selCol = m_wantCol = 0;
  m_markedLine = -1;
  m_modified = false;
  updateMaxWidth();
  setScrollBar(uiOrientation::Vertical, 0, VScrollBarVisible(), VScrollBarRange(), false);
  setScrollBar(uiOrientation::Horizontal, 0, HScrollBarVisible(), HScrollBarRange(), false);
  m_topLine = m_leftCol = 0;
  updateScrollBars();
  repaint();
  updateCaret();
  onCursorMove();
}


int uiCodeEditor::getText(char * buffer, int bufferSize)
{
  int size = 1;
  for (int i = 0; i < lineCount(); ++i)
    size += m_lines[i].length + (i < lineCount() - 1 ? 1 : 0);
  if (buffer && bufferSize > 0) {
    int j = 0;
    for (int i = 0; i < lineCount() && j < bufferSize - 1; ++i) {
      int n = imin(m_lines[i].length, bufferSize - 1 - j);
      memcpy(buffer + j, m_lines[i].text, n);
      j += n;
      if (i < lineCount() - 1 && j < bufferSize - 1)
        buffer[j++] = '\n';
    }
    buffer[j] = 0;
  }
  return size;
}


char * uiCodeEditor::getText()
{
  int size = getText(nullptr, 0);
  char * r = (char *) malloc(size);
  if (r)
    getText(r, size);
  return r;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// undo


void uiCodeEditor::clearUndo(std::vector<UndoItem> & list)
{
  for (auto & item : list)
    free(item.text);
  list.clear();
  if (&list == &m_undo)
    m_undoBytes = 0;
}


void uiCodeEditor::addUndo(bool isInsert, int line, int col, char const * text, int length)
{
  clearUndo(m_redo);
  if (!text)
    return;

  // merge consecutive typing
  if (isInsert && !m_undo.empty() && memchr(text, '\n', length) == nullptr) {
    auto & last = m_undo.back();
    if (last.isInsert && last.group == m_undoGroup && last.line == line && last.col + last.length == col &&
        memchr(last.text, '\n', last.length) == nullptr) {
      auto p = (char *) realloc(last.text, last.length + length + 1);
      if (p) {
        memcpy(p + last.length, text, length);
        p[last.length + length] = 0;
        last.text    = p;
        last.length += length;
        m_undoBytes += length;
        free((void *)text);
        return;
      }
    }
  }

  m_undo.push_back(UndoItem { isInsert, line, col, (char *)text, length, m_undoGroup });
  m_undoBytes += length + UNDO_ITEM_COST;

  // limit memory (keeps at least the last group)
  while (m_undoBytes > UNDO_MAX_BYTES && m_undo.size() > 1 && m_undo.front().group != m_undoGroup) {
    m_undoBytes -= m_undo.front().length + UNDO_ITEM_COST;
    free(m_undo.front().text);
    m_undo.erase(m_undo.begin());
  }
}


// end position of a text inserted at line,col
static void textEnd(char const * text, int length, int line, int col, int * endLine, int * endCol)
{
  for (int i = 0; i < length; ++i) {
    if (text[i] == '\n') {
      ++line;
      col = 0;
    } else
      ++col;
  }
  *endLine = line;
  *endCol  = col;
}


void uiCodeEditor::applyUndo(std::vector<UndoItem> & from, std::vector<UndoItem> & to)
{
  if (from.empty() || m_codeEditorProps.readOnly)
    return;
  int prevLine = m_curLine;
  bool hadSel = hasSelection();
  uint32_t group = from.back().group;
  ++m_undoGroup;
  int firstLine = from.back().line;
  bool multi = false;
  while (!from.empty() && from.back().group == group) {
    UndoItem item = from.back();
    from.pop_back();
    if (&from == &m_undo)
      m_undoBytes -= item.length + UNDO_ITEM_COST;
    int el, ec;
    textEnd(item.text, item.length, item.line, item.col, &el, &ec);
    if (item.isInsert) {
      int len;
      free(rawDelete(item.line, item.col, el, ec, &len));
      m_curLine = item.line;
      m_curCol  = item.col;
    } else {
      rawInsert(item.line, item.col, item.text, item.length, &el, &ec);
      m_curLine = el;
      m_curCol  = ec;
    }
    multi = multi || el != item.line;
    firstLine = imin(firstLine, item.line);
    item.isInsert = !item.isInsert;
    item.group    = m_undoGroup;
    to.push_back(item);
    if (&to == &m_undo)
      m_undoBytes += item.length + UNDO_ITEM_COST;
  }
  ++m_undoGroup;
  m_selLine = m_curLine;
  m_selCol  = m_curCol;
  m_wantCol = m_curCol;
  m_lastWasTyping = false;
  textChanged(firstLine, multi);
  cursorMoved(prevLine, hadSel || multi);
}


void uiCodeEditor::undo()
{
  applyUndo(m_undo, m_redo);
}


void uiCodeEditor::redo()
{
  // applyUndo() on the redo list must not clear it (addUndo is not used there)
  applyUndo(m_redo, m_undo);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// editing


void uiCodeEditor::selectionRange(int * line1, int * col1, int * line2, int * col2)
{
  if (m_selLine < m_curLine || (m_selLine == m_curLine && m_selCol < m_curCol)) {
    *line1 = m_selLine;
    *col1  = m_selCol;
    *line2 = m_curLine;
    *col2  = m_curCol;
  } else {
    *line1 = m_curLine;
    *col1  = m_curCol;
    *line2 = m_selLine;
    *col2  = m_selCol;
  }
}


char * uiCodeEditor::selectedText(int * length)
{
  int l1, c1, l2, c2;
  selectionRange(&l1, &c1, &l2, &c2);
  int size = 0;
  for (int i = l1; i <= l2; ++i)
    size += m_lines[i].length + 1;
  char * r = (char *) malloc(size + 1);
  int j = 0;
  if (r) {
    for (int i = l1; i <= l2; ++i) {
      int from = (i == l1 ? c1 : 0);
      int to   = (i == l2 ? c2 : m_lines[i].length);
      memcpy(r + j, m_lines[i].text + from, to - from);
      j += to - from;
      if (i < l2)
        r[j++] = '\n';
    }
    r[j] = 0;
  }
  *length = j;
  return r;
}


void uiCodeEditor::textChanged(int firstLine, bool multiLine)
{
  m_modified = true;
  if (m_markedLine >= 0) {
    int old = m_markedLine;
    m_markedLine = -1;
    repaintLines(old, old);
  }
  updateMaxWidth();
  int prevGutter = m_gutterWidth;
  updateScrollBars();
  if (gutterWidth() != prevGutter)
    repaintText();
  else
    repaintLines(firstLine, multiLine ? -1 : firstLine);
  onChange();
}


void uiCodeEditor::deleteSelection()
{
  if (!hasSelection())
    return;
  int l1, c1, l2, c2;
  selectionRange(&l1, &c1, &l2, &c2);
  int len;
  char * t = rawDelete(l1, c1, l2, c2, &len);
  addUndo(false, l1, c1, t, len);
  m_curLine = m_selLine = l1;
  m_curCol  = m_selCol  = c1;
  m_wantCol = c1;
  textChanged(l1, l1 != l2);
}


// inserts at cursor (selection already removed), text not normalized
void uiCodeEditor::editInsert(char const * text, int length)
{
  int len;
  char * norm = normalizeText(text, length, m_curCol, m_codeEditorProps.indentSize, &len);
  if (!norm)
    return;
  if (len == 0) {
    free(norm);
    return;
  }
  int line = m_curLine, col = m_curCol;
  int el, ec;
  rawInsert(line, col, norm, len, &el, &ec);
  addUndo(true, line, col, norm, len);
  m_curLine = m_selLine = el;
  m_curCol  = m_selCol  = ec;
  m_wantCol = ec;
  textChanged(line, el != line);
}


void uiCodeEditor::insertText(char const * text)
{
  if (m_codeEditorProps.readOnly || !text)
    return;
  int prevLine = m_curLine;
  bool hadSel = hasSelection();
  endGroup();
  m_lastWasTyping = false;
  deleteSelection();
  editInsert(text, strlen(text));
  endGroup();
  cursorMoved(prevLine, hadSel);
}


void uiCodeEditor::copy()
{
  if (!hasSelection())
    return;
  int len;
  char * t = selectedText(&len);
  if (t) {
    free(s_clipboard);
    s_clipboard = t;
  }
}


void uiCodeEditor::cut()
{
  if (m_codeEditorProps.readOnly || !hasSelection())
    return;
  copy();
  int prevLine = m_curLine;
  endGroup();
  m_lastWasTyping = false;
  deleteSelection();
  endGroup();
  cursorMoved(prevLine, true);
}


void uiCodeEditor::paste()
{
  if (s_clipboard && s_clipboard[0])
    insertText(s_clipboard);
}


int uiCodeEditor::firstNonBlank(int line)
{
  auto & l = m_lines[line];
  int i = 0;
  while (i < l.length && l.text[i] == ' ')
    ++i;
  return i;
}


void uiCodeEditor::indentLines(bool unindent)
{
  int l1, c1, l2, c2;
  selectionRange(&l1, &c1, &l2, &c2);
  if (l2 > l1 && c2 == 0)
    --l2;   // selection ends at the start of a line: that line is not included
  int n = imax(1, m_codeEditorProps.indentSize);
  endGroup();
  m_lastWasTyping = false;
  bool changed = false;
  for (int i = l1; i <= l2; ++i) {
    if (unindent) {
      int k = imin(n, firstNonBlank(i));
      if (k > 0) {
        int len;
        char * t = rawDelete(i, 0, i, k, &len);
        addUndo(false, i, 0, t, len);
        if (m_curLine == i)
          m_curCol = imax(0, m_curCol - k);
        if (m_selLine == i)
          m_selCol = imax(0, m_selCol - k);
        changed = true;
      }
    } else if (m_lines[i].length > 0 || l1 == l2) {
      char * sp = (char *) malloc(n + 1);
      if (sp) {
        memset(sp, ' ', n);
        sp[n] = 0;
        int el, ec;
        rawInsert(i, 0, sp, n, &el, &ec);
        addUndo(true, i, 0, sp, n);
        if (m_curLine == i && (m_curCol > 0 || l1 == l2))
          m_curCol += n;
        if (m_selLine == i && (m_selCol > 0 || l1 == l2))
          m_selCol += n;
        changed = true;
      }
    }
  }
  endGroup();
  if (changed) {
    m_wantCol = m_curCol;
    textChanged(l1, true);
    cursorMoved(m_curLine, true);
  }
}


void uiCodeEditor::setMarkedLine(int line)
{
  if (line != m_markedLine) {
    int old = m_markedLine;
    m_markedLine = (line >= 0 && line < lineCount()) ? line : -1;
    if (old >= 0)
      repaintLines(old, old);
    if (m_markedLine >= 0)
      repaintLines(m_markedLine, m_markedLine);
  }
}


bool uiCodeEditor::find(char const * text, bool caseSensitive, bool fromCursor)
{
  int n = text ? strlen(text) : 0;
  if (n == 0)
    return false;
  int startLine = 0, startCol = 0;
  if (fromCursor) {
    // start after the cursor (or after the selection start, to find the next occurrence)
    startLine = m_curLine;
    startCol  = m_curCol;
  }
  int count = lineCount();
  for (int k = 0; k <= count; ++k) {
    int li = (startLine + k) % count;
    auto & l = m_lines[li];
    int from = (k == 0) ? startCol : 0;
    for (int c = from; c + n <= l.length; ++c) {
      if (k == count && c >= startCol)
        break;  // wrapped back to the start line
      bool match = caseSensitive ? (strncmp(l.text + c, text, n) == 0) : (strncasecmp(l.text + c, text, n) == 0);
      if (match) {
        int prevLine = m_curLine;
        m_selLine = li;
        m_selCol  = c;
        m_curLine = li;
        m_curCol  = c + n;
        m_wantCol = m_curCol;
        cursorMoved(prevLine, true);
        return true;
      }
    }
  }
  return false;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// cursor and scrolling


Rect uiCodeEditor::textArea()
{
  return uiScrollableControl::clientRect(uiOrigin::Window);
}


// width of a character of the font (fixed or variable width). With variable width fonts a space is as wide as
// an "n", so the indentation stays visible
int uiCodeEditor::charWidth(uint8_t c)
{
  auto font = m_codeEditorStyle.textFont;
  if (!font->chptr)
    return font->width;
  if (c == ' ')
    c = 'n';
  return font->data[font->chptr[c]];
}


void uiCodeEditor::drawChar(int x, int y, uint8_t c)
{
  auto font = m_codeEditorStyle.textFont;
  if (font->chptr && c == ' ') {
    // background only (the space is wider than its glyph; the text is drawn with FillBackground)
    canvas()->fillRectangle(x, y, x + charWidth(c) - 1, y + font->height - 1);
  } else if (font->chptr) {
    uint8_t const * glyph = font->data + font->chptr[c];
    canvas()->drawGlyph(x, y, glyph[0], font->height, glyph + 1, 0);
  } else
    canvas()->drawGlyph(x, y, font->width, font->height, font->data, c);
}


// widest digit (line numbers are right aligned in cells of this width)
int uiCodeEditor::digitWidth()
{
  int w = 1;
  for (int c = '0'; c <= '9'; ++c)
    w = imax(w, charWidth(c));
  return w;
}


// horizontal scroll unit in pixels (the scroll bars move by units)
int uiCodeEditor::scrollUnit()
{
  return imax(1, charWidth('n'));
}


// x of a column, relative to the start of the line
int uiCodeEditor::xOfColumn(int line, int col)
{
  auto & l = m_lines[line];
  col = imin(col, l.length);
  auto font = m_codeEditorStyle.textFont;
  if (!font->chptr)
    return col * font->width;
  int x = 0;
  for (int i = 0; i < col; ++i)
    x += charWidth(l.text[i]);
  return x;
}


// column whose left edge is nearest to x (relative to the start of the line)
int uiCodeEditor::columnAtX(int line, int x)
{
  auto & l = m_lines[line];
  if (x <= 0)
    return 0;
  int cx = 0;
  for (int i = 0; i < l.length; ++i) {
    int w = charWidth(l.text[i]);
    if (x < cx + (w + 1) / 2)
      return i;
    cx += w;
  }
  return l.length;
}


void uiCodeEditor::updateMaxWidth()
{
  m_maxWidth = 0;
  for (int i = 0; i < lineCount(); ++i)
    m_maxWidth = imax(m_maxWidth, xOfColumn(i, m_lines[i].length));
}


// up, down, page up, page down: keeps the x of the column where the vertical movement started
void uiCodeEditor::moveVertically(int line, bool select)
{
  int wantX = (m_wantXLine == m_curLine && m_wantXCol == m_curCol) ? m_wantX : xOfColumn(m_curLine, m_curCol);
  line = iclamp(line, 0, lineCount() - 1);
  moveCursor(line, columnAtX(line, wantX), select, true);
  m_wantX     = wantX;
  m_wantXLine = m_curLine;
  m_wantXCol  = m_curCol;
}


int uiCodeEditor::gutterWidth()
{
  int const margin = m_codeEditorProps.marginWidth;
  if (!m_codeEditorProps.showLineNumbers)
    return margin + 2;
  int digits = 1;
  for (int n = lineCount(); n >= 10; n /= 10)
    ++digits;
  digits = imax(3, digits);
  return margin + (digits + 1) * digitWidth() + 2;
}


int uiCodeEditor::rows()
{
  return imax(1, textArea().height() / m_codeEditorStyle.textFont->height);
}


int uiCodeEditor::columns()
{
  return imax(1, (textArea().width() - gutterWidth()) / scrollUnit());
}


void uiCodeEditor::updateScrollBars()
{
  // make sure both scroll bars are present (stable client area) before computing rows and columns
  if (VScrollBarRange() == 0 || (HScrollBarRange() == 0 && m_codeEditorProps.showHScrollBar)) {
    uiScrollableControl::setScrollBar(uiOrientation::Vertical, 0, 1, 1, false);
    uiScrollableControl::setScrollBar(uiOrientation::Horizontal, 0, 1, 1, false);
  }
  int r = rows(), c = columns();
  setScrollBar(uiOrientation::Vertical, m_topLine, r, lineCount() + r - 1);
  int su = scrollUnit();
  setScrollBar(uiOrientation::Horizontal, m_leftCol, c, (m_maxWidth + su - 1) / su + c);
}


void uiCodeEditor::setScrollBar(uiOrientation orientation, int position, int visible, int range, bool repaintScrollbar)
{
  if (orientation == uiOrientation::Horizontal && !m_codeEditorProps.showHScrollBar)
    position = visible = range = 0;   // no horizontal scroll bar
  uiScrollableControl::setScrollBar(orientation, position, visible, range, repaintScrollbar);
  if (orientation == uiOrientation::Vertical) {
    if (VScrollBarPos() != m_topLine) {
      m_topLine = VScrollBarPos();
      repaintText();
      updateCaret();
    }
  } else {
    if (HScrollBarPos() != m_leftCol) {
      m_leftCol = HScrollBarPos();
      repaintText();
      updateCaret();
    }
  }
}


void uiCodeEditor::ensureCursorVisible()
{
  int r = rows(), c = columns();
  int top = m_topLine;
  if (m_curLine < top)
    top = m_curLine;
  else if (m_curLine >= top + r)
    top = m_curLine - r + 1;
  // horizontally in scroll units: the caret x must be inside the visible units
  int su = scrollUnit();
  int caret = xOfColumn(m_curLine, m_curCol) / su;
  int left = m_leftCol;
  if (caret < left)
    left = imax(0, caret - c / 4);
  else if (caret >= left + c)
    left = caret - c + 1 + c / 4;
  if (top != m_topLine)
    setScrollBar(uiOrientation::Vertical, top, r, lineCount() + r - 1);
  if (left != m_leftCol)
    setScrollBar(uiOrientation::Horizontal, left, c, imax((m_maxWidth + su - 1) / su, left) + c);
}


void uiCodeEditor::updateCaret()
{
  if (!app() || !hasFocus())
    return;
  Rect area = textArea();
  int fh = m_codeEditorStyle.textFont->height;
  int row = m_curLine - m_topLine;
  int cx = xOfColumn(m_curLine, m_curCol) - m_leftCol * scrollUnit();
  int gw = gutterWidth();
  if (row >= 0 && row < rows() && cx >= 0 && area.X1 + gw + cx <= area.X2) {
    int x = area.X1 + gw + cx;
    int y = area.Y1 + row * fh;
    Line const & line = m_lines[m_curLine];
    int cw = charWidth(m_curCol < line.length ? line.text[m_curCol] : ' ');
    switch (m_codeEditorProps.caretShape) {
      case uiCaretShape::Underscore:
        app()->setCaret(Rect(x, y + fh - 2, x + cw - 1, y + fh - 1));
        break;
      case uiCaretShape::Block:
        app()->setCaret(Rect(x, y, x + cw - 1, y + fh - 1));
        break;
      default:
        app()->setCaret(Rect(x, y, x + 1, y + fh - 1));
        break;
    }
  } else
    app()->setCaret(Rect(-4, -4, -3, -3));  // out of the window: hidden
}


void uiCodeEditor::repaintText()
{
  repaint(textArea());
}


// last = -1 means up to the end of the area
void uiCodeEditor::repaintLines(int first, int last)
{
  Rect area = textArea();
  int fh = m_codeEditorStyle.textFont->height;
  int r1 = imax(0, first - m_topLine);
  if (r1 > rows())
    return;
  int y1 = area.Y1 + r1 * fh;
  int y2 = area.Y2;
  if (last >= 0) {
    int r2 = last - m_topLine;
    if (r2 < 0)
      return;
    y2 = imin(area.Y2, area.Y1 + (r2 + 1) * fh - 1);
  }
  if (y1 <= y2)
    repaint(Rect(area.X1, y1, area.X2, y2));
}


void uiCodeEditor::repaintMargin(int first, int last)
{
  int const margin = m_codeEditorProps.marginWidth;
  if (margin == 0)
    return;
  Rect area = textArea();
  int fh = m_codeEditorStyle.textFont->height;
  int y1 = area.Y1 + imax(0, first - m_topLine) * fh;
  int y2 = last < 0 ? area.Y2 : imin(area.Y2, area.Y1 + (last - m_topLine + 1) * fh - 1);
  if (y1 <= y2)
    repaint(Rect(area.X1, y1, area.X1 + margin - 1, y2));
}


void uiCodeEditor::setLineTag(int line, uint8_t value)
{
  if (line >= 0 && line < lineCount() && m_lines[line].tag != value) {
    m_lines[line].tag = value;
    repaintMargin(line, line);
  }
}


// called after the cursor or the selection changed
void uiCodeEditor::cursorMoved(int prevLine, bool hadSelection)
{
  ensureCursorVisible();
  if (hadSelection || hasSelection()) {
    // selection changed: repaint the lines between the previous and the new cursor line, and the selection
    int l1, c1, l2, c2;
    selectionRange(&l1, &c1, &l2, &c2);
    int a = imin(imin(prevLine, m_curLine), l1);
    int b = imax(imax(prevLine, m_curLine), l2);
    if (hadSelection && !hasSelection())
      repaintText();  // the old selection may be anywhere
    else
      repaintLines(a, b);
  }
  if (prevLine != m_curLine && m_codeEditorProps.showLineNumbers) {
    // current line number color
    Rect area = textArea();
    int fh = m_codeEditorStyle.textFont->height;
    int gw = gutterWidth();
    for (int l : { prevLine, m_curLine }) {
      int r = l - m_topLine;
      if (r >= 0 && r <= rows())
        repaint(Rect(area.X1, area.Y1 + r * fh, area.X1 + gw - 1, area.Y1 + (r + 1) * fh - 1));
    }
  }
  updateCaret();
  onCursorMove();
}


void uiCodeEditor::moveCursor(int line, int col, bool select, bool keepWantCol)
{
  int prevLine = m_curLine;
  bool hadSel = hasSelection();
  line = iclamp(line, 0, lineCount() - 1);
  col  = iclamp(col, 0, m_lines[line].length);
  m_curLine = line;
  m_curCol  = col;
  if (!keepWantCol)
    m_wantCol = col;
  if (!select) {
    m_selLine = line;
    m_selCol  = col;
  }
  if (m_lastWasTyping) {
    m_lastWasTyping = false;
    endGroup();
  }
  cursorMoved(prevLine, hadSel);
}


void uiCodeEditor::setCursor(int line, int column, bool select)
{
  moveCursor(line, column, select);
}


void uiCodeEditor::appendText(char const * text, int maxLines)
{
  int length = (int) strlen(text);
  if (length == 0)
    return;
  char * norm = (char *) malloc(length + 1);
  if (!norm)
    return;
  int n = 0;
  for (int i = 0; i < length; ++i)
    if (text[i] != '\r')
      norm[n++] = text[i] == '\t' ? ' ' : text[i];
  int prevLine = m_curLine;
  bool hadSelection = hasSelection();
  int last = lineCount() - 1;
  int el, ec;
  rawInsert(last, m_lines[last].length, norm, n, &el, &ec);
  free(norm);
  int first = last;
  if (maxLines > 0 && lineCount() > maxLines) {
    int len;
    free(rawDelete(0, 0, lineCount() - maxLines, 0, &len));
    first = 0;
    prevLine = 0;
    m_markedLine = -1;
  }
  m_curLine = m_selLine = lineCount() - 1;
  m_curCol  = m_selCol  = m_lines[m_curLine].length;
  m_wantCol = m_curCol;
  bool modified = m_modified;
  textChanged(first, true);
  m_modified = modified;
  cursorMoved(prevLine, hadSelection);
}


void uiCodeEditor::styleChanged()
{
  updateMaxWidth();
  updateScrollBars();
  ensureCursorVisible();
  repaint();
  updateCaret();
}


void uiCodeEditor::gotoLine(int line)
{
  line = iclamp(line, 0, lineCount() - 1);
  int r = rows();
  setScrollBar(uiOrientation::Vertical, imax(0, line - r / 2), r, lineCount() + r - 1);
  moveCursor(line, 0, false);
}


void uiCodeEditor::selectAll()
{
  int prevLine = m_curLine;
  m_selLine = 0;
  m_selCol  = 0;
  m_curLine = lineCount() - 1;
  m_curCol  = m_lines[m_curLine].length;
  m_wantCol = m_curCol;
  cursorMoved(prevLine, true);
}


void uiCodeEditor::positionAt(int x, int y, int * line, int * col)
{
  Rect area = textArea();
  int fh = m_codeEditorStyle.textFont->height;
  int row = (y - area.Y1) / fh;
  if (y < area.Y1)
    row = -1;
  int l = iclamp(m_topLine + row, 0, lineCount() - 1);
  // left of the text (gutter): one unit before the first visible one, to scroll while selecting
  int su = scrollUnit();
  int cx = x - area.X1 - gutterWidth();
  int lx = m_leftCol * su + (cx < 0 ? (cx < -su ? -su : 0) : cx);
  *line = l;
  *col  = columnAtX(l, lx);
}


void uiCodeEditor::selectWordAt(int line, int col)
{
  auto & l = m_lines[line];
  int a = col, b = col;
  if (a < l.length && isWordChar(l.text[a])) {
    while (a > 0 && isWordChar(l.text[a - 1]))
      --a;
    while (b < l.length && isWordChar(l.text[b]))
      ++b;
  } else if (a > 0 && isWordChar(l.text[a - 1])) {
    while (a > 0 && isWordChar(l.text[a - 1]))
      --a;
  }
  int prevLine = m_curLine;
  m_selLine = line;
  m_selCol  = a;
  m_curLine = line;
  m_curCol  = b;
  m_wantCol = b;
  cursorMoved(prevLine, true);
}


void uiCodeEditor::handleMouseDown(int x, int y)
{
  Rect area = textArea();
  if (!area.contains(x, y))
    return;
  int line, col;
  positionAt(x, y, &line, &col);
  if (x < area.X1 + m_codeEditorProps.marginWidth) {
    if (m_topLine + (y - area.Y1) / m_codeEditorStyle.textFont->height < lineCount())
      onMarginClick(line);
    return;
  }
  if (x < area.X1 + gutterWidth()) {
    // gutter: select the whole line
    m_selecting = true;
    int prevLine = m_curLine;
    bool hadSel = hasSelection();
    m_selLine = line;
    m_selCol  = 0;
    if (line < lineCount() - 1) {
      m_curLine = line + 1;
      m_curCol  = 0;
    } else
      m_curCol = m_lines[line].length;
    m_wantCol = m_curCol;
    cursorMoved(prevLine, hadSel);
    return;
  }
  m_selecting = true;
  bool shift = app()->keyboard() && (app()->keyboard()->isVKDown(VK_LSHIFT) || app()->keyboard()->isVKDown(VK_RSHIFT));
  moveCursor(line, col, shift);
}


void uiCodeEditor::handleMouseMove(int x, int y)
{
  if (!m_selecting || app()->capturedMouseWindow() != this)
    return;
  int line, col;
  positionAt(x, y, &line, &col);
  if (line != m_curLine || col != m_curCol)
    moveCursor(line, col, true);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard


int uiCodeEditor::keyToASCII(uiKeyEventInfo const & key)
{
  if (m_codepage == nullptr || m_codepage->codepage != m_codeEditorStyle.textFont->codepage)
    m_codepage = CodePages::get(m_codeEditorStyle.textFont->codepage);
  VirtualKeyItem item = { };
  item.vk    = key.VK;
  item.CTRL  = key.CTRL;
  item.SHIFT = key.SHIFT;
  return virtualKeyToASCII(item, m_codepage);
}


void uiCodeEditor::handleKeyDown(uiKeyEventInfo const & key)
{
  bool ro    = m_codeEditorProps.readOnly;
  bool shift = key.SHIFT;
  int  r     = rows();

  switch (key.VK) {

    case VK_LEFT:
    case VK_KP_LEFT:
      if (!shift && hasSelection()) {
        int l1, c1, l2, c2;
        selectionRange(&l1, &c1, &l2, &c2);
        moveCursor(l1, c1, false);
      } else if (key.CTRL) {
        int l = m_curLine, c = m_curCol;
        if (c == 0 && l > 0) {
          --l;
          c = m_lines[l].length;
        } else {
          auto t = m_lines[l].text;
          while (c > 0 && t[c - 1] == ' ')
            --c;
          if (c > 0 && isWordChar(t[c - 1]))
            while (c > 0 && isWordChar(t[c - 1]))
              --c;
          else if (c > 0)
            --c;
        }
        moveCursor(l, c, shift);
      } else if (m_curCol > 0)
        moveCursor(m_curLine, m_curCol - 1, shift);
      else if (m_curLine > 0)
        moveCursor(m_curLine - 1, m_lines[m_curLine - 1].length, shift);
      else
        moveCursor(m_curLine, m_curCol, shift);
      return;

    case VK_RIGHT:
    case VK_KP_RIGHT:
      if (!shift && hasSelection()) {
        int l1, c1, l2, c2;
        selectionRange(&l1, &c1, &l2, &c2);
        moveCursor(l2, c2, false);
      } else if (key.CTRL) {
        int l = m_curLine, c = m_curCol;
        auto & ln = m_lines[l];
        if (c >= ln.length && l < lineCount() - 1) {
          ++l;
          c = 0;
        } else {
          if (c < ln.length && isWordChar(ln.text[c]))
            while (c < ln.length && isWordChar(ln.text[c]))
              ++c;
          else if (c < ln.length)
            ++c;
          while (c < ln.length && ln.text[c] == ' ')
            ++c;
        }
        moveCursor(l, c, shift);
      } else if (m_curCol < m_lines[m_curLine].length)
        moveCursor(m_curLine, m_curCol + 1, shift);
      else if (m_curLine < lineCount() - 1)
        moveCursor(m_curLine + 1, 0, shift);
      else
        moveCursor(m_curLine, m_curCol, shift);
      return;

    case VK_UP:
    case VK_KP_UP:
      if (key.CTRL)
        setScrollBar(uiOrientation::Vertical, m_topLine - 1, r, lineCount() + r - 1);
      else
        moveVertically(m_curLine - 1, shift);
      return;

    case VK_DOWN:
    case VK_KP_DOWN:
      if (key.CTRL)
        setScrollBar(uiOrientation::Vertical, m_topLine + 1, r, lineCount() + r - 1);
      else
        moveVertically(m_curLine + 1, shift);
      return;

    case VK_PAGEUP:
    case VK_KP_PAGEUP:
      setScrollBar(uiOrientation::Vertical, m_topLine - (r - 1), r, lineCount() + r - 1);
      moveVertically(m_curLine - (r - 1), shift);
      return;

    case VK_PAGEDOWN:
    case VK_KP_PAGEDOWN:
      setScrollBar(uiOrientation::Vertical, m_topLine + (r - 1), r, lineCount() + r - 1);
      moveVertically(m_curLine + (r - 1), shift);
      return;

    case VK_HOME:
    case VK_KP_HOME:
      if (key.CTRL)
        moveCursor(0, 0, shift);
      else {
        int fnb = firstNonBlank(m_curLine);
        moveCursor(m_curLine, m_curCol == fnb ? 0 : fnb, shift);
      }
      return;

    case VK_END:
    case VK_KP_END:
      if (key.CTRL)
        moveCursor(lineCount() - 1, m_lines[lineCount() - 1].length, shift);
      else
        moveCursor(m_curLine, m_lines[m_curLine].length, shift);
      return;

    case VK_INSERT:
    case VK_KP_INSERT:
      if (key.CTRL)
        copy();
      else if (shift && !ro)
        paste();
      return;

    default:
      break;
  }

  if (key.CTRL) {
    switch (letterKey(key.VK)) {
      case 'a':
        selectAll();
        break;
      case 'c':
        copy();
        break;
      case 'x':
        cut();
        break;
      case 'v':
        paste();
        break;
      case 'z':
        undo();
        break;
      case 'y':
        redo();
        break;
      case 'd':
        // duplicate the line
        if (!ro) {
          int prevLine = m_curLine;
          endGroup();
          m_lastWasTyping = false;
          auto & l = m_lines[m_curLine];
          int len = l.length;
          char * t = (char *) malloc(len + 2);
          if (t) {
            t[0] = '\n';
            memcpy(t + 1, l.text, len);
            t[len + 1] = 0;
            int el, ec;
            rawInsert(m_curLine, len, t, len + 1, &el, &ec);
            addUndo(true, m_curLine, len, t, len + 1);
            endGroup();
            m_curLine = m_selLine = el;
            m_selCol = m_curCol = iclamp(m_curCol, 0, ec);
            textChanged(prevLine, true);
            cursorMoved(prevLine, false);
          }
        }
        break;
      case 'l':
        // delete the line
        if (!ro) {
          int prevLine = m_curLine;
          endGroup();
          m_lastWasTyping = false;
          int line = m_curLine, len;
          char * t;
          if (line < lineCount() - 1)
            t = rawDelete(line, 0, line + 1, 0, &len);
          else if (line > 0) {
            t = rawDelete(line - 1, m_lines[line - 1].length, line, m_lines[line].length, &len);
            addUndo(false, line - 1, m_lines[line - 1].length, t, len);
            t = nullptr;
            --line;
          } else
            t = rawDelete(0, 0, 0, m_lines[0].length, &len);
          if (t)
            addUndo(false, line, 0, t, len);
          endGroup();
          m_curLine = m_selLine = iclamp(line, 0, lineCount() - 1);
          m_curCol = m_selCol = iclamp(m_wantCol, 0, m_lines[m_curLine].length);
          textChanged(m_curLine, true);
          cursorMoved(prevLine, false);
        }
        break;
      default:
        break;
    }
    return;
  }

  if (shift && (key.VK == VK_DELETE || key.VK == VK_KP_DELETE)) {
    cut();
    return;
  }

  // ALT shortcuts are ignored (left ALT + key, AltGr + letter or digit: they open the menus of a uiMenuBar), printable
  // symbols made with AltGr (right ALT, or CTRL + left ALT) are typed: "[", "]", "{", "}", "@", "#"... on many layouts
  // (e.g. Italian, German, Spanish). See uiIsAltShortcut()
  if (ro || key.GUI)
    return;
  if (key.LALT || key.RALT) {
    int ASCII = keyToASCII(key);
    if (ASCII < 0x20 || ASCII == 0x7F || uiIsAltShortcut(key, ASCII))
      return;
  }

  int prevLine = m_curLine;
  bool hadSel = hasSelection();

  switch (key.VK) {

    case VK_BACKSPACE:
      endGroup();
      m_lastWasTyping = false;
      if (hasSelection())
        deleteSelection();
      else if (m_curCol > 0 || m_curLine > 0) {
        int l = m_curLine, c = m_curCol;
        int fromLine = l, fromCol = c - 1;
        if (c == 0) {
          fromLine = l - 1;
          fromCol  = m_lines[fromLine].length;
        } else if (c == firstNonBlank(l) && c > 0) {
          // in the indentation: back to the previous indent stop
          int n = imax(1, m_codeEditorProps.indentSize);
          fromCol = ((c - 1) / n) * n;
        }
        int len;
        char * t = rawDelete(fromLine, fromCol, l, c, &len);
        addUndo(false, fromLine, fromCol, t, len);
        m_curLine = m_selLine = fromLine;
        m_curCol  = m_selCol  = fromCol;
        m_wantCol = fromCol;
        textChanged(fromLine, fromLine != l);
      }
      endGroup();
      cursorMoved(prevLine, hadSel);
      return;

    case VK_DELETE:
    case VK_KP_DELETE:
      endGroup();
      m_lastWasTyping = false;
      if (hasSelection())
        deleteSelection();
      else {
        int l = m_curLine, c = m_curCol;
        int toLine = l, toCol = c + 1;
        if (c >= m_lines[l].length) {
          toLine = l + 1;
          toCol  = 0;
        }
        if (toLine < lineCount()) {
          int len;
          char * t = rawDelete(l, c, toLine, toCol, &len);
          addUndo(false, l, c, t, len);
          textChanged(l, toLine != l);
        }
      }
      endGroup();
      cursorMoved(prevLine, hadSel);
      return;

    case VK_RETURN:
    case VK_KP_ENTER:
    {
      endGroup();
      m_lastWasTyping = false;
      deleteSelection();
      int indent = m_codeEditorProps.autoIndent ? imin(firstNonBlank(m_curLine), m_curCol) : 0;
      char * t = (char *) malloc(indent + 2);
      if (t) {
        t[0] = '\n';
        memset(t + 1, ' ', indent);
        t[indent + 1] = 0;
        editInsert(t, indent + 1);
        free(t);
      }
      endGroup();
      cursorMoved(prevLine, hadSel);
      return;
    }

    case VK_TAB:
      if (shift || (hasSelection() && m_selLine != m_curLine))
        indentLines(shift);
      else {
        endGroup();
        m_lastWasTyping = false;
        deleteSelection();
        int n = imax(1, m_codeEditorProps.indentSize);
        int k = n - (m_curCol % n);
        char sp[16];
        memset(sp, ' ', k);
        editInsert(sp, k);
        endGroup();
        cursorMoved(prevLine, hadSel);
      }
      return;

    default:
    {
      int ASCII = keyToASCII(key);
      if (ASCII >= 0x20 && ASCII != 0x7F) {
        if (!m_lastWasTyping || hasSelection() || ASCII == ' ')
          endGroup();
        deleteSelection();
        char c = (char) ASCII;
        editInsert(&c, 1);
        m_lastWasTyping = true;
        cursorMoved(prevLine, hadSel);
      }
      break;
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// painting


void uiCodeEditor::paintEditor()
{
  auto font = m_codeEditorStyle.textFont;
  int fh = font->height;
  int su = scrollUnit();
  Rect area = textArea();
  Rect clip = canvas()->getClippingRect();
  int gw = gutterWidth();
  m_gutterWidth = gw;

  int r1 = imax(0, (clip.Y1 - area.Y1) / fh);
  int r2 = imin(rows(), (clip.Y2 - area.Y1) / fh);

  // gutter
  int const margin = m_codeEditorProps.marginWidth;
  if (clip.X1 < area.X1 + gw) {
    canvas()->setBrushColor(m_codeEditorStyle.gutterColor);
    canvas()->fillRectangle(area.X1, area.Y1 + r1 * fh, area.X1 + gw - 1, imin(area.Y2, area.Y1 + (r2 + 1) * fh - 1));
    if (m_codeEditorProps.showLineNumbers) {
      canvas()->setGlyphOptions(GlyphOptions().FillBackground(false));
      int dw = digitWidth();
      int digits = (gw - margin - 2) / dw - 1;
      for (int r = r1; r <= r2; ++r) {
        int line = m_topLine + r;
        if (line >= lineCount())
          break;
        canvas()->setPenColor(line == m_curLine ? m_codeEditorStyle.currentLineNumberColor : m_codeEditorStyle.lineNumberColor);
        char num[16];
        snprintf(num, sizeof(num), "%*d", fabgl::iclamp(digits, 1, 10), line + 1);
        int y = area.Y1 + r * fh;
        for (int i = 0; num[i]; ++i)
          if (num[i] != ' ')
            drawChar(area.X1 + margin + i * dw + dw - charWidth(num[i]), y, num[i]);
      }
    }
    if (margin > 0 && clip.X1 < area.X1 + margin)
      for (int r = r1; r <= r2; ++r) {
        int y = area.Y1 + r * fh;
        onPaintMargin(m_topLine + r, Rect(area.X1, y, area.X1 + margin - 1, y + fh - 1));
      }
  }

  // text
  Rect textRect = Rect(area.X1 + gw, area.Y1, area.X2, area.Y2);
  canvas()->setClippingRect(clip.intersection(textRect));
  canvas()->setGlyphOptions(GlyphOptions().FillBackground(true));

  int l1, c1, l2, c2;
  selectionRange(&l1, &c1, &l2, &c2);
  bool sel = hasSelection();
  int leftX = m_leftCol * su;

  RGB888 curPen   = RGB888(0, 0, 0);
  RGB888 curBrush = RGB888(0, 0, 0);
  bool penSet = false, brushSet = false;
  auto setPen = [&](RGB888 const & c) {
    if (!penSet || !(c == curPen)) {
      canvas()->setPenColor(c);
      curPen = c;
      penSet = true;
    }
  };
  auto setBrush = [&](RGB888 const & c) {
    if (!brushSet || !(c == curBrush)) {
      canvas()->setBrushColor(c);
      curBrush = c;
      brushSet = true;
    }
  };

  for (int r = r1; r <= r2; ++r) {
    int line = m_topLine + r;
    int y = area.Y1 + r * fh;
    int x = textRect.X1;
    RGB888 rowBack = (line == m_markedLine) ? m_codeEditorStyle.markedLineColor : m_codeEditorStyle.backgroundColor;
    if (line < lineCount()) {
      auto & l = m_lines[line];
      // highlight
      if (l.length > m_classesSize) {
        auto p = (uint8_t *) realloc(m_classes, l.length + 32);
        if (p) {
          m_classes = p;
          m_classesSize = l.length + 32;
        }
      }
      bool hl = onHighlight && m_classes && l.length <= m_classesSize;
      if (hl) {
        memset(m_classes, 0, l.length);
        onHighlight(l.text, l.length, m_classes);
      }
      bool lineSel = sel && line >= l1 && line <= l2;
      // first visible character (a partially visible one is clipped)
      int c = 0, lx = 0;
      while (c < l.length) {
        int w = charWidth(l.text[c]);
        if (lx + w > leftX)
          break;
        lx += w;
        ++c;
      }
      x = textRect.X1 + lx - leftX;
      for (; c < l.length && x <= area.X2; ++c) {
        int w = charWidth(l.text[c]);
        bool s = lineSel && (line > l1 || c >= c1) && (line < l2 || c < c2);
        RGB888 const & back = s ? m_codeEditorStyle.selectionColor : rowBack;
        RGB888 const & fore = m_codeEditorStyle.colors[hl ? (m_classes[c] & (uiCodeEditorColors - 1)) : 0];
        setBrush(back);
        setPen(fore == back ? m_codeEditorStyle.backgroundColor : fore);   // the same color (few colors): inverted
        drawChar(x, y, (uint8_t) l.text[c]);
        x += w;
      }
      // selected line break
      if (lineSel && line < l2 && c == l.length && x <= area.X2) {
        setBrush(m_codeEditorStyle.selectionColor);
        canvas()->fillRectangle(x, y, x + su - 1, y + fh - 1);
        x += su;
      }
    }
    if (x <= area.X2) {
      setBrush(rowBack);
      canvas()->fillRectangle(x, y, area.X2, y + fh - 1);
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// events


void uiCodeEditor::processEvent(uiEvent * event)
{
  uiScrollableControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, textArea());
      paintEditor();
      if (hasFocus())
        app()->setCaret(true);
      break;

    case UIEVT_RESHAPEWINDOW:
    {
      // taller: show the hidden lines above instead of empty rows below the last line
      int top = imax(0, imin(m_topLine, lineCount() - rows()));
      if (top != m_topLine) {
        m_topLine = top;
        repaintText();
        updateCaret();
      }
      updateScrollBars();
      break;
    }

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1)
        handleMouseDown(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (event->params.mouse.changedButton == 1)
        m_selecting = false;
      break;

    case UIEVT_MOUSEMOVE:
      handleMouseMove(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_MOUSEWHEEL:
      // three lines per notch
      setScrollBar(uiOrientation::Vertical, m_topLine + event->params.mouse.status.wheelDelta * 3, rows(), lineCount() + rows() - 1);
      break;

    case UIEVT_DBLCLICK:
      if (textArea().contains(event->params.mouse.status.X, event->params.mouse.status.Y) &&
          event->params.mouse.status.X >= textArea().X1 + gutterWidth()) {
        int line, col;
        positionAt(event->params.mouse.status.X, event->params.mouse.status.Y, &line, &col);
        selectWordAt(line, col);
      }
      break;

    case UIEVT_SETFOCUS:
      updateScrollBars();
      updateCaret();
      app()->showCaret(this);
      updateCaret();
      break;

    case UIEVT_KILLFOCUS:
      app()->showCaret(nullptr);
      m_selecting = false;
      break;

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    default:
      break;
  }
}


} // end of namespace
