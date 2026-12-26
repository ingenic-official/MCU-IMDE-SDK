/**
 * @file smart_track_alg.h
 * @brief Smart-track detection algorithm wrapper.
 */
#ifndef __SMART_TRACK_ALG_H__
#define __SMART_TRACK_ALG_H__

#include "im_config.h"
#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "ivs_interface.h"
#include "smart_track_app.h"

/**
 * @brief Detection model selected for an algorithm instance.
 */
typedef enum {
    MODEL_TYPE_PERSON_DET,  /**< Person head detection with ReID. */
    MODEL_TYPE_GESTURE_DET, /**< Gesture detection. */
} model_type;

/**
 * @brief Run one inference pass on a frame.
 *
 * For the person model, @p frame_delta_pixels and @p motor_track_id steer the
 * tracker; for the gesture model, @p obj_info selects the person box to
 * analyse.
 *
 * @param interface Algorithm instance created by jz_smart_track_alg_init().
 * @param obj_info Person detection result that carries the gesture target box;
 *                 may be NULL for the person model.
 * @param frame Frame to process.
 * @param[out] result Receives the algorithm-specific result.
 * @param type Model type of the instance.
 * @param frame_delta_pixels Horizontal image shift caused by the motor since
 *                           the previous frame, in pixels.
 * @param motor_track_id Tracking id currently followed by the motor; 0 when
 *                       no target is tracked.
 * @param time_stats Stage handles used for timing; must not be NULL.
 * @return 0 on success, negative on failure.
 */
int jz_smart_track_alg_run(IMPIVSInterface *interface, multiobject_info *obj_info, IVSFrame *frame, void **result,
                           model_type type, int frame_delta_pixels, int motor_track_id,
                           jz_smart_track_time_stats *time_stats);

/**
 * @brief Create and initialise a detection algorithm instance.
 *
 * TNPU must already be initialized by the application entry. The product build
 * loads one combined MGK from raw Flash on the first call. Person and gesture
 * interfaces share its buffer; model_type selects the network. The LCD/launcher
 * build passes the combined MGK filesystem path instead.
 *
 * @param grp_num Reserved; currently unused.
 * @param chn_num Reserved; currently unused.
 * @param[out] interface Receives the created instance.
 * @param type Model to load.
 * @return 0 on success, -1 on failure.
 * @note Call from the detection task; serialize init/uninit/flash_release.
 */
int jz_smart_track_alg_init(int grp_num, int chn_num, IMPIVSInterface **interface, model_type type);

/**
 * @brief Destroy a detection algorithm instance.
 * @param chn_num Reserved; currently unused.
 * @param interface Instance returned by jz_smart_track_alg_init(); must not be NULL.
 * @return 0 on success, -1 if interface is NULL.
 * @note Call once per successful init from the detection task. Serialize with
 *       other init/uninit calls and release the model only after all exits.
 */
int jz_smart_track_alg_uninit(int chn_num, IMPIVSInterface *interface);

#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
/**
 * @brief Release the shared combined model buffer loaded from Flash.
 *
 * Must only be called after every interface returned by
 * jz_smart_track_alg_init() exited, because the TNPU reads the buffers through
 * their physical addresses while an interface is alive. An early call logs an
 * error and keeps the buffer. Task context; serialize with init/uninit.
 */
void jz_smart_track_alg_flash_release(void);
#endif

#endif /* __SMART_TRACK_ALG_H__ */
