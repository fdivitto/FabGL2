// FabGL Emulator - ESP-IDF API subset used by FabGL and its examples, implemented for the macOS host.
// Every ESP-IDF header path used by the library (esp_system.h, driver/gpio.h, nvs.h...) includes this file.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#include "sdkconfig.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "emu_soc.h"

#ifdef __cplusplus
extern "C" {
#endif


///////////////////////////////////////////////////////////////////////////////////////////////////
// esp_log

typedef enum {
  ESP_LOG_NONE,
  ESP_LOG_ERROR,
  ESP_LOG_WARN,
  ESP_LOG_INFO,
  ESP_LOG_DEBUG,
  ESP_LOG_VERBOSE
} esp_log_level_t;

void     esp_log_write(esp_log_level_t level, const char * tag, const char * format, ...) __attribute__((format(printf, 3, 4)));
esp_log_level_t esp_log_level_get(const char * tag);
void     esp_log_level_set(const char * tag, esp_log_level_t level);
uint32_t esp_log_timestamp(void);

#define ESP_LOGE(tag, fmt, ...) esp_log_write(ESP_LOG_ERROR,   tag, "E (%u) %s: " fmt "\n", (unsigned) esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) esp_log_write(ESP_LOG_WARN,    tag, "W (%u) %s: " fmt "\n", (unsigned) esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGI(tag, fmt, ...) esp_log_write(ESP_LOG_INFO,    tag, "I (%u) %s: " fmt "\n", (unsigned) esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGD(tag, fmt, ...) esp_log_write(ESP_LOG_DEBUG,   tag, "D (%u) %s: " fmt "\n", (unsigned) esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGV(tag, fmt, ...) esp_log_write(ESP_LOG_VERBOSE, tag, "V (%u) %s: " fmt "\n", (unsigned) esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_EARLY_LOGE ESP_LOGE
#define ESP_EARLY_LOGW ESP_LOGW
#define ESP_EARLY_LOGI ESP_LOGI
#define ESP_DRAM_LOGE  ESP_LOGE
#define ESP_DRAM_LOGI  ESP_LOGI
#define ESP_LOG_BUFFER_HEX(tag, buf, len) do { } while (0)


///////////////////////////////////////////////////////////////////////////////////////////////////
// esp_system, esp_random, esp_chip_info, esp_idf_version, esp_clk, efuse

typedef enum {
  ESP_RST_UNKNOWN,
  ESP_RST_POWERON,
  ESP_RST_EXT,
  ESP_RST_SW,
  ESP_RST_PANIC,
  ESP_RST_INT_WDT,
  ESP_RST_TASK_WDT,
  ESP_RST_WDT,
  ESP_RST_DEEPSLEEP,
  ESP_RST_BROWNOUT,
  ESP_RST_SDIO,
} esp_reset_reason_t;

typedef void (*shutdown_handler_t)(void);

void               esp_restart(void) __attribute__((noreturn));
esp_reset_reason_t esp_reset_reason(void);
esp_err_t          esp_register_shutdown_handler(shutdown_handler_t handle);
uint32_t           esp_get_free_heap_size(void);
uint32_t           esp_get_minimum_free_heap_size(void);
uint32_t           esp_random(void);
uint32_t           emu_getCycleCount(void);    // 240 MHz CPU cycles derived from the host clock
void               esp_fill_random(void * buf, size_t len);
const char *       esp_get_idf_version(void);

typedef enum {
  CHIP_ESP32  = 1,
} esp_chip_model_t;

#define CHIP_FEATURE_EMB_FLASH      (1UL << 0)
#define CHIP_FEATURE_WIFI_BGN       (1UL << 1)
#define CHIP_FEATURE_BLE            (1UL << 4)
#define CHIP_FEATURE_BT             (1UL << 5)
#define CHIP_FEATURE_EMB_PSRAM      (1UL << 7)

typedef struct {
  esp_chip_model_t model;
  uint32_t         features;
  uint16_t         revision;
  uint16_t         full_revision;
  uint8_t          cores;
} esp_chip_info_t;

void     esp_chip_info(esp_chip_info_t * out_info);
uint32_t esp_efuse_get_pkg_ver(void);
int      esp_clk_cpu_freq(void);
int      esp_clk_apb_freq(void);
int      esp_clk_xtal_freq(void);

#define ESP_IDF_VERSION_VAL(major, minor, patch) (((major) << 16) | ((minor) << 8) | (patch))
#define ESP_IDF_VERSION_MAJOR 6
#define ESP_IDF_VERSION_MINOR 1
#define ESP_IDF_VERSION_PATCH 1
#define ESP_IDF_VERSION       ESP_IDF_VERSION_VAL(ESP_IDF_VERSION_MAJOR, ESP_IDF_VERSION_MINOR, ESP_IDF_VERSION_PATCH)

esp_err_t esp_efuse_mac_get_default(uint8_t * mac);
esp_err_t esp_read_mac(uint8_t * mac, int type);


///////////////////////////////////////////////////////////////////////////////////////////////////
// esp_timer

typedef struct esp_timer * esp_timer_handle_t;
typedef void (*esp_timer_cb_t)(void * arg);

typedef enum {
  ESP_TIMER_TASK,
  ESP_TIMER_ISR,
  ESP_TIMER_MAX,
} esp_timer_dispatch_t;

typedef struct {
  esp_timer_cb_t       callback;
  void *               arg;
  esp_timer_dispatch_t dispatch_method;
  const char *         name;
  bool                 skip_unhandled_events;
} esp_timer_create_args_t;

int64_t   esp_timer_get_time(void);
esp_err_t esp_timer_init(void);
esp_err_t esp_timer_create(const esp_timer_create_args_t * create_args, esp_timer_handle_t * out_handle);
esp_err_t esp_timer_start_once(esp_timer_handle_t timer, uint64_t timeout_us);
esp_err_t esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t period);
esp_err_t esp_timer_restart(esp_timer_handle_t timer, uint64_t timeout_us);
esp_err_t esp_timer_stop(esp_timer_handle_t timer);
esp_err_t esp_timer_delete(esp_timer_handle_t timer);
bool      esp_timer_is_active(esp_timer_handle_t timer);


///////////////////////////////////////////////////////////////////////////////////////////////////
// heap_caps (PSRAM allocations come from the host heap too)

#define MALLOC_CAP_EXEC             (1 << 0)
#define MALLOC_CAP_32BIT            (1 << 1)
#define MALLOC_CAP_8BIT             (1 << 2)
#define MALLOC_CAP_DMA              (1 << 3)
#define MALLOC_CAP_PID2             (1 << 4)
#define MALLOC_CAP_SPIRAM           (1 << 10)
#define MALLOC_CAP_INTERNAL         (1 << 11)
#define MALLOC_CAP_DEFAULT          (1 << 12)
#define MALLOC_CAP_IRAM_8BIT        (1 << 13)
#define MALLOC_CAP_RETENTION        (1 << 14)
#define MALLOC_CAP_RTCRAM           (1 << 15)
#define MALLOC_CAP_INVALID          (1 << 31)

void * heap_caps_malloc(size_t size, uint32_t caps);
void * heap_caps_calloc(size_t n, size_t size, uint32_t caps);
void * heap_caps_realloc(void * ptr, size_t size, uint32_t caps);
void * heap_caps_aligned_alloc(size_t alignment, size_t size, uint32_t caps);
void * heap_caps_malloc_prefer(size_t size, size_t num, ...);
void   heap_caps_free(void * ptr);
void   heap_caps_aligned_free(void * ptr);
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_total_size(uint32_t caps);
void   heap_caps_malloc_extmem_enable(size_t limit);
size_t heap_caps_get_largest_free_block(uint32_t caps);
size_t heap_caps_get_minimum_free_size(uint32_t caps);
void   heap_caps_dump_all(void);
bool   heap_caps_check_integrity_all(bool print_errors);

// PSRAM mapped at SOC_EXTRAM_DATA_LOW (CONFIG_SPIRAM_USE_MEMMAP, used directly by PCEmulator): a 4 MB host buffer
extern uint8_t emu_psram[4 * 1024 * 1024];
#define SOC_EXTRAM_DATA_LOW  ((uintptr_t) emu_psram)
#define SOC_EXTRAM_DATA_HIGH ((uintptr_t) emu_psram + sizeof(emu_psram))

bool   esp_psram_is_initialized(void);
size_t esp_psram_get_size(void);
bool   esp_ptr_external_ram(const void * p);
bool   esp_ptr_internal(const void * p);
bool   esp_ptr_dma_capable(const void * p);
bool   esp_ptr_in_dram(const void * p);


///////////////////////////////////////////////////////////////////////////////////////////////////
// interrupts (ETS_*_INTR_SOURCE in emu_soc.h)

typedef void (*intr_handler_t)(void * arg);
typedef struct emu_intr_handle * intr_handle_t;

#define ESP_INTR_FLAG_LEVEL1      (1 << 1)
#define ESP_INTR_FLAG_LEVEL2      (1 << 2)
#define ESP_INTR_FLAG_LEVEL3      (1 << 3)
#define ESP_INTR_FLAG_LEVEL4      (1 << 4)
#define ESP_INTR_FLAG_LEVEL5      (1 << 5)
#define ESP_INTR_FLAG_LEVEL6      (1 << 6)
#define ESP_INTR_FLAG_NMI         (1 << 7)
#define ESP_INTR_FLAG_SHARED      (1 << 8)
#define ESP_INTR_FLAG_EDGE        (1 << 9)
#define ESP_INTR_FLAG_IRAM        (1 << 10)
#define ESP_INTR_FLAG_INTRDISABLED (1 << 11)
#define ESP_INTR_FLAG_LOWMED      (ESP_INTR_FLAG_LEVEL1 | ESP_INTR_FLAG_LEVEL2 | ESP_INTR_FLAG_LEVEL3)

esp_err_t esp_intr_alloc(int source, int flags, intr_handler_t handler, void * arg, intr_handle_t * ret_handle);
esp_err_t esp_intr_free(intr_handle_t handle);
esp_err_t esp_intr_enable(intr_handle_t handle);
esp_err_t esp_intr_disable(intr_handle_t handle);

typedef void (*esp_ipc_func_t)(void * arg);
esp_err_t esp_ipc_call(uint32_t cpu_id, esp_ipc_func_t func, void * arg);
esp_err_t esp_ipc_call_blocking(uint32_t cpu_id, esp_ipc_func_t func, void * arg);


///////////////////////////////////////////////////////////////////////////////////////////////////
// task watchdog

typedef struct {
  uint32_t timeout_ms;
  uint32_t idle_core_mask;
  bool     trigger_panic;
} esp_task_wdt_config_t;

esp_err_t esp_task_wdt_init(const esp_task_wdt_config_t * config);
esp_err_t esp_task_wdt_reconfigure(const esp_task_wdt_config_t * config);
esp_err_t esp_task_wdt_add(void * task_handle);
esp_err_t esp_task_wdt_delete(void * task_handle);
esp_err_t esp_task_wdt_reset(void);


///////////////////////////////////////////////////////////////////////////////////////////////////
// GPIO

typedef enum {
  GPIO_NUM_NC = -1,
  GPIO_NUM_0 = 0, GPIO_NUM_1, GPIO_NUM_2, GPIO_NUM_3, GPIO_NUM_4, GPIO_NUM_5, GPIO_NUM_6, GPIO_NUM_7,
  GPIO_NUM_8, GPIO_NUM_9, GPIO_NUM_10, GPIO_NUM_11, GPIO_NUM_12, GPIO_NUM_13, GPIO_NUM_14, GPIO_NUM_15,
  GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, GPIO_NUM_19, GPIO_NUM_20, GPIO_NUM_21, GPIO_NUM_22, GPIO_NUM_23,
  GPIO_NUM_25 = 25, GPIO_NUM_26, GPIO_NUM_27, GPIO_NUM_28, GPIO_NUM_29, GPIO_NUM_30, GPIO_NUM_31,
  GPIO_NUM_32, GPIO_NUM_33, GPIO_NUM_34, GPIO_NUM_35, GPIO_NUM_36, GPIO_NUM_37, GPIO_NUM_38, GPIO_NUM_39,
  GPIO_NUM_MAX,
} gpio_num_t;

#define GPIO_MODE_DEF_DISABLE   (0)
#define GPIO_MODE_DEF_INPUT     (1 << 0)
#define GPIO_MODE_DEF_OUTPUT    (1 << 1)
#define GPIO_MODE_DEF_OD        (1 << 2)

typedef enum {
  GPIO_MODE_DISABLE         = GPIO_MODE_DEF_DISABLE,
  GPIO_MODE_INPUT           = GPIO_MODE_DEF_INPUT,
  GPIO_MODE_OUTPUT          = GPIO_MODE_DEF_OUTPUT,
  GPIO_MODE_OUTPUT_OD       = GPIO_MODE_DEF_OUTPUT | GPIO_MODE_DEF_OD,
  GPIO_MODE_INPUT_OUTPUT_OD = GPIO_MODE_DEF_INPUT | GPIO_MODE_DEF_OUTPUT | GPIO_MODE_DEF_OD,
  GPIO_MODE_INPUT_OUTPUT    = GPIO_MODE_DEF_INPUT | GPIO_MODE_DEF_OUTPUT,
} gpio_mode_t;

typedef enum {
  GPIO_PULLUP_ONLY,
  GPIO_PULLDOWN_ONLY,
  GPIO_PULLUP_PULLDOWN,
  GPIO_FLOATING,
} gpio_pull_mode_t;

typedef enum { GPIO_PULLUP_DISABLE = 0, GPIO_PULLUP_ENABLE = 1 } gpio_pullup_t;
typedef enum { GPIO_PULLDOWN_DISABLE = 0, GPIO_PULLDOWN_ENABLE = 1 } gpio_pulldown_t;

typedef enum {
  GPIO_INTR_DISABLE = 0,
  GPIO_INTR_POSEDGE,
  GPIO_INTR_NEGEDGE,
  GPIO_INTR_ANYEDGE,
  GPIO_INTR_LOW_LEVEL,
  GPIO_INTR_HIGH_LEVEL,
} gpio_int_type_t;

typedef struct {
  uint64_t        pin_bit_mask;
  gpio_mode_t     mode;
  gpio_pullup_t   pull_up_en;
  gpio_pulldown_t pull_down_en;
  gpio_int_type_t intr_type;
} gpio_config_t;

typedef void (*gpio_isr_t)(void * arg);

esp_err_t gpio_config(const gpio_config_t * cfg);
esp_err_t gpio_reset_pin(gpio_num_t gpio_num);
esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode);
esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level);
int       gpio_get_level(gpio_num_t gpio_num);
esp_err_t gpio_set_pull_mode(gpio_num_t gpio_num, gpio_pull_mode_t pull);
esp_err_t gpio_pullup_en(gpio_num_t gpio_num);
esp_err_t gpio_pullup_dis(gpio_num_t gpio_num);
esp_err_t gpio_pulldown_en(gpio_num_t gpio_num);
esp_err_t gpio_pulldown_dis(gpio_num_t gpio_num);
esp_err_t gpio_set_intr_type(gpio_num_t gpio_num, gpio_int_type_t intr_type);
esp_err_t gpio_install_isr_service(int intr_alloc_flags);
esp_err_t gpio_isr_handler_add(gpio_num_t gpio_num, gpio_isr_t isr_handler, void * args);
esp_err_t gpio_isr_handler_remove(gpio_num_t gpio_num);
esp_err_t gpio_intr_enable(gpio_num_t gpio_num);
esp_err_t gpio_intr_disable(gpio_num_t gpio_num);

#define GPIO_IS_VALID_GPIO(n)         ((n) >= 0 && (n) < GPIO_NUM_MAX)
#define GPIO_IS_VALID_OUTPUT_GPIO(n)  ((n) >= 0 && (n) < 34)

void esp_rom_gpio_pad_select_gpio(uint32_t iopad_num);
void esp_rom_gpio_connect_out_signal(uint32_t gpio_num, uint32_t signal_idx, bool out_inv, bool oen_inv);
void esp_rom_gpio_connect_in_signal(uint32_t gpio_num, uint32_t signal_idx, bool inv);
void esp_rom_gpio_pad_pullup_only(uint32_t iopad_num);
void esp_rom_gpio_pad_set_drv(uint32_t iopad_num, uint32_t drv);
void esp_rom_delay_us(uint32_t us);
int  esp_rom_printf(const char * fmt, ...);
#define ets_delay_us esp_rom_delay_us
#define ets_printf   esp_rom_printf

// RTC GPIO
typedef enum {
  RTC_GPIO_MODE_INPUT_ONLY,
  RTC_GPIO_MODE_OUTPUT_ONLY,
  RTC_GPIO_MODE_INPUT_OUTPUT,
  RTC_GPIO_MODE_DISABLED,
  RTC_GPIO_MODE_OUTPUT_OD,
  RTC_GPIO_MODE_INPUT_OUTPUT_OD,
} rtc_gpio_mode_t;

bool      rtc_gpio_is_valid_gpio(gpio_num_t gpio_num);
int       rtc_io_number_get(gpio_num_t gpio_num);
esp_err_t rtc_gpio_init(gpio_num_t gpio_num);
esp_err_t rtc_gpio_deinit(gpio_num_t gpio_num);
esp_err_t rtc_gpio_set_direction(gpio_num_t gpio_num, rtc_gpio_mode_t mode);
esp_err_t rtc_gpio_set_level(gpio_num_t gpio_num, uint32_t level);
uint32_t  rtc_gpio_get_level(gpio_num_t gpio_num);
esp_err_t rtc_gpio_pullup_en(gpio_num_t gpio_num);
esp_err_t rtc_gpio_pullup_dis(gpio_num_t gpio_num);
esp_err_t rtc_gpio_pulldown_en(gpio_num_t gpio_num);
esp_err_t rtc_gpio_pulldown_dis(gpio_num_t gpio_num);

typedef struct {
  uint32_t reg;
  uint32_t mux;
  uint32_t func;
  uint32_t ie;
  uint32_t pullup;
  uint32_t pulldown;
  uint32_t slpsel;
  uint32_t slpie;
  uint32_t slpoe;
  uint32_t hold;
  uint32_t hold_force;
  uint32_t drv_v;
  uint32_t drv_s;
  int      rtc_num;
} rtc_io_desc_t;

extern const rtc_io_desc_t rtc_io_desc[18];
extern const int           rtc_io_num_map[GPIO_NUM_MAX];


///////////////////////////////////////////////////////////////////////////////////////////////////
// clocks (APLL)

void rtc_clk_apll_enable(bool enable);
void rtc_clk_apll_coeff_set(uint32_t o_div, uint32_t sdm0, uint32_t sdm1, uint32_t sdm2);
uint32_t rtc_clk_apll_coeff_calc(uint32_t freq, uint32_t * _o_div, uint32_t * _sdm0, uint32_t * _sdm1, uint32_t * _sdm2);

#define PERIPH_RCC_ATOMIC()   for (int _rcc_atomic = 1; _rcc_atomic; _rcc_atomic = 0)
#define PERIPH_RCC_ACQUIRE_ATOMIC(periph, rc) for (int rc = 1, _rcc_atomic = 1; _rcc_atomic; _rcc_atomic = 0, (void)rc)

typedef enum {
  PERIPH_I2S0_MODULE,
  PERIPH_I2S1_MODULE,
  PERIPH_UART0_MODULE,
  PERIPH_UART1_MODULE,
  PERIPH_UART2_MODULE,
} periph_module_t;

void periph_module_enable(periph_module_t periph);
void periph_module_disable(periph_module_t periph);
void periph_module_reset(periph_module_t periph);

bool spi_flash_cache_enabled(void);

#define WIFI_TASK_CORE_ID 0


///////////////////////////////////////////////////////////////////////////////////////////////////
// DAC (LL HAL and oneshot driver), ADC oneshot, sigma-delta

typedef enum { DAC_CHAN_0 = 0, DAC_CHAN_1 = 1 } dac_channel_t;
typedef enum { DAC_DATA_SOURCE_DIRECT = 0, DAC_DATA_SOURCE_DMA = 1, DAC_DATA_SOURCE_CW = 2 } dac_data_source_t;
#define DAC_CHANNEL_1 DAC_CHAN_0
#define DAC_CHANNEL_2 DAC_CHAN_1

void dac_ll_pad_set_data_source(dac_channel_t chan, dac_data_source_t source);
void dac_ll_dma_clk_inv(bool inv);
void dac_ll_pad_power_on(dac_channel_t chan);
void dac_ll_pad_power_down(dac_channel_t chan);
void dac_ll_sync_by_adc(bool enable);
void dac_ll_update_output_value(dac_channel_t chan, uint8_t value);

typedef struct dac_oneshot_s * dac_oneshot_handle_t;
typedef struct { dac_channel_t chan_id; } dac_oneshot_config_t;
esp_err_t dac_oneshot_new_channel(const dac_oneshot_config_t * oneshot_cfg, dac_oneshot_handle_t * ret_handle);
esp_err_t dac_oneshot_del_channel(dac_oneshot_handle_t handle);
esp_err_t dac_oneshot_output_voltage(dac_oneshot_handle_t handle, uint8_t digi_value);

typedef enum { ADC_UNIT_1, ADC_UNIT_2 } adc_unit_t;
typedef enum { ADC_CHANNEL_0, ADC_CHANNEL_1, ADC_CHANNEL_2, ADC_CHANNEL_3, ADC_CHANNEL_4, ADC_CHANNEL_5, ADC_CHANNEL_6, ADC_CHANNEL_7, ADC_CHANNEL_8, ADC_CHANNEL_9 } adc_channel_t;
typedef enum { ADC_ATTEN_DB_0 = 0, ADC_ATTEN_DB_2_5 = 1, ADC_ATTEN_DB_6 = 2, ADC_ATTEN_DB_12 = 3 } adc_atten_t;
typedef enum { ADC_BITWIDTH_DEFAULT = 0, ADC_BITWIDTH_9 = 9, ADC_BITWIDTH_10 = 10, ADC_BITWIDTH_11 = 11, ADC_BITWIDTH_12 = 12 } adc_bitwidth_t;
typedef enum { ADC_ULP_MODE_DISABLE = 0, ADC_ULP_MODE_FSM = 1 } adc_ulp_mode_t;
typedef enum { ADC_RTC_CLK_SRC_DEFAULT = 0 } adc_oneshot_clk_src_t;
typedef struct adc_oneshot_unit_ctx_t * adc_oneshot_unit_handle_t;
typedef struct { adc_unit_t unit_id; adc_oneshot_clk_src_t clk_src; adc_ulp_mode_t ulp_mode; } adc_oneshot_unit_init_cfg_t;
typedef struct { adc_atten_t atten; adc_bitwidth_t bitwidth; } adc_oneshot_chan_cfg_t;
esp_err_t adc_oneshot_io_to_channel(int io_num, adc_unit_t * unit_id, adc_channel_t * channel);
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t * init_config, adc_oneshot_unit_handle_t * ret_unit);
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t handle, adc_channel_t channel, const adc_oneshot_chan_cfg_t * config);
esp_err_t adc_oneshot_read(adc_oneshot_unit_handle_t handle, adc_channel_t chan, int * out_raw);
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t handle);

typedef struct sdm_channel_t * sdm_channel_handle_t;
typedef enum { SDM_CLK_SRC_DEFAULT = 0, SDM_CLK_SRC_APB = 0 } soc_periph_sdm_clk_src_t;
typedef soc_periph_sdm_clk_src_t sdm_clock_source_t;
typedef struct {
  int                gpio_num;
  sdm_clock_source_t clk_src;
  uint32_t           sample_rate_hz;
  struct { uint32_t invert_out : 1; uint32_t io_loop_back : 1; } flags;
} sdm_config_t;
esp_err_t sdm_new_channel(const sdm_config_t * config, sdm_channel_handle_t * ret_chan);
esp_err_t sdm_del_channel(sdm_channel_handle_t chan);
esp_err_t sdm_channel_enable(sdm_channel_handle_t chan);
esp_err_t sdm_channel_disable(sdm_channel_handle_t chan);
esp_err_t sdm_channel_set_pulse_density(sdm_channel_handle_t chan, int8_t density);
#define sdm_channel_set_duty sdm_channel_set_pulse_density


///////////////////////////////////////////////////////////////////////////////////////////////////
// ULP (the PS/2 controller is emulated at a higher level: these are never executed)

typedef struct {
  uint32_t opcode;
} ulp_insn_t;

esp_err_t ulp_process_macros_and_load(uint32_t load_addr, const ulp_insn_t * program, size_t * psize);
esp_err_t ulp_run(uint32_t entry_point);
esp_err_t ulp_isr_register(intr_handler_t fn, void * arg);
esp_err_t ulp_isr_deregister(intr_handler_t fn, void * arg);
esp_err_t ulp_set_wakeup_period(size_t period_index, uint32_t period_us);


///////////////////////////////////////////////////////////////////////////////////////////////////
// UART driver (UART0 = stdin/stdout of the emulated board, see uart.cpp)

typedef int uart_port_t;
#define UART_NUM_0   0
#define UART_NUM_1   1
#define UART_NUM_2   2
#define UART_NUM_MAX 3
#define UART_PIN_NO_CHANGE (-1)

typedef enum { UART_DATA_5_BITS, UART_DATA_6_BITS, UART_DATA_7_BITS, UART_DATA_8_BITS, UART_DATA_BITS_MAX } uart_word_length_t;
typedef enum { UART_STOP_BITS_1 = 1, UART_STOP_BITS_1_5 = 2, UART_STOP_BITS_2 = 3, UART_STOP_BITS_MAX = 4 } uart_stop_bits_t;
typedef enum { UART_PARITY_DISABLE = 0, UART_PARITY_EVEN = 2, UART_PARITY_ODD = 3 } uart_parity_t;
typedef enum { UART_HW_FLOWCTRL_DISABLE = 0, UART_HW_FLOWCTRL_RTS = 1, UART_HW_FLOWCTRL_CTS = 2, UART_HW_FLOWCTRL_CTS_RTS = 3, UART_HW_FLOWCTRL_MAX = 4 } uart_hw_flowcontrol_t;
typedef enum { UART_SCLK_DEFAULT = 0, UART_SCLK_APB = 0, UART_SCLK_REF_TICK = 1 } uart_sclk_t;
typedef enum { UART_SIGNAL_INV_DISABLE = 0, UART_SIGNAL_RXD_INV = 4, UART_SIGNAL_TXD_INV = 32 } uart_signal_inv_t;
typedef enum { UART_MODE_UART = 0 } uart_mode_t;

typedef struct {
  int                   baud_rate;
  uart_word_length_t    data_bits;
  uart_parity_t         parity;
  uart_stop_bits_t      stop_bits;
  uart_hw_flowcontrol_t flow_ctrl;
  uint8_t               rx_flow_ctrl_thresh;
  uart_sclk_t           source_clk;
  struct { uint32_t allow_pd : 1; uint32_t backup_before_sleep : 1; } flags;
} uart_config_t;

typedef enum { UART_DATA, UART_BREAK, UART_BUFFER_FULL, UART_FIFO_OVF, UART_FRAME_ERR, UART_PARITY_ERR, UART_DATA_BREAK, UART_PATTERN_DET, UART_EVENT_MAX } uart_event_type_t;
typedef struct { uart_event_type_t type; size_t size; bool timeout_flag; } uart_event_t;

esp_err_t uart_driver_install(uart_port_t uart_num, int rx_buffer_size, int tx_buffer_size, int queue_size, void * uart_queue, int intr_alloc_flags);
esp_err_t uart_driver_delete(uart_port_t uart_num);
bool      uart_is_driver_installed(uart_port_t uart_num);
esp_err_t uart_param_config(uart_port_t uart_num, const uart_config_t * uart_config);
esp_err_t uart_set_pin(uart_port_t uart_num, int tx_io_num, int rx_io_num, int rts_io_num, int cts_io_num);
esp_err_t uart_set_baudrate(uart_port_t uart_num, uint32_t baudrate);
esp_err_t uart_get_baudrate(uart_port_t uart_num, uint32_t * baudrate);
esp_err_t uart_set_line_inverse(uart_port_t uart_num, uint32_t inverse_mask);
esp_err_t uart_set_hw_flow_ctrl(uart_port_t uart_num, uart_hw_flowcontrol_t flow_ctrl, uint8_t rx_thresh);
esp_err_t uart_set_rts(uart_port_t uart_num, int level);
esp_err_t uart_set_dtr(uart_port_t uart_num, int level);
int       uart_write_bytes(uart_port_t uart_num, const void * src, size_t size);
int       uart_read_bytes(uart_port_t uart_num, void * buf, uint32_t length, TickType_t ticks_to_wait);
esp_err_t uart_get_buffered_data_len(uart_port_t uart_num, size_t * size);
esp_err_t uart_wait_tx_done(uart_port_t uart_num, TickType_t ticks_to_wait);
esp_err_t uart_flush(uart_port_t uart_num);
esp_err_t uart_flush_input(uart_port_t uart_num);
void      uart_tx_wait_idle(uint8_t uart_no);
#define   esp_rom_output_tx_wait_idle uart_tx_wait_idle


///////////////////////////////////////////////////////////////////////////////////////////////////
// SPI master, I2C master (no device is attached: probes fail)

typedef enum { SPI1_HOST = 0, SPI2_HOST = 1, SPI3_HOST = 2, SPI_HOST_MAX } spi_host_device_t;
#define HSPI_HOST SPI2_HOST
#define VSPI_HOST SPI3_HOST
typedef enum { SPI_DMA_DISABLED = 0, SPI_DMA_CH1 = 1, SPI_DMA_CH2 = 2, SPI_DMA_CH_AUTO = 3 } spi_dma_chan_t;
typedef struct spi_device_t * spi_device_handle_t;

typedef struct {
  union { int mosi_io_num; int data0_io_num; };
  union { int miso_io_num; int data1_io_num; };
  int sclk_io_num;
  union { int quadwp_io_num; int data2_io_num; };
  union { int quadhd_io_num; int data3_io_num; };
  int data4_io_num, data5_io_num, data6_io_num, data7_io_num;
  int max_transfer_sz;
  uint32_t flags;
  int intr_flags;
} spi_bus_config_t;

typedef struct {
  uint8_t  command_bits;
  uint8_t  address_bits;
  uint8_t  dummy_bits;
  uint8_t  mode;
  int      clock_source;
  uint16_t duty_cycle_pos;
  uint16_t cs_ena_pretrans;
  uint8_t  cs_ena_posttrans;
  int      clock_speed_hz;
  int      input_delay_ns;
  int      spics_io_num;
  uint32_t flags;
  int      queue_size;
  void   (*pre_cb)(void * trans);
  void   (*post_cb)(void * trans);
} spi_device_interface_config_t;

#define SPI_TRANS_MODE_DIO            (1 << 0)
#define SPI_TRANS_USE_RXDATA          (1 << 2)
#define SPI_TRANS_USE_TXDATA          (1 << 3)
#define SPI_TRANS_VARIABLE_CMD        (1 << 5)
#define SPI_TRANS_VARIABLE_ADDR       (1 << 6)
#define SPI_TRANS_VARIABLE_DUMMY      (1 << 7)
#define SPI_DEVICE_HALFDUPLEX         (1 << 4)
#define SPI_DEVICE_NO_DUMMY           (1 << 6)
#define SPI_DEVICE_POSITIVE_CS        (1 << 3)
#define SPICOMMON_BUSFLAG_MASTER      (1 << 0)
#define SPICOMMON_BUSFLAG_IOMUX_PINS  (1 << 1)

typedef struct {
  uint32_t flags;
  uint16_t cmd;
  uint64_t addr;
  size_t   length;
  size_t   rxlength;
  void *   user;
  union { const void * tx_buffer; uint8_t tx_data[4]; };
  union { void * rx_buffer; uint8_t rx_data[4]; };
} spi_transaction_t;

typedef struct {
  spi_transaction_t base;
  uint8_t command_bits;
  uint8_t address_bits;
  uint8_t dummy_bits;
} spi_transaction_ext_t;

esp_err_t spi_bus_initialize(spi_host_device_t host_id, const spi_bus_config_t * bus_config, spi_dma_chan_t dma_chan);
esp_err_t spi_bus_free(spi_host_device_t host_id);
esp_err_t spi_bus_add_device(spi_host_device_t host_id, const spi_device_interface_config_t * dev_config, spi_device_handle_t * handle);
esp_err_t spi_bus_remove_device(spi_device_handle_t handle);
esp_err_t spi_device_transmit(spi_device_handle_t handle, spi_transaction_t * trans_desc);
esp_err_t spi_device_polling_transmit(spi_device_handle_t handle, spi_transaction_t * trans_desc);
esp_err_t spi_device_acquire_bus(spi_device_handle_t device, TickType_t wait);
void      spi_device_release_bus(spi_device_handle_t dev);

typedef int i2c_port_num_t;
typedef enum { I2C_CLK_SRC_DEFAULT = 0, I2C_CLK_SRC_APB = 0 } i2c_clock_source_t;
typedef enum { I2C_ADDR_BIT_LEN_7 = 0, I2C_ADDR_BIT_LEN_10 = 1 } i2c_addr_bit_len_t;
typedef struct i2c_master_bus_t * i2c_master_bus_handle_t;
typedef struct i2c_master_dev_t * i2c_master_dev_handle_t;
typedef struct {
  i2c_port_num_t     i2c_port;
  gpio_num_t         sda_io_num;
  gpio_num_t         scl_io_num;
  i2c_clock_source_t clk_source;
  uint8_t            glitch_ignore_cnt;
  int                intr_priority;
  size_t             trans_queue_depth;
  struct { uint32_t enable_internal_pullup : 1; uint32_t allow_pd : 1; } flags;
} i2c_master_bus_config_t;
typedef struct {
  i2c_addr_bit_len_t dev_addr_length;
  uint16_t           device_address;
  uint32_t           scl_speed_hz;
  uint32_t           scl_wait_us;
  struct { uint32_t disable_ack_check : 1; } flags;
} i2c_device_config_t;
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t * bus_config, i2c_master_bus_handle_t * ret_bus_handle);
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t bus_handle);
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus_handle, const i2c_device_config_t * dev_config, i2c_master_dev_handle_t * ret_handle);
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t handle);
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t i2c_dev, const uint8_t * write_buffer, size_t write_size, int xfer_timeout_ms);
esp_err_t i2c_master_receive(i2c_master_dev_handle_t i2c_dev, uint8_t * read_buffer, size_t read_size, int xfer_timeout_ms);
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t i2c_dev, const uint8_t * write_buffer, size_t write_size, uint8_t * read_buffer, size_t read_size, int xfer_timeout_ms);
esp_err_t i2c_master_probe(i2c_master_bus_handle_t bus_handle, uint16_t address, int xfer_timeout_ms);


///////////////////////////////////////////////////////////////////////////////////////////////////
// NVS (stored in a file of the host, one per example)

typedef uint32_t nvs_handle_t;
typedef nvs_handle_t nvs_handle;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;
typedef nvs_open_mode_t nvs_open_mode;
typedef enum {
  NVS_TYPE_U8 = 0x01, NVS_TYPE_I8 = 0x11, NVS_TYPE_U16 = 0x02, NVS_TYPE_I16 = 0x12, NVS_TYPE_U32 = 0x04, NVS_TYPE_I32 = 0x14,
  NVS_TYPE_U64 = 0x08, NVS_TYPE_I64 = 0x18, NVS_TYPE_STR = 0x21, NVS_TYPE_BLOB = 0x42, NVS_TYPE_ANY = 0xff
} nvs_type_t;

#define ESP_ERR_NVS_BASE                0x1100
#define ESP_ERR_NVS_NOT_INITIALIZED     (ESP_ERR_NVS_BASE + 0x01)
#define ESP_ERR_NVS_NOT_FOUND           (ESP_ERR_NVS_BASE + 0x02)
#define ESP_ERR_NVS_TYPE_MISMATCH       (ESP_ERR_NVS_BASE + 0x03)
#define ESP_ERR_NVS_READ_ONLY           (ESP_ERR_NVS_BASE + 0x04)
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE    (ESP_ERR_NVS_BASE + 0x05)
#define ESP_ERR_NVS_INVALID_NAME        (ESP_ERR_NVS_BASE + 0x06)
#define ESP_ERR_NVS_INVALID_HANDLE      (ESP_ERR_NVS_BASE + 0x07)
#define ESP_ERR_NVS_INVALID_LENGTH      (ESP_ERR_NVS_BASE + 0x0c)
#define ESP_ERR_NVS_NO_FREE_PAGES       (ESP_ERR_NVS_BASE + 0x0d)
#define ESP_ERR_NVS_NEW_VERSION_FOUND   (ESP_ERR_NVS_BASE + 0x10)

esp_err_t nvs_flash_init(void);
esp_err_t nvs_flash_erase(void);
esp_err_t nvs_flash_deinit(void);
esp_err_t nvs_open(const char * namespace_name, nvs_open_mode_t open_mode, nvs_handle_t * out_handle);
void      nvs_close(nvs_handle_t handle);
esp_err_t nvs_commit(nvs_handle_t handle);
esp_err_t nvs_erase_key(nvs_handle_t handle, const char * key);
esp_err_t nvs_erase_all(nvs_handle_t handle);
esp_err_t nvs_find_key(nvs_handle_t handle, const char * key, nvs_type_t * out_type);
esp_err_t nvs_set_i8 (nvs_handle_t handle, const char * key, int8_t value);
esp_err_t nvs_set_u8 (nvs_handle_t handle, const char * key, uint8_t value);
esp_err_t nvs_set_i16(nvs_handle_t handle, const char * key, int16_t value);
esp_err_t nvs_set_u16(nvs_handle_t handle, const char * key, uint16_t value);
esp_err_t nvs_set_i32(nvs_handle_t handle, const char * key, int32_t value);
esp_err_t nvs_set_u32(nvs_handle_t handle, const char * key, uint32_t value);
esp_err_t nvs_set_i64(nvs_handle_t handle, const char * key, int64_t value);
esp_err_t nvs_set_u64(nvs_handle_t handle, const char * key, uint64_t value);
esp_err_t nvs_set_str(nvs_handle_t handle, const char * key, const char * value);
esp_err_t nvs_set_blob(nvs_handle_t handle, const char * key, const void * value, size_t length);
esp_err_t nvs_get_i8 (nvs_handle_t handle, const char * key, int8_t * out_value);
esp_err_t nvs_get_u8 (nvs_handle_t handle, const char * key, uint8_t * out_value);
esp_err_t nvs_get_i16(nvs_handle_t handle, const char * key, int16_t * out_value);
esp_err_t nvs_get_u16(nvs_handle_t handle, const char * key, uint16_t * out_value);
esp_err_t nvs_get_i32(nvs_handle_t handle, const char * key, int32_t * out_value);
esp_err_t nvs_get_u32(nvs_handle_t handle, const char * key, uint32_t * out_value);
esp_err_t nvs_get_i64(nvs_handle_t handle, const char * key, int64_t * out_value);
esp_err_t nvs_get_u64(nvs_handle_t handle, const char * key, uint64_t * out_value);
esp_err_t nvs_get_str(nvs_handle_t handle, const char * key, char * out_value, size_t * length);
esp_err_t nvs_get_blob(nvs_handle_t handle, const char * key, void * out_value, size_t * length);


///////////////////////////////////////////////////////////////////////////////////////////////////
// storage: SD card (SDSPI + FAT) and SPIFFS are host folders (see vfs.cpp)

typedef struct {
  uint32_t flags;
  int      slot;
  int      max_freq_khz;
  int      io_voltage;
  int      driver_strength;
  int      current_limit;
  void *   init;
  void *   deinit;
  int      command_timeout_ms;
} sdmmc_host_t;

typedef struct {
  char name[8];
  uint32_t capacity;
  uint32_t sector_size;
} sdmmc_cid_csd_t;

typedef struct {
  sdmmc_host_t host;
  sdmmc_cid_csd_t csd;
  uint32_t max_freq_khz;
} sdmmc_card_t;

#define SDSPI_DEFAULT_HOST            SPI2_HOST
#define SDMMC_FREQ_DEFAULT            20000
#define SDMMC_FREQ_HIGHSPEED          40000
#define SDSPI_HOST_DEFAULT()          { 0, SDSPI_DEFAULT_HOST, SDMMC_FREQ_DEFAULT, 3300, 0, 0, NULL, NULL, 0 }
#define SDSPI_SLOT_NO_CS              GPIO_NUM_NC
#define SDSPI_SLOT_NO_CD              GPIO_NUM_NC
#define SDSPI_SLOT_NO_WP              GPIO_NUM_NC
#define SDSPI_SLOT_NO_INT             GPIO_NUM_NC

typedef int sdspi_dev_handle_t;
typedef struct {
  spi_host_device_t host_id;
  gpio_num_t        gpio_cs;
  gpio_num_t        gpio_cd;
  gpio_num_t        gpio_wp;
  gpio_num_t        gpio_int;
  bool              gpio_wp_polarity;
  int               wait_for_miso;
} sdspi_device_config_t;

#define SDSPI_DEVICE_CONFIG_DEFAULT() { SDSPI_DEFAULT_HOST, GPIO_NUM_13, SDSPI_SLOT_NO_CD, SDSPI_SLOT_NO_WP, SDSPI_SLOT_NO_INT, false, 0 }

typedef struct {
  bool   format_if_mount_failed;
  int    max_files;
  size_t allocation_unit_size;
  bool   disk_status_check_enable;
  bool   use_one_fat;
} esp_vfs_fat_mount_config_t;
typedef esp_vfs_fat_mount_config_t esp_vfs_fat_sdmmc_mount_config_t;

esp_err_t esp_vfs_fat_sdspi_mount(const char * base_path, const sdmmc_host_t * host_config_input, const sdspi_device_config_t * slot_config,
                                  const esp_vfs_fat_mount_config_t * mount_config, sdmmc_card_t ** out_card);
esp_err_t esp_vfs_fat_sdcard_unmount(const char * base_path, sdmmc_card_t * card);
esp_err_t esp_vfs_fat_sdcard_format(const char * base_path, sdmmc_card_t * card);
esp_err_t esp_vfs_fat_info(const char * base_path, uint64_t * out_total_bytes, uint64_t * out_free_bytes);

typedef struct {
  const char * base_path;
  const char * partition_label;
  size_t       max_files;
  bool         format_if_mount_failed;
} esp_vfs_spiffs_conf_t;

esp_err_t esp_vfs_spiffs_register(const esp_vfs_spiffs_conf_t * conf);
esp_err_t esp_vfs_spiffs_unregister(const char * partition_label);
esp_err_t esp_spiffs_format(const char * partition_label);
esp_err_t esp_spiffs_info(const char * partition_label, size_t * total_bytes, size_t * used_bytes);
bool      esp_spiffs_mounted(const char * partition_label);

// emulator: maps an emulated mount point ("/SD", "/spiffs"...) to a host folder. Paths used by fopen(), stat(),
// opendir()... inside the example are translated by vfs.cpp.
void         emu_vfs_mount(const char * mountPath, const char * hostFolder);
void         emu_vfs_unmount(const char * mountPath);
const char * emu_vfs_hostFolder(const char * kind);   // "SD" or "spiffs"


///////////////////////////////////////////////////////////////////////////////////////////////////
// FatFs subset (f_getfree on "0:")

typedef unsigned int  UINT;
typedef unsigned char BYTE;
typedef uint16_t      WORD;
typedef uint32_t      DWORD;
typedef uint64_t      QWORD;
typedef DWORD         LBA_t;
typedef DWORD         FSIZE_t;
typedef char          TCHAR;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_NO_FILE, FR_NO_PATH, FR_INVALID_NAME, FR_DENIED,
               FR_EXIST, FR_INVALID_OBJECT, FR_WRITE_PROTECTED, FR_INVALID_DRIVE, FR_NOT_ENABLED, FR_NO_FILESYSTEM } FRESULT;
typedef struct {
  BYTE  fs_type;
  BYTE  pdrv;
  WORD  csize;
  WORD  ssize;
  DWORD n_fatent;
} FATFS;
FRESULT f_getfree(const TCHAR * path, DWORD * nclst, FATFS ** fatfs);
#define FF_MAX_SS 512
#define FF_MIN_SS 512


#ifdef __cplusplus
}
#endif
