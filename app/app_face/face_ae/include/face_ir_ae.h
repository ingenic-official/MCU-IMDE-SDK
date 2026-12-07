#ifndef FACE_IR_AE_H
#define FACE_IR_AE_H

#include <stdbool.h>
#include "im_ae.h"
#include "ivs_common.h"
#include "im_vf_types.h"
#include "im_face_cfg.h"

typedef enum {
    IM_FACE_IR_AE_TARGET_NONE = 0,
    IM_FACE_IR_AE_TARGET_HEAD,
    IM_FACE_IR_AE_TARGET_FACE,
} im_face_ir_ae_target_t;

/**
 * Initialize the face_ir hardware-AE context.
 *
 */
void im_face_ir_ae_init(void);

/**
 * Release the face_ir hardware-AE context.
 *
 * Cleans up the sensor0 hardware-AE controller state when the face_ir app exits; init must be called again before frames can be processed.
 */
void im_face_ir_ae_deinit(void);

/**
 * face_ir hardware-AE refresh entry after the setting page saves or resets the face AE parameters.
 *
 * Re-syncs the AE switch and the normal/low-light/high-light scene targets from the face config; ignored when not initialized.
 *
 * @return 0 on success or when the instance is not running, -1 when the INI writeback failed.
 */
int im_face_ir_ae_on_param_changed(void);

/**
 * Publish the IR AE values in effect to the shared face parameter.
 *
 * The three scene targets are owned by the instance INI, so the setting page reads them from
 * the running instance; the AE switch is the face parameter's own value.
 *
 * @param param Face parameter to update.
 * @return true when the values were written, false when param is NULL or the instance is not
 *         initialized.
 */
bool im_face_ir_ae_get_param(im_face_rec_param *param);

/**
 * Run sensor0 hardware AE control on one IR frame.
 *
 * The image carries its own pixel format and row span, so the frame handed to
 * IMAE keeps the real layout instead of assuming a tight row.
 *
 * @param image Current IR frame; must share the coordinate system of target_rect.
 * @param target_rect Current AE target rect, either a face rect or a head rect; NULL when there is no target.
 * @param target_type Current target type; NONE selects the global metering policy.
 */
void im_face_ir_ae_process(const im_vf_image_t *image,
                           const IVSRect *target_rect,
                           im_face_ir_ae_target_t target_type);

/**
 * Get the most recent AE result for the given IR frame.
 *
 * Returns true only when frame_header matches the IR frame that last ran AE, so diagnostics never cross frames.
 *
 * @param frame_header Current IR frame header.
 * @param result Output AE result: the fields a caller acts on.
 * @param debug Output diagnostics of the same frame, for the JPEG metadata.
 * @return true when both were written, false when the frame carries no valid AE result.
 */
bool im_face_ir_ae_get_frame_result(const im_vf_image_t *frame_header,
                                    im_ae_result_t *result,
                                    im_ae_debug_t *debug);

#endif
