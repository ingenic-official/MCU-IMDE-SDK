#ifndef FACE_ALG_H
#define FACE_ALG_H

#include <stdint.h>
#include "ivs_common.h"
#include "ivs_interface.h"
#include "facerec.h"
#include "ivs_inf_faceCap.h"

typedef struct {
    int module;
    int det;
    int liveness;
    int feat;
    int compare;
    int face_ae;
    int rec_all;
    int ir_rec;
} im_face_time_stats;

im_face_time_stats *im_face_alg_get_time_stats(void);

int im_face_alg_time_stats_init(void);
void im_face_alg_time_stats_deinit(void);
int im_face_alg_start(void);
int im_face_alg_stop(void);

IMPIVSInterface *im_face_alg_get_interface(void);
rec_handle_t *im_face_alg_get_rec_handle(void);
int im_face_alg_detect(IMPIVSInterface *interface, IVSFrame *frame, void **result);
int im_face_alg_feature(rec_handle_t *rec_handle,
                        faceCap_face_info face_info,
                        uint8_t *video_frame,
                        fr_core_feature_t *output);
int im_face_alg_liveness(IVSFrame *sframe,
                         faceCap_face_info face_info,
                         float thresh,
                         float *score,
                         int *liveness_result,
                         float *brightness);

#endif
