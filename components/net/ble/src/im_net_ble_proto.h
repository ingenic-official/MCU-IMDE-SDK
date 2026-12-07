/**
 * @file im_net_ble_proto.h
 * @brief Framed BLE service protocol: 8-byte header plus a JSON body.
 *
 * One GATT write carries exactly one frame. The frame is a packed little-endian
 * header followed by the JSON body:
 *
 *   offset 0  cmd   u16   (service << 8) | op
 *   offset 2  ver   u8    protocol version
 *   offset 3  len   u16   length of the JSON body only
 *   offset 5  rsv   u8[3] zero on send, ignored on receive
 *   offset 8  body  len bytes of UTF-8 JSON, not NUL-terminated
 *
 * Replies and unsolicited notifications use the same header and echo the
 * request's command, so the phone can match them without a sequence field.
 *
 * Every reply body carries an error code and the specific reason: "code" is the
 * numeric error_code_t (0 on success) taken from the handler's return value,
 * and "msg" is the detail ("bad_json", "invalid_ssid", ...). A handler may
 * refine "msg" and add its own fields such as "status".
 *
 * Fields are emitted in a fixed order: business fields (e.g. "status") first,
 * then "code", then "msg". Parse by key, not by position.
 */
#ifndef IM_NET_BLE_PROTO_H
#define IM_NET_BLE_PROTO_H

#include <stdint.h>

#include "cJSON.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Current protocol version; a frame with any other version is rejected. */
#define IM_NET_BLE_PROTO_VERSION 1U
/** Size of the packed header. */
#define IM_NET_BLE_PROTO_HDR_LEN 8U
/** Largest frame the driver accepts, matching SKW_BLE_PROV_BUF_MAX. */
#define IM_NET_BLE_PROTO_MAX_FRAME 512U
/** Largest JSON body that fits in one frame. */
#define IM_NET_BLE_PROTO_MAX_BODY (IM_NET_BLE_PROTO_MAX_FRAME - IM_NET_BLE_PROTO_HDR_LEN)

/** Service part of a command id. */
#define IM_NET_BLE_PROTO_SERVICE(cmd) ((uint8_t)(((uint16_t)(cmd) >> 8) & 0xFFU))
/** Operation part of a command id. */
#define IM_NET_BLE_PROTO_OP(cmd) ((uint8_t)((uint16_t)(cmd) & 0xFFU))
/** Assemble a command id from a service and an operation. */
#define IM_NET_BLE_PROTO_CMD(service, op) \
    ((uint16_t)((((uint16_t)(service) & 0xFFU) << 8) | \
                ((uint16_t)(op) & 0xFFU)))

/** Service namespaces. Only provisioning is part of the protocol for now. */
typedef enum {
    IM_NET_BLE_PROTO_SERVICE_WIFI_PROV = 0x01,
} im_net_ble_proto_service_t;

/** Operation ids within IM_NET_BLE_PROTO_SERVICE_WIFI_PROV. */
typedef enum {
    IM_NET_BLE_PROTO_OP_WIFI_PROV_SET_CREDENTIALS = 0x01,
} im_net_ble_proto_op_t;

/** Wi-Fi credentials command (cmd 0x0101). */
#define IM_NET_BLE_PROTO_CMD_WIFI_PROV_SET_CREDENTIALS \
    IM_NET_BLE_PROTO_CMD(IM_NET_BLE_PROTO_SERVICE_WIFI_PROV, \
                         IM_NET_BLE_PROTO_OP_WIFI_PROV_SET_CREDENTIALS)

/**
 * @brief Start the protocol worker thread
 *
 * The driver's write callback runs on the BLE host task, where blocking on
 * file I/O or on the Wi-Fi service would stall the radio stack. It therefore
 * only copies the frame into a small queue; this worker parses the JSON body,
 * runs the handler and sends the reply. Handlers may block.
 *
 * Idempotent. Must succeed before the write callback is registered, which
 * im_net_ble_service_init() takes care of.
 *
 * @return IM_OK on success, IM_ERR_NO_MEMORY when the semaphore or the worker
 *         thread could not be created
 */
error_code_t im_net_ble_proto_init(void);

/**
 * @brief Queue one inbound frame for the protocol worker
 *
 * Registered by im_net_ble_service_init() as the driver's write callback. Do
 * not call it from anywhere else. It only copies the frame and returns; every
 * parse error and every unknown command is still answered with a framed reply,
 * but that reply is sent from the worker thread.
 *
 * A frame that arrives while the queue is full is dropped and logged: the
 * provisioning channel carries one command at a time, and stalling the host
 * task to apply backpressure is exactly what this queue exists to avoid.
 *
 * @param data Raw bytes written by the phone, valid only for this call
 * @param len  Number of bytes
 */
void im_net_ble_proto_handle_write(const uint8_t *data, uint16_t len);

/**
 * @brief Send a framed reply or notification
 *
 * @param cmd  Command id to put in the header (replies echo the request's)
 * @param ver  Protocol version to put in the header
 * @param body JSON body; ownership is transferred and it is freed on every path
 * @return IM_OK when the driver accepted or cached the payload (a disconnected
 *         link is not an error: the driver keeps it for GATT-read replay), or
 *         an error_code_t
 */
error_code_t im_net_ble_proto_notify(uint16_t cmd, uint8_t ver, cJSON *body);

/**
 * @brief Convenience wrapper around im_net_ble_proto_notify()
 *
 * Builds {"code":..,"msg":..} with an optional leading "status", the same order
 * the command replies use. msg may be NULL to use the default text for code;
 * status may be NULL to omit it.
 */
error_code_t im_net_ble_proto_notify_status(uint16_t cmd, uint8_t ver,
                                        error_code_t code, const char *msg,
                                        const char *status);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_BLE_PROTO_H */
