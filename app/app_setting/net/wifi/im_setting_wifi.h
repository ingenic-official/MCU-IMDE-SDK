/**
 * @file im_setting_wifi.h
 * @brief App-side Wi-Fi HMI glue: page commands, scan snapshots and reconnect hold.
 */

#ifndef IM_SETTING_WIFI_H
#define IM_SETTING_WIFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_net_wifi_config.h"

/* Capacity of the module's own scan snapshot */
#define IM_SETTING_WIFI_MAX_SCAN_RESULTS 30

/* Service -> UI */
typedef enum {
    IM_SETTING_WIFI_UI_CMD_SCAN_DONE = 0x10, /* pull the details with
                                          im_setting_wifi_get_scan_results() */
    IM_SETTING_WIFI_UI_CMD_CONNECT_DONE = 0x11,
    IM_SETTING_WIFI_UI_CMD_DISCONNECTED = 0x12,
    IM_SETTING_WIFI_UI_CMD_SWITCHING_NETWORK = 0x13,
} im_setting_wifi_ui_cmd_t;

/* UI -> service */
typedef enum {
    IM_SETTING_WIFI_SER_CMD_ENABLE = 0x20,
    IM_SETTING_WIFI_SER_CMD_DISABLE = 0x21,
    IM_SETTING_WIFI_SER_CMD_SCAN = 0x22,
    IM_SETTING_WIFI_SER_CMD_CONNECT = 0x23,
} im_setting_wifi_ser_cmd_t;

typedef enum {
    IM_SETTING_WIFI_ERR_NONE = 0,
    IM_SETTING_WIFI_ERR_JOIN_FAILED, /* Driver reported a failed join / link loss */
} im_setting_wifi_error_t;

typedef struct {
    bool success;
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    im_setting_wifi_error_t error;
} im_setting_wifi_msg_t;

/*
 * Payload of a UI -> service connect request. It fits in the 160 B HMI
 * payload tier.
 */
typedef struct {
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    char password[IM_NET_WIFI_PWD_MAX_LEN];
} im_setting_wifi_connect_req_t;

/* One access point of the scan result snapshot.
 * NOTE: the list is already the filtered view produced by the middleware
 * (rssi > -70, duplicate SSIDs removed, sorted by SSID). */
typedef struct {
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    uint8_t bssid[6];
    uint8_t channel;
    int8_t rssi;
} im_setting_wifi_ap_t;

/* Link information as far as the middleware can tell. */
typedef struct {
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    int8_t rssi;     /* -1 when RSSI is not supported; check rssi_valid first */
    bool rssi_valid; /* false when the driver cannot report RSSI */
    bool connected;  /* Link is up (driver link status) */
    bool got_ip;     /* IP obtained (driver status == AVAILABLE) */
} im_setting_wifi_link_info_t;

/**
 * @brief Bring up the Wi-Fi driver and station service, then register the
 *        service-side HMI handler
 *
 * Initialises the vendor driver (board_wifi_init()) and the station service,
 * and subscribes to the middleware's driver events. Must be called after
 * im_hmi_service_init(). It is idempotent: the driver/service bring-up runs
 * once, and a settings page rebuild can neither register the handler twice nor
 * exhaust the middleware's subscriber table.
 */
void im_setting_wifi_init(void);

/**
 * @brief Read the current link information straight from the middleware
 *
 * Thread safe and non-blocking. The SSID is taken from the active profile (the
 * middleware query cannot report it).
 *
 * @return 0 on success, -1 on failure
 */
int im_setting_wifi_get_link_info(im_setting_wifi_link_info_t *info);

/**
 * @brief Whether the Wi-Fi driver finished initialising
 * @return true when the driver is usable
 */
bool im_setting_wifi_ready(void);

/**
 * @brief Whether Wi-Fi is switched on in the persisted configuration
 *
 * The settings page needs this for the initial position of its switch; it is not
 * the same question as im_setting_wifi_ready(), which is about the driver.
 *
 * @return true when the persisted switch is on
 */
bool im_setting_wifi_enabled(void);

/**
 * @brief The SSID of the network the link is on, or is being joined, or ""
 *
 * Cheaper than im_setting_wifi_get_link_info(): it issues no driver query, so it is
 * safe in a loop (the page calls it once per entry of the scan list). Empty
 * string, never NULL, when there is nothing to report.
 *
 * @param out      Caller buffer
 * @param out_size Capacity of the caller buffer
 * @return 0 when there is a network to report, -1 otherwise; out holds an empty
 *         string in both cases when there is none
 */
int im_setting_wifi_get_link_ssid(char *out, size_t out_size);

/**
 * @brief Copy the most recent scan snapshot into a caller buffer
 *
 * The module keeps the last scan result in a fixed-size snapshot; the scan
 * message only signals that a scan finished and the details are pulled with this
 * call. The data is copied out, no reference to internal storage is handed out.
 *
 * @param out   Caller buffer
 * @param max   Capacity of the caller buffer in entries
 * @param count Number of entries written; 0 when the call fails
 * @return 0 on success, -1 when the buffer is too small or the input is invalid
 */
int im_setting_wifi_get_scan_results(im_setting_wifi_ap_t *out, uint16_t max, uint16_t *count);

#endif /* IM_SETTING_WIFI_H */
