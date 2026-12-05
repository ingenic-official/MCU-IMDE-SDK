#include "im_jpegd_parser.h"

#include <string.h>

#include "im_check.h"

#define JPEGD_PARSER_COMPONENT_MAX        (3U)
#define JPEGD_PARSER_QT_TABLE_COUNT       (4U)
#define JPEGD_PARSER_HT_TABLE_COUNT       (4U)
#define JPEGD_PARSER_HW_HT_TABLE_COUNT    (2U)
#define JPEGD_PARSER_HUFF_BITS            (16U)
#define JPEGD_PARSER_HUFFVAL_MAX          (256U)
#define JPEGD_PARSER_HUFF_CODE_COUNT      (64U)
#define JPEGD_PARSER_HUFFSYMB_DC_BASE     (162U)
#define JPEGD_PARSER_HUFFSYMB_AC1_BASE    (174U)
#define JPEGD_PARSER_HUFFSYMB_AC_MAX      (162U)
#define JPEGD_PARSER_HUFFSYMB_DC_MAX      (12U)

typedef struct {
    uint8_t values[JPEGD_PARSER_QT_TABLE_BYTES];
    bool valid;
} jpegd_parser_quant_table_t;

typedef struct {
    uint8_t bits[JPEGD_PARSER_HUFF_BITS];
    uint8_t huffval[JPEGD_PARSER_HUFFVAL_MAX];
    uint16_t count;
    bool valid;
} jpegd_parser_huffman_table_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t restart_interval;
    uint32_t header_bytes;
    uint8_t num_components;
    uint8_t comp_id[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t samp_h[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t samp_v[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t qt_idx[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t dc_idx[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t ac_idx[JPEGD_PARSER_COMPONENT_MAX];
    jpegd_parser_quant_table_t qt[JPEGD_PARSER_QT_TABLE_COUNT];
    jpegd_parser_huffman_table_t dc[JPEGD_PARSER_HT_TABLE_COUNT];
    jpegd_parser_huffman_table_t ac[JPEGD_PARSER_HT_TABLE_COUNT];
} jpegd_parser_header_info_t;

static uint16_t jpegd_parser_be16(const uint8_t *p)
{
    return ((uint16_t)p[0] << 8) | p[1];
}

static uint32_t jpegd_parser_pack_u8x4(const uint8_t *p)
{
    return ((uint32_t)p[3] << 24) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8) |
           p[0];
}

static void jpegd_parser_pack_qt_words(const uint8_t *qt_bytes,
                                        uint32_t *qt_words)
{
    uint32_t i;

    for (i = 0U; i < JPEGD_PARSER_QT_TABLE_WORDS; i++) {
        qt_words[i] = jpegd_parser_pack_u8x4(&qt_bytes[i * 4U]);
    }
}

static error_code_t jpegd_parser_find_next_marker(const uint8_t **pos,
                                                  const uint8_t *end,
                                                  uint8_t *marker)
{
    const uint8_t *p = *pos;

    while ((p < end) && (*p != 0xFFU)) {
        p++;
    }

    if (p >= end) {
        return IM_ERR_INVALID_PARAM;
    }

    while ((p < end) && (*p == 0xFFU)) {
        p++;
    }

    if (p >= end) {
        return IM_ERR_INVALID_PARAM;
    }

    *marker = *p;
    *pos = p + 1;

    return IM_OK;
}

static error_code_t jpegd_parser_parse_dqt_segment(
    const uint8_t *seg,
    uint32_t seg_len,
    jpegd_parser_header_info_t *hdr)
{
    const uint8_t *p = seg;
    const uint8_t *end = seg + seg_len;

    while (p < end) {
        uint8_t pq_tq;
        uint8_t precision;
        uint8_t table_id;

        if ((uint32_t)(end - p) < 1U) {
            return IM_ERR_INVALID_PARAM;
        }

        pq_tq = *p++;
        precision = pq_tq >> 4;
        table_id = pq_tq & 0x0FU;

        if (table_id >= JPEGD_PARSER_QT_TABLE_COUNT) {
            return IM_ERR_INVALID_PARAM;
        }

        if (precision != 0U) {
            return IM_ERR_UNSUPPORTED;
        }

        if ((uint32_t)(end - p) < JPEGD_PARSER_QT_TABLE_BYTES) {
            return IM_ERR_INVALID_PARAM;
        }

        (void)memcpy(hdr->qt[table_id].values,
                     p,
                     JPEGD_PARSER_QT_TABLE_BYTES);
        hdr->qt[table_id].valid = true;
        p += JPEGD_PARSER_QT_TABLE_BYTES;
    }

    return IM_OK;
}

static error_code_t jpegd_parser_parse_sof0_segment(
    const uint8_t *seg,
    uint32_t seg_len,
    jpegd_parser_header_info_t *hdr)
{
    const uint8_t *p = seg;
    uint8_t precision;
    uint8_t num_components;
    uint8_t i;

    if (seg_len < 6U) {
        return IM_ERR_INVALID_PARAM;
    }

    precision = p[0];
    if (precision != 8U) {
        return IM_ERR_UNSUPPORTED;
    }

    hdr->height = jpegd_parser_be16(p + 1);
    hdr->width = jpegd_parser_be16(p + 3);
    num_components = p[5];

    if ((num_components == 0U) ||
        (num_components > JPEGD_PARSER_COMPONENT_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (seg_len < (6U + ((uint32_t)num_components * 3U))) {
        return IM_ERR_INVALID_PARAM;
    }

    hdr->num_components = num_components;

    p += 6;
    for (i = 0U; i < num_components; i++) {
        uint8_t hv = p[1];

        hdr->comp_id[i] = p[0];
        hdr->samp_h[i] = hv >> 4;
        hdr->samp_v[i] = hv & 0x0FU;
        hdr->qt_idx[i] = p[2];

        p += 3;
    }

    return IM_OK;
}

static error_code_t jpegd_parser_parse_dht_segment(
    const uint8_t *seg,
    uint32_t seg_len,
    jpegd_parser_header_info_t *hdr)
{
    const uint8_t *p = seg;
    const uint8_t *end = seg + seg_len;

    while (p < end) {
        uint8_t tc_th;
        uint8_t table_class;
        uint8_t table_id;
        uint8_t bits[JPEGD_PARSER_HUFF_BITS];
        uint32_t total_vals = 0U;
        uint32_t i;
        jpegd_parser_huffman_table_t *ht;

        if ((uint32_t)(end - p) < (1U + JPEGD_PARSER_HUFF_BITS)) {
            return IM_ERR_INVALID_PARAM;
        }

        tc_th = *p++;
        table_class = tc_th >> 4;
        table_id = tc_th & 0x0FU;

        if (table_id >= JPEGD_PARSER_HT_TABLE_COUNT) {
            return IM_ERR_INVALID_PARAM;
        }

        (void)memcpy(bits, p, JPEGD_PARSER_HUFF_BITS);
        p += JPEGD_PARSER_HUFF_BITS;

        for (i = 0U; i < JPEGD_PARSER_HUFF_BITS; i++) {
            total_vals += bits[i];
        }

        if (total_vals > JPEGD_PARSER_HUFFVAL_MAX) {
            return IM_ERR_INVALID_PARAM;
        }

        if ((uint32_t)(end - p) < total_vals) {
            return IM_ERR_INVALID_PARAM;
        }

        if (table_class == 0U) {
            if (total_vals > JPEGD_PARSER_HUFFSYMB_DC_MAX) {
                return IM_ERR_INVALID_PARAM;
            }
            ht = &hdr->dc[table_id];
        } else if (table_class == 1U) {
            if (total_vals > JPEGD_PARSER_HUFFSYMB_AC_MAX) {
                return IM_ERR_INVALID_PARAM;
            }
            ht = &hdr->ac[table_id];
        } else {
            return IM_ERR_INVALID_PARAM;
        }

        (void)memcpy(ht->bits, bits, JPEGD_PARSER_HUFF_BITS);
        (void)memset(ht->huffval, 0, sizeof(ht->huffval));
        (void)memcpy(ht->huffval, p, total_vals);
        ht->count = (uint16_t)total_vals;
        ht->valid = true;

        p += total_vals;
    }

    return IM_OK;
}

static error_code_t jpegd_parser_parse_dri_segment(
    const uint8_t *seg,
    uint32_t seg_len,
    jpegd_parser_header_info_t *hdr)
{
    if (seg_len < 2U) {
        return IM_ERR_INVALID_PARAM;
    }

    hdr->restart_interval = jpegd_parser_be16(seg);

    return IM_OK;
}

static int32_t jpegd_parser_get_component_index(
    const jpegd_parser_header_info_t *hdr,
    uint8_t component_id)
{
    uint8_t i;

    for (i = 0U; i < hdr->num_components; i++) {
        if (hdr->comp_id[i] == component_id) {
            return (int32_t)i;
        }
    }

    return -1;
}

static error_code_t jpegd_parser_parse_sos_segment(
    const uint8_t *seg,
    uint32_t seg_len,
    jpegd_parser_header_info_t *hdr)
{
    const uint8_t *p = seg;
    uint8_t scan_components;
    uint8_t i;

    if (seg_len < 1U) {
        return IM_ERR_INVALID_PARAM;
    }

    scan_components = *p++;
    if ((scan_components == 0U) ||
        (scan_components > JPEGD_PARSER_COMPONENT_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (seg_len < (1U + ((uint32_t)scan_components * 2U) + 3U)) {
        return IM_ERR_INVALID_PARAM;
    }

    for (i = 0U; i < scan_components; i++) {
        uint8_t component_id = p[0];
        uint8_t td_ta = p[1];
        int32_t component_index =
            jpegd_parser_get_component_index(hdr, component_id);

        if (component_index < 0) {
            return IM_ERR_INVALID_PARAM;
        }

        hdr->dc_idx[component_index] = (td_ta >> 4) & 0x0FU;
        hdr->ac_idx[component_index] = td_ta & 0x0FU;
        p += 2;
    }

    return IM_OK;
}

static error_code_t jpegd_parser_parse_jpeg_header(
    const uint8_t *buf,
    uint32_t len,
    jpegd_parser_header_info_t *hdr)
{
    const uint8_t *p = buf;
    const uint8_t *end = buf + len;

    (void)memset(hdr, 0, sizeof(*hdr));

    if ((len < 2U) || (p[0] != 0xFFU) || (p[1] != 0xD8U)) {
        return IM_ERR_INVALID_PARAM;
    }
    p += 2;

    while (true) {
        uint8_t marker;
        uint16_t seg_len;
        uint32_t payload_len;
        const uint8_t *seg;
        const uint8_t *seg_end;
        error_code_t ret;

        if (p >= end) {
            return IM_ERR_INVALID_PARAM;
        }

        ret = jpegd_parser_find_next_marker(&p, end, &marker);
        if (ret != IM_OK) {
            return ret;
        }

        if ((marker == 0x01U) ||
            ((marker >= 0xD0U) && (marker <= 0xD7U))) {
            continue;
        }

        if (marker == 0xD9U) {
            return IM_ERR_INVALID_PARAM;
        }

        if ((uint32_t)(end - p) < 2U) {
            return IM_ERR_INVALID_PARAM;
        }

        seg_len = jpegd_parser_be16(p);
        p += 2;

        if (seg_len < 2U) {
            return IM_ERR_INVALID_PARAM;
        }

        payload_len = (uint32_t)seg_len - 2U;
        if ((uint32_t)(end - p) < payload_len) {
            return IM_ERR_INVALID_PARAM;
        }

        seg = p;
        seg_end = seg + payload_len;

        switch (marker) {
        case 0xDB:
            ret = jpegd_parser_parse_dqt_segment(seg, payload_len, hdr);
            if (ret != IM_OK) {
                return ret;
            }
            break;
        case 0xC0:
            ret = jpegd_parser_parse_sof0_segment(seg, payload_len, hdr);
            if (ret != IM_OK) {
                return ret;
            }
            break;
        case 0xC4:
            ret = jpegd_parser_parse_dht_segment(seg, payload_len, hdr);
            if (ret != IM_OK) {
                return ret;
            }
            break;
        case 0xDD:
            ret = jpegd_parser_parse_dri_segment(seg, payload_len, hdr);
            if (ret != IM_OK) {
                return ret;
            }
            break;
        case 0xDA:
            ret = jpegd_parser_parse_sos_segment(seg, payload_len, hdr);
            if (ret != IM_OK) {
                return ret;
            }
            hdr->header_bytes = (uint32_t)(seg_end - buf);
            return IM_OK;
        case 0xC1:
        case 0xC2:
        case 0xC3:
        case 0xC5:
        case 0xC6:
        case 0xC7:
        case 0xC9:
        case 0xCA:
        case 0xCB:
        case 0xCD:
        case 0xCE:
        case 0xCF:
            return IM_ERR_UNSUPPORTED;
        default:
            break;
        }

        p = seg_end;
    }
}

static void jpegd_parser_pick_component_indices(const jpegd_parser_header_info_t *hdr,
                                                int32_t *y_idx,
                                                int32_t *u_idx,
                                                int32_t *v_idx)
{
    uint8_t i;

    *y_idx = -1;
    *u_idx = -1;
    *v_idx = -1;

    for (i = 0U; i < hdr->num_components; i++) {
        if (hdr->comp_id[i] == 1U) {
            *y_idx = (int32_t)i;
        } else if (hdr->comp_id[i] == 2U) {
            *u_idx = (int32_t)i;
        } else if (hdr->comp_id[i] == 3U) {
            *v_idx = (int32_t)i;
        }
    }

    if (hdr->num_components == 1U) {
        *y_idx = 0;
        *u_idx = 0;
        *v_idx = 0;
        return;
    }

    if (*y_idx < 0) {
        *y_idx = 0;
    }
    if (*u_idx < 0) {
        *u_idx = (hdr->num_components > 1U) ? 1 : *y_idx;
    }
    if (*v_idx < 0) {
        *v_idx = (hdr->num_components > 2U) ? 2 : *u_idx;
    }
}

static void jpegd_parser_pack_huffmin_words(const uint16_t *min_codes,
                                            uint32_t *huffmin_words)
{
    uint32_t i = 0U;
    uint32_t o = 0U;

    while (i < JPEGD_PARSER_HUFF_CODE_COUNT) {
        uint32_t v;
        uint32_t min0;
        uint32_t min1;
        uint32_t min2;
        uint32_t min3;

        v = min_codes[i++] & 0x1U;
        v = (v << 2) | (min_codes[i++] & 0x3U);
        v = (v << 3) | (min_codes[i++] & 0x7U);
        min3 = (v >> 2) & 0xFU;

        v = (v << 4) | (min_codes[i++] & 0xFU);
        v = (v << 5) | (min_codes[i++] & 0x1FU);
        v = (v << 6) | (min_codes[i++] & 0x3FU);
        v = (v << 7) | (min_codes[i++] & 0x7FU);
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        min2 = v;

        v = min_codes[i++] & 0xFFU;
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        min1 = v;

        v = min_codes[i++] & 0xFFU;
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        v = (v << 8) | (min_codes[i++] & 0xFFU);
        min0 = v;

        huffmin_words[o++] = min0;
        huffmin_words[o++] = min1;
        huffmin_words[o++] = min2;
        huffmin_words[o++] = min3;
    }
}

static error_code_t jpegd_parser_fill_hw_huff_table(const jpegd_parser_huffman_table_t *ht,
                                                    uint8_t table_class,
                                                    uint8_t table_id,
                                                    uint16_t *min_codes,
                                                    int32_t *base,
                                                    uint8_t *symb)
{
    uint32_t slot;
    uint32_t abase;
    uint32_t bbase;
    uint32_t blimit;
    uint32_t code = 0U;
    uint32_t pos = 0U;
    uint32_t i;

    if (!ht->valid) {
        return IM_ERR_INVALID_PARAM;
    }

    if (table_id >= JPEGD_PARSER_HW_HT_TABLE_COUNT) {
        return IM_ERR_UNSUPPORTED;
    }

    if (table_class == 1U) {
        slot = (table_id != 0U) ? 2U : 0U;
        bbase = (table_id != 0U) ? JPEGD_PARSER_HUFFSYMB_AC1_BASE : 0U;
        blimit = bbase + JPEGD_PARSER_HUFFSYMB_AC_MAX;
    } else {
        slot = (table_id != 0U) ? 3U : 1U;
        bbase = JPEGD_PARSER_HUFFSYMB_DC_BASE;
        blimit = bbase + JPEGD_PARSER_HUFFSYMB_DC_MAX;
    }

    abase = slot * JPEGD_PARSER_HUFF_BITS;

    for (i = 0U; i < JPEGD_PARSER_HUFF_BITS; i++) {
        uint32_t cnt = ht->bits[i];
        uint32_t j;

        min_codes[abase + i] = (uint16_t)code;
        base[abase + i] = (int32_t)bbase - (int32_t)code;

        for (j = 0U; j < cnt; j++) {
            uint8_t value;

            if ((pos >= ht->count) || (bbase >= blimit)) {
                return IM_ERR_INVALID_PARAM;
            }

            value = ht->huffval[pos++];
            if (table_class == 0U) {
                uint8_t nibble = value & 0x0FU;

                if (table_id != 0U) {
                    nibble <<= 4;
                }
                symb[bbase] |= nibble;
            } else {
                symb[bbase] = value;
            }

            bbase++;
            code++;
        }

        code <<= 1;
    }

    return (pos == ht->count) ? IM_OK : IM_ERR_INVALID_PARAM;
}

static error_code_t jpegd_parser_build_hw_tables(
    const jpegd_parser_header_info_t *hdr,
    im_jpegd_header_parse_result_t *result)
{
    uint16_t min_codes[JPEGD_PARSER_HUFF_CODE_COUNT] = {0};
    int32_t base[JPEGD_PARSER_HUFF_CODE_COUNT];
    uint8_t symb[JPEGD_PARSER_HUFFSYMB_WORDS];
    int32_t y_idx;
    int32_t u_idx;
    int32_t v_idx;
    uint8_t qt_sel[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t hd_sel[JPEGD_PARSER_COMPONENT_MAX];
    uint8_t ha_sel[JPEGD_PARSER_COMPONENT_MAX];
    bool used_dc[JPEGD_PARSER_HW_HT_TABLE_COUNT] = {false};
    bool used_ac[JPEGD_PARSER_HW_HT_TABLE_COUNT] = {false};
    uint32_t i;

    for (i = 0U; i < JPEGD_PARSER_HUFF_CODE_COUNT; i++) {
        base[i] = -1;
    }
    (void)memset(symb, 0, sizeof(symb));

    if ((hdr->width == 0U) || (hdr->height == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((hdr->num_components != 1U) && (hdr->num_components != 3U)) {
        return IM_ERR_UNSUPPORTED;
    }

    jpegd_parser_pick_component_indices(hdr, &y_idx, &u_idx, &v_idx);

    qt_sel[0] = hdr->qt_idx[y_idx];
    qt_sel[1] = hdr->qt_idx[u_idx];
    qt_sel[2] = hdr->qt_idx[v_idx];
    hd_sel[0] = hdr->dc_idx[y_idx];
    hd_sel[1] = hdr->dc_idx[u_idx];
    hd_sel[2] = hdr->dc_idx[v_idx];
    ha_sel[0] = hdr->ac_idx[y_idx];
    ha_sel[1] = hdr->ac_idx[u_idx];
    ha_sel[2] = hdr->ac_idx[v_idx];

    if (hdr->num_components == 1U) {
        qt_sel[1] = qt_sel[0];
        qt_sel[2] = qt_sel[0];
        hd_sel[1] = hd_sel[0];
        hd_sel[2] = hd_sel[0];
        ha_sel[1] = ha_sel[0];
        ha_sel[2] = ha_sel[0];
    }

    for (i = 0U; i < JPEGD_PARSER_COMPONENT_MAX; i++) {
        if (qt_sel[i] >= JPEGD_PARSER_QT_TABLE_COUNT) {
            return IM_ERR_INVALID_PARAM;
        }

        if ((hd_sel[i] >= JPEGD_PARSER_HW_HT_TABLE_COUNT) ||
            (ha_sel[i] >= JPEGD_PARSER_HW_HT_TABLE_COUNT)) {
            return IM_ERR_UNSUPPORTED;
        }

        if (!hdr->qt[qt_sel[i]].valid) {
            return IM_ERR_INVALID_PARAM;
        }

        used_dc[hd_sel[i]] = true;
        used_ac[ha_sel[i]] = true;
    }

    jpegd_parser_pack_qt_words(hdr->qt[qt_sel[0]].values, result->qt_y);
    jpegd_parser_pack_qt_words(hdr->qt[qt_sel[1]].values, result->qt_u);
    if (qt_sel[2] == qt_sel[1]) {
        (void)memcpy(result->qt_v, result->qt_u, sizeof(result->qt_v));
    } else {
        jpegd_parser_pack_qt_words(hdr->qt[qt_sel[2]].values, result->qt_v);
    }

    for (i = 0U; i < JPEGD_PARSER_HW_HT_TABLE_COUNT; i++) {
        error_code_t ret;

        if (used_dc[i] && !hdr->dc[i].valid) {
            return IM_ERR_INVALID_PARAM;
        }

        if (used_ac[i] && !hdr->ac[i].valid) {
            return IM_ERR_INVALID_PARAM;
        }

        if (used_ac[i]) {
            ret = jpegd_parser_fill_hw_huff_table(&hdr->ac[i],
                                                  1U,
                                                  (uint8_t)i,
                                                  min_codes,
                                                  base,
                                                  symb);
            if (ret != IM_OK) {
                return ret;
            }
        }

        if (used_dc[i]) {
            ret = jpegd_parser_fill_hw_huff_table(&hdr->dc[i],
                                                  0U,
                                                  (uint8_t)i,
                                                  min_codes,
                                                  base,
                                                  symb);
            if (ret != IM_OK) {
                return ret;
            }
        }
    }

    jpegd_parser_pack_huffmin_words(min_codes, result->huffmin);

    for (i = 0U; i < JPEGD_PARSER_HUFFBASE_WORDS; i++) {
        result->huffbase[i] = (uint32_t)base[i] & 0x1FFU;
    }

    for (i = 0U; i < JPEGD_PARSER_HUFFSYMB_WORDS; i++) {
        result->huffsymb[i] = symb[i];
    }

    result->param.tables.qt_y = result->qt_y;
    result->param.tables.qt_u = result->qt_u;
    result->param.tables.qt_v = result->qt_v;
    result->param.tables.huffmin = result->huffmin;
    result->param.tables.huffbase = result->huffbase;
    result->param.tables.huffsymb = result->huffsymb;

    return IM_OK;
}

error_code_t im_jpegd_parse_header(const void *jpeg_addr,
                                   uint32_t jpeg_size,
                                   im_jpegd_header_parse_result_t *result)
{
    const uint8_t *jpeg = (const uint8_t *)jpeg_addr;
    jpegd_parser_header_info_t hdr;
    error_code_t ret;
    uint8_t i;

    IM_PARAM_CHECK_RETURN(jpeg_addr != NULL, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(jpeg_size != 0U, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(result != NULL, IM_ERR_INVALID_PARAM);

    (void)memset(result, 0, sizeof(*result));
    hal_jpegd_struct_init(&result->param, &result->config, &result->frame);

    ret = jpegd_parser_parse_jpeg_header(jpeg, jpeg_size, &hdr);
    if (ret != IM_OK) {
        return ret;
    }

    if ((hdr.header_bytes == 0U) || (hdr.header_bytes >= jpeg_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    result->param.width = hdr.width;
    result->param.height = hdr.height;
    result->config.re.restart_markers_en = hdr.restart_interval > 0U;
    result->config.re.restart_mcu_num = hdr.restart_interval;
    result->frame.bitstream_addr = (const void *)(jpeg + hdr.header_bytes);
    result->frame.bitstream_size = jpeg_size - hdr.header_bytes;
    result->header_bytes = hdr.header_bytes;
    result->num_components = hdr.num_components;

    for (i = 0U; i < hdr.num_components; i++) {
        result->sample_h[i] = hdr.samp_h[i];
        result->sample_v[i] = hdr.samp_v[i];
    }

    ret = jpegd_parser_build_hw_tables(&hdr, result);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
