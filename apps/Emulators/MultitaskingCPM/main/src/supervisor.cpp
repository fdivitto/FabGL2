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



#include "supervisor.h"
#include "directsound.h"

#include "esp_log.h"


#pragma GCC optimize ("O2")


#define SESSIONTHREAD_TASK_PRIORITY 5
#define SESSION_MIN_MEM             20000

#if FABGL_HAS_VGA

#define SESSIONTHREAD_STACK_SIZE    4500

// UART Pins for normal serial
#define UART_RX 34
#define UART_TX 2

// UART Pins for USB serial
#define UART_URX 3
#define UART_UTX 1

#define UART_INDEX 2

#else

// ESP32-S3 boards with TFT display

#define SESSIONTHREAD_STACK_SIZE    6144

// internal memory needed by the tasks of a new session (its RAM can be in PSRAM)
#define SESSION_MIN_INTERNAL_MEM    40000

// UART Pins for normal serial (FNK0115: connected to its USB-UART chip)
#define UART_RX 44
#define UART_TX 43

#define UART_INDEX 1

#endif

#define UART_BAUD     115200
#define UART_DATALEN  8
#define UART_PARITY   'N'
#define UART_STOPBITS 1
#define UART_FLOWCTRL FlowControl::Software



Supervisor * Supervisor::s_singleton = nullptr;


Supervisor::Supervisor(BaseDisplayController * displayController)
  : m_displayController(displayController),
    m_activeSessionID(-1)
{
  if (s_singleton) {
    // no multiple instances allowed!
    abort();
  }
  s_singleton = this;

  for (int i = 0; i < MAXSESSIONS; ++i) {
    m_sessions[i].id                          = i;
    m_sessions[i].thread                      = nullptr;
    m_sessions[i].terminal                    = nullptr;
    m_sessions[i].serialPort                  = nullptr;
    m_sessions[i].serialPortTerminalConnector = nullptr;
  }
}


Supervisor::~Supervisor()
{
}


bool Supervisor::beginTerminal(Terminal * term, BaseDisplayController * displayController)
{
  if (!term->begin(displayController))
    return false;
  #if !FABGL_HAS_VGA
  // the largest font that gives at least 80 columns and 25 rows
  int width  = term->canvas()->getWidth();
  int height = term->canvas()->getHeight();
  term->loadFont(width < 640 ? &fabgl::FONT_6x12 : fabgl::getPresetFontInfo(width, height, 80, 25));  // 480x320: 80x26
  // one sound output for all the sessions
  term->setSoundGenerator(sharedSoundGenerator());
  #endif
  return true;
}


Terminal * Supervisor::createTerminal()
{
  #if !FABGL_HAS_VGA
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < SESSION_MIN_INTERNAL_MEM)
    return nullptr;
  #endif
  Terminal * term = new Terminal;
  if (!beginTerminal(term, m_displayController)) {
    // failed to initialize terminal
    delete term;
    return nullptr;
  }
  term->connectLocally();      // to use Terminal.read(), available(), etc..
  return term;
}


void Supervisor::activateSession(int id)
{
  if (m_sessions[id].terminal == nullptr) {
    m_sessions[id].terminal = createTerminal();
    if (m_sessions[id].terminal == nullptr)
      return; // failed
  }

  // TFT: no animation, scrolling the whole screen column by column takes seconds
  auto trans = (!FABGL_HAS_VGA || m_activeSessionID == -1 ? TerminalTransition::None : (id < m_activeSessionID ? TerminalTransition::LeftToRight : TerminalTransition::RightToLeft));
  m_sessions[id].terminal->activate(trans);
  m_activeSessionID = id;

  if (m_sessions[id].thread == nullptr) {
    if (CoreUsage::busiestCore() == -1)
      xTaskCreate(&sessionThread, "", SESSIONTHREAD_STACK_SIZE, &m_sessions[id], SESSIONTHREAD_TASK_PRIORITY, &m_sessions[id].thread);
    else
      xTaskCreatePinnedToCore(&sessionThread, "", SESSIONTHREAD_STACK_SIZE, &m_sessions[id], SESSIONTHREAD_TASK_PRIORITY, &m_sessions[id].thread, FABGL_HAS_VGA ? CoreUsage::quietCore() : CoreUsage::busiestCore()); // TFT: the display, WiFi and Bluetooth use the quiet core
  }
}


int Supervisor::getSessionIDByTaskHandle(TaskHandle_t taskHandle)
{
  for (int i = 0; i < MAXSESSIONS; ++i)
    if (m_sessions[i].thread == taskHandle)
      return i;
  return -1;
}


void Supervisor::abortSession(int id, AbortReason abortReason)
{
  if (m_sessions[id].thread) {
    m_sessions[id].hal->abort(abortReason);
    // send a character to unlock waiting terminal
    m_sessions[id].terminal->localWrite(ASCII_CTRLC);
  }
}


void Supervisor::waitTermination()
{
  for (bool loop = true; loop; ) {
    loop = false;
    for (int i = 0; i < MAXSESSIONS; ++i)
      if (m_sessions[i].thread) {
        loop = true;
        break;
      }
    vTaskDelay(1000);
  }
}


int Supervisor::getOpenSessions()
{
  int r = 0;
  for (int i = 0; i < MAXSESSIONS; ++i)
    if (m_sessions[i].thread)
      ++r;
  return r;
}


void Supervisor::sessionThread(void * arg)
{

  auto session = (Session*) arg;

  AbortReason abortReason = AbortReason::NoAbort;

  auto term = session->terminal;

  term->setTerminalType(TermType::ANSILegacy);
  term->setBackgroundColor(Color::Black);
  term->setForegroundColor(Color::BrightGreen);
  term->clear();
  term->enableCursor(true);

  while (true) {

    if (HAL::systemFree() < SESSION_MIN_MEM) {
      abortReason = AbortReason::OutOfMemory;
      break;
    }

    HAL hal;

    session->hal = &hal;

    hal.setTerminal(term);

    instance()->onNewSession(&hal);

    BIOS bios(&hal);
    BDOS bdos(&hal, &bios);
    CCP  ccp(&hal, &bdos);

    // initial path (needed to find "submit.com" at startup)
    bdos.setSearchPath("A:BIN");

    ccp.run();

    abortReason = hal.abortReason();

    break;
  }

  switch (abortReason) {
    case AbortReason::NoAbort:
      // should never reach this!
      break;
    case AbortReason::OutOfMemory:
      term->write("\r\n\nOut of memory, session aborted.\r\n");
      break;
    case AbortReason::GeneralFailure:
      term->write("\r\n\nGeneral failure, session aborted.\r\n");
      break;
    case AbortReason::AuxTerm:
    case AbortReason::USBTerm:
      term->write("\r\n\nOpening UART terminal...\r\n");
      term->disconnectLocally();
      session->serialPort = new SerialPort;
      session->serialPortTerminalConnector = new SerialPortTerminalConnector(session->serialPort, term);
      #if FABGL_HAS_VGA
      if (abortReason == AbortReason::AuxTerm)
        session->serialPort->setSignals(UART_RX, UART_TX);
      else
        session->serialPort->setSignals(UART_URX, UART_UTX);
      #else
      // the log messages use the same ports
      esp_log_level_set("*", ESP_LOG_NONE);
      if (abortReason == AbortReason::USBTerm && fabgl::Board::model() != fabgl::BoardModel::FreenoveFNK0115) {
        session->serialPort->setupUSB();
        vTaskDelete(NULL);
      }
      session->serialPort->setSignals(UART_RX, UART_TX);
      #endif
      session->serialPort->setup(UART_INDEX, UART_BAUD, UART_DATALEN, UART_PARITY, UART_STOPBITS, UART_FLOWCTRL);
      vTaskDelete(NULL);
      break;
    case AbortReason::SessionClosed:
      term->write("\r\n\nSession closed.");
      break;
  }

  term->flush();

  term->end();
  delete term;

  session->terminal = nullptr;
  session->thread = nullptr;

  vTaskDelete(NULL);
}
