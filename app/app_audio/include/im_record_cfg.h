/**
 * @file im_record_cfg.h
 * @brief Recording options and configuration persistence.
 */

#ifndef IM_RECORD_CFG_H
#define IM_RECORD_CFG_H

#include <stdio.h>

#include "app_board.h"

/** @brief Recording path buffer size in bytes, including the null terminator. */
#define RECORD_FILE_PATH_LEN 128
/** @brief Recording directory on internal storage. */
#define RECORD_FILE_PATH_FLASH "/data/audio_record"
/** @brief Recording directory on the board's TF card. */
#define RECORD_FILE_PATH_SD_CARD APP_BOARD_SD_MOUNT_POINT "/audio_record"

/** @brief File output settings for each supported capture stream. */
typedef struct {
    unsigned char save_cap_file; /**< Raw microphone output: 0 to disable; nonzero to enable. */
    unsigned int cap_file_time; /**< Raw microphone file duration in seconds. */
    unsigned char save_loop_file; /**< Loopback output: 0 to disable; nonzero to enable. */
    unsigned int loop_file_time; /**< Loopback file duration in seconds. */
    unsigned char save_valid_file; /**< Processed output: 0 to disable; nonzero to enable. */
    unsigned int valid_file_time; /**< Processed audio file duration in seconds. */
    unsigned char save_valid_for_vi_file; /**< Processed voice interaction output: 0 to disable; nonzero to enable. */
    unsigned int valid_for_vi_file_time; /**< Processed voice interaction file duration in seconds. */
    char save_path[RECORD_FILE_PATH_LEN]; /**< Directory for recording files. */
} im_record_cfg_t;

/**
 * @brief Save the recording configuration.
 * @param config Recording configuration to save.
 * @return 0 on success, -1 on failure.
 */
int im_save_record_config(im_record_cfg_t *config);

/**
 * @brief Get the recording configuration.
 * @return Pointer to the current recording configuration.
 */
im_record_cfg_t *im_get_record_config(void);

#endif /* IM_RECORD_CFG_H */
