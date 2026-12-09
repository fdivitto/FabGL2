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


/*
   This is a basic implementation of IEC and Commodore DOS, used just to LOAD and SAVE programs, and to list directory content.
   Future improvements may add command channel and other file types (SEQ, REL...).
*/


#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::IECDrive (Commodore serial bus disk drive, files in a folder) and
 *        fabgl::PRGCreator.
 */


#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>

#include "fabutils.h"


#define DEBUGIEC 0


namespace fabgl {


/**
 * @brief Creates a Commodore BASIC program (PRG) in memory, line by line
 *
 * @ingroup emulation
 */
class PRGCreator {

public:

  PRGCreator(int startingAddress);
  ~PRGCreator();

  // line must end with "0"
  void addline(int linenumber, char const * data);

  void addline(int linenumber, void const * data, size_t datalen);

  uint8_t const * get() { return m_prg; }
  int len()             { return m_prglen; }

private:

  int       m_startingAddress;
  uint8_t * m_prg;
  int       m_prglen;

};


/** @brief Sets an output line of the drive: true = pulled down, false = released */
typedef void (*IECLineCallback)(void * context, bool value);


/**
 * @brief Commodore serial bus (IEC) disk drive: LOAD, SAVE and directory listing of the PRG files of a folder
 *
 * A basic implementation of the IEC protocol and of Commodore DOS, used to LOAD and SAVE programs and to list the
 * directory content (command channel and other file types are not emulated). The machine passes the ATN, CLK and
 * DATA lines with setInputATN(), setInputCLK(), setInputDATA() and receives the CLK and DATA lines driven by the
 * drive through the callbacks of setOutputCallbacks(). Files are read and written in the current directory of a
 * fabgl::FileBrowser.
 *
 * See the VIC20 app.
 *
 * @ingroup emulation
 */
class IECDrive {

  static constexpr int COMMANDBUFFERMAXLEN = 256;
  static constexpr int CHANNELSCOUNT       = 16;

  // link layer state (layer 1-2)
  enum class LinkState {
    Idle,
    SenderLookingForDevices,
    ReadyToReceive,
    WaitRecvDataValid,
    WaitRecvDataInvalid,
    DataAccepted,
    GoToIdle,
    TurnAround,
    TurnAroundReady,
    ReadyToSend,
    WaitReceiverReady,
    SendDataInvalid,
    SendDataValid,
    WaitDataAccepted,
    WaitEndOfEOIAck,
  };

  // arbitration layer state (layer 3)
  enum class ArbState {
    Idle,
    Listen,
    Open,
    Close,
    Talk,
  };

  enum class ChannelType {
    Closed,
    ReadDirectory,
    ReadPRG,
    WritePRG,
  };

public:

  /**
   * @brief Creates the drive
   *
   * @param fileBrowser Folder of the files (its current directory)
   * @param deviceNum Device number (8, 9...)
   */
  IECDrive(FileBrowser * fileBrowser, int deviceNum);

  /**
   * @brief Sets the callbacks that drive the DATA and CLK lines
   */
  void setOutputCallbacks(void * context, IECLineCallback setDATA, IECLineCallback setCLK)
  {
    m_context = context;
    m_setDATA = setDATA;
    m_setCLK  = setCLK;
  }
  ~IECDrive();

  void reset();

  void tick(int cycles);

  bool isActive()               { return m_inputATN || m_arbState != ArbState::Idle; }

  void setInputDATA(bool value) { m_inputDATA = value; }
  void setInputCLK(bool value)  { m_inputCLK  = value; }
  void setInputATN(bool value)  { m_inputATN  = value; }


private:

  void setDATA(bool value);
  void setCLK(bool value);

  void changeLinkState(LinkState newState);

  void changeArbState(ArbState newState);

  void processByte(uint8_t value);

  void processOPEN();
  void processCLOSE();
  void processWRITE();

  void fetchNextByteToSend();

  void prepareDirectoryRead();
  void finalizeDirectoryRead();


  FileBrowser *   m_fileBrowser;
  void *          m_context;
  IECLineCallback m_setDATA;
  IECLineCallback m_setCLK;

  uint8_t      m_deviceNum;     // this device number (8, 9...)

  // input signals - true = pulled-down, false = released (pulled-up)
  bool         m_inputATN;
  bool         m_inputDATA;
  bool         m_inputCLK;

  // previous state of ATN
  bool         m_prevATN;

  // link layer state
  LinkState    m_linkState;
  bool         m_isLastByte;
  bool         m_isEmpty;
  int          m_linkStateCycles;
  int          m_dataBit;
  uint8_t      m_curByte;

  // arbitration layer state
  ArbState     m_arbState;
  int          m_channel;                        // current listen/talk channel (-1 = not assigned)
  FILE *       m_files[CHANNELSCOUNT];           // associated file for each channel
  size_t       m_channelCounter[CHANNELSCOUNT];  // bytes counter used on talking mode
  ChannelType  m_channelType[CHANNELSCOUNT];
  uint8_t      m_commandBuffer[COMMANDBUFFERMAXLEN + 1];
  int          m_commandBufferLen;

  // directory support
  PRGCreator * m_PRGCreator;
  bool         m_shortDir;

};


} // end of namespace
