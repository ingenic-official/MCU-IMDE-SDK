/**
 * @file board_display.h
 * @brief Application-owned display board interface used by DPU examples.
 */
#ifndef DPU_BOARD_DISPLAY_H
#define DPU_BOARD_DISPLAY_H

#include <stdbool.h>

#include "im_error.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Board resources consumed by a DPU example. */
typedef struct {
    /** Apply board pinmux, display pins, and the panel control signals. */
    error_code_t (*init)(void);
    /** Return the panel after init() has bound its board signals. */
    const lcd_panel_t *(*panel_get)(void);
    /** Enable or disable the panel backlight. */
    error_code_t (*backlight_set)(bool enabled);
} board_display_config_t;

/** Board configuration supplied by the selected application. */
extern const board_display_config_t board_display_config;

#ifdef __cplusplus
}
#endif

#endif /* DPU_BOARD_DISPLAY_H */
