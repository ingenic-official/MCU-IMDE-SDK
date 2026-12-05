#ifndef __AUDIO_RECORD_H__
#define __AUDIO_RECORD_H__

#include "im_record_cfg.h"
#include "im_af_cap.h"

#define RECORD_SERVICE_NAME "audio_record"
#define RECORD_FILE_COUNT 100
#define RECORD_FILE_BASE_DIR_DEFAULT "/data/audio_record"

typedef struct {
    int year;
    int month;
    int day;
    int hour;
} time_range_t;

/** @brief Command values for IM_HMI_TYPE_AUDIO_RECORD messages. */
typedef enum {
    RECORD_CMD_SAVE = 0,
    RECORD_CMD_COUNT
} im_record_cmd_t;

/** @brief Payload in the data field of an IM_HMI_TYPE_AUDIO_RECORD message. */
typedef struct {
    int status; /**< 0 on failure, 1 on success. */
    char file_name[128]; /**< Unused field retained from the original structure. */
} im_record_message_t;

/**
 * @brief Initialise the record configuration
 */
void im_record_cfg_init(void);

/**
 * @brief Set the record configuration
 * @param record_config Record configuration
 */
void im_set_record_cfg(im_record_cfg_t *record_config);

/**
 * @brief Set the audio save state
 */
void im_set_record_start_status(int status);

/**
 * @brief Save audio data to a file
 * @note Called only by the record thread; that thread opens, writes and closes the files.
 * @param output_mask Single audio source: CAP, LOOP or PROCESSED
 * @param buf Audio data
 * @param len Length of the PCM data of that source, in bytes
 * @return -1 on failure, 0 on success
 */
int im_save_audio_pcm_file(im_af_cap_output_t output_mask, char *buf, unsigned int len);

/**
 * @brief  Get all PCM files inside a time range
 * @param  start Start time
 * @param  end End time
 * @param  file_list File list
 * @param  max_count  Number of files to return
 * @return Number of files on success, -1 on failure, 0 when there is no file
 */
int im_get_pcm_files_in_range(time_range_t start, time_range_t end, char file_list[][RECORD_FILE_PATH_LEN],
                              int max_count);

/**
 * @brief Delete the PCM files inside a time range
 * @param start Start of the time range
 * @param end End of the time range
 * @param max_delete Max files deleted per call (0 means unlimited)
 * @return Number of deleted files (-1 on failure, the reason is logged)
 */
int im_delete_pcm_files_in_range(time_range_t start, time_range_t end, int max_delete);

int parse_file_timestamp(const char *file_name, long long *timestamp);

/**
 * @brief  Extract the audio file name from a full path
 * @param  file_path Source file path
 * @param  file_name Audio file name
 * @param  name_len Buffer length
 * @return 0 on success, -1 on failure
 */
int im_parse_full_path(const char *file_path, char *file_name, size_t name_len);

/**
 * @brief  Build the full path of an audio file from its name
 * @param  file_name Audio file name
 * @param  full_path Full path of the audio file
 * @param  path_len Buffer length
 * @return 0 on success, -1 on failure
 */
int im_parse_audio_file(const char *file_name, char *full_path, size_t path_len);

/**
 * @brief  Start the audio record service
 */
int im_audio_record_start(void);

/**
 * @brief  Stop the audio record service
 */
int im_audio_record_stop(void);

/**
 * @brief  Get the record file save path
 * @return Save path string (the default path when the configuration has none)
 */
const char *im_get_record_file_base_dir(void);

#endif /* __AUDIO_RECORD_H__ */
