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


#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include "midi.h"


namespace st {


// time from the frame that produces a byte to the byte on the line, microseconds: covers the frames that are late
constexpr int OUT_MARGIN = 3000;


bool MIDIPort::begin(MIDIMode mode, Machine * machine, int core, int outPin, int inPin)
{
  if (mode == MIDIMode::Off)
    return true;

  int rx = inPin, tx = outPin;
  if (mode == MIDIMode::USB) {
#if FABGL_HAS_VGA
    rx = 3;
    tx = 1;
#else
    m_nativeUSB = fabgl::Board::model() != fabgl::BoardModel::FreenoveFNK0115;    // the FNK0115 has a USB-UART chip
    rx = 44;
    tx = 43;
#endif
  }

  // with the picture on a TFT and the Bluetooth there is no room for 16 KB of internal RAM
  constexpr uint32_t CAPS = MALLOC_CAP_8BIT | (FABGL_HAS_VGA ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM);
  m_out = (OutByte *) heap_caps_malloc(OUTSIZE * sizeof(OutByte), CAPS);
  m_in  = (uint32_t *) heap_caps_malloc(INSIZE * sizeof(uint32_t), CAPS);
  if (!m_out || !m_in) {
    heap_caps_free(m_out);
    heap_caps_free(m_in);
    return false;
  }

  m_machine     = machine;
  m_outHead     = 0;
  m_outTail     = 0;
  m_inHead      = 0;
  m_inTail      = 0;
  m_offset      = 0;
  m_sent        = 0;
  m_received    = 0;
  m_lost        = 0;
  m_lastReceive = esp_timer_get_time();
  m_mode        = mode;

  m_serial.setCallbacks(this, rxReadyCallback, rxCallback);
  if (m_nativeUSB) {
#if FABGL_HAS_USB_SERIALPORT
    esp_log_level_set("*", ESP_LOG_NONE);
    m_serial.setupUSB();
#endif
  } else {
    // a UART other than the one of the console: the pins are taken from the console, so its messages don't mix with the MIDI
    m_serial.setSignals(rx, tx);
    m_serial.setup(FABGL_HAS_VGA ? 2 : 1, mode == MIDIMode::USB ? MIDI_USB_BAUD : 31250, 8, 'N', 1, fabgl::FlowControl::None);
    // nothing connected to MIDI IN: without the pull-up the noise of the near pins looks like MIDI messages (GPIO 34-39 of the ESP32 don't have it)
    if (rx >= 0 && GPIO_IS_VALID_OUTPUT_GPIO(rx))
      gpio_pullup_en((gpio_num_t) rx);
  }

  machine->setMIDICallback(this, sendCallback);
  xTaskCreatePinnedToCore(sendTask, "midi", 3072, this, 6, nullptr, core);
  return true;
}


// from the emulation
void MIDIPort::sendCallback(void * context, uint8_t value, uint64_t time)
{
  auto port  = (MIDIPort *) context;
  auto STime = (uint32_t)(time * 1000000 / CPU_CLOCK);
  auto now   = (uint32_t) esp_timer_get_time();

  // The delay is the one of the latest byte: when a byte is later than the others it grows at once, then it decreases slowly (1 us
  // for each byte), that also follows the difference between the two clocks
  int32_t early = (int32_t)(STime + port->m_offset - now);
  if (early < OUT_MARGIN || early > 200000)
    port->m_offset = now + OUT_MARGIN - STime;
  else
    --port->m_offset;

  int next = (port->m_outHead + 1) & (OUTSIZE - 1);
  while (next == port->m_outTail)
    vTaskDelay(1);
  port->m_out[port->m_outHead] = { STime + port->m_offset, value };
  port->m_outHead = next;
}


void MIDIPort::sendTask(void * arg)
{
  auto port = (MIDIPort *) arg;
  while (true) {
    while (port->m_outTail != port->m_outHead) {
      auto item = port->m_out[port->m_outTail];
      if ((int32_t)(item.time - (uint32_t) esp_timer_get_time()) > 500)
        break;
      port->m_serial.send(item.value);
      port->m_outTail = (port->m_outTail + 1) & (OUTSIZE - 1);
      port->m_sent    = port->m_sent + 1;
    }
    vTaskDelay(1);
  }
}


bool MIDIPort::rxReadyCallback(void * args, bool fromISR)
{
  auto port = (MIDIPort *) args;
  return ((port->m_inHead + 1) & (INSIZE - 1)) != port->m_inTail;
}


void MIDIPort::rxCallback(void * args, uint8_t value, bool fromISR)
{
  auto port = (MIDIPort *) args;
  int  next = (port->m_inHead + 1) & (INSIZE - 1);
  if (next == port->m_inTail) {
    port->m_lost = port->m_lost + 1;
    return;
  }
  port->m_in[port->m_inHead] = ((uint32_t) esp_timer_get_time() << 8) | value;
  port->m_inHead   = next;
  port->m_received = port->m_received + 1;
}


void MIDIPort::receive()
{
  if (m_mode == MIDIMode::Off)
    return;
  auto now  = (uint32_t) esp_timer_get_time();
  while (m_inTail != m_inHead) {
    uint32_t item  = m_in[m_inTail];
    // microseconds from the previous call. Bytes left there because the queue of the machine was full: at once
    int32_t  delay = (int32_t)((item & 0xffffff00) - (m_lastReceive << 8)) >> 8;
    delay = delay < 0 ? 0 : (delay > 40000 ? 40000 : delay);
    if (!m_machine->MIDIReceive(item, (uint64_t) delay * CPU_CLOCK / 1000000))
      break;
    m_inTail = (m_inTail + 1) & (INSIZE - 1);
  }
  m_lastReceive = now;
}


} // namespace st
