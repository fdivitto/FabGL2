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
 * @brief FabTouch: values shared between the controls, the application and the other tasks
 */


#include <stdint.h>
#include <functional>
#include <utility>
#include <vector>


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


class Widget;
class App;


/** @brief Common part of every Value */
class ValueBase {

public:

  ValueBase(ValueBase const &) = delete;
  void operator=(ValueBase const &) = delete;

  /**
   * @brief Calls a function at every change, in the task of App::run()
   *
   * To be called before App::run() or from its task. When owner is not null the function is forgotten when that widget is deleted.
   */
  void listen(Widget * owner, std::function<void()> function);

protected:

  ValueBase() { }
  ~ValueBase();

  void changed();

  static void lock();
  static void unlock();

private:

  friend class App;
  friend class Widget;

  struct Listener {
    Widget *              owner;
    std::function<void()> function;
  };

  void notify();
  static void forget(Widget * owner);

  std::vector<Listener> m_listeners;
  ValueBase *           m_nextListened = nullptr;  // list of the values with listeners
  ValueBase *           m_nextPending  = nullptr;  // list of the values changed by other tasks
  bool                  m_listened     = false;
  bool                  m_pending      = false;
  uint8_t               m_notifying    = 0;
};


/**
 * @brief A value that the controls follow (see Slider::bind(), Label::bind()...)
 *
 * It can be read and written by every task, not by an interrupt. When another task writes it many times between two frames,
 * the controls see only the last value. It must live as long as the controls bound to it.
 *
 * Example:
 *
 *     static Value<int> volume = 60;
 *
 *     page.add<Slider>(0, 100).bind(volume);
 *     page.add<Label>().bind(volume, "%d%%");
 *     page.add<Button>("Mute").onClick([] { volume = 0; });
 */
template <typename T>
class Value : public ValueBase {

public:

  Value(T value = T()) : m_value(std::move(value)) { }

  T get() const
  {
    lock();
    T v = m_value;
    unlock();
    return v;
  }

  void set(T value)
  {
    lock();
    bool different = !(m_value == value);
    if (different)
      std::swap(m_value, value);
    unlock();
    if (different)
      changed();
  }

  operator T() const               { return get(); }
  Value & operator=(T value)       { set(std::move(value)); return *this; }

  /** @brief Calls a function with the new value at every change, in the task of App::run() */
  void onChange(std::function<void(T)> callback)
  {
    listen(nullptr, [this, callback = std::move(callback)] { callback(get()); });
  }

private:

  T m_value;
};


/** @} */


} } // end of namespaces
