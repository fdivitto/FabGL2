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


#pragma once


// A control made by the application: derive a class from Widget and write two functions, measure() and draw()

#include <math.h>

#include "touch/fabtouch.h"


class Clock : public fabgl::touch::Widget {

public:

  // the clock follows a number of seconds
  void bind(fabgl::touch::Value<int> & seconds)
  {
    auto show = [this, &seconds] { m_seconds = seconds; invalidate(); };
    seconds.listen(this, show);       // forgotten when the control is deleted
    show();
  }

protected:

  // natural size when "width" pixels are available. dp() converts the units to pixels of this display
  fabgl::touch::Size measure(int width) override
  {
    int side = width < dp(120) ? width : dp(120);
    return { side, side };
  }

  // 0, 0 = top left corner of the control
  void draw(fabgl::touch::Painter & painter) override
  {
    using fabgl::touch::Role;
    auto & a = app();
    float  r = (m_area.w < m_area.h ? m_area.w : m_area.h) / 2.0f - 1, x = m_area.w / 2.0f, y = m_area.h / 2.0f;

    auto hand = [&] (float turns, float from, float to, float width, Role role) {
      float angle = turns * 2 * (float) M_PI, dx = sinf(angle) * r, dy = -cosf(angle) * r;
      painter.line(x + dx * from, y + dy * from, x + dx * to, y + dy * to, dp(width), a.color(role));
    };

    painter.circle(x, y, r, a.color(Role::Raised));
    for (int i = 0; i < 12; ++i)
      hand(i / 12.0f, .84f, .92f, i % 3 ? 1.5f : 3, i % 3 ? Role::Dim : Role::Text);
    hand(m_seconds / 43200.0f, 0, .5f, 5, Role::Text);
    hand(m_seconds / 3600.0f, 0, .75f, 3.5f, Role::Text);
    hand(m_seconds / 60.0f, -.15f, .82f, 2, Role::Accent);
    painter.circle(x, y, dp(4), a.color(Role::Accent));
  }

private:

  int m_seconds = 0;
};
