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


/**
 * @file
 *
 * @brief FabTouch controls for musical applications: piano keyboard
 */


#include "ftwidget.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/**
 * @brief Keyboard of a piano: every finger plays its key, and slides to the other ones
 *
 * The application can also press the keys, for example the ones of a real keyboard: a note plays while somebody holds it.
 *
 * Example:
 *
 *     auto & piano = page.add<Piano>(25, 60);       // two octaves from C4
 *     piano.setGrow(1);
 *     piano.onNote([] (int note, bool on) {
 *       if (on)
 *         synth.noteOn(note);
 *       else
 *         synth.noteOff(note);
 *     });
 */
class Piano : public Widget {

public:

  /**
   * @param keys Number of keys, black ones included. The first and the last should be white
   * @param note MIDI note of the first key (60 = C4)
   */
  Piano(int keys = 25, int note = 60);

  /** @brief MIDI note of the first key. The notes that are playing are released */
  void setNote(int value);
  int  note() const              { return m_note; }

  int  keys() const              { return m_state.size(); }

  /** @brief Texts on the keys, from the first one: for example the keys of the computer that play them. Empty = no text */
  void setLabels(std::vector<std::string> labels)   { m_labels = std::move(labels); invalidate(); }

  /** @brief Names of the white keys: "C4"... (default true) */
  void setNames(bool value)      { m_names = value; invalidate(); }

  /** @brief Called when a note starts (true) and when it ends (false) */
  void onNote(std::function<void(int note, bool on)> callback)   { m_onNote = std::move(callback); }

  /**
   * @brief Presses a key, as a finger does. Nothing happens if this source already holds it
   *
   * @param note MIDI note. The ones that are not on the keyboard are ignored
   * @param source Who presses it, 0..3: the note ends when nobody holds it
   */
  void press(int note, int source = 0)              { hold(note - m_note, 1 << source, true); }
  void release(int note, int source = 0)            { hold(note - m_note, 1 << source, false); }

  /** @brief Releases all the keys */
  void releaseAll();

  bool isDown(int note) const;

  /** @brief Shows a key as pressed without calling onNote(): for the notes played by somebody else */
  void setLit(int note, bool value)                 { hold(note - m_note, Lit, value); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                    { return Drag::Any; }
  bool dragging() const override                    { return true; }
  bool manyFingers() const override                 { return true; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override                 { pressed(x, y); }
  void released(int x, int y) override;
  void canceled() override;

private:

  static constexpr uint8_t Lit    = 0x80;
  static constexpr uint8_t Finger = 0x10;       // the other finger is the next bit

  bool isBlack(int key) const;
  Area keyArea(int key) const;
  int  keyAt(int x, int y) const;
  void hold(int key, int source, bool on);
  void slide(int finger, int key);
  void drawKey(Painter & painter, int key);

  int                      m_note;
  int                      m_whites;
  bool                     m_names = true;
  int                      m_finger[2] = { -1, -1 };      // key of each finger
  std::vector<uint8_t>     m_state;                       // who holds each key
  std::vector<std::string> m_labels;
  std::function<void(int, bool)> m_onNote;
};


/** @} */


} } // end of namespaces
