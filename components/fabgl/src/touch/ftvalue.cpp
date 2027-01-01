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


#include <algorithm>
#include <mutex>

#include "ftvalue.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static ValueBase *  s_listened = nullptr;   // used only by the task of the application
static ValueBase *  s_pending  = nullptr;   // protected by mutex()


// never destroyed: global values may be deleted later
static std::mutex & mutex()
{
  static auto m = new std::mutex;
  return *m;
}


void ValueBase::lock()
{
  mutex().lock();
}


void ValueBase::unlock()
{
  mutex().unlock();
}


ValueBase::~ValueBase()
{
  lock();
  if (m_pending)
    for (auto p = &s_pending; *p; p = &(*p)->m_nextPending)
      if (*p == this) {
        *p = m_nextPending;
        break;
      }
  unlock();
  if (m_listened)
    for (auto p = &s_listened; *p; p = &(*p)->m_nextListened)
      if (*p == this) {
        *p = m_nextListened;
        break;
      }
}


void ValueBase::listen(Widget * owner, std::function<void()> function)
{
  if (!m_listened) {
    m_listened     = true;
    m_nextListened = s_listened;
    s_listened     = this;
  }
  if (owner)
    owner->m_bound = true;
  m_listeners.push_back({ owner, std::move(function) });
}


void ValueBase::changed()
{
  auto app = App::instance();
  if (!app)
    return;
  if (app->inTask()) {
    notify();
    return;
  }
  lock();
  bool wake = !s_pending;
  if (!m_pending) {
    m_pending     = true;
    m_nextPending = s_pending;
    s_pending     = this;
  }
  unlock();
  if (wake)
    app->wake();
}


void ValueBase::notify()
{
  // a function may add listeners (the vector moves) or delete widgets
  ++m_notifying;
  for (size_t i = 0; i < m_listeners.size(); ++i)
    if (m_listeners[i].function) {
      auto f = m_listeners[i].function;
      f();
    }
  if (--m_notifying == 0)
    m_listeners.erase(std::remove_if(m_listeners.begin(), m_listeners.end(), [] (Listener const & l) { return !l.function; }), m_listeners.end());
}


void ValueBase::forget(Widget * owner)
{
  for (auto v = s_listened; v; v = v->m_nextListened) {
    for (auto & l : v->m_listeners)
      if (l.owner == owner)
        l.function = nullptr;
    if (!v->m_notifying)
      v->m_listeners.erase(std::remove_if(v->m_listeners.begin(), v->m_listeners.end(), [] (Listener const & l) { return !l.function; }), v->m_listeners.end());
  }
}


// values written by the other tasks since the last frame. Returns false when there are others
bool App::deliverValues()
{
  for (int i = 0; i < 100; ++i) {
    ValueBase::lock();
    auto v = s_pending;
    if (v) {
      s_pending    = v->m_nextPending;
      v->m_pending = false;
    }
    ValueBase::unlock();
    if (!v)
      return true;
    v->notify();
  }
  return false;      // a task is writing without a pause: the display goes on
}


} } // end of namespaces
