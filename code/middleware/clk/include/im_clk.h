/**
 * @file im_clk.h
 * @brief Middleware-facing clock inspection APIs.
 */
#ifndef IM_CLK_H
#define IM_CLK_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t id;
    const char *name;
    const char *parent;
    bool enabled;
    bool gate_present;
    bool gate_enabled;
    bool busy;
    uint32_t enable_count;
    uint32_t rate_hz;
    uint32_t div_num;
    uint32_t div_den;
} im_clk_summary_t;

typedef void (*im_clk_summary_cb_t)(const im_clk_summary_t *node,
                                    void *user_ctx);

error_code_t im_clk_summary(im_clk_summary_cb_t callback, void *user_ctx);

/**
 * @brief Descriptor of one chip clock-gate control register.
 *
 * The register set is chip specific; a part may expose a different number of
 * registers at different addresses. Enumerate them with
 * im_clk_get_gate_reg_count()/im_clk_get_gate_reg_info() rather than assuming
 * a fixed layout.
 */
typedef struct {
    /** Register name, for example "AON_LPCLKGR". */
    const char *name;
    /** Absolute register address. */
    uintptr_t address;
    /** Current register value. */
    uint32_t value;
} im_clk_gate_reg_t;

/** @brief Number of clock-gate control registers exposed by this chip. */
error_code_t im_clk_get_gate_reg_count(uint32_t *count_out);

/**
 * @brief Read one clock-gate control register descriptor.
 * @param index Register index in the range [0, count).
 * @param info_out Receives the register descriptor.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_clk_get_gate_reg_info(uint32_t index,
                                      im_clk_gate_reg_t *info_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_CLK_H */
