#ifndef FACE_REG_IMAGE_H
#define FACE_REG_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "face_types.h"
#include "face_reg_core.h"

#define IM_FACE_REG_IMAGE_F_REQUIRE_SINGLE_FACE  (1U << 0)
#define IM_FACE_REG_IMAGE_F_SELECT_LARGEST_FACE  (1U << 1)

typedef struct {
    /* Decoded image storage remains owned by this context through feature extraction. */
    uint8_t *nv12_buf;
    size_t nv12_cap;
    bool inited;
} im_face_reg_image_ctx_t;

typedef struct {
    const uint8_t *image_data;
    size_t image_len;
    image_type_t image_type;
    const char *name;
    uint32_t group_id;
    uint32_t flags;
} im_face_reg_image_request_t;

typedef struct {
    im_face_reg_status_t status;
    int image_width;
    int image_height;
    int valid_face_count;
    im_feature_data saved_feature;
    im_feature_data duplicate_feature;
} im_face_reg_image_result_t;

/** Acquire the shared synchronous JPEG decoder for one registration session. */
int im_face_reg_image_open(im_face_reg_image_ctx_t *ctx);
/** Release the decoder and image storage after this session's consumers have finished. */
void im_face_reg_image_close(im_face_reg_image_ctx_t *ctx);

int im_face_reg_image_one(im_face_reg_image_ctx_t *ctx,
                          const im_face_reg_image_request_t *req,
                          im_face_reg_image_result_t *res);

#endif
