/**
 * @file im_wifi_atbm6031.c
 * @brief ATBM6031 vendor adaptation layer — bridges the ATBM vendor SDK to
 *        the proj im_wireless_ops_t interface.
 *
 * This file implements:
 *  - im_wireless_ops_get()    → fully populated ops table
 *  - im_wifi_atbm6031_drv_init()    → power-on → SDIO enum → HW init → probe
 *  - im_wifi_atbm6031_drv_deinit()  → SDIO deinit → power-off → GPIO release
 *  - All 11 wireless_ops function pointers
 *  - Event callback registration
 *
 * Ported from fpga_test/opensource/freertos/devices/wireless/atbm/atbm_device.c
 */
#include "devices/wireless/im_wireless.h"
#include "devices/wireless/im_wireless_device.h"
#include "im_msc_device.h"
#include "im_config.h"
#include "im_log.h"

#include <string.h>

/* --------------------------------------------------------------------------
 *  ATBM vendor SDK includes
 * -------------------------------------------------------------------------- */
#include "atbm_hal.h"
#include "atbm_wifi_driver_api.h"
#include "atbm_os_sdio.h"

#include "lwip/netif.h"
#include "lwip/tcpip.h"

#if defined(CONFIG_WIRELESS_ATBM6031_BLE)
#include "im_ble_atbm6031.h"
#endif

/* --------------------------------------------------------------------------
 *  Version and identification
 * -------------------------------------------------------------------------- */

#define ATBM_SDIO_WIFI_LIB_VERSION  "wifi4-5783bbb"

/* --------------------------------------------------------------------------
 *  External symbols from the ATBM vendor SDK
 * -------------------------------------------------------------------------- */

extern struct atbmwifi_common g_hw_prv;
extern int atbm_wifi_get_rssi_avg(void);
extern int atbm_wifi_hw_init(atbm_void);
extern int atbm_sdio_probe(struct atbm_sdio_func *func,
                           const struct atbm_sdio_device_id *id);

/* --------------------------------------------------------------------------
 *  Driver state
 * -------------------------------------------------------------------------- */

static int                g_wifi_init_done;
static im_msc_device_sdio_t s_sdio;             /* SDIO transport context */
static struct atbm_sdio_device_id g_atbm_dev_id; /* Device ID for probe */

/* --------------------------------------------------------------------------
 *  Callback registry (proj-side)
 * -------------------------------------------------------------------------- */

static im_wireless_driver_callback_t  s_driver_cb;

void driver_register_callback(im_wireless_driver_callback_t cb)
{
    s_driver_cb = cb;
}

im_wireless_driver_callback_t driver_get_callback(void)
{
    return s_driver_cb;
}

/* --------------------------------------------------------------------------
 *  Ops: get_init_status
 * -------------------------------------------------------------------------- */

static int atbm_get_init_status(void)
{
    return g_wifi_init_done;
}

/* --------------------------------------------------------------------------
 *  Ops: get_rssi
 * -------------------------------------------------------------------------- */

static int atbm_get_rssi(void)
{
    return atbm_wifi_get_rssi_avg();
}

/* --------------------------------------------------------------------------
 *  Ops: get_link_info
 * -------------------------------------------------------------------------- */

static error_code_t atbm_get_link_info(void)
{
    ATBM_WLAN_CONNECTION_INFO link_info;
    int ret;

    if (!g_wifi_init_done) {
        return IM_ERR_NOT_READY;
    }

    atbm_memset(&link_info, 0, sizeof(link_info));
    ret = atbm_wifi_get_connected_info(&link_info);
    if (ret < 0) {
        IM_LOGE("[atbm] get link info failed: %d", ret);
        return IM_ERR_HARDWARE;
    }

    IM_LOGI("[atbm] link info: phy_rate=%d.%d Mbps, channel=%d, rssi=%d dBm",
            link_info.Phy_rate / 2,
            (link_info.Phy_rate & 1) ? 5 : 0,
            link_info.channel,
            link_info.Rssi);

    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: mode_set
 * -------------------------------------------------------------------------- */

static error_code_t atbm_mode_set(im_wireless_mode_t mode)
{
    if (!g_wifi_init_done) {
        IM_LOGI("[atbm] WIFI DRIVER VER: %s", ATBM_SDIO_WIFI_LIB_VERSION);
        atbm_wifi_hw_init();
    }

    if (!g_wifi_init_done) {
        IM_LOGE("[atbm] wifi is not init done");
        return IM_ERR_NOT_READY;
    }

    if ((mode < 0) || (mode > 1)) {
        IM_LOGE("[atbm] set mode %d failed", (int)mode);
        return IM_ERR_INVALID_PARAM;
    }

    atbm_wifi_on((int)mode);
    IM_LOGI("[atbm] set wifi mode %d succeed", (int)mode);
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: scan
 * -------------------------------------------------------------------------- */

static error_code_t atbm_scan(void)
{
    struct atbmwifi_vif *priv = g_hw_prv.vif_list[0];

    atbm_wifi_on(ATBM_WIFI_STA_MODE);
    if (atbmwifi_scan_process(priv)) {
        IM_LOGE("[atbm] wifi scan failed");
        return IM_ERR_HARDWARE;
    }
    IM_LOGI("[atbm] wifi scan succeed");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: scan_result_report
 * -------------------------------------------------------------------------- */

static void atbm_scan_results_report(void)
{
    int i;
    struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, 0);
    int ap_count = priv->scan_ret.len;
    struct atbmwifi_scan_result_info *info = priv->scan_ret.info;

    IM_LOGI("[atbm] ap count(%d)", ap_count);
    for (i = 0; i < ap_count; i++) {
        IM_LOGI("[atbm] %-20s  " MACSTR "  %-8d  %-8d",
                info->ssid,
                MAC2STR(info->BSSID),
                (int)info->channel,
                (int)info->rssi);
        info++;
    }
}

/* --------------------------------------------------------------------------
 *  Ops: get_scan_info
 * -------------------------------------------------------------------------- */

static int atbm_get_scan_info(im_wireless_scan_result_t *out_info,
                              int max_ap_count)
{
    int i;
    struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, 0);
    int ap_count = priv->scan_ret.len;
    struct atbmwifi_scan_result_info *info = priv->scan_ret.info;

    if (ap_count > max_ap_count) {
        ap_count = max_ap_count;
    }

    for (i = 0; i < ap_count; i++) {
        size_t cp_len = sizeof(out_info[i].ssid) < sizeof(info->ssid) ?
                        sizeof(out_info[i].ssid) : sizeof(info->ssid);
        memcpy(out_info[i].ssid, info->ssid, cp_len);
        memcpy(out_info[i].bssid, info->BSSID, sizeof(info->BSSID));
        out_info[i].channel = (uint8_t)info->channel;
        out_info[i].rssi    = (int8_t)info->rssi;
        info++;
    }

    return ap_count;
}

/* --------------------------------------------------------------------------
 *  Ops: join_ap
 * -------------------------------------------------------------------------- */

static error_code_t atbm_join_ap(const char *ssid,
                                 const char *pwd,
                                 int channel)
{
    if (!g_wifi_init_done) {
        IM_LOGE("[atbm] wifi is not init done");
        return IM_ERR_NOT_READY;
    }

    IM_LOGI("[atbm] atbm6031 join...");
    atbm_wifi_on(ATBM_WIFI_STA_MODE);

    if ((channel >= 1) && (channel <= 14)) {
        IM_LOGI("[atbm] set channel: %d", channel);
    }

    /* atbm_wifi_sta_join_ap takes char*, but won't modify. */
    if (atbm_wifi_sta_join_ap((char *)ssid, NULL, 0, 0, (char *)pwd)) {
        return IM_ERR_HARDWARE;
    }
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: disconnect
 * -------------------------------------------------------------------------- */

static error_code_t atbm_disconnect(void)
{
    if (!g_wifi_init_done) {
        IM_LOGE("[atbm] wifi is not init done");
        return IM_ERR_NOT_READY;
    }

    atbm_wifi_sta_disjoin_ap();
    IM_LOGI("[atbm] wifi disconnect succeed");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: start_ap
 * -------------------------------------------------------------------------- */

static error_code_t atbm_ap_start(const im_wireless_ap_config_t *config)
{
    const char *ssid;
    const char *pwd;
    int ssidlen = 0;
    int pwd_len = 0;
    ATBM_SECURITY_TYPE key_mgmt = ATBM_KEY_NONE;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((config->vendor_elements_len > 0U) ||
        (config->assocresp_elements_len > 0U)) {
        IM_LOGE("[atbm] AP custom IE is not supported");
        return IM_ERR_UNSUPPORTED;
    }
    if (!g_wifi_init_done) {
        IM_LOGE("[atbm] wifi is not init done");
        return IM_ERR_NOT_READY;
    }

    ssid = config->ssid;
    pwd = config->pwd;
    if (ssid != NULL) {
        ssidlen = (int)strlen(ssid);
    }
    if ((pwd != NULL) && (pwd[0] != '\0')) {
        pwd_len = (int)strlen(pwd);
        key_mgmt = ATBM_KEY_WPA2;
    }

    atbm_wifi_on(ATBM_WIFI_AP_MODE);

    /* Vendor's ssidBcst is inverted: 0 = broadcast, 1 = hide. */
    wifi_StartAP_vif(1, (atbm_uint8 *)ssid, ssidlen,
                     (atbm_uint8 *)pwd, pwd_len,
                     config->channel, key_mgmt, (ATBM_BOOL)config->hidden);
    IM_LOGI("[atbm] start ap mode ......");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: stop_ap
 * -------------------------------------------------------------------------- */

static error_code_t atbm_ap_stop(void)
{
    if (!g_wifi_init_done) {
        IM_LOGE("[atbm] wifi is not init done");
        return IM_ERR_NOT_READY;
    }

    atbm_wifi_off(ATBM_WIFI_AP_MODE);
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Forward declarations for drv_init / drv_deinit (defined after ops table)
 * -------------------------------------------------------------------------- */

extern error_code_t im_wifi_atbm6031_drv_init(void);
static error_code_t im_wifi_atbm6031_drv_deinit(void);

/* --------------------------------------------------------------------------
 *  Ops: netif_get
 * -------------------------------------------------------------------------- */

/**
 * @brief Return the vendor-owned lwIP netif once the STA interface is up.
 *
 * The ATBM stack registers its lwIP netifs during Atbmwifi_halEntry() with
 * the name "w%d" (w0 = STA, w1 = AP).  The adapter adopts the STA netif, so
 * locate it by name in the live netif list rather than reaching into vendor
 * internals.
 *
 * @return Pointer to the STA netif, or NULL when it has not been added yet.
 */
static struct netif *atbm_netif_get(void)
{
    struct netif *netif;
    struct netif *found = NULL;

    LOCK_TCPIP_CORE();
    NETIF_FOREACH(netif) {
        if ((netif->name[0] == 'w') && (netif->name[1] == '0')) {
            found = netif;
            break;
        }
    }
    UNLOCK_TCPIP_CORE();

    return found;
}

/* --------------------------------------------------------------------------
 *  Ops table
 * -------------------------------------------------------------------------- */

static struct im_wireless_ops atbm_wireless_ops = {
    .get_init_status    = atbm_get_init_status,
    .get_rssi           = atbm_get_rssi,
    .get_link_info      = atbm_get_link_info,
    .mode_set           = atbm_mode_set,
    .scan               = atbm_scan,
    .scan_result_report = atbm_scan_results_report,
    .get_scan_info      = atbm_get_scan_info,
    .join_ap            = atbm_join_ap,
    .disconnect         = atbm_disconnect,
    .start_ap           = atbm_ap_start,
    .stop_ap            = atbm_ap_stop,
    .register_callback  = driver_register_callback,
    .drv_init           = im_wifi_atbm6031_drv_init,
    .drv_deinit         = im_wifi_atbm6031_drv_deinit,
    .netif_get          = atbm_netif_get,
};

const struct im_wireless_ops *im_wireless_ops_get(void)
{
    return &atbm_wireless_ops;
}

/* --------------------------------------------------------------------------
 *  SDIO device registration
 * -------------------------------------------------------------------------- */

static int atbm_sdio_device_register_init(void)
{
    int ret;

    /* 1. Power on the device. */
    ret = (int)im_wireless_power_on();
    if (ret != 0) {
        IM_LOGE("[atbm] power on failed ret=%d", ret);
        return ret;
    }

    /* 2. Bind the vendor transport to the board's registered MSC device. */
    s_sdio.bus_number = CONFIG_WIRELESS_ATBM6031_BUSNUM;
    ret = (int)im_msc_device_sdio_init(&s_sdio);
    if (ret != 0) {
        IM_LOGE("[atbm] SDIO init failed ret=%d", ret);
        return ret;
    }

    /* 3. Hardware init. */
    atbm_wifi_hw_init();

    /* 4. SDIO probe — let the vendor code take over func1. */
    ret = atbm_sdio_probe(s_sdio.func1, &g_atbm_dev_id);
    if (ret != 0) {
        IM_LOGE("[atbm] wifi init fail!");
        g_wifi_init_done = 0;
        return -1;
    }
    g_wifi_init_done = 1;

    IM_LOGI("[atbm] found Device (SDIO WiFi atbm6031)");
    return 0;
}

/* --------------------------------------------------------------------------
 *  Main init entry point
 * -------------------------------------------------------------------------- */

error_code_t im_wifi_atbm6031_drv_init(void)
{
    int ret;
    
    /* Register SDIO device and probe the vendor driver. */
    ret = atbm_sdio_device_register_init();
    if (ret != 0) {
        IM_LOGE("[atbm] register device failed ret=%d", ret);
        return IM_ERR_HARDWARE;
    }

#if defined(CONFIG_WIRELESS_ATBM6031_BLE)
    /* The SDIO transport and combo firmware are up, so the BLE host can
     * reach the controller through the same vendor HCI channel. */
    ret = (int)im_ble_atbm6031_register();
    if (ret != (int)IM_OK) {
        IM_LOGE("[atbm] BLE backend registration failed: %d", ret);
    }
#endif

    IM_LOGI("[atbm] ATBM6031 driver init done");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  drv_deinit
 * -------------------------------------------------------------------------- */

/**
 * @brief Deinitialize the ATBM6031 driver.
 *
 * Releases SDIO transport, powers off the chip, and resets all
 * driver-internal state.
 *
 * @return IM_OK on success, otherwise an error code.
 */
static error_code_t im_wifi_atbm6031_drv_deinit(void)
{
    if (!g_wifi_init_done) {
        return IM_OK;
    }

    /* Release SDIO transport. */
    im_msc_device_sdio_deinit(&s_sdio);

    /* Power off and release GPIOs. */
    im_wireless_power_off();
    im_wireless_power_deinit();

    /* Reset driver state. */
    s_driver_cb = NULL;
    g_wifi_init_done = 0;

    IM_LOGI("[atbm] ATBM6031 driver deinit complete");
    return IM_OK;
}
