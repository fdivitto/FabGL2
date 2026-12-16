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


/**
 * @file
 *
 * @brief This file contains fabgl::MQTTClient, a minimal MQTT 3.1.1 client.
 */


#include <stdint.h>
#include <stddef.h>

#include "netutils.h"


namespace fabgl {


/**
 * @brief A minimal MQTT 3.1.1 client (plain TCP, no TLS) polled by the application
 *
 * It connects to a broker, publishes messages with QoS 0 or 1, subscribes to topics (wildcards + and # allowed) and
 * receives the messages of the subscribed topics. There is no task: messages are read when the application calls
 * receive() or service(); the ones that arrive while publish() or subscribe() wait for the answer of the broker are
 * queued (at most MaxQueuedMessages, the oldest is dropped). service() also keeps the connection alive (PINGREQ).
 * Incoming QoS 2 messages are acknowledged and delivered once per PUBLISH (a duplicate sent again by the broker is
 * delivered again).
 *
 * The network must be connected (see fabgl::WiFiManager). Not included by fabgl.h: include "network/mqttclient.h".
 *
 * Example:
 *
 *     fabgl::MQTTClient mqtt;
 *     if (mqtt.connect("test.mosquitto.org")) {
 *       mqtt.subscribe("fabgl/demo/#");
 *       mqtt.publish("fabgl/demo/hello", "Hello from FabGL", 16);
 *       while (true) {
 *         if (mqtt.receive(100))
 *           printf("%s = %s\n", mqtt.topic(), mqtt.payload());
 *       }
 *     }
 *
 * @ingroup network
 */
class MQTTClient {

public:

  /** @brief Messages kept while waiting for an acknowledge or until receive() is called */
  static constexpr int MaxQueuedMessages = 16;

  MQTTClient();
  ~MQTTClient();

  /**
   * @brief Sets the last will: the broker publishes it when the connection drops without disconnect()
   *
   * Call it before connect(). nullptr topic removes it.
   *
   * @param topic Topic of the message
   * @param message Text of the message
   * @param qos QoS (0..2)
   * @param retain True to make it a retained message
   */
  void setWill(char const * topic, char const * message, int qos = 0, bool retain = false);

  /**
   * @brief Connects to a broker
   *
   * @param host Host name or IP address of the broker
   * @param port TCP port (1883 = plain MQTT)
   * @param clientID Client identifier (nullptr or "" = a random "fabgl-xxxxxxxx" name)
   * @param user User name (nullptr = none)
   * @param password Password (nullptr = none)
   * @param keepAliveS Keep alive interval in seconds (service() sends a PINGREQ when nothing was sent for 3/4 of it)
   *
   * @return True when the broker accepted the connection (else see lastError())
   */
  bool connect(char const * host, int port = 1883, char const * clientID = nullptr, char const * user = nullptr, char const * password = nullptr, int keepAliveS = 60);

  /** @brief Sends DISCONNECT and closes the connection (the last will is not published) */
  void disconnect();

  /** @brief True while connected to the broker */
  bool connected();

  /**
   * @brief Publishes a message
   *
   * With QoS 1 waits for the PUBACK of the broker (setTimeout()). QoS 2 is not supported for outgoing messages.
   *
   * @param topic Topic (no wildcards)
   * @param payload Message data
   * @param length Message length in bytes
   * @param qos QoS (0 or 1)
   * @param retain True to make it a retained message (the broker gives it to the future subscribers)
   *
   * @return True on success
   */
  bool publish(char const * topic, void const * payload, int length, int qos = 0, bool retain = false);

  /**
   * @brief Subscribes to a topic filter and waits for the SUBACK
   *
   * @param topicFilter Topic, may contain the wildcards + (one level) and # (all the levels below)
   * @param qos Maximum QoS of the messages received (0..2)
   *
   * @return True when the broker accepted the subscription
   */
  bool subscribe(char const * topicFilter, int qos = 0);

  /**
   * @brief Unsubscribes a topic filter and waits for the UNSUBACK
   *
   * @param topicFilter Topic filter given to subscribe()
   *
   * @return True on success
   */
  bool unsubscribe(char const * topicFilter);

  /**
   * @brief Waits for a message of the subscribed topics
   *
   * The message becomes the current one (topic(), payload()...) until the next call. Also keeps the connection
   * alive like service().
   *
   * @param timeOutMS Maximum wait in milliseconds (0 = just check)
   *
   * @return True when a message is available
   */
  bool receive(int timeOutMS = 0);

  /** @brief Reads the incoming packets (queued messages) and sends a PINGREQ when needed. Call it often */
  void service();

  /** @brief Number of messages received and not yet taken with receive() */
  int queuedMessages()                  { return m_queueCount; }

  /** @brief Topic of the current message ("" when none) */
  char const * topic()                  { return m_current ? m_current->topic : ""; }

  /** @brief Data of the current message, followed by a zero ("" when none) */
  char const * payload()                { return m_current ? m_current->payload : ""; }

  /** @brief Length of the current message in bytes */
  int payloadLength()                   { return m_current ? m_current->length : 0; }

  /** @brief True when the current message is a retained one (sent by the broker at the subscription) */
  bool retained()                       { return m_current && m_current->retained; }

  /** @brief QoS of the current message */
  int qos()                             { return m_current ? m_current->qos : 0; }

  /** @brief Reason of the last failure */
  char const * lastError()              { return m_lastError; }

  /** @brief Time to wait for the answers of the broker, in milliseconds (default 5000) */
  void setTimeout(int value)            { m_timeOut = value; }

  /** @brief Bigger incoming messages are discarded (default 16384 bytes) */
  void setMaxPayloadSize(int value)     { m_maxPayloadSize = value; }

private:

  struct Message {
    Message * next;
    char *    topic;
    char *    payload;
    int       length;
    uint8_t   qos;
    bool      retained;
  };

  void setError(char const * format, ...);
  void close(char const * error);
  bool sendPacket(uint8_t type, uint8_t const * body, int length);
  bool readBytes(uint8_t * buffer, int length, int64_t deadline);
  bool readPacket(int timeOutMS);
  void handlePacket(uint8_t header, uint8_t * body, int length);
  bool waitAck(uint8_t type, uint16_t packetID);
  void enqueue(Message * message);
  void freeMessage(Message * message);
  uint16_t nextPacketID();

  TCPClient m_client;
  bool      m_connected;
  int       m_keepAlive;      // seconds
  int64_t   m_lastSend;       // esp_timer time
  int64_t   m_pingSent;       // 0 = no PINGREQ waiting for the answer
  uint16_t  m_packetID;
  int       m_timeOut;
  int       m_maxPayloadSize;

  // last received acknowledge (PUBACK, SUBACK, UNSUBACK)
  uint8_t   m_ackType;
  uint16_t  m_ackID;
  uint8_t   m_ackCode;

  char *    m_willTopic;
  char *    m_willMessage;
  uint8_t   m_willQoS;
  bool      m_willRetain;

  Message * m_queueHead;
  Message * m_queueTail;
  int       m_queueCount;
  Message * m_current;

  char      m_lastError[64];
};


} // end of namespace
