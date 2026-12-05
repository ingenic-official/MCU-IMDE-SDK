/**
 * @file gadget_accessory.h
 * @brief Android Open Accessory (AOA) USB gadget API.
 */
#ifndef IM_GADGET_ACCESSORY_H
#define IM_GADGET_ACCESSORY_H

#include <common.h>
#include "gadget_common.h"

#ifdef CONFIG_USB_GADGET_ACCESSORY

/* Android Open Accessory control requests (USB vendor, recipient device). */
#define ACCESSORY_GET_PROTOCOL          51
#define ACCESSORY_SEND_STRING           52
#define ACCESSORY_START                 53

/*
 * String identifiers used by ACCESSORY_SEND_STRING.  AOA carries the
 * identifier in wIndex and requires wValue to be zero.
 */
#define ACCESSORY_STRING_MANUFACTURER   0
#define ACCESSORY_STRING_MODEL          1
#define ACCESSORY_STRING_DESCRIPTION    2
#define ACCESSORY_STRING_VERSION        3
#define ACCESSORY_STRING_URI            4
#define ACCESSORY_STRING_SERIAL         5
#define ACCESSORY_STRING_COUNT          6

/* This implementation exposes the AOA bulk protocol without audio streams. */
#define ACCESSORY_PROTOCOL_VERSION      1
#define ACCESSORY_STRING_MAX_LENGTH     256

/* Common Android accessory re-enumeration IDs. */
#define USB_ACCESSORY_VENDOR_ID         0x18d1
#define USB_ACCESSORY_PRODUCT_ID        0x2d00
#define USB_ACCESSORY_AUDIO_PRODUCT_ID  0x2d01

/**
 * @brief Android accessory configuration.
 *
 * The strings are copied or referenced while the gadget is registered.  They
 * must remain valid until gadget_accessory_cleanup().  The host may replace
 * any of these values through ACCESSORY_SEND_STRING.
 *
 * connect_cb and start_cb run in USB interrupt context; defer any long work
 * to a thread or workqueue.
 */
struct accessory_config {
    const char *manufacturer;
    const char *model;
    const char *description;
    const char *version;
    const char *uri;
    const char *serial;

    /*
     * Compatibility names used by the other gadget configuration objects.
     * product is used as a fallback for model/description, and serialnumber is
     * used as a fallback for serial.
     */
    const char *product;
    const char *serialnumber;

    connect_callback_t connect_cb;
    void (*start_cb)(void *context);
    void *start_context;
};

/**
 * @brief Register the Android Open Accessory gadget.
 *
 * @param id Vendor/product IDs used during initial enumeration.
 * @param config Accessory identity strings and callbacks.
 * @return 0 on success, or a negative errno value.
 */
int gadget_accessory_init(const struct gadget_id *id,
                          struct accessory_config *config);

/** @brief Unregister the Android Open Accessory gadget. */
void gadget_accessory_cleanup(void);

/**
 * @brief Read data sent by the accessory host.
 *
 * @return Number of bytes copied, or a negative errno value.
 */
int gadget_accessory_read(uint8_t *buffer, uint32_t len, uint8_t block,
                          uint32_t timeout_ms);

/**
 * @brief Write data to the accessory host.
 *
 * A short return means that all transmit requests were filled; call again with
 * the remaining data.
 *
 * @return Number of bytes accepted, or a negative errno value.
 */
int gadget_accessory_write(const uint8_t *buffer, uint32_t len, uint8_t block,
                           uint32_t timeout_ms);

/** @brief Wait until all queued IN transfers have completed. */
int gadget_accessory_flush_data(uint32_t timeout_ms);

/** @return 1 when the bulk interface is connected, 0 when disconnected. */
int gadget_accessory_get_connect_status(void);

/** @brief Wait for the bulk interface to be configured by the host. */
int gadget_accessory_wait_connect(uint32_t timeout_ms);

/** @return 1 after the host has issued ACCESSORY_START, otherwise 0. */
int gadget_accessory_is_started(void);

/**
 * @brief Copy an accessory identity string.
 *
 * Host-supplied values replace the defaults from struct accessory_config.
 * The result is always NUL terminated when buffer_size is non-zero.
 *
 * @return Number of bytes copied excluding the terminator, or -errno.
 */
int gadget_accessory_get_string(unsigned int id, char *buffer,
                                uint32_t buffer_size);

#endif /* CONFIG_USB_GADGET_ACCESSORY */

#endif /* IM_GADGET_ACCESSORY_H */
