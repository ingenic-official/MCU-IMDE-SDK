/**
 * @file board_led.h
 * @brief G32S107 EVB fill light board setup.
 *
 * CON4 carries an IR LED string and a white LED string, fed from VCC5V and
 * switched by IRLED_EN (PB14) and WLED_EN (PB15), active high.
 * board_pinmux.c reserves both pads as GPIO outputs low, so both lights are
 * dark until board_led_set() turns them on.
 */
#ifndef BOARD_G32S107_EVB_LED_H
#define BOARD_G32S107_EVB_LED_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Fill lights on the CON4 connector. */
typedef enum {
    BOARD_LED_IR = 0, /**< Infrared string, used with the IR camera module */
    BOARD_LED_WHITE,  /**< White string, used as colour fill */
} board_led_t;

/**
 * @brief Switch one fill light on or off.
 * @param led Fill light to drive.
 * @param on true to drive its control pad high, false to leave it dark.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for an unknown light, or the
 *         GPIO error.
 * @note Call from task context, after board_pinmux_init(): both pads are muxed
 *       there as GPIO outputs, so this only drives them.
 */
error_code_t board_led_set(board_led_t led, bool on);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S107_EVB_LED_H */
