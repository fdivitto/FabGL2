Memory, performance and troubleshooting {#guide_tips}
=======================================

[TOC]

# Memory {#tips_memory}

The frame buffer is the largest memory user. It is allocated in internal RAM, split into several
blocks to make use of fragmented memory. While allocating it, FabGL always leaves at least
FABGLIB_MINFREELARGESTBLOCK bytes (40 KB) free for the application.

**If there is not enough memory, the viewport height is reduced instead of failing.** If the bottom of the screen
is missing, check `DisplayController.getViewPortHeight()` and, if needed:
- use a controller with fewer colors (fabgl::VGA16Controller instead of fabgl::VGAController, or VGA4/VGA2);
- use a lower resolution, or a smaller viewport (`viewPortWidth` and `viewPortHeight` parameters of setResolution());
- avoid double buffering;
- initialize WiFi and other memory-hungry components before the display, or lower their buffers.

WiFi and HTTPS also need a lot of internal RAM: a TLS handshake needs several tens of KB, and fails
with errors such as "Failed to allocate memory" or "PSA signature verification failed" when memory is short.
With a large frame buffer, reduce the memory used by TLS and WiFi in `sdkconfig.defaults`, as the
`FileBrowser` app does:

```
CONFIG_MBEDTLS_DYNAMIC_BUFFER=y
CONFIG_MBEDTLS_DYNAMIC_FREE_CONFIG_DATA=y
CONFIG_MBEDTLS_DYNAMIC_FREE_CA_CERT=y
CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM=4
CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM=16
CONFIG_ESP_WIFI_DYNAMIC_TX_BUFFER_NUM=16
CONFIG_ESP_WIFI_RX_BA_WIN=4
```

Use `heap_caps_get_free_size(MALLOC_CAP_8BIT)` and `heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)` to check
the available memory. PSRAM cannot hold the frame buffer, but applications can use it for their own data
(the `PCEmulator` app needs it).


# CPU cores and tasks {#tips_cores}

FabGL distributes its work on the two cores so that WiFi never delays the video signal:

| Work | Core |
|---|---|
| Video interrupt of the palette-based controllers and of fabgl::VGATextController | FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE: the core not used by WiFi (core 1) |
| Execution of the drawing primitives (palette-based controllers), sound interrupt | CoreUsage::quietCore() (core 0) |
| WiFi, and the lwIP TCP/IP task when `CONFIG_LWIP_TCPIP_TASK_AFFINITY_CPU0=y` | core 0 |

- The apps run `app_main()` on CPU 1 (`CONFIG_ESP_MAIN_TASK_AFFINITY_CPU1=y`): it shares that core with the video
  interrupt, which preempts it, and stays away from WiFi, the network stack, the drawing task and the sound interrupt
  on core 0. Long operations that would slow the user interface (downloads, TLS handshakes, SD card writes) go in a
  separate task on CoreUsage::quietCore().
- Long-running loops that never block can trigger the task watchdog: insert a `vTaskDelay()` or disable the idle
  task check on the busy core (`CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1=n`, as in the apps).
- Drawing, GUI and terminal calls should come from one task (see @ref canvas_queue). Use uiApp::postEvent() to
  communicate with a GUI from other tasks.


# WiFi and downloads {#tips_network}

The network helpers are in `network/netutils.h` and `network/downloader.h` (not included by `fabgl.h`).
fabgl::WiFiManager keeps the network name and the password in NVS and connects with them. The credentials are in a
namespace shared by all the applications ("wifi", see WiFiManager::Namespace): a network configured in one app is used
by all the others written later to the same board, as long as the flash is not erased and the NVS partition stays at the
same place (offset 0x9000, size 0x6000 in every app and in the default partition tables of ESP-IDF).
check() asks the user to configure the network when needed, configure() shows the networks found and asks for the
password. Both have an InputBox version and a uiApp version (styled by uiAppProps::dialogStyleClasses).
fabgl::Downloader downloads a file to the SD card or SPIFFS: the transfer runs on CoreUsage::quietCore(), the data goes
to `<file>.part` (renamed when complete, resumed after a failure, an abort or a reset), stalled or dropped connections
are reopened with HTTP Range, the free space is checked and an SD card that stops answering is remounted.

```cpp
#include "network/downloader.h"

fabgl::WiFiManager wifi;
if (wifi.check(&ibox)) {                     // connect, or ask to configure the network
  fabgl::Downloader downloader;
  downloader.download(&ibox, "https://www.fabglib.org/downloads/hd8_FREEDOS.img", "/SD/hd8_FREEDOS.img");
  wifi.disconnect();
}
```

An application that kept the credentials in its own fabgl::Preferences (FabGL 2.1) passes them to the constructor: they
are moved to the shared namespace. `wifi.connect(SSID, password)` connects to another network without dialogs and saves
it when the connection succeeds.

Inside a uiApp use `wifi.check(app)` and `downloader.download(app, URL, path)` (modal progress window with an Abort
button). Without a dialog, download(URL, path) blocks and calls Downloader::onProgress. Big HTTPS downloads need the
mbedTLS and WiFi memory settings of @ref app_PCEmulator (its `sdkconfig.defaults`). See @ref app_PCEmulator,
@ref app_VIC20 and @ref app_FileBrowser.

fabgl::WebServer (`network/webserver.h`) is a minimal HTTP server polled by the application: waitRequest() accepts a
connection and reads the request (method, path, query, headers, body), param() gives the URL-decoded parameters of
the query string and of POST forms, respond() / respondData() / respondFile() answer and close the connection. One
request at a time; a request not answered gets "404 Not Found". FabBASIC uses it for its `WEB...` commands.

fabgl::MQTTClient (`network/mqttclient.h`) is a minimal MQTT 3.1.1 client (plain TCP, no TLS), also polled: connect()
to a broker (client ID, user, password, last will with setWill()), publish() with QoS 0 or 1, subscribe() with the
wildcards `+` and `#`, receive() waits for a message (topic(), payload(), retained()). service() reads the incoming
packets and keeps the connection alive: call it (or receive()) often. FabBASIC uses it for its `MQTT...` commands.

```cpp
#include "network/mqttclient.h"

fabgl::MQTTClient mqtt;
if (mqtt.connect("test.mosquitto.org")) {
  mqtt.subscribe("fabgl/demo/#");
  mqtt.publish("fabgl/demo/hello", "Hello", 5);
  while (true) {
    if (mqtt.receive(100))
      printf("%s = %s\n", mqtt.topic(), mqtt.payload());
  }
}
```

fabgl::LLMClient (`network/llmclient.h`) talks to a large language model on a server with the OpenAI API (Ollama,
llama.cpp, LM Studio, OpenAI...), HTTP or HTTPS: setServer(), setModel(), setKey(), setSystemPrompt(), setOption() for the
parameters of the API. ask() sends a question, receive() waits for the next piece of the answer (streaming), also polled;
with setShowThinking() it gives the reasoning too (thinking() tells which one text() is).
The conversation is kept and sent again at every question, up to setHistorySize() bytes. The texts are UTF-8:
fabgl::utf8ToCodePage() and fabgl::codePageToUTF8() convert them for the FabGL fonts. FabBASIC uses it for its `LLM...`
commands. Other web services can be reached with fabgl::HTTPRequest::beginPOST().

```cpp
#include "network/llmclient.h"

fabgl::LLMClient llm;
llm.setServer("192.168.1.10");                // Ollama: http://192.168.1.10:11434/v1
llm.setModel("llama3.2");
llm.setOption("temperature", "0.5");          // JSON value
if (llm.ask("Why is the sky blue?"))
  while (llm.receive())
    printf("%s", llm.text());                 // a piece of the answer
if (llm.lastError()[0])
  printf("Error: %s\n", llm.lastError());
```

```cpp
#include "network/webserver.h"

fabgl::WebServer server;
server.begin(80);                             // after the WiFi connection
while (true) {
  if (server.waitRequest(100)) {
    if (strcmp(server.path(), "/") == 0)
      server.respond("<h1>Hello from FabGL</h1>");
    else if (strcmp(server.path(), "/led") == 0) {
      gpio_set_level(GPIO_NUM_2, atoi(server.param("on")));
      server.respond("OK", 200, "text/plain");
    }
  }
}
```


# Settings and presets in flash {#tips_presets}

fabgl::Preferences stores values in an NVS namespace (it replaces the Arduino class of the same name).
fabgl::PresetBank stores an array of fixed size records (sound presets, patterns...) that replace factory
defaults: load() fills the array with the factory records and replaces the ones saved by the user, save() stores
one record, restore() goes back to the saved (or factory) version, clear() erases the namespace.

```cpp
struct Preset { char name[16]; uint8_t wave, cutoff, resonance; };
Preset presets[64];
fabgl::PresetBank bank("synth", 2, presets, sizeof(Preset), 64, FactoryPresets);

bank.acceptVersion(1, PRESET_V1_SIZE);    // records saved by an older layout (shorter)
bank.onLoad = [&](int index, int version) { presets[index].name[15] = 0; };
bank.load();
...
bank.save(current);                       // after the user saved a preset
```

The records must be trivially copyable. Change the version when their layout changes: records of a version not
accepted are ignored (the factory ones are used), and the next save() rewrites the accepted older records in the
current layout. Without a factory array, onFactory fills a record (patterns built from text). See @ref app_Synth
and @ref app_DrumMachine.


# Troubleshooting {#tips_troubleshooting}

| Symptom | Things to check |
|---|---|
| No image or "out of range" on the monitor | Try another modeline (`VGA_640x480_60Hz` is accepted by almost every monitor); check the HSync and VSync GPIOs |
| Image shifted or cut on one side | Adjust it with moveScreen() and shrinkScreen(), or use `ModelineStudio` |
| Lower part of the screen missing | Not enough memory: see @ref tips_memory |
| Flickering | Drawing outside the vertical retrace (enableBackgroundPrimitiveExecution(false)), too many or too large sprites, or WiFi on the video core |
| Keyboard or mouse not responding | `CONFIG_ULP_COPROC_ENABLED`, `CONFIG_ULP_COPROC_TYPE_FSM` and `CONFIG_ULP_COPROC_RESERVE_MEM` (>= 2112) must be set; check the PS2Preset and the GPIOs; check isKeyboardAvailable() / isMouseAvailable() |
| No keys from getNextVirtualKey() | PS2Controller must be started with KbdMode::CreateVirtualKeysQueue (the default) |
| No sound | Call play(true) or use playSound(); enable the waveform generators; check the GPIO (25 for DAC) and the volume |
| Characters lost in the serial terminal | Increase Terminal::inputQueueSize and enable flow control |


# Porting from FabGL 1.x {#tips_porting}

FabGL2 no longer supports Arduino. The [migration guide](../MIGRATION.md) lists the changed APIs and
the replacements for Arduino classes (Preferences, Serial, WiFi, HTTP).
