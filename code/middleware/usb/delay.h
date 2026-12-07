#ifndef USB_DELAY_COMPAT_H
#define USB_DELAY_COMPAT_H

#include <stdint.h>

#include "systick.h"

static inline void ndelay(unsigned int ns)
{
    systick_delay_us((uint32_t)((ns + 999U) / 1000U));
}

static inline void udelay(unsigned int us)
{
    systick_delay_us((uint32_t)us);
}

static inline void mdelay(unsigned int ms)
{
    systick_delay_ms((uint32_t)ms);
}

#endif /* USB_DELAY_COMPAT_H */
