/**
 * @file im_ble.c
 * @brief Dispatch im_ble_* calls to the registered im_ble_ops_t backend.
 *
 * No BLE state is kept here: the backend owns the controller and the GATT
 * database. This file only validates arguments, forwards calls and holds the
 * provisioning write callback registered by the network service.
 */

#include "im_ble.h"

#include <stddef.h>

static const im_ble_ops_t *s_ble_ops;
static im_ble_prov_write_cb_t s_prov_write_cb;

error_code_t im_ble_register_ops(const im_ble_ops_t *ops)
{
    if (ops == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    s_ble_ops = ops;

    return IM_OK;
}

error_code_t im_ble_init(void)
{
    if ((s_ble_ops == NULL) || (s_ble_ops->init == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return s_ble_ops->init();
}

error_code_t im_ble_deinit(void)
{
    if ((s_ble_ops == NULL) || (s_ble_ops->deinit == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return s_ble_ops->deinit();
}

im_ble_state_t im_ble_state_get(void)
{
    if ((s_ble_ops == NULL) || (s_ble_ops->state_get == NULL)) {
        return IM_BLE_STATE_DISABLED;
    }

    return s_ble_ops->state_get();
}

error_code_t im_ble_peripheral_start(void)
{
    error_code_t ret;

    ret = im_ble_init();
    if (ret != IM_OK) {
        return ret;
    }

    if ((s_ble_ops == NULL) || (s_ble_ops->peripheral_start == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return s_ble_ops->peripheral_start();
}

error_code_t im_ble_peripheral_stop(void)
{
    if ((s_ble_ops == NULL) || (s_ble_ops->peripheral_stop == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return s_ble_ops->peripheral_stop();
}

error_code_t im_ble_prov_register_write_cb(im_ble_prov_write_cb_t cb)
{
    s_prov_write_cb = cb;

    return IM_OK;
}

void im_ble_prov_write_received(const uint8_t *data, uint16_t len)
{
    if (s_prov_write_cb != NULL) {
        s_prov_write_cb(data, len);
    }
}

error_code_t im_ble_prov_notify(const uint8_t *data, uint16_t len)
{
    if ((s_ble_ops == NULL) || (s_ble_ops->prov_notify == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return s_ble_ops->prov_notify(data, len);
}
