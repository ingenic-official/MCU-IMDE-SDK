/**
 * @file im_ae_example.h
 * @brief Entry point of the example application.
 *
 * main.c calls im_ae_example_run() once; the example itself is an IMVF graph
 * that owns the camera and the display, and the application meters the frames it
 * delivers.
 */
#ifndef IM_AE_EXAMPLE_H
#define IM_AE_EXAMPLE_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Run the IMVF example: graph capture, display and frame metering.
 * @return IM_OK when the example ended cleanly; otherwise the error that stopped
 *         it. Frames are metered until the graph or the AE side reports an error.
 * @note Blocking: the calling task waits on delivered frames. Call
 *       im_ae_example_board_init() first; it powers the panel before frames arrive.
 */
error_code_t im_ae_example_run(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_EXAMPLE_H */
