#ifndef FACE_REG_CORE_H
#define FACE_REG_CORE_H

#include <stdbool.h>
#include <stdint.h>
#include "face_types.h"

#define FACE_REG_CONF_TH 0.4f
#define FACE_REG_BLUR_TH 0.4f
#define FACE_REG_YAW_TH 20.0f
#define FACE_REG_PITCH_TH 20.0f
#define FACE_REG_ROLL_TH 20.0f
#define FACE_REG_COMPARE_TH 1.0f

typedef enum {
    IM_FACE_REG_OK = 0,

    IM_FACE_REG_ERR_INVALID_PARAM = -1,
    IM_FACE_REG_ERR_BUSY = -2,
    IM_FACE_REG_ERR_NOT_READY = -3,

    IM_FACE_REG_ERR_SOURCE_UNSUPPORTED = -10,
    IM_FACE_REG_ERR_SOURCE_DECODE = -11,
    IM_FACE_REG_ERR_IMAGE_INFO_INVALID = -12,
    IM_FACE_REG_ERR_IMAGE_TOO_SMALL = -13,
    IM_FACE_REG_ERR_IMAGE_TOO_LARGE = -14,

    IM_FACE_REG_ERR_FACE_DETECT = -20,
    IM_FACE_REG_ERR_NO_VALID_FACE = -21,
    IM_FACE_REG_ERR_FEATURE_EXTRACT = -22,

    IM_FACE_REG_ERR_DUPLICATE = -30,
    IM_FACE_REG_ERR_SAVE_FAIL = -31,
} im_face_reg_status_t;

int im_face_reg_begin(void);
int im_face_reg_end(void);
bool im_face_reg_busy(void);

bool im_face_reg_find_duplicate(const uint16_t *feature,
                                im_feature_data *out_duplicate);

int im_face_reg_commit_feature(const char *name,
                               uint32_t group_id,
                               const uint16_t *feature,
                               im_feature_data *out_saved,
                               im_feature_data *out_duplicate);

#endif
