/**
 * @file smart_track_ae.h
 * @brief Software auto-exposure input for the smart-track pipeline.
 */
#ifndef __SMART_TRACK_AE_H__
#define __SMART_TRACK_AE_H__

#include <stdint.h>
#include <stdbool.h>
#include "ivs_common.h"
#include "im_vf_types.h"

#define SMART_TRACK_AE_CFG_INI_PATH "/fs/smart_track/config/smart_track_ae_gc0308.ini"

/**
 * @brief Auto-exposure scene derived from the tracking state.
 */
typedef enum {
    SMART_TRACK_AE_SCENE_NO_TRACK = 0, /**< No target is being tracked. */
    SMART_TRACK_AE_SCENE_TRACK,        /**< A target is being tracked. */
} smart_track_ae_scene_t;

/**
 * @brief One frame of software auto-exposure input.
 */
typedef struct {
    smart_track_ae_scene_t scene; /**< Tracking state for this frame. */
    const im_vf_image_t *image;   /**< NV12 frame handed to AE; its row span is metered. */
    int track_id;                 /**< Algorithm tracking id of the target. */
    int lost_cnt;                 /**< Consecutive frames the target has been lost. */
    const IVSRect *person_box;    /**< Person box in frame coordinates; may be NULL. */
    const IVSRect *head_box;      /**< Head box in frame coordinates; may be NULL. */
} smart_track_ae_input_t;

/**
 * @brief Initialise the software auto-exposure module.
 */
void jz_smart_track_ae_init(void);

/**
 * @brief De-initialise the software auto-exposure module.
 */
void jz_smart_track_ae_deinit(void);

/**
 * @brief Meter one frame and update the sensor exposure.
 *
 * Uses the head box as the metering region when it is available, otherwise the
 * person box. The call is ignored when the module is not ready or @p input or
 * its frame is NULL.
 *
 * @param input Frame and tracking state to meter.
 */
void jz_smart_track_ae_process(const smart_track_ae_input_t *input);

#endif /* __SMART_TRACK_AE_H__ */
