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


#pragma once


// Macintosh 128K / 512K / Plus hardware: 68000, VIA 6522, SCC 8530 (mouse), IWM + Sony 3.5" drives, RTC with
// parameter RAM, keyboard (M0110/M0110A protocol), NCR 5380 (Plus ROM, no devices), video and sound buffers.
// CPU, SCC, IWM + drives, RTC and keyboard are library classes (emudevs); this file wires them through the VIA.
// This file doesn't depend on the display or on the input devices: the application gives keys and mouse movements,
// reads the frame buffer address and receives the sound samples.


#include <stdint.h>
#include <stdio.h>

#include "emudevs/MC68000.h"
#include "emudevs/Z8530.h"
#include "emudevs/MacIWM.h"
#include "emudevs/MacDiskDriver.h"
#include "emudevs/MacRTC.h"
#include "emudevs/MacKeyboard.h"


namespace mac {


constexpr int      CPU_CLOCK          = 7833600;            // Hz
constexpr int      CYCLES_PER_LINE    = 352;                // 704 pixel clocks
constexpr int      LINES_PER_FRAME    = 370;
constexpr int      VISIBLE_LINES      = 342;
constexpr int      CYCLES_PER_FRAME   = CYCLES_PER_LINE * LINES_PER_FRAME;    // 130240 = 60.15 Hz
constexpr int      SOUND_SAMPLES      = LINES_PER_FRAME;    // one sample per line: 22255 Hz
constexpr int      SOUND_LINES        = 10;                 // lines read from the sound buffer at a time (divides SOUND_SAMPLES)
constexpr int      DRIVES             = fabgl::MacIWM::DRIVES;
constexpr int      TRACKBUFSIZE       = fabgl::MacIWM::TRACKBUFSIZE;
constexpr int      WRITEBUFSIZE       = fabgl::MacIWM::WRITEBUFSIZE;
constexpr int      READBUFSIZE        = fabgl::MacIWM::READBUFSIZE;


// one frame of sound: signed samples, volume applied
typedef void (*SoundCallback)(void * context, int8_t const * samples, int count);
typedef fabgl::MacDiskEjectCallback DiskEjectCallback;
// allocates the disk buffers (2 * TRACKBUFSIZE per drive, WRITEBUFSIZE, READBUFSIZE). The memory is never freed
typedef fabgl::MacAllocCallback AllocCallback;


class Machine {

public:

  Machine();
  ~Machine();

  /**
   * @brief Sets the ROM
   *
   * @param rom 64 KB (Macintosh 128K/512K: 400K drives, no SCSI) or 128 KB (Macintosh 512Ke/Plus: 800K drives, SCSI).
   *            Must stay valid. Every 64 KB page can be in a different memory block (ie internal RAM)
   * @param size ROM size in bytes
   */
  void setROM(uint8_t * romPage0, uint8_t * romPage1, int size);

  // moves the ROM pages (same content and size, e.g. from internal RAM to PSRAM): allowed between frames
  void relocateROM(uint8_t * romPage0, uint8_t * romPage1);

  /**
   * @brief Sets the RAM
   *
   * @param ram RAM buffer (128 KB, 512 KB, 1 MB, 2 MB or 4 MB), must stay valid
   * @param size RAM size in bytes. With a 64 KB ROM only the first 512 KB are used
   */
  void setRAM(uint8_t * ram, int size);

  /**
   * @brief Sets the allocator of the disk buffers (tracks, writes, reads), called by the first reset()
   *
   * Without it the buffers are allocated with malloc() and freed by the destructor. Call before reset()
   */
  void setAllocator(void * context, AllocCallback allocator)   { m_IWM.setAllocator(context, allocator); }

  // resets the whole machine (power on)
  void reset();

  // runs one video frame (CYCLES_PER_FRAME cycles)
  void runFrame();

  // disks. With a 128 KB ROM (512Ke/Plus) the ".Sony" driver of the ROM is replaced by fabgl::MacDiskDriver: images
  // of any size (floppies, hard disk volumes). With a 64 KB ROM the disks go through the IWM floppy controller: 400K only
  // returns false if the image is not valid, or if it is not a 400K disk and the ROM is 64 KB
  bool insertDisk(int drive, char const * filename, bool writeProtected = false);
  // size of the disk data (multiple of 512 bytes), 0 = not a valid disk image
  static uint32_t diskImageSize(char const * filename) { return fabgl::MacDiskDriver::diskImageSize(filename); }
  // true if the image can be used with this ROM size (64 KB ROM: 400K disks only)
  static bool diskImageSupported(char const * filename, int ROMSize);
  void ejectDisk(int drive)                      { if (m_disk.installed()) m_disk.ejectDisk(drive); else m_IWM.ejectDisk(drive); }
  bool diskInserted(int drive)                   { return m_disk.installed() ? m_disk.diskInserted(drive) : m_IWM.diskInserted(drive); }
  char const * diskFilename(int drive)           { return m_disk.installed() ? m_disk.diskFilename(drive) : m_IWM.diskFilename(drive); }

  // keyboard: Macintosh key code (0x00..0x3a main keys, 0x41..0x5c keypad and arrows)
  void keyEvent(uint8_t keyCode, bool down)      { m_keyboard.keyEvent(keyCode, down); }

  // mouse: relative movement (dy > 0 = down) and button
  void mouseMove(int dx, int dy);
  void mouseButton(bool down);

  // interrupt switch (programmer's switch, level 4)
  void interruptSwitch(bool down);

  // current frame buffer (64 bytes per line, 342 lines)
  uint8_t const * frameBuffer()                  { return m_ram + (m_ramSize - (m_mainScreen ? 0x5900 : 0xd900)); }

  void setSoundCallback(void * context, SoundCallback value)   { m_soundContext = context; m_soundCallback = value; }
  void setDiskEjectCallback(void * context, DiskEjectCallback value) { m_IWM.setDiskEjectCallback(context, value); m_disk.setDiskEjectCallback(context, value); }

  // parameter RAM (256 bytes), to save and restore it
  uint8_t * PRAM()                               { return m_RTC.PRAM(); }
  bool PRAMChanged()                             { return m_RTC.PRAMChanged(); }

  // seconds since 1 Jan 1904
  void setClock(uint32_t value)                  { m_RTC.setSeconds(value); }
  uint32_t clock()                               { return m_RTC.seconds(); }

  fabgl::MC68000 * CPU()                         { return &m_CPU; }
  uint64_t cycles()                              { return now(); }
  uint8_t * RAM()                                { return m_ram; }
  int RAMSize()                                  { return m_ramSize; }
  bool isPlus()                                  { return m_romSize >= 0x20000; }

  // debug
  void dumpState();


private:

  uint64_t now()                                 { return m_time + (uint32_t)(m_CPU.cycles() - m_CPUStart); }

  void updateMemoryMap();
  void updateRAMSize();
  void updateIPL();
  void processEvents();
  uint64_t nextEvent();

  // memory callbacks
  static uint8_t readByte(void * context, uint32_t address);
  static uint16_t readWord(void * context, uint32_t address);
  static void writeByte(void * context, uint32_t address, uint8_t value);
  static void writeWord(void * context, uint32_t address, uint16_t value);
  static void resetInstruction(void * context);
  static bool exceptionCallback(void * context, int vector);
  uint8_t readIO(uint32_t address);
  void writeIO(uint32_t address, uint8_t value);

  // VIA
  void VIAReset();
  uint8_t VIARead(int reg);
  void VIAWrite(int reg, uint8_t value);
  void VIASetIFR(uint8_t bits);
  void VIAPortsChanged();
  uint8_t VIAPortA();
  uint8_t VIAPortB();
  uint16_t VIATimer1();
  uint16_t VIATimer2();
  void VIAUpdateTimer1Event();

  // SCSI (NCR 5380 without devices)
  uint8_t SCSIRead(int reg);
  void SCSIWrite(int reg, uint8_t value);

  // mouse
  void mouseStep();

  // sound
  void readSoundBuffer();
  void updateSound(uint64_t time);
  void setT1Output(bool value, uint64_t time);


  fabgl::MC68000   m_CPU;

  uint8_t *        m_rom[2];
  int              m_romSize;
  uint8_t *        m_ram;
  int              m_ramSize;       // used RAM
  int              m_ramProvided;   // RAM given by setRAM()

  uint64_t         m_time;          // cycles at the start of the current CPU slice
  uint32_t         m_CPUStart;      // CPU cycle counter at the start of the slice
  uint64_t         m_frameStart;
  uint64_t         m_nextVBL;
  uint64_t         m_nextSecond;

  // VIA
  uint8_t          m_ORA, m_ORB, m_DDRA, m_DDRB;
  uint8_t          m_ACR, m_PCR, m_IFR, m_IER, m_SR;
  uint16_t         m_T1Latch;
  uint8_t          m_T2LatchLo;
  uint64_t         m_T1Base;        // time when the counter was loaded with the latch
  uint64_t         m_T1Next;        // next T1 interrupt (~0 = none)
  bool             m_T1Output;      // PB7 driven by timer 1 (ACR bit 7)
  uint64_t         m_T2Base;
  uint16_t         m_T2Start;
  uint64_t         m_T2Next;
  uint8_t          m_lastPA;
  uint8_t          m_lastPB;

  // derived from the VIA outputs
  bool             m_overlay;
  bool             m_mainScreen;
  bool             m_mainSound;
  uint8_t          m_volume;
  bool             m_soundEnabled;

  fabgl::Z8530     m_SCC;
  fabgl::MacIWM    m_IWM;
  fabgl::MacDiskDriver m_disk;
  fabgl::MacRTC    m_RTC;
  fabgl::MacKeyboard m_keyboard;

  // mouse
  int              m_mouseDX;
  int              m_mouseDY;
  bool             m_mouseButton;
  bool             m_mouseX2, m_mouseY2;
  uint64_t         m_nextMouseStep;

  // SCSI
  uint8_t          m_SCSIODR, m_SCSIICR, m_SCSIMR, m_SCSITCR;

  uint8_t          m_soundBuf[SOUND_SAMPLES];   // values of the sound buffer, then the samples (int8_t)
  int              m_soundRead;     // words read from the sound buffer in this frame
  int              m_soundPos;      // cycles of this frame already converted to samples
  int              m_soundAcc;      // volume * cycles with the sound on, in the current line
  void *           m_soundContext;
  SoundCallback    m_soundCallback;

  bool             m_interruptSwitch;
};


} // namespace mac
