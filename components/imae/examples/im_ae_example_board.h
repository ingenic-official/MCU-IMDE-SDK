/**
 * @file im_ae_example_board.h
 * @brief The board the example runs on: camera wiring, IR fill light and panel.
 *
 *     im_ae_example_board_init();  // camera, light and panel up
 *     ...                          // the example's own capture and display
 *     im_ae_example_board_deinit();
 */
#ifndef IM_AE_EXAMPLE_BOARD_H
#define IM_AE_EXAMPLE_BOARD_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 480x854 MIPI DSI panel, driven through the framebuffer. */
#define IMAE_EXAMPLE_BOARD_PANEL_WIDTH  480U
#define IMAE_EXAMPLE_BOARD_PANEL_HEIGHT 854U

/**
 * @brief Camera module this board runs.
 * @return Controller number of the module the board wires, registers and meters.
 * @note The board owns the choice, because it knows which module sits on which
 *       controller; call it before the capture graph opens the device.
 */
uint32_t im_ae_example_board_camera(void);

/**
 * @brief Register the selected camera, light its fill light and power the panel.
 * @return IM_OK on success; otherwise the error that stopped bring-up.
 * @note Call first, before any capture or display path opens the device. A
 *       missing fill light is logged and does not fail the call.
 */
error_code_t im_ae_example_board_init(void);

/**
 * @brief Cut the enabled panel backlight and the selected camera's fill light.
 * @note Call last: the backlight feeds the MIPI D-PHY boost rail.
 */
void im_ae_example_board_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_EXAMPLE_BOARD_H */
