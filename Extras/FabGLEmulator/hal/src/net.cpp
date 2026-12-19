// FabGL Emulator - network.
//
// WiFi is simulated: a scan finds one access point ("FabGL Emulator") and a connection to any SSID with any password
// succeeds at once, with the IP address of the Mac. Sockets (lwIP API) are the sockets of the Mac.
// esp_http_client is implemented with libcurl (TLS with the certificates of the system), ping with an unprivileged
// ICMP socket, SNTP does nothing (the clock of the Mac is already set).

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <curl/curl.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "ping/ping_sock.h"
#include "mbedtls/platform.h"

#include "emu_internal.h"


///////////////////////////////////////////////////////////////////////////////////////////////////
// events (default loop: a host thread running the handlers in order)

esp_event_base_t const WIFI_EVENT = "WIFI_EVENT";
esp_event_base_t const IP_EVENT   = "IP_EVENT";

namespace {

struct Handler {
  esp_event_base_t    base;
  int32_t             id;
  esp_event_handler_t handler;
  void *              arg;
  int                 instanceID;
};

struct PostedEvent {
  esp_event_base_t     base;
  int32_t              id;
  std::vector<uint8_t> data;
};

std::mutex               s_eventMutex;
std::condition_variable  s_eventCV;
std::vector<Handler>     s_handlers;
std::deque<PostedEvent>  s_events;
bool                     s_eventLoop = false;
int                      s_nextInstance = 1;


void eventThread()
{
  pthread_setname_np("emu sys_evt");
  emu_setThreadCore(0);
  while (true) {
    PostedEvent ev;
    std::vector<Handler> handlers;
    {
      std::unique_lock<std::mutex> lock(s_eventMutex);
      s_eventCV.wait(lock, [] { return !s_events.empty(); });
      ev = std::move(s_events.front());
      s_events.pop_front();
      handlers = s_handlers;
    }
    for (auto const & h : handlers)
      if ((h.base == ESP_EVENT_ANY_BASE || h.base == ev.base) && (h.id == ESP_EVENT_ANY_ID || h.id == ev.id))
        h.handler(h.arg, ev.base, ev.id, ev.data.empty() ? nullptr : ev.data.data());
  }
}

} // anonymous namespace


esp_err_t esp_event_loop_create_default(void)
{
  std::lock_guard<std::mutex> lock(s_eventMutex);
  if (s_eventLoop)
    return ESP_ERR_INVALID_STATE;
  s_eventLoop = true;
  static bool threadStarted = false;
  if (!threadStarted) {
    threadStarted = true;
    std::thread(eventThread).detach();
  }
  return ESP_OK;
}


esp_err_t esp_event_loop_delete_default(void)
{
  std::lock_guard<std::mutex> lock(s_eventMutex);
  s_eventLoop = false;
  return ESP_OK;
}


esp_err_t esp_event_handler_register(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler, void * event_handler_arg)
{
  std::lock_guard<std::mutex> lock(s_eventMutex);
  s_handlers.push_back({ event_base, event_id, event_handler, event_handler_arg, 0 });
  return ESP_OK;
}


esp_err_t esp_event_handler_unregister(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler)
{
  std::lock_guard<std::mutex> lock(s_eventMutex);
  for (auto it = s_handlers.begin(); it != s_handlers.end(); ++it)
    if (it->base == event_base && it->id == event_id && it->handler == event_handler && it->instanceID == 0) {
      s_handlers.erase(it);
      break;
    }
  return ESP_OK;
}


esp_err_t esp_event_handler_instance_register(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler, void * event_handler_arg, esp_event_handler_instance_t * instance)
{
  std::lock_guard<std::mutex> lock(s_eventMutex);
  int id = s_nextInstance++;
  s_handlers.push_back({ event_base, event_id, event_handler, event_handler_arg, id });
  if (instance)
    *instance = (esp_event_handler_instance_t) (intptr_t) id;
  return ESP_OK;
}


esp_err_t esp_event_handler_instance_unregister(esp_event_base_t event_base, int32_t event_id, esp_event_handler_instance_t instance)
{
  std::lock_guard<std::mutex> lock(s_eventMutex);
  int id = (int) (intptr_t) instance;
  for (auto it = s_handlers.begin(); it != s_handlers.end(); ++it)
    if (it->instanceID == id) {
      s_handlers.erase(it);
      break;
    }
  return ESP_OK;
}


esp_err_t esp_event_post(esp_event_base_t event_base, int32_t event_id, const void * event_data, size_t event_data_size, TickType_t ticks_to_wait)
{
  {
    std::lock_guard<std::mutex> lock(s_eventMutex);
    if (!s_eventLoop)
      return ESP_ERR_INVALID_STATE;
    PostedEvent ev { event_base, event_id, { } };
    if (event_data && event_data_size)
      ev.data.assign((uint8_t const *) event_data, (uint8_t const *) event_data + event_data_size);
    s_events.push_back(std::move(ev));
  }
  s_eventCV.notify_all();
  return ESP_OK;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// netif

struct esp_netif_obj {
  int dummy;
};

static esp_netif_obj s_netif;


// IPv4 address of the Mac (first active interface that is not the loopback)
static void hostIPInfo(esp_netif_ip_info_t * info)
{
  memset(info, 0, sizeof(*info));
  info->ip.addr      = ESP_IP4TOADDR(192, 168, 1, 100);
  info->netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);
  info->gw.addr      = ESP_IP4TOADDR(192, 168, 1, 1);
  ifaddrs * list;
  if (getifaddrs(&list) != 0)
    return;
  for (auto a = list; a; a = a->ifa_next) {
    if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || (a->ifa_flags & IFF_LOOPBACK) || !(a->ifa_flags & IFF_UP))
      continue;
    info->ip.addr = ((sockaddr_in *) a->ifa_addr)->sin_addr.s_addr;
    if (a->ifa_netmask)
      info->netmask.addr = ((sockaddr_in *) a->ifa_netmask)->sin_addr.s_addr;
    info->gw.addr = (info->ip.addr & info->netmask.addr) | htonl(1);
    break;
  }
  freeifaddrs(list);
}


esp_err_t     esp_netif_init(void)                                            { return ESP_OK; }
esp_err_t     esp_netif_deinit(void)                                          { return ESP_OK; }
esp_netif_t * esp_netif_new(const esp_netif_config_t *)                      { return &s_netif; }
void          esp_netif_destroy(esp_netif_t *)                                { }
esp_netif_t * esp_netif_create_default_wifi_sta(void)                         { return &s_netif; }
esp_err_t     esp_netif_attach_wifi_station(esp_netif_t *)                    { return ESP_OK; }
esp_err_t     esp_netif_set_hostname(esp_netif_t *, const char *)             { return ESP_OK; }

esp_err_t esp_netif_get_ip_info(esp_netif_t * esp_netif, esp_netif_ip_info_t * ip_info)
{
  hostIPInfo(ip_info);
  return ESP_OK;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// WiFi

static char const * EMU_AP_SSID = "FabGL Emulator";

static wifi_mode_t   s_wifiMode = WIFI_MODE_NULL;
static wifi_config_t s_wifiConfig;
static bool          s_wifiStarted   = false;
static bool          s_wifiConnected = false;
static wifi_ps_type_t s_ps = WIFI_PS_MIN_MODEM;
static bool          s_scanDone = false;


esp_err_t esp_wifi_init(const wifi_init_config_t * config)          { return ESP_OK; }
esp_err_t esp_wifi_deinit(void)                                     { s_wifiStarted = s_wifiConnected = false; return ESP_OK; }
esp_err_t esp_wifi_set_mode(wifi_mode_t mode)                       { s_wifiMode = mode; return ESP_OK; }
esp_err_t esp_wifi_get_mode(wifi_mode_t * mode)                     { *mode = s_wifiMode; return ESP_OK; }
esp_err_t esp_wifi_set_storage(wifi_storage_t storage)              { return ESP_OK; }
esp_err_t esp_wifi_set_ps(wifi_ps_type_t type)                      { s_ps = type; return ESP_OK; }
esp_err_t esp_wifi_get_ps(wifi_ps_type_t * type)                    { *type = s_ps; return ESP_OK; }
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void)              { return ESP_OK; }
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(void *)   { return ESP_OK; }


esp_err_t esp_wifi_set_config(wifi_interface_t interface, wifi_config_t * conf)
{
  s_wifiConfig = *conf;
  return ESP_OK;
}


esp_err_t esp_wifi_get_config(wifi_interface_t interface, wifi_config_t * conf)
{
  *conf = s_wifiConfig;
  return ESP_OK;
}


esp_err_t esp_wifi_start(void)
{
  s_wifiStarted = true;
  esp_event_post(WIFI_EVENT, WIFI_EVENT_STA_START, nullptr, 0, 0);
  return ESP_OK;
}


esp_err_t esp_wifi_stop(void)
{
  if (s_wifiConnected) {
    s_wifiConnected = false;
    emu_setStatus(emulink::STATUS_WIFI, false);
  }
  s_wifiStarted = false;
  esp_event_post(WIFI_EVENT, WIFI_EVENT_STA_STOP, nullptr, 0, 0);
  return ESP_OK;
}


esp_err_t esp_wifi_connect(void)
{
  if (!s_wifiStarted)
    return ESP_ERR_WIFI_NOT_STARTED;
  s_wifiConnected = true;
  emu_setStatus(emulink::STATUS_WIFI, true);
  esp_event_post(WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, nullptr, 0, 0);
  ip_event_got_ip_t ev = { };
  ev.esp_netif = &s_netif;
  hostIPInfo(&ev.ip_info);
  ev.ip_changed = true;
  esp_event_post(IP_EVENT, IP_EVENT_STA_GOT_IP, &ev, sizeof(ev), 0);
  return ESP_OK;
}


esp_err_t esp_wifi_disconnect(void)
{
  if (s_wifiConnected) {
    s_wifiConnected = false;
    emu_setStatus(emulink::STATUS_WIFI, false);
    wifi_event_sta_disconnected_t ev = { };
    ev.reason = 8;  // WIFI_REASON_ASSOC_LEAVE
    esp_event_post(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &ev, sizeof(ev), 0);
  }
  return ESP_OK;
}


static void fillAPRecord(wifi_ap_record_t * r, char const * ssid)
{
  memset(r, 0, sizeof(*r));
  static uint8_t const bssid[6] = { 0x02, 0xFA, 0xB6, 0x10, 0x00, 0x01 };
  memcpy(r->bssid, bssid, 6);
  strlcpy((char *) r->ssid, ssid, sizeof(r->ssid));
  r->primary  = 6;
  r->rssi     = -42;
  r->authmode = WIFI_AUTH_WPA2_PSK;
  r->pairwise_cipher = r->group_cipher = WIFI_CIPHER_TYPE_CCMP;
  r->phy_11b = r->phy_11g = r->phy_11n = 1;
}


esp_err_t esp_wifi_scan_start(const wifi_scan_config_t * config, bool block)
{
  if (!s_wifiStarted)
    return ESP_ERR_WIFI_NOT_STARTED;
  if (block)
    vTaskDelay(pdMS_TO_TICKS(300));
  s_scanDone = true;
  esp_event_post(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, nullptr, 0, 0);
  return ESP_OK;
}


esp_err_t esp_wifi_scan_get_ap_num(uint16_t * number)
{
  *number = s_scanDone ? 1 : 0;
  return ESP_OK;
}


esp_err_t esp_wifi_scan_get_ap_records(uint16_t * number, wifi_ap_record_t * ap_records)
{
  if (!s_scanDone || *number == 0) {
    *number = 0;
    return ESP_OK;
  }
  fillAPRecord(&ap_records[0], EMU_AP_SSID);
  *number = 1;
  s_scanDone = false;
  return ESP_OK;
}


esp_err_t esp_wifi_clear_ap_list(void)
{
  s_scanDone = false;
  return ESP_OK;
}


esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t * ap_info)
{
  if (!s_wifiConnected)
    return ESP_ERR_WIFI_NOT_CONNECT;
  fillAPRecord(ap_info, s_wifiConfig.sta.ssid[0] ? (char const *) s_wifiConfig.sta.ssid : EMU_AP_SSID);
  return ESP_OK;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// HTTP client

struct esp_http_client {
  esp_http_client_config_t  config;
  std::string               url;
  std::vector<std::string>  headers;          // "Key: value"
  esp_http_client_method_t  method = HTTP_METHOD_GET;

  CURL *                    curl  = nullptr;
  CURLM *                   multi = nullptr;  // streaming mode (open/read)
  curl_slist *              headerList = nullptr;
  int                       status = 0;
  bool                      headersDone = false;
  bool                      finished = false;
  CURLcode                  result = CURLE_OK;
  int64_t                   contentLength = -1;
  int64_t                   headerContentLength = -1;   // from the Content-Length header
  int64_t                   received = 0;
  std::deque<char>          body;
  bool                      streaming = false;
  std::string               postData;
  int                       writeLen = 0;     // length of the body given to open()
};


static void ensureCurl()
{
  static std::once_flag once;
  std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}


static void sendEvent(esp_http_client * c, esp_http_client_event_id_t id, void * data = nullptr, int len = 0, char * key = nullptr, char * value = nullptr)
{
  if (!c->config.event_handler)
    return;
  esp_http_client_event_t ev = { };
  ev.event_id     = id;
  ev.client       = c;
  ev.data         = data;
  ev.data_len     = len;
  ev.user_data    = c->config.user_data;
  ev.header_key   = key;
  ev.header_value = value;
  c->config.event_handler(&ev);
}


static size_t headerCallback(char * buffer, size_t size, size_t nitems, void * userdata)
{
  auto c = (esp_http_client *) userdata;
  size_t len = size * nitems;
  std::string line(buffer, len);
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
    line.pop_back();
  if (line.compare(0, 5, "HTTP/") == 0) {
    // status line of a new response (also after a redirect)
    c->headersDone = false;
    c->status = 0;
    c->headerContentLength = -1;
    auto sp = line.find(' ');
    if (sp != std::string::npos)
      c->status = atoi(line.c_str() + sp + 1);
  } else if (line.empty()) {
    // end of headers: the final response unless it is a redirect that curl follows or an interim (1xx)
    bool redirect = (c->status >= 300 && c->status < 400) && !c->config.disable_auto_redirect;
    if (c->status >= 200 && !redirect) {
      c->headersDone = true;
      curl_off_t cl = -1;
      curl_easy_getinfo(c->curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &cl);
      c->contentLength = cl >= 0 ? cl : c->headerContentLength;
    }
  } else {
    auto colon = line.find(':');
    if (colon != std::string::npos) {
      std::string key = line.substr(0, colon);
      std::string value = line.substr(colon + 1);
      while (!value.empty() && value.front() == ' ')
        value.erase(0, 1);
      // with HTTP/2 curl may not report the length yet at the end of the headers
      if (strcasecmp(key.c_str(), "content-length") == 0)
        c->headerContentLength = strtoll(value.c_str(), nullptr, 10);
      sendEvent(c, HTTP_EVENT_ON_HEADER, nullptr, 0, key.data(), value.data());
    }
  }
  return len;
}


static size_t writeCallback(char * ptr, size_t size, size_t nmemb, void * userdata)
{
  auto c = (esp_http_client *) userdata;
  size_t len = size * nmemb;
  if (c->streaming)
    c->body.insert(c->body.end(), ptr, ptr + len);
  else
    sendEvent(c, HTTP_EVENT_ON_DATA, ptr, len);
  return len;
}


static void setupEasy(esp_http_client * c)
{
  ensureCurl();
  if (c->curl)
    curl_easy_reset(c->curl);
  else
    c->curl = curl_easy_init();
  auto curl = c->curl;
  curl_easy_setopt(curl, CURLOPT_URL, c->url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, c->config.disable_auto_redirect ? 0L : 1L);
  curl_easy_setopt(curl, CURLOPT_MAXREDIRS, (long) (c->config.max_redirection_count ? c->config.max_redirection_count : 10));
  curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, headerCallback);
  curl_easy_setopt(curl, CURLOPT_HEADERDATA, c);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, c);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "ESP32 HTTP Client/1.0");
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  int timeoutMS = c->config.timeout_ms > 0 ? c->config.timeout_ms : 5000;
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long) timeoutMS);
  // a stall longer than the timeout fails the transfer (like esp_http_client_read() returning an error)
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, (long) std::max(1, timeoutMS / 1000));
  if (c->headerList) {
    curl_slist_free_all(c->headerList);
    c->headerList = nullptr;
  }
  for (auto const & h : c->headers)
    c->headerList = curl_slist_append(c->headerList, h.c_str());
  if (c->headerList)
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, c->headerList);
  switch (c->method) {
    case HTTP_METHOD_HEAD:
      curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
      break;
    case HTTP_METHOD_POST:
      curl_easy_setopt(curl, CURLOPT_POST, 1L);
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, c->postData.c_str());
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long) c->postData.size());
      break;
    case HTTP_METHOD_PUT:
    case HTTP_METHOD_PATCH:
    case HTTP_METHOD_DELETE:
      curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, c->method == HTTP_METHOD_PUT ? "PUT" : c->method == HTTP_METHOD_PATCH ? "PATCH" : "DELETE");
      break;
    default:
      break;
  }
  c->status        = 0;
  c->headersDone   = false;
  c->finished      = false;
  c->result        = CURLE_OK;
  c->contentLength = -1;
  c->headerContentLength = -1;
  c->received      = 0;
  c->body.clear();
}


static void stopMulti(esp_http_client * c)
{
  if (c->multi) {
    curl_multi_remove_handle(c->multi, c->curl);
    curl_multi_cleanup(c->multi);
    c->multi = nullptr;
  }
  c->streaming = false;
}


// runs the transfer until "cond" or the end; false on a stall longer than timeOutMS
static bool pump(esp_http_client * c, std::function<bool()> cond, int timeOutMS)
{
  auto start = std::chrono::steady_clock::now();
  while (!cond() && !c->finished) {
    int running = 0;
    curl_multi_perform(c->multi, &running);
    int msgs;
    while (auto m = curl_multi_info_read(c->multi, &msgs))
      if (m->msg == CURLMSG_DONE) {
        c->finished = true;
        c->result   = m->data.result;
      }
    if (cond() || c->finished)
      break;
    curl_multi_poll(c->multi, nullptr, 0, 50, nullptr);
    if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(timeOutMS))
      return false;
  }
  return true;
}


esp_err_t esp_crt_bundle_attach(void * conf)
{
  return ESP_OK;
}


esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t * config)
{
  auto c = new esp_http_client;
  c->config = *config;
  c->config.event_handler = config->event_handler;
  c->url    = config->url ? config->url : "";
  c->method = config->method;
  return c;
}


esp_err_t esp_http_client_set_url(esp_http_client_handle_t client, const char * url)
{
  client->url = url;
  return ESP_OK;
}


esp_err_t esp_http_client_delete_header(esp_http_client_handle_t client, const char * key)
{
  std::string prefix = std::string(key) + ":";
  for (auto it = client->headers.begin(); it != client->headers.end(); ++it)
    if (strncasecmp(it->c_str(), prefix.c_str(), prefix.size()) == 0) {
      client->headers.erase(it);
      break;
    }
  return ESP_OK;
}


esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char * key, const char * value)
{
  esp_http_client_delete_header(client, key);
  client->headers.push_back(std::string(key) + ": " + value);
  return ESP_OK;
}


esp_err_t esp_http_client_set_timeout_ms(esp_http_client_handle_t client, int timeout_ms)
{
  client->config.timeout_ms = timeout_ms;
  return ESP_OK;
}


esp_err_t esp_http_client_set_method(esp_http_client_handle_t client, esp_http_client_method_t method)
{
  client->method = method;
  return ESP_OK;
}


esp_err_t esp_http_client_perform(esp_http_client_handle_t client)
{
  stopMulti(client);
  setupEasy(client);
  sendEvent(client, HTTP_EVENT_ON_CONNECTED);
  client->result = curl_easy_perform(client->curl);
  if (client->result != CURLE_OK) {
    ESP_LOGW("emu", "HTTP %s: %s", client->url.c_str(), curl_easy_strerror(client->result));
    sendEvent(client, HTTP_EVENT_ERROR);
    sendEvent(client, HTTP_EVENT_DISCONNECTED);
    return ESP_FAIL;
  }
  long code = 0;
  curl_easy_getinfo(client->curl, CURLINFO_RESPONSE_CODE, &code);
  client->status = code;
  sendEvent(client, HTTP_EVENT_ON_FINISH);
  sendEvent(client, HTTP_EVENT_DISCONNECTED);
  return ESP_OK;
}


// starts the streaming transfer of open() (with a body: called when esp_http_client_write() has given all of it)
static void startMulti(esp_http_client * client)
{
  setupEasy(client);
  if (client->method == HTTP_METHOD_POST) {
    // the caller decides how long to wait for the answer (esp_http_client_set_timeout_ms())
    curl_easy_setopt(client->curl, CURLOPT_LOW_SPEED_LIMIT, 0L);
    curl_easy_setopt(client->curl, CURLOPT_LOW_SPEED_TIME, 0L);
  }
  client->streaming = true;
  client->multi = curl_multi_init();
  curl_multi_add_handle(client->multi, client->curl);
}


esp_err_t esp_http_client_open(esp_http_client_handle_t client, int write_len)
{
  stopMulti(client);
  client->postData.clear();
  client->writeLen = write_len;
  if (write_len > 0)
    return ESP_OK;
  startMulti(client);
  // wait for the connection (or a failure)
  int timeoutMS = client->config.timeout_ms > 0 ? client->config.timeout_ms : 5000;
  pump(client, [&] { return client->headersDone || client->status != 0; }, timeoutMS);
  if (client->finished && client->result != CURLE_OK) {
    ESP_LOGW("emu", "HTTP %s: %s", client->url.c_str(), curl_easy_strerror(client->result));
    stopMulti(client);
    return ESP_FAIL;
  }
  return ESP_OK;
}


int64_t esp_http_client_fetch_headers(esp_http_client_handle_t client)
{
  if (!client->multi)
    return ESP_FAIL;
  int timeoutMS = client->config.timeout_ms > 0 ? client->config.timeout_ms : 5000;
  if (!pump(client, [&] { return client->headersDone; }, timeoutMS))
    return -ESP_ERR_HTTP_EAGAIN;
  if (!client->headersDone) {
    if (client->result != CURLE_OK)
      return ESP_FAIL;
    // finished without body (e.g. HEAD)
    long code = 0;
    curl_easy_getinfo(client->curl, CURLINFO_RESPONSE_CODE, &code);
    client->status = code;
  }
  return client->contentLength >= 0 ? client->contentLength : 0;
}


int esp_http_client_read(esp_http_client_handle_t client, char * buffer, int len)
{
  if (!client->multi)
    return client->body.empty() ? 0 : -1;
  int timeoutMS = client->config.timeout_ms > 0 ? client->config.timeout_ms : 5000;
  pump(client, [&] { return !client->body.empty(); }, timeoutMS);
  if (client->body.empty()) {
    if (client->finished)
      return client->result == CURLE_OK ? 0 : -1;
    return -ESP_ERR_HTTP_EAGAIN;  // stall
  }
  int n = std::min<int>(len, client->body.size());
  std::copy(client->body.begin(), client->body.begin() + n, buffer);
  client->body.erase(client->body.begin(), client->body.begin() + n);
  client->received += n;
  return n;
}


int esp_http_client_write(esp_http_client_handle_t client, const char * buffer, int len)
{
  client->postData.append(buffer, len);
  if (!client->multi && client->writeLen > 0 && (int) client->postData.size() >= client->writeLen)
    startMulti(client);
  return len;
}


int esp_http_client_get_status_code(esp_http_client_handle_t client)
{
  return client->status;
}


int64_t esp_http_client_get_content_length(esp_http_client_handle_t client)
{
  return client->contentLength;
}


// curl follows the redirects by itself: when they are disabled the next open() goes to the Location
esp_err_t esp_http_client_set_redirection(esp_http_client_handle_t client)
{
  char * location = nullptr;
  if (client->curl && curl_easy_getinfo(client->curl, CURLINFO_REDIRECT_URL, &location) == CURLE_OK && location)
    client->url = location;
  return ESP_OK;
}


esp_err_t esp_http_client_close(esp_http_client_handle_t client)
{
  stopMulti(client);
  client->body.clear();
  return ESP_OK;
}


esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client)
{
  stopMulti(client);
  if (client->headerList)
    curl_slist_free_all(client->headerList);
  if (client->curl)
    curl_easy_cleanup(client->curl);
  delete client;
  return ESP_OK;
}


bool esp_http_client_is_complete_data_received(esp_http_client_handle_t client)
{
  if (client->contentLength >= 0)
    return client->received >= client->contentLength;
  return client->finished && client->body.empty();
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// ping (unprivileged ICMP socket of macOS)

namespace {

struct PingSession {
  esp_ping_config_t    config;
  esp_ping_callbacks_t cbs;
  std::thread          thread;
  std::atomic<bool>    stop { false };
  uint16_t             seqno = 0;
  uint8_t              ttl = 0;
  uint32_t             size = 0;
  uint32_t             timegap = 0;
  uint32_t             transmitted = 0;
  uint32_t             received = 0;
  uint32_t             totalTime = 0;
};


uint16_t checksum(uint8_t const * data, int len)
{
  uint32_t sum = 0;
  for (int i = 0; i + 1 < len; i += 2)
    sum += (data[i] << 8) | data[i + 1];
  if (len & 1)
    sum += data[len - 1] << 8;
  while (sum >> 16)
    sum = (sum & 0xffff) + (sum >> 16);
  return ~sum;
}


void pingThread(PingSession * s)
{
  pthread_setname_np("emu ping");
  emu_setThreadCore(0);
  int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
  sockaddr_in dest = { };
  dest.sin_len    = sizeof(dest);
  dest.sin_family = AF_INET;
  dest.sin_addr.s_addr = s->config.target_addr.u_addr.ip4.addr;
  int ttl = s->config.ttl;
  if (sock >= 0)
    setsockopt(sock, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl));
  int on = 1;
  if (sock >= 0)
    setsockopt(sock, IPPROTO_IP, IP_RECVTTL, &on, sizeof(on));
  uint16_t ident = getpid() & 0xffff;
  for (uint32_t i = 0; !s->stop && (s->config.count == 0 || i < s->config.count); ++i) {
    std::vector<uint8_t> pkt(8 + s->config.data_size);
    ++s->seqno;
    pkt[0] = ICMP_ECHO;
    pkt[4] = ident >> 8;
    pkt[5] = ident & 0xff;
    pkt[6] = s->seqno >> 8;
    pkt[7] = s->seqno & 0xff;
    for (size_t j = 8; j < pkt.size(); ++j)
      pkt[j] = j;
    uint16_t ck = checksum(pkt.data(), pkt.size());
    pkt[2] = ck >> 8;
    pkt[3] = ck & 0xff;
    auto t0 = std::chrono::steady_clock::now();
    bool ok = false;
    ++s->transmitted;
    if (sock >= 0 && sendto(sock, pkt.data(), pkt.size(), 0, (sockaddr *) &dest, sizeof(dest)) > 0) {
      while (!s->stop) {
        int remaining = s->config.timeout_ms - (int) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        if (remaining <= 0)
          break;
        timeval tv = { remaining / 1000, (remaining % 1000) * 1000 };
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        uint8_t buf[1500];
        char ctrl[64];
        iovec iov = { buf, sizeof(buf) };
        msghdr msg = { };
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = ctrl;
        msg.msg_controllen = sizeof(ctrl);
        auto n = recvmsg(sock, &msg, 0);
        if (n <= 0)
          break;
        // macOS returns the IP header on ICMP datagram sockets
        int off = 0;
        if (n >= 20 && (buf[0] >> 4) == 4) {
          off = (buf[0] & 0x0f) * 4;
          s->ttl = buf[8];
        }
        if (n - off < 8 || buf[off] != ICMP_ECHOREPLY)
          continue;
        uint16_t seq = (buf[off + 6] << 8) | buf[off + 7];
        if (seq != s->seqno)
          continue;
        s->size    = n - off - 8;
        s->timegap = (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        s->totalTime += s->timegap;
        ++s->received;
        ok = true;
        break;
      }
    }
    if (ok) {
      if (s->cbs.on_ping_success)
        s->cbs.on_ping_success(s, s->cbs.cb_args);
    } else {
      if (s->cbs.on_ping_timeout)
        s->cbs.on_ping_timeout(s, s->cbs.cb_args);
    }
    // interval
    auto next = t0 + std::chrono::milliseconds(s->config.interval_ms);
    while (!s->stop && std::chrono::steady_clock::now() < next && (s->config.count == 0 || i + 1 < s->config.count))
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  if (sock >= 0)
    close(sock);
  if (s->cbs.on_ping_end)
    s->cbs.on_ping_end(s, s->cbs.cb_args);
}

} // anonymous namespace


esp_err_t esp_ping_new_session(const esp_ping_config_t * config, const esp_ping_callbacks_t * cbs, esp_ping_handle_t * hdl_out)
{
  auto s = new PingSession;
  s->config = *config;
  s->cbs    = *cbs;
  *hdl_out  = s;
  return ESP_OK;
}


esp_err_t esp_ping_delete_session(esp_ping_handle_t hdl)
{
  auto s = (PingSession *) hdl;
  esp_ping_stop(hdl);
  delete s;
  return ESP_OK;
}


esp_err_t esp_ping_start(esp_ping_handle_t hdl)
{
  auto s = (PingSession *) hdl;
  if (s->thread.joinable())
    return ESP_ERR_INVALID_STATE;
  s->stop = false;
  s->thread = std::thread(pingThread, s);
  return ESP_OK;
}


esp_err_t esp_ping_stop(esp_ping_handle_t hdl)
{
  auto s = (PingSession *) hdl;
  s->stop = true;
  if (s->thread.joinable()) {
    if (s->thread.get_id() == std::this_thread::get_id())
      s->thread.detach();
    else
      s->thread.join();
  }
  return ESP_OK;
}


esp_err_t esp_ping_get_profile(esp_ping_handle_t hdl, esp_ping_profile_t profile, void * data, uint32_t size)
{
  auto s = (PingSession *) hdl;
  auto put = [&](auto value) {
    if (size < sizeof(value))
      return ESP_ERR_INVALID_SIZE;
    memcpy(data, &value, sizeof(value));
    return ESP_OK;
  };
  switch (profile) {
    case ESP_PING_PROF_SEQNO:    return put((uint16_t) s->seqno);
    case ESP_PING_PROF_TOS:      return put((uint8_t) s->config.tos);
    case ESP_PING_PROF_TTL:      return put((uint8_t) s->ttl);
    case ESP_PING_PROF_REQUEST:  return put((uint32_t) s->transmitted);
    case ESP_PING_PROF_REPLY:    return put((uint32_t) s->received);
    case ESP_PING_PROF_IPADDR:   return put(s->config.target_addr);
    case ESP_PING_PROF_SIZE:     return put((uint32_t) s->size);
    case ESP_PING_PROF_TIMEGAP:  return put((uint32_t) s->timegap);
    case ESP_PING_PROF_DURATION: return put((uint32_t) s->totalTime);
  }
  return ESP_ERR_INVALID_ARG;
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// SNTP, mbedTLS

static bool s_sntpEnabled = false;

void esp_sntp_setoperatingmode(esp_sntp_operatingmode_t) { }
void esp_sntp_setservername(uint8_t, const char *)       { }
void esp_sntp_init(void)                                 { s_sntpEnabled = true; }
void esp_sntp_stop(void)                                 { s_sntpEnabled = false; }
bool esp_sntp_enabled(void)                              { return s_sntpEnabled; }
sntp_sync_status_t sntp_get_sync_status(void)           { return s_sntpEnabled ? SNTP_SYNC_STATUS_COMPLETED : SNTP_SYNC_STATUS_RESET; }

int mbedtls_platform_set_calloc_free(void * (*)(size_t, size_t), void (*)(void *))
{
  return 0;
}
