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


#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <chrono>

#if __has_include("esp_netif.h")
  #include "esp_netif.h"
  #define FABSSH_NETIF_INIT() esp_netif_init()
#else
  #define FABSSH_NETIF_INIT()
#endif

#include "sshtransport.h"
#include "fabsshversion.h"


#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif


namespace fabssh {


static char const * CLIENT_VERSION = "SSH-2.0-FabSSH_" FABSSH_VERSION;

// every implementation must accept packets of 35000 bytes (RFC 4253, section 6.1)
static constexpr size_t MAX_PACKET_SIZE = 35000;

// a buffer larger than this one is released as soon as the packet has been processed
static constexpr size_t KEEP_BUFFER_SIZE = 5000;


int64_t milliseconds()
{
  using namespace std::chrono;
  return duration_cast<std::chrono::milliseconds>(steady_clock::now().time_since_epoch()).count();
}


// true when the socket is ready before the timeout
static bool waitSocket(int socket, bool write, int timeoutMS)
{
  if (socket < 0)
    return false;
  fd_set set;
  FD_ZERO(&set);
  FD_SET(socket, &set);
  timeval tv;
  tv.tv_sec  = timeoutMS / 1000;
  tv.tv_usec = (timeoutMS % 1000) * 1000;
  return select(socket + 1, write ? nullptr : &set, write ? &set : nullptr, nullptr, &tv) > 0;
}


void waitReadable(int socket, int timeoutMS)
{
  waitSocket(socket, false, timeoutMS);
}


Transport::Transport(PacketHandler const & packetHandler, HostKeyHandler const & hostKeyHandler)
  : m_packetHandler(packetHandler),
    m_hostKeyHandler(hostKeyHandler),
    m_socket(-1),
    m_timeoutMS(15000),
    m_error(Error::None),
    m_preferredKey(KeyType::None),
    m_exchanging(false),
    m_strict(false),
    m_keyExchanges(0),
    m_txSequence(0),
    m_rxSequence(0),
    m_rxCount(0),
    m_rxTotal(0),
    m_bytes(0),
    m_rekeyLimit(1ull << 30),
    m_lastReceived(0)
{
}


Transport::~Transport()
{
  closeSocket();
}


///////////////////////////////////////////////////////////////////////////////////
// Socket


void Transport::clearError()
{
  m_error = Error::None;
  m_errorMessage.clear();
}


// the first error is the interesting one
void Transport::fail(Error error, std::string const & message)
{
  if (m_error == Error::None) {
    m_error        = error;
    m_errorMessage = message;
  }
  closeSocket();
}


void Transport::closeSocket()
{
  if (m_socket >= 0)
    ::close(m_socket);
  m_socket     = -1;
  m_exchanging = false;
  m_txCipher.reset();
  m_rxCipher.reset();
  m_tx.release();
  m_pending.release();
  m_clientInit.release();
  m_serverInit.release();
  // m_rx is kept: the packet may be still in use by the caller
}


bool Transport::openSocket(char const * host, int port, int timeoutMS)
{
  FABSSH_NETIF_INIT();    // starts the TCP/IP stack, if not done yet

  addrinfo hints = { };
  hints.ai_family   = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo * list = nullptr;
  char portStr[8];
  snprintf(portStr, sizeof(portStr), "%d", port);
  if (getaddrinfo(host, portStr, &hints, &list) != 0 || !list) {
    fail(Error::Resolve, std::string("cannot resolve ") + host);
    return false;
  }

  bool timedOut = false;
  for (auto addr = list; addr && m_socket < 0; addr = addr->ai_next) {
    int s = ::socket(addr->ai_family, addr->ai_socktype, addr->ai_protocol);
    if (s < 0)
      continue;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    bool ok = ::connect(s, addr->ai_addr, addr->ai_addrlen) == 0;
    if (!ok && errno == EINPROGRESS) {
      if (waitSocket(s, true, timeoutMS)) {
        int err = 0;
        socklen_t len = sizeof(err);
        ok = getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0;
      } else
        timedOut = true;
    }
    if (ok)
      m_socket = s;
    else
      ::close(s);
  }
  freeaddrinfo(list);

  if (m_socket < 0) {
    fail(timedOut ? Error::Timeout : Error::Connect, std::string("cannot connect to ") + host + " port " + portStr);
    return false;
  }

  int one = 1;
  setsockopt(m_socket, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  #ifdef SO_NOSIGPIPE
  setsockopt(m_socket, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
  #endif
  return true;
}


bool Transport::sendRaw(uint8_t const * data, size_t size)
{
  int64_t deadline = milliseconds() + m_timeoutMS;
  while (size > 0) {
    if (m_socket < 0)
      return false;
    auto r = ::send(m_socket, data, size, MSG_NOSIGNAL);
    if (r > 0) {
      data    += r;
      size    -= r;
      deadline = milliseconds() + m_timeoutMS;
    } else if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ENOMEM || errno == ENOBUFS)) {
      if (milliseconds() >= deadline) {
        fail(Error::Timeout, "timeout sending data");
        return false;
      }
      waitSocket(m_socket, true, 20);
    } else {
      fail(Error::Closed, "connection lost");
      return false;
    }
  }
  return true;
}


// returns the number of bytes received, 0 = nothing available, -1 = disconnected
int Transport::receiveRaw(uint8_t * data, size_t size)
{
  if (m_socket < 0)
    return -1;
  auto r = ::recv(m_socket, data, size, 0);
  if (r > 0)
    return (int) r;
  if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
    return 0;
  fail(Error::Closed, r == 0 ? "connection closed by the server" : "connection lost");
  return -1;
}


bool Transport::connect(char const * host, int port, int timeoutMS, KeyType preferredKey)
{
  closeSocket();
  clearError();
  m_serverVersion.clear();
  m_serverSignatures.clear();
  m_algorithms.clear();
  m_hostKey      = HostKey();
  m_preferredKey = preferredKey;
  m_sessionID.release();
  m_strict       = false;
  m_keyExchanges = 0;
  m_txSequence   = 0;
  m_rxSequence   = 0;
  m_rxCount      = 0;
  m_rxTotal      = 0;
  m_bytes        = 0;

  if (psa_crypto_init() != PSA_SUCCESS) {
    fail(Error::Crypto, "cannot initialize the cryptography");
    return false;
  }

  if (!openSocket(host, port, timeoutMS))
    return false;

  m_lastReceived = milliseconds();
  return exchangeVersions(milliseconds() + timeoutMS) && keyExchange(false);
}


void Transport::disconnect()
{
  if (m_socket >= 0 && !m_exchanging && m_keyExchanges > 0) {
    Buffer msg;
    msg.putU8(MSG_DISCONNECT);
    msg.putU32(11);           // by application
    msg.putString("disconnected by user");
    msg.putString("");
    sendPacket(msg);
  }
  closeSocket();
  m_rx.release();
  m_payload = Slice();
  m_rxCount = 0;
  m_rxTotal = 0;
}


bool Transport::exchangeVersions(int64_t deadline)
{
  std::string hello = std::string(CLIENT_VERSION) + "\r\n";
  if (!sendRaw((uint8_t const *) hello.data(), hello.size()))
    return false;

  // the server may send some lines of text before its version
  std::string line;
  size_t total = 0;
  while (true) {
    uint8_t c;
    int r = receiveRaw(&c, 1);
    if (r < 0)
      return false;
    if (r == 0) {
      if (milliseconds() >= deadline) {
        fail(Error::Timeout, "timeout waiting for the version of the server");
        return false;
      }
      waitSocket(m_socket, false, 50);
      continue;
    }
    if (++total > 8192 || line.size() > 1024) {
      fail(Error::Protocol, "not an SSH server");
      return false;
    }
    if (c != '\n') {
      line += (char) c;
      continue;
    }
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (line.compare(0, 4, "SSH-") == 0)
      break;
    line.clear();
  }

  if (line.compare(0, 8, "SSH-2.0-") != 0 && line.compare(0, 9, "SSH-1.99-") != 0) {
    fail(Error::Protocol, "the server doesn't support SSH version 2");
    return false;
  }
  m_serverVersion = line;
  return true;
}


///////////////////////////////////////////////////////////////////////////////////
// Binary packets


bool Transport::sendPacket(Buffer const & payload)
{
  if (m_socket < 0)
    return false;

  size_t block   = m_txCipher.blockSize();
  size_t aligned = 1 + payload.size() + (m_txCipher.active() && m_txCipher.clearLength() ? 0 : 4);
  size_t padding = block - aligned % block;
  if (padding < 4)
    padding += block;
  size_t size = 4 + 1 + payload.size() + padding;

  if (!payload.ok() || !m_tx.resize(size + m_txCipher.tagSize())) {
    fail(Error::Memory, "not enough memory");
    return false;
  }
  m_tx.clear();
  m_tx.putU32((uint32_t)(size - 4));
  m_tx.putU8((uint8_t) padding);
  m_tx.put(payload.data(), payload.size());
  auto pad = m_tx.extend(padding);
  m_tx.extend(m_txCipher.tagSize());

  if (!randomBytes(pad, padding) || !m_txCipher.seal(m_txSequence, m_tx.data(), size)) {
    fail(Error::Crypto, "cannot encrypt a packet");
    return false;
  }
  ++m_txSequence;
  m_bytes += size;
  return sendRaw(m_tx.data(), m_tx.size());
}


bool Transport::send(Buffer const & payload)
{
  if (m_socket < 0)
    return false;
  if (m_exchanging) {
    // only key exchange messages are allowed: this one is sent when the new keys are ready
    m_pending.putString(payload);
    if (!payload.ok() || !m_pending.ok()) {
      fail(Error::Memory, "not enough memory");
      return false;
    }
    return true;
  }
  return sendPacket(payload);
}


// Reads a packet into m_payload, without waiting. Returns 1 = packet ready, 0 = not complete, -1 = disconnected
int Transport::readPacket()
{
  if (m_socket < 0)
    return -1;

  if (m_rxCount == 0 && m_rx.capacity() > KEEP_BUFFER_SIZE)
    m_rx.release();

  size_t header = m_rxCipher.clearLength() ? 4 : m_rxCipher.blockSize();

  while (true) {

    size_t needed = m_rxTotal ? m_rxTotal : header;
    if (!m_rx.reserve(needed)) {
      fail(Error::Memory, "not enough memory");
      return -1;
    }
    // Buffer copies only the bytes within its size when it grows
    if (m_rx.size() < needed)
      m_rx.resize(needed);

    while (m_rxCount < needed) {
      int r = receiveRaw(m_rx.data() + m_rxCount, needed - m_rxCount);
      if (r <= 0)
        return r;
      m_rxCount += r;
      m_lastReceived = milliseconds();
    }

    if (m_rxTotal)
      break;

    if (!m_rxCipher.clearLength() && !m_rxCipher.openFirstBlock(m_rx.data())) {
      fail(Error::Crypto, "cannot decrypt a packet");
      return -1;
    }
    size_t length  = Reader(m_rx.data(), 4).getU32();
    size_t aligned = length + (m_rxCipher.active() && m_rxCipher.clearLength() ? 0 : 4);
    if (length > MAX_PACKET_SIZE || length < 6 || aligned % m_rxCipher.blockSize() != 0 || length + 4 < header) {
      fail(Error::Protocol, "invalid packet length");
      return -1;
    }
    m_rxTotal = 4 + length + m_rxCipher.tagSize();
  }

  size_t size = m_rxTotal - m_rxCipher.tagSize();
  if (!m_rxCipher.open(m_rxSequence, m_rx.data(), size)) {
    fail(Error::Protocol, "corrupted packet");
    return -1;
  }
  ++m_rxSequence;
  m_bytes  += size;
  m_rxCount = 0;
  m_rxTotal = 0;

  size_t padding = m_rx.data()[4];
  if (padding < 4 || 5 + padding >= size) {
    fail(Error::Protocol, "invalid padding");
    return -1;
  }
  m_payload.data = m_rx.data() + 5;
  m_payload.size = size - 5 - padding;
  return 1;
}


int Transport::waitPacket(int64_t deadline)
{
  while (true) {
    int r = readPacket();
    if (r != 0)
      return r;
    int64_t left = deadline - milliseconds();
    if (left <= 0)
      return 0;
    waitSocket(m_socket, false, left > 1000 ? 1000 : (int) left);
  }
}


// Processes the messages of the transport layer. Returns true when m_payload was one of them (or on failure).
bool Transport::handleTransport(bool strict)
{
  Reader r(m_payload);
  uint8_t type = r.getU8();

  if (type == MSG_DISCONNECT) {
    r.getU32();
    auto text = r.getString();
    fail(Error::Closed, "disconnected by the server: " + text.str());
    return true;
  }

  if (type != MSG_IGNORE && type != MSG_DEBUG && type != MSG_UNIMPLEMENTED && type != MSG_EXT_INFO)
    return false;

  if (strict) {
    // nothing can be injected into the first key exchange
    fail(Error::Protocol, "unexpected message during the key exchange");
    return true;
  }

  if (type == MSG_EXT_INFO) {
    uint32_t count = r.getU32();
    while (count-- > 0 && r.ok()) {
      auto name  = r.getString();
      auto value = r.getString();
      if (r.ok() && name.equals("server-sig-algs"))
        m_serverSignatures = value.str();
    }
  }
  return true;
}


int Transport::process(int timeoutMS)
{
  int r = waitPacket(milliseconds() + timeoutMS);
  if (r <= 0)
    return r;
  if (!handleTransport(false)) {
    uint8_t type = m_payload.data[0];
    if (type == MSG_KEXINIT) {
      keyExchange(true);
    } else if (type == MSG_SERVICE_ACCEPT || (type >= 50 && type <= 100)) {
      m_packetHandler(m_payload);
    } else if (type < 50) {
      fail(Error::Protocol, "unexpected message");
    } else {
      Buffer msg;
      msg.putU8(MSG_UNIMPLEMENTED);
      msg.putU32(m_rxSequence - 1);
      send(msg);
    }
  }
  return m_socket >= 0 ? 1 : -1;
}


///////////////////////////////////////////////////////////////////////////////////
// Key exchange


void Transport::rekeyIfNeeded()
{
  if (m_socket >= 0 && !m_exchanging && (m_bytes >= m_rekeyLimit || m_txSequence >= 0x80000000 || m_rxSequence >= 0x80000000))
    keyExchange(false);
}


bool Transport::sendKexInit()
{
  uint8_t cookie[16];
  if (!randomBytes(cookie, sizeof(cookie))) {
    fail(Error::Crypto, "no random numbers");
    return false;
  }

  // the server must use the type of key that is already known, otherwise the key would look changed
  std::string hostKeys = hostKeyAlgorithms();
  if (m_preferredKey == KeyType::ECDSA256)
    hostKeys = "ecdsa-sha2-nistp256,ssh-ed25519,rsa-sha2-512,rsa-sha2-256";
  else if (m_preferredKey == KeyType::RSA)
    hostKeys = "rsa-sha2-512,rsa-sha2-256,ssh-ed25519,ecdsa-sha2-nistp256";

  m_clientInit.clear();
  m_clientInit.putU8(MSG_KEXINIT);
  m_clientInit.put(cookie, sizeof(cookie));
  m_clientInit.putString(std::string(KeyExchange::algorithms()) + ",ext-info-c,kex-strict-c-v00@openssh.com");
  m_clientInit.putString(hostKeys);
  m_clientInit.putString(cipherAlgorithms());
  m_clientInit.putString(cipherAlgorithms());
  m_clientInit.putString(macAlgorithms());
  m_clientInit.putString(macAlgorithms());
  m_clientInit.putString("none");
  m_clientInit.putString("none");
  m_clientInit.putString("");
  m_clientInit.putString("");
  m_clientInit.putBool(false);
  m_clientInit.putU32(0);
  m_exchanging = true;
  return sendPacket(m_clientInit);
}


// received = the KEXINIT of the server is in m_payload
bool Transport::keyExchange(bool received)
{
  if (received) {
    m_serverInit.clear();
    m_serverInit.put(m_payload.data, m_payload.size);
  }

  if (!sendKexInit())
    return false;

  int64_t deadline = milliseconds() + m_timeoutMS;
  while (!received) {
    int r = waitPacket(deadline);
    if (r < 0)
      return false;
    if (r == 0) {
      fail(Error::Timeout, "timeout during the key exchange");
      return false;
    }
    uint8_t type = m_payload.data[0];
    if (type == MSG_KEXINIT) {
      m_serverInit.clear();
      m_serverInit.put(m_payload.data, m_payload.size);
      received = true;
    } else if (!handleTransport(false)) {
      // data sent by the server before it received our request
      if (m_keyExchanges == 0 || (type < 50 && type != MSG_SERVICE_ACCEPT)) {
        fail(Error::Protocol, "unexpected message during the key exchange");
        return false;
      }
      m_packetHandler(m_payload);
    }
    if (m_socket < 0)
      return false;
  }

  if (!m_serverInit.ok()) {
    fail(Error::Memory, "not enough memory");
    return false;
  }

  if (!negotiateAndExchange())
    return false;

  ++m_keyExchanges;
  m_exchanging = false;
  m_bytes      = 0;
  m_clientInit.release();
  m_serverInit.release();

  // messages waiting for the new keys
  Buffer pending;
  pending.swap(m_pending);
  Reader r(pending.data(), pending.size());
  while (r.left() > 0) {
    auto msg = r.getString();
    Buffer payload;
    payload.put(msg.data, msg.size);
    if (!send(payload))
      return false;
  }
  return m_socket >= 0;
}


// waits for a message of the key exchange
bool Transport::nextKexPacket(uint8_t type, int64_t deadline)
{
  while (true) {
    int r = waitPacket(deadline);
    if (r == 0)
      fail(Error::Timeout, "timeout during the key exchange");
    if (r <= 0)
      return false;
    if (m_payload.data[0] == type)
      return true;
    if (!handleTransport(m_strict && m_keyExchanges == 0)) {
      fail(Error::Protocol, "unexpected message during the key exchange");
      return false;
    }
    if (m_socket < 0)
      return false;
  }
}


bool Transport::deriveKey(char letter, uint8_t const secret[32], uint8_t const hash[32], uint8_t * out, size_t size)
{
  // K1 = HASH(K || H || letter || session_id), K2 = HASH(K || H || K1)...
  Buffer k;
  k.putMPInt(secret, 32);
  uint8_t block[64];
  for (size_t done = 0; done < size; done += 32) {
    SHA256 sha;
    sha.update(k.data(), k.size());
    sha.update(hash, 32);
    if (done == 0) {
      sha.update(&letter, 1);
      sha.update(m_sessionID.data(), m_sessionID.size());
    } else
      sha.update(block, done);
    if (done >= sizeof(block) || !k.ok() || !sha.finish(block + done))
      return false;
  }
  memcpy(out, block, size);
  mbedtls_platform_zeroize(block, sizeof(block));
  return true;
}


// The KEXINIT messages have been exchanged
bool Transport::negotiateAndExchange()
{
  Reader r(m_serverInit.data(), m_serverInit.size());
  r.getBytes(17);                    // type and cookie
  Slice lists[10];
  for (auto & list : lists)
    list = r.getString();
  bool guess = r.getBool();
  if (!r.ok()) {
    fail(Error::Protocol, "malformed key exchange message");
    return false;
  }

  bool first = m_keyExchanges == 0;
  if (first) {
    m_strict = listContains(lists[0], "kex-strict-s-v00@openssh.com");
    if (m_strict && m_rxSequence != 1) {
      fail(Error::Protocol, "unexpected message before the key exchange");
      return false;
    }
  }

  // our lists, from the message sent
  Reader own(m_clientInit.data(), m_clientInit.size());
  own.getBytes(17);
  own.getString();
  std::string ownHostKeys = own.getString().str();

  auto kexName     = negotiate(KeyExchange::algorithms(), lists[0]);
  auto hostKeyName = negotiate(ownHostKeys.c_str(), lists[1]);
  auto txCipher    = findCipher(negotiate(cipherAlgorithms(), lists[2]));
  auto rxCipher    = findCipher(negotiate(cipherAlgorithms(), lists[3]));
  auto txMac       = findMac(negotiate(macAlgorithms(), lists[4]));
  auto rxMac       = findMac(negotiate(macAlgorithms(), lists[5]));
  char const * missing = !kexName.size                      ? "key exchange" :
                         !hostKeyName.size                  ? "host key"     :
                         !txCipher || !rxCipher             ? "cipher"       :
                         (!txCipher->gcm && !txMac) || (!rxCipher->gcm && !rxMac) ? "MAC" :
                         !listContains(lists[6], "none") || !listContains(lists[7], "none") ? "compression" : nullptr;
  if (missing) {
    fail(Error::Algorithms, std::string("no ") + missing + " algorithm in common with the server");
    return false;
  }

  m_algorithms = kexName.str() + " " + hostKeyName.str() + " " + rxCipher->name;
  if (!rxCipher->gcm)
    m_algorithms += std::string(" ") + rxMac->name;

  int64_t deadline = milliseconds() + m_timeoutMS;

  if (guess) {
    // The server already sent a message for its preferred algorithms, to be ignored when they aren't the chosen ones.
    // Here a server has nothing to send first, but the rule is general.
    auto isFirst = [](Slice list, Slice name) {
      return list.size >= name.size && memcmp(list.data, name.data, name.size) == 0 && (list.size == name.size || list.data[name.size] == ',');
    };
    if (!isFirst(lists[0], kexName) || !isFirst(lists[1], hostKeyName)) {
      if (waitPacket(deadline) <= 0) {
        fail(Error::Timeout, "timeout during the key exchange");
        return false;
      }
    }
  }

  KeyExchange kex;
  if (!kex.begin(kexName)) {
    fail(Error::Crypto, "cannot generate the key exchange key");
    return false;
  }
  Buffer msg;
  msg.putU8(MSG_KEX_ECDH_INIT);
  msg.putString(kex.publicKey(), kex.publicKeySize());
  if (!sendPacket(msg) || !nextKexPacket(MSG_KEX_ECDH_REPLY, deadline))
    return false;

  Reader reply(m_payload);
  reply.getU8();
  auto keyBlob   = reply.getString();
  auto peer      = reply.getString();
  auto signature = reply.getString();
  uint8_t secret[32];
  if (!reply.ok() || !kex.agree(peer, secret)) {
    fail(Error::Protocol, "invalid key exchange message");
    return false;
  }

  // exchange hash
  uint8_t hash[32];
  SHA256 sha;
  Buffer k;
  k.putMPInt(secret, sizeof(secret));
  sha.updateString(CLIENT_VERSION, strlen(CLIENT_VERSION));
  sha.updateString(m_serverVersion.data(), m_serverVersion.size());
  sha.updateString(m_clientInit.data(), m_clientInit.size());
  sha.updateString(m_serverInit.data(), m_serverInit.size());
  sha.updateString(keyBlob.data, keyBlob.size);
  sha.updateString(kex.publicKey(), kex.publicKeySize());
  sha.updateString(peer.data, peer.size);
  sha.update(k.data(), k.size());
  if (!k.ok() || !sha.finish(hash)) {
    fail(Error::Crypto, "cannot calculate the exchange hash");
    return false;
  }
  kex.reset();

  if (!verifySignature(hostKeyName, keyBlob, signature, hash, sizeof(hash))) {
    fail(Error::HostKeyInvalid, "invalid signature of the host key");
    return false;
  }

  HostKey key;
  key.type = publicKeyType(keyBlob);
  key.blob.assign(keyBlob.data, keyBlob.data + keyBlob.size);
  if (first) {
    m_hostKey = key;
    if (!m_hostKeyHandler(key)) {
      fail(Error::HostKeyRejected, "host key not accepted");
      return false;
    }
    if (m_socket < 0)
      return false;
    m_sessionID.clear();
    m_sessionID.put(hash, sizeof(hash));
  } else if (!(key == m_hostKey)) {
    fail(Error::HostKeyInvalid, "the host key changed during the connection");
    return false;
  }

  // keys: A, C, E = client to server, B, D, F = server to client
  struct Keys {
    uint8_t iv[16], key[32], mac[64];
  } tx, rx;
  bool ok = m_sessionID.ok() &&
            deriveKey('A', secret, hash, tx.iv, 16) && deriveKey('C', secret, hash, tx.key, 32) && deriveKey('E', secret, hash, tx.mac, 64) &&
            deriveKey('B', secret, hash, rx.iv, 16) && deriveKey('D', secret, hash, rx.key, 32) && deriveKey('F', secret, hash, rx.mac, 64);
  mbedtls_platform_zeroize(secret, sizeof(secret));

  if (!ok)
    fail(Error::Crypto, "cannot derive the keys");

  if (ok) {
    Buffer newKeys;
    newKeys.putU8(MSG_NEWKEYS);
    ok = sendPacket(newKeys);
  }
  if (ok) {
    if (m_strict)
      m_txSequence = 0;
    ok = m_txCipher.begin(txCipher, txMac, true, tx.key, tx.iv, tx.mac);
    if (!ok)
      fail(Error::Crypto, "cannot set the encryption keys");
  }
  if (ok)
    // the user may have taken a while to accept the host key
    ok = nextKexPacket(MSG_NEWKEYS, milliseconds() + m_timeoutMS);
  if (ok) {
    if (m_strict)
      m_rxSequence = 0;
    ok = m_rxCipher.begin(rxCipher, rxMac, false, rx.key, rx.iv, rx.mac);
    if (!ok)
      fail(Error::Crypto, "cannot set the decryption keys");
  }
  mbedtls_platform_zeroize(&tx, sizeof(tx));
  mbedtls_platform_zeroize(&rx, sizeof(rx));
  return ok;
}


} // end of namespace
