#include "im_can_protocol.h"

#include <string.h>

#define IM_CAN_INVALID_DLC ((uint32_t)0xFFFFFFFFUL)

typedef struct {
    uint32_t bitrate;
    hal_can_bit_timing_t nominal;
    hal_can_bit_timing_t data;
    bool nominal_supported;
    bool data_supported;
} im_can_protocol_timing_entry_t;

typedef struct {
    uint32_t module_clock_hz;
    const im_can_protocol_timing_entry_t *entries;
    uint32_t entry_count;
} im_can_protocol_timing_table_t;

#define IM_CAN_PROTOCOL_TIMING(_divider, _tseg2, _tseg1)    \
    {                                                       \
        .tseg1 = (_tseg1),                                  \
        .tseg2 = (_tseg2),                                  \
        /* SJW must not exceed TSEG2. */                    \
        .sjw = (((_tseg2) < 3U) ? (_tseg2) : 3U),           \
        .divider = (_divider),                              \
    }

#define IM_CAN_PROTOCOL_FULL_TIMING(_bitrate,                                \
                                    _nom_divider, _nom_tseg2, _nom_tseg1,    \
                                    _data_divider, _data_tseg2, _data_tseg1) \
    {                                                                        \
        .bitrate = (_bitrate),                                               \
        .nominal = IM_CAN_PROTOCOL_TIMING(_nom_divider,                      \
                                       _nom_tseg2,                           \
                                       _nom_tseg1),                          \
        .data = IM_CAN_PROTOCOL_TIMING(_data_divider,                        \
                                    _data_tseg2,                             \
                                    _data_tseg1),                            \
        .nominal_supported = true,                                           \
        .data_supported = true,                                              \
    }

#define IM_CAN_PROTOCOL_FD_TIMING(_bitrate,                                  \
                                  _nom_divider, _nom_tseg2, _nom_tseg1,      \
                                  _data_divider, _data_tseg2, _data_tseg1)   \
    {                                                                        \
        .bitrate = (_bitrate),                                               \
        .nominal = IM_CAN_PROTOCOL_TIMING(_nom_divider,                      \
                                          _nom_tseg2,                        \
                                          _nom_tseg1),                       \
        .data = IM_CAN_PROTOCOL_TIMING(_data_divider,                        \
                                       _data_tseg2,                          \
                                       _data_tseg1),                         \
        .data_supported = true,                                              \
    }

/*
 * Predefined bit-timing tables. Values are final hardware fields, used as-is:
 * nothing is verified, recomputed or adjusted at runtime.
 * Each supported module clock and bitrate requires a matching table row.
 */
static const im_can_protocol_timing_entry_t s_im_can_timing_table_8m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(50000U, 7U, 7U, 10U, 7U, 7U, 10U),
    IM_CAN_PROTOCOL_FULL_TIMING(100000U, 3U, 7U, 10U, 3U, 7U, 10U),
    IM_CAN_PROTOCOL_FULL_TIMING(125000U, 3U, 6U, 7U, 3U, 6U, 7U),
    IM_CAN_PROTOCOL_FULL_TIMING(250000U, 3U, 2U, 3U, 3U, 2U, 3U),
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 0U, 6U, 7U, 0U, 6U, 7U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 0U, 2U, 3U, 0U, 2U, 3U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_12m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(100000U, 4U, 7U, 14U, 4U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(125000U, 3U, 7U, 14U, 3U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(250000U, 1U, 7U, 14U, 1U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 0U, 7U, 14U, 0U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 1U, 1U, 2U, 1U, 1U, 2U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_16m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 1U, 4U, 9U, 1U, 4U, 9U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 0U, 4U, 9U, 0U, 4U, 9U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_24m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(125000U, 7U, 7U, 14U, 7U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(250000U, 3U, 7U, 14U, 3U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 1U, 7U, 14U, 1U, 7U, 14U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 0U, 7U, 14U, 0U, 7U, 14U),
    IM_CAN_PROTOCOL_FD_TIMING(4000000U, 0U, 7U, 14U, 0U, 1U, 2U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_50m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 4U, 5U, 12U, 4U, 5U, 12U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 1U, 7U, 15U, 1U, 7U, 15U),
    IM_CAN_PROTOCOL_FD_TIMING(2000000U, 1U, 7U, 15U, 0U, 7U, 15U),
    IM_CAN_PROTOCOL_FD_TIMING(5000000U, 1U, 7U, 15U, 0U, 3U, 4U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_80m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 7U, 5U, 12U, 7U, 5U, 12U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 3U, 5U, 12U, 3U, 5U, 12U),
    IM_CAN_PROTOCOL_FD_TIMING(2000000U, 3U, 5U, 12U, 1U, 5U, 12U),
    IM_CAN_PROTOCOL_FD_TIMING(4000000U, 3U, 5U, 12U, 0U, 5U, 12U),
    IM_CAN_PROTOCOL_FD_TIMING(5000000U, 3U, 5U, 12U, 0U, 4U, 9U),
    IM_CAN_PROTOCOL_FD_TIMING(8000000U, 3U, 5U, 12U, 0U, 2U, 5U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_100m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 9U, 5U, 12U, 9U, 5U, 12U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 4U, 5U, 12U, 4U, 5U, 12U),
    IM_CAN_PROTOCOL_FD_TIMING(2000000U, 4U, 5U, 12U, 4U, 1U, 6U),
    IM_CAN_PROTOCOL_FD_TIMING(4000000U, 4U, 5U, 12U, 0U, 7U, 15U),
    IM_CAN_PROTOCOL_FD_TIMING(5000000U, 4U, 5U, 12U, 1U, 1U, 6U),
};

static const im_can_protocol_timing_entry_t s_im_can_timing_table_125m[] = {
    IM_CAN_PROTOCOL_FULL_TIMING(500000U, 9U, 7U, 15U, 9U, 7U, 15U),
    IM_CAN_PROTOCOL_FULL_TIMING(1000000U, 4U, 7U, 15U, 4U, 7U, 15U),
    IM_CAN_PROTOCOL_FD_TIMING(5000000U, 4U, 7U, 15U, 0U, 7U, 15U),
};

#define IM_CAN_PROTOCOL_TIMING_TABLE(_clock, _entries)          \
    {                                                           \
        .module_clock_hz = (_clock),                            \
        .entries = (_entries),                                  \
        .entry_count = (uint32_t)(sizeof(_entries) /            \
                                  sizeof((_entries)[0])),       \
    }

static const im_can_protocol_timing_table_t s_im_can_timing_tables[] = {
    IM_CAN_PROTOCOL_TIMING_TABLE(8000000U, s_im_can_timing_table_8m),
    IM_CAN_PROTOCOL_TIMING_TABLE(12000000U, s_im_can_timing_table_12m),
    IM_CAN_PROTOCOL_TIMING_TABLE(16000000U, s_im_can_timing_table_16m),
    IM_CAN_PROTOCOL_TIMING_TABLE(24000000U, s_im_can_timing_table_24m),
    IM_CAN_PROTOCOL_TIMING_TABLE(50000000U, s_im_can_timing_table_50m),
    IM_CAN_PROTOCOL_TIMING_TABLE(80000000U, s_im_can_timing_table_80m),
    IM_CAN_PROTOCOL_TIMING_TABLE(100000000U, s_im_can_timing_table_100m),
    IM_CAN_PROTOCOL_TIMING_TABLE(125000000U, s_im_can_timing_table_125m),
};

error_code_t im_can_receive_timeout_status_get(uint32_t timeout_ms)
{
    return (timeout_ms == IM_TIMEOUT_NO_WAIT_MS) ? IM_ERR_NOT_READY : IM_ERR_TIMEOUT;
}

bool im_can_protocol_timing_is_valid(const hal_can_timing_t *timing)
{
    if (timing == NULL) {
        return false;
    }

    return (timing->nominal.tseg1 <= 15U) &&
           (timing->nominal.tseg2 <= 7U) &&
           (timing->nominal.sjw <= 3U) &&
           (timing->nominal.divider <= 63U) &&
           (timing->nominal.sjw <= timing->nominal.tseg2) &&
           (timing->data.tseg1 <= 15U) &&
           (timing->data.tseg2 <= 7U) &&
           (timing->data.sjw <= 3U) &&
           (timing->data.divider <= 63U) &&
           (timing->data.sjw <= timing->data.tseg2);
}

uint32_t im_can_protocol_len_to_dlc(uint32_t len)
{
    if (len <= 8U) {
        return len;
    }
    if (len <= 12U) {
        return 9U;
    }
    if (len <= 16U) {
        return 10U;
    }
    if (len <= 20U) {
        return 11U;
    }
    if (len <= 24U) {
        return 12U;
    }
    if (len <= 32U) {
        return 13U;
    }
    if (len <= 48U) {
        return 14U;
    }
    return (len <= IM_CAN_MAX_DATA_LEN) ? 15U : IM_CAN_INVALID_DLC;
}

uint32_t im_can_protocol_dlc_to_len(uint32_t dlc, bool is_fd)
{
    static const uint8_t fd_lengths[] = {
        0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U,
        8U, 12U, 16U, 20U, 24U, 32U, 48U, 64U,
    };

    if (dlc > 15U) {
        return IM_CAN_INVALID_DLC;
    }
    if (!is_fd && (dlc > IM_CAN_CLASSIC_MAX_DATA_LEN)) {
        return IM_CAN_CLASSIC_MAX_DATA_LEN;
    }
    return fd_lengths[dlc];
}

bool im_can_protocol_frame_len_is_valid(uint32_t len, bool is_fd)
{
    if (!is_fd) {
        return len <= IM_CAN_CLASSIC_MAX_DATA_LEN;
    }
    if (len <= IM_CAN_CLASSIC_MAX_DATA_LEN) {
        return true;
    }
    return (len == 12U) || (len == 16U) || (len == 20U) ||
           (len == 24U) || (len == 32U) || (len == 48U) ||
           (len == IM_CAN_MAX_DATA_LEN);
}

static bool im_can_protocol_frame_is_valid(const im_can_frame_t *frame)
{
    uint32_t id_max;

    if (frame == NULL) {
        return false;
    }
    id_max = frame->is_extended ? IM_CAN_EXT_ID_MAX : IM_CAN_STD_ID_MAX;
    if (frame->id > id_max) {
        return false;
    }
    if (frame->is_remote) {
        return !frame->is_fd && !frame->brs && (frame->len == 0U) &&
               (frame->dlc <= IM_CAN_CLASSIC_MAX_DATA_LEN);
    }
    return (!frame->brs || frame->is_fd) &&
           im_can_protocol_frame_len_is_valid(frame->len, frame->is_fd);
}

error_code_t im_can_protocol_frame_prepare(const im_can_frame_t *frame,
                                           im_can_frame_t *prepared_out)
{
    im_can_frame_t prepared;
    uint32_t wire_len;

    if ((frame == NULL) || (prepared_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    prepared = *frame;
    if (!prepared.is_remote && prepared.is_fd &&
        !im_can_protocol_frame_len_is_valid(prepared.len, true)) {
        if (prepared.len > IM_CAN_MAX_DATA_LEN) {
            return IM_ERR_INVALID_PARAM;
        }
        wire_len = im_can_protocol_dlc_to_len(im_can_protocol_len_to_dlc(prepared.len), true);
        (void)memset(&prepared.data[prepared.len],
                     0,
                     wire_len - prepared.len);
        prepared.len = wire_len;
    }
    if (!im_can_protocol_frame_is_valid(&prepared)) {
        return IM_ERR_INVALID_PARAM;
    }

    *prepared_out = prepared;
    return IM_OK;
}

error_code_t im_can_protocol_timing_table_lookup(uint32_t module_clock_hz,
                                                 uint32_t nominal_bitrate,
                                                 uint32_t data_bitrate,
                                                 bool fd_enable,
                                                 hal_can_timing_t *timing_out)
{
    const im_can_protocol_timing_table_t *table = NULL;
    const im_can_protocol_timing_entry_t *nominal_entry = NULL;
    const im_can_protocol_timing_entry_t *data_entry = NULL;
    uint32_t table_index;
    uint32_t entry_index;

    if ((module_clock_hz == 0U) || (nominal_bitrate == 0U) ||
        (timing_out == NULL) || (fd_enable && (data_bitrate == 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    for (table_index = 0U;
         table_index < (uint32_t)(sizeof(s_im_can_timing_tables) /
                                  sizeof(s_im_can_timing_tables[0]));
         table_index++) {
        if (s_im_can_timing_tables[table_index].module_clock_hz ==
            module_clock_hz) {
            table = &s_im_can_timing_tables[table_index];
            break;
        }
    }
    if (table == NULL) {
        return IM_ERR_UNSUPPORTED;
    }

    for (entry_index = 0U; entry_index < table->entry_count; entry_index++) {
        if (table->entries[entry_index].bitrate == nominal_bitrate) {
            nominal_entry = &table->entries[entry_index];
        }
        if (table->entries[entry_index].bitrate == data_bitrate) {
            data_entry = &table->entries[entry_index];
        }
    }
    if ((nominal_entry == NULL) || !nominal_entry->nominal_supported ||
        (fd_enable && ((data_entry == NULL) || !data_entry->data_supported))) {
        return IM_ERR_UNSUPPORTED;
    }

    timing_out->nominal = nominal_entry->nominal;
    timing_out->data = fd_enable ? data_entry->data : nominal_entry->nominal;
    timing_out->triple_sampling = nominal_bitrate < 500000U;
    return IM_OK;
}
