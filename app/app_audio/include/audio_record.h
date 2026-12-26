/**
 * @file audio_record.h
 * @brief PCM recording service and recording file operations.
 */

#ifndef __AUDIO_RECORD_H__
#define __AUDIO_RECORD_H__

#include "im_record_cfg.h"
#include "im_af_cap.h"

/** @brief Name of the recording worker thread. */
#define RECORD_SERVICE_NAME "audio_record"
/** @brief Maximum number of files displayed in a recording search. */
#define RECORD_FILE_COUNT 100
/** @brief Default directory for recorded PCM files. */
#define RECORD_FILE_BASE_DIR_DEFAULT "/data/audio_record"

/** @brief Calendar hour used as a recording search or deletion bound. */
typedef struct {
    int year;
    int month;
    int day;
    int hour;
} time_range_t;

/** @brief Command values for IM_HMI_TYPE_AUDIO_RECORD messages. */
typedef enum {
    RECORD_CMD_SAVE = 0, /**< Report the result of saving a recording. */
    RECORD_CMD_COUNT /**< Number of command values. */
} im_record_cmd_t;

/** @brief Payload in the data field of an IM_HMI_TYPE_AUDIO_RECORD message. */
typedef struct {
    int status; /**< 0 on failure, 1 on success. */
    char file_name[128]; /**< Unused by the save result notification. */
} im_record_message_t;

/**
 * @brief Load the recording configuration and disable saving.
 */
void im_record_cfg_init(void);

/**
 * @brief Copy a configuration into the recording service.
 * @param record_config Recording configuration to copy.
 */
void im_set_record_cfg(im_record_cfg_t *record_config);

/**
 * @brief Enable or disable saving recorded PCM frames.
 * @param status 0 to disable saving; nonzero to enable it.
 */
void im_set_record_start_status(int status);

/**
 * @brief Save a PCM frame to the file for its capture output.
 * @note Only the recording worker may call this function; it owns the open files.
 * @param output_mask Single capture output: CAP, LOOP, PROCESSED, or PROCESSED_FOR_VI.
 * @param buf PCM frame data.
 * @param len Size of the frame in bytes.
 * @return 0 on success or -1 on failure.
 */
int im_save_audio_pcm_file(im_af_cap_output_t output_mask, char *buf, unsigned int len);

/**
 * @brief List PCM files in an inclusive range of calendar hours.
 * @param start First hour of the range.
 * @param end Last hour of the range.
 * @param[out] file_list Destination array for matching file names.
 * @param max_count Number of entries available in @p file_list.
 * @return Number of matches copied (0 if none), or -1 on error.
 */
int im_get_pcm_files_in_range(time_range_t start, time_range_t end, char file_list[][RECORD_FILE_PATH_LEN],
                              int max_count);

/**
 * @brief Delete matching PCM files in an inclusive range of calendar hours.
 * @param start First hour of the range.
 * @param end Last hour of the range.
 * @param max_delete Maximum number of files to delete, or 0 for no limit.
 * @return Number of files deleted, or -1 if @p max_delete is negative or the recording directory cannot be opened.
 */
int im_delete_pcm_files_in_range(time_range_t start, time_range_t end, int max_delete);

/**
 * @brief Extract the decimal timestamp from a PCM recording file name.
 * @param file_name Recording file name, such as audio_loop_10s_20250101000517.pcm.
 * @param[out] timestamp File timestamp in YYYYMMDDHHMMSS format.
 * @return 0 on success or -1 if an argument is null or the timestamp cannot be parsed.
 */
int parse_file_timestamp(const char *file_name, long long *timestamp);

/**
 * @brief Extract the audio file name from a path.
 * @param file_path Source file path.
 * @param[out] file_name Destination for the audio file name.
 * @param name_len Size of the destination in bytes.
 * @return 0 on success or -1 on failure.
 */
int im_parse_full_path(const char *file_path, char *file_name, size_t name_len);

/**
 * @brief Build the full path of a recording from its file name.
 * @param file_name Recording file name.
 * @param[out] full_path Destination for the full path.
 * @param path_len Size of the destination in bytes.
 * @return 0 on success or -1 on failure.
 */
int im_parse_audio_file(const char *file_name, char *full_path, size_t path_len);

/**
 * @brief Subscribe to audio capture and start the recording worker.
 * @return 0 on success or an error code on failure.
 */
int im_audio_record_start(void);

/**
 * @brief Unsubscribe from capture and wait for the recording worker to finish.
 * @return 0 if stopped, or -1 on timeout.
 */
int im_audio_record_stop(void);

/**
 * @brief Get the directory for saving recordings.
 * @return Configured save path, or the default path when no path is configured.
 */
const char *im_get_record_file_base_dir(void);

#endif /* __AUDIO_RECORD_H__ */
