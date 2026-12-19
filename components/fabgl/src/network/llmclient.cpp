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


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include "llmclient.h"


namespace fabgl {


static constexpr int MaxInputSize = 256 * 1024;   // longest line (or whole answer when not streaming)



////////////////////////////////////////////////////////////////////////////////////////////////////
// JSON reader: finds values inside a zero terminated JSON text, without building a tree


static char const * jsonSpaces(char const * p)
{
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
    ++p;
  return p;
}


// p = opening quote. Returns the position after the closing one
static char const * jsonSkipString(char const * p)
{
  ++p;
  while (*p && *p != '"') {
    if (*p == '\\' && p[1])
      ++p;
    ++p;
  }
  return *p ? p + 1 : p;
}


// returns the position after the value at p
static char const * jsonSkipValue(char const * p)
{
  p = jsonSpaces(p);
  if (*p == '"')
    return jsonSkipString(p);
  if (*p == '{' || *p == '[') {
    int depth = 0;
    while (*p) {
      if (*p == '"') {
        p = jsonSkipString(p);
        continue;
      }
      if (*p == '{' || *p == '[')
        ++depth;
      else if (*p == '}' || *p == ']') {
        if (--depth == 0)
          return p + 1;
      }
      ++p;
    }
    return p;
  }
  while (*p && !strchr(",}] \t\r\n", *p))
    ++p;
  return p;
}


// value of a member of the object at p, nullptr if missing (or when p is not an object)
static char const * jsonMember(char const * p, char const * name)
{
  if (!p)
    return nullptr;
  p = jsonSpaces(p);
  if (*p != '{')
    return nullptr;
  int len = (int) strlen(name);
  p = jsonSpaces(p + 1);
  while (*p == '"') {
    char const * key = p + 1;
    p = jsonSkipString(p);
    bool found = (p - 1 - key == len && memcmp(key, name, len) == 0);
    p = jsonSpaces(p);
    if (*p != ':')
      return nullptr;
    p = jsonSpaces(p + 1);
    if (found)
      return p;
    p = jsonSpaces(jsonSkipValue(p));
    if (*p != ',')
      return nullptr;
    p = jsonSpaces(p + 1);
  }
  return nullptr;
}


// first item of the array at p, nullptr if empty (or when p is not an array)
static char const * jsonFirst(char const * p)
{
  if (!p)
    return nullptr;
  p = jsonSpaces(p);
  if (*p != '[')
    return nullptr;
  p = jsonSpaces(p + 1);
  return *p && *p != ']' ? p : nullptr;
}


// item after the one at p, nullptr at the end of the array
static char const * jsonNext(char const * p)
{
  p = jsonSpaces(jsonSkipValue(p));
  if (*p != ',')
    return nullptr;
  return jsonSpaces(p + 1);
}


static int jsonHex4(char const * p)
{
  int v = 0;
  for (int i = 0; i < 4; ++i) {
    char c = p[i];
    int d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1));
    if (d < 0)
      return -1;
    v = v * 16 + d;
  }
  return v;
}


// Decodes the string at p (nullptr or another type = empty string) calling out(text, length) for every piece, UTF-8
template <typename OUT>
static void jsonString(char const * p, OUT out)
{
  if (!p || *p != '"')
    return;
  ++p;
  while (*p && *p != '"') {
    char const * start = p;
    while (*p && *p != '"' && *p != '\\')
      ++p;
    if (p > start)
      out(start, (int) (p - start));
    if (*p != '\\' || !p[1])
      continue;
    char c = p[1];
    p += 2;
    switch (c) {
      case 'n': out("\n", 1); break;
      case 't': out("\t", 1); break;
      case 'r': out("\r", 1); break;
      case 'b':
      case 'f': break;
      case 'u':
      {
        int code = jsonHex4(p);
        if (code < 0)
          break;
        p += 4;
        if (code >= 0xD800 && code < 0xDC00 && p[0] == '\\' && p[1] == 'u') {
          int low = jsonHex4(p + 2);
          if (low >= 0xDC00 && low < 0xE000) {
            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
            p += 6;
          }
        }
        if (code == 0 || (code >= 0xD800 && code < 0xE000))
          break;
        char u[4];
        int n;
        if (code < 0x80) {
          u[0] = code;
          n = 1;
        } else if (code < 0x800) {
          u[0] = 0xC0 | (code >> 6);
          u[1] = 0x80 | (code & 0x3F);
          n = 2;
        } else if (code < 0x10000) {
          u[0] = 0xE0 | (code >> 12);
          u[1] = 0x80 | ((code >> 6) & 0x3F);
          u[2] = 0x80 | (code & 0x3F);
          n = 3;
        } else {
          u[0] = 0xF0 | (code >> 18);
          u[1] = 0x80 | ((code >> 12) & 0x3F);
          u[2] = 0x80 | ((code >> 6) & 0x3F);
          u[3] = 0x80 | (code & 0x3F);
          n = 4;
        }
        out(u, n);
        break;
      }
      default:
        out(&c, 1);   // \" \\ \/
        break;
    }
  }
}


static void jsonStringTo(char const * p, char * buffer, int size)
{
  int len = 0;
  jsonString(p, [&](char const * text, int n) {
    for (int i = 0; i < n && len < size - 1; ++i)
      buffer[len++] = text[i];
  });
  buffer[len] = 0;
}


static void replaceString(char ** dst, char const * value)
{
  char * v = value && value[0] ? strdup(value) : nullptr;
  free(*dst);
  *dst = v;
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// LLMClient::Text


LLMClient::Text::~Text()
{
  heap_caps_free(data);
}


void LLMClient::Text::clear()
{
  heap_caps_free(data);
  data     = nullptr;
  length   = 0;
  capacity = 0;
}


bool LLMClient::Text::append(char const * text, int len)
{
  if (length + len + 1 > capacity) {
    int ncap = length + len + 1;
    if (capacity && ncap < capacity * 2)
      ncap = capacity * 2;
    if (ncap < 32)
      ncap = 32;
    auto ndata = (char *) heap_caps_malloc_prefer(ncap, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!ndata)
      return false;
    if (data)
      memcpy(ndata, data, length);
    heap_caps_free(data);
    data     = ndata;
    capacity = ncap;
  }
  memcpy(data + length, text, len);
  length += len;
  data[length] = 0;
  return true;
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// LLMClient::Writer: writes the JSON of the request. Used twice: first only to know the length


struct LLMClient::Writer {

  HTTPRequest * http;      // nullptr = only count
  int           length = 0;
  bool          ok     = true;
  int           used   = 0;
  char          buffer[256];

  Writer(HTTPRequest * http_) : http(http_) { }

  void flush() {
    if (http && used > 0 && ok)
      ok = http->write(buffer, used);
    used = 0;
  }

  void put(char c) {
    ++length;
    if (http) {
      buffer[used++] = c;
      if (used == sizeof(buffer))
        flush();
    }
  }

  void raw(char const * text) {
    while (*text)
      put(*text++);
  }

  void string(char const * text) {
    put('"');
    for (; *text; ++text) {
      char c = *text;
      if (c == '"' || c == '\\') {
        put('\\');
        put(c);
      } else if (c == '\n')
        raw("\\n");
      else if (c == '\t')
        raw("\\t");
      else if (c == '\r')
        raw("\\r");
      else if ((uint8_t) c < 0x20) {
        char esc[8];
        snprintf(esc, sizeof(esc), "\\u%04x", c);
        raw(esc);
      } else
        put(c);
    }
    put('"');
  }
};



////////////////////////////////////////////////////////////////////////////////////////////////////
// LLMClient


LLMClient::LLMClient()
  : m_state(State::Idle),
    m_streaming(true),
    m_thinking(false),
    m_showThinking(false),
    m_textIsThought(false),
    m_answerPending(false),
    m_started(false),
    m_document(false),
    m_done(false),
    m_status(0),
    m_timeOut(180000),
    m_historySize(16384),
    m_lastData(0),
    m_server(nullptr),
    m_model(nullptr),
    m_system(nullptr),
    m_options(nullptr),
    m_messages(nullptr),
    m_textStart(0)
{
  m_finishReason[0] = 0;
  m_lastError[0]    = 0;
}


LLMClient::~LLMClient()
{
  clearConversation();
  while (m_options)
    setOption(m_options->name, nullptr);
  free(m_server);
  free(m_model);
  free(m_system);
}


void LLMClient::setError(char const * format, ...)
{
  va_list args;
  va_start(args, format);
  vsnprintf(m_lastError, sizeof(m_lastError), format, args);
  va_end(args);
}


void LLMClient::setServer(char const * URL)
{
  stop();
  free(m_server);
  m_server = nullptr;
  if (!URL || !URL[0])
    return;
  bool scheme = strstr(URL, "://") != nullptr;
  char const * host = scheme ? strstr(URL, "://") + 3 : URL;
  bool port = strchr(host, ':') != nullptr;
  char const * path = strchr(host, '/');
  bool hasPath = path && path[1];
  int hostLen = (int) (hasPath || !path ? strlen(URL) : path - URL);
  int size = hostLen + 24;
  m_server = (char *) malloc(size);
  if (!m_server)
    return;
  snprintf(m_server, size, "%s%.*s%s%s", scheme ? "" : "http://", hostLen, URL, !scheme && !port && !hasPath ? ":11434" : "", hasPath ? "" : "/v1");
  // the requests add their path
  int len = (int) strlen(m_server);
  while (len > 0 && m_server[len - 1] == '/')
    m_server[--len] = 0;
  static char const * Completions = "/chat/completions";
  int clen = (int) strlen(Completions);
  if (len > clen && strcmp(m_server + len - clen, Completions) == 0)
    m_server[len - clen] = 0;
}


void LLMClient::setModel(char const * name)
{
  replaceString(&m_model, name);
}


void LLMClient::setKey(char const * key)
{
  if (!key || !key[0]) {
    m_http.setHeader("Authorization", nullptr);
    return;
  }
  int size = (int) strlen(key) + 8;
  auto value = (char *) malloc(size);
  if (value) {
    snprintf(value, size, "Bearer %s", key);
    m_http.setHeader("Authorization", value);
    free(value);
  }
}


void LLMClient::setSystemPrompt(char const * text)
{
  replaceString(&m_system, text);
}


void LLMClient::setOption(char const * name, char const * json)
{
  auto p = &m_options;
  while (*p && strcmp((*p)->name, name) != 0)
    p = &(*p)->next;
  if (json) {
    if (!*p)
      *p = new Option { nullptr, strdup(name), nullptr };
    replaceString(&(*p)->json, json);
  } else if (*p) {
    auto option = *p;
    *p = option->next;
    free(option->name);
    free(option->json);
    delete option;
  }
}


bool LLMClient::appendMessage(char const * role, char const * text, int length)
{
  auto message = new Message;
  message->next = nullptr;
  snprintf(message->role, sizeof(message->role), "%s", role);
  if (!message->text.append(text, length)) {
    delete message;
    setError("Out of memory");
    return false;
  }
  auto p = &m_messages;
  while (*p)
    p = &(*p)->next;
  *p = message;
  return true;
}


bool LLMClient::addMessage(char const * role, char const * text)
{
  return appendMessage(role, text, (int) strlen(text));
}


void LLMClient::removeLastMessage()
{
  auto p = &m_messages;
  while (*p && (*p)->next)
    p = &(*p)->next;
  delete *p;
  *p = nullptr;
}


void LLMClient::clearConversation()
{
  stop();
  while (m_messages) {
    auto next = m_messages->next;
    delete m_messages;
    m_messages = next;
  }
}


int LLMClient::messagesCount()
{
  int count = 0;
  for (auto m = m_messages; m; m = m->next)
    ++count;
  return count;
}


// forgets the oldest messages: those before the last one (the question) must fit in m_historySize. What remains
// starts with a question
void LLMClient::trimConversation()
{
  int size = 0;
  for (auto m = m_messages; m && m->next; m = m->next)
    size += m->text.length;
  bool removed = false;
  while (m_messages && m_messages->next && (size > m_historySize || (removed && strcmp(m_messages->role, "assistant") == 0))) {
    auto first = m_messages;
    size -= first->text.length;
    m_messages = first->next;
    delete first;
    removed = true;
  }
}


void LLMClient::writeRequest(Writer & writer)
{
  writer.raw("{\"model\":");
  writer.string(m_model);
  writer.raw(m_streaming ? ",\"stream\":true" : ",\"stream\":false");
  for (auto option = m_options; option; option = option->next) {
    if (!option->json)
      continue;
    writer.put(',');
    writer.string(option->name);
    writer.put(':');
    writer.raw(option->json);
  }
  writer.raw(",\"messages\":[");
  bool first = true;
  auto message = [&](char const * role, char const * text) {
    writer.raw(first ? "{\"role\":" : ",{\"role\":");
    writer.string(role);
    writer.raw(",\"content\":");
    writer.string(text);
    writer.put('}');
    first = false;
  };
  if (m_system)
    message("system", m_system);
  for (auto m = m_messages; m; m = m->next)
    message(m->role, m->text.data);
  writer.raw("]}");
  writer.flush();
}


void LLMClient::makeURL(char * buffer, int size, char const * path)
{
  snprintf(buffer, size, "%s%s", m_server, path);
}


bool LLMClient::ask(char const * text)
{
  stop();
  m_lastError[0]    = 0;
  m_finishReason[0] = 0;
  m_answer.clear();
  m_thought.clear();
  m_input.clear();
  m_textStart = 0;
  m_thinking  = false;
  m_started   = false;
  m_document  = false;
  m_done      = false;

  if (!m_server) {
    setError("Server not set");
    return false;
  }
  if (!m_model) {
    char * list = models();
    if (!list)
      return false;
    char * end = strchr(list, '\n');
    if (end)
      *end = 0;
    setModel(list);
    free(list);
    if (!m_model) {
      setError("The server has no models");
      return false;
    }
  }

  if (!addMessage("user", text))
    return false;
  trimConversation();

  char url[256];
  makeURL(url, sizeof(url), "/chat/completions");
  Writer counter(nullptr);
  writeRequest(counter);
  m_http.setTimeout(10000);
  bool ok = m_http.beginPOST(url, "application/json", counter.length);
  if (ok) {
    Writer writer(&m_http);
    writeRequest(writer);
    ok = writer.ok;
  }
  if (!ok) {
    m_http.close();
    removeLastMessage();
    setError("Can't connect to %s", m_server);
    return false;
  }
  m_lastData = esp_timer_get_time();
  m_state    = State::WaitResponse;
  return true;
}


bool LLMClient::receive(int timeOutMS)
{
  m_textIsThought = false;
  if (m_answerPending) {
    m_answerPending = false;
    return true;
  }
  m_textStart = m_answer.length;
  if (m_thought.data) {
    m_thought.length  = 0;
    m_thought.data[0] = 0;
  }
  int64_t start = esp_timer_get_time();
  while (m_state != State::Idle) {

    if (m_state == State::WaitResponse) {
      m_status = m_http.response(timeOutMS < 0 || timeOutMS > 50 ? 50 : (timeOutMS < 1 ? 1 : timeOutMS));
      if (m_status == 0) {
        setError("No answer from %s", m_server);
        finish();
        break;
      }
      if (m_status != HTTPRequest::Pending) {
        if (m_status != 200) {
          readServerError(m_status);
          finish();
          break;
        }
        m_lastData = esp_timer_get_time();
        m_state    = State::Receiving;
        continue;
      }
    } else {
      // small reads: HTTPRequest::read() waits until the buffer is full or the server makes a pause
      char buffer[256];
      m_http.setReadTimeout(timeOutMS == 0 ? 1 : 20);
      int n = m_http.read(buffer, sizeof(buffer));
      if (n > 0) {
        m_lastData = esp_timer_get_time();
        processData(buffer, n);
      } else if (n != HTTPRequest::Pending) {
        // end of the answer
        if (m_input.length > 0) {
          if (m_document)
            processObject(m_input.data);
          else
            processLine(m_input.data);
        }
        if (!m_done && !m_finishReason[0] && !m_lastError[0])
          setError("Connection lost");
        m_done = true;
      }
      if (m_done && m_answer.length == 0 && !m_lastError[0] && strcmp(m_finishReason, "length") == 0)
        setError("No answer within the maximum number of tokens");    // all used by the reasoning
      if (m_done)
        finish();
      if (m_thought.length > 0) {
        m_textIsThought = true;
        m_answerPending = m_answer.length > m_textStart;
        return true;
      }
      if (m_answer.length > m_textStart)
        return true;
      if (n > 0)
        continue;
    }

    int64_t now = esp_timer_get_time();
    if (now - m_lastData > (int64_t) m_timeOut * 1000) {
      setError("The server doesn't answer (timeout)");
      finish();
      break;
    }
    if (timeOutMS >= 0 && now - start >= (int64_t) timeOutMS * 1000)
      break;
    vTaskDelay(1);
  }
  return false;
}


// splits what arrives into lines (server-sent events), or collects the whole JSON object (not streaming)
void LLMClient::processData(char const * data, int length)
{
  while (length > 0 && !m_done) {
    if (!m_started) {
      // a server may ignore the streaming request
      while (length > 0 && (*data == ' ' || *data == '\r' || *data == '\n')) {
        ++data;
        --length;
      }
      if (length == 0)
        return;
      m_started  = true;
      m_document = (*data == '{');
    }
    auto eol = m_document ? nullptr : (char const *) memchr(data, '\n', length);
    int n = eol ? (int) (eol - data) : length;
    if (m_input.length + n > MaxInputSize || !m_input.append(data, n)) {
      setError("Out of memory");
      m_done = true;
      return;
    }
    if (eol) {
      processLine(m_input.data);
      m_input.length  = 0;      // the buffer is used again for the next line
      m_input.data[0] = 0;
      ++n;
    }
    data   += n;
    length -= n;
  }
}


void LLMClient::processLine(char * line)
{
  if (strncmp(line, "data:", 5) == 0)
    line += 5;
  else if (line[0] != '{')
    return;       // empty line, comment, other fields of the event
  char const * json = jsonSpaces(line);
  if (strncmp(json, "[DONE]", 6) == 0)
    m_done = true;
  else
    processObject(json);
}


// a piece of the answer (choices[0].delta), or all of it (choices[0].message)
void LLMClient::processObject(char const * json)
{
  if (jsonMember(json, "error")) {
    setServerError(json, 0);
    m_done = true;
    return;
  }
  auto choice = jsonFirst(jsonMember(json, "choices"));
  auto delta  = jsonMember(choice, "delta");
  if (!delta)
    delta = jsonMember(choice, "message");

  auto reasoning = jsonMember(delta, "reasoning");
  if (!reasoning)
    reasoning = jsonMember(delta, "reasoning_content");
  if (reasoning && reasoning[0] == '"' && reasoning[1] != '"') {
    m_thinking = true;
    if (m_showThinking)
      jsonString(reasoning, [&](char const * text, int length) {
        if (!m_done && !m_thought.append(text, length)) {
          setError("Out of memory");
          m_done = true;
        }
      });
  }

  int before = m_answer.length;
  jsonString(jsonMember(delta, "content"), [&](char const * text, int length) {
    // no empty lines before the answer
    while (m_answer.length == 0 && length > 0 && (*text == '\n' || *text == '\r' || *text == ' ')) {
      ++text;
      --length;
    }
    if (length > 0 && !m_done && !m_answer.append(text, length)) {
      setError("Out of memory");
      m_done = true;
    }
  });
  if (m_answer.length > before)
    m_thinking = false;

  auto reason = jsonMember(choice, "finish_reason");
  if (reason && *reason == '"')
    jsonStringTo(reason, m_finishReason, sizeof(m_finishReason));
}


// error object of the server: {"error":{"message":"..."}}, {"error":"..."}, {"detail":"..."}, {"message":"..."}
void LLMClient::setServerError(char const * json, int status)
{
  json = jsonSpaces(json ? json : "");
  if (*json == '[')
    json = jsonFirst(json);
  auto error = jsonMember(json, "error");
  if (error && *error == '{')
    error = jsonMember(error, "message");
  if (!error || *error != '"')
    error = jsonMember(json, "message");
  if (!error || *error != '"')
    error = jsonMember(json, "detail");
  if (error && *error == '"')
    jsonStringTo(error, m_lastError, sizeof(m_lastError));
  else if (status == 401 || status == 403)
    setError("Wrong API key (HTTP status %d)", status);
  else
    setError("HTTP status %d", status);
}


void LLMClient::readServerError(int status)
{
  Text body;
  char buffer[256];
  m_http.setReadTimeout(2000);
  int n;
  while (body.length < 4096 && (n = m_http.read(buffer, sizeof(buffer))) > 0)
    body.append(buffer, n);
  setServerError(body.data, status);
}


// closes the connection and adds the answer to the conversation
void LLMClient::finish()
{
  m_state    = State::Idle;
  m_thinking = false;
  m_http.close();
  m_input.clear();
  if (m_answer.length > 0)
    appendMessage("assistant", m_answer.data, m_answer.length);
  else
    removeLastMessage();      // a question without answer: it can be sent again
}


void LLMClient::stop()
{
  m_textIsThought = false;
  m_answerPending = false;
  if (m_state != State::Idle)
    finish();
}


char * LLMClient::models()
{
  stop();
  m_lastError[0] = 0;
  if (!m_server) {
    setError("Server not set");
    return nullptr;
  }
  char url[256];
  makeURL(url, sizeof(url), "/models");
  m_http.setTimeout(10000);
  int status = m_http.open(url);
  if (status == 0)
    setError("Can't connect to %s", m_server);
  else if (status != 200)
    readServerError(status);
  if (status != 200) {
    m_http.close();
    return nullptr;
  }
  Text body;
  char buffer[256];
  int n;
  bool ok = true;
  while (ok && (n = m_http.read(buffer, sizeof(buffer))) > 0)
    ok = body.length + n <= MaxInputSize && body.append(buffer, n);
  m_http.close();
  if (!ok) {
    setError("Out of memory");
    return nullptr;
  }
  Text list;
  for (auto item = jsonFirst(jsonMember(body.data, "data")); item; item = jsonNext(item)) {
    if (list.length > 0)
      list.append("\n", 1);
    jsonString(jsonMember(item, "id"), [&](char const * text, int length) { list.append(text, length); });
  }
  char * r = strdup(list.data ? list.data : "");
  if (!r)
    setError("Out of memory");
  return r;
}


} // end of namespace
