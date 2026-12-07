#ifndef FACE_REC_H
#define FACE_REC_H

#include "ivs_common.h"
#include "im_ae.h"
#include "face_types.h"
#include "face_common.h"

/* Diagnostic info for one RGB recognition frame, gathered by face_rec.c for the image-save module to serialize. */
typedef struct {
    /* Largest face rect (single, flattened fields) */
    bool box_valid;      /* True when the max face rect is valid */
    int box_x;
    int box_y;
    int box_w;
    int box_h;
    int track_id;

    /* Largest visible head rect (single, flattened fields) */
    bool head_box_valid; /* True when the max visible head rect is valid */
    int head_box_x;
    int head_box_y;
    int head_box_w;
    int head_box_h;
    int head_track_id;

    /* Detection */
    float det_conf_th;
    float confidence;

    /* Quality */
    float yaw_th;
    float pitch_th;
    float roll_th;
    float blur_th;
    float yaw;
    float pitch;
    float roll;
    float blur_score;

    /* Matching */
    float compare_th;
    float min_dist;
    float compare_score;
    uint32_t feature_id;
    char feature_name[IM_MAX_NAME_LENGTH];

    /* RGB AE */
    bool rgb_ae_valid;
    im_ae_result_t rgb_ae;
    im_ae_debug_t rgb_ae_debug;

    /* Liveness (filled in RGB liveness mode; supplied by the IR-side debug in IR mode) */
    float alive_th;
    float live_score;
    float brightness;
    int liveness_result;
} face_rec_debug_info_t;

void im_face_rec_reset(void);
int im_face_rec_handle_frame(const im_vf_image_t *frame);

/* Get the diagnostic info of the most recent RGB recognition frame. */
const face_rec_debug_info_t *im_face_rec_get_debug_info(void);

/* Stop the recognition prompt still playing, so the player task can be released. */
void im_face_rec_stop_prompt(void);

#endif
