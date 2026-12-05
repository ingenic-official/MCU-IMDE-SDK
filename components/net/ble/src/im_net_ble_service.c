#include "im_net_ble_service.h"

#include "im_ble.h"
#include "im_net_ble_config.h"
#include "im_net_ble_proto.h"
#include "im_log.h"

#ifdef CONFIG_NET_BLE_WIFI_PROV
#include "im_net_ble_wifi_prov.h"
#endif

/* Set only once every step of im_net_ble_service_init() succeeded; a failed
 * init leaves it clear so the call can be retried. */
static bool g_net_ble_initialized;

error_code_t im_net_ble_set_enabled(bool enable)
{
    im_net_ble_config_t config;
    error_code_t ret;

    if (!g_net_ble_initialized) {
        return IM_ERR_NOT_READY;
    }

    ret = enable ? im_ble_peripheral_start() : im_ble_peripheral_stop();
    if (ret != IM_OK) {
        IM_LOGE("ble peripheral %s failed: %d", enable ? "start" : "stop",
                (int)ret);
        return ret;
    }

    if (im_net_ble_get_config(&config) != IM_OK) {
        IM_LOGE("read ble config failed, enable=%d not persisted",
                (int)enable);
        return IM_ERR_IO;
    }

    /* Persist only after the radio accepted the change, and only when the
     * value actually differs: a boot-time enable must not rewrite the file. */
    if (config.ble_enable == enable) {
        return IM_OK;
    }

    /* update() is RAM only; save() is what makes the choice survive a reboot. */
    config.ble_enable = enable;
    if (im_net_ble_update_config(&config) != IM_OK) {
        IM_LOGE("update ble config failed, enable=%d not persisted",
                (int)enable);
        return IM_ERR_IO;
    }

    if (im_net_ble_save_config() != IM_OK) {
        IM_LOGE("save ble config failed, enable=%d not persisted",
                (int)enable);
        return IM_ERR_IO;
    }

    return IM_OK;
}

error_code_t im_net_ble_service_init(void)
{
    im_net_ble_config_t config;
    error_code_t ret;

    if (g_net_ble_initialized) {
        return IM_OK;
    }

    if (im_net_ble_config_init(NULL) != IM_OK) {
        IM_LOGE("init BLE config failed");
        return IM_ERR_IO;
    }

#ifdef CONFIG_NET_BLE_WIFI_PROV
    /* The only part of this package that needs the Wi-Fi service. */
    ret = im_net_ble_wifi_prov_init();
    if (ret != IM_OK) {
        IM_LOGE("init BLE provisioning command failed: %d", (int)ret);
        return ret;
    }
#else
    IM_LOGI("BLE provisioning is not built in");
#endif

    /* The callback only queues; the worker is what parses, runs the handler
     * (file I/O, Wi-Fi reconnection) and replies, keeping the BLE host task
     * free. Start it before the callback can be reached. */
    ret = im_net_ble_proto_init();
    if (ret != IM_OK) {
        IM_LOGE("start BLE protocol worker failed: %d", (int)ret);
        return ret;
    }

    /* Handlers are compiled in, so this only wires the receive path; with no
     * handler for a command the dispatcher still answers "unknown_cmd". */
    ret = im_ble_prov_register_write_cb(im_net_ble_proto_handle_write);
    if (ret != IM_OK) {
        IM_LOGE("install ble proto write callback failed");
        return ret;
    }

    if (im_net_ble_get_config(&config) != IM_OK) {
        IM_LOGE("read BLE config failed");
        return IM_ERR_IO;
    }

    if (config.ble_enable) {
        ret = im_ble_peripheral_start();
        if (ret != IM_OK) {
            IM_LOGE("ble peripheral start failed: %d", (int)ret);
            return ret;
        }
    }

    g_net_ble_initialized = true;

    return IM_OK;
}
