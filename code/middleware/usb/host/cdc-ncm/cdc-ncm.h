#ifndef CDC_NCM_HOST_PRIV_H
#define CDC_NCM_HOST_PRIV_H

#include <os.h>
#include <usb/cdc.h>
#include <usb/host_cdc_ncm.h>
#include <lwip/netifapi.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include <lwip/tcpip.h>
#include <lwip/etharp.h>
#include <lwip/dhcp.h>
#include <lwip/inet.h>
#include <lwip/ip6_addr.h>

#include "../usb.h"

#define CDC_NCM_DRIVER_NAME        "cdc_ncm"

/* RX URBs stay pending while idle; this timeout only bounds worker wakeup. */
#define CDC_NCM_RX_WORKER_WAIT_MS    100
#define CDC_NCM_TX_WORKER_WAIT_MS    100

#define CDC_NCM_ETH_HLEN        14
#define CDC_NCM_ETH_MAX_SIZE        1514
#define CDC_NCM_MTU            1500
#define CDC_NCM_CRC_LEN        4

#define CDC_NCM_RX_MAX_DEFAULT        16384
#define CDC_NCM_TX_MAX_DEFAULT        16384
#define CDC_NCM_RX_MAX_LIMIT        32768
#define CDC_NCM_TX_MAX_LIMIT        16384

#define CDC_NCM_NDP16_DPE_MAX        32
#define CDC_NCM_NDP32_DPE_MAX        32
#define CDC_NCM_NDP_CHAIN_MAX        8
#define CDC_NCM_QUEUE_MEMORY        (60 * 1518)
#define CDC_NCM_RX_URB_NUM_MIN        4
#define CDC_NCM_TX_URB_NUM_MIN        4
#define CDC_NCM_RX_URB_NUM_MAX        4
#define CDC_NCM_TX_URB_NUM_MAX        4
#define CDC_NCM_TX_FRAME_QUEUE_MAX    32
#define CDC_NCM_TX_FRAME_QUEUE_DEFAULT    16
#define CDC_NCM_TX_AGG_MAX_DATAGRAMS    16
#define CDC_NCM_TX_AGG_DEFAULT_DATAGRAMS 1
#define CDC_NCM_TX_AGG_DELAY_MS        1
#define CDC_NCM_TX_AGG_ERR_THRESHOLD    6
#define CDC_NCM_TX_AGG_SOFT_ERR_SCORE    1
#define CDC_NCM_TX_AGG_HARD_ERR_SCORE    3
#define CDC_NCM_TX_WORKER_STACK_SIZE    8192

#define CDC_NCM_USB_RT            (USB_TYPE_CLASS | USB_RECIP_INTERFACE)

enum cdc_ncm_stage {
    CDC_NCM_STAGE_NONE,
    CDC_NCM_STAGE_PARSE_DESCS,
    CDC_NCM_STAGE_FIND_DATA,
    CDC_NCM_STAGE_SELECT_ALT,
    CDC_NCM_STAGE_GET_NTB_PARAMS,
    CDC_NCM_STAGE_SET_NTB_FORMAT,
    CDC_NCM_STAGE_CLAMP_SIZES,
    CDC_NCM_STAGE_SET_NTB_INPUT_SIZE,
    CDC_NCM_STAGE_SET_CRC_MODE,
    CDC_NCM_STAGE_GET_MAX_DATAGRAM,
    CDC_NCM_STAGE_SET_PACKET_FILTER,
    CDC_NCM_STAGE_PREPARE_MAC,
    CDC_NCM_STAGE_ALLOC_IO,
    CDC_NCM_STAGE_REGISTER_NETIF,
    CDC_NCM_STAGE_CLAIM_DATA,
    CDC_NCM_STAGE_START_RX,
    CDC_NCM_STAGE_START_TX,
};

enum cdc_ncm_ntb_format {
    CDC_NCM_NTB_FORMAT_16 = USB_CDC_NCM_NTB16_FORMAT,
    CDC_NCM_NTB_FORMAT_32 = USB_CDC_NCM_NTB32_FORMAT,
};

enum cdc_ncm_io_state {
    CDC_NCM_IO_STOPPED,
    CDC_NCM_IO_STARTING,
    CDC_NCM_IO_RUNNING,
    CDC_NCM_IO_STOPPING,
};

#define CDC_NCM_QUIRK_NO_UNION_FALLBACK        (1U << 0)
#define CDC_NCM_QUIRK_NO_NTB_INPUT_SIZE_8    (1U << 1)
#define CDC_NCM_QUIRK_IGNORE_FILTER_ERR        (1U << 2)
#define CDC_NCM_QUIRK_LIMIT_NTB_SIZE        (1U << 3)
#define CDC_NCM_QUIRK_ALT_DELAY        (1U << 4)
#define CDC_NCM_QUIRK_TX_SINGLE_ONLY        (1U << 5)
#define CDC_NCM_QUIRK_PREFER_NTB32        (1U << 6)
#define CDC_NCM_QUIRK_NO_NTB32            (1U << 7)
#define CDC_NCM_QUIRK_ENABLE_CRC_MODE        (1U << 8)

struct cdc_ncm_ctx;

struct cdc_ncm_rx_slot {
    struct urb *urb;
    u8 *buf;
    struct list_head list;
    struct cdc_ncm_ctx *ctx;
    int status;
    int actual;
    bool submitted;
    bool queued;
};

enum cdc_ncm_tx_slot_state {
    CDC_NCM_TX_SLOT_FREE,
    CDC_NCM_TX_SLOT_FILLING,
    CDC_NCM_TX_SLOT_PENDING,
    CDC_NCM_TX_SLOT_SUBMITTED,
    CDC_NCM_TX_SLOT_DONE,
};

struct cdc_ncm_tx_slot {
    struct urb *urb;
    u8 *buf;
    struct list_head list;
    struct cdc_ncm_ctx *ctx;
    int len;
    int frame_len;
    int status;
    int actual;
    u16 frame_count;
    bool submitted;
    enum cdc_ncm_tx_slot_state state;
};

struct cdc_ncm_tx_frame {
    struct list_head list;
    u8 *buf;
    struct pbuf *p;
    u16 len;
};

struct cdc_ncm_ctx {
    struct usb_device *udev;
    struct usb_interface *control;
    struct usb_interface *data;

    u8 control_ifnum;
    u8 data_ifnum;
    u8 data_altsetting;

    u8 bulk_in_ep;
    u8 bulk_out_ep;
    u8 intr_in_ep;

    unsigned int bulk_in_pipe;
    unsigned int bulk_out_pipe;
    unsigned int intr_in_pipe;

    struct usb_cdc_ether_desc ether_desc;
    struct usb_cdc_ncm_desc ncm_desc;
    struct usb_cdc_ncm_ntb_parameters ntb_params;

    bool has_ether_desc;
    bool has_ncm_desc;
    enum cdc_ncm_ntb_format ntb_format;
    bool is_ntb16;
    bool running;
    enum cdc_ncm_io_state io_state;
    bool netif_registered;

    u32 quirks;
    const char *quirk_name;
    enum cdc_ncm_stage bind_stage;
    enum cdc_ncm_stage failed_stage;
    u8 last_ctrl_request;
    u8 last_ctrl_requesttype;
    u16 last_ctrl_value;
    u16 last_ctrl_index;
    u16 last_ctrl_size;
    int last_ctrl_ret;
    u16 ntb_input_size_len;
    bool crc_mode_set;
    bool crc_mode_enabled;
    bool rx_seq_valid;
    u16 rx_seq;

    u16 tx_seq;
    u32 rx_max;
    u32 tx_max;
    u32 max_datagram_size;
    u16 tx_datagrams_cap;
    u16 tx_agg_target_datagrams;
    u16 tx_max_datagrams;
    u8 tx_agg_error_score;
    bool tx_agg_auto_fallback;
    bool tx_agg_fallback_active;
    u16 rx_urb_num;
    u16 tx_urb_num;
    u16 tx_frame_queue_limit;

    u16 ndp_in_alignment;
    u16 ndp_out_alignment;

    u8 dev_mac[6];
    u8 host_mac[6];

    struct netif netif;

    struct mutex tx_lock;
    struct mutex state_lock;

    spinlock_t rx_lock;
    thread_waiter_t rx_waiter;
    thread_ptr_t rx_worker;
    struct list_head rx_done_list;
    u32 rx_done_depth;
    u32 rx_inflight;
    bool rx_async_running;
    struct cdc_ncm_rx_slot rx_slots[CDC_NCM_RX_URB_NUM_MAX];

    spinlock_t tx_async_lock;
    thread_waiter_t tx_waiter;
    thread_ptr_t tx_worker;
    struct list_head tx_free_list;
    struct list_head tx_pending_list;
    struct list_head tx_done_list;
    struct list_head tx_frame_free_list;
    struct list_head tx_frame_pending_list;
    u32 tx_pending_depth;
    u32 tx_frame_pending_depth;
    u32 tx_inflight;
    bool tx_async_running;
    bool tx_accepting;
    struct cdc_ncm_tx_slot tx_slots[CDC_NCM_TX_URB_NUM_MAX];
    struct cdc_ncm_tx_frame tx_frames[CDC_NCM_TX_FRAME_QUEUE_MAX];

    struct usb_host_cdc_ncm_stats stats;

    /* USB Host Interrupt IN */
    struct urb *status_urb;
    u8 *status_buf;
    dma_addr_t status_dma;
    u16 status_buf_len;
    struct usb_host_endpoint *status_ep;

    /* URB callbacks publish link state for the worker to apply to lwIP. */
    spinlock_t link_lock;
    thread_waiter_t link_waiter;
    thread_ptr_t link_worker;
    bool link_worker_running;
    bool link_pending;
    bool link_down_pending;
    bool carrier_on;
    u32 downlink_bps;
    u32 uplink_bps;
};

extern struct usb_driver cdc_ncm_driver;

int cdc_ncm_bind(struct cdc_ncm_ctx *ctx);

int cdc_ncm_rx_async_start(struct cdc_ncm_ctx *ctx);
void cdc_ncm_rx_async_stop(struct cdc_ncm_ctx *ctx);
int cdc_ncm_tx_async_start(struct cdc_ncm_ctx *ctx);
void cdc_ncm_tx_async_stop(struct cdc_ncm_ctx *ctx);
err_t cdc_ncm_tx_async_xmit(struct cdc_ncm_ctx *ctx, struct pbuf *p);
u16 cdc_ncm_tx_agg_clamp(struct cdc_ncm_ctx *ctx, u16 datagrams);
int cdc_ncm_tx_agg_set(struct cdc_ncm_ctx *ctx, u16 datagrams,
               bool auto_fallback);
int cdc_ncm_rx_fixup(struct cdc_ncm_ctx *ctx, u8 *buf, int len);
int cdc_ncm_rx_fixup16(struct cdc_ncm_ctx *ctx, u8 *buf, int len);
int cdc_ncm_rx_fixup32(struct cdc_ncm_ctx *ctx, u8 *buf, int len);
int cdc_ncm_fill_tx_frames(struct cdc_ncm_ctx *ctx, u8 *buf,
               int max_len, struct cdc_ncm_tx_slot **slots,
               int slot_count, int *used);
int cdc_ncm_fill_tx_frame16(struct cdc_ncm_ctx *ctx, u8 *buf,
                int max_len, struct pbuf *p);
int cdc_ncm_fill_tx_frames16(struct cdc_ncm_ctx *ctx, u8 *buf,
                 int max_len, struct cdc_ncm_tx_slot **slots,
                 int slot_count, int *used);
int cdc_ncm_fill_tx_frames32(struct cdc_ncm_ctx *ctx, u8 *buf,
                 int max_len, struct cdc_ncm_tx_slot **slots,
                 int slot_count, int *used);
int cdc_ncm_fill_tx_pbufs(struct cdc_ncm_ctx *ctx, u8 *buf,
              int max_len, struct cdc_ncm_tx_frame **frames,
              int frame_count, int *used);
int cdc_ncm_fill_tx_pbufs16(struct cdc_ncm_ctx *ctx, u8 *buf,
                int max_len, struct cdc_ncm_tx_frame **frames,
                int frame_count, int *used);
int cdc_ncm_fill_tx_pbufs32(struct cdc_ncm_ctx *ctx, u8 *buf,
                int max_len, struct cdc_ncm_tx_frame **frames,
                int frame_count, int *used);

int cdc_ncm_netif_register(struct cdc_ncm_ctx *ctx);
void cdc_ncm_netif_unregister(struct cdc_ncm_ctx *ctx);

void cdc_ncm_stats_add(struct cdc_ncm_ctx *ctx);
void cdc_ncm_stats_remove(struct cdc_ncm_ctx *ctx);
#if LWIP_IPV6
int cdc_ncm_netif_set_ipv6(struct netif *netif, const ip6_addr_t *addr,
               int prefix_len);
int cdc_ncm_netif_clear_ipv6(struct netif *netif);
#else
static inline int cdc_ncm_netif_set_ipv6(struct netif *netif,
                     const void *addr, int prefix_len)
{
    (void)netif;
    (void)addr;
    (void)prefix_len;
    return -EOPNOTSUPP;
}

static inline int cdc_ncm_netif_clear_ipv6(struct netif *netif)
{
    (void)netif;
    return -EOPNOTSUPP;
}
#endif
void cdc_ncm_ra_attach(struct cdc_ncm_ctx *ctx);
void cdc_ncm_ra_detach(struct cdc_ncm_ctx *ctx);
const char *cdc_ncm_stage_name(enum cdc_ncm_stage stage);
const char *cdc_ncm_quirk_name(u32 quirk);
const char *cdc_ncm_ntb_format_name(enum cdc_ncm_ntb_format format);
const char *cdc_ncm_io_state_name(enum cdc_ncm_io_state state);

static inline int cdc_ncm_dpe_max(struct cdc_ncm_ctx *ctx)
{
    return ctx->is_ntb16 ? CDC_NCM_NDP16_DPE_MAX : CDC_NCM_NDP32_DPE_MAX;
}

static inline u32 cdc_ncm_align(u32 value, u32 alignment)
{
    if (alignment <= 1)
        return value;

    return ((value + alignment - 1) / alignment) * alignment;
}

static inline bool cdc_ncm_is_zero_mac(const u8 *mac)
{
    int i;

    for (i = 0; i < 6; i++) {
        if (mac[i])
            return false;
    }

    return true;
}

#endif /* CDC_NCM_HOST_PRIV_H */
