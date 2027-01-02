/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabSSH is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabSSH is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabSSH.  If not, see <https://www.gnu.org/licenses/>.
 */


#pragma once


/**
 * @file
 *
 * @brief Internal: SSH transport layer (RFC 4253). Socket, binary packets, key exchange.
 */


#include <stdint.h>
#include <stddef.h>

#include <functional>
#include <string>

#include "sshbuffer.h"
#include "sshcrypto.h"
#include "sshkeys.h"
#include "ssherror.h"


namespace fabssh {


// message numbers
enum : uint8_t {
  MSG_DISCONNECT                = 1,
  MSG_IGNORE                    = 2,
  MSG_UNIMPLEMENTED             = 3,
  MSG_DEBUG                     = 4,
  MSG_SERVICE_REQUEST           = 5,
  MSG_SERVICE_ACCEPT            = 6,
  MSG_EXT_INFO                  = 7,
  MSG_KEXINIT                   = 20,
  MSG_NEWKEYS                   = 21,
  MSG_KEX_ECDH_INIT             = 30,
  MSG_KEX_ECDH_REPLY            = 31,
  MSG_USERAUTH_REQUEST          = 50,
  MSG_USERAUTH_FAILURE          = 51,
  MSG_USERAUTH_SUCCESS          = 52,
  MSG_USERAUTH_BANNER           = 53,
  MSG_USERAUTH_INFO_REQUEST     = 60,   // also PASSWD_CHANGEREQ and PK_OK
  MSG_USERAUTH_INFO_RESPONSE    = 61,
  MSG_GLOBAL_REQUEST            = 80,
  MSG_REQUEST_SUCCESS           = 81,
  MSG_REQUEST_FAILURE           = 82,
  MSG_CHANNEL_OPEN              = 90,
  MSG_CHANNEL_OPEN_CONFIRMATION = 91,
  MSG_CHANNEL_OPEN_FAILURE      = 92,
  MSG_CHANNEL_WINDOW_ADJUST     = 93,
  MSG_CHANNEL_DATA              = 94,
  MSG_CHANNEL_EXTENDED_DATA     = 95,
  MSG_CHANNEL_EOF               = 96,
  MSG_CHANNEL_CLOSE             = 97,
  MSG_CHANNEL_REQUEST           = 98,
  MSG_CHANNEL_SUCCESS           = 99,
  MSG_CHANNEL_FAILURE           = 100,
};


// milliseconds from an arbitrary moment, never goes back
int64_t milliseconds();

// waits until the socket has something to read
void waitReadable(int socket, int timeoutMS);


// Not thread safe: Session serializes the calls
class Transport {

public:

  // receives the messages of the upper layers. The slice is valid only during the call.
  using PacketHandler = std::function<void(Slice payload)>;

  // asks whether the host key is trusted
  using HostKeyHandler = std::function<bool(HostKey const & key)>;

  Transport(PacketHandler const & packetHandler, HostKeyHandler const & hostKeyHandler);
  ~Transport();

  // preferredKey: host key type to ask first (the known one)
  bool connect(char const * host, int port, int timeoutMS, KeyType preferredKey);

  void disconnect();                       // clean disconnection
  void fail(Error error, std::string const & message);
  void clearError();

  bool connected() const                  { return m_socket >= 0; }
  int socket() const                      { return m_socket; }
  void setTimeout(int timeoutMS)          { m_timeoutMS = timeoutMS; }
  int timeout() const                     { return m_timeoutMS; }
  void setRekeyLimit(uint64_t bytes)      { m_rekeyLimit = bytes; }

  bool send(Buffer const & payload);

  // Processes one packet, waiting for it at most timeoutMS. Returns 1 = processed, 0 = nothing received, -1 = disconnected
  int process(int timeoutMS);

  // new keys, when enough data has been exchanged
  void rekeyIfNeeded();

  Error error() const                     { return m_error; }
  std::string const & errorMessage() const { return m_errorMessage; }
  Buffer const & sessionID() const        { return m_sessionID; }
  HostKey const & hostKey() const         { return m_hostKey; }
  std::string const & serverVersion() const { return m_serverVersion; }
  std::string const & serverSignatures() const { return m_serverSignatures; }
  std::string const & algorithms() const  { return m_algorithms; }
  int64_t lastReceived() const            { return m_lastReceived; }
  uint32_t keyExchanges() const           { return m_keyExchanges; }

private:

  bool openSocket(char const * host, int port, int timeoutMS);
  void closeSocket();
  bool sendRaw(uint8_t const * data, size_t size);
  int receiveRaw(uint8_t * data, size_t size);
  bool exchangeVersions(int64_t deadline);

  bool sendPacket(Buffer const & payload);
  int readPacket();
  int waitPacket(int64_t deadline);
  bool handleTransport(bool strict);
  bool nextKexPacket(uint8_t type, int64_t deadline);

  bool sendKexInit();
  bool keyExchange(bool received);
  bool negotiateAndExchange();
  bool deriveKey(char letter, uint8_t const secret[32], uint8_t const hash[32], uint8_t * out, size_t size);

  PacketHandler  m_packetHandler;
  HostKeyHandler m_hostKeyHandler;

  int            m_socket;
  int            m_timeoutMS;
  Error          m_error;
  std::string    m_errorMessage;

  std::string    m_serverVersion;
  std::string    m_serverSignatures;     // server-sig-algs
  std::string    m_algorithms;           // description of the negotiated algorithms
  HostKey        m_hostKey;
  KeyType        m_preferredKey;
  Buffer         m_sessionID;            // empty until the first key exchange is done

  Buffer         m_clientInit;           // KEXINIT payloads
  Buffer         m_serverInit;
  Buffer         m_pending;              // messages waiting for the end of the key exchange
  bool           m_exchanging;
  bool           m_strict;               // strict key exchange (Terrapin countermeasure)
  uint32_t       m_keyExchanges;

  PacketCipher   m_txCipher;
  PacketCipher   m_rxCipher;
  uint32_t       m_txSequence;
  uint32_t       m_rxSequence;
  Buffer         m_tx;
  Buffer         m_rx;
  size_t         m_rxCount;              // bytes of the current packet received so far
  size_t         m_rxTotal;              // size of the current packet, 0 = still unknown
  Slice          m_payload;              // last packet read
  uint64_t       m_bytes;                // exchanged with the current keys
  uint64_t       m_rekeyLimit;
  int64_t        m_lastReceived;
};


} // end of namespace
