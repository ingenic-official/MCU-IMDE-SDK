/**
 * @file im_ble_atbm6031.c
 * @brief ATBM6031 BLE backend: NimBLE host on the vendor combo stack.
 *
 * Unlike the SKW6621 (whose NimBLE host ships as a precompiled library), the
 * ATBM6031 BLE host is built from source in ble_host/nimble_v42.  This file
 * therefore owns the whole bring-up:
 *
 *  - initialise the NimBLE host (nimble_port_init()),
 *  - publish the JZ provisioning GATT service (the same service the SKW6621
 *    and other JZ BLE backends expose),
 *  - run the host task (nimble_port_run()) on a thread of its own,
 *  - drive advertising / connection state.
 *
 * The HCI transport is the vendor's ioctl HIF
 * (ble_host/nimble_v42/nimble/transport/ioctl/ble_hci_hif.c): host-to-controller
 * packets are handed to atbm_ble_dev_tx(), and controller events arrive
 * through atbm_ble_dev_rx() -> ble_msg_func().  Both directions use the SDIO
 * channel the WiFi driver brought up, which is why BLE and WiFi share this
 * transport and why im_ble_atbm6031_register() is called at the end of
 * im_wifi_atbm6031_drv_init().
 */

#include "im_ble.h"
#include "im_ble_atbm6031.h"

#include "im_log.h"

#include "atbm_os_thread.h"

#include "host/ble_att.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_hs_adv.h"
#include "host/ble_hs_id.h"
#include "host/ble_hs_mbuf.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/nimble_npl.h"
#include "nimble/nimble_port.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include <stddef.h>
#include <string.h>

/* --------------------------------------------------------------------------
 *  Provisioning service
 *
 *  The 16 bytes are those encoded in IM_BLE_PROV_SERVICE_UUID
 *  (4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E), in NimBLE's little-endian
 *  BLE_UUID128_INIT() byte order.
 * -------------------------------------------------------------------------- */

#define ATBM_BLE_PROV_BUF_MAX 512

/* BLE host thread priority, in the proj os_priority_id numbering. */
#define ATBM_BLE_HOST_PRIO OS_priority_high

static const ble_uuid128_t s_prov_svc_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x5a, 0x4a);
static const ble_uuid128_t s_prov_rx_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x5a, 0x4a);
static const ble_uuid128_t s_prov_tx_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x5a, 0x4a);

/* --------------------------------------------------------------------------
 *  Driver state and concurrency model
 *
 *  Two execution contexts touch this module:
 *
 *   - the NimBLE host task, which runs nimble_port_run() and therefore the
 *     GAP event callbacks, the sync/reset callbacks, the GATT access callback
 *     and the GATT registration callback;
 *   - any application task calling the im_ble_* API (peripheral start/stop,
 *     provisioning notify).
 *
 *  Advertising and connection state belongs to the host task.  Application
 *  calls only latch the desired state in s_enabled and queue a reconciling
 *  event, so every ble_gap_* call and every write to s_adv_started,
 *  s_conn_handle and s_notify_enabled happens in that one context.  The
 *  provisioning payload is the only buffer both contexts touch, so it is
 *  guarded by s_payload_lock.  s_port_up, s_initialized, s_tx_handle and
 *  s_own_addr_type are written once during atbm_ble_init()/registration,
 *  before the host task is useful, and are read-only afterwards.
 * -------------------------------------------------------------------------- */

static int s_port_up;              /* nimble_port_init() ran; never reset. */
static volatile int s_initialized; /* Full init succeeded; gates the API. */
static volatile int s_enabled;     /* Desired state; written by any task. */
static int s_adv_started;          /* Host task only. */
static int s_notify_enabled;       /* Host task only. */

static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE; /* Host task only. */
static uint16_t s_tx_handle;       /* Value handle; set from register cb. */
static uint8_t s_own_addr_type;

/** Last value advertised on the TX characteristic, replayed on read. */
static uint8_t s_last_notify[ATBM_BLE_PROV_BUF_MAX] = "invalid";
static uint16_t s_last_notify_len = sizeof("invalid") - 1U;

/* Initialised by atbm_ble_init(); only used once s_initialized is set. */
static struct ble_npl_mutex s_payload_lock;

static void atbm_ble_kick_host(void);

/* --------------------------------------------------------------------------
 *  GATT access
 * -------------------------------------------------------------------------- */

static int atbm_ble_prov_access(uint16_t conn_handle, uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    uint8_t data[ATBM_BLE_PROV_BUF_MAX];
    uint16_t len = 0;
    int rc;

    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    if (ble_uuid_cmp(ctxt->chr->uuid, &s_prov_rx_uuid.u) == 0) {
        if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
            return BLE_ATT_ERR_UNLIKELY;
        }

        rc = ble_hs_mbuf_to_flat(ctxt->om, data, sizeof(data), &len);
        if (rc != 0) {
            return BLE_ATT_ERR_UNLIKELY;
        }

        im_ble_prov_write_received(data, len);
        return 0;
    }

    if (ble_uuid_cmp(ctxt->chr->uuid, &s_prov_tx_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
            (void)ble_npl_mutex_pend(&s_payload_lock, BLE_NPL_TIME_FOREVER);
            len = s_last_notify_len;
            memcpy(data, s_last_notify, len);
            (void)ble_npl_mutex_release(&s_payload_lock);

            rc = os_mbuf_append(ctxt->om, data, len);
            return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        return 0;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_chr_def s_prov_chrs[] = {
    {
        .uuid = &s_prov_rx_uuid.u,
        .access_cb = atbm_ble_prov_access,
        .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
    },
    {
        .uuid = &s_prov_tx_uuid.u,
        .access_cb = atbm_ble_prov_access,
        .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
    },
    { 0 },
};

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_prov_svc_uuid.u,
        .characteristics = s_prov_chrs,
    },
    { 0 },
};

/* NimBLE fills in the characteristic value handles when the GATT database is
 * built (ble_gatts_start(), i.e. from ble_hs_start() on the host task), so the
 * TX handle needed by atbm_ble_prov_notify() is captured here. */
static void atbm_ble_gatts_register(struct ble_gatt_register_ctxt *ctxt,
                                    void *arg)
{
    (void)arg;

    if (ctxt->op == BLE_GATT_REGISTER_OP_CHR) {
        if (ble_uuid_cmp(ctxt->chr.chr_def->uuid, &s_prov_tx_uuid.u) == 0) {
            s_tx_handle = ctxt->chr.val_handle;
        }
    }
}

/* --------------------------------------------------------------------------
 *  GAP
 * -------------------------------------------------------------------------- */

static int atbm_ble_gap_event(struct ble_gap_event *event, void *arg);

static int atbm_ble_adv_start(void)
{
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    struct ble_hs_adv_fields rsp_fields;
    int rc;

    if (!s_initialized || !s_enabled || !ble_hs_synced()) {
        return 0;
    }
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        return 0;
    }
    if (s_adv_started) {
        return 0;
    }

    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (const uint8_t *)IM_BLE_DEVICE_NAME;
    fields.name_len = (uint8_t)strlen(IM_BLE_DEVICE_NAME);
    fields.name_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] set adv fields failed: %d", rc);
        return rc;
    }

    memset(&rsp_fields, 0, sizeof(rsp_fields));
    rsp_fields.uuids128 = &s_prov_svc_uuid;
    rsp_fields.num_uuids128 = 1;
    rsp_fields.uuids128_is_complete = 1;

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] set scan response failed: %d", rc);
        return rc;
    }

    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, atbm_ble_gap_event, NULL);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] adv start failed: %d", rc);
        return rc;
    }

    s_adv_started = 1;
    IM_LOGI("[atbm6031-ble] advertising as %s", IM_BLE_DEVICE_NAME);
    return 0;
}

static void atbm_ble_reconcile(struct ble_npl_event *ev)
{
    (void)ev;

    if (s_enabled) {
        if ((s_conn_handle == BLE_HS_CONN_HANDLE_NONE) && !s_adv_started) {
            (void)atbm_ble_adv_start();
        }
        return;
    }

    if (s_adv_started) {
        ble_gap_adv_stop();
        s_adv_started = 0;
    }

    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    }

    s_notify_enabled = 0;
}

static struct ble_npl_event s_reconcile_ev;

static void atbm_ble_kick_host(void)
{
    /* Advertising and connection state belongs to the host task; queue a
     * reconciling event instead of touching ble_gap_* from the caller. */
    ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_reconcile_ev);
}

static int atbm_ble_gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_adv_started = 0;
            s_notify_enabled = 0;
            IM_LOGI("[atbm6031-ble] connected, handle=%u", s_conn_handle);
        } else if (s_enabled) {
            atbm_ble_adv_start();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        IM_LOGI("[atbm6031-ble] disconnected, reason=%d", event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_notify_enabled = 0;
        if (s_enabled) {
            atbm_ble_adv_start();
        }
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        s_notify_enabled = event->subscribe.cur_notify;
        IM_LOGI("[atbm6031-ble] notifications %s",
                s_notify_enabled ? "enabled" : "disabled");
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        s_adv_started = 0;
        if (s_enabled && (s_conn_handle == BLE_HS_CONN_HANDLE_NONE)) {
            atbm_ble_adv_start();
        }
        return 0;

    default:
        return 0;
    }
}

/* --------------------------------------------------------------------------
 *  NimBLE host callbacks
 * -------------------------------------------------------------------------- */

static void atbm_ble_on_reset(int reason)
{
    IM_LOGW("[atbm6031-ble] host reset, reason=%d", reason);
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_adv_started = 0;
    s_notify_enabled = 0;
}

static void atbm_ble_on_sync(void)
{
    int rc;

    rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] ensure addr failed: %d", rc);
        return;
    }

    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] infer addr type failed: %d", rc);
        return;
    }

    IM_LOGI("[atbm6031-ble] host synced");
    if (s_enabled) {
        atbm_ble_adv_start();
    }
}

static void atbm_ble_host_task(void *param)
{
    (void)param;

    nimble_port_run();
}

/* --------------------------------------------------------------------------
 *  Driver ops
 * -------------------------------------------------------------------------- */

static error_code_t atbm_ble_init(void)
{
    int rc;

    if (s_initialized) {
        return IM_OK;
    }

    /* The port may only be initialised once, but a failure after it (service
     * registration) cannot be retried: NimBLE has no unregister path and the
     * services may have been partially added.  Report that state instead of
     * letting the next call succeed with no GATT service registered. */
    if (s_port_up) {
        IM_LOGE("[atbm6031-ble] init previously failed after port init");
        return IM_ERR_INVALID_STATE;
    }

    if (ble_hs_cfg.reset_cb != NULL) {
        IM_LOGE("[atbm6031-ble] NimBLE host already initialised elsewhere");
        return IM_ERR_INVALID_STATE;
    }

    /* nimble_port_init() creates the event queue and the mempools, then calls
     * ble_hs_init(), which wires the host into the vendor ioctl HCI transport.
     * It must never run twice, so latch it right away. */
    nimble_port_init();

    ble_npl_mutex_init(&s_payload_lock);
    ble_npl_event_init(&s_reconcile_ev, atbm_ble_reconcile, NULL);
    s_port_up = 1;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] gatts count failed: %d", rc);
        return IM_ERR_HARDWARE;
    }

    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] gatts add failed: %d", rc);
        return IM_ERR_HARDWARE;
    }

    rc = ble_svc_gap_device_name_set(IM_BLE_DEVICE_NAME);
    if (rc != 0) {
        IM_LOGE("[atbm6031-ble] set device name failed: %d", rc);
    }

    ble_hs_cfg.reset_cb = atbm_ble_on_reset;
    ble_hs_cfg.sync_cb = atbm_ble_on_sync;
    ble_hs_cfg.gatts_register_cb = atbm_ble_gatts_register;

    /* Every fallible step is done: from the moment the host task runs, the
     * driver is fully initialised. */
    s_initialized = 1;

    if (atbm_createThread("ble_host", atbm_ble_host_task, NULL,
                          ATBM_BLE_HOST_PRIO) == NULL) {
        IM_LOGE("[atbm6031-ble] host thread create failed");
        s_initialized = 0;
        return IM_ERR_NO_MEMORY;
    }

    /* Kick the two-stage host start now that the host task is waiting on the
     * default event queue. */
    ble_hs_sched_start();

    IM_LOGI("[atbm6031-ble] NimBLE host started");
    return IM_OK;
}

static im_ble_state_t atbm_ble_state_get(void)
{
    return s_enabled ? IM_BLE_STATE_ENABLED : IM_BLE_STATE_DISABLED;
}

static error_code_t atbm_ble_peripheral_start(void)
{
    error_code_t ret;

    ret = atbm_ble_init();
    if (ret != IM_OK) {
        return ret;
    }

    s_enabled = 1;

    atbm_ble_kick_host();

    return IM_OK;
}

static error_code_t atbm_ble_peripheral_stop(void)
{
    if (!s_initialized) {
        return IM_OK;
    }

    s_enabled = 0;

    /* Advertising stop and connection termination belong to the host task. */
    atbm_ble_kick_host();

    return IM_OK;
}

/* The vendor port's nimble_port_run() has no clean stop path, so the host
 * task stays parked on the event queue until the device is powered off.
 * s_initialized is kept set: re-initialising NimBLE on top of a running host
 * would corrupt its state. */
static error_code_t atbm_ble_deinit(void)
{
    if (!s_initialized) {
        return IM_OK;
    }

    return atbm_ble_peripheral_stop();
}

static error_code_t atbm_ble_prov_notify(const uint8_t *data, uint16_t len)
{
    if ((data == NULL) || (len == 0U) || (len > sizeof(s_last_notify))) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Without a host there is no GATT service, so nothing could have been
     * read and there is no reader to race with; also keeps us off the payload
     * mutex until atbm_ble_init() has created it. */
    if (!s_initialized) {
        return IM_OK;
    }

    /* Stored for the GATT read replay; the access callback snapshots it under
     * the same lock. */
    (void)ble_npl_mutex_pend(&s_payload_lock, BLE_NPL_TIME_FOREVER);
    memcpy(s_last_notify, data, len);
    s_last_notify_len = len;
    (void)ble_npl_mutex_release(&s_payload_lock);

    /* Let the host read the new value and push it to every subscriber.  The
     * actual ATT send happens on the host task. */
    if ((s_tx_handle != 0U) && ble_hs_synced()) {
        ble_gatts_chr_updated(s_tx_handle);
    }

    return IM_OK;
}

static const im_ble_ops_t s_atbm6031_ble_ops = {
    .init = atbm_ble_init,
    .deinit = atbm_ble_deinit,
    .state_get = atbm_ble_state_get,
    .peripheral_start = atbm_ble_peripheral_start,
    .peripheral_stop = atbm_ble_peripheral_stop,
    .prov_notify = atbm_ble_prov_notify,
};

error_code_t im_ble_atbm6031_register(void)
{
    return im_ble_register_ops(&s_atbm6031_ble_ops);
}
