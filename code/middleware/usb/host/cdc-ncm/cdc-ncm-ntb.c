#include "cdc-ncm.h"
#include <le_byteshift.h>

#define CDC_NCM_CRC32_POLY    0xedb88320U

static u32 cdc_ncm_crc32(u32 crc, const u8 *data, u32 len)
{
    u32 i;

    crc ^= 0xffffffffU;
    while (len--) {
        crc ^= *data++;
        for (i = 0; i < 8; i++)
            crc = (crc >> 1) ^
                  (CDC_NCM_CRC32_POLY & (0U - (crc & 1U)));
    }

    return crc ^ 0xffffffffU;
}

static int cdc_ncm_rx_frame(struct cdc_ncm_ctx *ctx, u8 *frame, u32 len)
{
    struct pbuf *p;

    if (len < CDC_NCM_ETH_HLEN || len > ctx->max_datagram_size) {
        ctx->stats.rx_frame_oversize++;
        return -EINVAL;
    }

    p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);
    if (!p) {
        ctx->stats.rx_alloc_fail++;
        return -ENOMEM;
    }

    if (pbuf_take(p, frame, len) != ERR_OK) {
        pbuf_free(p);
        ctx->stats.rx_alloc_fail++;
        return -ENOMEM;
    }

    if (!ctx->netif.input || ctx->netif.input(p, &ctx->netif) != ERR_OK) {
        pbuf_free(p);
        ctx->stats.rx_input_fail++;
        return -EIO;
    }

    ctx->stats.rx_frame++;
    return 0;
}

static u32 cdc_ncm_frame_crc32(const void *data, u32 len)
{
    return cdc_ncm_crc32(0, data, len);
}

static int cdc_ncm_rx_frame_crc(struct cdc_ncm_ctx *ctx, u8 *frame,
                u32 len, bool crc_appended)
{
    u32 frame_len = len;

    if (crc_appended) {
        u32 expect;
        u32 actual;

        ctx->stats.rx_crc_frame++;
        if (len < CDC_NCM_ETH_HLEN + CDC_NCM_CRC_LEN) {
            ctx->stats.rx_crc_fail++;
            return -EINVAL;
        }

        frame_len = len - CDC_NCM_CRC_LEN;
        expect = get_unaligned_le32(frame + frame_len);
        actual = cdc_ncm_frame_crc32(frame, frame_len);
        if (expect != actual) {
            ctx->stats.rx_crc_fail++;
            return -EBADMSG;
        }

        ctx->stats.rx_crc_ok++;
        ctx->stats.rx_crc_strip++;
    }

    return cdc_ncm_rx_frame(ctx, frame, frame_len);
}

static int cdc_ncm_add_u16_overflow(u16 a, u16 b, u16 *sum)
{
    u32 value = (u32)a + b;

    if (value > 0xffff)
        return -EOVERFLOW;

    *sum = value;
    return 0;
}

static bool cdc_ncm_u32_range_valid(u32 index, u32 length, u32 limit)
{
    if (index >= limit)
        return false;

    return length <= limit - index;
}

static int cdc_ncm_rx_ndp16(struct cdc_ncm_ctx *ctx, u8 *buf, int len,
                u16 ndp_index, u16 *next_ndp)
{
    struct usb_cdc_ncm_ndp16 *ndp;
    struct usb_cdc_ncm_dpe16 *dpe;
    u16 ndp_len;
    bool has_terminator = false;
    bool crc_appended = false;
    int count;
    int i;

    if (ndp_index < USB_CDC_NCM_NDP16_INDEX_MIN ||
        (ndp_index & 0x3) ||
        ndp_index + sizeof(*ndp) > (u16)len) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_next++;
        return -EINVAL;
    }

    ndp = (struct usb_cdc_ncm_ndp16 *)(buf + ndp_index);
    if (ndp->dwSignature == USB_CDC_NCM_NDP16_CRC_SIGN) {
        crc_appended = true;
        ctx->stats.rx_crc_ndp++;
    } else if (ndp->dwSignature != USB_CDC_NCM_NDP16_NOCRC_SIGN) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_sig++;
        return -EINVAL;
    }

    ndp_len = ndp->wLength;
    if (ndp_len < sizeof(*ndp) + sizeof(*dpe) ||
        ((ndp_len - sizeof(*ndp)) % sizeof(*dpe)) ||
        ndp_index + ndp_len > (u16)len) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_len++;
        return -EINVAL;
    }

    *next_ndp = ndp->wNextNdpIndex;
    if (*next_ndp &&
        (*next_ndp < USB_CDC_NCM_NDP16_INDEX_MIN ||
         *next_ndp + sizeof(*ndp) > (u16)len)) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_next++;
        return -EINVAL;
    }

    count = (ndp_len - sizeof(*ndp)) / sizeof(*dpe);
    dpe = ndp->dpe16;

    for (i = 0; i < count && i < CDC_NCM_NDP16_DPE_MAX; i++) {
        u16 index = dpe[i].wDatagramIndex;
        u16 dlen = dpe[i].wDatagramLength;
        u32 crc_len = crc_appended ? CDC_NCM_CRC_LEN : 0;
        u32 frame_len;
        u16 end;

        if (!index && !dlen) {
            has_terminator = true;
            return 0;
        }

        if (!index) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_bad_dpe_index++;
            continue;
        }

        if (!dlen) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_dpe_zero_len++;
            continue;
        }

        if (dlen < CDC_NCM_ETH_HLEN + crc_len) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_bad_dpe_len++;
            continue;
        }

        if (index >= len ||
            cdc_ncm_add_u16_overflow(index, dlen, &end) ||
            end > len) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_bad_dpe_index++;
            continue;
        }

        frame_len = dlen - crc_len;
        if (frame_len > ctx->max_datagram_size) {
            ctx->stats.rx_frame_oversize++;
            continue;
        }

        cdc_ncm_rx_frame_crc(ctx, buf + index, dlen, crc_appended);
    }

    if (i >= CDC_NCM_NDP16_DPE_MAX) {
        ctx->stats.rx_bad_dpe++;
        ctx->stats.rx_dpe_too_many++;
    }

    if (!has_terminator) {
        ctx->stats.rx_bad_dpe++;
        ctx->stats.rx_dpe_no_term++;
    }

    return 0;
}

static int cdc_ncm_rx_ndp32(struct cdc_ncm_ctx *ctx, u8 *buf, int len,
                u32 ndp_index, u32 *next_ndp)
{
    struct usb_cdc_ncm_ndp32 *ndp;
    struct usb_cdc_ncm_dpe32 *dpe;
    u16 ndp_len;
    bool has_terminator = false;
    bool crc_appended = false;
    int count;
    int i;

    if (ndp_index < USB_CDC_NCM_NDP32_INDEX_MIN ||
        (ndp_index & 0x3) ||
        !cdc_ncm_u32_range_valid(ndp_index, sizeof(*ndp), len)) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_next++;
        return -EINVAL;
    }

    ndp = (struct usb_cdc_ncm_ndp32 *)(buf + ndp_index);
    if (ndp->dwSignature == USB_CDC_NCM_NDP32_CRC_SIGN) {
        crc_appended = true;
        ctx->stats.rx_crc_ndp++;
    } else if (ndp->dwSignature != USB_CDC_NCM_NDP32_NOCRC_SIGN) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_sig++;
        return -EINVAL;
    }

    ndp_len = ndp->wLength;
    if (ndp_len < sizeof(*ndp) + sizeof(*dpe) ||
        ((ndp_len - sizeof(*ndp)) % sizeof(*dpe)) ||
        !cdc_ncm_u32_range_valid(ndp_index, ndp_len, len)) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_len++;
        return -EINVAL;
    }

    *next_ndp = ndp->dwNextNdpIndex;
    if (*next_ndp &&
        (*next_ndp < USB_CDC_NCM_NDP32_INDEX_MIN ||
         !cdc_ncm_u32_range_valid(*next_ndp, sizeof(*ndp), len))) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_bad_ndp_next++;
        return -EINVAL;
    }

    count = (ndp_len - sizeof(*ndp)) / sizeof(*dpe);
    dpe = ndp->dpe32;

    for (i = 0; i < count && i < CDC_NCM_NDP32_DPE_MAX; i++) {
        u32 index = dpe[i].dwDatagramIndex;
        u32 dlen = dpe[i].dwDatagramLength;
        u32 crc_len = crc_appended ? CDC_NCM_CRC_LEN : 0;
        u32 frame_len;

        if (!index && !dlen) {
            has_terminator = true;
            return 0;
        }

        if (!index) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_bad_dpe_index++;
            continue;
        }

        if (!dlen) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_dpe_zero_len++;
            continue;
        }

        if (dlen < CDC_NCM_ETH_HLEN + crc_len) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_bad_dpe_len++;
            continue;
        }

        if (!cdc_ncm_u32_range_valid(index, dlen, len)) {
            ctx->stats.rx_bad_dpe++;
            ctx->stats.rx_bad_dpe_index++;
            continue;
        }

        frame_len = dlen - crc_len;
        if (frame_len > ctx->max_datagram_size) {
            ctx->stats.rx_frame_oversize++;
            continue;
        }

        cdc_ncm_rx_frame_crc(ctx, buf + index, dlen, crc_appended);
    }

    if (i >= CDC_NCM_NDP32_DPE_MAX) {
        ctx->stats.rx_bad_dpe++;
        ctx->stats.rx_dpe_too_many++;
    }

    if (!has_terminator) {
        ctx->stats.rx_bad_dpe++;
        ctx->stats.rx_dpe_no_term++;
    }

    return 0;
}

int cdc_ncm_rx_fixup16(struct cdc_ncm_ctx *ctx, u8 *buf, int len)
{
    struct usb_cdc_ncm_nth16 *nth;
    u16 ndp_index;
    u16 block_len;
    int chain;

    if (len < (int)sizeof(*nth)) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_short_ntb++;
        return -EINVAL;
    }

    nth = (struct usb_cdc_ncm_nth16 *)buf;
    if (nth->dwSignature != USB_CDC_NCM_NTH16_SIGN) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_sig++;
        return -EINVAL;
    }

    if (nth->wHeaderLength < sizeof(*nth) ||
        nth->wHeaderLength > len) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_len++;
        return -EINVAL;
    }

    block_len = nth->wBlockLength;
    if (block_len < nth->wHeaderLength || block_len > len) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_block++;
        return -EINVAL;
    }

    ctx->stats.rx_ntb++;
    ctx->stats.rx_ntb16++;
    if (ctx->rx_seq_valid &&
        (u16)(ctx->rx_seq + 1) != nth->wSequence)
        ctx->stats.rx_seq_mismatch++;
    ctx->rx_seq = nth->wSequence;
    ctx->rx_seq_valid = true;

    ndp_index = nth->wNdpIndex;
    if (ndp_index &&
        (ndp_index < USB_CDC_NCM_NDP16_INDEX_MIN ||
         ndp_index + sizeof(struct usb_cdc_ncm_ndp16) > block_len)) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_ndp_index++;
        return -EINVAL;
    }

    for (chain = 0; ndp_index && chain < CDC_NCM_NDP_CHAIN_MAX; chain++) {
        u16 next_ndp = 0;
        int ret;

        ret = cdc_ncm_rx_ndp16(ctx, buf, block_len, ndp_index, &next_ndp);
        if (ret)
            return ret;

        if (next_ndp == ndp_index) {
            ctx->stats.rx_bad_ndp++;
            ctx->stats.rx_bad_ndp_next++;
            return -EINVAL;
        }

        ndp_index = next_ndp;
    }

    if (chain >= CDC_NCM_NDP_CHAIN_MAX) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_ndp_chain_too_deep++;
    }

    return 0;
}

int cdc_ncm_rx_fixup32(struct cdc_ncm_ctx *ctx, u8 *buf, int len)
{
    struct usb_cdc_ncm_nth32 *nth;
    u32 ndp_index;
    u32 block_len;
    int chain;

    if (len < (int)sizeof(*nth)) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_short_ntb++;
        return -EINVAL;
    }

    nth = (struct usb_cdc_ncm_nth32 *)buf;
    if (nth->dwSignature != USB_CDC_NCM_NTH32_SIGN) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_sig++;
        return -EINVAL;
    }

    if (nth->wHeaderLength < sizeof(*nth) ||
        nth->wHeaderLength > len) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_len++;
        return -EINVAL;
    }

    block_len = nth->dwBlockLength;
    if (block_len < nth->wHeaderLength || block_len > (u32)len) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_block++;
        return -EINVAL;
    }

    ctx->stats.rx_ntb++;
    ctx->stats.rx_ntb32++;
    if (ctx->rx_seq_valid &&
        (u16)(ctx->rx_seq + 1) != nth->wSequence)
        ctx->stats.rx_seq_mismatch++;
    ctx->rx_seq = nth->wSequence;
    ctx->rx_seq_valid = true;

    ndp_index = nth->dwNdpIndex;
    if (ndp_index &&
        (ndp_index < USB_CDC_NCM_NDP32_INDEX_MIN ||
         !cdc_ncm_u32_range_valid(ndp_index,
                      sizeof(struct usb_cdc_ncm_ndp32),
                      block_len))) {
        ctx->stats.rx_bad_nth++;
        ctx->stats.rx_bad_nth_ndp_index++;
        return -EINVAL;
    }

    for (chain = 0; ndp_index && chain < CDC_NCM_NDP_CHAIN_MAX; chain++) {
        u32 next_ndp = 0;
        int ret;

        ret = cdc_ncm_rx_ndp32(ctx, buf, block_len, ndp_index,
                       &next_ndp);
        if (ret)
            return ret;

        if (next_ndp == ndp_index) {
            ctx->stats.rx_bad_ndp++;
            ctx->stats.rx_bad_ndp_next++;
            return -EINVAL;
        }

        ndp_index = next_ndp;
    }

    if (chain >= CDC_NCM_NDP_CHAIN_MAX) {
        ctx->stats.rx_bad_ndp++;
        ctx->stats.rx_ndp_chain_too_deep++;
    }

    return 0;
}

int cdc_ncm_rx_fixup(struct cdc_ncm_ctx *ctx, u8 *buf, int len)
{
    if (ctx->is_ntb16)
        return cdc_ncm_rx_fixup16(ctx, buf, len);

    return cdc_ncm_rx_fixup32(ctx, buf, len);
}

static u32 cdc_ncm_tx_payload_align(struct cdc_ncm_ctx *ctx, u32 index)
{
    u16 divisor;
    u16 remainder;

    index = cdc_ncm_align(index, ctx->ndp_out_alignment);
    divisor = ctx->ntb_params.wNdpOutDivisor;
    remainder = ctx->ntb_params.wNdpOutPayloadRemainder;
    if (divisor) {
        u16 mod;

        remainder %= divisor;
        mod = index % divisor;
        if (mod <= remainder)
            index += remainder - mod;
        else
            index += divisor - mod + remainder;
    }

    return index;
}

int cdc_ncm_fill_tx_frames16(struct cdc_ncm_ctx *ctx, u8 *buf,
                 int max_len, struct cdc_ncm_tx_slot **slots,
                 int slot_count, int *used)
{
    struct usb_cdc_ncm_nth16 *nth;
    struct usb_cdc_ncm_ndp16 *ndp;
    struct usb_cdc_ncm_dpe16 *dpe;
    u16 frame_index[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u16 frame_len[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u16 ndp_index;
    u32 crc_len;
    u32 payload_index;
    u32 block_len = 0;
    u32 ndp_len;
    int capacity;
    int count = 0;
    int i;

    if (!ctx || !buf || !slots || !used || slot_count <= 0 ||
        max_len <= 0)
        return -EINVAL;

    *used = 0;
    crc_len = ctx->crc_mode_enabled ? CDC_NCM_CRC_LEN : 0;
    capacity = min_t(int, slot_count, CDC_NCM_TX_AGG_MAX_DATAGRAMS);
    if (ctx->ntb_params.wNtbOutMaxDatagrams)
        capacity = min_t(int, capacity,
                 ctx->ntb_params.wNtbOutMaxDatagrams);
    capacity = min_t(int, capacity, CDC_NCM_NDP16_DPE_MAX - 1);
    if (capacity <= 0)
        return -EINVAL;

    ndp_index = sizeof(*nth);
    ndp_len = sizeof(*ndp) + (capacity + 1) * sizeof(*dpe);
    payload_index = cdc_ncm_tx_payload_align(ctx, ndp_index + ndp_len);
    if (payload_index > 0xffff)
        return -EMSGSIZE;

    for (i = 0; i < capacity; i++) {
        u32 end;
        u32 wire_len;

        if (!slots[i] || !slots[i]->buf)
            return -EINVAL;

        if (i)
            payload_index = cdc_ncm_tx_payload_align(ctx,
                                 payload_index);
        if (payload_index > 0xffff)
            break;

        if (slots[i]->frame_len < CDC_NCM_ETH_HLEN ||
            slots[i]->frame_len > ctx->max_datagram_size)
            return -EINVAL;

        wire_len = slots[i]->frame_len + crc_len;
        end = payload_index + wire_len;
        if (end > (u32)max_len || end > 0xffff) {
            if (!count)
                return -EMSGSIZE;
            break;
        }

        frame_index[count] = payload_index;
        frame_len[count] = wire_len;
        payload_index = end;
        block_len = end;
        count++;
    }

    if (!count)
        return -EMSGSIZE;

    for (i = 0; i < count; i++) {
        if (slots[i]->buf == buf)
            memmove(buf + frame_index[i], slots[i]->buf,
                slots[i]->frame_len);
        else
            memcpy(buf + frame_index[i], slots[i]->buf,
                   slots[i]->frame_len);

        if (ctx->crc_mode_enabled) {
            u32 crc = cdc_ncm_frame_crc32(buf + frame_index[i],
                              slots[i]->frame_len);

            put_unaligned_le32(crc, buf + frame_index[i] +
                       slots[i]->frame_len);
            ctx->stats.tx_crc_frame++;
        }
    }

    memset(buf, 0, frame_index[0]);
    for (i = 0; i < count - 1; i++) {
        u32 gap_start = frame_index[i] + frame_len[i];
        u32 gap_end = frame_index[i + 1];

        if (gap_end > gap_start)
            memset(buf + gap_start, 0, gap_end - gap_start);
    }

    nth = (struct usb_cdc_ncm_nth16 *)buf;
    nth->dwSignature = USB_CDC_NCM_NTH16_SIGN;
    nth->wHeaderLength = sizeof(*nth);
    nth->wSequence = ctx->tx_seq++;
    nth->wBlockLength = block_len;
    nth->wNdpIndex = ndp_index;

    ndp = (struct usb_cdc_ncm_ndp16 *)(buf + ndp_index);
    ndp->dwSignature = ctx->crc_mode_enabled ?
        USB_CDC_NCM_NDP16_CRC_SIGN : USB_CDC_NCM_NDP16_NOCRC_SIGN;
    ndp->wLength = sizeof(*ndp) + (count + 1) * sizeof(*dpe);
    ndp->wNextNdpIndex = 0;

    dpe = ndp->dpe16;
    for (i = 0; i < count; i++) {
        dpe[i].wDatagramIndex = frame_index[i];
        dpe[i].wDatagramLength = frame_len[i];
    }
    dpe[count].wDatagramIndex = 0;
    dpe[count].wDatagramLength = 0;

    *used = count;
    return block_len;
}

int cdc_ncm_fill_tx_frames32(struct cdc_ncm_ctx *ctx, u8 *buf,
                 int max_len, struct cdc_ncm_tx_slot **slots,
                 int slot_count, int *used)
{
    struct usb_cdc_ncm_nth32 *nth;
    struct usb_cdc_ncm_ndp32 *ndp;
    struct usb_cdc_ncm_dpe32 *dpe;
    u32 frame_index[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u32 frame_len[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u32 ndp_index;
    u32 crc_len;
    u32 payload_index;
    u32 block_len = 0;
    u32 ndp_len;
    int capacity;
    int count = 0;
    int i;

    if (!ctx || !buf || !slots || !used || slot_count <= 0)
        return -EINVAL;

    *used = 0;
    crc_len = ctx->crc_mode_enabled ? CDC_NCM_CRC_LEN : 0;
    capacity = min_t(int, slot_count, CDC_NCM_TX_AGG_MAX_DATAGRAMS);
    if (ctx->ntb_params.wNtbOutMaxDatagrams)
        capacity = min_t(int, capacity,
                 ctx->ntb_params.wNtbOutMaxDatagrams);
    capacity = min_t(int, capacity, CDC_NCM_NDP32_DPE_MAX - 1);
    if (capacity <= 0)
        return -EINVAL;

    ndp_index = sizeof(*nth);
    ndp_len = sizeof(*ndp) + (capacity + 1) * sizeof(*dpe);
    payload_index = cdc_ncm_tx_payload_align(ctx, ndp_index + ndp_len);

    for (i = 0; i < capacity; i++) {
        u32 end;
        u32 wire_len;

        if (!slots[i] || !slots[i]->buf)
            return -EINVAL;

        if (i)
            payload_index = cdc_ncm_tx_payload_align(ctx,
                                 payload_index);

        if (slots[i]->frame_len < CDC_NCM_ETH_HLEN ||
            slots[i]->frame_len > ctx->max_datagram_size)
            return -EINVAL;

        wire_len = slots[i]->frame_len + crc_len;
        end = payload_index + wire_len;
        if (end < payload_index || end > (u32)max_len) {
            if (!count)
                return -EMSGSIZE;
            break;
        }

        frame_index[count] = payload_index;
        frame_len[count] = wire_len;
        payload_index = end;
        block_len = end;
        count++;
    }

    if (!count)
        return -EMSGSIZE;

    for (i = 0; i < count; i++) {
        if (slots[i]->buf == buf)
            memmove(buf + frame_index[i], slots[i]->buf,
                slots[i]->frame_len);
        else
            memcpy(buf + frame_index[i], slots[i]->buf,
                   slots[i]->frame_len);

        if (ctx->crc_mode_enabled) {
            u32 crc = cdc_ncm_frame_crc32(buf + frame_index[i],
                              slots[i]->frame_len);

            put_unaligned_le32(crc, buf + frame_index[i] +
                       slots[i]->frame_len);
            ctx->stats.tx_crc_frame++;
        }
    }

    memset(buf, 0, frame_index[0]);
    for (i = 0; i < count - 1; i++) {
        u32 gap_start = frame_index[i] + frame_len[i];
        u32 gap_end = frame_index[i + 1];

        if (gap_end > gap_start)
            memset(buf + gap_start, 0, gap_end - gap_start);
    }

    nth = (struct usb_cdc_ncm_nth32 *)buf;
    nth->dwSignature = USB_CDC_NCM_NTH32_SIGN;
    nth->wHeaderLength = sizeof(*nth);
    nth->wSequence = ctx->tx_seq++;
    nth->dwBlockLength = block_len;
    nth->dwNdpIndex = ndp_index;

    ndp = (struct usb_cdc_ncm_ndp32 *)(buf + ndp_index);
    ndp->dwSignature = ctx->crc_mode_enabled ?
        USB_CDC_NCM_NDP32_CRC_SIGN : USB_CDC_NCM_NDP32_NOCRC_SIGN;
    ndp->wLength = sizeof(*ndp) + (count + 1) * sizeof(*dpe);
    ndp->wReserved6 = 0;
    ndp->dwNextNdpIndex = 0;
    ndp->dwReserved12 = 0;

    dpe = ndp->dpe32;
    for (i = 0; i < count; i++) {
        dpe[i].dwDatagramIndex = frame_index[i];
        dpe[i].dwDatagramLength = frame_len[i];
    }
    dpe[count].dwDatagramIndex = 0;
    dpe[count].dwDatagramLength = 0;

    *used = count;
    return block_len;
}

int cdc_ncm_fill_tx_frames(struct cdc_ncm_ctx *ctx, u8 *buf,
               int max_len, struct cdc_ncm_tx_slot **slots,
               int slot_count, int *used)
{
    if (ctx->is_ntb16)
        return cdc_ncm_fill_tx_frames16(ctx, buf, max_len, slots,
                        slot_count, used);

    return cdc_ncm_fill_tx_frames32(ctx, buf, max_len, slots,
                    slot_count, used);
}

int cdc_ncm_fill_tx_pbufs16(struct cdc_ncm_ctx *ctx, u8 *buf,
                int max_len, struct cdc_ncm_tx_frame **frames,
                int frame_count, int *used)
{
    struct usb_cdc_ncm_nth16 *nth;
    struct usb_cdc_ncm_ndp16 *ndp;
    struct usb_cdc_ncm_dpe16 *dpe;
    u16 frame_index[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u16 frame_len[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u16 ndp_index;
    u32 crc_len;
    u32 payload_index;
    u32 block_len = 0;
    u32 ndp_len;
    int capacity;
    int count = 0;
    int i;

    if (!ctx || !buf || !frames || !used || frame_count <= 0)
        return -EINVAL;

    *used = 0;
    crc_len = ctx->crc_mode_enabled ? CDC_NCM_CRC_LEN : 0;
    capacity = min_t(int, frame_count, CDC_NCM_TX_AGG_MAX_DATAGRAMS);
    capacity = min_t(int, capacity, ctx->tx_max_datagrams);
    if (ctx->ntb_params.wNtbOutMaxDatagrams)
        capacity = min_t(int, capacity,
                 ctx->ntb_params.wNtbOutMaxDatagrams);
    capacity = min_t(int, capacity, CDC_NCM_NDP16_DPE_MAX - 1);
    if (capacity <= 0)
        return -EINVAL;

    ndp_index = sizeof(*nth);
    ndp_len = sizeof(*ndp) + (capacity + 1) * sizeof(*dpe);
    payload_index = cdc_ncm_tx_payload_align(ctx, ndp_index + ndp_len);
    if (payload_index > 0xffff)
        return -EMSGSIZE;

    for (i = 0; i < capacity; i++) {
        u32 end;
        u32 wire_len;

        if (!frames[i] || !frames[i]->p)
            return -EINVAL;

        if (i)
            payload_index = cdc_ncm_tx_payload_align(ctx,
                                 payload_index);
        if (payload_index > 0xffff)
            break;

        if (frames[i]->len < CDC_NCM_ETH_HLEN ||
            frames[i]->len > ctx->max_datagram_size)
            return -EINVAL;

        wire_len = frames[i]->len + crc_len;
        end = payload_index + wire_len;
        if (end > (u32)max_len || end > 0xffff) {
            if (!count)
                return -EMSGSIZE;
            break;
        }

        frame_index[count] = payload_index;
        frame_len[count] = wire_len;
        payload_index = end;
        block_len = end;
        count++;
    }

    if (!count)
        return -EMSGSIZE;

    for (i = 0; i < count; i++) {
        if (pbuf_copy_partial(frames[i]->p, buf + frame_index[i],
                      frames[i]->len, 0) != frames[i]->len)
            return -EIO;

        if (ctx->crc_mode_enabled) {
            u32 crc = cdc_ncm_frame_crc32(buf + frame_index[i],
                              frames[i]->len);

            put_unaligned_le32(crc, buf + frame_index[i] +
                       frames[i]->len);
            ctx->stats.tx_crc_frame++;
        }
    }

    memset(buf, 0, frame_index[0]);
    for (i = 0; i < count - 1; i++) {
        u32 gap_start = frame_index[i] + frame_len[i];
        u32 gap_end = frame_index[i + 1];

        if (gap_end > gap_start)
            memset(buf + gap_start, 0, gap_end - gap_start);
    }

    nth = (struct usb_cdc_ncm_nth16 *)buf;
    nth->dwSignature = USB_CDC_NCM_NTH16_SIGN;
    nth->wHeaderLength = sizeof(*nth);
    nth->wSequence = ctx->tx_seq++;
    nth->wBlockLength = block_len;
    nth->wNdpIndex = ndp_index;

    ndp = (struct usb_cdc_ncm_ndp16 *)(buf + ndp_index);
    ndp->dwSignature = ctx->crc_mode_enabled ?
        USB_CDC_NCM_NDP16_CRC_SIGN : USB_CDC_NCM_NDP16_NOCRC_SIGN;
    ndp->wLength = sizeof(*ndp) + (count + 1) * sizeof(*dpe);
    ndp->wNextNdpIndex = 0;

    dpe = ndp->dpe16;
    for (i = 0; i < count; i++) {
        dpe[i].wDatagramIndex = frame_index[i];
        dpe[i].wDatagramLength = frame_len[i];
    }
    dpe[count].wDatagramIndex = 0;
    dpe[count].wDatagramLength = 0;

    *used = count;
    return block_len;
}

int cdc_ncm_fill_tx_pbufs32(struct cdc_ncm_ctx *ctx, u8 *buf,
                int max_len, struct cdc_ncm_tx_frame **frames,
                int frame_count, int *used)
{
    struct usb_cdc_ncm_nth32 *nth;
    struct usb_cdc_ncm_ndp32 *ndp;
    struct usb_cdc_ncm_dpe32 *dpe;
    u32 frame_index[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u32 frame_len[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    u32 ndp_index;
    u32 crc_len;
    u32 payload_index;
    u32 block_len = 0;
    u32 ndp_len;
    int capacity;
    int count = 0;
    int i;

    if (!ctx || !buf || !frames || !used || frame_count <= 0)
        return -EINVAL;

    *used = 0;
    crc_len = ctx->crc_mode_enabled ? CDC_NCM_CRC_LEN : 0;
    capacity = min_t(int, frame_count, CDC_NCM_TX_AGG_MAX_DATAGRAMS);
    capacity = min_t(int, capacity, ctx->tx_max_datagrams);
    if (ctx->ntb_params.wNtbOutMaxDatagrams)
        capacity = min_t(int, capacity,
                 ctx->ntb_params.wNtbOutMaxDatagrams);
    capacity = min_t(int, capacity, CDC_NCM_NDP32_DPE_MAX - 1);
    if (capacity <= 0)
        return -EINVAL;

    ndp_index = sizeof(*nth);
    ndp_len = sizeof(*ndp) + (capacity + 1) * sizeof(*dpe);
    payload_index = cdc_ncm_tx_payload_align(ctx, ndp_index + ndp_len);

    for (i = 0; i < capacity; i++) {
        u32 end;
        u32 wire_len;

        if (!frames[i] || !frames[i]->p)
            return -EINVAL;

        if (i)
            payload_index = cdc_ncm_tx_payload_align(ctx,
                                 payload_index);

        if (frames[i]->len < CDC_NCM_ETH_HLEN ||
            frames[i]->len > ctx->max_datagram_size)
            return -EINVAL;

        wire_len = frames[i]->len + crc_len;
        end = payload_index + wire_len;
        if (end < payload_index || end > (u32)max_len) {
            if (!count)
                return -EMSGSIZE;
            break;
        }

        frame_index[count] = payload_index;
        frame_len[count] = wire_len;
        payload_index = end;
        block_len = end;
        count++;
    }

    if (!count)
        return -EMSGSIZE;

    for (i = 0; i < count; i++) {
        if (pbuf_copy_partial(frames[i]->p, buf + frame_index[i],
                      frames[i]->len, 0) != frames[i]->len)
            return -EIO;

        if (ctx->crc_mode_enabled) {
            u32 crc = cdc_ncm_frame_crc32(buf + frame_index[i],
                              frames[i]->len);

            put_unaligned_le32(crc, buf + frame_index[i] +
                       frames[i]->len);
            ctx->stats.tx_crc_frame++;
        }
    }

    memset(buf, 0, frame_index[0]);
    for (i = 0; i < count - 1; i++) {
        u32 gap_start = frame_index[i] + frame_len[i];
        u32 gap_end = frame_index[i + 1];

        if (gap_end > gap_start)
            memset(buf + gap_start, 0, gap_end - gap_start);
    }

    nth = (struct usb_cdc_ncm_nth32 *)buf;
    nth->dwSignature = USB_CDC_NCM_NTH32_SIGN;
    nth->wHeaderLength = sizeof(*nth);
    nth->wSequence = ctx->tx_seq++;
    nth->dwBlockLength = block_len;
    nth->dwNdpIndex = ndp_index;

    ndp = (struct usb_cdc_ncm_ndp32 *)(buf + ndp_index);
    ndp->dwSignature = ctx->crc_mode_enabled ?
        USB_CDC_NCM_NDP32_CRC_SIGN : USB_CDC_NCM_NDP32_NOCRC_SIGN;
    ndp->wLength = sizeof(*ndp) + (count + 1) * sizeof(*dpe);
    ndp->wReserved6 = 0;
    ndp->dwNextNdpIndex = 0;
    ndp->dwReserved12 = 0;

    dpe = ndp->dpe32;
    for (i = 0; i < count; i++) {
        dpe[i].dwDatagramIndex = frame_index[i];
        dpe[i].dwDatagramLength = frame_len[i];
    }
    dpe[count].dwDatagramIndex = 0;
    dpe[count].dwDatagramLength = 0;

    *used = count;
    return block_len;
}

int cdc_ncm_fill_tx_pbufs(struct cdc_ncm_ctx *ctx, u8 *buf,
              int max_len, struct cdc_ncm_tx_frame **frames,
              int frame_count, int *used)
{
    if (ctx->is_ntb16)
        return cdc_ncm_fill_tx_pbufs16(ctx, buf, max_len, frames,
                           frame_count, used);

    return cdc_ncm_fill_tx_pbufs32(ctx, buf, max_len, frames,
                       frame_count, used);
}

int cdc_ncm_fill_tx_frame16(struct cdc_ncm_ctx *ctx, u8 *buf,
                int max_len, struct pbuf *p)
{
    struct cdc_ncm_tx_slot slot;
    struct cdc_ncm_tx_slot *slots[1];
    int frame_len;
    int used;

    if (!ctx || !buf || !p)
        return -EINVAL;

    frame_len = p->tot_len;
    if (frame_len < CDC_NCM_ETH_HLEN || frame_len > ctx->max_datagram_size)
        return -EINVAL;

    if (pbuf_copy_partial(p, buf, frame_len, 0) != frame_len)
        return -EIO;

    memset(&slot, 0, sizeof(slot));
    slot.buf = buf;
    slot.frame_len = frame_len;
    slots[0] = &slot;
    return cdc_ncm_fill_tx_frames16(ctx, buf, max_len, slots, 1, &used);
}
