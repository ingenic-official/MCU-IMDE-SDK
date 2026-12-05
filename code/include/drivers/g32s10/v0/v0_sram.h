/**
 * @file v0_sram.h
 * @brief V0 SRAM section attribute macros.
 *
 * When CONFIG_G32S10_V0_RUN_IN_SRAM is enabled these macros place the
 * decorated function or variable in the on-chip SRAM (0x12000000).
 * Otherwise they expand to nothing and the object stays in normal PSRAM/load memory
 * sections.
 */
#ifndef V0_SRAM_H
#define V0_SRAM_H

#include "im_config.h"

#if defined(CONFIG_G32S10_V0_RUN_IN_SRAM) && defined(CONFIG_BUILD_CORE_V0)

#define V0_SRAM_TEXT  __attribute__((section(".sram_text")))
#define V0_SRAM_DATA  __attribute__((section(".sram_data")))
#define V0_SRAM_BSS   __attribute__((section(".sram_bss")))

#else

#define V0_SRAM_TEXT
#define V0_SRAM_DATA
#define V0_SRAM_BSS

#endif

#endif /* V0_SRAM_H */
