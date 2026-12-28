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


#include <algorithm>

#include "esp_timer.h"

#include "fabgl.h"
#include "engine.h"


Speed const Speeds[SpeedsCount] = {
  { "1 /s", 1 },       { "2 /s", 2 },       { "5 /s", 5 },         { "10 /s", 10 },               { "25 /s", 25 },
  { "100 /s", 100 },   { "1000 /s", 1000 }, { "10000 /s", 10000 }, { "REAL", Speed::RealTime },   { "MAX", Speed::Max },
};


bool Engine::begin()
{
  m_running   = false;
  m_fast      = false;
  m_recording = false;
  m_speed     = 3;
  m_reason    = StopReason::None;
  m_mutex     = xSemaphoreCreateRecursiveMutex();
  if (!machine.begin())
    return false;
  return xTaskCreatePinnedToCore(task, "cpu", 6144, this, 1, &m_task, fabgl::CoreUsage::quietCore()) == pdPASS;
}


void Engine::run(bool fast)
{
  m_fast    = fast;
  m_reason  = StopReason::None;
  m_credit  = 0;
  m_time    = esp_timer_get_time();
  m_running = true;
  xTaskNotifyGive(m_task);
}


void Engine::stop(StopReason reason)
{
  if (m_recording) {
    machine.endRun();
    m_recording = false;
  }
  m_reason  = reason;
  m_running = false;
}


void Engine::pause()
{
  if (m_running) {
    stop(StopReason::None);
    machine.clearConditions();
  }
}


void Engine::reset(Assembler const & program)
{
  pause();
  machine.reset(program);
  m_reason = StopReason::None;
}


void Engine::step()
{
  m_reason = machine.step();
}


void Engine::stepBack()
{
  if (machine.stepBack())
    m_reason = StopReason::None;
}


void Engine::setSpeed(int value)
{
  m_speed  = value;
  m_credit = 0;
  m_time   = esp_timer_get_time();
}


void Engine::slice()
{
  int64_t const now = esp_timer_get_time();
  int const rate = m_fast ? Speed::Max : Speeds[m_speed].rate;

  if (rate > 0 && rate <= SlowRate) {
    if (m_recording) {
      machine.endRun();
      m_recording = false;
    }
    if (now < m_time)
      return;
    m_time = std::max(m_time + 1000000 / rate, now - 100000);
    auto r = machine.step();
    if (r != StopReason::None)
      stop(r);
    return;
  }

  if (!m_recording) {
    machine.beginRun();
    m_recording = true;
    m_time      = now;
  }
  // no more than 50 ms to recover
  int64_t const elapsed = std::min<int64_t>(now - m_time, 50000);
  m_time = now;
  if (rate > 0)
    m_credit = std::min<int64_t>(m_credit + elapsed * rate, 50000LL * rate);
  else if (rate == Speed::RealTime)
    m_credit = std::min<int64_t>(m_credit + elapsed * machine.clock() / 1000000, machine.clock() / 20);

  while (m_running && esp_timer_get_time() - now < SliceTime) {
    StopReason r;
    if (rate > 0) {
      int const n = std::min<int64_t>(m_credit / 1000000, 500);
      if (n <= 0)
        break;
      r = machine.run(n, UINT32_MAX);
      m_credit -= n * 1000000LL;
    } else if (rate == Speed::RealTime) {
      if (m_credit <= 0)
        break;
      uint64_t const start = machine.cycles();
      r = machine.run(500, (uint32_t) m_credit);
      m_credit -= machine.cycles() - start;
    } else
      r = machine.run(500, UINT32_MAX);
    if (r != StopReason::None)
      stop(r);
  }
}


void Engine::task(void * arg)
{
  auto e = (Engine *) arg;
  while (true) {
    if (!e->m_running) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    e->lock();
    if (e->m_running)
      e->slice();
    e->unlock();
    vTaskDelay(1);
  }
}
