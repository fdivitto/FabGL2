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


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "fabgl.h"


#include "network/ICMP.h"
#include "network/netutils.h"
#include "network/downloader.h"    // fabgl::WiFiManager




char const * AUTOEXEC = "info\r"
                        "keyb us\r"
                        "scan\r";


// Terminal type sent to the telnet server
#if FABGL_HAS_VGA
char const * TERMINALTYPE = "wsvt25";
#else
char const * TERMINALTYPE = "xterm-256color";
#endif


enum class State { Prompt,
                   PromptInput,
                   UnknownCommand,
                   Help,
                   Info,
                   Wifi,
                   TelnetInit,
                   Telnet,
                   Scan,
                   Ping,
                   Reset,
                   Keyb
                 };


State        state = State::Prompt;
fabgl::TCPClient   client;
fabgl::WiFiManager wifi;         // the saved network is shared with the other FabGL apps
char const * currentScript = nullptr;
bool         error = false;


#if FABGL_HAS_VGA
fabgl::VGATextController DisplayController;   // text mode, 16 colors
#else
fabgl::TFTController     DisplayController;   // TFT display, 65536 colors
#endif
fabgl::PS2Controller     PS2Controller;
fabgl::Terminal          Terminal;
fabgl::LineEditor        LineEditor(&Terminal);


void exe_info()
{
  Terminal.write("\e[97m* * FabGL - Network VT/ANSI Terminal\r\n");
  Terminal.write("\e[94m* * 2019-2026 by Fabrizio Di Vittorio - www.fabgl.com\e[92m\r\n\n");
  Terminal.printf("\e[92mScreen Size        :\e[93m %d x %d\r\n", DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight());
  #if !FABGL_HAS_VGA
  Terminal.printf("\e[92mColors             :\e[93m %d\r\n", DisplayController.colorsCount());
  #endif
  Terminal.printf("\e[92mTerminal Size      :\e[93m %d x %d\r\n", Terminal.getColumns(), Terminal.getRows());
  Terminal.printf("\e[92mFree DMA Memory    :\e[93m %d\r\n", heap_caps_get_free_size(MALLOC_CAP_DMA));
  Terminal.printf("\e[92mFree 32 bit Memory :\e[93m %d\r\n", heap_caps_get_free_size(MALLOC_CAP_32BIT));
  if (wifi.connected()) {
    Terminal.printf("\e[92mWiFi SSID          :\e[93m %s\r\n", wifi.connection().SSID());
    Terminal.printf("\e[92mCurrent IP         :\e[93m %s\r\n", wifi.connection().IPString());
  }
  Terminal.write("\n\e[92mType \e[93mhelp\e[92m to print all available commands.\r\n");
  error = false;
  state = State::Prompt;
}


void exe_help()
{
  Terminal.write("\e[93mhelp\e[92m\r\n");
  Terminal.write("\e[97m  Shows this help.\r\n");
  Terminal.write("\e[93minfo\r\n");
  Terminal.write("\e[97m  Shows system info.\r\n");
  Terminal.write("\e[93mscan\r\n");
  Terminal.write("\e[97m  Scan for WiFi networks.\r\n");
  Terminal.write("\e[93mwifi [SSID PASSWORD]\r\n");
  Terminal.write("\e[97m  Connect to SSID using PASSWORD (saved for the next times).\r\n");
  Terminal.write("\e[97m  Without parameters connects to the saved network.\r\n");
  Terminal.write("\e[97m  Example:\r\n");
  Terminal.write("\e[97m    wifi MyWifi MyPassword\r\n");
  Terminal.write("\e[93mtelnet HOST [PORT]\r\n");
  Terminal.write("\e[97m  Open telnet session with HOST (IP or host name) using PORT.\r\n");
  Terminal.write("\e[97m  Example:\r\n");
  Terminal.write("\e[97m    telnet towel.blinkenlights.nl\e[92m\r\n");
  Terminal.write("\e[93mping HOST\r\n");
  Terminal.write("\e[97m  Ping a HOST (IP or host name).\r\n");
  Terminal.write("\e[97m  Example:\r\n");
  Terminal.write("\e[97m    ping 8.8.8.8\e[92m\r\n");
  Terminal.write("\e[93mreboot\r\n");
  Terminal.write("\e[97m  Restart the system.\e[92m\r\n");
  Terminal.write("\e[93mkeyb LAYOUT\r\n");
  Terminal.write("\e[97m  Set keyboard layout. LAYOUT can be 'us', 'uk', 'de', 'it', 'es', 'fr', 'be', 'no'\r\n");
  Terminal.write("\e[97m  Example:\r\n");
  Terminal.write("\e[97m    keyb de\e[92m\r\n");
  error = false;
  state = State::Prompt;
}


void decode_command()
{
  auto inputLine = LineEditor.get();
  if (*inputLine == 0)
    state = State::Prompt;
  else if (strncmp(inputLine, "help", 4) == 0)
    state = State::Help;
  else if (strncmp(inputLine, "info", 4) == 0)
    state = State::Info;
  else if (strncmp(inputLine, "wifi", 4) == 0)
    state = State::Wifi;
  else if (strncmp(inputLine, "telnet", 6) == 0)
    state = State::TelnetInit;
  else if (strncmp(inputLine, "scan", 4) == 0)
    state = State::Scan;
  else if (strncmp(inputLine, "ping", 4) == 0)
    state = State::Ping;
  else if (strncmp(inputLine, "reboot", 6) == 0)
    state = State::Reset;
  else if (strncmp(inputLine, "keyb", 4) == 0)
    state = State::Keyb;
  else
    state = State::UnknownCommand;
}


void exe_prompt()
{
  if (currentScript) {
    // process commands from script
    if (*currentScript == 0 || error) {
      // end of script, return to prompt
      currentScript = nullptr;
      state = State::Prompt;
    } else {
      // execute current line and move to the next one
      int linelen = strchr(currentScript, '\r') - currentScript;
      LineEditor.setText(currentScript, linelen);
      currentScript += linelen + 1;
      decode_command();
    }
  } else {
    // process commands from keyboard
    Terminal.write(">");
    state = State::PromptInput;
  }
}


void exe_promptInput()
{
  LineEditor.setText("");
  LineEditor.edit();
  decode_command();
}


void exe_scan()
{
  Terminal.write("Scanning...");
  Terminal.flush();
  fabgl::WiFiScanner scanner;
  int networksCount = scanner.scan(32) ? scanner.count() : 0;
  Terminal.printf("%d network(s) found\r\n", networksCount);
  if (networksCount) {
    Terminal.write   ("\e[90m #\e[4GSSID\e[45GRSSI\e[55GCh\e[60GEncryption\e[92m\r\n");
    for (int i = 0; i < networksCount; ++i)
      Terminal.printf("\e[93m %d\e[4G%s\e[93m\e[45G%d dBm\e[55G%d\e[60G%s\e[92m\r\n", i + 1, (char const *) scanner.get(i)->ssid, scanner.get(i)->rssi, scanner.get(i)->primary, fabgl::WiFiScanner::authModeStr(scanner.get(i)->authmode));
  }
  error = false;
  state = State::Prompt;
}


void exe_wifi()
{
  static const int MAX_SSID_SIZE = 32;
  static const int MAX_PSW_SIZE  = 63;
  char ssid[MAX_SSID_SIZE + 1];
  char psw[MAX_PSW_SIZE + 1] = {0};
  error = true;
  auto inputLine = LineEditor.get();
  bool newNetwork = sscanf(inputLine, "wifi %32s %63s", ssid, psw) >= 1;
  if (!newNetwork && !wifi.hasCredentials()) {
    Terminal.write("No saved network. Use: wifi SSID PASSWORD\r\n");
  } else {
    Terminal.write("Connecting WiFi...");
    Terminal.flush();
    if (newNetwork ? wifi.connect(ssid, psw) : wifi.connect()) {
      Terminal.printf("connected to %s, IP is %s\r\n", wifi.connection().SSID(), wifi.connection().IPString());
      error = false;
    } else {
      Terminal.write("failed!\r\n");
    }
  }
  state = State::Prompt;
}


// data received from the remote host: read in blocks, one byte at a time would be much slower
uint8_t telnetBuffer[512];
int     telnetLength   = 0;
int     telnetPosition = 0;


// returns number of bytes ready to be processed
int telnetAvailable()
{
  if (telnetPosition == telnetLength) {
    telnetPosition = 0;
    telnetLength   = client.available() ? client.read(telnetBuffer, sizeof(telnetBuffer)) : 0;
  }
  return telnetLength - telnetPosition;
}


int telnetWaitForChar()
{
  while (!telnetAvailable()) {
    if (!client.connected())
      return -1;
    vTaskDelay(1);
  }
  return telnetBuffer[telnetPosition++];
}


void exe_telnetInit()
{
  static const int MAX_HOST_SIZE = 32;
  char host[MAX_HOST_SIZE + 1];
  int port;
  error = true;
  auto inputLine = LineEditor.get();
  int pCount = sscanf(inputLine, "telnet %32s %d", host, &port);
  if (pCount > 0) {
    if (pCount == 1)
      port = 23;
    Terminal.printf("Trying %s...\r\n", host);
    if (client.connect(host, port)) {
      Terminal.printf("Connected to %s\r\n", host);
      telnetLength = telnetPosition = 0;
      error = false;
      state = State::Telnet;
    } else {
      Terminal.write("Unable to connect to remote host\r\n");
      state = State::Prompt;
    }
  } else {
    Terminal.write("Mistake\r\n");
    state = State::Prompt;
  }
}


void exe_telnet()
{
  // process data from remote host (up to 1024 codes at the time)
  for (int i = 0; i < 1024 && telnetAvailable() > 0; ++i) {
    // text up to the next command
    int len = 0;
    while (telnetPosition + len < telnetLength && telnetBuffer[telnetPosition + len] != 0xFF)
      ++len;
    if (len > 0) {
      Terminal.write(telnetBuffer + telnetPosition, len);
      telnetPosition += len;
      i += len - 1;
    } else {
      ++telnetPosition;
      // IAC (Interpret As Command)
      int cmd = telnetWaitForChar();
      if (cmd < 0xFA) {
        // connection closed, or command without option
        continue;
      } else if (cmd == 0xFF) {
        // character 0xFF
        Terminal.write((uint8_t) 0xFF);
        continue;
      }
      uint8_t opt = telnetWaitForChar();
      if (cmd == 0xFD && opt == 0x1F) {
        // DO WINDOWSIZE
        client.write("\xFF\xFB\x1F", 3); // IAC WILL WINDOWSIZE
        uint8_t columns = Terminal.getColumns();
        uint8_t rows    = Terminal.getRows();
        uint8_t size[9] = { 0xFF, 0xFA, 0x1F, 0, columns, 0, rows, 0xFF, 0xF0 };  // IAC SB WINDOWSIZE 0 columns 0 rows IAC SE
        client.write(size, sizeof(size));
      } else if (cmd == 0xFD && opt == 0x18) {
        // DO TERMINALTYPE
        client.write("\xFF\xFB\x18", 3); // IAC WILL TERMINALTYPE
      } else if (cmd == 0xFA && opt == 0x18) {
        // SB TERMINALTYPE
        telnetWaitForChar();  // bypass '1'
        telnetWaitForChar();  // bypass IAC
        telnetWaitForChar();  // bypass SE
        client.write("\xFF\xFA\x18\x00", 4);               // IAC SB TERMINALTYPE 0
        client.write(TERMINALTYPE, strlen(TERMINALTYPE));   // "...."
        client.write("\xFF\xF0", 2);                       // IAC SE
      } else {
        uint8_t pck[3] = {0xFF, 0, opt};
        if (cmd == 0xFD)  // DO -> WONT
          pck[1] = 0xFC;
        else if (cmd == 0xFB) // WILL -> DO
          pck[1] = 0xFD;
        client.write(pck, 3);
      }
    }
  }
  // process data from terminal (keyboard)
  while (Terminal.available()) {
    client.write( Terminal.read() );
  }
  // return to prompt?
  if (!client.connected() && !telnetAvailable()) {
    client.stop();
    state = State::Prompt;
  }
}


void exe_ping()
{
  char host[64];
  auto inputLine = LineEditor.get();
  int pcount = sscanf(inputLine, "ping %s", host);
  if (pcount > 0) {
    int sent = 0, recv = 0;
    fabgl::ICMP icmp;
    while (true) {

      // CTRL-C ?
      if (Terminal.available() && Terminal.read() == 0x03)
        break;

      int t = icmp.ping(host);
      if (t >= 0) {
        Terminal.printf("%d bytes from %s: icmp_seq=%d ttl=%d time=%.3f ms\r\n", icmp.receivedBytes(), icmp.hostIPString(), icmp.receivedSeq(), icmp.receivedTTL(), (double)t/1000.0);
        vTaskDelay(pdMS_TO_TICKS(1000));
        ++recv;
      } else if (t == -2) {
        Terminal.printf("Cannot resolve %s: Unknown host\r\n", host);
        break;
      } else {
        Terminal.printf("Request timeout for icmp_seq %d\r\n", icmp.receivedSeq());
      }
      ++sent;

    }
    if (sent > 0) {
      Terminal.printf("--- %s ping statistics ---\r\n", host);
      Terminal.printf("%d packets transmitted, %d packets received, %.1f%% packet loss\r\n", sent, recv, (double)(sent - recv) / sent * 100.0);
    }
  }
  state = State::Prompt;
}


void exe_keyb()
{
  // Bluetooth keyboards (no PS/2 ports) may connect at any moment
  if (!FABGL_HAS_PS2_PORTS || PS2Controller.keyboard()->isKeyboardAvailable()) {
    char layout[3];
    auto inputLine = LineEditor.get();
    if (sscanf(inputLine, "keyb %2s", layout) == 1) {
      if (strcasecmp(layout, "US") == 0)
        Terminal.keyboard()->setLayout(&fabgl::USLayout);
      else if (strcasecmp(layout, "UK") == 0)
        Terminal.keyboard()->setLayout(&fabgl::UKLayout);
      else if (strcasecmp(layout, "DE") == 0)
        Terminal.keyboard()->setLayout(&fabgl::GermanLayout);
      else if (strcasecmp(layout, "IT") == 0)
        Terminal.keyboard()->setLayout(&fabgl::ItalianLayout);
      else if (strcasecmp(layout, "ES") == 0)
        Terminal.keyboard()->setLayout(&fabgl::SpanishLayout);
      else if (strcasecmp(layout, "FR") == 0)
        Terminal.keyboard()->setLayout(&fabgl::FrenchLayout);
      else if (strcasecmp(layout, "BE") == 0)
        Terminal.keyboard()->setLayout(&fabgl::BelgianLayout);
      else if (strcasecmp(layout, "NO") == 0)
        Terminal.keyboard()->setLayout(&fabgl::NorwegianLayout);
      else {
        Terminal.printf("Error! Invalid keyboard layout.\r\n");
        state = State::Prompt;
        return;
      }
    }
    Terminal.printf("\r\nKeyboard layout is : \e[93m%s\e[92m\r\n\r\n", Terminal.keyboard()->getLayout()->desc);
  } else {
    Terminal.printf("No keyboard present\r\n");
  }
  state = State::Prompt;
}


void setup()
{

  PS2Controller.begin(PS2Preset::KeyboardPort0);

  DisplayController.begin();
  #if FABGL_HAS_VGA
  DisplayController.setResolution();
  Terminal.begin(&DisplayController);
  #else
  DisplayController.setResolution(nullptr);   // the whole panel
  Terminal.begin(&DisplayController);
  // the largest font with at least 80 columns and 25 rows
  if (DisplayController.getViewPortWidth() < 640)
    Terminal.loadFont(&fabgl::FONT_6x12);     // 480x320: 80x26
  else
    Terminal.loadFont(fabgl::getPresetFontInfo(DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(), 80, 25));
  #endif
  Terminal.connectLocally();      // to use Terminal.read(), available(), etc..
  //Terminal.setLogStream(Console);  // DEBUG ONLY (requires "fabgl::UARTStream Console; Console.begin();")

  Terminal.setBackgroundColor(Color::Black);
  Terminal.setForegroundColor(Color::BrightGreen);
  Terminal.clear();

  Terminal.enableCursor(true);

  #if !FABGL_HAS_VGA
  // telnet session: Home and End as expected from an xterm
  Terminal.onVirtualKey = [&](fabgl::VirtualKey * vk, bool down) {
    if (state == State::Telnet && (*vk == fabgl::VK_HOME || *vk == fabgl::VK_END)) {
      if (down)
        Terminal.localWrite(*vk == fabgl::VK_HOME ? "\eOH" : "\eOF");
      *vk = fabgl::VK_NONE;
    }
  };
  #endif

  currentScript = AUTOEXEC;
}


void loop()
{
  switch (state) {

    case State::Prompt:
      exe_prompt();
      break;

    case State::PromptInput:
      exe_promptInput();
      break;

    case State::Help:
      exe_help();
      break;

    case State::Info:
      exe_info();
      break;

    case State::Wifi:
      exe_wifi();
      break;

    case State::TelnetInit:
      exe_telnetInit();
      break;

    case State::Telnet:
      exe_telnet();
      break;

    case State::Scan:
      exe_scan();
      break;

    case State::Ping:
      exe_ping();
      break;

    case State::Reset:
      esp_restart();
      break;

    case State::Keyb:
      exe_keyb();
      break;

    case State::UnknownCommand:
      Terminal.write("\r\nMistake\r\n");
      state = State::Prompt;
      break;

    default:
      Terminal.write("\r\nNot Implemeted\r\n");
      state = State::Prompt;
      break;

  }
}


extern "C" void app_main()
{
  setup();
  while (true)
    loop();
}
