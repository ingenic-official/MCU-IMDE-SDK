/* STUB: log macros; real write is adapt/esp_log.c. keep. */
#ifndef ESP_LOG_H
#define ESP_LOG_H

#include <stdint.h>

typedef enum {
	ESP_LOG_NONE = 0,
	ESP_LOG_ERROR,
	ESP_LOG_WARN,
	ESP_LOG_INFO,
	ESP_LOG_DEBUG,
	ESP_LOG_VERBOSE
} esp_log_level_t;

#define LOG_FORMAT(letter, format) #letter " (%u) %s: " format "\n"

uint32_t esp_log_timestamp(void);
void esp_log_write(int level, const char *tag, const char *fmt, ...);
void esp_log_buffer_hex_internal(const char *tag, const void *buf, uint16_t len, int level);

#define ESP_LOGE(tag, format, ...) \
	esp_log_write(ESP_LOG_ERROR, tag, LOG_FORMAT(E, format), esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGW(tag, format, ...) \
	esp_log_write(ESP_LOG_WARN, tag, LOG_FORMAT(W, format), esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGI(tag, format, ...) \
	esp_log_write(ESP_LOG_INFO, tag, LOG_FORMAT(I, format), esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGD(tag, format, ...) \
	esp_log_write(ESP_LOG_DEBUG, tag, LOG_FORMAT(D, format), esp_log_timestamp(), tag, ##__VA_ARGS__)
#define ESP_LOGV(tag, format, ...) \
	esp_log_write(ESP_LOG_VERBOSE, tag, LOG_FORMAT(V, format), esp_log_timestamp(), tag, ##__VA_ARGS__)

#endif
