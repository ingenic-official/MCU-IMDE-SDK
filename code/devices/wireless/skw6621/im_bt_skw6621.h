/**
 * @file im_bt_skw6621.h
 * @brief SKW6621 Bluetooth backend registration.
 */
#ifndef IM_BT_SKW6621_H
#define IM_BT_SKW6621_H

#include "im_bt.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the SKW6621 im_bt_ops_t table.
 *
 * Called from the WiFi driver init after the shared SDIO transport is up.
 * The backend starts the BTstack host task on the first im_bt_init()/enable()
 * call; it does not register a vendor shell command set.
 */
void im_bt_skw6621_register(void);

/**
 * @brief Install the persistent link-key DB into the BTstack host.
 *
 * Runs on the Host task from the stack's app_init callback, before HCI
 * power-on. The common storage port lives in middleware next to im_bt.h;
 * components/bt supplies its backend. This function only adapts the BTstack
 * DB interface.
 */
void im_bt_skw6621_link_key_db_init(void);

/** Host-only shared initialization and runtime role queries. */
void im_bt_skw6621_stack_init(void);
im_bt_role_t im_bt_skw6621_role_on_host(void);
bool im_bt_skw6621_accept_on_host(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_SKW6621_H */
