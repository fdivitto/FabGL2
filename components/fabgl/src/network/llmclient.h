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
#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::LLMClient, a client for the LLM servers with an OpenAI compatible API.
 */


#include <stdint.h>
#include <stddef.h>

#include "netutils.h"


namespace fabgl {


/**
 * @brief Talks to a large language model (LLM) through the OpenAI "chat completions" API
 *
 * Works with the servers that offer this API: Ollama, llama.cpp, LM Studio, vLLM... at home, OpenAI, OpenRouter... on
 * the Internet (HTTPS, with an API key).
 *
 * The client keeps the conversation: every question is sent with the previous messages, so the model remembers them.
 * The answer is received a piece at a time while the model writes it (streaming). There is no task: the application
 * calls receive() until busy() returns false. All the texts are UTF-8 (see utf8ToCodePage() and codePageToUTF8() to
 * show them with the FabGL fonts).
 *
 * The network must be connected (see fabgl::WiFiManager). Not included by fabgl.h: include "network/llmclient.h".
 *
 * Example:
 *
 *     fabgl::LLMClient llm;
 *     llm.setServer("http://192.168.1.10:11434/v1");   // Ollama
 *     llm.setModel("llama3.2");
 *     llm.setSystemPrompt("Answer in one sentence");
 *     llm.setOption("temperature", "0.5");
 *     if (llm.ask("Why is the sky blue?"))
 *       while (llm.receive())
 *         printf("%s", llm.text());
 *     if (llm.lastError()[0])
 *       printf("Error: %s\n", llm.lastError());
 *
 * @ingroup network
 */
class LLMClient {

public:

  LLMClient();
  ~LLMClient();

  LLMClient(LLMClient const &) = delete;
  LLMClient & operator=(LLMClient const &) = delete;

  /**
   * @brief Sets the address of the server
   *
   * The usual address ends with "/v1", for example "http://192.168.1.10:11434/v1" or "https://api.openai.com/v1".
   * The missing parts are added: "/v1" when there is no path, "http://" when there is no protocol, in this case also
   * the port of Ollama (11434) when there is no port. So "192.168.1.10" is enough for Ollama.
   *
   * @param URL The address
   */
  void setServer(char const * URL);

  /** @brief Address of the server, completed as described in setServer() */
  char const * server()                  { return m_server ? m_server : ""; }

  /**
   * @brief Sets the model
   *
   * @param name Name of the model. nullptr or "" = the first one of the server, asked at the first question
   */
  void setModel(char const * name);

  /** @brief Name of the model ("" when not set and not yet asked to the server) */
  char const * model()                   { return m_model ? m_model : ""; }

  /**
   * @brief Sets the API key
   *
   * @param key The key (sent as "Authorization: Bearer key"), nullptr or "" = none
   */
  void setKey(char const * key);

  /**
   * @brief Sets the system prompt: the instructions sent before the conversation
   *
   * @param text The instructions, nullptr or "" = none
   */
  void setSystemPrompt(char const * text);

  /**
   * @brief Sets a parameter of the request ("temperature", "max_tokens", "top_p", "seed", "reasoning_effort"...)
   *
   * Only the parameters set are sent: the server uses its defaults for the others.
   *
   * @param name Name of the parameter in the API
   * @param json Value as JSON text: `0.5`, `true`, `"none"` (with the quotes). nullptr removes the parameter
   */
  void setOption(char const * name, char const * json);

  /** @brief Asks for the answer a piece at a time (default true), or all together at the end */
  void setStreaming(bool value)          { m_streaming = value; }

  /**
   * @brief Gives also the reasoning of the model, for the models and the servers that show it
   *
   * receive() then returns true also for the pieces of the reasoning, that come before the answer: thinking() is true
   * when text() is one of them. The reasoning is never part of answer() and of the conversation.
   *
   * @param value True = give the reasoning, false (default) = discard it
   */
  void setShowThinking(bool value)       { m_showThinking = value; }

  /**
   * @brief Sets how much of the conversation is kept and sent again at every question
   *
   * @param value Size of the messages in bytes (default 16384): the oldest ones are forgotten. 0 = every question is
   *              independent
   */
  void setHistorySize(int value)         { m_historySize = value; }

  /**
   * @brief Sets the longest silence of the server before giving up
   *
   * @param value Time in milliseconds (default 180000: a server may need minutes to load a big model)
   */
  void setTimeout(int value)             { m_timeOut = value; }

  /**
   * @brief Adds a message to the conversation without asking for an answer
   *
   * To restore a saved conversation or to show the model examples of the answers.
   *
   * @param role "user" or "assistant" ("system" for instructions in the middle of the conversation)
   * @param text The message
   *
   * @return False when out of memory
   */
  bool addMessage(char const * role, char const * text);

  /** @brief Forgets the conversation (not the system prompt). Stops the answer in progress */
  void clearConversation();

  /** @brief Number of messages of the conversation */
  int messagesCount();

  /**
   * @brief Sends a question
   *
   * Then call receive() to get the answer. Blocks for the time of the connection. An answer still in progress is
   * stopped.
   *
   * @param text The question
   *
   * @return False on error (see lastError())
   */
  bool ask(char const * text);

  /**
   * @brief Waits for a new piece of the answer
   *
   * When it returns false the answer is complete (busy() is false, check lastError()), or nothing has arrived in
   * timeOutMS (busy() is true).
   *
   * @param timeOutMS Maximum wait in milliseconds, -1 = until something arrives or the answer ends
   *
   * @return True when text() is a new piece of the answer (or of the reasoning, see setShowThinking())
   */
  bool receive(int timeOutMS = -1);

  /** @brief The last piece received with receive(). Valid until the next call */
  char const * text()                    { return m_textIsThought ? m_thought.data : m_answer.data ? m_answer.data + m_textStart : ""; }

  /** @brief The whole answer received so far. Valid until the next call of receive() or ask() */
  char const * answer()                  { return m_answer.data ? m_answer.data : ""; }

  /** @brief True while the answer is in progress */
  bool busy()                            { return m_state != State::Idle || m_answerPending; }

  /** @brief True while the model is reasoning before the answer. With setShowThinking() text() is the reasoning */
  bool thinking()                        { return m_textIsThought || (busy() && m_thinking); }

  /** @brief Stops the answer in progress. The text received so far stays in the conversation */
  void stop();

  /** @brief Reason of the end given by the server: "stop", "length" (max_tokens reached)... */
  char const * finishReason()            { return m_finishReason; }

  /**
   * @brief Asks the server for the list of its models
   *
   * @return The names separated by line feeds, to be released with free(). nullptr on error (see lastError())
   */
  char * models();

  /** @brief Reason of the last failure ("" = no error) */
  char const * lastError()               { return m_lastError; }

private:

  // growing text, always followed by a zero. In PSRAM when available
  struct Text {
    char * data     = nullptr;
    int    length   = 0;
    int    capacity = 0;
    ~Text();
    bool append(char const * text, int len);
    void clear();
  };

  struct Message {
    Message * next;
    char      role[12];
    Text      text;
  };

  struct Option {
    Option * next;
    char *   name;
    char *   json;
  };

  enum class State : uint8_t { Idle, WaitResponse, Receiving };

  struct Writer;

  void setError(char const * format, ...) __attribute__((format(printf, 2, 3)));
  bool appendMessage(char const * role, char const * text, int length);
  void removeLastMessage();
  void trimConversation();
  void writeRequest(Writer & writer);
  void processData(char const * data, int length);
  void processLine(char * line);
  void processObject(char const * json);
  void setServerError(char const * json, int status);
  void readServerError(int status);
  void finish();
  void makeURL(char * buffer, int size, char const * path);

  HTTPRequest m_http;
  State       m_state;
  bool        m_streaming;
  bool        m_thinking;
  bool        m_showThinking;
  bool        m_textIsThought;  // text() is in m_thought
  bool        m_answerPending;  // a piece of the answer arrived together with the reasoning: for the next receive()
  bool        m_started;        // some data of the answer received
  bool        m_document;       // the answer is one JSON object, not a stream of events
  bool        m_done;           // the server said that the answer is complete
  int         m_status;         // HTTP status
  int         m_timeOut;
  int         m_historySize;
  int64_t     m_lastData;       // esp_timer time of the last data received

  char *      m_server;
  char *      m_model;
  char *      m_system;
  Option *    m_options;
  Message *   m_messages;

  Text        m_input;          // line (or document) being received
  Text        m_answer;
  Text        m_thought;        // last piece of the reasoning
  int         m_textStart;      // start of the last piece in m_answer

  char        m_finishReason[16];
  char        m_lastError[96];
};


} // end of namespace
