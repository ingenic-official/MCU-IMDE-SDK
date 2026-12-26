#include "cdc-ncm.h"

struct cdc_ncm_quirk_entry {
    u16 vid;
    u16 pid;
    u32 quirks;
    const char *name;
};

//test
/*    { 0x0525, 0xa4a1,
      CDC_NCM_QUIRK_ENABLE_CRC_MODE | CDC_NCM_QUIRK_PREFER_NTB32,
      "test_crc_ntb32" },
*/

static const struct cdc_ncm_quirk_entry cdc_ncm_quirk_table[] = {
    /* Add product-specific compatibility entries here as real devices need them. */
    { 0, 0, 0, NULL },
};

static struct usb_device_id cdc_ncm_ids[] = {
    { USB_INTERFACE_INFO(USB_CLASS_COMM, USB_CDC_SUBCLASS_NCM,
        USB_CDC_NCM_PROTO_NTB) },
    { USB_INTERFACE_INFO(USB_CLASS_COMM, USB_CDC_SUBCLASS_NCM,
        USB_CDC_NCM_PROTO_CODE_NO_ENCAP_COMMANDS) },
    { USB_INTERFACE_INFO(USB_CLASS_COMM, USB_CDC_SUBCLASS_NCM,
        USB_CDC_NCM_PROTO_CODE_EXTERN_PROTO) },
    { }
};

const char *cdc_ncm_stage_name(enum cdc_ncm_stage stage)
{
    switch (stage) {
    case CDC_NCM_STAGE_NONE:
        return "none";
    case CDC_NCM_STAGE_PARSE_DESCS:
        return "parse_descs";
    case CDC_NCM_STAGE_FIND_DATA:
        return "find_data";
    case CDC_NCM_STAGE_SELECT_ALT:
        return "select_alt";
    case CDC_NCM_STAGE_GET_NTB_PARAMS:
        return "get_ntb_params";
    case CDC_NCM_STAGE_SET_NTB_FORMAT:
        return "set_ntb_format";
    case CDC_NCM_STAGE_CLAMP_SIZES:
        return "clamp_sizes";
    case CDC_NCM_STAGE_SET_NTB_INPUT_SIZE:
        return "set_ntb_input_size";
    case CDC_NCM_STAGE_SET_CRC_MODE:
        return "set_crc_mode";
    case CDC_NCM_STAGE_GET_MAX_DATAGRAM:
        return "get_max_datagram";
    case CDC_NCM_STAGE_SET_PACKET_FILTER:
        return "set_packet_filter";
    case CDC_NCM_STAGE_PREPARE_MAC:
        return "prepare_mac";
    case CDC_NCM_STAGE_ALLOC_IO:
        return "alloc_io";
    case CDC_NCM_STAGE_REGISTER_NETIF:
        return "register_netif";
    case CDC_NCM_STAGE_CLAIM_DATA:
        return "claim_data";
    case CDC_NCM_STAGE_START_RX:
        return "start_rx";
    case CDC_NCM_STAGE_START_TX:
        return "start_tx";
    default:
        return "unknown";
    }
}

const char *cdc_ncm_ntb_format_name(enum cdc_ncm_ntb_format format)
{
    switch (format) {
    case CDC_NCM_NTB_FORMAT_16:
        return "NTB16";
    case CDC_NCM_NTB_FORMAT_32:
        return "NTB32";
    default:
        return "unknown";
    }
}

const char *cdc_ncm_io_state_name(enum cdc_ncm_io_state state)
{
    switch (state) {
    case CDC_NCM_IO_STOPPED:
        return "stopped";
    case CDC_NCM_IO_STARTING:
        return "starting";
    case CDC_NCM_IO_RUNNING:
        return "running";
    case CDC_NCM_IO_STOPPING:
        return "stopping";
    default:
        return "unknown";
    }
}

const char *cdc_ncm_quirk_name(u32 quirk)
{
    switch (quirk) {
    case CDC_NCM_QUIRK_NO_UNION_FALLBACK:
        return "no_union_fallback";
    case CDC_NCM_QUIRK_NO_NTB_INPUT_SIZE_8:
        return "no_ntb_input_size_8";
    case CDC_NCM_QUIRK_IGNORE_FILTER_ERR:
        return "ignore_filter_err";
    case CDC_NCM_QUIRK_LIMIT_NTB_SIZE:
        return "limit_ntb_size";
    case CDC_NCM_QUIRK_ALT_DELAY:
        return "alt_delay";
    case CDC_NCM_QUIRK_TX_SINGLE_ONLY:
        return "tx_single_only";
    case CDC_NCM_QUIRK_PREFER_NTB32:
        return "prefer_ntb32";
    case CDC_NCM_QUIRK_NO_NTB32:
        return "no_ntb32";
    case CDC_NCM_QUIRK_ENABLE_CRC_MODE:
        return "enable_crc_mode";
    default:
        return "unknown";
    }
}

static void cdc_ncm_set_stage(struct cdc_ncm_ctx *ctx,
                  enum cdc_ncm_stage stage)
{
    ctx->bind_stage = stage;
}

static void cdc_ncm_mark_failed(struct cdc_ncm_ctx *ctx)
{
    ctx->failed_stage = ctx->bind_stage;
}

static void cdc_ncm_apply_quirks(struct cdc_ncm_ctx *ctx)
{
    u16 vid = ctx->udev->descriptor.idVendor;
    u16 pid = ctx->udev->descriptor.idProduct;
    int i;

    for (i = 0; cdc_ncm_quirk_table[i].vid ||
            cdc_ncm_quirk_table[i].pid; i++) {
        if (cdc_ncm_quirk_table[i].vid == vid &&
            cdc_ncm_quirk_table[i].pid == pid) {
            ctx->quirks = cdc_ncm_quirk_table[i].quirks;
            ctx->quirk_name = cdc_ncm_quirk_table[i].name;
            return;
        }
    }

    ctx->quirks = 0;
    ctx->quirk_name = "none";
}

static int cdc_ncm_ctrl_msg(struct cdc_ncm_ctx *ctx, u8 request,
                u8 requesttype, u16 value, u16 index,
                void *data, u16 size)
{
    unsigned int pipe;
    int ret;

    if (requesttype & USB_DIR_IN)
        pipe = usb_rcvctrlpipe(ctx->udev, 0);
    else
        pipe = usb_sndctrlpipe(ctx->udev, 0);

    ctx->last_ctrl_request = request;
    ctx->last_ctrl_requesttype = requesttype;
    ctx->last_ctrl_value = value;
    ctx->last_ctrl_index = index;
    ctx->last_ctrl_size = size;

    ret = usb_control_msg(ctx->udev, pipe, request, requesttype,
                  value, index, data, size,
                  (requesttype & USB_DIR_IN) ?
                  USB_CTRL_GET_TIMEOUT : USB_CTRL_SET_TIMEOUT);
    ctx->last_ctrl_ret = ret;
    return ret < 0 ? ret : 0;
}

static void cdc_ncm_make_local_mac(u8 *mac, u8 last)
{
    mac[0] = 0x02;
    mac[1] = 0x43;
    mac[2] = 0x44;
    mac[3] = 0x43;
    mac[4] = 0x4e;
    mac[5] = last;
}

static int cdc_ncm_parse_mac_string(struct cdc_ncm_ctx *ctx, int index, u8 *mac)
{
    char mac_str[32];
    int ret;
    int i;

    if (!index || !mac)
        return -EINVAL;

    ret = usb_string(ctx->udev, index, mac_str, sizeof(mac_str));
    if (ret <= 0)
        return -EINVAL;

    if (strlen(mac_str) < 12)
        return -EINVAL;

    for (i = 0; i < 6; i++) {
        char tmp[3];
        char *end;

        tmp[0] = mac_str[i * 2];
        tmp[1] = mac_str[i * 2 + 1];
        tmp[2] = '\0';
        mac[i] = strtoul(tmp, &end, 16);
        if (*end)
            return -EINVAL;
    }

    if (cdc_ncm_is_zero_mac(mac) || (mac[0] & 0x01))
        return -EINVAL;

    return 0;
}

static void cdc_ncm_prepare_macs(struct cdc_ncm_ctx *ctx)
{
    u8 mac[6];

    /*
     * CDC ECM/NCM gadgets, including our gadget side, export the host-side
     * Ethernet address through iMACAddress. Use it directly for the local
     * Host netif. Deriving another address here can collide with the
     * device-side MAC and make IPv6 DAD mark link-local as duplicated.
     */
    if (ctx->has_ether_desc &&
        !cdc_ncm_parse_mac_string(ctx, ctx->ether_desc.iMACAddress, mac)) {
        memcpy(ctx->host_mac, mac, sizeof(ctx->host_mac));
    } else {
        cdc_ncm_make_local_mac(ctx->host_mac, 0x02);
    }

    memcpy(ctx->dev_mac, ctx->host_mac, sizeof(ctx->dev_mac));
    ctx->dev_mac[0] |= 0x02;
    ctx->dev_mac[5] ^= 0x01;
}

static int cdc_ncm_parse_descs(struct cdc_ncm_ctx *ctx,
                   struct usb_interface *intf,
                   u8 *data_ifnum)
{
    unsigned char *buf = intf->cur_altsetting->extra;
    int len = intf->cur_altsetting->extralen;
    bool has_union = false;

    while (len >= 3) {
        u8 dlen = buf[0];
        u8 dtype = buf[1];
        u8 subtype = buf[2];

        if (dlen < 3 || dlen > len)
            break;

        if (dtype == USB_DT_CS_INTERFACE) {
            switch (subtype) {
            case USB_CDC_UNION_TYPE:
                if (dlen >= sizeof(struct usb_cdc_union_desc)) {
                    struct usb_cdc_union_desc *u = (void *)buf;

                    ctx->control_ifnum = u->bMasterInterface0;
                    *data_ifnum = u->bSlaveInterface0;
                    has_union = true;
                }
                break;
            case USB_CDC_ETHERNET_TYPE:
                if (dlen >= sizeof(ctx->ether_desc)) {
                    memcpy(&ctx->ether_desc, buf,
                           sizeof(ctx->ether_desc));
                    ctx->has_ether_desc = true;
                }
                break;
            case USB_CDC_NCM_TYPE:
                if (dlen >= sizeof(ctx->ncm_desc)) {
                    memcpy(&ctx->ncm_desc, buf,
                           sizeof(ctx->ncm_desc));
                    ctx->has_ncm_desc = true;
                }
                break;
            default:
                break;
            }
        }

        buf += dlen;
        len -= dlen;
    }

    if (!has_union) {
        if (ctx->quirks & CDC_NCM_QUIRK_NO_UNION_FALLBACK) {
            ctx->stats.desc_no_union_fallback++;
            return 0;
        }
        ctx->stats.desc_no_union_fail++;
        return -ENODEV;
    }

    return 0;
}

static struct usb_interface *cdc_ncm_find_data_fallback(struct cdc_ncm_ctx *ctx)
{
    struct usb_device *udev = ctx->udev;
    struct usb_host_config *config = udev->actconfig;
    struct usb_interface *fallback = NULL;
    int i;

    if (!config)
        return NULL;

    for (i = 0; i < config->desc.bNumInterfaces; i++) {
        struct usb_interface *intf = config->interface[i];
        struct usb_host_interface *alt;

        if (!intf || !intf->cur_altsetting)
            continue;

        alt = intf->cur_altsetting;
        if (alt->desc.bInterfaceClass != USB_CLASS_CDC_DATA)
            continue;

        if (alt->desc.bInterfaceNumber == ctx->control_ifnum + 1)
            return intf;

        if (!fallback)
            fallback = intf;
    }

    return fallback;
}

static int cdc_ncm_alt_has_bulk(struct usb_host_interface *alt,
                u8 *in_ep, u8 *out_ep)
{
    int i;
    bool has_in = false;
    bool has_out = false;

    for (i = 0; i < alt->desc.bNumEndpoints; i++) {
        struct usb_endpoint_descriptor *ep = &alt->endpoint[i].desc;

        if (usb_endpoint_is_bulk_in(ep)) {
            *in_ep = ep->bEndpointAddress;
            has_in = true;
        } else if (usb_endpoint_is_bulk_out(ep)) {
            *out_ep = ep->bEndpointAddress;
            has_out = true;
        }
    }

    return has_in && has_out;
}

static int cdc_ncm_select_data_alt(struct cdc_ncm_ctx *ctx)
{
    struct usb_interface *intf = ctx->data;
    int i;

    for (i = 0; i < intf->num_altsetting; i++) {
        struct usb_host_interface *alt = &intf->altsetting[i];
        u8 in_ep = 0;
        u8 out_ep = 0;

        if (!cdc_ncm_alt_has_bulk(alt, &in_ep, &out_ep))
            continue;

        if (intf->cur_altsetting != alt) {
            int ret = usb_set_interface(ctx->udev, ctx->data_ifnum,
                    alt->desc.bAlternateSetting);
            if (ret)
                return ret;

            intf->cur_altsetting = alt;
        }

        ctx->data_altsetting = alt->desc.bAlternateSetting;
        ctx->bulk_in_ep = in_ep;
        ctx->bulk_out_ep = out_ep;
        ctx->bulk_in_pipe = usb_rcvbulkpipe(ctx->udev, in_ep);
        ctx->bulk_out_pipe = usb_sndbulkpipe(ctx->udev, out_ep);
        return 0;
    }

    return -ENODEV;
}

/*USB Host Interrupt IN*/
static int cdc_ncm_find_status_ep(struct cdc_ncm_ctx *ctx)
{
    struct usb_host_interface *alt;
    int i;

    if (!ctx || !ctx->control || !ctx->udev)
        return -EINVAL;

    alt = ctx->control->cur_altsetting;
    if (!alt)
        return -ENODEV;

    ctx->status_ep = NULL;
    ctx->intr_in_ep = 0;
    ctx->intr_in_pipe = 0;

    for (i = 0; i < alt->desc.bNumEndpoints; i++) {
        struct usb_host_endpoint *host_ep = &alt->endpoint[i];
        struct usb_endpoint_descriptor *ep = &host_ep->desc;
        u16 max_packet;

        if (!usb_endpoint_is_int_in(ep))
            continue;

        max_packet = usb_endpoint_maxp(ep);
        if (max_packet < sizeof(struct usb_cdc_notification) + sizeof(struct usb_cdc_speed_change))
            continue;

        if (!ep->bInterval)
            continue;

        ctx->status_ep = host_ep;
        ctx->intr_in_ep = ep->bEndpointAddress;
        ctx->intr_in_pipe = usb_rcvintpipe(ctx->udev, ep->bEndpointAddress);

        printf("cdc_ncm: status ep=0x%02x maxp=%u interval=%u\n", ctx->intr_in_ep, max_packet, ep->bInterval);
        return 0;
    }

    return -ENODEV;
}

static int cdc_ncm_get_ntb_parameters(struct cdc_ncm_ctx *ctx)
{
    int ret;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_GET_NTB_PARAMS);
    memset(&ctx->ntb_params, 0, sizeof(ctx->ntb_params));
    ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_GET_NTB_PARAMETERS,
                   USB_DIR_IN | CDC_NCM_USB_RT, 0,
                   ctx->control_ifnum, &ctx->ntb_params,
                   sizeof(ctx->ntb_params));
    if (ret) {
        ctx->stats.ctrl_get_ntb_params_fail++;
        return ret;
    }

    ctx->stats.ctrl_get_ntb_params_ok++;
    return 0;
}

static enum cdc_ncm_ntb_format
cdc_ncm_choose_ntb_format(struct cdc_ncm_ctx *ctx)
{
    u16 supported = ctx->ntb_params.bmNtbFormatsSupported;
    bool has16 = supported & USB_CDC_NCM_NTB16_SUPPORTED;
    bool has32 = supported & USB_CDC_NCM_NTB32_SUPPORTED;

    if ((ctx->quirks & CDC_NCM_QUIRK_NO_NTB32) && has16)
        return CDC_NCM_NTB_FORMAT_16;

    if (!has16 && has32)
        return CDC_NCM_NTB_FORMAT_32;

    if (has32 && (ctx->quirks & CDC_NCM_QUIRK_PREFER_NTB32))
        return CDC_NCM_NTB_FORMAT_32;

    return CDC_NCM_NTB_FORMAT_16;
}

static int cdc_ncm_set_ntb_format(struct cdc_ncm_ctx *ctx)
{
    enum cdc_ncm_ntb_format format;
    int ret;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_SET_NTB_FORMAT);
    format = cdc_ncm_choose_ntb_format(ctx);
    ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_SET_NTB_FORMAT,
                   USB_DIR_OUT | CDC_NCM_USB_RT,
                   format, ctx->control_ifnum, NULL, 0);
    if (ret && format == CDC_NCM_NTB_FORMAT_32 &&
        (ctx->ntb_params.bmNtbFormatsSupported &
         USB_CDC_NCM_NTB16_SUPPORTED)) {
        ctx->stats.ctrl_set_ntb_format_fallback_16++;
        format = CDC_NCM_NTB_FORMAT_16;
        ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_SET_NTB_FORMAT,
                       USB_DIR_OUT | CDC_NCM_USB_RT,
                       format, ctx->control_ifnum, NULL, 0);
    }
    if (ret) {
        ctx->stats.ctrl_set_ntb_format_fail++;
        return ret;
    }

    ctx->ntb_format = format;
    ctx->is_ntb16 = format == CDC_NCM_NTB_FORMAT_16;
    if (ctx->is_ntb16)
        ctx->stats.ctrl_set_ntb_format_16++;
    else
        ctx->stats.ctrl_set_ntb_format_32++;
    ctx->stats.ctrl_set_ntb_format_ok++;
    return 0;
}

static int cdc_ncm_set_ntb_input_size(struct cdc_ncm_ctx *ctx)
{
    struct usb_cdc_ncm_ndp_input_size input_size;
    u32 input_size32;
    bool use_input_size_struct;
    u16 used_size;
    int ret;

    memset(&input_size, 0, sizeof(input_size));
    input_size.dwNtbInMaxSize = ctx->rx_max;
    input_size.wNtbInMaxDatagrams = 0;
    input_size32 = ctx->rx_max;
    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_SET_NTB_INPUT_SIZE);
    use_input_size_struct = ctx->has_ncm_desc &&
        (ctx->ncm_desc.bmNetworkCapabilities &
         USB_CDC_NCM_NCAP_NTB_INPUT_SIZE) &&
        !(ctx->quirks & CDC_NCM_QUIRK_NO_NTB_INPUT_SIZE_8);

    ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_SET_NTB_INPUT_SIZE,
                   USB_DIR_OUT | CDC_NCM_USB_RT, 0,
                   ctx->control_ifnum,
                   use_input_size_struct ?
                   (void *)&input_size : (void *)&input_size32,
                   use_input_size_struct ?
                   sizeof(input_size) : sizeof(input_size32));
    used_size = use_input_size_struct ? sizeof(input_size) :
                         sizeof(input_size32);
    if (ret && use_input_size_struct) {
        ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_SET_NTB_INPUT_SIZE,
                       USB_DIR_OUT | CDC_NCM_USB_RT, 0,
                       ctx->control_ifnum, &input_size32,
                       sizeof(input_size32));
        used_size = sizeof(input_size32);
    }
    if (ret) {
        ctx->stats.ctrl_set_ntb_input_size_fail++;
        return ret;
    }

    ctx->ntb_input_size_len = used_size;
    ctx->stats.ctrl_set_ntb_input_size_ok++;
    return 0;
}

static int cdc_ncm_set_crc_mode(struct cdc_ncm_ctx *ctx, bool enabled)
{
    u16 mode = enabled ? USB_CDC_NCM_CRC_APPENDED :
                 USB_CDC_NCM_CRC_NOT_APPENDED;
    int ret;

    if (!ctx->has_ncm_desc ||
        !(ctx->ncm_desc.bmNetworkCapabilities &
          USB_CDC_NCM_NCAP_CRC_MODE))
        return 0;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_SET_CRC_MODE);
    ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_SET_CRC_MODE,
                   USB_DIR_OUT | CDC_NCM_USB_RT, mode,
                   ctx->control_ifnum, NULL, 0);
    if (ret) {
        ctx->stats.ctrl_set_crc_mode_fail++;
        return ret;
    }

    ctx->crc_mode_set = true;
    ctx->crc_mode_enabled = enabled;
    if (enabled)
        ctx->stats.ctrl_set_crc_mode_on++;
    else
        ctx->stats.ctrl_set_crc_mode_off++;
    ctx->stats.ctrl_set_crc_mode_ok++;
    return 0;
}

static int cdc_ncm_get_max_datagram_size(struct cdc_ncm_ctx *ctx)
{
    u16 max_datagram = 0;
    int ret;

    if (!ctx->has_ncm_desc ||
        !(ctx->ncm_desc.bmNetworkCapabilities &
          USB_CDC_NCM_NCAP_MAX_DATAGRAM_SIZE))
        return 0;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_GET_MAX_DATAGRAM);
    ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_GET_MAX_DATAGRAM_SIZE,
                   USB_DIR_IN | CDC_NCM_USB_RT, 0,
                   ctx->control_ifnum, &max_datagram,
                   sizeof(max_datagram));
    if (ret) {
        ctx->stats.ctrl_get_max_datagram_fail++;
        return 0;
    }

    if (max_datagram >= CDC_NCM_ETH_HLEN &&
        max_datagram < ctx->max_datagram_size)
        ctx->max_datagram_size = max_datagram;

    ctx->stats.ctrl_get_max_datagram_ok++;
    return 0;
}

static int cdc_ncm_set_packet_filter(struct cdc_ncm_ctx *ctx)
{
    u16 filter = USB_CDC_PACKET_TYPE_DIRECTED |
             USB_CDC_PACKET_TYPE_BROADCAST |
             USB_CDC_PACKET_TYPE_MULTICAST;
    int ret;

    if (ctx->has_ncm_desc &&
        !(ctx->ncm_desc.bmNetworkCapabilities &
          USB_CDC_NCM_NCAP_ETH_FILTER))
        return 0;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_SET_PACKET_FILTER);
    ret = cdc_ncm_ctrl_msg(ctx, USB_CDC_SET_ETHERNET_PACKET_FILTER,
                   USB_DIR_OUT | CDC_NCM_USB_RT, filter,
                   ctx->control_ifnum, NULL, 0);
    if (ret) {
        ctx->stats.ctrl_set_packet_filter_fail++;
        if (ctx->quirks & CDC_NCM_QUIRK_IGNORE_FILTER_ERR) {
            ctx->stats.ctrl_set_packet_filter_ignored++;
            return 0;
        }
        return ret;
    }

    ctx->stats.ctrl_set_packet_filter_ok++;
    return 0;
}

static void cdc_ncm_clamp_sizes(struct cdc_ncm_ctx *ctx)
{
    u32 in_max = ctx->ntb_params.dwNtbInMaxSize;
    u32 out_max = ctx->ntb_params.dwNtbOutMaxSize;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_CLAMP_SIZES);
    if (!in_max)
        in_max = CDC_NCM_RX_MAX_DEFAULT;
    if (!out_max)
        out_max = CDC_NCM_TX_MAX_DEFAULT;

    ctx->rx_max = min_t(u32, in_max, CDC_NCM_RX_MAX_LIMIT);
    ctx->tx_max = min_t(u32, out_max, CDC_NCM_TX_MAX_LIMIT);

    if (ctx->quirks & CDC_NCM_QUIRK_LIMIT_NTB_SIZE) {
        ctx->rx_max = min_t(u32, ctx->rx_max, CDC_NCM_RX_MAX_DEFAULT);
        ctx->tx_max = min_t(u32, ctx->tx_max, CDC_NCM_TX_MAX_DEFAULT);
    }

    if (ctx->rx_max < USB_CDC_NCM_NTB_MIN_IN_SIZE)
        ctx->rx_max = USB_CDC_NCM_NTB_MIN_IN_SIZE;

    if (ctx->tx_max < USB_CDC_NCM_NTB_MIN_OUT_SIZE)
        ctx->tx_max = USB_CDC_NCM_NTB_MIN_OUT_SIZE;

    ctx->max_datagram_size = CDC_NCM_ETH_MAX_SIZE;
    if (ctx->has_ether_desc &&
        ctx->ether_desc.wMaxSegmentSize >= CDC_NCM_ETH_HLEN)
        ctx->max_datagram_size = ctx->ether_desc.wMaxSegmentSize;

    if (ctx->max_datagram_size > CDC_NCM_ETH_MAX_SIZE)
        ctx->max_datagram_size = CDC_NCM_ETH_MAX_SIZE;

    ctx->ndp_in_alignment = ctx->ntb_params.wNdpInAlignment;
    ctx->ndp_out_alignment = ctx->ntb_params.wNdpOutAlignment;
    if (ctx->ndp_in_alignment < USB_CDC_NCM_NDP_ALIGN_MIN_SIZE)
        ctx->ndp_in_alignment = USB_CDC_NCM_NDP_ALIGN_MIN_SIZE;
    if (ctx->ndp_out_alignment < USB_CDC_NCM_NDP_ALIGN_MIN_SIZE)
        ctx->ndp_out_alignment = USB_CDC_NCM_NDP_ALIGN_MIN_SIZE;
}

static u16 cdc_ncm_calc_urb_qlen(u32 urb_size, u16 min_qlen, u16 max_qlen)
{
    u32 qlen;

    if (!urb_size)
        return min_qlen;

    qlen = CDC_NCM_QUEUE_MEMORY / urb_size;
    if (qlen < min_qlen)
        qlen = min_qlen;
    if (qlen > max_qlen)
        qlen = max_qlen;

    return qlen;
}

static u16 cdc_ncm_calc_tx_datagrams_cap(struct cdc_ncm_ctx *ctx)
{
    u16 cap = CDC_NCM_TX_AGG_MAX_DATAGRAMS;

    if (ctx->quirks & CDC_NCM_QUIRK_TX_SINGLE_ONLY)
        return 1;

    if (ctx->ntb_params.wNtbOutMaxDatagrams)
        cap = min_t(u16, cap, ctx->ntb_params.wNtbOutMaxDatagrams);

    cap = min_t(u16, cap, (u16)(cdc_ncm_dpe_max(ctx) - 1));
    if (cap < 1)
        cap = 1;

    return cap;
}

u16 cdc_ncm_tx_agg_clamp(struct cdc_ncm_ctx *ctx, u16 datagrams)
{
    u16 cap;

    if (!ctx)
        return 1;

    cap = ctx->tx_datagrams_cap;
    if (cap < 1)
        cap = 1;

    if (datagrams < 1)
        datagrams = 1;
    if (datagrams > cap)
        datagrams = cap;

    return datagrams;
}

static void cdc_ncm_init_io_limits(struct cdc_ncm_ctx *ctx)
{
    u32 frame_limit;

    ctx->tx_datagrams_cap = cdc_ncm_calc_tx_datagrams_cap(ctx);
    ctx->tx_agg_target_datagrams = CDC_NCM_TX_AGG_DEFAULT_DATAGRAMS;
    ctx->tx_max_datagrams =
        cdc_ncm_tx_agg_clamp(ctx, ctx->tx_agg_target_datagrams);
    ctx->tx_agg_auto_fallback = false;
    ctx->tx_agg_fallback_active = false;
    ctx->tx_agg_error_score = 0;

    ctx->rx_urb_num = cdc_ncm_calc_urb_qlen(ctx->rx_max,
                        CDC_NCM_RX_URB_NUM_MIN,
                        CDC_NCM_RX_URB_NUM_MAX);
    ctx->tx_urb_num = cdc_ncm_calc_urb_qlen(ctx->tx_max,
                        CDC_NCM_TX_URB_NUM_MIN,
                        CDC_NCM_TX_URB_NUM_MAX);

    frame_limit = CDC_NCM_TX_FRAME_QUEUE_DEFAULT;
    if (frame_limit < ctx->tx_urb_num * ctx->tx_datagrams_cap)
        frame_limit = ctx->tx_urb_num * ctx->tx_datagrams_cap;
    if (frame_limit > CDC_NCM_TX_FRAME_QUEUE_MAX)
        frame_limit = CDC_NCM_TX_FRAME_QUEUE_MAX;
    if (frame_limit < ctx->tx_datagrams_cap)
        frame_limit = ctx->tx_datagrams_cap;
    ctx->tx_frame_queue_limit = frame_limit;
}

int cdc_ncm_bind(struct cdc_ncm_ctx *ctx)
{
    int ret;

    ret = cdc_ncm_get_ntb_parameters(ctx);
    if (ret) {
        cdc_ncm_mark_failed(ctx);
        return ret;
    }

    if (!(ctx->ntb_params.bmNtbFormatsSupported &
          (USB_CDC_NCM_NTB16_SUPPORTED |
           USB_CDC_NCM_NTB32_SUPPORTED))) {
        cdc_ncm_mark_failed(ctx);
        return -EOPNOTSUPP;
    }

    ret = cdc_ncm_set_ntb_format(ctx);
    if (ret) {
        cdc_ncm_mark_failed(ctx);
        return ret;
    }

    cdc_ncm_clamp_sizes(ctx);
    cdc_ncm_init_io_limits(ctx);

    ret = cdc_ncm_set_ntb_input_size(ctx);
    if (ret) {
        cdc_ncm_mark_failed(ctx);
        return ret;
    }

    if (cdc_ncm_set_crc_mode(ctx,
                 !!(ctx->quirks &
                    CDC_NCM_QUIRK_ENABLE_CRC_MODE)) &&
        (ctx->quirks & CDC_NCM_QUIRK_ENABLE_CRC_MODE))
        cdc_ncm_set_crc_mode(ctx, false);
    cdc_ncm_get_max_datagram_size(ctx);

    ret = cdc_ncm_set_packet_filter(ctx);
    if (ret) {
        cdc_ncm_mark_failed(ctx);
        return ret;
    }

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_PREPARE_MAC);
    cdc_ncm_prepare_macs(ctx);
    return 0;
}

static void cdc_ncm_free_ctx(struct cdc_ncm_ctx *ctx)
{
    if (!ctx)
        return;

    free(ctx);
}

/* URB completion cannot wait for the lwIP core lock. */
static void cdc_ncm_link_update(struct cdc_ncm_ctx *ctx, bool carrier_on)
{
    unsigned long flags;
    bool wake;

    usb_spin_lock_irqsave(&ctx->link_lock, flags);
    wake = ctx->link_worker_running;
    if (wake) {
        ctx->carrier_on = carrier_on;
        ctx->link_pending = true;
        ctx->link_down_pending |= !carrier_on;
    }
    usb_spin_unlock_irqrestore(&ctx->link_lock, flags);

    if (wake)
        os_thread_waiter_wakeup(&ctx->link_waiter);
}

static void cdc_ncm_link_worker(void *arg)
{
    struct cdc_ncm_ctx *ctx = arg;
    unsigned long flags;
    bool running, pending, carrier_on, down;
    err_t ret;

    for (;;) {
        usb_spin_lock_irqsave(&ctx->link_lock, flags);
        running = ctx->link_worker_running;
        pending = ctx->link_pending;
        carrier_on = ctx->carrier_on;
        down = ctx->link_down_pending;
        ctx->link_pending = false;
        ctx->link_down_pending = false;
        usb_spin_unlock_irqrestore(&ctx->link_lock, flags);

        if (!running)
            break;
        if (!pending) {
            /* Recheck pending work if a notification raced the waiter. */
            os_thread_waiter_wait_timeout(&ctx->link_waiter, 100);
            continue;
        }

        /* Keep the down transition when a down/up pair arrives together. */
        ret = ERR_OK;
        if (down)
            ret = netifapi_netif_set_link_down(&ctx->netif);
        if (ret == ERR_OK && carrier_on)
            ret = netifapi_netif_set_link_up(&ctx->netif);
        if (ret != ERR_OK) {
            printf("cdc_ncm: link update failed: %d\n", (int)ret);
            usb_spin_lock_irqsave(&ctx->link_lock, flags);
            ctx->link_pending = true;
            ctx->link_down_pending |= down;
            usb_spin_unlock_irqrestore(&ctx->link_lock, flags);
            os_msleep(100);
        }
    }
}

static void cdc_ncm_status_complete(struct urb *urb)
{
    struct cdc_ncm_ctx *ctx = urb->context;
    struct usb_cdc_notification *notify;
    u16 value;
    u16 length;
    int ret;

    if (urb->status)
        goto resubmit_or_stop;

    if (urb->actual_length < sizeof(*notify))
        goto resubmit_or_stop;

    notify = urb->transfer_buffer;

    if (notify->bmRequestType != 0xa1)
        goto resubmit_or_stop;

    if (notify->wIndex != ctx->control_ifnum)
        goto resubmit_or_stop;

    value = notify->wValue;
    length = notify->wLength;

    printf("cdc_ncm: notify type=0x%02x value=%u len=%u actual=%u\n", notify->bNotificationType, value, length,
           urb->actual_length);

    switch (notify->bNotificationType) {
    case USB_CDC_NOTIFY_NETWORK_CONNECTION:
        cdc_ncm_link_update(ctx, value != 0);
        break;

    case USB_CDC_NOTIFY_SPEED_CHANGE:
        if (length == sizeof(struct usb_cdc_speed_change) && urb->actual_length >= sizeof(*notify) + length) {
            struct usb_cdc_speed_change *speed;

            speed = (void *)(notify + 1);
            ctx->downlink_bps = speed->DLBitRRate;
            ctx->uplink_bps = speed->ULBitRate;
        }
        break;

    default:
        break;
    }

resubmit_or_stop:
    if (!ctx->running)
        return;

    ret = usb_submit_urb(urb);
    if (ret)
        printf("cdc_ncm: status URB resubmit failed: %d\n", ret);
}

static int cdc_ncm_status_init(struct cdc_ncm_ctx *ctx, struct usb_host_endpoint *ep)
{
    spin_lock_init(&ctx->link_lock);
    os_thread_waiter_init(&ctx->link_waiter);
    ctx->status_buf_len = max(usb_endpoint_maxp(ep), 16);

    ctx->status_buf = usb_alloc_coherent(ctx->udev, ctx->status_buf_len, &ctx->status_dma);
    if (!ctx->status_buf)
        return -ENOMEM;

    ctx->status_urb = usb_alloc_urb(0);
    if (!ctx->status_urb)
        return -ENOMEM;

    usb_fill_int_urb(ctx->status_urb, ctx->udev, ctx->intr_in_pipe, ctx->status_buf, ctx->status_buf_len,
                     cdc_ncm_status_complete, ctx, ep->desc.bInterval);

    ctx->status_urb->transfer_flags |= URB_NO_TRANSFER_DMA_MAP;
    ctx->status_urb->transfer_dma = ctx->status_dma;

    ctx->link_worker_running = true;
    ctx->link_worker = os_thread_create("cdc_ncm_link", 4096,
                                        cdc_ncm_link_worker, ctx);
    if (!ctx->link_worker)
        return -ENOMEM;

    return 0;
}

static void cdc_ncm_status_cleanup(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->link_lock, flags);
    ctx->link_worker_running = false;
    usb_spin_unlock_irqrestore(&ctx->link_lock, flags);

    if (ctx->status_urb) {
        usb_kill_urb(ctx->status_urb);
        usb_free_urb(ctx->status_urb);
        ctx->status_urb = NULL;
    }

    /* Drain callbacks before destroying the waiter and join before netif removal. */
    if (ctx->link_worker) {
        os_thread_waiter_wakeup(&ctx->link_waiter);
        os_thread_join(ctx->link_worker, NULL);
        ctx->link_worker = NULL;
    }
    os_thread_waiter_uninit(&ctx->link_waiter);

    if (ctx->status_buf) {
        usb_free_coherent(ctx->udev, ctx->status_buf_len, ctx->status_buf);
        ctx->status_buf = NULL;
    }

    ctx->status_buf_len = 0;
    ctx->status_ep = NULL;
    ctx->intr_in_ep = 0;
    ctx->intr_in_pipe = 0;
}

static int cdc_ncm_probe(struct usb_interface *intf, const struct usb_device_id *id)
{
    struct usb_device *udev = interface_to_usbdev(intf);
    struct cdc_ncm_ctx *ctx;
    u8 data_ifnum = 0xff;
    int ret;

    (void)id;

    ctx = malloc(sizeof(*ctx));
    if (!ctx)
        return -ENOMEM;
    memset(ctx, 0, sizeof(*ctx));

    os_mutex_init(&ctx->tx_lock);
    os_mutex_init(&ctx->state_lock);
    ctx->udev = udev;
    ctx->control = intf;
    ctx->control_ifnum = intf->cur_altsetting->desc.bInterfaceNumber;
    ctx->ntb_format = CDC_NCM_NTB_FORMAT_16;
    ctx->is_ntb16 = true;
    ctx->io_state = CDC_NCM_IO_STOPPED;
    cdc_ncm_apply_quirks(ctx);

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_PARSE_DESCS);
    ret = cdc_ncm_parse_descs(ctx, intf, &data_ifnum);
    if (ret)
        goto err_failed;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_FIND_DATA);
    ctx->data = usb_ifnum_to_if(udev, data_ifnum);
    if (!ctx->data)
        ctx->data = cdc_ncm_find_data_fallback(ctx);
    if (!ctx->data) {
        ret = -ENODEV;
        goto err_failed;
    }

    ctx->data_ifnum = ctx->data->cur_altsetting->desc.bInterfaceNumber;
    if (usb_interface_claimed(ctx->data)) {
        ret = -EBUSY;
        goto err_failed;
    }

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_SELECT_ALT);
    ret = cdc_ncm_select_data_alt(ctx);
    if (ret)
        goto err_failed;

    ret = cdc_ncm_bind(ctx);
    if (ret)
        goto err_failed;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_REGISTER_NETIF);
    ret = cdc_ncm_netif_register(ctx);
    if (ret)
        goto err_failed;

    usb_set_intfdata(ctx->control, ctx);
    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_CLAIM_DATA);
    ret = usb_driver_claim_interface(&cdc_ncm_driver, ctx->data, ctx);
    if (ret) {
        cdc_ncm_mark_failed(ctx);
        ctx->stats.probe_fail++;
        goto err_netif;
    }

    ret = cdc_ncm_find_status_ep(ctx);
    if (ret)
        goto err_claimed;
    if (!ctx->status_ep) {
        ret = -ENODEV;
        goto err_claimed;
    }

    ret = cdc_ncm_status_init(ctx, ctx->status_ep);
    if (ret)
        goto err_status;

    ctx->running = true;

    ret = usb_submit_urb(ctx->status_urb);
    if (ret)
        goto err_status;

    ctx->io_state = CDC_NCM_IO_STARTING;
    ctx->tx_accepting = false;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_START_RX);
    ret = cdc_ncm_rx_async_start(ctx);
    if (ret)
        goto err_status;

    cdc_ncm_set_stage(ctx, CDC_NCM_STAGE_START_TX);
    ret = cdc_ncm_tx_async_start(ctx);
    if (ret)
        goto err_rx;

    ctx->io_state = CDC_NCM_IO_RUNNING;
    ctx->tx_accepting = true;
    ctx->stats.probe_ok++;
    cdc_ncm_stats_add(ctx);
    printf("cdc_ncm: connected format=%s rx_max=%u tx_max=%u rx_urb=%u tx_urb=%u tx_dgram=%u target=%u cap=%u mode=%s "
           "tx_frame=%u data_if=%u alt=%u\n",
           cdc_ncm_ntb_format_name(ctx->ntb_format), ctx->rx_max, ctx->tx_max, ctx->rx_urb_num, ctx->tx_urb_num,
           ctx->tx_max_datagrams, ctx->tx_agg_target_datagrams, ctx->tx_datagrams_cap,
           ctx->tx_agg_auto_fallback ? "auto" : "manual", ctx->tx_frame_queue_limit, ctx->data_ifnum,
           ctx->data_altsetting);
    return 0;

err_rx:
    cdc_ncm_rx_async_stop(ctx);
err_status:
    ctx->running = false;
    ctx->tx_accepting = false;
    ctx->io_state = CDC_NCM_IO_STOPPED;
    cdc_ncm_status_cleanup(ctx);
err_claimed:
    usb_driver_release_interface(&cdc_ncm_driver, ctx->data);
err_netif:
    usb_set_intfdata(ctx->control, NULL);
    cdc_ncm_netif_unregister(ctx);
err_failed:
    cdc_ncm_mark_failed(ctx);
    ctx->stats.probe_fail++;
    cdc_ncm_free_ctx(ctx);

    return ret;
}

static void cdc_ncm_disconnect(struct usb_interface *intf)
{
    struct cdc_ncm_ctx *ctx = usb_get_intfdata(intf);
    struct usb_interface *other;

    if (!ctx)
        return;

    os_mutex_lock(&ctx->state_lock);
    ctx->io_state = CDC_NCM_IO_STOPPING;
    ctx->tx_accepting = false;
    ctx->running = false;
    os_mutex_unlock(&ctx->state_lock);

    cdc_ncm_status_cleanup(ctx);

    if (ctx->netif_registered)
        netifapi_netif_set_link_down(&ctx->netif);

    cdc_ncm_tx_async_stop(ctx);
    cdc_ncm_rx_async_stop(ctx);
    ctx->io_state = CDC_NCM_IO_STOPPED;

    ctx->stats.disconnect++;
    cdc_ncm_stats_remove(ctx);
    cdc_ncm_netif_unregister(ctx);

    usb_set_intfdata(ctx->control, NULL);
    if (ctx->data)
        usb_set_intfdata(ctx->data, NULL);

    other = intf == ctx->control ? ctx->data : ctx->control;
    if (other && usb_interface_claimed(other))
        usb_driver_release_interface(&cdc_ncm_driver, other);

    printf("cdc_ncm: disconnected\n");
    cdc_ncm_free_ctx(ctx);
}

struct usb_driver cdc_ncm_driver = {
    .name = CDC_NCM_DRIVER_NAME,
    .probe = cdc_ncm_probe,
    .disconnect = cdc_ncm_disconnect,
    .id_table = cdc_ncm_ids,
};

void usb_cdc_ncm_driver_register(void)
{
    usb_register_driver(&cdc_ncm_driver);
}

void usb_cdc_ncm_driver_deregister(void)
{
    usb_deregister(&cdc_ncm_driver);
}
