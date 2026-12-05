#ifndef FACE_TYPES_H
#define FACE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define IM_MAX_NAME_LENGTH 16
#define IM_FEATURE_DIM 518
#ifndef IM_MAX_IMAGE_PATH_LENGTH
#define IM_MAX_IMAGE_PATH_LENGTH 32

/* Disabled: image-path storage in the feature header is not used by this app. */
#define IM_ENABLE_IMAGE_PATH 0
#endif

typedef struct {
    uint32_t id;
    char name[IM_MAX_NAME_LENGTH];
    uint32_t group_id;
    uint8_t valid;
#ifdef ENABLE_CRC_CHECK
    uint32_t feature_crc32;
#endif
#if IM_ENABLE_IMAGE_PATH
    char image_path[IM_MAX_IMAGE_PATH_LENGTH];
#endif
    uint8_t reserved[128];
} im_feature_header;

typedef struct {
    im_feature_header header;
    uint16_t emb[IM_FEATURE_DIM];
} im_feature_data;

/* Batch registration statistics */
typedef struct {
    int total_images;      /* Total number of images */
    int success_count;     /* Success count */
    int failed_count;      /* Failure count */
    int size_invalid;      /* Invalid size count */
    int unsupported_format; /* Unsupported format count */
    int registed;         /* Already registered count */
    int unrecognized_format; /* Unrecognised format count */
    const char *failed_files; /* Pointer to the list of failed files */
    size_t failed_files_len;

} im_face_batch_reg_stat_t;

/* Face payload, carried in the data field of an IM_HMI_TYPE_FACE message */
typedef struct {
    bool sucess;
    char name[16];
    int reg_count;
    im_face_batch_reg_stat_t batch_reg_stat; /* Batch registration statistics */
    int mode;
    uint16_t feat[IM_FEATURE_DIM];
} im_face_message_t;

typedef enum {
    IMAGE_TYPE_NONE = 0,
    IMAGE_TYPE_JPEG,
    IMAGE_TYPE_PNG,
} image_type_t;

typedef enum {
    IM_FACE_REC_MODE = 0,
    IM_FACE_CAMERA_REG_MODE,
    IM_FACE_DET_MODE,
    IM_FACE_IDLE_MODE,
} im_face_mode;

/* Face commands (msg_type = IM_HMI_TYPE_FACE; the number is the cmd: N shown in the log)
 * 0-5 are status toasts, 6-8 are registration results. */
typedef enum {
    IM_FACE_CMD_STATUS_DET = 0,     /* Face detected (no producer yet) */
    IM_FACE_CMD_STATUS_REG,         /* Batch registration: start (true) / end with stats (false) */
    IM_FACE_CMD_STATUS_REC,         /* Recognising (no payload) */
    IM_FACE_CMD_STATUS_REC_SUCCESS, /* Recognised (name) */
    IM_FACE_CMD_STATUS_REG_COUNT,   /* Registered user count changed (reg_count) */
    IM_FACE_CMD_STATUS_REG_DUP,     /* Duplicate registration (name) */
    IM_FACE_CMD_SEND_MODE,          /* Send mode (no producer yet) */
    IM_FACE_CMD_SEND_FEAT,          /* Registration result: 518-dim feature vector */
    IM_FACE_CMD_SEND_TOAST,         /* Send toast (no producer yet) */
} im_face_cmd_t;

typedef enum {
    IM_FACE_LIVE_PROVIDER_NONE = 0,
    IM_FACE_LIVE_PROVIDER_IR,
    IM_FACE_LIVE_PROVIDER_RGB,
} im_face_live_provider_t;

typedef enum {
    IM_FACE_INIT = 0,
    IM_FACE_STARTING,
    IM_FACE_RUNING,
    IM_FACE_STOP,
} im_face_status_t;

#endif
