/**
 * @file v0_sram.c
 * @brief Copy V0 SRAM text and data sections from load memory (LMA) to SRAM (VMA).
 *
 * Called once during startup, before c_main(), when
 * CONFIG_G32S10_V0_RUN_IN_SRAM is enabled.  The linker places
 * the initial content of .sram_text and .sram_data in load memory via the
 * AT> directive; this function memcpy's them to their SRAM VMA.
 */
#include <stddef.h>
#include <string.h>

#include "im_config.h"

#if defined(CONFIG_G32S10_V0_RUN_IN_SRAM)

extern unsigned char __sram_text_start;
extern unsigned char __sram_text_end;
extern unsigned char __sram_text_load_start;

extern unsigned char __sram_data_start;
extern unsigned char __sram_data_end;
extern unsigned char __sram_data_load_start;

void v0_sram_text_init(void)
{
    size_t len;

    len = (size_t)(&__sram_text_end - &__sram_text_start);
    if (len > 0U) {
        memcpy(&__sram_text_start, &__sram_text_load_start, len);
    }

    len = (size_t)(&__sram_data_end - &__sram_data_start);
    if (len > 0U) {
        memcpy(&__sram_data_start, &__sram_data_load_start, len);
    }
}

#endif /* CONFIG_G32S10_V0_RUN_IN_SRAM */
