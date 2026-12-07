#ifndef CPU_CACHE_H
#define CPU_CACHE_H

#include "im_cache.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CACHE_LINESIZE          IM_CACHE_MAX_LINE_SIZE_BYTES
#define MIMPID_CACHE_CONFIG     0x002C4400UL
#define MARCHID_CACHE_CONFIG    MIMPID_CACHE_CONFIG

#define L1CACHE_CIVA_DCACHE(addr) \
    __asm__ volatile("csrrw x0, 0x800, %0" : : "r"(addr) : "memory")
#define L1CACHE_CIVA_ICACHE(addr) \
    __asm__ volatile("csrrw x0, 0x801, %0" : : "r"(addr) : "memory")
#define L2CACHE_CIVA(addr) \
    __asm__ volatile("csrrw x0, 0x5c2, %0" : : "r"(addr) : "memory")
#define CACHE_CISW_DCACHE(set_way) \
    __asm__ volatile("csrrw x0, 0x5c4, %0" : : "r"(set_way) : "memory")
#define CACHE_CISW_ICACHE(set_way) \
    __asm__ volatile("csrrw x0, 0x5c5, %0" : : "r"(set_way) : "memory")
#define CACHE_CISW_L2CACHE(set_way) \
    __asm__ volatile("csrrw x0, 0x5c6, %0" : : "r"(set_way) : "memory")
#define DCACHE_PREF(addr) \
    __asm__ volatile("csrrw x0, 0x808, %0" : : "r"(addr) : "memory")
#define SYNC_IO() \
    __asm__ volatile("csrrw x0, 0x802, x0" : : : "memory")
#define SYNC_IC() \
    __asm__ volatile("csrrw x0, 0x803, x0" : : : "memory")
#define FENCE() \
    __asm__ volatile("fence" : : : "memory")
#define FENCE_I() \
    __asm__ volatile("fence.i" : : : "memory")

#ifdef __cplusplus
}
#endif

#endif /* CPU_CACHE_H */
