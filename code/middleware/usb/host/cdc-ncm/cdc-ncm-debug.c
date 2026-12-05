#include "cdc-ncm.h"

#if CONFIG_MIDDLEWARE_SHELL
#include "im_shell.h"
#define cdc_ncm_printf(...) im_shell_printf(__VA_ARGS__)
#else
#define cdc_ncm_printf(...) printf(__VA_ARGS__)
#endif

enum cdc_ncm_ip_mode {
    CDC_NCM_IP_MODE_NONE,
    CDC_NCM_IP_MODE_STATIC,
    CDC_NCM_IP_MODE_DHCP,
};

struct cdc_ncm_saved_ip_config {
    enum cdc_ncm_ip_mode mode;
    ip4_addr_t ip;
    ip4_addr_t netmask;
    ip4_addr_t gw;
};

struct cdc_ncm_saved_ip6_config {
    bool valid;
#if LWIP_IPV6
    ip6_addr_t ip;
#endif
    int prefix_len;
};

struct cdc_ncm_saved_tx_agg_config {
    u16 datagrams;
    bool auto_fallback;
};

static struct cdc_ncm_ctx *s_cdc_ncm_ctx;
static cdc_ncm_device_callback_t s_device_callback;
static u32 s_devices_bit;
static struct cdc_ncm_saved_ip_config s_saved_ip_config;
static struct cdc_ncm_saved_ip6_config s_saved_ip6_config;
static struct cdc_ncm_saved_tx_agg_config s_saved_tx_agg_config = {
    .datagrams = CDC_NCM_TX_AGG_DEFAULT_DATAGRAMS,
    .auto_fallback = false,
};

static void cdc_ncm_update_devices_bit(void)
{
    cdc_ncm_device_callback_t callback = s_device_callback;
    u32 devices_bit = s_cdc_ncm_ctx ? BIT(0) : 0;

    s_devices_bit = devices_bit;
    if (callback)
        callback(devices_bit);
}

void usb_host_cdc_ncm_register_callback(
    cdc_ncm_device_callback_t callback)
{
    s_device_callback = callback;
    if (callback)
        callback(s_devices_bit);
}

u32 usb_host_cdc_ncm_get_devices_bit(void)
{
    return s_devices_bit;
}

static const char *cdc_ncm_tx_agg_mode_name(bool auto_fallback)
{
    return auto_fallback ? "auto" : "manual";
}

static bool cdc_ncm_tx_agg_valid_datagrams(u16 datagrams)
{
    return datagrams == 1 || datagrams == 4 ||
           datagrams == 8 || datagrams == 16;
}

static void cdc_ncm_tx_agg_snapshot(struct cdc_ncm_ctx *ctx,
                    u16 *target, u16 *current, u16 *cap,
                    bool *auto_fallback,
                    bool *fallback_active, u8 *score)
{
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (target)
        *target = ctx->tx_agg_target_datagrams;
    if (current)
        *current = ctx->tx_max_datagrams;
    if (cap)
        *cap = ctx->tx_datagrams_cap;
    if (auto_fallback)
        *auto_fallback = ctx->tx_agg_auto_fallback;
    if (fallback_active)
        *fallback_active = ctx->tx_agg_fallback_active;
    if (score)
        *score = ctx->tx_agg_error_score;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
}

static void cdc_ncm_restore_saved_tx_agg_config(struct cdc_ncm_ctx *ctx)
{
    int ret;

    if (s_saved_tx_agg_config.datagrams == CDC_NCM_TX_AGG_DEFAULT_DATAGRAMS &&
        !s_saved_tx_agg_config.auto_fallback)
        return;

    ret = cdc_ncm_tx_agg_set(ctx, s_saved_tx_agg_config.datagrams,
                 s_saved_tx_agg_config.auto_fallback);
    if (ret) {
        cdc_ncm_printf("ncm: restore tx agg failed %d\r\n", ret);
        return;
    }

    cdc_ncm_printf("ncm: restored tx agg mode=%s target=%u\r\n",
           cdc_ncm_tx_agg_mode_name(s_saved_tx_agg_config.auto_fallback),
           s_saved_tx_agg_config.datagrams);
}

static int cdc_ncm_apply_static_ipv4(struct cdc_ncm_ctx *ctx,
                     const ip4_addr_t *ip,
                     const ip4_addr_t *netmask,
                     const ip4_addr_t *gw)
{
    err_t err;

    if (!ctx || !ctx->netif_registered)
        return -ENODEV;

#if LWIP_DHCP
    netifapi_dhcp_release_and_stop(&ctx->netif);
#endif

    err = netifapi_netif_set_addr(&ctx->netif, ip, netmask, gw);
    if (err != ERR_OK)
        return err;

    netifapi_netif_set_up(&ctx->netif);
    netifapi_netif_set_link_up(&ctx->netif);
    return 0;
}

static int cdc_ncm_apply_dhcp(struct cdc_ncm_ctx *ctx)
{
    if (!ctx || !ctx->netif_registered)
        return -ENODEV;

    netifapi_netif_set_up(&ctx->netif);
    netifapi_netif_set_link_up(&ctx->netif);

#if LWIP_DHCP
    return netifapi_dhcp_start(&ctx->netif);
#else
    return -EOPNOTSUPP;
#endif
}

#if LWIP_IPV6
static int cdc_ncm_apply_static_ipv6(struct cdc_ncm_ctx *ctx,
                     const ip6_addr_t *ip, int prefix_len)
{
    if (!ctx || !ctx->netif_registered)
        return -ENODEV;

    return cdc_ncm_netif_set_ipv6(&ctx->netif, ip, prefix_len);
}
#endif

static void cdc_ncm_restore_saved_ip_config(struct cdc_ncm_ctx *ctx)
{
    char ip[IP4ADDR_STRLEN_MAX];
    char mask[IP4ADDR_STRLEN_MAX];
    char gw[IP4ADDR_STRLEN_MAX];
    int ret;

    switch (s_saved_ip_config.mode) {
    case CDC_NCM_IP_MODE_STATIC:
        ret = cdc_ncm_apply_static_ipv4(ctx, &s_saved_ip_config.ip,
                        &s_saved_ip_config.netmask,
                        &s_saved_ip_config.gw);
        if (ret) {
            cdc_ncm_printf("ncm: restore static ip failed %d\r\n", ret);
            return;
        }

        ip4addr_ntoa_r(&s_saved_ip_config.ip, ip, sizeof(ip));
        ip4addr_ntoa_r(&s_saved_ip_config.netmask, mask,
                   sizeof(mask));
        ip4addr_ntoa_r(&s_saved_ip_config.gw, gw, sizeof(gw));
        cdc_ncm_printf("ncm: restored ip=%s mask=%s gw=%s\r\n",
               ip, mask, gw);
        break;
    case CDC_NCM_IP_MODE_DHCP:
        ret = cdc_ncm_apply_dhcp(ctx);
        if (ret)
            cdc_ncm_printf("ncm: restore dhcp failed %d\r\n", ret);
        else
            cdc_ncm_printf("ncm: restored dhcp\r\n");
        break;
    default:
        break;
    }
}

#if LWIP_IPV6
static void cdc_ncm_restore_saved_ip6_config(struct cdc_ncm_ctx *ctx)
{
    char ip[IP6ADDR_STRLEN_MAX];
    int ret;

    if (!s_saved_ip6_config.valid)
        return;

    ret = cdc_ncm_apply_static_ipv6(ctx, &s_saved_ip6_config.ip,
                    s_saved_ip6_config.prefix_len);
    if (ret) {
        cdc_ncm_printf("ncm: restore static ip6 failed %d\r\n", ret);
        return;
    }

    ip6addr_ntoa_r(&s_saved_ip6_config.ip, ip, sizeof(ip));
    cdc_ncm_printf("ncm: restored ip6=%s/%d\r\n", ip,
           s_saved_ip6_config.prefix_len);
}
#else
static void cdc_ncm_restore_saved_ip6_config(struct cdc_ncm_ctx *ctx)
{
    (void)ctx;
}
#endif

void cdc_ncm_stats_add(struct cdc_ncm_ctx *ctx)
{
    s_cdc_ncm_ctx = ctx;
    cdc_ncm_restore_saved_ip_config(ctx);
    cdc_ncm_restore_saved_ip6_config(ctx);
    cdc_ncm_restore_saved_tx_agg_config(ctx);
    cdc_ncm_ra_attach(ctx);
    cdc_ncm_update_devices_bit();
}

void cdc_ncm_stats_remove(struct cdc_ncm_ctx *ctx)
{
    cdc_ncm_ra_detach(ctx);
    if (s_cdc_ncm_ctx == ctx)
        s_cdc_ncm_ctx = NULL;
    cdc_ncm_update_devices_bit();
}

const struct usb_host_cdc_ncm_stats *usb_host_cdc_ncm_get_stats(void)
{
    if (!s_cdc_ncm_ctx)
        return NULL;

    return &s_cdc_ncm_ctx->stats;
}

int usb_host_cdc_ncm_set_ipv4(const char *ip, const char *netmask,
                  const char *gw)
{
    ip4_addr_t ipaddr;
    ip4_addr_t nm;
    ip4_addr_t gateway;
    int ret;

    if (!ip || !netmask || !gw)
        return -EINVAL;

    if (!s_cdc_ncm_ctx || !s_cdc_ncm_ctx->netif_registered)
        return -ENODEV;

    if (!ip4addr_aton(ip, &ipaddr) ||
        !ip4addr_aton(netmask, &nm) ||
        !ip4addr_aton(gw, &gateway))
        return -EINVAL;

    ret = cdc_ncm_apply_static_ipv4(s_cdc_ncm_ctx, &ipaddr, &nm, &gateway);
    if (ret)
        return ret;

    s_saved_ip_config.mode = CDC_NCM_IP_MODE_STATIC;
    s_saved_ip_config.ip = ipaddr;
    s_saved_ip_config.netmask = nm;
    s_saved_ip_config.gw = gateway;
    return 0;
}

int usb_host_cdc_ncm_set_ipv6(const char *ip6, int prefix_len)
{
#if LWIP_IPV6
    ip6_addr_t ipaddr;
    int ret;

    if (!ip6)
        return -EINVAL;

    if (!s_cdc_ncm_ctx || !s_cdc_ncm_ctx->netif_registered)
        return -ENODEV;

    if (prefix_len != 64)
        return -EINVAL;

    if (!ip6addr_aton(ip6, &ipaddr))
        return -EINVAL;

    ret = cdc_ncm_apply_static_ipv6(s_cdc_ncm_ctx, &ipaddr, prefix_len);
    if (ret)
        return ret;

    s_saved_ip6_config.valid = true;
    s_saved_ip6_config.ip = ipaddr;
    s_saved_ip6_config.prefix_len = prefix_len;
    return 0;
#else
    (void)ip6;
    (void)prefix_len;
    return -EOPNOTSUPP;
#endif
}

int usb_host_cdc_ncm_clear_ipv6(void)
{
#if LWIP_IPV6
    int ret;

    if (!s_cdc_ncm_ctx || !s_cdc_ncm_ctx->netif_registered)
        return -ENODEV;

    ret = cdc_ncm_netif_clear_ipv6(&s_cdc_ncm_ctx->netif);
    if (ret)
        return ret;

    memset(&s_saved_ip6_config, 0, sizeof(s_saved_ip6_config));
    return 0;
#else
    return -EOPNOTSUPP;
#endif
}

int usb_host_cdc_ncm_start_dhcp(void)
{
    int ret;

    ret = cdc_ncm_apply_dhcp(s_cdc_ncm_ctx);
    if (ret)
        return ret;

    s_saved_ip_config.mode = CDC_NCM_IP_MODE_DHCP;
    return 0;
}

int usb_host_cdc_ncm_set_tx_agg(u16 datagrams, bool auto_fallback)
{
    int ret = 0;

    if (!cdc_ncm_tx_agg_valid_datagrams(datagrams))
        return -EINVAL;

    if (s_cdc_ncm_ctx) {
        ret = cdc_ncm_tx_agg_set(s_cdc_ncm_ctx, datagrams,
                     auto_fallback);
        if (ret)
            return ret;
    }

    s_saved_tx_agg_config.datagrams = datagrams;
    s_saved_tx_agg_config.auto_fallback = auto_fallback;
    return 0;
}

int usb_host_cdc_ncm_reset_tx_agg(void)
{
    return usb_host_cdc_ncm_set_tx_agg(CDC_NCM_TX_AGG_DEFAULT_DATAGRAMS,
                       false);
}

void usb_host_cdc_ncm_dump_tx_agg(void)
{
    u16 target;
    u16 current;
    u16 cap;
    bool auto_fallback;
    bool fallback_active;
    u8 score;

    if (!s_cdc_ncm_ctx) {
        cdc_ncm_printf("ncm: tx agg no device saved mode=%s target=%u\r\n",
               cdc_ncm_tx_agg_mode_name(s_saved_tx_agg_config.auto_fallback),
               s_saved_tx_agg_config.datagrams);
        return;
    }

    cdc_ncm_tx_agg_snapshot(s_cdc_ncm_ctx, &target, &current, &cap,
                &auto_fallback, &fallback_active, &score);
    cdc_ncm_printf("ncm: tx agg mode=%s target=%u current=%u cap=%u auto=%u fallback=%u score=%u fallback_cnt=%u\r\n",
           cdc_ncm_tx_agg_mode_name(auto_fallback), target, current, cap,
           auto_fallback, fallback_active,
           score, s_cdc_ncm_ctx->stats.tx_agg_fallback);
}

void usb_host_cdc_ncm_dump_stats(void)
{
    const struct usb_host_cdc_ncm_stats *s = usb_host_cdc_ncm_get_stats();
    struct netif *netif;
    char ip[IP4ADDR_STRLEN_MAX];
    char mask[IP4ADDR_STRLEN_MAX];
    char gw[IP4ADDR_STRLEN_MAX];
    u16 target = 0;
    u16 current = 0;
    u16 cap = 0;
    bool auto_fallback = false;
    bool fallback_active = false;
    u8 score = 0;
    int i;

    if (!s) {
        cdc_ncm_printf("ncm: no device\r\n");
        return;
    }

    netif = &s_cdc_ncm_ctx->netif;
    cdc_ncm_tx_agg_snapshot(s_cdc_ncm_ctx, &target, &current, &cap,
                &auto_fallback, &fallback_active, &score);
    ip4addr_ntoa_r(netif_ip4_addr(netif), ip, sizeof(ip));
    ip4addr_ntoa_r(netif_ip4_netmask(netif), mask, sizeof(mask));
    ip4addr_ntoa_r(netif_ip4_gw(netif), gw, sizeof(gw));
    cdc_ncm_printf("ncm: netif %c%c%d %s %s ip=%s mask=%s gw=%s mtu=%u mac=",
           netif->name[0], netif->name[1], netif->num,
           netif_is_up(netif) ? "UP" : "DOWN",
           netif_is_link_up(netif) ? "LINK_UP" : "LINK_DOWN",
           ip, mask, gw, netif->mtu);
    for (i = 0; i < netif->hwaddr_len; i++)
        cdc_ncm_printf("%s%02x", i ? ":" : "", netif->hwaddr[i]);
    cdc_ncm_printf("\r\n");

    cdc_ncm_printf("ncm: probe ok=%u fail=%u disconnect=%u\r\n",
           s->probe_ok, s->probe_fail, s->disconnect);
    cdc_ncm_printf("ncm: stage current=%s failed=%s\r\n",
           cdc_ncm_stage_name(s_cdc_ncm_ctx->bind_stage),
           cdc_ncm_stage_name(s_cdc_ncm_ctx->failed_stage));
    cdc_ncm_printf("ncm: io state=%s rx_running=%u tx_running=%u tx_accepting=%u rx_urb=%u tx_urb=%u tx_dgram=%u tx_frame_limit=%u\r\n",
           cdc_ncm_io_state_name(s_cdc_ncm_ctx->io_state),
           s_cdc_ncm_ctx->rx_async_running,
           s_cdc_ncm_ctx->tx_async_running,
           s_cdc_ncm_ctx->tx_accepting,
           s_cdc_ncm_ctx->rx_urb_num,
           s_cdc_ncm_ctx->tx_urb_num,
           current,
           s_cdc_ncm_ctx->tx_frame_queue_limit);
    cdc_ncm_printf("ncm: tx agg mode=%s target=%u current=%u cap=%u auto=%u fallback=%u score=%u fallback_cnt=%u\r\n",
           cdc_ncm_tx_agg_mode_name(auto_fallback), target, current, cap,
           auto_fallback, fallback_active, score, s->tx_agg_fallback);
    cdc_ncm_printf("ncm: last_ctrl req=0x%02x type=0x%02x value=0x%04x index=%u len=%u ret=%d\r\n",
           s_cdc_ncm_ctx->last_ctrl_request,
           s_cdc_ncm_ctx->last_ctrl_requesttype,
           s_cdc_ncm_ctx->last_ctrl_value,
           s_cdc_ncm_ctx->last_ctrl_index,
           s_cdc_ncm_ctx->last_ctrl_size,
           s_cdc_ncm_ctx->last_ctrl_ret);
    cdc_ncm_printf("ncm: ctrl get_ntb ok=%u fail=%u set_fmt ok=%u fail=%u fmt16=%u fmt32=%u fallback16=%u set_in_size ok=%u fail=%u filter ok=%u fail=%u ignored=%u crc ok=%u fail=%u on=%u off=%u max_dgram ok=%u fail=%u\r\n",
           s->ctrl_get_ntb_params_ok, s->ctrl_get_ntb_params_fail,
           s->ctrl_set_ntb_format_ok, s->ctrl_set_ntb_format_fail,
           s->ctrl_set_ntb_format_16, s->ctrl_set_ntb_format_32,
           s->ctrl_set_ntb_format_fallback_16,
           s->ctrl_set_ntb_input_size_ok, s->ctrl_set_ntb_input_size_fail,
           s->ctrl_set_packet_filter_ok, s->ctrl_set_packet_filter_fail,
           s->ctrl_set_packet_filter_ignored,
           s->ctrl_set_crc_mode_ok, s->ctrl_set_crc_mode_fail,
           s->ctrl_set_crc_mode_on, s->ctrl_set_crc_mode_off,
           s->ctrl_get_max_datagram_ok, s->ctrl_get_max_datagram_fail);
    cdc_ncm_printf("ncm: desc no_union_fallback=%u no_union_fail=%u\r\n",
           s->desc_no_union_fallback, s->desc_no_union_fail);
    cdc_ncm_printf("ncm: rx ntb=%u frame=%u bad_nth=%u bad_ndp=%u bad_dpe=%u oversize=%u alloc_fail=%u input_fail=%u bulk_err=%u\r\n",
           s->rx_ntb, s->rx_frame, s->rx_bad_nth, s->rx_bad_ndp,
           s->rx_bad_dpe, s->rx_frame_oversize, s->rx_alloc_fail,
           s->rx_input_fail, s->rx_bulk_error);
    cdc_ncm_printf("ncm: rx format ntb16=%u ntb32=%u\r\n",
           s->rx_ntb16, s->rx_ntb32);
    cdc_ncm_printf("ncm: rx urb submit=%u submit_fail=%u complete=%u kill=%u status_err=%u zero=%u done_qmax=%u clear_halt=%u resubmit_fail=%u inflight=%u\r\n",
           s->rx_urb_submit, s->rx_urb_submit_fail,
           s->rx_urb_complete, s->rx_urb_kill,
           s->rx_urb_status_error, s->rx_zero_length,
           s->rx_done_queue_max, s->rx_clear_halt,
           s->rx_resubmit_fail, s_cdc_ncm_ctx->rx_inflight);
    cdc_ncm_printf("ncm: rx nth short=%u sig=%u len=%u block=%u ndp_index=%u seq_mismatch=%u\r\n",
           s->rx_short_ntb, s->rx_bad_nth_sig, s->rx_bad_nth_len,
           s->rx_bad_nth_block, s->rx_bad_nth_ndp_index,
           s->rx_seq_mismatch);
    cdc_ncm_printf("ncm: rx ndp sig=%u len=%u next=%u chain_deep=%u crc_ndp=%u\r\n",
           s->rx_bad_ndp_sig, s->rx_bad_ndp_len,
           s->rx_bad_ndp_next, s->rx_ndp_chain_too_deep,
           s->rx_crc_ndp);
    cdc_ncm_printf("ncm: rx crc frame=%u ok=%u fail=%u strip=%u\r\n",
           s->rx_crc_frame, s->rx_crc_ok, s->rx_crc_fail,
           s->rx_crc_strip);
    cdc_ncm_printf("ncm: rx dpe index=%u len=%u zero_len=%u no_term=%u too_many=%u\r\n",
           s->rx_bad_dpe_index, s->rx_bad_dpe_len,
           s->rx_dpe_zero_len, s->rx_dpe_no_term,
           s->rx_dpe_too_many);
    cdc_ncm_printf("ncm: tx ntb=%u frame=%u drop=%u timeout=%u stall=%u bulk_err=%u\r\n",
           s->tx_ntb, s->tx_frame, s->tx_drop, s->tx_timeout,
           s->tx_stall, s->tx_bulk_error);
    cdc_ncm_printf("ncm: tx format ntb16=%u ntb32=%u\r\n",
           s->tx_ntb16, s->tx_ntb32);
    cdc_ncm_printf("ncm: tx queue=%u full=%u qmax=%u submit=%u submit_fail=%u complete=%u kill=%u status_err=%u short=%u clear_halt=%u inflight=%u pending=%u\r\n",
           s->tx_queue, s->tx_queue_full, s->tx_queue_max,
           s->tx_urb_submit, s->tx_urb_submit_fail,
           s->tx_urb_complete, s->tx_urb_kill,
           s->tx_urb_status_error, s->tx_short_write,
           s->tx_clear_halt, s_cdc_ncm_ctx->tx_inflight,
           s_cdc_ncm_ctx->tx_pending_depth);
    cdc_ncm_printf("ncm: tx frame_queue=%u full=%u qmax=%u pending=%u limit=%u\r\n",
           s->tx_frame_queue, s->tx_frame_queue_full,
           s->tx_frame_queue_max, s_cdc_ncm_ctx->tx_frame_pending_depth,
           s_cdc_ncm_ctx->tx_frame_queue_limit);
    cdc_ncm_printf("ncm: tx agg ntb=%u frame=%u max=%u requeue=%u timer_flush=%u full_flush=%u\r\n",
           s->tx_agg_ntb, s->tx_agg_frame,
           s->tx_agg_max, s->tx_agg_requeue,
           s->tx_agg_timer_flush, s->tx_agg_full_flush);
    cdc_ncm_printf("ncm: tx crc frame=%u\r\n", s->tx_crc_frame);
}

void usb_host_cdc_ncm_dump_params(void)
{
    struct cdc_ncm_ctx *ctx = s_cdc_ncm_ctx;
    u16 target = 0;
    u16 current = 0;
    u16 cap = 0;
    bool auto_fallback = false;
    bool fallback_active = false;
    u8 score = 0;

    if (!ctx) {
        cdc_ncm_printf("ncm: no device\r\n");
        return;
    }

    cdc_ncm_tx_agg_snapshot(ctx, &target, &current, &cap,
                &auto_fallback, &fallback_active, &score);

    cdc_ncm_printf("ncm: device vid=0x%04x pid=0x%04x devnum=%d speed=%d\r\n",
           ctx->udev->descriptor.idVendor, ctx->udev->descriptor.idProduct,
           ctx->udev->devnum, ctx->udev->speed);
    cdc_ncm_printf("ncm: if control=%u data=%u alt=%u bulk_in=0x%02x bulk_out=0x%02x\r\n",
           ctx->control_ifnum, ctx->data_ifnum, ctx->data_altsetting,
           ctx->bulk_in_ep, ctx->bulk_out_ep);
    cdc_ncm_printf("ncm: ntb format=%s rx_max=%u tx_max=%u input_size_len=%u max_datagram=%u crc_set=%s crc_mode=%s\r\n",
           cdc_ncm_ntb_format_name(ctx->ntb_format),
           ctx->rx_max, ctx->tx_max, ctx->ntb_input_size_len,
           ctx->max_datagram_size, ctx->crc_mode_set ? "yes" : "no",
           ctx->crc_mode_enabled ? "appended" : "no");
    cdc_ncm_printf("ncm: io state=%s rx_urb=%u tx_urb=%u tx_max_datagrams=%u target=%u cap=%u mode=%s tx_frame_limit=%u queue_mem=%u\r\n",
           cdc_ncm_io_state_name(ctx->io_state),
           ctx->rx_urb_num, ctx->tx_urb_num,
           current, target, cap, cdc_ncm_tx_agg_mode_name(auto_fallback),
           ctx->tx_frame_queue_limit,
           CDC_NCM_QUEUE_MEMORY);
    cdc_ncm_printf("ncm: ntb_params formats=0x%04x in_max=%u out_max=%u in_align=%u out_align=%u in_div=%u out_div=%u in_rem=%u out_rem=%u\r\n",
           ctx->ntb_params.bmNtbFormatsSupported,
           ctx->ntb_params.dwNtbInMaxSize,
           ctx->ntb_params.dwNtbOutMaxSize,
           ctx->ntb_params.wNdpInAlignment,
           ctx->ntb_params.wNdpOutAlignment,
           ctx->ntb_params.wNdpInDivisor,
           ctx->ntb_params.wNdpOutDivisor,
           ctx->ntb_params.wNdpInPayloadRemainder,
           ctx->ntb_params.wNdpOutPayloadRemainder);
    cdc_ncm_printf("ncm: caps has_ether=%s has_ncm=%s ncm_caps=0x%02x ether_mtu=%u\r\n",
           ctx->has_ether_desc ? "yes" : "no",
           ctx->has_ncm_desc ? "yes" : "no",
           ctx->has_ncm_desc ? ctx->ncm_desc.bmNetworkCapabilities : 0,
           ctx->has_ether_desc ? ctx->ether_desc.wMaxSegmentSize : 0);
    cdc_ncm_printf("ncm: tx agg auto=%u fallback=%u score=%u fallback_cnt=%u\r\n",
           auto_fallback, fallback_active, score, ctx->stats.tx_agg_fallback);
}

void usb_host_cdc_ncm_dump_quirks(void)
{
    struct cdc_ncm_ctx *ctx = s_cdc_ncm_ctx;
    u32 flags[] = {
        CDC_NCM_QUIRK_NO_UNION_FALLBACK,
        CDC_NCM_QUIRK_NO_NTB_INPUT_SIZE_8,
        CDC_NCM_QUIRK_IGNORE_FILTER_ERR,
        CDC_NCM_QUIRK_LIMIT_NTB_SIZE,
        CDC_NCM_QUIRK_ALT_DELAY,
        CDC_NCM_QUIRK_TX_SINGLE_ONLY,
        CDC_NCM_QUIRK_PREFER_NTB32,
        CDC_NCM_QUIRK_NO_NTB32,
        CDC_NCM_QUIRK_ENABLE_CRC_MODE,
    };
    int i;

    if (!ctx) {
        cdc_ncm_printf("ncm: no device\r\n");
        return;
    }

    cdc_ncm_printf("ncm: quirk profile=%s flags=0x%08x",
           ctx->quirk_name ? ctx->quirk_name : "none", ctx->quirks);
    if (!ctx->quirks) {
        cdc_ncm_printf(" none\r\n");
        return;
    }

    for (i = 0; i < ARRAY_SIZE(flags); i++) {
        if (ctx->quirks & flags[i])
            cdc_ncm_printf(" %s", cdc_ncm_quirk_name(flags[i]));
    }
    cdc_ncm_printf("\r\n");
}
