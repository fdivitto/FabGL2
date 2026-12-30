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


// Look of the application: phosphor colors over uiDarkTheme, base class of the panels


#pragma once


#include "fabgl.h"
#include "uitheme.h"


using Ink = fabgl::uiThemeInk;


struct ColorScheme {
  char const * name;           // menu item
  fabgl::RGB888 slots[16];     // in the order of uiThemeInk
};

extern ColorScheme const ColorSchemes[];
extern int const         ColorSchemesCount;


// uiDarkTheme with the VGA fonts of the first PCs and readable selections with the light accents
class RetroTheme : public fabgl::uiDarkTheme {
public:
  void setStyle(fabgl::uiObject * object, uint32_t styleClassID) override;
  void setScheme(fabgl::Display16Controller * display, int index);
  // text brighter than Text over the window, numbers of the editor, accent over AccentDark: they depend on the scheme
  Ink strong     = Ink::White;
  Ink number     = Ink::White;
  Ink accentBar  = Ink::Accent;
};

extern RetroTheme theme;

inline fabgl::RGB888 ink(Ink value) { return theme.ink(value); }


// The 16 colors of the simulated display, made with the colors of the theme (two of them = dithering)
struct DisplayColor { Ink a, b; };
extern DisplayColor const DisplayColors[16];


// Screens narrower than 640 pixels (480x320 TFT displays): smaller panels, the registers and the simulated display share
// the same place. Set before the panels are created
extern bool compactLayout;


// Panel painted by the application. It repaints only what changes: repaint(Rect) + a paint() that skips what is outside
// of the clipping rectangle
class View : public fabgl::uiControl {

public:

  View(fabgl::uiWindow * parent, fabgl::Rect const & rect);

  void processEvent(fabgl::uiEvent * event) override;

protected:

  virtual void paint(fabgl::Rect const & clip) = 0;
  virtual void mouseDown(int x, int y, int button)   { }
  virtual void mouseUp(int x, int y)                 { }
  virtual void mouseMove(int x, int y)               { }
  virtual void mouseLeave()                          { }
  virtual void doubleClick(int x, int y)             { }
  virtual void wheel(int delta)                      { }

  int width()                                        { return size().width; }
  int height()                                       { return size().height; }

  // a hidden panel would repaint the one that is in its place
  void repaint()                                     { if (state().visible) fabgl::uiControl::repaint(); }
  void repaint(fabgl::Rect const & rect)             { if (state().visible) fabgl::uiControl::repaint(rect); }

  static bool hit(fabgl::Rect const & r, int x, int y)  { return r.contains(x, y); }
  static bool overlap(fabgl::Rect const & a, fabgl::Rect const & b) { return a.X1 <= b.X2 && a.X2 >= b.X1 && a.Y1 <= b.Y2 && a.Y2 >= b.Y1; }

  // text with its background, nothing to erase before
  void text(fabgl::FontInfo const * font, int x, int y, char const * s, Ink color, Ink background = Ink::Window);
  // the same, filled with spaces up to a number of characters (fixed width fonts)
  void textPad(fabgl::FontInfo const * font, int x, int y, int columns, char const * s, Ink color, Ink background = Ink::Window);
  void fill(int x1, int y1, int x2, int y2, Ink color);
  void box(int x1, int y1, int x2, int y2, Ink color);
  void line(int x1, int y1, int x2, int y2, Ink color);
  // title of the panel, over a horizontal line
  void title(int height, char const * s);
  void led(int x, int y, int w, int h, bool on, Ink color = Ink::Accent);
};
