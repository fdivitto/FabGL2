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

#include "look.h"


using fabgl::RGB888;
using fabgl::Rect;
using fabgl::uiThemeStyle;


RetroTheme theme;

bool compactLayout = false;


// Colors on the grid of the VGA output (0, 85, 170, 255). Black and White are used by the mouse pointer. Desktop, Bloom1 and
// Bloom2 are not used by the controls: here they are blue, magenta and cyan for the simulated display
#define DISPLAY_BLUE     RGB888(0, 0, 255)
#define DISPLAY_MAGENTA  RGB888(255, 0, 255)
#define DISPLAY_CYAN     RGB888(0, 255, 255)

ColorScheme const ColorSchemes[] = {
  //                         Black             Desktop       Green                Bloom1           AccentDark         Bloom2
  //                         Card              Border             TextDim              Red                 Hover
  //                         Amber                Accent               Window            Text                 White
  { "&Green phosphor", { RGB888(0, 0, 0), DISPLAY_BLUE, RGB888(0, 255, 0), DISPLAY_MAGENTA, RGB888(0, 85, 0), DISPLAY_CYAN,
                        RGB888(0, 0, 0), RGB888(0, 85, 0), RGB888(0, 170, 0), RGB888(255, 0, 0), RGB888(85, 85, 85),
                        RGB888(255, 255, 0), RGB888(85, 255, 85), RGB888(0, 0, 0), RGB888(170, 255, 170), RGB888(255, 255, 255) } },
  { "&Amber phosphor", { RGB888(0, 0, 0), DISPLAY_BLUE, RGB888(0, 255, 0), DISPLAY_MAGENTA, RGB888(85, 85, 0), DISPLAY_CYAN,
                        RGB888(0, 0, 0), RGB888(85, 85, 0), RGB888(170, 85, 0), RGB888(255, 0, 0), RGB888(85, 85, 85),
                        RGB888(255, 255, 0), RGB888(255, 170, 0), RGB888(0, 0, 0), RGB888(255, 255, 170), RGB888(255, 255, 255) } },
  { "&Ice",            { RGB888(0, 0, 0), DISPLAY_BLUE, RGB888(0, 255, 0), DISPLAY_MAGENTA, RGB888(0, 85, 85), DISPLAY_CYAN,
                        RGB888(0, 0, 0), RGB888(0, 85, 85), RGB888(85, 170, 170), RGB888(255, 0, 0), RGB888(85, 85, 85),
                        RGB888(255, 255, 0), RGB888(85, 255, 255), RGB888(0, 0, 0), RGB888(170, 255, 255), RGB888(255, 255, 255) } },
  { "&DOS blue",       { RGB888(0, 0, 0), RGB888(0, 85, 255), RGB888(85, 255, 85), DISPLAY_MAGENTA, RGB888(0, 85, 170), DISPLAY_CYAN,
                        RGB888(0, 0, 170), RGB888(85, 85, 255), RGB888(170, 170, 170), RGB888(255, 85, 85), RGB888(85, 85, 85),
                        RGB888(255, 255, 85), RGB888(85, 255, 255), RGB888(0, 0, 170), RGB888(255, 255, 170), RGB888(255, 255, 255) } },
  { "&Paper",          { RGB888(0, 0, 0), DISPLAY_BLUE, RGB888(0, 170, 0), DISPLAY_MAGENTA, RGB888(0, 85, 170), RGB888(0, 255, 255),
                        RGB888(255, 255, 255), RGB888(170, 170, 170), RGB888(85, 85, 85), RGB888(255, 0, 0), RGB888(170, 170, 255),
                        RGB888(170, 85, 0), RGB888(0, 0, 170), RGB888(255, 255, 255), RGB888(0, 0, 0), RGB888(255, 255, 255) } },
};

int const ColorSchemesCount = sizeof(ColorSchemes) / sizeof(ColorSchemes[0]);


DisplayColor const DisplayColors[16] = {
  { Ink::Black,   Ink::Black },   // 0 black
  { Ink::Desktop, Ink::Black },   // 1 blue
  { Ink::Green,   Ink::Black },   // 2 green
  { Ink::Bloom2,  Ink::Black },   // 3 cyan
  { Ink::Red,     Ink::Black },   // 4 red
  { Ink::Bloom1,  Ink::Black },   // 5 magenta
  { Ink::Amber,   Ink::Black },   // 6 brown
  { Ink::White,   Ink::Hover },   // 7 light gray
  { Ink::Hover,   Ink::Hover },   // 8 dark gray
  { Ink::Desktop, Ink::Desktop }, // 9 light blue
  { Ink::Green,   Ink::Green },   // 10 light green
  { Ink::Bloom2,  Ink::Bloom2 },  // 11 light cyan
  { Ink::Red,     Ink::Red },     // 12 light red
  { Ink::Bloom1,  Ink::Bloom1 },  // 13 light magenta
  { Ink::Amber,   Ink::Amber },   // 14 yellow
  { Ink::White,   Ink::White },   // 15 white
};


void RetroTheme::setScheme(fabgl::Display16Controller * display, int index)
{
  auto const & s = ColorSchemes[index];
  for (int i = 0; i < 16; ++i)
    display->setPaletteItem(i, s.slots[i]);
  bool const light = s.slots[(int) Ink::Window].R == 255;
  strong    = light ? Ink::Black : Ink::White;
  number    = light ? Ink::Green : Ink::White;
  accentBar = light ? Ink::Bloom2 : Ink::Accent;
}


void RetroTheme::setStyle(fabgl::uiObject * object, uint32_t styleClassID)
{
  uiDarkTheme::setStyle(object, styleClassID);
  auto const & t = object->objectType();
  auto const font = &fabgl::FONT_8x14;
  if (t.uiCustomListBox) {
    auto & s = ((uiCustomListBox *) object)->listBoxStyle();
    s.focusedSelectedBackgroundColor = ink(Ink::AccentDark);
    s.selectedBackgroundColor        = ink(Ink::AccentDark);
    s.textFont                       = font;
    s.itemHeight                     = 18;
  }
  if (t.uiTextEdit)
    ((uiTextEdit *) object)->textEditStyle().textFont = font;
  if (t.uiFrame) {
    auto frame = (uiFrame *) object;
    frame->frameStyle().titleFont = font;
    if (frame->parent()) {
      // the colored title bar of the dialogs
      frame->frameStyle().activeTitleBackgroundColor = ink(Ink::AccentDark);
      frame->frameStyle().activeTitleColor           = ink(Ink::White);
    }
  }
  if (t.uiMenuBar)
    ((fabgl::uiMenuBar *) object)->menuBarStyle().textFont = compactLayout ? &fabgl::FONT_6x12 : font;
  if (t.uiCodeEditor) {
    auto & s = ((fabgl::uiCodeEditor *) object)->codeEditorStyle();
    s.selectionColor  = ink(Ink::Hover);
    s.markedLineColor = ink(Ink::AccentDark);
    s.colors[2]       = ink(Ink::Amber);     // directives
    s.colors[3]       = ink(number);     // numbers
    s.colors[4]       = ink(number);     // strings
    s.colors[7]       = ink(Ink::Text);      // registers
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


View::View(fabgl::uiWindow * parent, Rect const & rect)
  : fabgl::uiControl(parent, Point(rect.X1, rect.Y1), Size(rect.X2 - rect.X1 + 1, rect.Y2 - rect.Y1 + 1), true, 0)
{
  windowProps().focusable         = false;
  windowStyle().borderSize        = 0;
  windowStyle().focusedBorderSize = 0;
}


void View::processEvent(fabgl::uiEvent * event)
{
  uiControl::processEvent(event);
  auto const & m = event->params.mouse;
  switch (event->id) {
    case fabgl::UIEVT_PAINT:
    {
      Rect r = Rect(0, 0, width() - 1, height() - 1);
      beginPaint(event, r);
      paint(canvas()->getClippingRect());
      break;
    }
    case fabgl::UIEVT_MOUSEBUTTONDOWN: mouseDown(m.status.X, m.status.Y, m.changedButton); break;
    case fabgl::UIEVT_MOUSEBUTTONUP:   if (m.changedButton == 1) mouseUp(m.status.X, m.status.Y); break;
    case fabgl::UIEVT_MOUSEMOVE:       mouseMove(m.status.X, m.status.Y); break;
    case fabgl::UIEVT_MOUSELEAVE:      mouseLeave(); break;
    case fabgl::UIEVT_MOUSEWHEEL:      wheel(m.status.wheelDelta); break;
    case fabgl::UIEVT_DBLCLICK:        doubleClick(m.status.X, m.status.Y); break;
    case fabgl::UIEVT_SETFOCUS:
    case fabgl::UIEVT_KILLFOCUS:       repaint(); break;
    default: break;
  }
}


void View::text(fabgl::FontInfo const * font, int x, int y, char const * s, Ink color, Ink background)
{
  canvas()->setPenColor(ink(color));
  canvas()->setBrushColor(ink(background));
  canvas()->setGlyphOptions(fabgl::GlyphOptions().FillBackground(true));
  canvas()->drawText(font, x, y, s);
}


void View::textPad(fabgl::FontInfo const * font, int x, int y, int columns, char const * s, Ink color, Ink background)
{
  char b[108];
  columns = std::min(columns, (int) sizeof(b) - 1);
  int n = std::min((int) strlen(s), columns);
  memcpy(b, s, n);
  memset(b + n, ' ', columns - n);
  b[columns] = 0;
  text(font, x, y, b, color, background);
}


void View::fill(int x1, int y1, int x2, int y2, Ink color)
{
  if (x1 <= x2 && y1 <= y2) {
    canvas()->setBrushColor(ink(color));
    canvas()->fillRectangle(x1, y1, x2, y2);
  }
}


void View::box(int x1, int y1, int x2, int y2, Ink color)
{
  canvas()->setPenColor(ink(color));
  canvas()->drawRectangle(x1, y1, x2, y2);
}


void View::line(int x1, int y1, int x2, int y2, Ink color)
{
  canvas()->setPenColor(ink(color));
  canvas()->drawLine(x1, y1, x2, y2);
}


void View::title(int height, char const * s)
{
  fill(0, 0, width() - 1, height - 1, Ink::Window);
  line(0, 5, width() - 1, 5, Ink::Border);
  char b[64];
  snprintf(b, sizeof(b), " %s ", s);
  text(&fabgl::FONT_8x8, 8, 2, b, Ink::TextDim);
}


void View::led(int x, int y, int w, int h, bool on, Ink color)
{
  if (on)
    fill(x, y, x + w - 1, y + h - 1, color);
  else {
    fill(x + 1, y + 1, x + w - 2, y + h - 2, Ink::Window);
    box(x, y, x + w - 1, y + h - 1, Ink::Border);
  }
}
