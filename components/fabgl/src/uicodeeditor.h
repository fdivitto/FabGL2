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


/**
 * @file
 *
 * @brief This file contains fabgl::uiCodeEditor, a multi-line text editor control with syntax coloring
 */


#include <vector>

#include "fabui.h"


namespace fabgl {


/** @brief Number of syntax color classes of uiCodeEditorStyle::colors */
constexpr int uiCodeEditorColors = 8;


/**
 * @brief Contains the code editor style
 *
 * colors[] is indexed by the class that the highlighter (uiCodeEditor::onHighlight) gives to each character. The
 * default classes are those of fabgl::BasicHighlight: 0 text, 1 keyword, 2 built-in command/function, 3 number,
 * 4 string, 5 comment, 6 operator, 7 free.
 */
struct uiCodeEditorStyle {
  RGB888           backgroundColor        = RGB888(0, 0, 0);         /**< Background of the text */
  RGB888           gutterColor            = RGB888(0, 0, 0);         /**< Background of the line numbers */
  RGB888           lineNumberColor        = RGB888(85, 85, 85);      /**< Line numbers */
  RGB888           currentLineNumberColor = RGB888(255, 255, 255);   /**< Line number of the line with the cursor */
  RGB888           selectionColor         = RGB888(0, 0, 170);       /**< Background of the selected text */
  RGB888           markedLineColor        = RGB888(170, 0, 0);       /**< Background of the marked line (see uiCodeEditor::setMarkedLine()) */
  RGB888           colors[uiCodeEditorColors] = {
                     RGB888(255, 255, 255),   // text
                     RGB888(85, 170, 255),    // keyword
                     RGB888(85, 255, 255),    // built-in
                     RGB888(255, 255, 85),    // number
                     RGB888(85, 255, 85),     // string
                     RGB888(170, 170, 170),   // comment
                     RGB888(255, 170, 85),    // operator
                     RGB888(255, 85, 255),    // free
                   };                                                  /**< Text colors of the highlighter classes */
  FontInfo const * textFont               = &FONT_std_14;            /**< Font: fixed or variable width */

  void adaptToDisplayColors(int displayColors) {
    if (displayColors < 16) {
      selectionColor = RGB888(0, 0, 255);
      for (auto & c : colors)
        c = RGB888(255, 255, 255);
    }
  }
};


/**
 * @brief Properties of the code editor
 */
struct uiCodeEditorProps {
  uint8_t showLineNumbers : 1;   /**< If true, the line numbers are shown on the left */
  uint8_t readOnly        : 1;   /**< If true, the text can be selected and copied but not changed */
  uint8_t autoIndent      : 1;   /**< If true, a new line takes the indentation of the previous one */
  uint8_t indentSize      : 4;   /**< Spaces inserted by TAB (TAB characters in the text are converted to spaces) */
  uint8_t showHScrollBar  : 1;   /**< If false, there is no horizontal scroll bar and long lines are cut (for example an output pane) */
  uiCaretShape caretShape = uiCaretShape::VerticalBar;   /**< Shape of the cursor */
  uint16_t marginWidth    = 0;   /**< Width in pixels of the margin on the left of the line numbers, painted by uiCodeEditor::onPaintMargin (0 = none) */

  uiCodeEditorProps()
    : showLineNumbers(true),
      readOnly(false),
      autoIndent(true),
      indentSize(2),
      showHScrollBar(true)
    {
    }
};


/**
 * @brief A multi-line text editor for source code, with syntax coloring
 *
 * Features: line numbers, syntax coloring through a highlighter function (onHighlight), selection with keyboard and
 * mouse, cut/copy/paste (a clipboard shared by all the code editors), undo and redo, automatic indentation, indent
 * and unindent of the selected lines (TAB, SHIFT+TAB), search, a marked line (for example the line of an error),
 * horizontal and vertical scrolling. The font can be fixed width (for example FONT_8x14) or variable width (for
 * example FONT_std_14): positions, selection and scrolling are computed from the width of each character.
 *
 * Keys: arrows, HOME (first non-blank character, then column 1), END, PAGE UP/DOWN, CTRL+HOME/END, CTRL+LEFT/RIGHT
 * (words), SHIFT + movement keys (select), CTRL+A (select all), CTRL+C/X/V and CTRL+INS, SHIFT+DEL, SHIFT+INS,
 * CTRL+Z (undo), CTRL+Y (redo), CTRL+D (duplicate line), CTRL+L (delete line), TAB, SHIFT+TAB, ENTER, BACKSPACE, DEL.
 * The other keys (function keys...) reach the frame too, as for every control.
 *
 * Line and column numbers of the methods start from 0.
 *
 * Example (FabBASIC syntax coloring):
 *
 *     editor = new uiCodeEditor(frame, "PRINT \"Hello\"\n", Point(5, 30), Size(400, 300));
 *     editor->onHighlight = [&](char const * line, int length, uint8_t * classes) { basic.highlight(line, length, classes); };
 *
 * @ingroup gui
 */
class uiCodeEditor : public uiScrollableControl {

public:

  /**
   * @brief Creates an instance of the object
   *
   * @param parent The parent window
   * @param text Initial text (lines separated by LF or CR LF), can be nullptr
   * @param pos Top-left coordinates of the editor relative to the parent
   * @param size The editor size
   * @param visible If true, the editor is immediately visible
   * @param styleClassID Optional style class identifier
   */
  uiCodeEditor(uiWindow * parent, char const * text, const Point & pos, const Size & size, bool visible = true, uint32_t styleClassID = 0);

  virtual ~uiCodeEditor();

  virtual void processEvent(uiEvent * event);

  /** @brief Returns true when the editor is editable: TAB / SHIFT+TAB indent the text instead of moving the focus */
  virtual bool wantsTabKey() { return !m_codeEditorProps.readOnly; }

  /**
   * @brief Sets or gets the editor style
   *
   * @return L-value representing the editor style (colors, font)
   */
  uiCodeEditorStyle & codeEditorStyle() { return m_codeEditorStyle; }

  /**
   * @brief Sets or gets the editor properties
   *
   * @return L-value representing the editor properties
   */
  uiCodeEditorProps & codeEditorProps() { return m_codeEditorProps; }

  /**
   * @brief Replaces the whole text (clears undo, selection and modified state)
   *
   * @param text The new text, lines separated by LF or CR LF
   */
  void setText(char const * text);

  /**
   * @brief Copies the whole text, lines separated by LF
   *
   * @param buffer Destination (can be nullptr to know the size)
   * @param bufferSize Size of buffer
   *
   * @return Size of the whole text including the ending zero
   */
  int getText(char * buffer, int bufferSize);

  /**
   * @brief Returns the whole text in a buffer allocated with malloc() (to be freed with free())
   */
  char * getText();

  /** @brief Number of lines */
  int lineCount()                        { return (int) m_lines.size(); }

  /** @brief Characters of a line (not zero terminated, see lineLength()) */
  char const * line(int index)           { return m_lines[index].text; }

  /** @brief Number of characters of a line */
  int lineLength(int index)              { return m_lines[index].length; }

  /** @brief Line of the cursor */
  int cursorLine()                       { return m_curLine; }

  /** @brief Column of the cursor */
  int cursorColumn()                     { return m_curCol; }

  /**
   * @brief Moves the cursor
   *
   * @param line The line
   * @param column The column
   * @param select If true the selection is extended up to the new position, otherwise it is removed
   */
  void setCursor(int line, int column, bool select = false);

  /**
   * @brief Adds text at the end and moves the cursor there (also when read-only; no undo)
   *
   * Handy to use the editor as an output console. CR characters are removed, TABs become spaces.
   *
   * @param text The text to add ("\n" starts a new line)
   * @param maxLines When more than 0, the first lines are removed to keep at most this number of lines
   */
  void appendText(char const * text, int maxLines = 0);

  /**
   * @brief Applies a change of codeEditorStyle() (for example the font) or of codeEditorProps() made after the
   * editor has been shown: recalculates the scroll bars and repaints
   */
  void styleChanged();

  /** @brief Moves the cursor to the start of a line and shows it in the middle of the editor */
  void gotoLine(int line);

  /** @brief Selects the whole text */
  void selectAll();

  /** @brief True when some text is selected */
  bool hasSelection()                    { return m_curLine != m_selLine || m_curCol != m_selCol; }

  /**
   * @brief Inserts text at the cursor, replacing the selection
   *
   * @param text The text (can contain line breaks)
   */
  void insertText(char const * text);

  /** @brief Copies the selection to the clipboard */
  void copy();

  /** @brief Copies the selection to the clipboard and deletes it */
  void cut();

  /** @brief Inserts the clipboard at the cursor */
  void paste();

  /** @brief Undoes the last change */
  void undo();

  /** @brief Redoes the last undone change */
  void redo();

  /** @brief True when there is a change to undo */
  bool canUndo()                         { return !m_undo.empty(); }

  /** @brief True when there is a change to redo */
  bool canRedo()                         { return !m_redo.empty(); }

  /**
   * @brief Searches text and selects it
   *
   * @param text Text to find (one line)
   * @param caseSensitive If true the case of the letters must match
   * @param fromCursor If true the search starts after the cursor (wrapping at the end), otherwise from the start
   *
   * @return True if found
   */
  bool find(char const * text, bool caseSensitive = false, bool fromCursor = true);

  /** @brief True when the text has been changed after setText() or setModified(false) */
  bool modified()                        { return m_modified; }

  /** @brief Sets or clears the modified state */
  void setModified(bool value)           { m_modified = value; }

  /**
   * @brief Marks a line with uiCodeEditorStyle::markedLineColor (for example the line of an error)
   *
   * The mark is removed by the next change of the text.
   *
   * @param line The line to mark, -1 = none
   */
  void setMarkedLine(int line);

  /** @brief The marked line, -1 = none */
  int markedLine()                       { return m_markedLine; }

  /**
   * @brief Associates a value with a line, for example a breakpoint
   *
   * The value follows the line when other lines are inserted or removed above it. New lines have 0.
   *
   * @param line The line
   * @param value The value
   */
  void setLineTag(int line, uint8_t value);

  /** @brief The value set by setLineTag() */
  uint8_t lineTag(int line)              { return m_lines[line].tag; }

  /** @brief First visible line */
  int topLine()                          { return m_topLine; }

  /**
   * @brief Repaints the margin (see uiCodeEditorProps::marginWidth and onPaintMargin)
   *
   * @param first First line
   * @param last Last line, -1 = up to the end of the editor
   */
  void repaintMargin(int first = 0, int last = -1);

  /**
   * @brief Sets the clipboard shared by all the code editors
   *
   * @param text The text (copied)
   */
  static void setClipboard(char const * text);

  /** @brief The clipboard text (empty string when nothing was copied) */
  static char const * clipboard()        { return s_clipboard ? s_clipboard : ""; }


  // Delegates

  /**
   * @brief Highlighter: classifies the characters of a line for the syntax coloring
   *
   * Parameters: the line, its length and the array (length elements) to fill with the class of each character
   * (index in uiCodeEditorStyle::colors). Without it, the whole text has the class 0.
   */
  Delegate<char const *, int, uint8_t *> onHighlight;

  /**
   * @brief Called when the text changes
   */
  Delegate<> onChange;

  /**
   * @brief Called when the cursor moves (also after changes)
   */
  Delegate<> onCursorMove;

  /**
   * @brief Paints the margin of a line (see uiCodeEditorProps::marginWidth)
   *
   * Parameters: the line (it can be beyond the last one) and its rectangle in the coordinates of the canvas of the
   * editor. The background is already painted with uiCodeEditorStyle::gutterColor.
   */
  Delegate<int, Rect const &> onPaintMargin;

  /**
   * @brief Called when the margin of a line is clicked with the left button
   */
  Delegate<int> onMarginClick;


protected:

  virtual void setScrollBar(uiOrientation orientation, int position, int visible, int range, bool repaintScrollbar = true);

private:

  struct Line {
    char * text;
    int    length;
    int    capacity;
    uint8_t tag = 0;      // see setLineTag()
  };

  struct UndoItem {
    bool     isInsert;    // true: text was inserted at line/col, false: text was deleted from line/col
    int      line;
    int      col;
    char *   text;
    int      length;
    uint32_t group;       // items with the same group are undone together
  };

  void paintEditor();
  void paintRow(int row, int gutterWidth, Rect const & area);
  Rect textArea();
  int  gutterWidth();
  int  rows();
  int  columns();
  int  scrollUnit();
  int  charWidth(uint8_t c);
  int  digitWidth();
  void drawChar(int x, int y, uint8_t c);
  int  xOfColumn(int line, int col);
  int  columnAtX(int line, int x);
  void updateMaxWidth();
  void moveVertically(int line, bool select);
  void updateScrollBars();
  void ensureCursorVisible();
  void updateCaret();
  void repaintLines(int first, int last);
  void repaintText();
  void cursorMoved(int prevLine, bool hadSelection);
  void moveCursor(int line, int col, bool select, bool keepWantCol = false);
  void handleKeyDown(uiKeyEventInfo const & key);
  void handleMouseDown(int x, int y);
  void handleMouseMove(int x, int y);
  void positionAt(int x, int y, int * line, int * col);
  void selectWordAt(int line, int col);
  int  keyToASCII(uiKeyEventInfo const & key);

  void clearLines();
  void ensureCapacity(Line & l, int length);
  void rawInsert(int line, int col, char const * text, int length, int * endLine, int * endCol);
  char * rawDelete(int line1, int col1, int line2, int col2, int * length);
  void textChanged(int firstLine, bool multiLine);
  void editInsert(char const * text, int length);
  void deleteSelection();
  void addUndo(bool isInsert, int line, int col, char const * text, int length);
  void clearUndo(std::vector<UndoItem> & list);
  void applyUndo(std::vector<UndoItem> & from, std::vector<UndoItem> & to);
  void indentLines(bool unindent);
  void selectionRange(int * line1, int * col1, int * line2, int * col2);
  char * selectedText(int * length);
  int  firstNonBlank(int line);
  void endGroup()                        { ++m_undoGroup; }

  uiCodeEditorStyle    m_codeEditorStyle;
  uiCodeEditorProps    m_codeEditorProps;

  std::vector<Line>    m_lines;
  int                  m_curLine;
  int                  m_curCol;
  int                  m_selLine;      // selection anchor
  int                  m_selCol;
  int                  m_wantCol;      // column kept moving up and down
  int                  m_topLine;
  int                  m_leftCol;      // horizontal scroll in units of scrollUnit() pixels
  int                  m_maxWidth;     // width in pixels of the longest line (horizontal scroll range)
  int                  m_wantX;        // x kept moving up and down, valid while the cursor is at m_wantXLine/Col
  int                  m_wantXLine;
  int                  m_wantXCol;
  int                  m_markedLine;
  bool                 m_modified;
  bool                 m_selecting;    // mouse selection in progress
  int                  m_gutterWidth;  // last painted
  uint8_t *            m_classes;      // highlighter buffer
  int                  m_classesSize;
  CodePage const *     m_codepage;

  std::vector<UndoItem> m_undo;
  std::vector<UndoItem> m_redo;
  uint32_t             m_undoGroup;
  int                  m_undoBytes;
  bool                 m_lastWasTyping;

  static char *        s_clipboard;
};


} // end of namespace


using fabgl::uiCodeEditor;
using fabgl::uiCodeEditorStyle;
using fabgl::uiCodeEditorProps;
