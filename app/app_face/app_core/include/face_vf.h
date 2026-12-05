#ifndef FACE_VF_H
#define FACE_VF_H

#include <stdbool.h>
#include <stdint.h>
#include "im_vf.h"

/**
 * @brief Prepare camera streams, display boxes and the LVGL provider.
 * @return IM_VF_OK on success; otherwise an IMVF error.
 * @note Task context only. On failure, call deinit to release retained state.
 */
int im_face_vf_init(void);
/**
 * @brief Start capture and hand presentation from native LVGL to the graph.
 * @return IM_VF_OK on success; otherwise stop/deinit must recover the graph.
 * @note Task context only; the caller must not hold the GUI mutex.
 */
int im_face_vf_start(void);
/**
 * @brief Return the panel to native LVGL and stop graph workers.
 * @return IM_VF_OK on success; failure retains resources for a retry.
 * @note Task context only; the caller must not hold the GUI mutex.
 */
int im_face_vf_stop(void);
/**
 * @brief Stop the graph and release its display adapter.
 * @return IM_VF_OK on success; failure retains remaining resources for retry.
 * @note Do not free graph consumers until stop has succeeded.
 */
int im_face_vf_deinit(void);

im_vf_graph_t *im_face_vf_graph(void);
int im_face_vf_set_display_source(int display_source);

void *im_face_vf_get_camera_handle(uint8_t camera_id);

#endif

