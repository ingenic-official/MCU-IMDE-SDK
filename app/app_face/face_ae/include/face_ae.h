#ifndef FACE_AE_H
#define FACE_AE_H

#include <stdbool.h>
#include "im_ae.h"
#include "ivs_common.h"
#include "im_face_cfg.h"
#include "im_vf_types.h"

typedef enum {
    IM_FACE_AE_TARGET_NONE = 0,
    IM_FACE_AE_TARGET_HEAD,
    IM_FACE_AE_TARGET_FACE,
} im_face_ae_target_t;

void im_face_ae_init(void);
void im_face_ae_reset(void);
void im_face_ae_deinit(void);
/* Apply the setting page values to the running instance and persist them.
 * @return 0 on success or when the instance is not running, -1 when the writeback failed. */
int im_face_ae_set_param(const im_face_rec_param *param);

/**
 * @brief Publish the RGB AE values in effect to the shared face parameter.
 *
 * The three scene targets are owned by the instance INI, so the setting page reads them from
 * the running instance; the AE switch is the face parameter's own value.
 *
 * @param param Face parameter to update.
 * @return true when the values were written, false when param is NULL or the instance is not
 *         initialized.
 */
bool im_face_ae_get_param(im_face_rec_param *param);
/**
 * @brief Meter one RGB frame.
 *
 * The image handed to AE carries its own pixel format and byte stride, so the
 * frame passed to IMAE keeps the real layout instead of assuming a tight row.
 * A layout IMAE cannot meter is logged and not metered.
 *
 * @param image Frame to meter; must share the coordinate system of max_rect.
 * @param max_rect Tracking rect used as the metering target; NULL means no target.
 * @param target_type Current target type; NONE selects the global metering policy.
 */
void im_face_ae_process(const im_vf_image_t *image, const IVSRect *max_rect,
                        im_face_ae_target_t target_type);

/**
 * @brief Get the most recent AE result for the given RGB frame.
 *
 * Returns true only when frame_header matches the RGB frame that last ran AE, so diagnostics never cross frames.
 *
 * @param frame_header Current RGB frame header.
 * @param result Output AE result: the fields a caller acts on.
 * @param debug Output diagnostics of the same frame, for the JPEG metadata.
 * @return true when both were written, false when the frame carries no valid AE result.
 */
bool im_face_ae_get_frame_result(const im_vf_image_t *frame_header,
                                 im_ae_result_t *result,
                                 im_ae_debug_t *debug);

#endif
