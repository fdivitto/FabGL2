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



#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "machine.h"

#include "fabgl.h"
#include "fabutils.h"


////////////////////////////////////////////////////////////////////////////////////
// Machine


Machine::Machine()
  : m_devices(nullptr),
    m_realSpeed(false),
    m_RAM(nullptr),
    m_menuCallback(nullptr)
{
  m_Z80.setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);
  m_i8080.setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);
}


Machine::~Machine()
{
  heap_caps_free(m_RAM);
}


void Machine::attachDevice(fabgl::MITS88Device * device)
{
  device->next = m_devices;
  m_devices = device;
}


void Machine::load(int address, uint8_t const * data, int length)
{
  for (int i = 0; i < length; ++i)
    m_RAM[address + i] = data[i];
}


void Machine::attachRAM(int RAMSize)
{
  // internal RAM: with PSRAM enabled malloc() would put it there, slower
  m_RAM = (uint8_t*) heap_caps_malloc(RAMSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!m_RAM)
    m_RAM = (uint8_t*) malloc(RAMSize);
}


int Machine::nextStep(CPU cpu)
{
  return (cpu == CPU::i8080 ? m_i8080.step() : m_Z80.step());
}


void Machine::run(CPU cpu, int address)
{
  if (cpu == CPU::i8080) {
    m_i8080.reset();
    m_i8080.setPC(address);
  } else {
    m_Z80.reset();
    m_Z80.setPC(address);
  }

  constexpr int timeToCheckKeyboardReset = 50000;  // 25ms at 2MHz
  int timeToCheckKeyboard = timeToCheckKeyboardReset;

  int64_t halfMicros = 0;  // real speed: end time of the current instruction, in half microseconds

  while (true) {
    int cycles = nextStep(cpu);
    if (m_realSpeed) {
      // at 2MHz each cycle lasts 0.5us
      halfMicros += cycles;
      int64_t now = esp_timer_get_time() * 2;
      if (now - halfMicros > 20000)
        halfMicros = now;                // more than 10ms late (menu, disk access, just enabled...): don't recover
      while (now < halfMicros)
        now = esp_timer_get_time() * 2;
    }
    for (auto d = m_devices; d; d = d->next)
      d->tick(cycles);

    // time to check keyboard for menu key (F12 or PAUSE)?
    timeToCheckKeyboard -= cycles;
    if (timeToCheckKeyboard < 0) {
      timeToCheckKeyboard = timeToCheckKeyboardReset;
      auto keyboard = fabgl::PS2Controller::keyboard();
      if (m_menuCallback && (keyboard->isVKDown(VirtualKey::VK_PAUSE) || keyboard->isVKDown(VirtualKey::VK_F12)))
        m_menuCallback();
    }
  }

}


int Machine::readByte(void * context, int address)
{
  return ((Machine*)context)->m_RAM[address];
}


void Machine::writeByte(void * context, int address, int value)
{
  ((Machine*)context)->m_RAM[address] = value;
}


int Machine::readIO(void * context, int address)
{
  address &= 0xFF;  // 8 bit ports (Z80 puts A or B on the high byte)
  auto m = (Machine*)context;
  for (auto d = m->m_devices; d; d = d->next) {
    int value;
    if (d->read(address, &value))
      return value;
  }

  // not handlded!

  //printf("readIO 0x%x\n\r", address);

  return 0xff;
}


void Machine::writeIO(void * context, int address, int value)
{
  address &= 0xFF;  // 8 bit ports (Z80 puts A or B on the high byte)
  auto m = (Machine*)context;
  for (auto d = m->m_devices; d; d = d->next)
    if (d->write(address, value))
      return;

  // not handlded!

  //printf("writeIO 0x%x %d %c\n\r", address, value, (char)value);
}


// Machine
////////////////////////////////////////////////////////////////////////////////////
