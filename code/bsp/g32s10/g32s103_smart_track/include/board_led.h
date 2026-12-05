/**
 * @file board_led.h
 * @brief G32S103 smart_track gimbal front-panel LED board setup.
 *
 * FACE_CHECK_PC00 drives the green LED and BAT_UV_PC01 the red battery-UV
 * LED, both through 1K resistors and active high. board_pinmux.c reserves
 * the pads as GPIO outputs low, so both LEDs stay dark until board_led_set()
 * turns them on.
 */
#ifndef BOARD_G32S103_SMART_TRACK_LED_H
#define BOARD_G32S103_SMART_TRACK_LED_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Front-panel LEDs on the gimbal housing. */
typedef enum {
    BOARD_LED_FACE_CHECK = 0, /**< Green LED, driven by FACE_CHECK_PC00 */
    BOARD_LED_BAT_UV,         /**< Red LED, driven by BAT_UV_PC01 */
} board_led_t;

/**
 * @brief Switch one front-panel LED on or off.
 * @param led LED to drive.
 * @param on true to drive its control pad high, false to leave it dark.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for an unknown LED, or the
 *         GPIO error.
 * @note Call from task context, after board_pinmux_init(): both pads are muxed
 *       there as GPIO outputs, so this only drives them.
 */
error_code_t board_led_set(board_led_t led, bool on);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S103_SMART_TRACK_LED_H */
