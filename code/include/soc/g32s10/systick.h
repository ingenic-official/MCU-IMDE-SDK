#ifndef DRIVER_SYSTICK_H
#define DRIVER_SYSTICK_H

#include <stdint.h>

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MSEC_PER_SEC   1000L
#define USEC_PER_MSEC  1000L
#define NSEC_PER_USEC  1000L
#define NSEC_PER_MSEC  1000000L
#define USEC_PER_SEC   1000000L
#define NSEC_PER_SEC   1000000000L

typedef void (*systick_event_handler_t)(void);

error_code_t systick_init(void);
error_code_t systick_resume(void);
bool systick_is_initialized(void);
uint64_t systick_get_time_us(void);
uint64_t systick_get_time_ns(void);
uint64_t systick_get_time_ms(void);
void systick_delay_us(uint32_t delay_us);
void systick_delay_ms(uint32_t delay_ms);
void systick_set_event_callback(systick_event_handler_t callback);
void systick_set_next_time(uint64_t expires);
void systick_cancel_event(void);

#ifdef __cplusplus
}
#endif

#endif /* DRIVER_SYSTICK_H */
