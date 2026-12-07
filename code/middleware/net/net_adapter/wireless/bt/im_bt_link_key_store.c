/**
 * @file im_bt_link_key_store.c
 * @brief Dispatcher for the Classic link-key store.
 *
 * This file contains no storage code: it forwards to the implementation
 * registered by the capability layer (components/bt). The Bluetooth driver
 * only links against this dispatcher, so the device layer never depends on
 * the component that owns the storage backend.
 */

#include "im_bt_link_key_store.h"

#include <stddef.h>

#include "im_check.h"

static const im_bt_link_key_store_ops_t *s_ops;

error_code_t im_bt_link_key_store_register_ops(const im_bt_link_key_store_ops_t *ops)
{
    IM_PARAM_CHECK(ops != NULL);
    s_ops = ops;
    return IM_OK;
}

error_code_t im_bt_link_key_store_init(const char *path)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->init == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->init(path);
}

error_code_t im_bt_link_key_store_get(const uint8_t *addr, im_bt_link_key_t *key_out)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    IM_PARAM_CHECK(addr != NULL);
    IM_PARAM_CHECK(key_out != NULL);
    if (s_ops->get == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->get(addr, key_out);
}

error_code_t im_bt_link_key_store_set(const im_bt_link_key_t *key)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    IM_PARAM_CHECK(key != NULL);
    if (s_ops->set == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->set(key);
}

error_code_t im_bt_link_key_store_delete(const uint8_t *addr)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    IM_PARAM_CHECK(addr != NULL);
    if (s_ops->delete == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->delete(addr);
}

error_code_t im_bt_link_key_store_get_at(uint8_t index, im_bt_link_key_t *key_out)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    IM_PARAM_CHECK(key_out != NULL);
    if (s_ops->get_at == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->get_at(index, key_out);
}
