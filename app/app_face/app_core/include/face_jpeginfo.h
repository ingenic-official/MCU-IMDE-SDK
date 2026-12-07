#ifndef FACE_JPEGINFO_H
#define FACE_JPEGINFO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ivs_common.h"
#include "im_pic_store.h"
#include "im_vf_img_circular_buffer.h"
#include "face_rec.h"
#include "face_ir_liveness.h"

#define IM_FACE_JPEGINFO_PIC_COUNT_MAX     65535U
#define IM_FACE_JPEGINFO_PIC_COUNT_DEFAULT 0U

typedef enum {
    IM_FACE_JPEGINFO_SAVE_PATH_FLASH = 0,
    IM_FACE_JPEGINFO_SAVE_PATH_SD = 1,
} im_face_jpeginfo_save_path_t;

typedef enum {
    IM_FACE_JPEGINFO_PIC_TYPE_JPEG = 0,
    IM_FACE_JPEGINFO_PIC_TYPE_NV12 = 1,
    IM_FACE_JPEGINFO_PIC_TYPE_BOTH = 2,
} im_face_jpeginfo_pic_type_t;

typedef struct {
    uint8_t save_path;
    uint8_t pic_type;
    uint16_t pic_count;
} im_face_jpeginfo_config_t;

/* Face capture commands (cmd values of IM_HMI_TYPE_FACE_JPEGINFO) */
typedef enum {
    IM_FACE_JPEGINFO_CMD_UPDATE_PIC_CFG = 0,
    IM_FACE_JPEGINFO_CMD_SET_SAVING,
    IM_FACE_JPEGINFO_CMD_SAVING_RESULT,
    IM_FACE_JPEGINFO_CMD_SEARCH_PIC,
    IM_FACE_JPEGINFO_CMD_DELETE_PIC,
    IM_FACE_JPEGINFO_CMD_PIC_OP_RESULT,
    IM_FACE_JPEGINFO_CMD_SNAP_DONE,
} im_face_jpeginfo_cmd_t;

/* Face capture payload, carried in the data field of an IM_HMI_TYPE_FACE_JPEGINFO message */
typedef struct {
    int is_saving;
    uint8_t save_path;
    uint8_t pic_type;
    uint8_t search_pic_type;
    uint8_t start_hour;
    uint8_t end_hour;
    uint16_t pic_count;
    uint32_t start_date;
    uint32_t end_date;
    int status;
    int is_delete;
    uint32_t total_count;
    uint32_t jpeg_count;
    uint32_t nv12_count;
    uint32_t delete_count;
    uint32_t fail_count;
} im_face_jpeginfo_message_t;

/**
 * @brief Initialise the face JpegInfo capture module.
 *
 * Initialise the shared JPEG encoder and the picture store service; saving is off by default.
 *
 * @return 0 on success, negative on failure.
 */
int im_face_jpeginfo_init(void);

/**
 * @brief Register this module's service-side HMI handler with HMI (UI -> service direction)
 * @return 0 on success, -1 on failure
 */
int im_face_jpeginfo_hmi_register(void);

/**
 * @brief De-initialise the face JpegInfo capture module.
 *
 * Stop saving, wait for the asynchronous JPEG writes and release the shared services.
 */
void im_face_jpeginfo_uninit(void);

/**
 * @brief Update the face capture configuration.
 *
 * @param config Save path, picture type and count; a count of 0 keeps saving.
 * @return 0 on success, negative on failure.
 */
int im_face_jpeginfo_set_config(const im_face_jpeginfo_config_t *config);

/**
 * @brief Set the face capture running state.
 *
 * @param is_saving Non-zero starts saving, 0 stops it.
 * @return 0 on success, negative on failure.
 */
int im_face_jpeginfo_set_saving(int is_saving);

/**
 * @brief Get the current face capture running state.
 *
 * @return 1 while saving, 0 when not saving.
 */
int im_face_jpeginfo_is_saving(void);

/**
 * @brief Handle one frame of RGB capture data.
 *
 * An RGB capture carries both the RGB recognition info and the IR liveness info, so a
 * single snapshot restores the whole recognition event (who + liveness). NV12 is saved
 * directly according to the configuration; JPEG always goes into IMJI APP15.
 *
 * @param frame Current RGB input frame, keeping the pixel format of its header.
 * @return 0 on success or when saving was not triggered, negative on failure.
 */
int im_face_jpeginfo_process_rgb(const im_vf_image_t *frame);

/**
 * @brief Handle one frame of IR capture data.
 *
 * An IR capture carries the IR liveness info plus the face/head detection boxes of the
 * current frame. NV12 is saved directly according to the configuration; JPEG always goes
 * into IMJI APP15.
 *
 * @param frame Current IR input frame, keeping the pixel format of its header.
 * @return 0 on success or when saving was not triggered, negative on failure.
 */
int im_face_jpeginfo_process_ir(const im_vf_image_t *frame);

/**
 * @brief Query face capture pictures.
 *
 * @param filter Query filter.
 * @param result Query result.
 * @return 0 on success, negative on failure.
 */
int im_face_jpeginfo_search(const im_pic_store_filter_t *filter,
                            im_pic_store_result_t *result);

/**
 * @brief Delete face capture pictures.
 *
 * @param filter Delete filter.
 * @param result Delete result.
 * @return 0 on success, negative on failure.
 */
int im_face_jpeginfo_delete(const im_pic_store_filter_t *filter,
                            im_pic_store_result_t *result);

#endif
