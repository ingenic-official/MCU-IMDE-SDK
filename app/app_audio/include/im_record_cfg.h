#ifndef IM_RECORD_CFG_H
#define IM_RECORD_CFG_H

#include <stdio.h>

#define RECORD_FILE_PATH_LEN 128
#define RECORD_FILE_PATH_FLASH "/data/audio_record"
#define RECORD_FILE_PATH_SD_CARD "/mscblk1p0/audio_record"

typedef struct {
    unsigned char save_cap_file;
    unsigned int cap_file_time;
    unsigned char save_loop_file;
    unsigned int loop_file_time;
    unsigned char save_valid_file;
    unsigned int valid_file_time;
    unsigned char save_valid_for_vi_file;
    unsigned int valid_for_vi_file_time;
    char save_path[RECORD_FILE_PATH_LEN];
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
