#include "esp_log.h"

#include <stdarg.h>
#include <stdio.h>

#include "aic_log.h"
#include "rtos_port.h"

uint32_t esp_log_timestamp(void)
{
	return (uint32_t)aicwf_rtos_now(false);
}

void esp_log_write(int level, const char *tag, const char *fmt, ...)
{
	va_list ap;
	char buf[256];
	int n;

	(void)level;
	(void)tag;
	if (fmt == NULL) {
		return;
	}
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0) {
		aicwf_log_printf("%s", buf);
	}
}

void esp_log_buffer_hex_internal(const char *tag, const void *buf, uint16_t len, int level)
{
	const uint8_t *p = (const uint8_t *)buf;
	char line[80];
	uint16_t i;
	int n;

	(void)level;
	if (p == NULL) {
		return;
	}
	for (i = 0; i < len; i += 16) {
		uint16_t j;
		uint16_t chunk = (uint16_t)(len - i);
		if (chunk > 16) {
			chunk = 16;
		}
		n = snprintf(line, sizeof(line), "%s:", tag != NULL ? tag : "hex");
		if (n < 0) {
			n = 0;
		}
		for (j = 0; j < chunk && n < (int)sizeof(line) - 4; j++) {
			int w = snprintf(line + n, sizeof(line) - (size_t)n, " %02x", p[i + j]);
			if (w <= 0) {
				break;
			}
			n += w;
		}
		aicwf_log_printf("%s\n", line);
	}
}
