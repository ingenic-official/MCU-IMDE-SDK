/**
 * @file im_net_ble_wifi_prov.h
 * @brief BLE provisioning channel: Wi-Fi credentials sent by the phone.
 */
#ifndef IM_NET_BLE_WIFI_PROV_H
#define IM_NET_BLE_WIFI_PROV_H

#include "cJSON.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Handle the credentials command (cmd 0x0101)
 *
 * Called by the protocol dispatcher on its worker thread, never on the BLE
 * host task, so the file write and the Wi-Fi reconnection below do not stall
 * the radio stack.
 *
 * @param req  Parsed request body, NULL when the frame body is empty. Read-only
 *             and valid only for the duration of the call; copy anything that
 *             must outlive it.
 * @param resp Empty response object owned by the dispatcher. Add response
 *             fields (typically "status"); do not delete it or its children,
 *             and do not add "code" (the dispatcher writes it from the return
 *             value).
 * @return IM_OK or an error_code_t; the dispatcher writes "code" and, when the
 *         handler did not supply one, a default "msg".
 */
error_code_t im_net_ble_wifi_prov_handle_set_credentials(const cJSON *req,
                                                         cJSON *resp);

/**
 * @brief Subscribe to the Wi-Fi result callback that answers the command
 *
 * The credentials command itself is dispatched by im_net_ble_proto.c; this only
 * wires the asynchronous outcome notification sent afterwards, which reports
 * "connected", "failed", "timeout" or "cancelled".
 *
 * Idempotent: the Wi-Fi service de-duplicates the callback.
 *
 * @return IM_OK on success; the Wi-Fi service's error code otherwise
 *         (IM_ERR_NO_MEMORY when its subscriber table is full)
 */
error_code_t im_net_ble_wifi_prov_init(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_BLE_WIFI_PROV_H */
