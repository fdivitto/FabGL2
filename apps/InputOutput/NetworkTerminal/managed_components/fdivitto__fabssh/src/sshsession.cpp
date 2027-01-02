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


#include "fabssh.h"
#include "sshbuffer.h"
#include "sshtransport.h"


namespace fabssh {


// maximum time spent waiting on the socket: another task may process the message we are waiting for
static constexpr int WAIT_SLICE_MS = 50;


Session::Session()
  : m_port(0),
    m_knownHosts(nullptr),
    m_error(Error::None),
    m_serviceAccepted(false),
    m_authenticated(false),
    m_partialSuccess(false),
    m_authReply(AuthReply::None),
    m_keepAliveMS(0),
    m_keepAlivePending(0),
    m_keepAliveTime(0),
    m_nextChannelID(0)
{
  m_transport.reset(new Transport([this](Slice payload) { handlePacket(payload); },
                                  [this](HostKey const & key) { return checkHostKey(key); }));
  m_authRequest.reset(new Buffer);
}


Session::~Session()
{
  disconnect();
}


void Session::setTimeout(int timeoutMS)
{
  Lock lock(m_mutex);
  m_transport->setTimeout(timeoutMS);
}


void Session::setRekeyLimit(uint64_t bytes)
{
  Lock lock(m_mutex);
  m_transport->setRekeyLimit(bytes);
}


void Session::setError(Error error, std::string const & message)
{
  m_error        = error;
  m_errorMessage = message;
}


// an error which closed the connection explains the ones that follow
Error Session::error()
{
  Lock lock(m_mutex);
  return m_transport->error() != Error::None ? m_transport->error() : m_error;
}


std::string Session::errorMessage()
{
  Lock lock(m_mutex);
  return m_transport->error() != Error::None ? m_transport->errorMessage() : m_errorMessage;
}


HostKey Session::hostKey()
{
  Lock lock(m_mutex);
  return m_transport->hostKey();
}


std::string Session::serverVersion()
{
  Lock lock(m_mutex);
  return m_transport->serverVersion();
}


std::string Session::algorithms()
{
  Lock lock(m_mutex);
  return m_transport->algorithms();
}


uint32_t Session::keyExchanges()
{
  Lock lock(m_mutex);
  return m_transport->keyExchanges();
}


bool Session::connected()
{
  Lock lock(m_mutex);
  return m_transport->connected();
}


///////////////////////////////////////////////////////////////////////////////////
// Connection


bool Session::connect(char const * host, int port, int timeoutMS)
{
  Lock lock(m_mutex);
  disconnect();
  setError(Error::None, "");
  m_host             = host;
  m_port             = port;
  m_keepAlivePending = 0;
  m_keepAliveTime    = 0;

  HostKey known;
  KeyType preferred = m_knownHosts && m_knownHosts->get(host, port, known) ? known.type : KeyType::None;
  return m_transport->connect(host, port, timeoutMS, preferred);
}


void Session::disconnect()
{
  Lock lock(m_mutex);
  m_transport->disconnect();
  auto channels = m_channels;
  for (auto channel : channels)
    channel->detach();
  m_channels.clear();
  m_serviceAccepted = false;
  m_authenticated   = false;
  m_partialSuccess  = false;
  m_authUser.clear();
  m_authMethods.clear();
  m_authRequest->release();
}


bool Session::checkHostKey(HostKey const & key)
{
  HostKey known;
  auto status = HostKeyStatus::Unknown;
  if (m_knownHosts && m_knownHosts->get(m_host.c_str(), m_port, known)) {
    if (known == key)
      return true;
    status = HostKeyStatus::Changed;
  }
  if (!m_hostKeyCallback || !m_hostKeyCallback(key, status))
    return false;
  if (m_knownHosts)
    m_knownHosts->set(m_host.c_str(), m_port, key);
  return true;
}


// Processes the messages already received
int Session::pump(int maxPackets)
{
  int count = 0;
  while (count < maxPackets) {
    int r = m_transport->process(0);
    if (r < 0)
      return -1;
    if (r == 0)
      break;
    ++count;
  }
  m_transport->rekeyIfNeeded();
  checkKeepAlive();
  return m_transport->connected() ? count : -1;
}


void Session::checkKeepAlive()
{
  if (m_keepAliveMS <= 0 || !m_authenticated || !m_transport->connected())
    return;
  int64_t now = milliseconds();
  if (m_transport->lastReceived() > m_keepAliveTime)
    m_keepAlivePending = 0;
  int64_t last = m_keepAlivePending ? m_keepAliveTime : m_transport->lastReceived();
  if (now - last < m_keepAliveMS)
    return;
  if (m_keepAlivePending >= 3) {
    m_transport->fail(Error::Timeout, "the server doesn't answer");
    return;
  }
  Buffer msg;
  msg.putU8(MSG_GLOBAL_REQUEST);
  msg.putString("keepalive@openssh.com");
  msg.putBool(true);
  m_transport->send(msg);
  m_keepAliveTime = now;
  ++m_keepAlivePending;
}


bool Session::process(int timeoutMS)
{
  int64_t deadline = milliseconds() + timeoutMS;
  while (true) {
    int socket;
    {
      Lock lock(m_mutex);
      int r = pump(16);
      if (r != 0)
        return r > 0;
      socket = m_transport->socket();
    }
    int64_t left = deadline - milliseconds();
    if (left <= 0)
      return true;
    waitReadable(socket, left < WAIT_SLICE_MS ? (int) left : WAIT_SLICE_MS);
  }
}


// Processes messages until done() is true. The mutex must not be locked by the caller. done() is called with the mutex locked.
bool Session::waitFor(std::function<bool()> const & done, int timeoutMS)
{
  int64_t deadline = milliseconds() + timeoutMS;
  while (true) {
    int socket, r;
    {
      Lock lock(m_mutex);
      if (done())
        return true;
      r = pump(1);
      if (done())
        return true;
      if (r < 0)
        return false;
      socket = m_transport->socket();
    }
    if (r == 0) {
      int64_t left = deadline - milliseconds();
      if (left <= 0)
        return false;
      waitReadable(socket, left < WAIT_SLICE_MS ? (int) left : WAIT_SLICE_MS);
    }
  }
}


Channel * Session::findChannel(uint32_t id)
{
  for (auto channel : m_channels)
    if (channel->m_localID == id)
      return channel;
  return nullptr;
}


bool Session::sendChannelMessage(uint8_t type, uint32_t remoteID)
{
  Buffer msg;
  msg.putU8(type);
  msg.putU32(remoteID);
  return m_transport->send(msg);
}


void Session::handlePacket(Slice payload)
{
  Reader r(payload);
  uint8_t type = r.getU8();

  switch (type) {

    case MSG_SERVICE_ACCEPT:
      m_serviceAccepted = true;
      return;

    case MSG_USERAUTH_FAILURE:
      m_authMethods    = r.getString().str();
      m_partialSuccess = r.getBool();
      m_authReply      = AuthReply::Failure;
      return;

    case MSG_USERAUTH_SUCCESS:
      // valid only as answer to a request
      if (!m_authUser.empty() && m_authReply == AuthReply::None) {
        m_authReply     = AuthReply::Success;
        m_authenticated = true;
      }
      return;

    case MSG_USERAUTH_BANNER:
      if (m_bannerCallback && !m_authenticated)
        m_bannerCallback(r.getString().str());
      return;

    case MSG_USERAUTH_INFO_REQUEST:
      m_authRequest->clear();
      m_authRequest->put(r.pos(), r.left());
      m_authReply = AuthReply::Request;
      return;

    case MSG_GLOBAL_REQUEST:
      r.getString();
      if (r.getBool()) {
        Buffer msg;
        msg.putU8(MSG_REQUEST_FAILURE);
        m_transport->send(msg);
      }
      return;

    case MSG_REQUEST_SUCCESS:
    case MSG_REQUEST_FAILURE:
      // answer to a keep alive (it may arrive in the same millisecond of the request: comparing the times isn't enough)
      m_keepAlivePending = 0;
      return;

    case MSG_CHANNEL_OPEN: {
      // channels opened by the server (X11, agent, forwarded ports) are never requested
      r.getString();
      Buffer msg;
      msg.putU8(MSG_CHANNEL_OPEN_FAILURE);
      msg.putU32(r.getU32());
      msg.putU32(1);          // administratively prohibited
      msg.putString("not supported");
      msg.putString("");
      m_transport->send(msg);
      return;
    }

    default:
      break;
  }

  if (type >= MSG_CHANNEL_OPEN_CONFIRMATION && type <= MSG_CHANNEL_FAILURE) {
    uint32_t id  = r.getU32();
    auto channel = findChannel(id);
    if (!r.ok())
      m_transport->fail(Error::Protocol, "malformed channel message");
    else if (channel)
      channel->handleMessage(type, Slice { r.pos(), r.left() });
    else if (type == MSG_CHANNEL_OPEN_CONFIRMATION)
      sendChannelMessage(MSG_CHANNEL_CLOSE, r.getU32());     // nobody is waiting for it any more
    // the other messages of a channel already closed are ignored
    return;
  }

  Buffer msg;
  msg.putU8(MSG_UNIMPLEMENTED);
  msg.putU32(0);
  m_transport->send(msg);
}


///////////////////////////////////////////////////////////////////////////////////
// Authentication
// The mutex is locked for the whole authentication


bool Session::authBegin(char const * user)
{
  m_partialSuccess = false;
  if (!m_transport->connected()) {
    setError(Error::State, "not connected");
    return false;
  }
  if (m_authenticated) {
    setError(Error::State, "already authenticated");
    return false;
  }
  m_authUser = user;
  if (!m_serviceAccepted) {
    Buffer msg;
    msg.putU8(MSG_SERVICE_REQUEST);
    msg.putString("ssh-userauth");
    m_transport->send(msg);
    int64_t deadline = milliseconds() + m_transport->timeout();
    while (!m_serviceAccepted) {
      int64_t left = deadline - milliseconds();
      if (left <= 0)
        m_transport->fail(Error::Timeout, "timeout waiting for the authentication service");
      if (m_transport->process(left > 0 ? (int) left : 0) < 0)
        return false;
    }
  }
  return true;
}


// sends a message and waits for the answer
Session::AuthReply Session::authSend(Buffer const & msg)
{
  m_authReply = AuthReply::None;
  if (!m_transport->send(msg))
    return AuthReply::None;
  int64_t deadline = milliseconds() + m_transport->timeout();
  while (m_authReply == AuthReply::None) {
    int64_t left = deadline - milliseconds();
    if (left <= 0)
      m_transport->fail(Error::Timeout, "timeout waiting for the authentication");
    if (m_transport->process(left > 0 ? (int) left : 0) < 0)
      break;
  }
  return m_authReply;
}


bool Session::authResult(AuthReply reply)
{
  if (reply == AuthReply::Success) {
    setError(Error::None, "");
    return true;
  }
  if (m_partialSuccess)
    setError(Error::AuthFailed, "another authentication is necessary: " + m_authMethods);
  else
    setError(Error::AuthFailed, "authentication failed");
  return false;
}


static void beginAuthRequest(Buffer & msg, std::string const & user, char const * method)
{
  msg.putU8(MSG_USERAUTH_REQUEST);
  msg.putString(user);
  msg.putString("ssh-connection");
  msg.putString(method);
}


int Session::authMethods(char const * user)
{
  Lock lock(m_mutex);
  if (!authBegin(user))
    return 0;
  Buffer msg;
  beginAuthRequest(msg, m_authUser, "none");
  auto reply = authSend(msg);
  if (reply == AuthReply::Success)
    return AuthNone;
  if (reply != AuthReply::Failure)
    return 0;
  Slice list { (uint8_t const *) m_authMethods.data(), m_authMethods.size() };
  return (listContains(list, "password") ? AuthPassword : 0) |
         (listContains(list, "publickey") ? AuthPublicKey : 0) |
         (listContains(list, "keyboard-interactive") ? AuthKeyboardInteractive : 0);
}


bool Session::authPassword(char const * user, char const * password)
{
  Lock lock(m_mutex);
  if (!authBegin(user))
    return false;

  Buffer msg;
  beginAuthRequest(msg, m_authUser, "password");
  msg.putBool(false);
  msg.putString(password);
  auto reply = authSend(msg);
  if (reply == AuthReply::Request) {
    setError(Error::AuthFailed, "the password has expired and must be changed");
    return false;
  }

  if (reply == AuthReply::Failure && !m_partialSuccess) {
    Slice list { (uint8_t const *) m_authMethods.data(), m_authMethods.size() };
    if (!listContains(list, "password") && listContains(list, "keyboard-interactive")) {
      // only one question, whose answer is hidden, can be a request for the password
      int questions = 0;
      return authKeyboardInteractive(user, [&](AuthPrompt const & prompt, std::string & answer) {
        if (prompt.echo || ++questions > 1)
          return false;
        answer = password;
        return true;
      });
    }
  }
  return authResult(reply);
}


bool Session::authPublicKey(char const * user, PrivateKey const & key)
{
  Lock lock(m_mutex);
  if (!key.valid()) {
    setError(Error::State, "no private key");
    return false;
  }
  if (!authBegin(user))
    return false;

  char const * algorithm = keyTypeName(key.type());
  if (key.type() == KeyType::RSA) {
    auto & list = m_transport->serverSignatures();
    algorithm = listContains(Slice { (uint8_t const *) list.data(), list.size() }, "rsa-sha2-512") ? "rsa-sha2-512" : "rsa-sha2-256";
  }

  Buffer msg;
  beginAuthRequest(msg, m_authUser, "publickey");
  msg.putBool(true);
  msg.putString(algorithm);
  msg.putString(key.publicBlob().data(), key.publicBlob().size());

  // signature of session identifier + message
  Buffer toSign;
  toSign.putString(m_transport->sessionID());
  toSign.put(msg.data(), msg.size());
  std::vector<uint8_t> signature;
  if (!msg.ok() || !toSign.ok() || !key.sign(algorithm, toSign.data(), toSign.size(), signature)) {
    setError(Error::Crypto, "cannot sign with the private key");
    return false;
  }
  msg.putString(signature.data(), signature.size());
  return authResult(authSend(msg));
}


bool Session::authKeyboardInteractive(char const * user, PromptCallback const & callback)
{
  Lock lock(m_mutex);
  if (!authBegin(user))
    return false;

  Buffer msg;
  beginAuthRequest(msg, m_authUser, "keyboard-interactive");
  msg.putString("");      // language
  msg.putString("");      // submethods
  auto reply = authSend(msg);

  while (reply == AuthReply::Request) {
    Buffer request;
    request.swap(*m_authRequest);
    Reader r(request.data(), request.size());
    AuthPrompt prompt;
    prompt.name        = r.getString().str();
    prompt.instruction = r.getString().str();
    r.getString();        // language
    uint32_t count = r.getU32();
    if (!r.ok() || count > 32) {
      m_transport->fail(Error::Protocol, "malformed authentication message");
      return false;
    }

    Buffer response;
    response.putU8(MSG_USERAUTH_INFO_RESPONSE);
    response.putU32(count);
    bool canceled = false;
    for (uint32_t i = 0; i < count && !canceled; ++i) {
      prompt.prompt = r.getString().str();
      prompt.echo   = r.getBool();
      if (!r.ok()) {
        m_transport->fail(Error::Protocol, "malformed authentication message");
        return false;
      }
      std::string answer;
      canceled = !callback || !callback(prompt, answer);
      response.putString(answer);
      if (!answer.empty())
        mbedtls_platform_zeroize(&answer[0], answer.size());
    }
    if (canceled) {
      // a new request of any kind abandons this one: "none" doesn't count as an attempt
      Buffer cancel;
      beginAuthRequest(cancel, m_authUser, "none");
      authSend(cancel);
      setError(Error::AuthFailed, "authentication canceled");
      return false;
    }
    reply = authSend(response);
  }
  return authResult(reply);
}


} // end of namespace
