#ifndef HAL_PLIC_H
#define HAL_PLIC_H

#include "im_config.h"

#if defined(CONFIG_DRIVER_PLIC_V0) && !defined(CONFIG_DRIVER_PLIC_V1)
#include "hal_v0_plic.h"
#elif defined(CONFIG_DRIVER_PLIC_V1) && !defined(CONFIG_DRIVER_PLIC_V0)
#include "hal_v1_plic.h"
#else
#error Exactly one PLIC HAL variant must be selected.
#endif

#endif /* HAL_PLIC_H */
