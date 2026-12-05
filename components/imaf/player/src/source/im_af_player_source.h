#ifndef IM_AF_PLAYER_SOURCE_H
#define IM_AF_PLAYER_SOURCE_H

#include "im_af_player.h"

/**
 * @brief Opaque file-source handle.
 */
typedef struct im_af_player_file_source im_af_player_file_source_t;
/**
 * @brief Opaque buffered PCM or byte-stream source handle.
 */
typedef struct im_af_player_stream_source im_af_player_stream_source_t;

/**
 * @brief Read up to bytes from a file source.
 * @param source File source handle.
 * @param data Destination buffer.
 * @param bytes Maximum number of bytes to read.
 * @param[out] bytes_out Receives the number of bytes read.
 * @return IM_AF_OK when data is read, IM_AF_ERR_NOT_READY at end-of-file, or another error.
 */
int im_af_player_file_source_read(im_af_player_file_source_t *source, void *data,
                                  uint32_t bytes, uint32_t *bytes_out);
/**
 * @brief Open a raw PCM file with the caller-provided format.
 *
 * The file contains raw interleaved PCM bytes without a file header.
 * @param path File system path to open.
 * @param[out] source_out Receives the allocated file source.
 * @param format Raw PCM format stored in the file.
 * @param[out] format_out Receives the raw PCM format.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_file_source_open_pcm(const char *path,
                                      const im_af_pcm_format_t *format,
                                      im_af_player_file_source_t **source_out,
                                      im_af_pcm_format_t *format_out);
/**
 * @brief Open and parse a PCM WAV file.
 * @param path File system path to open.
 * @param[out] source_out Receives the allocated file source.
 * @param[out] format_out Receives the format parsed from the WAV header.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_file_source_open_wav(const char *path,
                                      im_af_player_file_source_t **source_out,
                                      im_af_pcm_format_t *format_out);
/**
 * @brief Open a file as a raw data source without PCM parsing.
 * @param path File system path to open.
 * @param[out] source_out Receives the allocated file source.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_file_source_open_data(const char *path,
                                       im_af_player_file_source_t **source_out);
/**
 * @brief Close a file source and release its file handle.
 * @param source File source handle; NULL is treated as a no-op.
 */
void im_af_player_file_source_close(im_af_player_file_source_t *source);

/**
 * @brief Check whether EOS was set and all buffered bytes were consumed.
 * @param source Stream source handle.
 * @return true when the source is fully drained, otherwise false.
 */
bool im_af_player_stream_source_drained(const im_af_player_stream_source_t *source);
/**
 * @brief Check whether a source reached its startup or active recovery threshold.
 * @param source Stream source handle.
 * @return true when enough data is buffered, otherwise false.
 */
bool im_af_player_stream_source_ready(const im_af_player_stream_source_t *source);
/**
 * @brief Return the number of bytes currently buffered.
 * @param source Stream source handle.
 * @return Buffered byte count, or 0 when source is NULL.
 */
uint32_t im_af_player_stream_source_used(const im_af_player_stream_source_t *source);
/**
 * @brief Mark a live source as end-of-stream.
 * @param source Stream source handle.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when source is NULL.
 */
int im_af_player_stream_source_set_eos(im_af_player_stream_source_t *source);
/**
 * @brief Configure recovery threshold and live-stream overflow/underflow behavior.
 * @param source Stream source handle.
 * @param resume_threshold_bytes PCM recovery threshold; zero uses start threshold.
 * @param overflow_policy Input-buffer overflow behavior.
 * @param underflow_policy PCM read underflow behavior.
 */
int im_af_player_stream_source_set_policy(
    im_af_player_stream_source_t *source, uint32_t resume_threshold_bytes,
    im_af_player_overflow_policy_t overflow_policy,
    im_af_player_underflow_policy_t underflow_policy);
/**
 * @brief Write a whole block into a stream source without partial writes.
 * @param source Stream source handle.
 * @param data Input buffer containing PCM or arbitrary bytes, according to source type.
 * @param bytes Number of bytes to write; PCM sources require whole frames.
 * @param timeout_ms Maximum wait for free capacity; 0 does not wait and
 * UINT32_MAX waits indefinitely.
 * @return bytes on success, IM_AF_ERR_OVERFLOW for DROP_NEW rejection,
 * IM_AF_ERR_NOT_READY for a nonblocking BLOCK write, or IM_AF_ERR_TIMEOUT.
 * @note A block larger than the total capacity is rejected immediately.
 */
int im_af_player_stream_source_write(im_af_player_stream_source_t *source,
                                     const void *data, uint32_t bytes,
                                     uint32_t timeout_ms);
/**
 * @brief Read up to the currently buffered bytes from a live source.
 * @param source Stream source handle.
 * @param data Destination buffer.
 * @param bytes Maximum number of bytes to read; PCM sources require whole frames.
 * @param[out] bytes_out Receives the number of bytes read.
 * @return IM_AF_OK when bytes are read, or IM_AF_ERR_NOT_READY when no data is available.
 * IM_AF_ERR_INVALID_PARAM is returned for an invalid or unaligned PCM request.
 */
int im_af_player_stream_source_read(im_af_player_stream_source_t *source,
                                    void *data, uint32_t bytes,
                                    uint32_t *bytes_out);
/**
 * @brief Read playback PCM with WAIT, SILENCE or STOP underflow handling.
 * @param source PCM stream source; byte streams are rejected.
 * @param data Output buffer for up to bytes bytes of whole PCM frames.
 * @param bytes Requested aligned PCM block size.
 * @param[out] bytes_out Actual PCM bytes; zero on error or WAIT.
 * @return IM_AF_OK, IM_AF_ERR_NOT_READY while waiting/at drained EOS,
 * IM_AF_ERR_UNDERFLOW for STOP, or an argument error.
 * @note WAIT preserves partial data until enough arrives. SILENCE pads the first
 * short block and retains subsequent data until recovery. EOS returns the real
 * tail without padding. Ordinary read() bypasses these playback policies.
 */
int im_af_player_stream_source_read_pcm(im_af_player_stream_source_t *source,
                                        void *data, uint32_t bytes,
                                        uint32_t *bytes_out);
/**
 * @brief Open a PCM stream and copy its format into the source.
 * @param format PCM format of the buffered data.
 * @param capacity_bytes Nonzero ring-buffer capacity, aligned to a PCM frame.
 * @param start_threshold_bytes Startup threshold, aligned to a PCM frame;
 * must not exceed capacity_bytes. Zero means ready without prebuffering.
 * @param[out] source_out Receives the allocated stream source.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_stream_source_open_pcm(
    const im_af_pcm_format_t *format, uint32_t capacity_bytes,
    uint32_t start_threshold_bytes, im_af_player_stream_source_t **source_out);
/**
 * @brief Open an arbitrary byte stream, for example an encoded MP3 input.
 * @param capacity_bytes Nonzero ring-buffer capacity in bytes.
 * @param start_threshold_bytes Startup threshold in bytes; must not exceed
 * capacity_bytes. Zero means ready without prebuffering.
 * @param[out] source_out Receives the allocated stream source.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note No PCM format or frame alignment is required.
 */
int im_af_player_stream_source_open_data(
    uint32_t capacity_bytes, uint32_t start_threshold_bytes,
    im_af_player_stream_source_t **source_out);
/**
 * @brief Close a live source and release its ring buffer.
 * @param source Stream source handle; NULL is treated as a no-op.
 */
void im_af_player_stream_source_close(im_af_player_stream_source_t *source);

#endif /* IM_AF_PLAYER_SOURCE_H */
