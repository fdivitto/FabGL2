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
 * @brief This is the main include file of FabSSH: fabssh::Session, fabssh::Channel and the known hosts.
 */


#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "fabsshversion.h"
#include "ssherror.h"
#include "sshkeys.h"


/**
 * @brief SSH client library
 */
namespace fabssh {


class Transport;
class Channel;
class Buffer;
struct Slice;


///////////////////////////////////////////////////////////////////////////////////
// Known hosts


/** @brief What is known about the host key sent by the server */
enum class HostKeyStatus {
  Unknown,        /**< First connection to this host */
  Changed,        /**< The key is different from the saved one: this may be an attack */
};


/**
 * @brief Interface of the storage of the known host keys
 *
 * NVSKnownHosts stores them in the NVS flash partition. Implement this class to store them elsewhere.
 */
class KnownHosts {

public:

  virtual ~KnownHosts() { }

  /** @brief Gets the saved key of a host. Returns false when there isn't one. */
  virtual bool get(char const * host, int port, HostKey & key) = 0;

  /** @brief Saves (or replaces) the key of a host */
  virtual bool set(char const * host, int port, HostKey const & key) = 0;

  /** @brief Removes the key of a host */
  virtual bool remove(char const * host, int port) = 0;
};


/**
 * @brief Known host keys, stored in the NVS flash partition
 *
 * The application must have called nvs_flash_init() (always necessary to use WiFi).
 */
class NVSKnownHosts : public KnownHosts {

public:

  /**
   * @param nvsNamespace NVS namespace (max 15 characters)
   */
  NVSKnownHosts(char const * nvsNamespace = "fabssh") : m_namespace(nvsNamespace) { }

  bool get(char const * host, int port, HostKey & key) override;
  bool set(char const * host, int port, HostKey const & key) override;
  bool remove(char const * host, int port) override;

private:

  char const * m_namespace;
};


///////////////////////////////////////////////////////////////////////////////////
// Session


/** @brief Authentication methods, see Session::authMethods() */
enum AuthMethods {
  AuthNone                = 0x01,    /**< The user is already authenticated, nothing else is necessary */
  AuthPassword            = 0x02,    /**< Session::authPassword() */
  AuthPublicKey           = 0x04,    /**< Session::authPublicKey() */
  AuthKeyboardInteractive = 0x08,    /**< Session::authKeyboardInteractive() */
};


/** @brief Question of the server, during the keyboard-interactive authentication */
struct AuthPrompt {
  std::string name;           /**< Title of the request, usually empty */
  std::string instruction;    /**< Text to show before the questions, usually empty */
  std::string prompt;         /**< Text of the question, for example "Password: " */
  bool        echo;           /**< False when the answer must not be shown on the screen */
};


/**
 * @brief Connection to an SSH server
 *
 * Sessions and their channels can be used by several tasks: for example one task reads from the channel, another
 * one writes the keys pressed by the user. No task is created by the library: the messages of the server are processed by
 * the calls to Channel::read(), Channel::write(), Session::process(), etc.
 *
 * The task calling connect() and the authentication methods executes the public key cryptography: give it a stack of
 * 8 KB at least.
 *
 * Example (executes a command):
 *
 *     fabssh::NVSKnownHosts knownHosts;
 *     fabssh::Session       session;
 *
 *     session.setKnownHosts(&knownHosts);
 *     session.onHostKey([](fabssh::HostKey const & key, fabssh::HostKeyStatus status) {
 *       printf("%s key is %s\n", key.typeName(), key.fingerprint().c_str());
 *       return status == fabssh::HostKeyStatus::Unknown;      // trust on first use
 *     });
 *
 *     if (session.connect("192.168.1.10") && session.authPassword("user", "password")) {
 *       fabssh::Channel channel(session);
 *       if (channel.open() && channel.exec("uname -a")) {
 *         char buf[128];
 *         int len;
 *         while ((len = channel.read(buf, sizeof(buf), -1)) > 0)
 *           fwrite(buf, 1, len, stdout);
 *         printf("exit status %d\n", channel.exitStatus());
 *       }
 *     } else
 *       printf("%s\n", session.errorMessage().c_str());
 */
class Session {

public:

  /**
   * @brief Decides whether to trust a host key which is unknown or changed. Returns true to accept (and save) it.
   */
  using HostKeyCallback = std::function<bool(HostKey const & key, HostKeyStatus status)>;

  /** @brief Receives the text that some servers send before the authentication */
  using BannerCallback = std::function<void(std::string const & text)>;

  /** @brief Answers to a question of the server. Returns false to cancel the authentication. */
  using PromptCallback = std::function<bool(AuthPrompt const & prompt, std::string & answer)>;


  Session();
  ~Session();

  Session(Session const &) = delete;
  Session & operator=(Session const &) = delete;


  /**
   * @brief Sets the storage of the known host keys
   *
   * A host with a saved key is accepted when the key is the same. In the other cases the callback set by onHostKey() decides.
   *
   * @param knownHosts Storage (must exist as long as the session), or nullptr
   */
  void setKnownHosts(KnownHosts * knownHosts) { m_knownHosts = knownHosts; }

  /**
   * @brief Sets the function which decides about unknown and changed host keys
   *
   * Without this function only the hosts already in the known hosts are accepted. Without known hosts too, every connection fails.
   */
  void onHostKey(HostKeyCallback const & callback) { m_hostKeyCallback = callback; }

  /** @brief Sets the function which receives the banner */
  void onBanner(BannerCallback const & callback) { m_bannerCallback = callback; }

  /** @brief Sets the maximum time to wait for an answer from the server (default 15 seconds) */
  void setTimeout(int timeoutMS);

  /**
   * @brief Checks the connection when nothing is received for the specified time
   *
   * The connection is closed after three checks without an answer. The checks are done while the application calls
   * Channel::read() or process().
   *
   * @param seconds Interval, 0 = disabled (default)
   */
  void setKeepAlive(int seconds) { m_keepAliveMS = seconds * 1000; }

  /** @brief Sets the amount of data after which the keys are renewed (default 1 GB) */
  void setRekeyLimit(uint64_t bytes);


  /**
   * @brief Connects to the server, and checks its host key
   *
   * @param host Host name or IP address
   * @param port TCP port
   * @param timeoutMS Connection timeout in milliseconds
   *
   * @return True on success: the next step is the authentication
   */
  bool connect(char const * host, int port = 22, int timeoutMS = 10000);

  /** @brief Closes the connection and all its channels */
  void disconnect();

  /** @brief Determines whether the connection is open */
  bool connected();


  /**
   * @brief Asks which authentication methods are allowed
   *
   * @return Combination of AuthMethods values, 0 on error. AuthNone means that the user is already authenticated.
   */
  int authMethods(char const * user);

  /**
   * @brief Authenticates with a password
   *
   * When the server allows only keyboard-interactive, the password is the answer to its question.
   */
  bool authPassword(char const * user, char const * password);

  /** @brief Authenticates with a private key */
  bool authPublicKey(char const * user, PrivateKey const & key);

  /** @brief Authenticates answering to the questions of the server (for example passwords and one time codes) */
  bool authKeyboardInteractive(char const * user, PromptCallback const & callback);

  /** @brief Determines whether the user is authenticated */
  bool authenticated() const { return m_authenticated; }

  /** @brief True when the last method was accepted, but the server wants another one too */
  bool partialSuccess() const { return m_partialSuccess; }


  /**
   * @brief Processes the messages received
   *
   * Necessary only when no channel is being read for a long time.
   *
   * @param timeoutMS Maximum time to wait for a message
   *
   * @return False when the connection is closed
   */
  bool process(int timeoutMS = 0);


  /** @brief Reason of the last failure */
  Error error();

  /** @brief Description of the last failure, in English */
  std::string errorMessage();

  /** @brief Host key of the server */
  HostKey hostKey();

  /** @brief Version string of the server, for example "SSH-2.0-OpenSSH_9.6" */
  std::string serverVersion();

  /** @brief Algorithms in use (key exchange, host key, cipher, MAC) */
  std::string algorithms();

  /** @brief Number of key exchanges done since the connection */
  uint32_t keyExchanges();

private:

  friend class Channel;

  enum class AuthReply { None, Success, Failure, Request };

  using Lock = std::unique_lock<std::recursive_mutex>;

  bool checkHostKey(HostKey const & key);
  void handlePacket(Slice payload);
  void setError(Error error, std::string const & message);

  int pump(int maxPackets);                       // -1 = disconnected, otherwise number of packets processed
  bool waitFor(std::function<bool()> const & done, int timeoutMS);
  void checkKeepAlive();

  bool authBegin(char const * user);
  AuthReply authSend(Buffer const & msg);
  bool authResult(AuthReply reply);

  Channel * findChannel(uint32_t id);
  bool sendChannelMessage(uint8_t type, uint32_t remoteID);

  std::recursive_mutex       m_mutex;
  std::unique_ptr<Transport> m_transport;

  std::string            m_host;
  int                    m_port;
  KnownHosts *           m_knownHosts;
  HostKeyCallback        m_hostKeyCallback;
  BannerCallback         m_bannerCallback;

  Error                  m_error;
  std::string            m_errorMessage;

  bool                   m_serviceAccepted;
  bool                   m_authenticated;
  bool                   m_partialSuccess;
  AuthReply              m_authReply;
  std::string            m_authUser;
  std::string            m_authMethods;
  std::unique_ptr<Buffer> m_authRequest;          // content of the last message 60

  int                    m_keepAliveMS;
  int                    m_keepAlivePending;
  int64_t                m_keepAliveTime;

  std::vector<Channel *> m_channels;
  uint32_t               m_nextChannelID;
};


///////////////////////////////////////////////////////////////////////////////////
// Channel


/**
 * @brief Channel of a session: a remote shell, a command, or a TCP connection made by the server
 *
 * A session can have several channels open. A channel can be opened again after having been closed. Must be destroyed before
 * its session.
 *
 * Example (interactive shell):
 *
 *     fabssh::Channel channel(session);
 *     if (channel.open() && channel.requestPTY("xterm-256color", 80, 25) && channel.shell()) {
 *       while (channel.isOpen()) {
 *         char buf[256];
 *         int len = channel.read(buf, sizeof(buf), 20);
 *         if (len > 0)
 *           Terminal.write(buf, len);
 *         while (Terminal.available()) {
 *           uint8_t c = Terminal.read();
 *           channel.write(&c, 1);
 *         }
 *       }
 *     }
 */
class Channel {

public:

  /**
   * @param session Session of the channel
   * @param bufferSize Size of the receive buffer. A larger buffer is faster on connections with a high latency.
   */
  Channel(Session & session, size_t bufferSize = 8192);
  ~Channel();

  Channel(Channel const &) = delete;
  Channel & operator=(Channel const &) = delete;


  /** @brief Opens a channel for a shell, a command or a subsystem */
  bool open();

  /** @brief Opens a TCP connection from the server to the specified host (like ssh -W) */
  bool openTCP(char const * host, int port);

  /**
   * @brief Allocates a pseudo terminal, before shell() or exec()
   *
   * @param term Terminal type (TERM environment variable), for example "xterm-256color" or "vt100"
   * @param columns Terminal width
   * @param rows Terminal height
   */
  bool requestPTY(char const * term, int columns, int rows);

  /** @brief Sets an environment variable, before shell() or exec(). Usually the servers accept only a few names. */
  bool setEnv(char const * name, char const * value);

  /** @brief Starts the shell of the user */
  bool shell();

  /** @brief Executes a command */
  bool exec(char const * command);

  /** @brief Starts a subsystem, for example "sftp" */
  bool subsystem(char const * name);

  /** @brief Tells the server that the size of the terminal has changed */
  bool resizePTY(int columns, int rows);

  /** @brief Sends a signal to the remote process. The name has no "SIG", for example "INT" */
  bool sendSignal(char const * name);


  /**
   * @brief Reads the data received
   *
   * @param buffer Destination
   * @param size Maximum number of bytes
   * @param timeoutMS Maximum time to wait for the first byte (0 = don't wait, -1 = no limit)
   *
   * @return Number of bytes, 0 = no data within the timeout, -1 = end of the data (or connection lost)
   */
  int read(void * buffer, size_t size, int timeoutMS = 0);

  /**
   * @brief Reads the standard error of the command. Only after setSeparateStderr(true).
   *
   * Parameters and return value are the same of read().
   */
  int readStderr(void * buffer, size_t size, int timeoutMS = 0);

  /**
   * @brief Separates standard error from standard output, before open()
   *
   * By default read() returns both of them. When separated, both must be read, otherwise the remote process may stop.
   */
  void setSeparateStderr(bool value) { m_separateStderr = value; }

  /** @brief Number of bytes ready to be read, without waiting */
  size_t available();

  /**
   * @brief Sends data
   *
   * Waits while the server isn't able to receive more data.
   *
   * @param timeoutMS Maximum time without progress (-1 = timeout of the session)
   *
   * @return Number of bytes sent, less than size on timeout or when the channel is closed
   */
  size_t write(void const * data, size_t size, int timeoutMS = -1);

  /** @brief Sends a zero terminated string */
  size_t write(char const * str) { return write(str, strlen(str)); }

  /** @brief Tells the server that no more data will be sent (end of the standard input) */
  bool sendEOF();


  /** @brief True while the server can send data, or some data is still to be read */
  bool isOpen();

  /** @brief True when the server has sent all the data, and it has been read */
  bool eof() { return !isOpen(); }

  /** @brief Closes the channel */
  void close();

  /**
   * @brief Exit status of the remote command
   *
   * Waits for it (at most the timeout of the session) when all the data has been received.
   *
   * @return Exit status, -1 when the server didn't send it (for example when a signal terminated the process)
   */
  int exitStatus();

  /** @brief Name of the signal which terminated the command ("TERM", "KILL"...), or empty string */
  std::string exitSignal();

private:

  friend class Session;

  enum class State { Closed, Opening, Open };

  // circular buffer
  struct Ring {
    uint8_t * data  = nullptr;
    size_t    size  = 0;
    size_t    start = 0;
    size_t    count = 0;
    bool alloc(size_t bytes);
    void release();
    void push(uint8_t const * src, size_t len);
    size_t pop(uint8_t * dst, size_t len);
  };

  bool openChannel(char const * type, char const * host, int port);
  bool request(Buffer & msg);
  bool beginRequest(Buffer & msg, char const * type, bool wantReply);
  void handleMessage(uint8_t type, Slice content);
  void receiveData(Slice data, Ring & ring);
  int readRing(Ring & ring, void * buffer, size_t size, int timeoutMS);
  void updateWindow(size_t consumed);
  void sendClose();
  void detach();                                  // the connection doesn't exist any more

  Session & m_session;
  State     m_state;
  uint32_t  m_localID;
  uint32_t  m_remoteID;
  size_t    m_bufferSize;
  Ring      m_stdout;
  Ring      m_stderr;
  bool      m_separateStderr;
  bool      m_registered;
  uint32_t  m_localWindow;                        // bytes that the server can still send
  uint32_t  m_consumed;                           // bytes read by the application, not yet given back to the server
  uint32_t  m_remoteWindow;                       // bytes that we can still send
  uint32_t  m_remoteMaxPacket;
  int       m_reply;                              // answer to the last request: -1 = waiting, 0 = failure, 1 = success
  bool      m_remoteEOF;
  bool      m_remoteClosed;
  bool      m_localEOF;
  bool      m_closeSent;
  int       m_exitStatus;
  std::string m_exitSignal;
  std::string m_failure;                          // reason of the refused channel
};


} // end of namespace
