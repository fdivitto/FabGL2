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


#include <stdlib.h>

#include <algorithm>

#include "fabssh.h"
#include "sshbuffer.h"
#include "sshtransport.h"


namespace fabssh {


// size of the packets that the server can send: they are stored in memory before being decrypted
static constexpr uint32_t MAX_RECEIVE_PACKET = 4096;

// maximum data in a packet sent
static constexpr uint32_t MAX_SEND_PACKET = 2048;

static constexpr int WAIT_SLICE_MS = 50;

// large values, but the sum of window and adjustments cannot overflow
static constexpr uint32_t MAX_WINDOW = 0xffffffff;


///////////////////////////////////////////////////////////////////////////////////
// Ring


bool Channel::Ring::alloc(size_t bytes)
{
  if (size != bytes) {
    release();
    data = (uint8_t *) malloc(bytes);
    size = data ? bytes : 0;
  }
  start = count = 0;
  return data != nullptr;
}


void Channel::Ring::release()
{
  free(data);
  data = nullptr;
  size = start = count = 0;
}


// the caller has checked that there is enough space
void Channel::Ring::push(uint8_t const * src, size_t len)
{
  size_t end   = (start + count) % size;
  size_t first = std::min(len, size - end);
  memcpy(data + end, src, first);
  memcpy(data, src + first, len - first);
  count += len;
}


size_t Channel::Ring::pop(uint8_t * dst, size_t len)
{
  len = std::min(len, count);
  if (len > 0) {
    size_t first = std::min(len, size - start);
    memcpy(dst, data + start, first);
    memcpy(dst + first, data, len - first);
    start  = (start + len) % size;
    count -= len;
  }
  return len;
}


///////////////////////////////////////////////////////////////////////////////////
// Channel


Channel::Channel(Session & session, size_t bufferSize)
  : m_session(session),
    m_state(State::Closed),
    m_localID(0),
    m_remoteID(0),
    m_bufferSize(bufferSize < 1024 ? 1024 : bufferSize),
    m_separateStderr(false),
    m_registered(false),
    m_localWindow(0),
    m_consumed(0),
    m_remoteWindow(0),
    m_remoteMaxPacket(0),
    m_reply(0),
    m_remoteEOF(false),
    m_remoteClosed(true),
    m_localEOF(false),
    m_closeSent(false),
    m_exitStatus(-1)
{
}


Channel::~Channel()
{
  close();
  m_stdout.release();
  m_stderr.release();
}


bool Channel::open()
{
  return openChannel("session", nullptr, 0);
}


bool Channel::openTCP(char const * host, int port)
{
  return openChannel("direct-tcpip", host, port);
}


bool Channel::openChannel(char const * type, char const * host, int port)
{
  close();
  {
    Session::Lock lock(m_session.m_mutex);
    if (!m_session.m_authenticated || !m_session.connected()) {
      m_session.setError(Error::State, "not authenticated");
      return false;
    }
    if (!m_stdout.alloc(m_bufferSize) || (m_separateStderr && !m_stderr.alloc(m_bufferSize))) {
      m_session.setError(Error::Memory, "not enough memory for the channel");
      return false;
    }
    m_localID         = m_session.m_nextChannelID++;
    m_localWindow     = m_bufferSize;
    m_consumed        = 0;
    m_remoteWindow    = 0;
    m_remoteMaxPacket = 0;
    m_reply           = 0;
    m_remoteEOF       = false;
    m_remoteClosed    = false;
    m_localEOF        = false;
    m_closeSent       = false;
    m_exitStatus      = -1;
    m_exitSignal.clear();
    m_failure.clear();
    m_state           = State::Opening;
    m_registered      = true;
    m_session.m_channels.push_back(this);

    Buffer msg;
    msg.putU8(MSG_CHANNEL_OPEN);
    msg.putString(type);
    msg.putU32(m_localID);
    msg.putU32(m_localWindow);
    msg.putU32(std::min(m_localWindow, MAX_RECEIVE_PACKET));
    if (host) {
      msg.putString(host);
      msg.putU32(port);
      msg.putString("127.0.0.1");      // originator
      msg.putU32(0);
    }
    m_session.m_transport->send(msg);
  }

  bool answered = m_session.waitFor([this] { return m_state != State::Opening; }, m_session.m_transport->timeout());

  Session::Lock lock(m_session.m_mutex);
  if (m_state == State::Open)
    return true;
  m_session.setError(answered ? Error::Channel : Error::Timeout,
                     answered ? "channel refused by the server: " + m_failure : "timeout opening the channel");
  detach();
  return false;
}


// removes the channel from the session. The data already received can still be read.
void Channel::detach()
{
  if (m_registered) {
    auto & list = m_session.m_channels;
    list.erase(std::remove(list.begin(), list.end(), this), list.end());
  }
  m_registered   = false;
  m_state        = State::Closed;
  m_remoteEOF    = true;
  m_remoteClosed = true;
  if (m_reply < 0)
    m_reply = 0;
}


void Channel::sendClose()
{
  if (!m_closeSent && m_state == State::Open) {
    m_closeSent = true;
    m_session.sendChannelMessage(MSG_CHANNEL_CLOSE, m_remoteID);
  }
}


void Channel::close()
{
  Session::Lock lock(m_session.m_mutex);
  sendClose();
  detach();
  m_stdout.count = 0;
  m_stderr.count = 0;
}


void Channel::handleMessage(uint8_t type, Slice content)
{
  Reader r(content);
  auto transport = m_session.m_transport.get();

  if (m_state == State::Opening) {
    if (type == MSG_CHANNEL_OPEN_CONFIRMATION) {
      m_remoteID        = r.getU32();
      m_remoteWindow    = r.getU32();
      m_remoteMaxPacket = r.getU32();
      if (r.ok() && m_remoteMaxPacket > 0)
        m_state = State::Open;
      else
        transport->fail(Error::Protocol, "malformed channel message");
    } else if (type == MSG_CHANNEL_OPEN_FAILURE) {
      r.getU32();
      m_failure = r.getString().str();
      m_state   = State::Closed;
    } else
      transport->fail(Error::Protocol, "unexpected channel message");
    return;
  }

  switch (type) {

    case MSG_CHANNEL_WINDOW_ADJUST: {
      uint32_t add = r.getU32();
      m_remoteWindow = add > MAX_WINDOW - m_remoteWindow ? MAX_WINDOW : m_remoteWindow + add;
      break;
    }

    case MSG_CHANNEL_DATA:
      receiveData(r.getString(), m_stdout);
      break;

    case MSG_CHANNEL_EXTENDED_DATA:
      r.getU32();        // always standard error
      receiveData(r.getString(), m_separateStderr ? m_stderr : m_stdout);
      break;

    case MSG_CHANNEL_EOF:
      m_remoteEOF = true;
      break;

    case MSG_CHANNEL_CLOSE:
      sendClose();
      detach();
      break;

    case MSG_CHANNEL_REQUEST: {
      auto name      = r.getString();
      bool wantReply = r.getBool();
      bool known     = true;
      if (name.equals("exit-status"))
        m_exitStatus = (int) r.getU32();
      else if (name.equals("exit-signal"))
        m_exitSignal = r.getString().str();
      else
        known = false;
      if (wantReply)
        m_session.sendChannelMessage(known ? MSG_CHANNEL_SUCCESS : MSG_CHANNEL_FAILURE, m_remoteID);
      break;
    }

    case MSG_CHANNEL_SUCCESS:
    case MSG_CHANNEL_FAILURE:
      if (m_reply < 0)
        m_reply = type == MSG_CHANNEL_SUCCESS ? 1 : 0;
      break;

    default:
      transport->fail(Error::Protocol, "unexpected channel message");
      return;
  }

  if (!r.ok())
    transport->fail(Error::Protocol, "malformed channel message");
}


void Channel::receiveData(Slice data, Ring & ring)
{
  if (data.size > m_localWindow || data.size > ring.size - ring.count) {
    m_session.m_transport->fail(Error::Protocol, "the server sent more data than allowed");
    return;
  }
  m_localWindow -= data.size;
  if (data.size > 0)
    ring.push(data.data, data.size);
}


// gives back to the server the space released by the application
void Channel::updateWindow(size_t consumed)
{
  m_consumed += consumed;
  if (m_state == State::Open && !m_remoteEOF && (m_consumed >= m_bufferSize / 2 || (m_localWindow == 0 && m_consumed > 0))) {
    Buffer msg;
    msg.putU8(MSG_CHANNEL_WINDOW_ADJUST);
    msg.putU32(m_remoteID);
    msg.putU32(m_consumed);
    if (m_session.m_transport->send(msg)) {
      m_localWindow += m_consumed;
      m_consumed     = 0;
    }
  }
}


///////////////////////////////////////////////////////////////////////////////////
// Requests


bool Channel::beginRequest(Buffer & msg, char const * type, bool wantReply)
{
  if (m_state != State::Open || !m_session.connected()) {
    m_session.setError(Error::State, "channel not open");
    return false;
  }
  msg.putU8(MSG_CHANNEL_REQUEST);
  msg.putU32(m_remoteID);
  msg.putString(type);
  msg.putBool(wantReply);
  return true;
}


// sends the request and waits for the answer
bool Channel::request(Buffer & msg)
{
  {
    Session::Lock lock(m_session.m_mutex);
    m_reply = -1;
    m_session.m_transport->send(msg);
  }
  bool answered = m_session.waitFor([this] { return m_reply >= 0; }, m_session.m_transport->timeout());
  Session::Lock lock(m_session.m_mutex);
  if (m_reply == 1)
    return true;
  m_session.setError(answered ? Error::Channel : Error::Timeout, answered ? "request refused by the server" : "timeout waiting for an answer");
  return false;
}


bool Channel::requestPTY(char const * term, int columns, int rows)
{
  Buffer msg;
  {
    Session::Lock lock(m_session.m_mutex);
    if (!beginRequest(msg, "pty-req", true))
      return false;
  }
  msg.putString(term);
  msg.putU32(columns);
  msg.putU32(rows);
  msg.putU32(0);            // size in pixels
  msg.putU32(0);
  // terminal modes: the default ones of the server, plus the character to erase and the speed
  Buffer modes;
  modes.putU8(3);           // VERASE
  modes.putU32(0x7f);
  modes.putU8(128);         // TTY_OP_ISPEED
  modes.putU32(38400);
  modes.putU8(129);         // TTY_OP_OSPEED
  modes.putU32(38400);
  modes.putU8(0);           // TTY_OP_END
  msg.putString(modes);
  return request(msg);
}


bool Channel::setEnv(char const * name, char const * value)
{
  Buffer msg;
  {
    Session::Lock lock(m_session.m_mutex);
    if (!beginRequest(msg, "env", true))
      return false;
  }
  msg.putString(name);
  msg.putString(value);
  return request(msg);
}


bool Channel::shell()
{
  Buffer msg;
  {
    Session::Lock lock(m_session.m_mutex);
    if (!beginRequest(msg, "shell", true))
      return false;
  }
  return request(msg);
}


bool Channel::exec(char const * command)
{
  Buffer msg;
  {
    Session::Lock lock(m_session.m_mutex);
    if (!beginRequest(msg, "exec", true))
      return false;
  }
  msg.putString(command);
  return request(msg);
}


bool Channel::subsystem(char const * name)
{
  Buffer msg;
  {
    Session::Lock lock(m_session.m_mutex);
    if (!beginRequest(msg, "subsystem", true))
      return false;
  }
  msg.putString(name);
  return request(msg);
}


bool Channel::resizePTY(int columns, int rows)
{
  Session::Lock lock(m_session.m_mutex);
  Buffer msg;
  if (!beginRequest(msg, "window-change", false))
    return false;
  msg.putU32(columns);
  msg.putU32(rows);
  msg.putU32(0);
  msg.putU32(0);
  return m_session.m_transport->send(msg);
}


bool Channel::sendSignal(char const * name)
{
  Session::Lock lock(m_session.m_mutex);
  Buffer msg;
  if (!beginRequest(msg, "signal", false))
    return false;
  msg.putString(name);
  return m_session.m_transport->send(msg);
}


///////////////////////////////////////////////////////////////////////////////////
// Data


int Channel::readRing(Ring & ring, void * buffer, size_t size, int timeoutMS)
{
  if (size == 0)
    return 0;
  int64_t deadline = milliseconds() + timeoutMS;
  while (true) {
    int socket;
    {
      Session::Lock lock(m_session.m_mutex);
      bool alive = m_registered;
      if (ring.count == 0 && alive) {
        // messages for other channels, window adjustments, etc. don't end the wait
        int packets = 0;
        while (packets < 16 && ring.count == 0 && m_registered && m_session.pump(1) > 0)
          ++packets;
        alive = m_registered && m_session.connected();
      }
      if (ring.count > 0) {
        size_t len = ring.pop((uint8_t *) buffer, size);
        updateWindow(len);
        return (int) len;
      }
      if (!alive || m_remoteEOF)
        return -1;
      socket = m_session.m_transport->socket();
    }
    int wait = WAIT_SLICE_MS;
    if (timeoutMS >= 0) {
      int64_t left = deadline - milliseconds();
      if (left <= 0)
        return 0;
      if (left < wait)
        wait = (int) left;
    }
    waitReadable(socket, wait);
  }
}


int Channel::read(void * buffer, size_t size, int timeoutMS)
{
  return readRing(m_stdout, buffer, size, timeoutMS);
}


int Channel::readStderr(void * buffer, size_t size, int timeoutMS)
{
  return m_separateStderr ? readRing(m_stderr, buffer, size, timeoutMS) : -1;
}


size_t Channel::available()
{
  Session::Lock lock(m_session.m_mutex);
  if (m_stdout.count == 0 && m_registered)
    m_session.pump(4);
  return m_stdout.count;
}


bool Channel::isOpen()
{
  Session::Lock lock(m_session.m_mutex);
  if (m_stdout.count > 0 || m_stderr.count > 0)
    return true;
  if (m_registered)
    m_session.pump(4);
  return m_stdout.count > 0 || m_stderr.count > 0 || (m_registered && !m_remoteEOF && m_session.connected());
}


size_t Channel::write(void const * data, size_t size, int timeoutMS)
{
  auto src = (uint8_t const *) data;
  size_t sent = 0;
  int64_t deadline = 0;
  bool waiting = false;
  while (sent < size) {
    int socket;
    {
      Session::Lock lock(m_session.m_mutex);
      if (m_registered)
        m_session.pump(4);
      if (!m_registered || m_state != State::Open || m_localEOF || !m_session.connected())
        return sent;
      if (!waiting) {
        deadline = milliseconds() + (timeoutMS < 0 ? m_session.m_transport->timeout() : timeoutMS);
        waiting  = true;
      }
      uint32_t len = std::min({ (uint32_t) std::min(size - sent, (size_t) MAX_SEND_PACKET), m_remoteWindow, m_remoteMaxPacket });
      if (len > 0) {
        Buffer msg;
        msg.reserve(9 + len);
        msg.putU8(MSG_CHANNEL_DATA);
        msg.putU32(m_remoteID);
        msg.putString(src + sent, len);
        if (!m_session.m_transport->send(msg))
          return sent;
        m_remoteWindow -= len;
        sent           += len;
        waiting         = false;
        continue;
      }
      socket = m_session.m_transport->socket();
    }
    int64_t left = deadline - milliseconds();
    if (left <= 0)
      break;
    waitReadable(socket, left < WAIT_SLICE_MS ? (int) left : WAIT_SLICE_MS);
  }
  return sent;
}


bool Channel::sendEOF()
{
  Session::Lock lock(m_session.m_mutex);
  if (m_state != State::Open || m_localEOF)
    return false;
  m_localEOF = true;
  return m_session.sendChannelMessage(MSG_CHANNEL_EOF, m_remoteID);
}


int Channel::exitStatus()
{
  // the status arrives before the end of the channel, usually after the end of the data
  if (m_remoteEOF)
    m_session.waitFor([this] { return m_exitStatus >= 0 || !m_exitSignal.empty() || !m_registered; }, m_session.m_transport->timeout());
  Session::Lock lock(m_session.m_mutex);
  return m_exitStatus;
}


std::string Channel::exitSignal()
{
  exitStatus();
  Session::Lock lock(m_session.m_mutex);
  return m_exitSignal;
}


} // end of namespace
