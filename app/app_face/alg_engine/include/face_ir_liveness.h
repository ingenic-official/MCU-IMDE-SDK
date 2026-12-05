#ifndef FACE_IR_LIVENESS_H
#define FACE_IR_LIVENESS_H

#include <stdbool.h>
#include <stddef.h>
#include "im_ae.h"
#include "face_types.h"
#include "im_vf.h"

struct IMPIVSInterface;

/* Diagnostic info for one IR liveness frame, gathered by face_ir_liveness.c for the image-save module to serialize. */
typedef struct {
    /* Largest face rect (single, flattened fields) */
    bool box_valid;
    int box_x;
    int box_y;
    int box_w;
    int box_h;
    int track_id;

    /* Largest visible head rect (single, flattened fields) */
    bool head_box_valid;
    int head_box_x;
    int head_box_y;
    int head_box_w;
    int head_box_h;
    int head_track_id;

    /* Liveness */
    float alive_th;
    float live_score;
    float brightness;
    int liveness_result;

    /* IR AE */
    bool ir_ae_valid;
    im_ae_result_t ir_ae;
    im_ae_debug_t ir_ae_debug;
} face_liveness_debug_info_t;

// Initialize the face_ir pipeline: bind the im_vf graph, allocate the IR data buffers and register the IR data service.
int im_face_ir_init(im_vf_graph_t *graph, size_t capacity, size_t max_data_size);

// Release the subscriptions and buffers of the face_ir input pipeline.
void im_face_ir_deinit(void);

// Start face_ir runtime processing: initialize IR AE and allow IR data to be queued.
void im_face_ir_start(void);

// Stop the face_ir input pipeline
void im_face_ir_stop(void);

// Process one IR frame: detection, hardware AE, IR liveness and resource release, then output the liveness result
int im_face_ir_process_liveness(struct IMPIVSInterface *interface,
                                float alive_th,
                                float *live_score,
                                int *liveness_result,
                                float *brightness);

// Get the diagnostic info of the most recent IR liveness frame.
const face_liveness_debug_info_t *im_face_ir_get_debug_info(void);

#endif
