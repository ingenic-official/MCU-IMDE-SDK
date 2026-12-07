/**
 * @file im_net_ble_example.h
 * @brief Entry point of the BLE service example.
 *
 * The example is a complete firmware application selected by its own
 * defconfig. It is the only BLE example, so main() calls the entry directly.
 */
#ifndef IM_NET_EXAMPLE_H
#define IM_NET_EXAMPLE_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the BLE service example (Wi-Fi provisioning)
 *
 * Brings the Wi-Fi service up and starts the BLE capability layer, which
 * accepts the Wi-Fi credentials the phone sends as command 0x0101. BLE keeps
 * running after the link comes up, so the phone can provision another network
 * without reconnecting.
 *
 * @return 0 on success, a negative value on failure
 */
int im_net_example_ble_start(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_EXAMPLE_H */
