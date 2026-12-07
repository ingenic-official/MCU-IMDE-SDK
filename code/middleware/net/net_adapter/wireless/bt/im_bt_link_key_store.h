/**
 * @file im_bt_link_key_store.h
 * @brief Persistent storage for Classic Bluetooth link keys.
 *
 * The controller driver owns the pairing procedure; this interface only keeps
 * the resulting bonds across reboots. Each entry is opaque to this layer: the
 * key type byte is defined by the backend and returned unchanged.
 *
 * This file is the dispatcher only. An upper layer registers the storage
 * implementation through im_bt_link_key_store_register_ops(); the capability
 * layer (components/bt) registers the file-backed one from
 * im_bt_service_prepare(). Until then every call reports IM_ERR_NOT_READY.
 * Initialise the service before the Bluetooth host starts: the SKW6621 adapter
 * retries the load from its host callbacks, but that is a recovery path, not
 * the documented order.
 *
 * A missing file is not an error: the store starts empty and is created on the
 * first successful pairing. A file whose magic/version does not match also
 * starts empty.
 */
#ifndef IM_BT_LINK_KEY_STORE_H
#define IM_BT_LINK_KEY_STORE_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_BT_LINK_KEY_ADDR_LEN 6U
#define IM_BT_LINK_KEY_LEN 16U
#define IM_BT_LINK_KEY_STORE_MAX 8U

/** @brief One stored bond. */
typedef struct {
    uint8_t type;                          /**< Backend-defined link-key type. */
    uint8_t addr[IM_BT_LINK_KEY_ADDR_LEN]; /**< Peer address. */
    uint8_t key[IM_BT_LINK_KEY_LEN];       /**< Link key bytes. */
} im_bt_link_key_t;

/** @brief Storage implementation operations. */
typedef struct {
    /** @brief Load the store from @p path; NULL selects the backend default. */
    error_code_t (*init)(const char *path);
    /** @brief Look up the bond of a peer. */
    error_code_t (*get)(const uint8_t *addr, im_bt_link_key_t *key_out);
    /** @brief Store or replace the bond of a peer and persist it. */
    error_code_t (*set)(const im_bt_link_key_t *key);
    /** @brief Delete the bond of a peer and persist the change. */
    error_code_t (*delete)(const uint8_t *addr);
    /** @brief Read the bond in slot @p index. */
    error_code_t (*get_at)(uint8_t index, im_bt_link_key_t *key_out);
} im_bt_link_key_store_ops_t;

/**
 * @brief Register the storage implementation.
 *
 * There is no built-in default: until this call every other function returns
 * IM_ERR_NOT_READY. Registering again replaces the previous table.
 *
 * @param ops Operations; must stay valid for the program lifetime
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when ops is NULL
 */
error_code_t im_bt_link_key_store_register_ops(const im_bt_link_key_store_ops_t *ops);

/**
 * @brief Load the store from @p path
 *
 * @param path File path, or NULL for the backend default
 * @return IM_OK on success (an absent file yields an empty store),
 *         IM_ERR_NOT_READY when no implementation is registered, or the
 *         backend error
 */
error_code_t im_bt_link_key_store_init(const char *path);

/**
 * @brief Look up the bond of a peer
 *
 * @param addr Peer address
 * @param key_out Receives the bond
 * @return IM_OK on success, IM_ERR_NOT_FOUND when no bond is stored,
 *         or IM_ERR_NOT_READY when no implementation is registered
 */
error_code_t im_bt_link_key_store_get(const uint8_t *addr, im_bt_link_key_t *key_out);

/**
 * @brief Store or replace a bond and persist it
 *
 * @param key Bond to write
 * @return IM_OK on success, or the backend error
 */
error_code_t im_bt_link_key_store_set(const im_bt_link_key_t *key);

/**
 * @brief Delete the bond of a peer and persist the change
 *
 * @param addr Peer address
 * @return IM_OK on success (also when no bond existed), or the backend error
 */
error_code_t im_bt_link_key_store_delete(const uint8_t *addr);

/**
 * @brief Read the bond in slot @p index
 *
 * Slots are stable within one boot; the iterator above this layer walks
 * 0..IM_BT_LINK_KEY_STORE_MAX - 1 and skips IM_ERR_NOT_FOUND.
 *
 * @param index Slot index
 * @param key_out Receives the bond
 * @return IM_OK on success, IM_ERR_NOT_FOUND for an empty or out-of-range
 *         slot, or IM_ERR_NOT_READY when no implementation is registered
 */
error_code_t im_bt_link_key_store_get_at(uint8_t index, im_bt_link_key_t *key_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_LINK_KEY_STORE_H */
