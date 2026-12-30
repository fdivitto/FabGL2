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
#include <strings.h>
#include <ctype.h>

#include "esp_timer.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"

#include "webserver.h"


namespace fabgl {


WebServer::WebServer()
  : m_listenSocket(-1),
    m_clientSocket(-1),
    m_port(0),
    m_maxBodySize(16384),
    m_readTimeout(3000),
    m_head(nullptr),
    m_body(nullptr),
    m_bodyLength(0),
    m_paramText(nullptr)
{
  clearRequest();
}


WebServer::~WebServer()
{
  end();
}


bool WebServer::begin(int port)
{
  end();
  esp_netif_init();   // starts the TCP/IP stack, if not done yet (no WiFi connection so far)
  int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s < 0)
    return false;
  int one = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  struct sockaddr_in addr = { };
  addr.sin_family      = AF_INET;
  addr.sin_port        = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(s, (struct sockaddr *) &addr, sizeof(addr)) != 0 || listen(s, 4) != 0) {
    close(s);
    return false;
  }
  m_listenSocket = s;
  m_port         = port;
  return true;
}


void WebServer::end()
{
  if (hasRequest())
    respond("Not found", 404, "text/plain");
  closeClient();
  clearRequest();
  if (m_listenSocket >= 0) {
    close(m_listenSocket);
    m_listenSocket = -1;
  }
}


void WebServer::clearRequest()
{
  free(m_head);
  free(m_body);
  free(m_paramText);
  m_head         = nullptr;
  m_body         = nullptr;
  m_paramText    = nullptr;
  m_bodyLength   = 0;
  m_method       = "";
  m_path         = "";
  m_query        = "";
  m_clientIP[0]  = 0;
  m_headersCount = 0;
  m_paramsCount  = 0;
}


void WebServer::closeClient()
{
  if (m_clientSocket >= 0) {
    close(m_clientSocket);
    m_clientSocket = -1;
  }
}


// waits until the socket is readable: false on timeout
static bool waitReadable(int s, int timeOutMS)
{
  fd_set set;
  FD_ZERO(&set);
  FD_SET(s, &set);
  struct timeval tv;
  tv.tv_sec  = timeOutMS / 1000;
  tv.tv_usec = (timeOutMS % 1000) * 1000;
  return select(s + 1, &set, nullptr, nullptr, &tv) > 0;
}


bool WebServer::waitRequest(int timeOutMS)
{
  if (hasRequest())
    respond("Not found", 404, "text/plain");
  if (m_listenSocket < 0 || !waitReadable(m_listenSocket, timeOutMS < 0 ? 0 : timeOutMS))
    return false;
  struct sockaddr_in addr;
  socklen_t addrLen = sizeof(addr);
  int s = accept(m_listenSocket, (struct sockaddr *) &addr, &addrLen);
  if (s < 0)
    return false;
  m_clientSocket = s;
  if (!readRequest()) {
    closeClient();
    clearRequest();
    return false;
  }
  inet_ntop(AF_INET, &addr.sin_addr, m_clientIP, sizeof(m_clientIP));
  return true;
}


// reads the request: request line, headers, body (Content-Length)
bool WebServer::readRequest()
{
  clearRequest();
  m_head = (char *) malloc(MaxHeaderSize + 1);
  if (!m_head)
    return false;
  int64_t deadline = esp_timer_get_time() + (int64_t) m_readTimeout * 1000;
  auto remainingMS = [&]() { int64_t r = (deadline - esp_timer_get_time()) / 1000; return r > 0 ? (int) r : 0; };

  // headers
  int len = 0;
  char * headEnd = nullptr;
  while (!headEnd) {
    if (len == MaxHeaderSize || !waitReadable(m_clientSocket, remainingMS()))
      return false;
    int n = recv(m_clientSocket, m_head + len, MaxHeaderSize - len, 0);
    if (n <= 0)
      return false;
    len += n;
    m_head[len] = 0;
    headEnd = strstr(m_head, "\r\n\r\n");
  }
  *headEnd = 0;
  char * extra   = headEnd + 4;
  int extraLen   = len - (int) (extra - m_head);

  // request line: METHOD target version
  char * line = m_head;
  char * eol  = strstr(line, "\r\n");
  if (eol)
    *eol = 0;
  char * sp1 = strchr(line, ' ');
  if (!sp1)
    return false;
  *sp1 = 0;
  char * target = sp1 + 1;
  char * sp2 = strchr(target, ' ');
  if (sp2)
    *sp2 = 0;
  m_method = line;
  char * q = strchr(target, '?');
  if (q) {
    *q = 0;
    m_query = q + 1;
  }
  // path: "%xx" decoded, "+" kept
  for (char * r = target, * w = target; ; ++r, ++w) {
    if (r[0] == '%' && isxdigit((unsigned char) r[1]) && isxdigit((unsigned char) r[2])) {
      char hex[3] = { r[1], r[2], 0 };
      *w = (char) strtol(hex, nullptr, 16);
      r += 2;
    } else
      *w = *r;
    if (*r == 0)
      break;
  }
  m_path = target;

  // headers
  int contentLength = 0;
  bool form = false;
  for (char * h = eol ? eol + 2 : nullptr; h && *h; ) {
    char * e = strstr(h, "\r\n");
    if (e)
      *e = 0;
    char * colon = strchr(h, ':');
    if (colon && m_headersCount < MaxHeaders) {
      *colon = 0;
      char * v = colon + 1;
      while (*v == ' ' || *v == '\t')
        ++v;
      m_headerNames[m_headersCount]  = h;
      m_headerValues[m_headersCount] = v;
      ++m_headersCount;
      if (strcasecmp(h, "Content-Length") == 0)
        contentLength = atoi(v);
      else if (strcasecmp(h, "Content-Type") == 0 && strncasecmp(v, "application/x-www-form-urlencoded", 33) == 0)
        form = true;
    }
    h = e ? e + 2 : nullptr;
  }

  // body
  if (contentLength < 0)
    contentLength = 0;
  if (contentLength > m_maxBodySize)
    contentLength = m_maxBodySize;
  m_body = (char *) malloc(contentLength + 1);
  if (!m_body)
    return false;
  int got = extraLen < contentLength ? extraLen : contentLength;
  memcpy(m_body, extra, got);
  while (got < contentLength) {
    if (!waitReadable(m_clientSocket, remainingMS()))
      break;
    int n = recv(m_clientSocket, m_body + got, contentLength - got, 0);
    if (n <= 0)
      break;
    got += n;
  }
  m_body[got]  = 0;
  m_bodyLength = got;

  // parameters: query string + form body
  int qlen = (int) strlen(m_query);
  int blen = form ? got : 0;
  m_paramText = (char *) malloc(qlen + blen + 2);
  if (m_paramText) {
    memcpy(m_paramText, m_query, qlen);
    m_paramText[qlen] = '&';
    memcpy(m_paramText + qlen + 1, m_body, blen);
    m_paramText[qlen + 1 + blen] = 0;
    parseParams(m_paramText);
  }
  return true;
}


void WebServer::parseParams(char * text)
{
  while (*text && m_paramsCount < MaxParams) {
    char * amp = strchr(text, '&');
    if (amp)
      *amp = 0;
    if (*text) {
      char * eq = strchr(text, '=');
      if (eq)
        *eq = 0;
      urlDecode(text);
      if (eq)
        urlDecode(eq + 1);
      m_paramNames[m_paramsCount]  = text;
      m_paramValues[m_paramsCount] = eq ? eq + 1 : "";
      ++m_paramsCount;
    }
    if (!amp)
      break;
    text = amp + 1;
  }
}


void WebServer::urlDecode(char * text)
{
  char * w = text;
  for (char * r = text; *r; ++r) {
    if (*r == '+')
      *w++ = ' ';
    else if (r[0] == '%' && isxdigit((unsigned char) r[1]) && isxdigit((unsigned char) r[2])) {
      char hex[3] = { r[1], r[2], 0 };
      *w++ = (char) strtol(hex, nullptr, 16);
      r += 2;
    } else
      *w++ = *r;
  }
  *w = 0;
}


char const * WebServer::header(char const * name)
{
  for (int i = 0; i < m_headersCount; ++i)
    if (strcasecmp(m_headerNames[i], name) == 0)
      return m_headerValues[i];
  return nullptr;
}


bool WebServer::hasParam(char const * name)
{
  for (int i = 0; i < m_paramsCount; ++i)
    if (strcmp(m_paramNames[i], name) == 0)
      return true;
  return false;
}


char const * WebServer::param(char const * name)
{
  for (int i = 0; i < m_paramsCount; ++i)
    if (strcmp(m_paramNames[i], name) == 0)
      return m_paramValues[i];
  return "";
}


char const * WebServer::paramName(int index)
{
  return index >= 0 && index < m_paramsCount ? m_paramNames[index] : "";
}


char const * WebServer::paramValue(int index)
{
  return index >= 0 && index < m_paramsCount ? m_paramValues[index] : "";
}


bool WebServer::sendAll(void const * data, int length)
{
  auto p = (uint8_t const *) data;
  while (length > 0) {
    int n = send(m_clientSocket, p, length, 0);
    if (n <= 0)
      return false;
    p      += n;
    length -= n;
  }
  return true;
}


char const * WebServer::statusText(int status)
{
  switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    default:  return "Status";
  }
}


bool WebServer::respondData(void const * content, int length, int status, char const * contentType, char const * extraHeaders)
{
  if (!hasRequest())
    return false;
  if (!content)
    content = "";
  if (length < 0)
    length = (int) strlen((char const *) content);
  char head[256];
  snprintf(head, sizeof(head),
           "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\n",
           status, statusText(status), contentType ? contentType : "text/html; charset=utf-8", length);
  bool ok = sendAll(head, (int) strlen(head)) &&
            (!extraHeaders || sendAll(extraHeaders, (int) strlen(extraHeaders))) &&
            sendAll("\r\n", 2) &&
            (strcmp(m_method, "HEAD") == 0 || sendAll(content, length));
  closeClient();
  clearRequest();
  return ok;
}


bool WebServer::respondFile(char const * filename, char const * contentType)
{
  if (!hasRequest())
    return false;
  FILE * f = fopen(filename, "rb");
  if (!f) {
    respond("Not found", 404, "text/plain");
    return false;
  }
  fseek(f, 0, SEEK_END);
  int size = (int) ftell(f);
  fseek(f, 0, SEEK_SET);
  char head[256];
  snprintf(head, sizeof(head),
           "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n",
           contentType ? contentType : contentTypeOf(filename), size);
  bool ok = sendAll(head, (int) strlen(head));
  if (ok && strcmp(m_method, "HEAD") != 0) {
    constexpr int ChunkSize = 1460;
    auto buf = (uint8_t *) malloc(ChunkSize);
    ok = buf != nullptr;
    while (ok) {
      int n = (int) fread(buf, 1, ChunkSize, f);
      if (n <= 0)
        break;
      ok = sendAll(buf, n);
    }
    free(buf);
  }
  fclose(f);
  closeClient();
  clearRequest();
  return ok;
}


char const * WebServer::contentTypeOf(char const * filename)
{
  static char const * const Types[][2] = {
    { "html", "text/html; charset=utf-8" },
    { "htm",  "text/html; charset=utf-8" },
    { "txt",  "text/plain; charset=utf-8" },
    { "bas",  "text/plain; charset=utf-8" },
    { "css",  "text/css" },
    { "js",   "application/javascript" },
    { "json", "application/json" },
    { "xml",  "application/xml" },
    { "csv",  "text/csv" },
    { "png",  "image/png" },
    { "jpg",  "image/jpeg" },
    { "jpeg", "image/jpeg" },
    { "gif",  "image/gif" },
    { "bmp",  "image/bmp" },
    { "ico",  "image/x-icon" },
    { "svg",  "image/svg+xml" },
    { "webp", "image/webp" },
    { "wav",  "audio/wav" },
    { "mp3",  "audio/mpeg" },
    { "pdf",  "application/pdf" },
    { "zip",  "application/zip" },
  };
  char const * dot = strrchr(filename, '.');
  if (dot && !strchr(dot, '/'))
    for (auto const & t : Types)
      if (strcasecmp(dot + 1, t[0]) == 0)
        return t[1];
  return "application/octet-stream";
}


} // end of namespace
