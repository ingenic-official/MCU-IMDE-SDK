/* STUB: btc_spp.c FreeRTOS types; drop when ESP SPP VFS path is ifdef'd out. */
#ifndef ADAPT_FREERTOS_H
#define ADAPT_FREERTOS_H

#include <stddef.h>
#include <stdint.h>
#include <assert.h>

typedef int BaseType_t;
typedef uint32_t TickType_t;
typedef uint32_t UBaseType_t;

#ifndef pdFALSE
#define pdFALSE 0
#endif
#ifndef pdTRUE
#define pdTRUE 1
#endif
#ifndef pdPASS
#define pdPASS pdTRUE
#endif
#ifndef pdFAIL
#define pdFAIL pdFALSE
#endif

#ifndef portMAX_DELAY
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#endif
#ifndef portTICK_PERIOD_MS
#define portTICK_PERIOD_MS 1
#endif

#endif
