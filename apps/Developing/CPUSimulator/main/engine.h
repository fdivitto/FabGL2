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


// Runs the machine in a task on the core that doesn't show the picture, at the selected speed


#pragma once


#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "machine.h"


struct Speed {
  char const * name;
  int          rate;      // instructions per second, or:
  static constexpr int RealTime = 0;
  static constexpr int Max      = -1;
};

constexpr int SpeedsCount   = 10;
constexpr int SpeedRealTime = 8;
extern Speed const Speeds[SpeedsCount];


class Engine {

public:

  // the user interface must lock() the engine while it uses the machine (recursive)
  Machine machine;

  bool begin();

  void lock()                              { xSemaphoreTakeRecursive(m_mutex, portMAX_DELAY); }
  void unlock()                            { xSemaphoreGiveRecursive(m_mutex); }

  // these ones only between lock() and unlock()
  void run(bool fast = false);             // fast = ignores the speed (step over, step out, run to cursor)
  void pause();
  void reset(Assembler const & program);
  void step();
  void stepBack();
  bool running() const                     { return m_running; }
  bool slow() const                        { return Speeds[m_speed].rate > 0 && Speeds[m_speed].rate <= SlowRate && !m_fast; }
  bool ended() const                       { return m_reason >= StopReason::Finished; }   // the program must restart
  void setSpeed(int value);
  int  speed() const                       { return m_speed; }
  StopReason reason() const                { return m_reason; }     // why it stopped, None = pause()

private:

  static constexpr int SlowRate   = 100;   // up to this speed every instruction is executed like a step
  static constexpr int SliceTime  = 8000;  // us

  static void task(void * arg);
  void slice();
  void stop(StopReason reason);

  SemaphoreHandle_t m_mutex;
  TaskHandle_t      m_task;
  volatile bool     m_running;
  bool              m_fast;
  bool              m_recording;           // between beginRun() and endRun() of the machine
  int               m_speed;
  StopReason        m_reason;
  int64_t           m_time;                // time of the last slice, or of the next instruction
  int64_t           m_credit;              // clock cycles (real time) or instructions x 1000000 to execute
};
