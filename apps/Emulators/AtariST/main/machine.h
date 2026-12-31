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


// Atari ST hardware (520 / 1040 ST): 68000, GLUE + MMU + Shifter (video), MFP 68901 (timers, interrupts), keyboard ACIA
// and IKBD (keyboard, mouse, clock: the behaviour of its program, not the 6301 CPU), WD1772 + DMA (floppy disk images),
// YM2149 (sound).
// The video is captured line by line: palette, resolution and timer B changes made between two lines are shown.
// Not emulated: position of the changes inside a line, open borders, wait states, MIDI, hard disks, protected disks.
// This file doesn't depend on the display or on the input devices.


#include <stdint.h>
#include <stdio.h>

#include "emudevs/MC68000.h"
#include "emudevs/AY38910.h"
#include "emudevs/AtariSTFrame.h"

#include "msa.h"
#include "harddisk.h"


namespace st {


constexpr int CPU_CLOCK = 8021248;      // Hz (PAL)
constexpr int MFP_CLOCK = 2457600;      // Hz
constexpr int DRIVES    = 2;

constexpr int SAMPLE_RATE = 31250;

// joystick (setJoystick)
constexpr int JOY_UP    = 0x01;
constexpr int JOY_DOWN  = 0x02;
constexpr int JOY_LEFT  = 0x04;
constexpr int JOY_RIGHT = 0x08;
constexpr int JOY_FIRE  = 0x80;

typedef void (*SoundCallback)(void * context, int16_t const * samples, int count);

// a byte sent by the ST to the MIDI OUT port. time = when, in 1/CPU_CLOCK seconds from the start of the machine
typedef void (*MIDICallback)(void * context, uint8_t value, uint64_t time);

constexpr int NORMAL_SPEED = 16;        // Machine::setSpeed()
constexpr int MAX_SPEED    = 128;


class Machine {

public:

  Machine();
  ~Machine();

  /**
   * @brief Sets the ROM. It must stay valid, it is only read (it can be in flash). Takes effect at the next reset
   *
   * @param rom ROM image (see checkROM())
   * @param size 192 KB (at 0xFC0000: TOS 1.0 - 1.04, EmuTOS) or 256 KB (at 0xE00000: TOS 2.06, EmuTOS)
   */
  void setROM(uint8_t const * rom, int size = 192 * 1024) { m_rom = rom; m_romSize = size; }

  enum class ROMCheck { OK, NotValid, NotForST };

  // checks a ROM image from its size and its first 16 bytes. version = 0x0104 for TOS 1.04 (NotForST: STE, TT or Falcon)
  static ROMCheck checkROM(uint8_t const * header, int size, int * version);

  /**
   * @brief Sets the RAM
   *
   * @param ram Buffer (it must stay valid)
   * @param size 512 KB, 1, 2 or 4 MB
   */
  void setRAM(uint8_t * ram, int size)            { m_ram = ram; m_ramSize = size; }

  // where the picture is captured
  void setFrame(fabgl::AtariSTFrame * frame)      { m_frame = frame; }

  // monochrome monitor (SM124: high resolution, 71 Hz) or color monitor. Takes effect at the next reset
  void setMonochrome(bool value)                  { m_mono = value; }

  // power on
  void reset();

  // speed of the CPU in 1/16 of 8 MHz (NORMAL_SPEED..MAX_SPEED), the rest of the machine doesn't change. To be called
  // between two frames
  void setSpeed(int value)                        { m_speed = value; m_remainder = 0; }
  int speed()                                     { return m_speed; }

  // runs up to the next vertical blank. Returns the duration of the frame in 1/CPU_CLOCK seconds (the cycles of the CPU
  // at normal speed)
  int runFrame();

  // true if the CPU has waited for an interrupt (STOP) during the last frame
  bool idle()                                     { return m_idle; }

  // disks: images of the sectors (.ST), or MSA images (always write protected)
  bool insertDisk(int drive, char const * filename, bool writeProtected = false);
  void ejectDisk(int drive);

  // hard disks, seen by the operating system at the next reset
  HardDisks * hardDisks()                         { return &m_hardDisks; }

  // keyboard: scan code of the ST (1..0x72)
  void keyEvent(uint8_t scancode, bool down);

  // mouse: relative movement (dy > 0 = down), buttons (bit 0 = left, bit 1 = right)
  void mouseEvent(int dx, int dy, int buttons);

  // joystick (JOY_...). port 1 is the one of the games, port 0 is shared with the mouse
  void setJoystick(int port, int value)           { m_joystick[port] = value; }

  // receives the sound of each frame: signed 16 bit samples at SAMPLE_RATE
  void setSoundCallback(void * context, SoundCallback callback) { m_soundContext = context; m_soundCallback = callback; }

  // MIDI OUT
  void setMIDICallback(void * context, MIDICallback callback) { m_MIDIContext = context; m_MIDICallback = callback; }

  // MIDI IN: a byte that the ST will receive after "delay" (1/CPU_CLOCK seconds from now), never faster than the line
  // allows (3125 bytes per second). Returns false when the queue is full. To be called between two frames
  bool MIDIReceive(uint8_t value, uint32_t delay);

  // host time, given to the clock of the keyboard processor: year (0-99), month, day, hour, minute, second
  void setClock(uint8_t const * values);

  fabgl::MC68000 * CPU()                          { return &m_CPU; }
  uint8_t * RAM()                                 { return m_ram; }
  uint32_t frames()                               { return m_frames; }

  // statistics
  uint32_t busErrors()                            { return m_busErrors; }
  uint32_t slices()                               { return m_slices; }


private:

  static constexpr uint64_t NEVER = ~0ULL;

  // interrupt channels of the MFP
  enum { MFP_FDC = 7, MFP_ACIA = 6, MFP_TIMERD = 4, MFP_TIMERC = 5, MFP_TIMERB = 8, MFP_TIMERA = 13, MFP_MONO = 15 };

  struct Timer {
    uint8_t  control;     // 0 = stopped, 1..7 = divider, 8 = event count
    uint8_t  data;        // reload value
    uint8_t  count;       // current value (stopped, event count)
    uint64_t next;        // time of the next timeout, in 1/256 of a cycle
    uint64_t period;
  };

  struct Drive {
    FILE *   file;
    MSAImage * msa;       // nullptr = image of the sectors
    int      sides;
    int      sectors;     // per track
    int      tracks;
    bool     writeProtected;
    int      track;       // position of the head
  };

  // cycles executed by the CPU from the last event, at the current speed: in 1/(16 * speed) of a cycle at 8 MHz
  uint32_t elapsed()                              { return (uint32_t)(m_CPU.cycles() - m_CPUStart) * NORMAL_SPEED + m_remainder; }

  uint64_t now()                                  { return m_time + elapsed() / m_speed; }

  void resetDevices();
  void updateIPL();
  uint64_t nextEvent();
  void processEvents();

  static uint8_t  readByte(void * context, uint32_t address);
  static uint16_t readWord(void * context, uint32_t address);
  static void     writeByte(void * context, uint32_t address, uint8_t value);
  static void     writeWord(void * context, uint32_t address, uint16_t value);
  static void     resetInstruction(void * context);
  static bool     exceptionCallback(void * context, int vector);
  void     busError(uint32_t address, bool read);
  uint8_t  readIO(uint32_t address);
  void     writeIO(uint32_t address, uint8_t value);

  // video
  void     startFrame();
  int      lineAt(uint64_t time)                  { return (int)(time - m_frameStart) / m_cyclesPerLine; }
  void     capture(int endLine);
  void     captureNow();
  uint32_t videoCounter();

  // MFP
  void     MFPRaise(int channel);
  int      MFPPending();
  uint8_t  MFPRead(int reg);
  void     MFPWrite(int reg, uint8_t value);
  void     timerStart(Timer & timer, uint8_t control);
  uint8_t  timerRead(Timer & timer);
  void     timerWrite(Timer & timer, uint8_t value);
  void     timerCheck(Timer & timer, int channel, uint64_t time);
  void     updateTimers(uint64_t time);
  void     timerEvent(Timer & timer, int channel);
  void     setGPIP(int bit, bool value);

  // keyboard
  void     IKBDSend(uint8_t value);
  void     IKBDCommand(uint8_t value);
  void     updateACIA();
  void     updateACIAInterrupt();

  // MIDI
  int      MIDIByteTime();
  bool     MIDIInterrupt();
  void     MIDISend(uint8_t value, uint64_t time);
  void     MIDIWrite(uint8_t value);
  void     updateMIDI();

  // floppy disks
  uint16_t FDCRead();
  void     FDCWrite(uint16_t value);
  void     FDCCommand(uint8_t value);
  uint8_t  FDCStatus();
  Drive *  selectedDrive();
  bool     transferSectors(bool write);


  fabgl::MC68000 m_CPU;
  uint8_t const * m_rom;
  int            m_romSize;
  uint8_t *      m_ram;
  int            m_ramSize;
  bool           m_mono;
  bool           m_running;         // inside MC68000::run()

  uint64_t       m_time;            // at the start of the current slice
  uint32_t       m_CPUStart;
  uint32_t       m_speed;
  uint32_t       m_remainder;       // part of a cycle not yet in m_time
  bool           m_idle;
  uint32_t       m_frames;
  uint32_t       m_busErrors;
  uint32_t       m_slices;

  // video
  fabgl::AtariSTFrame * m_frame;
  uint64_t       m_frameStart;
  uint64_t       m_frameEnd;
  int            m_cyclesPerLine;
  int            m_firstLine;       // first line of the picture
  int            m_displayLines;    // 200 or 400
  int            m_displayStart;    // cycle of the line where the picture starts
  int            m_displayEnd;
  int            m_captured;        // lines of the picture already captured
  int            m_lastLine;        // for the horizontal blank interrupt
  int            m_nextTimerBLine;
  uint32_t       m_videoBase;
  uint32_t       m_frameBase;       // latched at the vertical blank
  uint16_t       m_palette[16];
  uint8_t        m_resolution;
  uint8_t        m_sync;
  uint8_t        m_memConf;
  bool           m_VBLPending;
  bool           m_HBLPending;

  // MFP
  uint8_t        m_GPIP, m_AER, m_DDR, m_VR;
  uint16_t       m_IER, m_IPR, m_ISR, m_IMR;
  Timer          m_timer[4];
  uint8_t        m_MFPOther[16];    // serial port registers

  // ACIA and IKBD
  uint8_t        m_ACIAControl;
  uint8_t        m_ACIAData;
  bool           m_ACIAFull;
  uint64_t       m_ACIANext;
  uint8_t        m_queue[128];
  int            m_queueHead, m_queueTail;
  uint8_t        m_command[8];
  int            m_commandLen;
  enum class Joystick : uint8_t { Off, Events, Monitor };
  void sendInput();
  void joystickState(uint8_t * port0, uint8_t * port1, uint8_t * mouseButtons);
  Joystick       m_joystickMode;
  uint8_t        m_joystick[2];
  uint8_t        m_joystickSent[2];
  int            m_monitorFrames;   // frames between two packets of the monitor mode
  bool           m_mouseEnabled;
  bool           m_mouseYUp;
  int            m_mouseDX, m_mouseDY;
  uint8_t        m_mouseButtons, m_mouseSent;
  uint8_t        m_clock[6];

  // MIDI ACIA
  uint8_t        m_MIDIControl;
  uint8_t        m_MIDIData;        // received
  bool           m_MIDIFull;        // a received byte is waiting to be read
  uint64_t       m_MIDINext;        // when the next byte of the queue is received
  uint64_t       m_MIDILast;        // when the last one has been received
  uint8_t        m_MIDITxData;      // waits for the end of the byte being sent
  bool           m_MIDITxFull;
  uint64_t       m_MIDITxEnd;       // when the byte being sent ends
  struct {
    uint8_t  value;
    uint64_t time;
  }              m_MIDIQueue[128];
  int            m_MIDIHead, m_MIDITail;
  void *         m_MIDIContext;
  MIDICallback   m_MIDICallback;

  // PSG
  uint8_t        m_PSGReg[16];
  uint8_t        m_PSGSelected;
  fabgl::AY38910 m_YM;

  // sound
  void renderSound(uint64_t time);
  void flushSound();
  static constexpr int MAX_FRAME_SAMPLES = 800;
  SoundCallback  m_soundCallback;
  void *         m_soundContext;
  uint64_t       m_soundStart;      // time of the first sample of m_samples
  uint32_t       m_soundFraction;   // part of a sample at that time (1/2^24)
  int            m_sampleCount;
  int32_t        m_DCIn, m_DCOut;
  int16_t        m_samples[MAX_FRAME_SAMPLES];

  // FDC and DMA
  Drive          m_drive[DRIVES];
  uint16_t       m_DMAMode;
  uint32_t       m_DMAAddress;
  uint8_t        m_DMACount;
  uint8_t        m_FDCTrack, m_FDCSector, m_FDCData;
  uint8_t        m_FDCState;        // error bits
  uint8_t        m_FDCNextState;
  bool           m_FDCTypeI;
  bool           m_FDCBusy;
  int            m_FDCStep;
  uint64_t       m_FDCNext;
  uint64_t       m_FDCMotorOff;
  HardDisks      m_hardDisks;
};


} // namespace st
