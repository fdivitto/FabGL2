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
// This file doesn't depend on the display or on the input devices: the application gives keys and mouse movements,
// reads the frame buffer address and receives the sound samples.


#include <stdint.h>
#include <stdio.h>

#include "emudevs/MC68000.h"


namespace mac {


constexpr int      CPU_CLOCK          = 7833600;            // Hz
constexpr int      CYCLES_PER_LINE    = 352;                // 704 pixel clocks
constexpr int      LINES_PER_FRAME    = 370;
constexpr int      VISIBLE_LINES      = 342;
constexpr int      CYCLES_PER_FRAME   = CYCLES_PER_LINE * LINES_PER_FRAME;    // 130240 = 60.15 Hz
constexpr int      SOUND_SAMPLES      = LINES_PER_FRAME;    // one sample per line: 22255 Hz
constexpr int      DRIVES             = 2;                  // internal and external
constexpr int      TRACKBUFSIZE       = 9216;               // GCR stream of a track (12 sectors: 8836 bytes)
constexpr int      WRITEBUFSIZE       = 12288;
constexpr int      READBUFSIZE        = 12 * 512 + 12 * 12;  // sectors (and tags) of a track side, read at once


// raw image of a 3.5" disk (400K or 800K, raw sectors or Disk Copy 4.2)
struct FloppyDrive {
  FILE *     file;
  char *     filename;
  uint32_t   dataOffset;     // offset of sector 0 in the file
  int32_t    tagOffset;      // offset of the tags (Disk Copy 4.2), -1 = no tags
  uint8_t    sides;          // sides of the disk: 1 = 400K, 2 = 800K
  bool       writeProtected;
  bool       motorOn;
  bool       stepDirPrev;    // true = towards track 0
  bool       diskSwitched;
  uint8_t    cylinder;

  // GCR stream of the current track (both sides)
  uint8_t *  track[2];
  int        trackLength[2];
  int        trackCylinder[2];  // -1 = not valid
  int        pos;               // next byte to read
};


struct Keyboard {
  uint8_t    queue[32];
  uint8_t    head;
  uint8_t    count;
  uint8_t    response;
  bool       responsePending;
  bool       inquiry;        // waiting for a key or the timeout
  uint64_t   responseTime;   // response can be sent from this time
  uint64_t   inquiryEnd;     // send "null" at this time
  uint64_t   commandEnd;     // command shift out completed (0 = none)
  uint64_t   inputModeTime;  // shift register in input mode: a byte can be received from this time
  uint8_t    command;
};


typedef void (*SoundCallback)(void * context, uint8_t const * samples, int count, int volume, bool enabled);
typedef void (*DiskEjectCallback)(void * context, int drive);
// allocates the disk buffers (2 * TRACKBUFSIZE per drive, WRITEBUFSIZE, READBUFSIZE). The memory is never freed
typedef void * (*AllocCallback)(void * context, size_t size);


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
  void setAllocator(void * context, AllocCallback allocator)   { m_allocContext = context; m_allocator = allocator; }

  // resets the whole machine (power on)
  void reset();

  // runs one video frame (CYCLES_PER_FRAME cycles)
  void runFrame();

  // disks
  // returns false if the image is not valid, or if it is a 800K disk and the ROM is 64 KB (400K drives only)
  bool insertDisk(int drive, char const * filename, bool writeProtected = false);
  // size of the disk data (409600 or 819200), 0 = not a valid disk image
  static int diskImageSize(char const * filename);
  void ejectDisk(int drive);
  bool diskInserted(int drive)                   { return m_drive[drive].file != nullptr; }
  char const * diskFilename(int drive)           { return m_drive[drive].filename; }

  // keyboard: Macintosh key code (0x00..0x3a main keys, 0x41..0x5c keypad and arrows)
  void keyEvent(uint8_t keyCode, bool down);

  // mouse: relative movement (dy > 0 = down) and button
  void mouseMove(int dx, int dy);
  void mouseButton(bool down);

  // interrupt switch (programmer's switch, level 4)
  void interruptSwitch(bool down);

  // current frame buffer (64 bytes per line, 342 lines)
  uint8_t const * frameBuffer()                  { return m_ram + (m_ramSize - (m_mainScreen ? 0x5900 : 0xd900)); }

  void setSoundCallback(void * context, SoundCallback value)   { m_soundContext = context; m_soundCallback = value; }
  void setDiskEjectCallback(void * context, DiskEjectCallback value) { m_ejectContext = context; m_ejectCallback = value; }

  // parameter RAM (256 bytes), to save and restore it
  uint8_t * PRAM()                               { return m_PRAM; }
  bool PRAMChanged()                             { bool r = m_PRAMChanged; m_PRAMChanged = false; return r; }

  // seconds since 1 Jan 1904
  void setClock(uint32_t value)                  { m_RTCSeconds = value; }
  uint32_t clock()                               { return m_RTCSeconds; }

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
  void allocateBuffers();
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

  // SCC
  void SCCReset();
  uint8_t SCCRead(int channel, bool data);
  void SCCWrite(int channel, bool data, uint8_t value);
  void SCCSetDCD(int channel, bool value);
  bool SCCInterrupt();
  uint8_t SCCVector();

  // IWM and drives
  void IWMReset();
  uint8_t IWMAccess(uint32_t address, bool write, uint8_t value);
  void IWMSetLine(int line, bool level);
  FloppyDrive * IWMDrive();
  bool driveSense(FloppyDrive * d);
  void driveCommand(FloppyDrive * d);
  uint8_t driveReadByte(FloppyDrive * d);
  void driveBuildTrack(FloppyDrive * d, int cylinder, int side);
  void IWMWriteData(uint8_t value);
  void IWMFlushWrite();
  long sectorOffset(FloppyDrive * d, int cylinder, int side, int sector);

  // RTC
  void RTCLines(uint8_t pb, uint8_t ddrb);
  void RTCByteReceived(uint8_t value);

  // keyboard
  void keyboardCommand(uint8_t cmd);
  void keyboardDeliver();

  // SCSI (NCR 5380 without devices)
  uint8_t SCSIRead(int reg);
  void SCSIWrite(int reg, uint8_t value);

  // mouse
  void mouseStep();

  // sound
  void captureSound();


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
  bool             m_headSel;

  // SCC
  struct SCCChannel {
    uint8_t WR[16];
    uint8_t ptr;          // register pointer
    bool    DCD;
    bool    extIP;        // external/status interrupt pending
    uint8_t RR0Latched;   // RR0 latched at the ext/status interrupt
    bool    latched;
  };
  SCCChannel       m_SCC[2];      // 0 = A, 1 = B
  uint8_t          m_SCCWR9;
  uint8_t          m_SCCWR2;

  // mouse
  int              m_mouseDX;
  int              m_mouseDY;
  bool             m_mouseButton;
  bool             m_mouseX2, m_mouseY2;
  uint64_t         m_nextMouseStep;

  // IWM
  uint8_t          m_IWMLines;    // bit 0-3 = phases, 4 = enable, 5 = select, 6 = Q6, 7 = Q7
  uint8_t          m_IWMMode;
  void *           m_allocContext;
  AllocCallback    m_allocator;
  bool             m_buffersAllocated;
  uint8_t *        m_writeBuf;
  uint8_t *        m_readBuf;
  int              m_writeLen;
  uint64_t         m_lastWrite;
  bool             m_writing;
  FloppyDrive      m_drive[DRIVES];

  // RTC
  uint8_t          m_PRAM[256];
  bool             m_PRAMChanged;
  uint32_t         m_RTCSeconds;
  uint8_t          m_RTCWriteProtect;
  uint8_t          m_RTCLastLines;
  uint8_t          m_RTCShift;
  uint8_t          m_RTCBits;
  uint8_t          m_RTCState;    // 0 = command, 1 = second byte of extended command, 2 = write data, 3 = read data
  uint8_t          m_RTCCmd;
  uint8_t          m_RTCAddr;     // extended address
  uint8_t          m_RTCOut;      // data bit to the VIA (PB0 input)

  // keyboard
  Keyboard         m_kbd;

  // SCSI
  uint8_t          m_SCSIODR, m_SCSIICR, m_SCSIMR, m_SCSITCR;

  uint8_t          m_soundBuf[SOUND_SAMPLES];
  void *           m_soundContext;
  SoundCallback    m_soundCallback;
  void *           m_ejectContext;
  DiskEjectCallback m_ejectCallback;

  bool             m_interruptSwitch;
};


} // namespace mac
