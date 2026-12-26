/**
 * @file psram_info.h
 * @brief G32S10 PSRAM controller model and capacity discovery.
 */
#ifndef SOC_G32S10_PSRAM_INFO_H
#define SOC_G32S10_PSRAM_INFO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Information for one supported PSRAM model. */
typedef struct im_psram_model_info {
    const char *name;
    uint32_t type;
    uint32_t x16;
    uint32_t size_bytes;
} im_psram_model_info_t;

/**
 * @brief Read the PSRAM controller CFG register.
 *
 * SPL programs this register from the model selected at boot, so it remains a
 * reliable description of the current boot even when eFuse is still blank.
 *
 * This is a read-only diagnostic accessor for boot and SLT commands that need
 * the raw controller value when the model is unknown or mismatched. Normal
 * callers should use the typed model and capacity queries below.
 */
uint32_t im_psram_get_cfg_reg(void);

/**
 * @brief Find the model configured in the active PSRAM controller.
 * @return Matching model, or NULL when the controller contains an unknown key.
 */
const im_psram_model_info_t *im_psram_get_model_info(void);

/** @brief Return the active model name, or NULL when it cannot be identified. */
const char *im_psram_get_model_name(void);

/** @brief Return the active PSRAM capacity in bytes, or 0 when unknown. */
uint32_t im_psram_get_size_bytes(void);

/**
 * @brief Report PSRAM discovery and RTOS heap initialization at boot.
 *
 * The caller must initialize the console before invoking this function.
 *
 * @param heap_detected Result returned by im_heap_init().
 */
void im_psram_show_info(bool heap_detected);

#ifdef __cplusplus
}
#endif

#endif /* SOC_G32S10_PSRAM_INFO_H */
