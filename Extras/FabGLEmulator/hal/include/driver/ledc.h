// FabGL Emulator: LEDC (PWM) driver. There is no PWM output on the host: the calls only check their arguments.
#pragma once
#include "emu_idf.h"

typedef enum { LEDC_LOW_SPEED_MODE = 0, LEDC_SPEED_MODE_MAX } ledc_mode_t;
typedef enum { LEDC_TIMER_0 = 0, LEDC_TIMER_1, LEDC_TIMER_2, LEDC_TIMER_3, LEDC_TIMER_MAX } ledc_timer_t;
typedef enum { LEDC_CHANNEL_0 = 0, LEDC_CHANNEL_1, LEDC_CHANNEL_2, LEDC_CHANNEL_3, LEDC_CHANNEL_4, LEDC_CHANNEL_5,
               LEDC_CHANNEL_6, LEDC_CHANNEL_7, LEDC_CHANNEL_MAX } ledc_channel_t;
typedef enum { LEDC_TIMER_1_BIT = 1, LEDC_TIMER_8_BIT = 8, LEDC_TIMER_10_BIT = 10, LEDC_TIMER_13_BIT = 13,
               LEDC_TIMER_14_BIT = 14, LEDC_TIMER_BIT_MAX = 21 } ledc_timer_bit_t;
typedef enum { LEDC_AUTO_CLK = 0 } ledc_clk_cfg_t;
typedef enum { LEDC_INTR_DISABLE = 0 } ledc_intr_type_t;

typedef struct {
  ledc_mode_t      speed_mode;
  ledc_timer_bit_t duty_resolution;
  ledc_timer_t     timer_num;
  uint32_t         freq_hz;
  ledc_clk_cfg_t   clk_cfg;
  bool             deconfigure;
} ledc_timer_config_t;

typedef struct {
  int              gpio_num;
  ledc_mode_t      speed_mode;
  ledc_channel_t   channel;
  ledc_intr_type_t intr_type;
  ledc_timer_t     timer_sel;
  uint32_t         duty;
  int              hpoint;
} ledc_channel_config_t;

static inline esp_err_t ledc_timer_config(const ledc_timer_config_t * cfg)
{
  return cfg->timer_num < LEDC_TIMER_MAX && (cfg->deconfigure || cfg->freq_hz > 0) ? ESP_OK : ESP_ERR_INVALID_ARG;
}
static inline esp_err_t ledc_channel_config(const ledc_channel_config_t * cfg)
{
  return cfg->channel < LEDC_CHANNEL_MAX && cfg->gpio_num >= 0 ? ESP_OK : ESP_ERR_INVALID_ARG;
}
static inline esp_err_t ledc_set_duty(ledc_mode_t, ledc_channel_t, uint32_t)   { return ESP_OK; }
static inline esp_err_t ledc_update_duty(ledc_mode_t, ledc_channel_t)          { return ESP_OK; }
static inline esp_err_t ledc_stop(ledc_mode_t, ledc_channel_t, uint32_t)       { return ESP_OK; }
static inline esp_err_t ledc_timer_pause(ledc_mode_t, ledc_timer_t)            { return ESP_OK; }
