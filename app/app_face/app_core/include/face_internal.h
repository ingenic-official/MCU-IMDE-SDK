#ifndef FACE_INTERNAL_H
#define FACE_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "face_types.h"
#include "face_feat_store_types.h"
#include "face_alg.h"
#include "face_rec.h"
#include "face_data.h"
#include "hmi_service.h"
#include "ivs_interface.h"
#include "facerec.h"
#include "im_face_cfg.h"

#define IM_FACE_REC_MAX_FACE_NUM 10
#define IM_FACE_REC_DRAW_LINE_WIDTH 2
#define FACE_FRAME_CAPACITY 2

#define FACE_IR_CAMERA_INDEX 0
#define FACE_RGB_CAMERA_INDEX 1

#define FACE_VF_DISPLAY_LCD0 0
#define FACE_VF_LAYER_VIDEO 0
#define FACE_VF_LAYER_UI 1

#ifdef CONFIG_DEVICE_LCD_TFT050_V30A05T
#define FACE_IMG_BUF_WIDTH 480
#define FACE_IMG_BUF_HEIGHT 640
#define FACE_STATUS_BAR_HEIGHT 0
#define FACE_LCD_WIDTH 480
#define FACE_LCD_HEIGHT 854
#define FACE_VIDEO_DST_X 0
#define FACE_VIDEO_DST_Y 50
#define FACE_VIDEO_DST_W 480
#define FACE_VIDEO_DST_H 640
#else
#define FACE_IMG_BUF_WIDTH 640
#define FACE_IMG_BUF_HEIGHT 480
#define FACE_STATUS_BAR_HEIGHT 50
#define FACE_LCD_WIDTH FACE_IMG_BUF_WIDTH
#define FACE_LCD_HEIGHT FACE_IMG_BUF_HEIGHT
#define FACE_VIDEO_DST_X 0
#define FACE_VIDEO_DST_Y 0
#define FACE_VIDEO_DST_W FACE_IMG_BUF_WIDTH
#define FACE_VIDEO_DST_H FACE_IMG_BUF_HEIGHT
#endif

#define FACE_VIDEO_SRC_X 0
#define FACE_VIDEO_SRC_Y 0
#define FACE_VIDEO_SRC_W FACE_IMG_BUF_WIDTH
#define FACE_VIDEO_SRC_H FACE_IMG_BUF_HEIGHT

#define FACE_REC_INTERVAL_TIME (3000 * 1000)

#define ALG_FACE_FEAT_PATH "/data/jz_face_feat.dat"

#define ALG_FACE_FILE_STORAGE_PATH "/fs/face_model/"
#define ALG_FACE_AUDIO_FILE_STORAGE_PATH "/fs/video/audio/"
/* Since SDK 0x10/0x14 the det/att/blur/pose/rec/liveness networks are packed
 * into one six-in-one mgk; FaceRec and FaceLiveness reuse the FaceCap networks
 * through the shared handle instead of loading their own model files. */
#define ALG_SIX_MODEL_FILENAME_IR "face_six_models_ir.mgk"
#define ALG_SIX_MODEL_FILENAME_RGB "face_six_models_rgb.mgk"
#define ALG_AUDIO_REC_SUCCESS_FILENAME "rec_success.wav"
#define ALG_SIX_MODEL_PATH_IR ALG_FACE_FILE_STORAGE_PATH ALG_SIX_MODEL_FILENAME_IR
#define ALG_SIX_MODEL_PATH_RGB ALG_FACE_FILE_STORAGE_PATH ALG_SIX_MODEL_FILENAME_RGB
#define ALG_AUDIO_REC_SUCCESS_PATH ALG_FACE_AUDIO_FILE_STORAGE_PATH ALG_AUDIO_REC_SUCCESS_FILENAME

im_feature_file_handle *im_face_app_get_feat_handle(void);
im_feature_memory_manager *im_face_app_get_feat_manager(void);

int im_face_app_send_ui_msg(im_hmi_msg_t data);
int im_face_app_update_reg_count(void);

#endif
