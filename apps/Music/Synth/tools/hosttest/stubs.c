// Functions of ESP-IDF, without their headers. See stubs.cpp

#include <stdlib.h>

char I2S0[4096];

void * heap_caps_malloc(size_t size, unsigned caps) { (void) caps; return calloc(1, size); }
void   heap_caps_free(void * p)                     { free(p); }

#define STUB(name) int name(void) { return 0; }

STUB(emu_enterCritical) STUB(emu_exitCritical)
STUB(esp_intr_free) STUB(esp_log_timestamp) STUB(esp_log_write)
STUB(esp_timer_create) STUB(esp_timer_delete) STUB(esp_timer_start_periodic) STUB(esp_timer_stop)
long long esp_timer_get_time(void) { return 0; }
STUB(sdm_channel_disable) STUB(sdm_channel_enable) STUB(sdm_channel_set_pulse_density) STUB(sdm_del_channel) STUB(sdm_new_channel)
STUB(vTaskDelay) STUB(vTaskDelete) STUB(xTaskCreatePinnedToCore)
