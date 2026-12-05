/**
 * @file fb_dpu.h
 * @brief DPU-backed framebuffer registration.
 */
#ifndef FB_DPU_H
#define FB_DPU_H

#include "im_error.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register a DPU framebuffer device.
 * @param panel Static panel description used when the framebuffer is opened.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid panel, or an
 *         error from fb_register_device().
 * @note Call once during system initialization before concurrent framebuffer use.
 *       Repeated registration returns IM_ERR_ALREADY_REGISTERED.
 */
error_code_t fb_dpu_register(const lcd_panel_t *panel);

#ifdef __cplusplus
}
#endif

#endif /* FB_DPU_H */
