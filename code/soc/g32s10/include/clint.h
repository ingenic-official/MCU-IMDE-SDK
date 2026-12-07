#ifndef CLINT_H
#define CLINT_H

#include "im_config.h"
#include "im_types.h"
#include "base.h"

#ifdef __cplusplus
extern "C" {
#endif


#if defined(CONFIG_BUILD_CORE_V0)
#define CLINT_BASE                 CLINT_CTRL_LP_IOBASE
#elif defined(CONFIG_BUILD_CORE_V1)
#define CLINT_BASE                 CLINT_CTRL_HP_IOBASE
#else
#error No supported core CLINT base selected.
#endif

#define CLINT_MSIP_OFFSET(n)       (0x0000U + ((n) * 0x4U))
#define CLINT_MSIP_PENDING_MASK    ((uint32_t)0x00000001UL)
#define CLINT_MTIMECMPL_OFFSET(n)  (0x4000U + ((n) * 0x8U))
#define CLINT_MTIMECMPH_OFFSET(n)  (0x4004U + ((n) * 0x8U))
#define CLINT_MTIMEL_OFFSET        0xBFF8U
#define CLINT_MTIMEH_OFFSET        0xBFFCU

#ifdef __cplusplus
}
#endif

#endif /* CLINT_H */
