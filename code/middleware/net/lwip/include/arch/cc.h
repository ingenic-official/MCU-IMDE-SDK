/**
 * @file cc.h
 * @brief lwIP compiler/architecture glue for Ingenic SDK.
 */
#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stdlib.h>
#include <sys/time.h>

#include "im_check.h"

#define LWIP_TIMEVAL_PRIVATE 0
#define LWIP_PROVIDE_ERRNO

#define LWIP_PLATFORM_ASSERT(x) \
    do { \
        im_check_assert_failed("LWIP", (x), __FILE__, (uint32_t)__LINE__); \
    } while (0)

#define LWIP_RAND() ((u32_t)rand())

#endif /* LWIP_ARCH_CC_H */
