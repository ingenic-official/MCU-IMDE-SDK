/**
 * @file host_cdc_ncm.h
 * @brief Public API for the USB host CDC-NCM class driver.
 */
#ifndef IM_USB_HOST_CDC_NCM_H
#define IM_USB_HOST_CDC_NCM_H

#include <common.h>
#include <stdbool.h>

#ifdef CONFIG_USB_HOST_CDC_NCM

/**
 * @brief Notify the application that the CDC-NCM device bitmap changed.
 *
 * @param devices_bit Bitmap of active CDC-NCM devices. Bit 0 represents the
 *                    device supported by the current single-instance driver.
 *
 * @note The callback runs synchronously in task context. It must not block or
 *       recursively call CDC-NCM configuration APIs.
 */
typedef void (*cdc_ncm_device_callback_t)(u32 devices_bit);

/**
 * @brief Cumulative CDC-NCM control, data-path, and diagnostic counters.
 *
 * The structure belongs to the driver and must be treated as read-only.
 * Individual counters may change concurrently with a read, so a caller is not
 * guaranteed a coherent snapshot across multiple fields.
 */
struct usb_host_cdc_ncm_stats {
	/** Probe and disconnect events. */
	u32 probe_ok;
	u32 probe_fail;
	u32 disconnect;

	/** Control-transfer results and negotiated NCM parameters. */
	u32 ctrl_get_ntb_params_ok;
	u32 ctrl_get_ntb_params_fail;
	u32 ctrl_set_ntb_format_ok;
	u32 ctrl_set_ntb_format_fail;
	u32 ctrl_set_ntb_format_16;
	u32 ctrl_set_ntb_format_32;
	u32 ctrl_set_ntb_format_fallback_16;
	u32 ctrl_set_ntb_input_size_ok;
	u32 ctrl_set_ntb_input_size_fail;
	u32 ctrl_set_packet_filter_ok;
	u32 ctrl_set_packet_filter_fail;
	u32 ctrl_set_packet_filter_ignored;
	u32 ctrl_set_crc_mode_ok;
	u32 ctrl_set_crc_mode_fail;
	u32 ctrl_set_crc_mode_on;
	u32 ctrl_set_crc_mode_off;
	u32 ctrl_get_max_datagram_ok;
	u32 ctrl_get_max_datagram_fail;

	/** Descriptor fallback and failure events. */
	u32 desc_no_union_fallback;
	u32 desc_no_union_fail;

	/** RX NTB parsing, payload extraction, URB handling, and CRC results. */
	u32 rx_ntb;
	u32 rx_ntb16;
	u32 rx_ntb32;
	u32 rx_frame;
	u32 rx_bad_nth;
	u32 rx_bad_ndp;
	u32 rx_bad_dpe;
	u32 rx_frame_oversize;
	u32 rx_alloc_fail;
	u32 rx_input_fail;
	u32 rx_bulk_error;
	u32 rx_urb_submit;
	u32 rx_urb_submit_fail;
	u32 rx_urb_complete;
	u32 rx_urb_kill;
	u32 rx_urb_status_error;
	u32 rx_done_queue_max;
	u32 rx_clear_halt;
	u32 rx_zero_length;
	u32 rx_resubmit_fail;
	u32 rx_short_ntb;
	u32 rx_bad_nth_sig;
	u32 rx_bad_nth_len;
	u32 rx_bad_nth_block;
	u32 rx_bad_nth_ndp_index;
	u32 rx_seq_mismatch;
	u32 rx_bad_ndp_sig;
	u32 rx_bad_ndp_len;
	u32 rx_bad_ndp_next;
	u32 rx_ndp_chain_too_deep;
	u32 rx_crc_ndp;
	u32 rx_crc_frame;
	u32 rx_crc_ok;
	u32 rx_crc_fail;
	u32 rx_crc_strip;
	u32 rx_bad_dpe_index;
	u32 rx_bad_dpe_len;
	u32 rx_dpe_zero_len;
	u32 rx_dpe_no_term;
	u32 rx_dpe_too_many;

	/** TX datagram, frame, URB, and aggregation counters. */
	u32 tx_ntb;
	u32 tx_ntb16;
	u32 tx_ntb32;
	u32 tx_frame;
	u32 tx_drop;
	u32 tx_timeout;
	u32 tx_stall;
	u32 tx_bulk_error;
	u32 tx_queue;
	u32 tx_queue_full;
	u32 tx_queue_max;
	u32 tx_urb_submit;
	u32 tx_urb_submit_fail;
	u32 tx_urb_complete;
	u32 tx_urb_kill;
	u32 tx_urb_status_error;
	u32 tx_short_write;
	u32 tx_clear_halt;
	u32 tx_agg_ntb;
	u32 tx_agg_frame;
	u32 tx_agg_max;
	u32 tx_agg_requeue;
	u32 tx_agg_timer_flush;
	u32 tx_agg_full_flush;
	u32 tx_agg_fallback;
	u32 tx_crc_frame;

	/** TX frame-queue behavior. */
	u32 tx_frame_queue;
	u32 tx_frame_queue_full;
	u32 tx_frame_queue_max;
	u32 tx_abort_free_pbuf;
};

/**
 * @brief Get the statistics block for the active CDC-NCM device.
 *
 * @return A borrowed, read-only statistics pointer, or NULL when no CDC-NCM
 *         device is active.
 *
 * @note The pointer is valid only while the device remains connected. Callers
 *       must not retain it across disconnect or access it concurrently with
 *       device teardown. This function must be called from task context.
 */
const struct usb_host_cdc_ncm_stats *usb_host_cdc_ncm_get_stats(void);

/**
 * @brief Register or unregister the CDC-NCM device-change callback.
 *
 * @param callback Callback to register, or NULL to unregister the current
 *                 callback. A non-NULL callback is invoked immediately with
 *                 the current device bitmap.
 *
 * @note The callback is subsequently invoked on device attach and detach. It
 *       runs in task context and must not block. Registration and callback
 *       invocation are not internally serialized against each other.
 */
void usb_host_cdc_ncm_register_callback(cdc_ncm_device_callback_t callback);

/**
 * @brief Get the bitmap of active CDC-NCM devices.
 *
 * @return Bit 0 set when a device is active, otherwise 0.
 *
 * @note This value is also reported through cdc_ncm_device_callback_t.
 * @note This function must be called from task context, not interrupt context.
 */
u32 usb_host_cdc_ncm_get_devices_bit(void);

/**
 * @brief Configure a static IPv4 address on the active CDC-NCM interface.
 *
 * DHCP is stopped before the static address is applied. The interface and link
 * are then brought up. The configuration is restored after reconnection.
 *
 * @param ip Device IPv4 address in dotted-decimal notation. Must not be NULL.
 * @param netmask IPv4 netmask in dotted-decimal notation. Must not be NULL.
 * @param gw IPv4 default gateway in dotted-decimal notation. Must not be NULL.
 *
 * @return 0 on success; -ENODEV if no NCM interface is active; -EINVAL if an
 *         address is invalid; otherwise the lwIP error from the address update.
 *
 * @note This function must be called from task context, not interrupt context.
 * @note The strings are parsed immediately and need not remain valid after the
 *       call returns.
 * @note The saved configuration survives USB reconnect but not a power cycle.
 */
int usb_host_cdc_ncm_set_ipv4(const char *ip, const char *netmask,
			      const char *gw);

/**
 * @brief Configure a static IPv6 address on the active CDC-NCM interface.
 *
 * @param ip6 IPv6 address accepted by lwIP. Must not be NULL.
 * @param prefix_len IPv6 prefix length. The current implementation accepts 64.
 *
 * @return 0 on success; -ENODEV if no NCM interface is active; -EINVAL if the
 *         address or prefix length is invalid; -EOPNOTSUPP if lwIP IPv6 support
 *         is disabled.
 *
 * @note The address is also restored after reconnect.
 * @note This function must be called from task context, not interrupt context.
 * @note The saved configuration does not survive a power cycle.
 */
int usb_host_cdc_ncm_set_ipv6(const char *ip6, int prefix_len);

/**
 * @brief Clear the saved and active static IPv6 address.
 *
 * @return 0 on success; -ENODEV if no NCM interface is active; -EOPNOTSUPP if
 *         lwIP IPv6 support is disabled.
 *
 * @note IPv4 and RA configuration are not modified.
 * @note This function must be called from task context, not interrupt context.
 */
int usb_host_cdc_ncm_clear_ipv6(void);

/**
 * @brief Start DHCP on the active CDC-NCM interface.
 *
 * The interface and link are brought up before DHCP is started. DHCP remains
 * the saved IPv4 mode and is restarted after reconnection.
 *
 * @return 0 on success; -ENODEV if no NCM interface is active; -EOPNOTSUPP if
 *         lwIP DHCP support is disabled; otherwise the lwIP DHCP error.
 *
 * @note This function must be called from task context, not interrupt context.
 * @note The saved DHCP mode survives USB reconnect but not a power cycle.
 */
int usb_host_cdc_ncm_start_dhcp(void);

/**
 * @brief Set the TX aggregation target and fallback policy.
 *
 * @param datagrams Target datagrams per NTB. Must be 1, 4, 8, or 16.
 * @param auto_fallback true to reduce aggregation automatically after repeated
 *                      TX errors, false to keep the configured target.
 *
 * @return 0 on success, or -EINVAL for an unsupported @p datagrams value.
 *
 * @note The active device may clamp the effective value to its capabilities;
 *       the requested target remains configured.
 * @note The setting is retained when no device is active and is restored after
 *       reconnection, but it does not survive a power cycle.
 * @note This function must be called from task context, not interrupt context.
 */
int usb_host_cdc_ncm_set_tx_agg(u16 datagrams, bool auto_fallback);

/**
 * @brief Restore the default TX aggregation configuration.
 *
 * The default is one datagram per NTB with automatic fallback disabled.
 *
 * @return 0 on success, or another error returned by
 *         usb_host_cdc_ncm_set_tx_agg().
 *
 * @note This function must be called from task context, not interrupt context.
 */
int usb_host_cdc_ncm_reset_tx_agg(void);

/**
 * @brief Start IPv6 router advertisements and apply the host-side address.
 *
 * @param prefix_cidr IPv6 prefix with a /64 suffix, for example
 *                    "fd12:3456:789a:7::/64". Link-local and multicast
 *                    prefixes are rejected.
 *
 * @return 0 on success; -EINVAL if the prefix is invalid; -ENODEV if an active
 *         device cannot use the generated host address; -ENOMEM if the RA
 *         worker cannot be created; -EOPNOTSUPP if lwIP IPv6 support is
 *         disabled; otherwise the lwIP transmit error.
 *
 * @note If no device is active, a valid configuration is saved and applied on
 *       the next connection.
 * @note The low 64 bits are cleared and the host interface address becomes
 *       prefix::1. The configuration is not persisted across a power cycle.
 * @note This function may create a worker thread and must be called from task
 *       context, not interrupt context.
 */
int usb_host_cdc_ncm_ra_start(const char *prefix_cidr);

/**
 * @brief Stop IPv6 router advertisements and disable automatic RA startup.
 *
 * @return 0 on success, or -EOPNOTSUPP if lwIP IPv6 support is disabled.
 *
 * @note The current IPv6 address is not cleared by this function.
 * @note This function waits for the RA worker to exit and must be called from
 *       task context, not interrupt context.
 */
int usb_host_cdc_ncm_ra_stop(void);

/**
 * @brief Send one IPv6 router advertisement immediately.
 *
 * @return 0 on success; -ENODEV if no active device, RA configuration, or
 *         usable link-local address exists; -ENOMEM if the packet cannot be
 *         allocated; -EOPNOTSUPP if lwIP IPv6 support is disabled; otherwise
 *         the lwIP transmit error.
 *
 * @note RA must already be enabled, either by usb_host_cdc_ncm_ra_start() or by
 *       the driver's automatic default-RA policy.
 * @note This function must be called from task context, not interrupt context.
 */
int usb_host_cdc_ncm_ra_once(void);

/**
 * @brief Print CDC-NCM interface state and cumulative statistics.
 *
 * This is a diagnostic helper. It prints a "no device" message when no NCM
 * interface is active and does not return an error code.
 *
 * @note This function performs formatted output and must be called from task
 *       context, not interrupt context.
 */
void usb_host_cdc_ncm_dump_stats(void);

/**
 * @brief Print negotiated CDC-NCM device and NTB parameters.
 *
 * This is a diagnostic helper. It prints a "no device" message when no NCM
 * interface is active and does not return an error code.
 *
 * @note This function performs formatted output and must be called from task
 *       context, not interrupt context.
 */
void usb_host_cdc_ncm_dump_params(void);

/**
 * @brief Print quirk flags selected for the active CDC-NCM device.
 *
 * This is a diagnostic helper. It prints a "no device" message when no NCM
 * interface is active and does not return an error code.
 *
 * @note This function performs formatted output and must be called from task
 *       context, not interrupt context.
 */
void usb_host_cdc_ncm_dump_quirks(void);

/**
 * @brief Print the current and saved TX aggregation configuration.
 *
 * This diagnostic helper also reports the current fallback state and error
 * score. It does not return an error code.
 *
 * @note This function performs formatted output and must be called from task
 *       context, not interrupt context.
 */
void usb_host_cdc_ncm_dump_tx_agg(void);

/**
 * @brief Print the IPv6 router-advertisement configuration and run state.
 *
 * This is a diagnostic helper and does not return an error code. When lwIP
 * IPv6 support is disabled, it reports that RA is unsupported.
 *
 * @note This function performs formatted output and must be called from task
 *       context, not interrupt context.
 */
void usb_host_cdc_ncm_dump_ra(void);

#endif /* CONFIG_USB_HOST_CDC_NCM */

#endif /* IM_USB_HOST_CDC_NCM_H */
