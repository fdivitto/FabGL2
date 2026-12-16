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
 * @brief This file contains fabgl::WebServer, a minimal HTTP server.
 */


#include <stdint.h>
#include <stddef.h>


namespace fabgl {


/**
 * @brief A minimal HTTP server: one request at a time, polled by the application
 *
 * The server listens on a TCP port (BSD sockets, lwIP). waitRequest() accepts a connection and reads the whole
 * request (method, path, query string, headers, body); the application then looks at it and answers with respond()
 * or respondFile(). The connection is closed after the answer ("Connection: close"). A request not answered gets a
 * "404 Not Found" when the next request is waited or the server stops.
 *
 * Parameters (param()) come from the query string and, for POST requests with
 * `application/x-www-form-urlencoded` content, from the body; they are URL-decoded.
 *
 * The network must be connected first (see fabgl::WiFiManager or fabgl::WiFiConnection).
 *
 * Example:
 *
 *     fabgl::WebServer server;
 *     server.begin(80);
 *     while (true) {
 *       if (server.waitRequest(100)) {
 *         if (strcmp(server.path(), "/") == 0) {
 *           char page[128];
 *           snprintf(page, sizeof(page), "<h1>Hello %s</h1>", server.param("name"));
 *           server.respond(page);
 *         }
 *       }
 *     }
 *
 * @ingroup network
 */
class WebServer {

public:

  WebServer();
  ~WebServer();

  /**
   * @brief Starts listening
   *
   * @param port TCP port (80 is the default port of the browsers)
   *
   * @return False if the port can't be opened
   */
  bool begin(int port = 80);

  /**
   * @brief Stops the server (an unanswered request gets "404 Not Found")
   */
  void end();

  /**
   * @brief True after a successful begin()
   */
  bool isRunning()                    { return m_listenSocket >= 0; }

  /**
   * @brief Returns the TCP port
   */
  int port()                          { return m_port; }

  /**
   * @brief Waits for a request
   *
   * The previous request, when not answered, gets "404 Not Found". Reading the request may take up to the read
   * timeout (see setReadTimeout()) after the connection.
   *
   * @param timeOutMS Maximum time to wait for a connection (0 = just check)
   *
   * @return True when a request has been received: use method(), path(), param()... and respond()
   */
  bool waitRequest(int timeOutMS = 0);

  /**
   * @brief True when a request has been received and not answered yet
   */
  bool hasRequest()                   { return m_clientSocket >= 0; }

  /** @brief Method of the request ("GET", "POST"...) */
  char const * method()               { return m_method; }

  /** @brief Path of the request, without the query string and URL-decoded (e.g. "/led") */
  char const * path()                 { return m_path; }

  /** @brief Query string, as received (the text after "?", "" if none) */
  char const * query()                { return m_query; }

  /** @brief IP address of the client (dotted string) */
  char const * clientIP()             { return m_clientIP; }

  /** @brief Body of the request (terminated by a zero, "" if none) */
  char const * body()                 { return m_body ? m_body : ""; }

  /** @brief Size of the body in bytes */
  int bodyLength()                    { return m_bodyLength; }

  /**
   * @brief Value of a header (case insensitive name, e.g. "User-Agent")
   *
   * @return The value, or nullptr when the header is missing
   */
  char const * header(char const * name);

  /**
   * @brief Value of a parameter (query string or form body), URL-decoded
   *
   * @return The value, "" when the parameter is missing (see hasParam())
   */
  char const * param(char const * name);

  /** @brief True when the parameter exists */
  bool hasParam(char const * name);

  /** @brief Number of parameters */
  int paramsCount()                   { return m_paramsCount; }

  /** @brief Name of a parameter (0..paramsCount()-1) */
  char const * paramName(int index);

  /** @brief Value of a parameter (0..paramsCount()-1) */
  char const * paramValue(int index);

  /**
   * @brief Answers the current request with a text
   *
   * @param text Body of the answer (zero terminated)
   * @param status HTTP status code (200 OK, 404 Not Found...)
   * @param contentType Content type (default "text/html; charset=utf-8")
   *
   * @return False when there is no request or the client closed the connection
   */
  bool respond(char const * text, int status = 200, char const * contentType = nullptr) { return respondData(text, -1, status, contentType); }

  /**
   * @brief Answers the current request with binary data
   *
   * @param content Body of the answer
   * @param length Size of content (-1 = zero terminated text)
   * @param status HTTP status code (200 OK, 404 Not Found...)
   * @param contentType Content type (default "text/html; charset=utf-8")
   * @param extraHeaders Other header lines, each ending with "\r\n" (e.g. "Location: /\r\n"), or nullptr
   *
   * @return False when there is no request or the client closed the connection
   */
  bool respondData(void const * content, int length, int status = 200, char const * contentType = nullptr, char const * extraHeaders = nullptr);

  /**
   * @brief Answers the current request with the content of a file
   *
   * @param filename Full path of the file (e.g. "/SD/www/index.html")
   * @param contentType Content type, nullptr = from the file extension (see contentTypeOf())
   *
   * @return False when the file doesn't exist (the request is answered with "404 Not Found") or on network errors
   */
  bool respondFile(char const * filename, char const * contentType = nullptr);

  /**
   * @brief Content type of a file from its extension (html, htm, txt, css, js, json, xml, png, jpg, jpeg, gif, bmp,
   * ico, svg, wav, mp3, pdf, bin...)
   */
  static char const * contentTypeOf(char const * filename);

  /** @brief Text of an HTTP status code ("OK", "Not Found"...) */
  static char const * statusText(int status);

  /**
   * @brief Decodes "%xx" sequences and "+" (as space) in place
   */
  static void urlDecode(char * text);

  /** @brief Maximum size of a request body (default 16384 bytes): larger bodies are cut */
  void setMaxBodySize(int value)      { m_maxBodySize = value; }

  /** @brief Time allowed to receive a request after the connection (default 3000 ms) */
  void setReadTimeout(int ms)         { m_readTimeout = ms; }

private:

  void clearRequest();
  void closeClient();
  bool readRequest();
  bool sendAll(void const * data, int length);
  void parseParams(char * text);

  static constexpr int MaxHeaderSize = 4096;
  static constexpr int MaxParams     = 32;
  static constexpr int MaxHeaders    = 32;

  int    m_listenSocket;
  int    m_clientSocket;
  int    m_port;
  int    m_maxBodySize;
  int    m_readTimeout;

  char * m_head;             // request line and headers, split in place
  char * m_body;
  int    m_bodyLength;
  char * m_paramText;        // copy of the query string + form body, split and decoded in place

  char const * m_method;
  char const * m_path;
  char const * m_query;
  char         m_clientIP[48];

  char const * m_headerNames[MaxHeaders];
  char const * m_headerValues[MaxHeaders];
  int          m_headersCount;

  char const * m_paramNames[MaxParams];
  char const * m_paramValues[MaxParams];
  int          m_paramsCount;
};


} // end of namespace
