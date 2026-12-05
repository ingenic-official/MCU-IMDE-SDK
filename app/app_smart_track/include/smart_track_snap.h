/**
 * @file smart_track_snap.h
 * @brief Smart-track picture capture and HMI message definitions.
 */
#ifndef __SMART_TRACK_SNAP_H__
#define __SMART_TRACK_SNAP_H__

#include <stdint.h>

#include "im_vf_img_circular_buffer.h"
#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "smart_track_app.h"

/** Every stored image is stamped with this fixed capture time; the SD card
 *  search page starts from the same value. */
#define JZ_SMART_TRACK_SNAP_STORE_DATE      20260101U
#define JZ_SMART_TRACK_SNAP_STORE_HOUR      0U
#define JZ_SMART_TRACK_SNAP_STORE_TIME_TEXT "2026-01-01-00"

/**
 * @brief Smart-track commands (cmd values of IM_HMI_TYPE_MULTI_OBJ).
 */
typedef enum {
    JZ_SMART_TRACK_CMD_UPDATE_PIC_CFG = 0, /**< Update the capture configuration. */
    JZ_SMART_TRACK_CMD_SET_SNAP_SAVE_FLAG, /**< Start or stop saving pictures. */
    JZ_SMART_TRACK_CMD_SEARCH_PIC,         /**< Search stored pictures. */
    JZ_SMART_TRACK_CMD_DELETE_PIC,         /**< Delete stored pictures. */
    JZ_SMART_TRACK_CMD_PIC_OP_RESULT,      /**< Search or delete result. */
    JZ_SMART_TRACK_CMD_SNAP_DONE,          /**< Capture finished notification. */
    JZ_SMART_TRACK_CMD_SNAP_SAVE_RESULT,   /**< Start/stop result with the actual saving state. */
} jz_smart_track_cmd_t;

/**
 * @brief Smart-track payload, carried in the data field of an
 *        IM_HMI_TYPE_MULTI_OBJ message.
 */
typedef struct {
    int save_flag;           /**< Requested state; SNAP_SAVE_RESULT returns the actual state (1 saving, 0 stopped). */
    uint8_t save_path;       /**< One of JZ_SMART_TRACK_CFG_SAVE_PATH_xxx. */
    uint8_t pic_type;        /**< One of JZ_SMART_TRACK_CFG_PIC_TYPE_xxx. */
    uint8_t search_pic_type; /**< Picture type filter for search and delete. */
    uint8_t start_hour;      /**< Search range start hour, 0..23. */
    uint8_t end_hour;        /**< Search range end hour, 0..23. */
    uint16_t pic_count;      /**< Pictures to save; 0 keeps saving until stopped. */
    uint32_t start_date;     /**< Search range start date as YYYYMMDD. */
    uint32_t end_date;       /**< Search range end date as YYYYMMDD. */
    int status;              /**< Result status; negative means failure. */
    int is_delete;           /**< Non-zero when the request is a delete. */
    uint32_t total_count;    /**< Total number of matching pictures. */
    uint32_t jpeg_count;     /**< Number of matching JPEG pictures. */
    uint32_t nv12_count;     /**< Number of matching NV12 pictures. */
    uint32_t delete_count;   /**< Number of pictures deleted. */
    uint32_t fail_count;     /**< Number of pictures that could not be processed. */
} jz_smart_track_message_t;

/**
 * @brief Initialise the smart-track snap module.
 * @return 0 on success, negative on failure.
 */
int jz_smart_track_snap_init(void);

/**
 * @brief De-initialise the smart-track snap module.
 */
void jz_smart_track_snap_uninit(void);

/**
 * @brief Get whether pictures are currently being saved.
 * @return 1 while saving, 0 when not saving.
 */
int jz_smart_track_snap_get_save_flag(void);

/**
 * @brief Handle one frame of smart-track capture results.
 * @param frame Video frame.
 * @param person_result Person detection result.
 * @param gesture_result Gesture detection result.
 * @param motor_track_id Motor tracking id.
 * @return 0 on success, negative on failure.
 */
int jz_smart_track_snap_process(const im_vf_image_t *frame,
                                const multiobjectdet_param_output_t *person_result,
                                const multiobjectdet_param_output_t *gesture_result,
                                int motor_track_id);

#endif /* __SMART_TRACK_SNAP_H__ */
