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


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

#include "mqttclient.h"


namespace fabgl {


// MQTT 3.1.1 control packet types (first byte, flags included)
enum : uint8_t {
  PKT_CONNECT     = 0x10,
  PKT_CONNACK     = 0x20,
  PKT_PUBLISH     = 0x30,
  PKT_PUBACK      = 0x40,
  PKT_PUBREC      = 0x50,
  PKT_PUBREL      = 0x62,
  PKT_PUBCOMP     = 0x70,
  PKT_SUBSCRIBE   = 0x82,
  PKT_SUBACK      = 0x90,
  PKT_UNSUBSCRIBE = 0xA2,
  PKT_UNSUBACK    = 0xB0,
  PKT_PINGREQ     = 0xC0,
  PKT_PINGRESP    = 0xD0,
  PKT_DISCONNECT  = 0xE0,
};


// growing buffer to build a packet body
struct MQTTBuffer {
  uint8_t * data = nullptr;
  int       length = 0;
  int       capacity = 0;
  bool      failed = false;

  ~MQTTBuffer() { free(data); }

  void reserve(int extra) {
    if (length + extra > capacity && !failed) {
      int newCapacity = (length + extra) * 2;
      auto p = (uint8_t *) realloc(data, newCapacity);
      if (p) {
        data     = p;
        capacity = newCapacity;
      } else
        failed = true;
    }
  }
  void put8(uint8_t v)                        { reserve(1); if (!failed) data[length++] = v; }
  void put16(uint16_t v)                      { put8(v >> 8); put8(v & 0xff); }
  void putBytes(void const * p, int len)      { reserve(len); if (!failed && len) { memcpy(data + length, p, len); length += len; } }
  void putString(char const * s)              { int len = (int) strlen(s); put16(len); putBytes(s, len); }
};


static char * dupString(char const * s, int length)
{
  auto r = (char *) malloc(length + 1);
  if (r) {
    memcpy(r, s, length);
    r[length] = 0;
  }
  return r;
}


MQTTClient::MQTTClient()
  : m_connected(false),
    m_keepAlive(60),
    m_lastSend(0),
    m_pingSent(0),
    m_packetID(0),
    m_timeOut(5000),
    m_maxPayloadSize(16384),
    m_ackType(0),
    m_ackID(0),
    m_ackCode(0),
    m_willTopic(nullptr),
    m_willMessage(nullptr),
    m_willQoS(0),
    m_willRetain(false),
    m_queueHead(nullptr),
    m_queueTail(nullptr),
    m_queueCount(0),
    m_current(nullptr)
{
  m_lastError[0] = 0;
}


MQTTClient::~MQTTClient()
{
  disconnect();
  setWill(nullptr, nullptr);
  while (m_queueHead) {
    auto m = m_queueHead;
    m_queueHead = m->next;
    freeMessage(m);
  }
  freeMessage(m_current);
}


void MQTTClient::setError(char const * format, ...)
{
  va_list ap;
  va_start(ap, format);
  vsnprintf(m_lastError, sizeof(m_lastError), format, ap);
  va_end(ap);
}


void MQTTClient::setWill(char const * topic, char const * message, int qos, bool retain)
{
  free(m_willTopic);
  free(m_willMessage);
  m_willTopic   = topic && topic[0] ? strdup(topic) : nullptr;
  m_willMessage = m_willTopic ? strdup(message ? message : "") : nullptr;
  m_willQoS     = qos < 0 ? 0 : (qos > 2 ? 2 : qos);
  m_willRetain  = retain;
}


uint16_t MQTTClient::nextPacketID()
{
  if (++m_packetID == 0)
    m_packetID = 1;
  return m_packetID;
}


void MQTTClient::close(char const * error)
{
  m_client.stop();
  m_connected = false;
  m_pingSent  = 0;
  if (error)
    setError("%s", error);
}


bool MQTTClient::connected()
{
  return m_connected;
}


bool MQTTClient::sendPacket(uint8_t type, uint8_t const * body, int length)
{
  uint8_t header[5];
  int headerLength = 0;
  header[headerLength++] = type;
  int remaining = length;
  do {
    uint8_t b = remaining & 0x7f;
    remaining >>= 7;
    header[headerLength++] = b | (remaining ? 0x80 : 0);
  } while (remaining);
  if (m_client.write(header, headerLength) != (size_t) headerLength || (length && m_client.write(body, length) != (size_t) length)) {
    close("Connection lost");
    return false;
  }
  m_lastSend = esp_timer_get_time();
  return true;
}


// reads exactly length bytes before deadline (esp_timer time)
bool MQTTClient::readBytes(uint8_t * buffer, int length, int64_t deadline)
{
  while (length > 0) {
    int r = m_client.read(buffer, length);
    if (r > 0) {
      buffer += r;
      length -= r;
    } else if (!m_client.connected()) {
      close("Connection closed by the broker");
      return false;
    } else if (esp_timer_get_time() > deadline) {
      close("Incomplete packet from the broker");
      return false;
    } else
      vTaskDelay(1);
  }
  return true;
}


// waits up to timeOutMS for a packet and handles it; false when no packet arrived
bool MQTTClient::readPacket(int timeOutMS)
{
  if (!m_connected)
    return false;
  int64_t deadline = esp_timer_get_time() + (int64_t) timeOutMS * 1000;
  while (m_client.available() == 0) {
    if (!m_client.connected()) {
      close("Connection closed by the broker");
      return false;
    }
    if (esp_timer_get_time() >= deadline)
      return false;
    vTaskDelay(1);
  }
  // fixed header: type + remaining length (1..4 bytes)
  int64_t packetDeadline = esp_timer_get_time() + (int64_t) m_timeOut * 1000;
  uint8_t header;
  if (!readBytes(&header, 1, packetDeadline))
    return false;
  int length = 0;
  for (int shift = 0; ; shift += 7) {
    uint8_t b;
    if (shift > 21) {
      close("Invalid packet from the broker");
      return false;
    }
    if (!readBytes(&b, 1, packetDeadline))
      return false;
    length |= (b & 0x7f) << shift;
    if ((b & 0x80) == 0)
      break;
  }
  // a message too big is read and dropped
  if (length > m_maxPayloadSize + 512) {
    uint8_t chunk[128];
    while (length > 0) {
      int n = length < (int) sizeof(chunk) ? length : (int) sizeof(chunk);
      if (!readBytes(chunk, n, packetDeadline))
        return false;
      length -= n;
    }
    return true;
  }
  auto body = (uint8_t *) malloc(length + 1);
  if (!body) {
    close("Out of memory");
    return false;
  }
  bool ok = readBytes(body, length, packetDeadline);
  if (ok)
    handlePacket(header, body, length);
  free(body);
  return ok;
}


void MQTTClient::handlePacket(uint8_t header, uint8_t * body, int length)
{
  int type = header & 0xf0;
  uint16_t id = length >= 2 ? (body[0] << 8) | body[1] : 0;
  switch (type) {

    case PKT_PUBLISH:
    {
      int qos = (header >> 1) & 3;
      if (length < 2)
        break;
      int topicLength = (body[0] << 8) | body[1];
      int pos = 2 + topicLength;
      if (pos + (qos ? 2 : 0) > length)
        break;
      uint16_t packetID = 0;
      if (qos) {
        packetID = (body[pos] << 8) | body[pos + 1];
        pos += 2;
      }
      if (qos == 1) {
        uint8_t ack[2] = { (uint8_t) (packetID >> 8), (uint8_t) packetID };
        sendPacket(PKT_PUBACK, ack, 2);
      } else if (qos == 2) {
        uint8_t ack[2] = { (uint8_t) (packetID >> 8), (uint8_t) packetID };
        sendPacket(PKT_PUBREC, ack, 2);
      }
      int payloadLength = length - pos;
      if (payloadLength > m_maxPayloadSize)
        break;
      auto m = (Message *) malloc(sizeof(Message));
      if (!m)
        break;
      m->next     = nullptr;
      m->topic    = dupString((char const *) body + 2, topicLength);
      m->payload  = dupString((char const *) body + pos, payloadLength);
      m->length   = payloadLength;
      m->qos      = qos;
      m->retained = header & 1;
      if (m->topic && m->payload)
        enqueue(m);
      else
        freeMessage(m);
      break;
    }

    case PKT_PUBREL & 0xf0:
    {
      uint8_t ack[2] = { (uint8_t) (id >> 8), (uint8_t) id };
      sendPacket(PKT_PUBCOMP, ack, 2);
      break;
    }

    case PKT_CONNACK:
      m_ackType = PKT_CONNACK;
      m_ackID   = 0;
      m_ackCode = length >= 2 ? body[1] : 0xff;
      break;

    case PKT_PUBACK:
    case PKT_UNSUBACK:
      m_ackType = type;
      m_ackID   = id;
      m_ackCode = 0;
      break;

    case PKT_SUBACK:
      m_ackType = type;
      m_ackID   = id;
      m_ackCode = length >= 3 ? body[2] : 0x80;
      break;

    case PKT_PINGRESP:
      m_pingSent = 0;
      break;

    default:
      break;
  }
}


bool MQTTClient::waitAck(uint8_t type, uint16_t packetID)
{
  int64_t deadline = esp_timer_get_time() + (int64_t) m_timeOut * 1000;
  while (m_connected) {
    if (m_ackType == type && m_ackID == packetID) {
      m_ackType = 0;
      return true;
    }
    int left = (int) ((deadline - esp_timer_get_time()) / 1000);
    if (left <= 0) {
      setError("No answer from the broker");
      return false;
    }
    readPacket(left);
  }
  return false;
}


void MQTTClient::enqueue(Message * message)
{
  if (m_queueCount >= MaxQueuedMessages) {
    // drops the oldest message
    auto m = m_queueHead;
    m_queueHead = m->next;
    if (!m_queueHead)
      m_queueTail = nullptr;
    --m_queueCount;
    freeMessage(m);
  }
  if (m_queueTail)
    m_queueTail->next = message;
  else
    m_queueHead = message;
  m_queueTail = message;
  ++m_queueCount;
}


void MQTTClient::freeMessage(Message * message)
{
  if (message) {
    free(message->topic);
    free(message->payload);
    free(message);
  }
}


bool MQTTClient::connect(char const * host, int port, char const * clientID, char const * user, char const * password, int keepAliveS)
{
  disconnect();
  m_lastError[0] = 0;
  m_keepAlive = keepAliveS < 0 ? 0 : (keepAliveS > 65535 ? 65535 : keepAliveS);

  if (!m_client.connect(host, port, m_timeOut)) {
    setError("Can't connect to %s:%d", host, port);
    return false;
  }
  m_connected = true;

  char randomID[24];
  if (!clientID || !clientID[0]) {
    snprintf(randomID, sizeof(randomID), "fabgl-%08x", (unsigned) (esp_timer_get_time() ^ ((uintptr_t) this << 8)));
    clientID = randomID;
  }

  uint8_t flags = 0x02;   // clean session
  if (m_willTopic)
    flags |= 0x04 | (m_willQoS << 3) | (m_willRetain ? 0x20 : 0);
  if (user && user[0]) {
    flags |= 0x80;
    if (password)
      flags |= 0x40;
  }

  MQTTBuffer b;
  b.putString("MQTT");
  b.put8(4);              // protocol level 3.1.1
  b.put8(flags);
  b.put16(m_keepAlive);
  b.putString(clientID);
  if (m_willTopic) {
    b.putString(m_willTopic);
    b.putString(m_willMessage);
  }
  if (flags & 0x80) {
    b.putString(user);
    if (flags & 0x40)
      b.putString(password);
  }
  if (b.failed) {
    close("Out of memory");
    return false;
  }
  m_ackType = 0;
  if (!sendPacket(PKT_CONNECT, b.data, b.length) || !waitAck(PKT_CONNACK, 0)) {
    char error[sizeof(m_lastError)];
    strcpy(error, m_lastError[0] ? m_lastError : "No answer from the broker");
    close(error);
    return false;
  }
  if (m_ackCode != 0) {
    static char const * reasons[] = { "", "Protocol version refused", "Client identifier refused", "Broker unavailable",
                                      "Bad user name or password", "Not authorized" };
    close(m_ackCode < 6 ? reasons[m_ackCode] : "Connection refused");
    return false;
  }
  // old messages
  while (m_queueHead) {
    auto m = m_queueHead;
    m_queueHead = m->next;
    freeMessage(m);
  }
  m_queueTail  = nullptr;
  m_queueCount = 0;
  return true;
}


void MQTTClient::disconnect()
{
  if (m_connected) {
    sendPacket(PKT_DISCONNECT, nullptr, 0);
    close(nullptr);
  }
}


bool MQTTClient::publish(char const * topic, void const * payload, int length, int qos, bool retain)
{
  if (!m_connected) {
    setError("Not connected");
    return false;
  }
  if (qos < 0 || qos > 1) {
    setError("Only QoS 0 and 1 can be published");
    return false;
  }
  MQTTBuffer b;
  b.putString(topic);
  uint16_t id = 0;
  if (qos) {
    id = nextPacketID();
    b.put16(id);
  }
  b.putBytes(payload, length);
  if (b.failed) {
    setError("Out of memory");
    return false;
  }
  m_ackType = 0;
  if (!sendPacket(PKT_PUBLISH | (qos << 1) | (retain ? 1 : 0), b.data, b.length))
    return false;
  return qos == 0 || waitAck(PKT_PUBACK, id);
}


bool MQTTClient::subscribe(char const * topicFilter, int qos)
{
  if (!m_connected) {
    setError("Not connected");
    return false;
  }
  MQTTBuffer b;
  uint16_t id = nextPacketID();
  b.put16(id);
  b.putString(topicFilter);
  b.put8(qos < 0 ? 0 : (qos > 2 ? 2 : qos));
  m_ackType = 0;
  if (b.failed || !sendPacket(PKT_SUBSCRIBE, b.data, b.length) || !waitAck(PKT_SUBACK, id))
    return false;
  if (m_ackCode & 0x80) {
    setError("Subscription refused");
    return false;
  }
  return true;
}


bool MQTTClient::unsubscribe(char const * topicFilter)
{
  if (!m_connected) {
    setError("Not connected");
    return false;
  }
  MQTTBuffer b;
  uint16_t id = nextPacketID();
  b.put16(id);
  b.putString(topicFilter);
  m_ackType = 0;
  return !b.failed && sendPacket(PKT_UNSUBSCRIBE, b.data, b.length) && waitAck(PKT_UNSUBACK, id);
}


void MQTTClient::service()
{
  if (!m_connected)
    return;
  while (readPacket(0))
    ;
  if (!m_connected)
    return;
  int64_t now = esp_timer_get_time();
  if (m_pingSent) {
    if (now - m_pingSent > (int64_t) m_timeOut * 1000)
      close("The broker doesn't answer");
  } else if (m_keepAlive > 0 && now - m_lastSend >= (int64_t) m_keepAlive * 750000) {
    if (sendPacket(PKT_PINGREQ, nullptr, 0))
      m_pingSent = esp_timer_get_time();
  }
}


bool MQTTClient::receive(int timeOutMS)
{
  freeMessage(m_current);
  m_current = nullptr;
  int64_t deadline = esp_timer_get_time() + (int64_t) (timeOutMS < 0 ? 0 : timeOutMS) * 1000;
  while (true) {
    service();
    if (m_queueHead || !m_connected || esp_timer_get_time() >= deadline)
      break;
    vTaskDelay(1);
  }
  if (!m_queueHead)
    return false;
  m_current   = m_queueHead;
  m_queueHead = m_current->next;
  if (!m_queueHead)
    m_queueTail = nullptr;
  --m_queueCount;
  m_current->next = nullptr;
  return true;
}


} // end of namespace
