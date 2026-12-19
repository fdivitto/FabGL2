// FabGL Emulator - network APIs. Sockets are the host BSD sockets; WiFi is a simulated access point that is
// always reachable (the host network is used); esp_http_client is implemented with libcurl (net.cpp).
#pragma once

#include "emu_idf.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

#ifdef __cplusplus
extern "C" {
#endif


///////////////////////////////////////////////////////////////////////////////////////////////////
// IP addresses

typedef struct { uint32_t addr; } esp_ip4_addr_t;
typedef struct { uint32_t addr[4]; uint8_t zone; } esp_ip6_addr_t;
typedef esp_ip4_addr_t ip4_addr_t;

#define IPADDR_TYPE_V4  0
#define IPADDR_TYPE_V6  6
#define IPADDR_TYPE_ANY 46

typedef struct {
  union {
    esp_ip6_addr_t ip6;
    esp_ip4_addr_t ip4;
  } u_addr;
  uint8_t type;
} esp_ip_addr_t;
typedef esp_ip_addr_t ip_addr_t;

#define esp_ip4_addr1(ipaddr) (((const uint8_t*)(&(ipaddr)->addr))[0])
#define esp_ip4_addr2(ipaddr) (((const uint8_t*)(&(ipaddr)->addr))[1])
#define esp_ip4_addr3(ipaddr) (((const uint8_t*)(&(ipaddr)->addr))[2])
#define esp_ip4_addr4(ipaddr) (((const uint8_t*)(&(ipaddr)->addr))[3])
#define IP2STR(ipaddr) esp_ip4_addr1(ipaddr), esp_ip4_addr2(ipaddr), esp_ip4_addr3(ipaddr), esp_ip4_addr4(ipaddr)
#define IPSTR "%d.%d.%d.%d"
#define ESP_IP4TOADDR(a, b, c, d) ((uint32_t)(d) << 24 | (uint32_t)(c) << 16 | (uint32_t)(b) << 8 | (uint32_t)(a))

typedef struct {
  esp_ip4_addr_t ip;
  esp_ip4_addr_t netmask;
  esp_ip4_addr_t gw;
} esp_netif_ip_info_t;


///////////////////////////////////////////////////////////////////////////////////////////////////
// events

typedef const char * esp_event_base_t;
typedef void (*esp_event_handler_t)(void * event_handler_arg, esp_event_base_t event_base, int32_t event_id, void * event_data);
typedef struct emu_event_handler_instance * esp_event_handler_instance_t;

#define ESP_EVENT_ANY_BASE NULL
#define ESP_EVENT_ANY_ID   -1

extern esp_event_base_t const WIFI_EVENT;
extern esp_event_base_t const IP_EVENT;

typedef enum {
  WIFI_EVENT_WIFI_READY = 0,
  WIFI_EVENT_SCAN_DONE,
  WIFI_EVENT_STA_START,
  WIFI_EVENT_STA_STOP,
  WIFI_EVENT_STA_CONNECTED,
  WIFI_EVENT_STA_DISCONNECTED,
} wifi_event_t;

typedef enum {
  IP_EVENT_STA_GOT_IP,
  IP_EVENT_STA_LOST_IP,
} ip_event_t;

typedef struct {
  void *              esp_netif;
  esp_netif_ip_info_t ip_info;
  bool                ip_changed;
} ip_event_got_ip_t;

typedef struct {
  uint8_t ssid[32];
  uint8_t ssid_len;
  uint8_t bssid[6];
  uint8_t reason;
  int8_t  rssi;
} wifi_event_sta_disconnected_t;

esp_err_t esp_event_loop_create_default(void);
esp_err_t esp_event_loop_delete_default(void);
esp_err_t esp_event_handler_register(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler, void * event_handler_arg);
esp_err_t esp_event_handler_unregister(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler);
esp_err_t esp_event_handler_instance_register(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler, void * event_handler_arg, esp_event_handler_instance_t * instance);
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t event_base, int32_t event_id, esp_event_handler_instance_t instance);
esp_err_t esp_event_post(esp_event_base_t event_base, int32_t event_id, const void * event_data, size_t event_data_size, TickType_t ticks_to_wait);


///////////////////////////////////////////////////////////////////////////////////////////////////
// netif

typedef struct esp_netif_obj esp_netif_t;
typedef struct { int dummy; } esp_netif_config_t;

#define ESP_NETIF_DEFAULT_WIFI_STA()   { 0 }

esp_err_t     esp_netif_init(void);
esp_err_t     esp_netif_deinit(void);
esp_netif_t * esp_netif_new(const esp_netif_config_t * esp_netif_config);
void          esp_netif_destroy(esp_netif_t * esp_netif);
esp_netif_t * esp_netif_create_default_wifi_sta(void);
esp_err_t     esp_netif_attach_wifi_station(esp_netif_t * esp_netif);
esp_err_t     esp_netif_get_ip_info(esp_netif_t * esp_netif, esp_netif_ip_info_t * ip_info);
esp_err_t     esp_netif_set_hostname(esp_netif_t * esp_netif, const char * hostname);


///////////////////////////////////////////////////////////////////////////////////////////////////
// WiFi

#define ESP_ERR_WIFI_BASE        0x3000
#define ESP_ERR_WIFI_NOT_INIT    (ESP_ERR_WIFI_BASE + 1)
#define ESP_ERR_WIFI_NOT_STARTED (ESP_ERR_WIFI_BASE + 2)
#define ESP_ERR_WIFI_NOT_STOPPED (ESP_ERR_WIFI_BASE + 3)
#define ESP_ERR_WIFI_CONN        (ESP_ERR_WIFI_BASE + 7)
#define ESP_ERR_WIFI_NOT_CONNECT (ESP_ERR_WIFI_BASE + 15)

typedef enum { WIFI_MODE_NULL = 0, WIFI_MODE_STA, WIFI_MODE_AP, WIFI_MODE_APSTA, WIFI_MODE_MAX } wifi_mode_t;
typedef enum { WIFI_IF_STA = 0, WIFI_IF_AP = 1 } wifi_interface_t;
typedef enum { WIFI_STORAGE_FLASH, WIFI_STORAGE_RAM } wifi_storage_t;
typedef enum { WIFI_PS_NONE, WIFI_PS_MIN_MODEM, WIFI_PS_MAX_MODEM } wifi_ps_type_t;
typedef enum {
  WIFI_AUTH_OPEN = 0,
  WIFI_AUTH_WEP,
  WIFI_AUTH_WPA_PSK,
  WIFI_AUTH_WPA2_PSK,
  WIFI_AUTH_WPA_WPA2_PSK,
  WIFI_AUTH_ENTERPRISE,
  WIFI_AUTH_WPA2_ENTERPRISE = WIFI_AUTH_ENTERPRISE,
  WIFI_AUTH_WPA3_PSK,
  WIFI_AUTH_WPA2_WPA3_PSK,
  WIFI_AUTH_WAPI_PSK,
  WIFI_AUTH_OWE,
  WIFI_AUTH_MAX
} wifi_auth_mode_t;
typedef enum { WIFI_CIPHER_TYPE_NONE = 0, WIFI_CIPHER_TYPE_CCMP = 4 } wifi_cipher_type_t;
typedef enum { WIFI_SECOND_CHAN_NONE = 0 } wifi_second_chan_t;

typedef struct {
  uint8_t            bssid[6];
  uint8_t            ssid[33];
  uint8_t            primary;
  wifi_second_chan_t second;
  int8_t             rssi;
  wifi_auth_mode_t   authmode;
  wifi_cipher_type_t pairwise_cipher;
  wifi_cipher_type_t group_cipher;
  uint32_t           phy_11b : 1, phy_11g : 1, phy_11n : 1, phy_lr : 1, wps : 1, ftm_responder : 1, ftm_initiator : 1, reserved : 25;
} wifi_ap_record_t;

typedef struct {
  wifi_auth_mode_t authmode;
  int8_t           rssi_5g_adjustment;
} wifi_scan_threshold_t;

typedef struct {
  uint8_t               ssid[32];
  uint8_t               password[64];
  int                   scan_method;
  bool                  bssid_set;
  uint8_t               bssid[6];
  uint8_t               channel;
  uint16_t              listen_interval;
  int                   sort_method;
  wifi_scan_threshold_t threshold;
} wifi_sta_config_t;

typedef struct {
  uint8_t ssid[32];
  uint8_t password[64];
  uint8_t ssid_len;
  uint8_t channel;
  wifi_auth_mode_t authmode;
  uint8_t ssid_hidden;
  uint8_t max_connection;
} wifi_ap_config_t;

typedef union {
  wifi_ap_config_t  ap;
  wifi_sta_config_t sta;
} wifi_config_t;

typedef struct {
  int static_rx_buf_num;
  int dynamic_rx_buf_num;
  int tx_buf_type;
  int static_tx_buf_num;
  int dynamic_tx_buf_num;
  int ampdu_rx_enable;
  int ampdu_tx_enable;
  int amsdu_tx_enable;
  int rx_ba_win;
} wifi_init_config_t;
#define WIFI_INIT_CONFIG_DEFAULT() { 10, 32, 1, 0, 32, 1, 1, 0, 6 }

typedef struct {
  const uint8_t * ssid;
  const uint8_t * bssid;
  uint8_t         channel;
  bool            show_hidden;
} wifi_scan_config_t;

esp_err_t esp_wifi_init(const wifi_init_config_t * config);
esp_err_t esp_wifi_deinit(void);
esp_err_t esp_wifi_set_mode(wifi_mode_t mode);
esp_err_t esp_wifi_get_mode(wifi_mode_t * mode);
esp_err_t esp_wifi_set_storage(wifi_storage_t storage);
esp_err_t esp_wifi_set_config(wifi_interface_t interface, wifi_config_t * conf);
esp_err_t esp_wifi_get_config(wifi_interface_t interface, wifi_config_t * conf);
esp_err_t esp_wifi_start(void);
esp_err_t esp_wifi_stop(void);
esp_err_t esp_wifi_connect(void);
esp_err_t esp_wifi_disconnect(void);
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t * config, bool block);
esp_err_t esp_wifi_scan_get_ap_num(uint16_t * number);
esp_err_t esp_wifi_scan_get_ap_records(uint16_t * number, wifi_ap_record_t * ap_records);
esp_err_t esp_wifi_clear_ap_list(void);
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t * ap_info);
esp_err_t esp_wifi_set_ps(wifi_ps_type_t type);
esp_err_t esp_wifi_get_ps(wifi_ps_type_t * type);
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void);
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(void * esp_netif);


///////////////////////////////////////////////////////////////////////////////////////////////////
// HTTP client (libcurl)

typedef struct esp_http_client * esp_http_client_handle_t;

typedef enum {
  HTTP_EVENT_ERROR = 0,
  HTTP_EVENT_ON_CONNECTED,
  HTTP_EVENT_HEADERS_SENT,
  HTTP_EVENT_HEADER_SENT = HTTP_EVENT_HEADERS_SENT,
  HTTP_EVENT_ON_HEADER,
  HTTP_EVENT_ON_DATA,
  HTTP_EVENT_ON_FINISH,
  HTTP_EVENT_DISCONNECTED,
  HTTP_EVENT_REDIRECT,
} esp_http_client_event_id_t;

typedef struct esp_http_client_event {
  esp_http_client_event_id_t event_id;
  esp_http_client_handle_t   client;
  void *                     data;
  int                        data_len;
  void *                     user_data;
  char *                     header_key;
  char *                     header_value;
} esp_http_client_event_t;

typedef esp_err_t (*http_event_handle_cb)(esp_http_client_event_t * evt);

typedef enum { HTTP_METHOD_GET = 0, HTTP_METHOD_POST, HTTP_METHOD_PUT, HTTP_METHOD_PATCH, HTTP_METHOD_DELETE, HTTP_METHOD_HEAD } esp_http_client_method_t;
typedef enum { HTTP_AUTH_TYPE_NONE = 0 } esp_http_client_auth_type_t;
typedef enum { HTTP_TRANSPORT_UNKNOWN = 0, HTTP_TRANSPORT_OVER_TCP, HTTP_TRANSPORT_OVER_SSL } esp_http_client_transport_t;

typedef struct {
  const char *                url;
  const char *                host;
  int                         port;
  const char *                username;
  const char *                password;
  esp_http_client_auth_type_t auth_type;
  const char *                path;
  const char *                query;
  const char *                cert_pem;
  size_t                      cert_len;
  const char *                client_cert_pem;
  const char *                client_key_pem;
  esp_http_client_method_t    method;
  int                         timeout_ms;
  bool                        disable_auto_redirect;
  int                         max_redirection_count;
  int                         max_authorization_retries;
  http_event_handle_cb        event_handler;
  esp_http_client_transport_t transport_type;
  int                         buffer_size;
  int                         buffer_size_tx;
  void *                      user_data;
  bool                        is_async;
  bool                        use_global_ca_store;
  bool                        skip_cert_common_name_check;
  esp_err_t                 (*crt_bundle_attach)(void * conf);
  bool                        keep_alive_enable;
} esp_http_client_config_t;

esp_err_t esp_crt_bundle_attach(void * conf);

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t * config);
esp_err_t esp_http_client_perform(esp_http_client_handle_t client);
esp_err_t esp_http_client_set_url(esp_http_client_handle_t client, const char * url);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char * key, const char * value);
esp_err_t esp_http_client_delete_header(esp_http_client_handle_t client, const char * key);
esp_err_t esp_http_client_set_timeout_ms(esp_http_client_handle_t client, int timeout_ms);
esp_err_t esp_http_client_set_method(esp_http_client_handle_t client, esp_http_client_method_t method);
esp_err_t esp_http_client_open(esp_http_client_handle_t client, int write_len);
int64_t   esp_http_client_fetch_headers(esp_http_client_handle_t client);
int       esp_http_client_read(esp_http_client_handle_t client, char * buffer, int len);
int       esp_http_client_write(esp_http_client_handle_t client, const char * buffer, int len);
int       esp_http_client_get_status_code(esp_http_client_handle_t client);
int64_t   esp_http_client_get_content_length(esp_http_client_handle_t client);
esp_err_t esp_http_client_set_redirection(esp_http_client_handle_t client);
esp_err_t esp_http_client_close(esp_http_client_handle_t client);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client);
bool      esp_http_client_is_complete_data_received(esp_http_client_handle_t client);


///////////////////////////////////////////////////////////////////////////////////////////////////
// ping (ICMP)

typedef void * esp_ping_handle_t;

typedef struct {
  uint32_t      count;
  uint32_t      interval_ms;
  uint32_t      timeout_ms;
  uint32_t      data_size;
  int           tos;
  int           ttl;
  esp_ip_addr_t target_addr;
  uint32_t      task_stack_size;
  uint32_t      task_prio;
  uint32_t      interface;
} esp_ping_config_t;

#define ESP_PING_COUNT_INFINITE (0)
#define ESP_PING_DEFAULT_CONFIG() { 5, 1000, 1000, 64, 0, 255, { }, 2048, 2, 0 }

typedef struct {
  void * cb_args;
  void (*on_ping_success)(esp_ping_handle_t hdl, void * args);
  void (*on_ping_timeout)(esp_ping_handle_t hdl, void * args);
  void (*on_ping_end)(esp_ping_handle_t hdl, void * args);
} esp_ping_callbacks_t;

typedef enum {
  ESP_PING_PROF_SEQNO,
  ESP_PING_PROF_TOS,
  ESP_PING_PROF_TTL,
  ESP_PING_PROF_REQUEST,
  ESP_PING_PROF_REPLY,
  ESP_PING_PROF_IPADDR,
  ESP_PING_PROF_SIZE,
  ESP_PING_PROF_TIMEGAP,
  ESP_PING_PROF_DURATION
} esp_ping_profile_t;

esp_err_t esp_ping_new_session(const esp_ping_config_t * config, const esp_ping_callbacks_t * cbs, esp_ping_handle_t * hdl_out);
esp_err_t esp_ping_delete_session(esp_ping_handle_t hdl);
esp_err_t esp_ping_start(esp_ping_handle_t hdl);
esp_err_t esp_ping_stop(esp_ping_handle_t hdl);
esp_err_t esp_ping_get_profile(esp_ping_handle_t hdl, esp_ping_profile_t profile, void * data, uint32_t size);


///////////////////////////////////////////////////////////////////////////////////////////////////
// SNTP (the host clock is already set: nothing to do)

typedef enum { SNTP_OPMODE_POLL, SNTP_OPMODE_LISTENONLY } esp_sntp_operatingmode_t;
#define ESP_SNTP_OPMODE_POLL SNTP_OPMODE_POLL
void esp_sntp_setoperatingmode(esp_sntp_operatingmode_t operating_mode);
void esp_sntp_setservername(uint8_t idx, const char * server);
void esp_sntp_init(void);
void esp_sntp_stop(void);
bool esp_sntp_enabled(void);
typedef enum { SNTP_SYNC_STATUS_RESET, SNTP_SYNC_STATUS_COMPLETED, SNTP_SYNC_STATUS_IN_PROGRESS } sntp_sync_status_t;
sntp_sync_status_t sntp_get_sync_status(void);


///////////////////////////////////////////////////////////////////////////////////////////////////
// mbedTLS platform (TLS is done by libcurl: the allocator is not used)

int mbedtls_platform_set_calloc_free(void * (*calloc_func)(size_t, size_t), void (*free_func)(void *));


#ifdef __cplusplus
}
#endif
