/**
 * @file jpegd_parser.h
 * @brief Baseline JPEG header parser for the G32S10 JPEGD middleware path.
 */
#ifndef IM_JPEGD_PARSER_H
#define IM_JPEGD_PARSER_H

#include "hal_jpegd.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JPEGD_PARSER_QT_TABLE_WORDS     (16U)
#define JPEGD_PARSER_QT_TABLE_BYTES     (64U)
#define JPEGD_PARSER_HUFFMIN_WORDS      (16U)
#define JPEGD_PARSER_HUFFBASE_WORDS     (64U)
#define JPEGD_PARSER_HUFFSYMB_WORDS     (336U)

/**
 * @brief JPEGD parse result and backing table storage.
 *
 * The parser fills param, config, and frame with values extracted from the JPEG
 * header. param.tables points to the table storage arrays inside this structure,
 * so the structure must remain alive until hal_jpegd_sequence_configure()
 * finishes.
 */
typedef struct {
    /** Decode parameters with width, height, and parsed hardware tables. */
    hal_jpegd_param_t param;
    /** Runtime config with DRI restart-marker settings from the JPEG header. */
    hal_jpegd_config_t config;
    /** Frame info with bitstream_addr advanced past the JPEG header. */
    hal_jpegd_frame_t frame;
    /** Number of header bytes skipped before the entropy bitstream. */
    uint32_t header_bytes;
    /** Number of components reported by SOF0. */
    uint8_t num_components;
    /** Component horizontal sampling factors reported by SOF0. */
    uint8_t sample_h[3];
    /** Component vertical sampling factors reported by SOF0. */
    uint8_t sample_v[3];
    /** Storage for the Y-component quantization table, packed as 16 words. */
    uint32_t qt_y[JPEGD_PARSER_QT_TABLE_WORDS];
    /** Storage for the U-component quantization table, packed as 16 words. */
    uint32_t qt_u[JPEGD_PARSER_QT_TABLE_WORDS];
    /** Storage for the V-component quantization table, packed as 16 words. */
    uint32_t qt_v[JPEGD_PARSER_QT_TABLE_WORDS];
    /** Storage for the generated Huffman minimum table. */
    uint32_t huffmin[JPEGD_PARSER_HUFFMIN_WORDS];
    /** Storage for the generated Huffman base table. */
    uint32_t huffbase[JPEGD_PARSER_HUFFBASE_WORDS];
    /** Storage for the generated Huffman symbol table. */
    uint32_t huffsymb[JPEGD_PARSER_HUFFSYMB_WORDS];
} im_jpegd_header_parse_result_t;

/**
 * @brief Parse a baseline JPEG header and build JPEGD hardware tables.
 *
 * The parser scans the JPEG markers through SOS, extracts DQT/DHT/SOF0/DRI/SOS
 * information, converts Huffman tables into huffmin/huffbase/huffsymb, and sets
 * frame.bitstream_addr to the first entropy byte after the SOS header. The
 * output format defaults to NV12 and may be changed by the caller before
 * configuring the decoder.
 *
 * @param jpeg_addr Full JPEG buffer address, including SOI and header markers.
 * @param jpeg_size Full JPEG buffer size in bytes.
 * @param result Parse result and backing storage. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_jpegd_parse_header(const void *jpeg_addr,
                                   uint32_t jpeg_size,
                                   im_jpegd_header_parse_result_t *result);

#ifdef __cplusplus
}
#endif

#endif /* IM_JPEGD_PARSER_H */
