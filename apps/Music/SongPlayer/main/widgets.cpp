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


#include "widgets.h"


void drawIcon(Surface & s, Icon icon, int cx, int cy, int size, Ink ink, Ink back)
{
  int half = size / 2;
  switch (icon) {
    case Icon::Play:
      s.triangle(cx - size * 2 / 5, cy, size, true, ink);
      break;
    case Icon::Pause:
      s.rect(cx - size * 3 / 8, cy - half, size / 4, size, ink);
      s.rect(cx + size / 8, cy - half, size / 4, size, ink);
      break;
    case Icon::Stop:
      s.rect(cx - size * 2 / 5, cy - size * 2 / 5, size * 4 / 5, size * 4 / 5, ink);
      break;
    case Icon::Previous:
      s.rect(cx - half, cy - size * 2 / 5, 3, size * 4 / 5, ink);
      s.triangle(cx - half + 4, cy, size * 4 / 5, false, ink);
      break;
    case Icon::Next:
      s.rect(cx + half - 3, cy - size * 2 / 5, 3, size * 4 / 5, ink);
      s.triangle(cx + half - 4 - size * 4 / 5, cy, size * 4 / 5, true, ink);
      break;
    case Icon::Plus:
      s.rect(cx - 1, cy - half, 3, size, ink);
      [[fallthrough]];
    case Icon::Minus:
      s.rect(cx - half, cy - 1, size, 3, ink);
      break;
    case Icon::Up:
    case Icon::Down:
    {
      float d = icon == Icon::Up ? -size * 0.22f : size * 0.22f;
      s.line(cx - size * 0.36f, cy - d, cx, cy + d, 2.6f, ink, back);
      s.line(cx + size * 0.36f, cy - d, cx, cy + d, 2.6f, ink, back);
      break;
    }
    case Icon::List:
      for (int i = -1; i <= 1; ++i) {
        s.rect(cx - half, cy + i * size * 7 / 20 - 1, 3, 3, ink);
        s.rect(cx - half + 6, cy + i * size * 7 / 20 - 1, size - 6, 3, ink);
      }
      break;
    case Icon::Roll:
      // notes of a piano roll
      s.rect(cx - half, cy - size * 2 / 5, size * 2 / 5, 4, ink);
      s.rect(cx - size / 10, cy - 2, size * 3 / 10, 4, ink);
      s.rect(cx + size / 5, cy - size * 2 / 5, size * 3 / 10, 4, ink);
      s.rect(cx - half, cy + size * 2 / 5 - 3, size * 3 / 4, 4, ink);
      break;
    case Icon::Sliders:
    {
      static const float Knob[3] = { 0.18f, -0.22f, 0.05f };
      for (int i = -1; i <= 1; ++i) {
        int x = cx + i * size * 7 / 20;
        s.rect(x - 1, cy - half, 2, size, ink);
        s.rect(x - 4, cy + (int) (Knob[i + 1] * size) - 2, 8, 5, ink);
      }
      break;
    }
    case Icon::Stage:
    {
      // microphone on its stand
      int w = size * 2 / 5;
      s.ring(cx, cy - size * 0.08f, size * 0.38f, 2.0f, ink, back);
      s.rect(cx - half, cy - half - 1, size + 1, size * 4 / 10, back);     // the lower half of the ring
      s.rect(cx - w / 2 - 1, cy - half - 1, w + 2, size * 6 / 10 + 3, back);
      s.roundRect(cx - w / 2, cy - half - 1, w, size * 6 / 10 + 1, w / 2, ink, back);
      s.rect(cx - 1, cy + size * 3 / 10, 2, size * 2 / 10, ink);
      s.rect(cx - size / 5, cy + half - 1, size * 2 / 5, 2, ink);
      break;
    }
    case Icon::Gear:
      for (int i = 0; i < 4; ++i) {
        float a = i * (float) M_PI / 4, x = cosf(a) * size * 0.46f, y = sinf(a) * size * 0.46f;
        s.line(cx - x, cy - y, cx + x, cy + y, 4.0f, ink, back);
      }
      s.circle(cx, cy, size * 0.36f, ink, back);
      s.circle(cx, cy, size * 0.15f, back, ink);
      break;
    case Icon::Check:
      s.line(cx - size * 0.36f, cy, cx - size * 0.08f, cy + size * 0.28f, 2.6f, ink, back);
      s.line(cx + size * 0.38f, cy - size * 0.28f, cx - size * 0.08f, cy + size * 0.28f, 2.6f, ink, back);
      break;
    case Icon::Cross:
      s.line(cx - size * 0.3f, cy - size * 0.3f, cx + size * 0.3f, cy + size * 0.3f, 2.6f, ink, back);
      s.line(cx + size * 0.3f, cy - size * 0.3f, cx - size * 0.3f, cy + size * 0.3f, 2.6f, ink, back);
      break;
    default:
      break;
  }
}
