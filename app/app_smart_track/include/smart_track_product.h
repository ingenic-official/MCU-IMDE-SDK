/**
 * @file smart_track_product.h
 * @brief Cross-thread controls for the Smart Track product.
 */
#ifndef SMART_TRACK_PRODUCT_H
#define SMART_TRACK_PRODUCT_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

/**
 * @brief Queue a short-click sequence for the product worker without blocking.
 * @param click_count Count of debounced short presses, from 1 to 3.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, or IM_ERR_BUSY if full.
 * @note Call from the power thread. Only the product worker acts on the click.
 */
error_code_t smart_track_product_post_click(uint8_t click_count);

/**
 * @brief Read the published manual rotation state from the power thread.
 * @return True while the product is in a manual rotation mode.
 */
bool smart_track_product_is_manual(void);

/**
 * @brief Read the published tracking lock state from the LED thread.
 * @return True while auto tracking has a valid target ID that is not lost.
 */
bool smart_track_product_is_locked(void);

#endif /* SMART_TRACK_PRODUCT_H */
