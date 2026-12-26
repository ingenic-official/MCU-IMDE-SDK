/* SPDX-License-Identifier: Apache-2.0 */
#ifndef APE_EXAMPLE_DECODER_H
#define APE_EXAMPLE_DECODER_H

#include "im_error.h"

#include <stdint.h>
#include <stdio.h>

/**
 * @brief Receive a decoded chunk of 16 kHz mono S16LE samples in task context.
 * @param pcm Borrowed, read-only PCM buffer, valid only until the callback returns.
 * @param frame_count Number of PCM frames in the buffer (one sample per frame).
 * @param context Caller-supplied context, which may be NULL if the callback permits it.
 * @return IM_OK to continue decoding; any other error is returned to the caller.
 */
typedef error_code_t (*ape_example_pcm_write_t)(const int16_t *pcm, uint32_t frame_count,
                                               void *context);

/**
 * @brief Decode APE 3.99 Fast/Normal from a seekable file in task context.
 * @param file Open binary file; ownership remains with the caller.
 * @param write_pcm Callback used synchronously; the PCM is valid until it returns.
 * @param context Context passed through unchanged; may be NULL if the callback permits it.
 * @return IM_OK after all declared samples, or a format, I/O, or callback error.
 * @note Only 16 kHz mono S16LE is supported. Do not call concurrently.
 */
error_code_t ape_example_decode_file(FILE *file, ape_example_pcm_write_t write_pcm,
                                     void *context);

#endif /* APE_EXAMPLE_DECODER_H */
