#ifndef MICROPY_INCLUDED_G32S10_MPHALPORT_H
#define MICROPY_INCLUDED_G32S10_MPHALPORT_H

#include <stdint.h>
#include "py/mpconfig.h"

int mp_hal_stdin_rx_chr(void);
mp_uint_t mp_hal_stdout_tx_strn(const char *str, size_t len);
uintptr_t mp_hal_stdio_poll(uintptr_t poll_flags);
mp_uint_t mp_hal_ticks_ms(void);
mp_uint_t mp_hal_ticks_us(void);
mp_uint_t mp_hal_ticks_cpu(void);
void mp_hal_delay_ms(mp_uint_t ms);
void mp_hal_set_interrupt_char(int c);

#if defined(MICROPY_G32S10_ASYNCIO)
void mp_hal_wait_for_event(mp_int_t timeout_ms);
#define MICROPY_INTERNAL_WFE(timeout_ms) mp_hal_wait_for_event(timeout_ms)
#endif

#define mp_hal_delay_us(us)       mp_hal_delay_ms(((us) + 999) / 1000)

#endif /* MICROPY_INCLUDED_G32S10_MPHALPORT_H */
