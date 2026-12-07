#include "im_net_ble_wifi_prov.h"

#include <stdbool.h>
#include <string.h>

#include "cJSON.h"
#include "im_net_ble_proto.h"
#include "im_log.h"
#include "im_net_wifi_config.h"
#include "im_net_wifi_service.h"
#include "os/mutex.h"

/* The Wi-Fi configuration is the authority on what a profile can hold, so the
 * payload limits are its capacities minus the terminating NUL. Two modules
 * cannot then disagree about what fits. */
#define IM_NET_BLE_WIFI_PROV_SSID_MAX_BYTES (IM_NET_WIFI_SSID_MAX_LEN - 1)
#define IM_NET_BLE_WIFI_PROV_PWD_MAX_BYTES (IM_NET_WIFI_PWD_MAX_LEN - 1)

#define IM_NET_BLE_WIFI_PROV_CMD \
    IM_NET_BLE_PROTO_CMD_WIFI_PROV_SET_CREDENTIALS

static char g_net_ble_wifi_prov_ssid[IM_NET_WIFI_SSID_MAX_LEN];
static char g_net_ble_wifi_prov_pwd[IM_NET_WIFI_PWD_MAX_LEN];
static bool g_net_ble_wifi_prov_connecting;
static DEFINE_MUTEX(g_net_ble_wifi_prov_lock);

static void im_net_ble_wifi_prov_connecting_set(bool connecting)
{
    os_mutex_lock(&g_net_ble_wifi_prov_lock);
    g_net_ble_wifi_prov_connecting = connecting;
    os_mutex_unlock(&g_net_ble_wifi_prov_lock);
}

static bool im_net_ble_wifi_prov_connecting_take(void)
{
    bool taken;

    os_mutex_lock(&g_net_ble_wifi_prov_lock);
    taken = g_net_ble_wifi_prov_connecting;
    g_net_ble_wifi_prov_connecting = false;
    os_mutex_unlock(&g_net_ble_wifi_prov_lock);

    return taken;
}

static void im_net_ble_wifi_prov_resp_status(cJSON *resp,
                                             const char *status)
{
    cJSON_AddStringToObject(resp, "status", status);
}

static error_code_t im_net_ble_wifi_prov_reject(cJSON *resp,
                                                const char *msg)
{
    im_net_ble_wifi_prov_resp_status(resp, "invalid");
    cJSON_AddStringToObject(resp, "msg", msg);
    return IM_ERR_INVALID_PARAM;
}

/* Request: {"ssid":"<1..32 bytes>","pwd":"<0..63 bytes, optional>"} */
error_code_t im_net_ble_wifi_prov_handle_set_credentials(const cJSON *req,
                                                         cJSON *resp)
{
    const cJSON *ssid;
    const cJSON *pwd;
    size_t ssid_len;
    size_t pwd_len = 0;
    error_code_t ret;

    if (req == NULL) {
        return im_net_ble_wifi_prov_reject(resp, "missing_body");
    }

    ssid = cJSON_GetObjectItemCaseSensitive(req, "ssid");
    if (!cJSON_IsString(ssid) || ssid->valuestring == NULL) {
        return im_net_ble_wifi_prov_reject(resp, "invalid_ssid");
    }

    ssid_len = strlen(ssid->valuestring);
    if (ssid_len == 0U ||
        ssid_len > IM_NET_BLE_WIFI_PROV_SSID_MAX_BYTES) {
        return im_net_ble_wifi_prov_reject(resp, "invalid_ssid");
    }

    pwd = cJSON_GetObjectItemCaseSensitive(req, "pwd");
    if (pwd != NULL) {
        if (!cJSON_IsString(pwd) || pwd->valuestring == NULL) {
            return im_net_ble_wifi_prov_reject(resp, "invalid_pwd");
        }

        pwd_len = strlen(pwd->valuestring);
        if (pwd_len > IM_NET_BLE_WIFI_PROV_PWD_MAX_BYTES) {
            return im_net_ble_wifi_prov_reject(resp, "invalid_pwd");
        }
    }

    /* Only this handler writes these buffers, but the copy must finish before
     * the Wi-Fi service can look at them. */
    memcpy(g_net_ble_wifi_prov_ssid, ssid->valuestring, ssid_len);
    g_net_ble_wifi_prov_ssid[ssid_len] = '\0';
    memset(g_net_ble_wifi_prov_pwd, 0, sizeof(g_net_ble_wifi_prov_pwd));
    if (pwd_len > 0U) {
        memcpy(g_net_ble_wifi_prov_pwd, pwd->valuestring, pwd_len);
    }

    IM_LOGI("ble provisioning ssid:%s", g_net_ble_wifi_prov_ssid);
    im_net_ble_wifi_prov_connecting_set(true);

    ret = im_net_wifi_set_profile(g_net_ble_wifi_prov_ssid,
                                  g_net_ble_wifi_prov_pwd);
    if (ret == IM_OK) {
        ret = im_net_wifi_set_enabled(true);
    }
    if (ret == IM_OK) {
        ret = im_net_wifi_save_config();
    }
    if (ret == IM_OK) {
        ret = im_net_wifi_service_reconnect();
    }
    if (ret != IM_OK) {
        IM_LOGE("ble provisioning: Wi-Fi setup failed ret=%d", (int)ret);
        im_net_ble_wifi_prov_connecting_set(false);
        im_net_ble_wifi_prov_resp_status(resp, "failed");
        return IM_ERR_UNKNOWN;
    }

    im_net_ble_wifi_prov_resp_status(resp, "accepted");
    return IM_OK;
}

/* The outcome of the attempt the credentials command started arrives through
 * the Wi-Fi service's result subscription, and each cause is reported to the
 * phone as its own status: the phone can tell a rejected password ("failed")
 * apart from an access point that never answered ("timeout") and from the
 * attempt being abandoned locally ("cancelled"). Failures of attempts this
 * module did not start -- the automatic reconnection -- are not its answer to
 * give, so the wait flag gates every notification. */
static void im_net_ble_wifi_result_cb(im_net_wifi_connect_result_t result)
{
    error_code_t code;
    const char *status;
    const char *msg;

    if (!im_net_ble_wifi_prov_connecting_take()) {
        return;
    }

    switch (result) {
    case IM_NET_WIFI_CONNECT_RESULT_CONNECTED:
        code = IM_OK;
        status = "connected";
        msg = "ok";
        break;

    case IM_NET_WIFI_CONNECT_RESULT_TIMEOUT:
        code = IM_ERR_TIMEOUT;
        status = "timeout";
        msg = "failed";
        break;

    case IM_NET_WIFI_CONNECT_RESULT_CANCELLED:
        code = IM_ERR_INVALID_STATE;
        status = "cancelled";
        msg = "cancelled";
        break;

    case IM_NET_WIFI_CONNECT_RESULT_FAILED:
    default:
        code = IM_ERR_UNKNOWN;
        status = "failed";
        msg = "failed";
        break;
    }

    IM_LOGI("ble provisioning wifi result:%s", status);
    (void)im_net_ble_proto_notify_status(IM_NET_BLE_WIFI_PROV_CMD,
                                         IM_NET_BLE_PROTO_VERSION, code, msg,
                                         status);
}

error_code_t im_net_ble_wifi_prov_init(void)
{
    error_code_t ret;

    ret = im_net_wifi_service_subscribe_result(im_net_ble_wifi_result_cb);
    if (ret != IM_OK) {
        IM_LOGE("subscribe wifi connect result failed: %d", (int)ret);
    }

    return ret;
}

