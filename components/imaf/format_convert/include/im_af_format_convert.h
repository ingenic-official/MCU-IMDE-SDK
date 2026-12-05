#ifndef IM_AF_FORMAT_CONVERT_H
#define IM_AF_FORMAT_CONVERT_H

#include <stdint.h>
#include "im_config.h"
#include "im_af_types.h"

/** @brief Operations implemented by one format-converter instance. */
typedef struct {
    int (*init)(const im_af_pcm_format_t *input_format,
                const im_af_pcm_format_t *output_format, void **context_out);
    int (*process)(void *context, const void *input, uint32_t input_bytes,
                   uint32_t *consumed_bytes, void *output,
                   uint32_t output_capacity, uint32_t *output_bytes);
    uint32_t (*get_input_capacity)(const void *context, uint32_t output_bytes);
    void (*deinit)(void *context);
} im_af_format_convert_ops_t;

/** @brief Composite PCM converter instance. */
typedef struct im_af_format_convert im_af_format_convert_t;

/** @brief Opaque sample-rate conversion stage instance. */
typedef struct im_af_sample_rate_convert im_af_sample_rate_convert_t;

/** @brief Return the shared composite converter operations. */
#ifdef CONFIG_IMAF_FORMAT_CONVERT
int im_af_format_convert_get_ops(const im_af_format_convert_ops_t **ops_out);
#else
static inline int im_af_format_convert_get_ops(
    const im_af_format_convert_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

/**
 * @brief Initialize a PCM format converter.
 * @param input_format Format of input PCM frames.
 * @param output_format Desired output PCM format.
 * @param converter_out Receives the converter handle.
 * @return IM_AF_OK or an im_af_err_t value.
 */
#ifdef CONFIG_IMAF_FORMAT_CONVERT
int im_af_format_convert_init(const im_af_pcm_format_t *input_format,
                              const im_af_pcm_format_t *output_format,
                              im_af_format_convert_t **converter_out);

/**
 * @brief Convert a block of PCM frames.
 * @param converter Converter handle.
 * @param input Input PCM bytes.
 * @param input_bytes Number of input bytes.
 * @param[out] consumed_bytes Number of input bytes consumed.
 * @param output Output PCM buffer.
 * @param output_capacity Output buffer capacity in bytes.
 * @param[out] output_bytes Number of output bytes produced.
 * @return IM_AF_OK or an im_af_err_t value.
 */
int im_af_format_convert_process(im_af_format_convert_t *converter,
                                 const void *input, uint32_t input_bytes,
                                 uint32_t *consumed_bytes, void *output,
                                 uint32_t output_capacity,
                                 uint32_t *output_bytes);

/** @brief Return the input capacity needed for an output block. */
uint32_t im_af_format_convert_get_input_capacity(
    const im_af_format_convert_t *converter, uint32_t output_bytes);

/** @brief Deinitialize a converter and release its state. */
void im_af_format_convert_deinit(im_af_format_convert_t *converter);
#else
static inline int im_af_format_convert_init(
    const im_af_pcm_format_t *input_format,
    const im_af_pcm_format_t *output_format,
    im_af_format_convert_t **converter_out)
{
    (void)input_format;
    (void)output_format;
    if (converter_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *converter_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_format_convert_process(
    im_af_format_convert_t *converter, const void *input,
    uint32_t input_bytes, uint32_t *consumed_bytes, void *output,
    uint32_t output_capacity, uint32_t *output_bytes)
{
    (void)converter;
    (void)input;
    (void)input_bytes;
    (void)consumed_bytes;
    (void)output;
    (void)output_capacity;
    (void)output_bytes;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline uint32_t im_af_format_convert_get_input_capacity(
    const im_af_format_convert_t *converter, uint32_t output_bytes)
{
    (void)converter;
    (void)output_bytes;
    return 0u;
}

static inline void im_af_format_convert_deinit(im_af_format_convert_t *converter)
{
    (void)converter;
}
#endif

/** @brief Return the shared sample-rate converter operations. */
#ifdef CONFIG_IMAF_FORMAT_CONVERT
int im_af_sample_rate_convert_get_ops(const im_af_format_convert_ops_t **ops_out);

int im_af_sample_format_convert(const im_af_pcm_format_t *input_format,
                                const void *input,
                                const im_af_pcm_format_t *output_format,
                                void *output, uint32_t frames);

int im_af_channel_convert_s16(const int16_t *input, uint16_t input_channels,
                              int16_t *output, uint16_t output_channels,
                              uint32_t frames);
#else
static inline int im_af_sample_rate_convert_get_ops(
    const im_af_format_convert_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_sample_format_convert(
    const im_af_pcm_format_t *input_format, const void *input,
    const im_af_pcm_format_t *output_format, void *output, uint32_t frames)
{
    (void)input_format;
    (void)input;
    (void)output_format;
    (void)output;
    (void)frames;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_channel_convert_s16(const int16_t *input,
                                            uint16_t input_channels,
                                            int16_t *output,
                                            uint16_t output_channels,
                                            uint32_t frames)
{
    (void)input;
    (void)input_channels;
    (void)output;
    (void)output_channels;
    (void)frames;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

#endif /* IM_AF_FORMAT_CONVERT_H */
