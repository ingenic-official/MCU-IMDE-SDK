#ifndef _WIFI_CORE_CTRL_CLIENT_H_
#define _WIFI_CORE_CTRL_CLIENT_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef WIFI_CORE_CTRL_CMD_DEFAULT_TIMEOUT_MS
#define WIFI_CORE_CTRL_CMD_DEFAULT_TIMEOUT_MS (10000)
#endif

#define WIFI_CORE_CTRL_MAX_SSID_LEN              32
#define WIFI_CORE_CTRL_MAC_ADDR_LEN               6
#define WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN         16
#define WIFI_CORE_CTRL_COUNTRY_CODE_LEN           2
#define WIFI_CORE_CTRL_AP_MAX_PSK_LEN            63
#define WIFI_CORE_CTRL_AP_DEFAULT_MAX_STA         8
#define WIFI_CORE_CTRL_AP_MAX_STA_SUPPORTED      16
#define WIFI_CORE_CTRL_AP_MAX_VENDOR_IE_LEN      256

/* -------------------------------------------------------------------------- */
/* STA definitions                                                            */
/* -------------------------------------------------------------------------- */

struct wifi_core_ctrl_sta_scan_params {
    /** Fixed scan frequency in MHz. 0 means no fixed frequency. */
    unsigned int freq_mhz;
    /** Nonzero to restrict SCAN freq= to the supported 6 GHz range. */
    int scan_6ghz;
};

/** EAPOL 认证结果（STA / AP 通用）*/
enum wifi_core_ctrl_eapol_result {
    WIFI_CORE_CTRL_EAPOL_RESULT_SUCCESS = 0,  /* 认证成功 */
    WIFI_CORE_CTRL_EAPOL_RESULT_FAILURE,      /* 认证失败 */
    WIFI_CORE_CTRL_EAPOL_RESULT_EXPECTED_FAILURE, /* 预期失败（EAP 软失败） */
};

enum wifi_core_ctrl_sta_event {
    WIFI_CORE_CTRL_STA_CONNECTED = 0,
    WIFI_CORE_CTRL_STA_DISCONNECTED,
    WIFI_CORE_CTRL_STA_CONNECT_FAILED,
    WIFI_CORE_CTRL_STA_SCAN_DONE,
    WIFI_CORE_CTRL_STA_EAPOL_SUCCESS,
    WIFI_CORE_CTRL_STA_EAPOL_FAILED,
};

/** Extra detail attached to a typed STA workflow event. */
struct wifi_core_ctrl_sta_event_info {
    char ssid[WIFI_CORE_CTRL_MAX_SSID_LEN + 1];
    int status_code;
    int reason;
    int locally_generated;
    int validation_error;

    /** EAPOL 事件：认证结果（enum wifi_core_ctrl_eapol_result）*/
    int eapol_result;
};

typedef void (*wifi_core_ctrl_sta_event_cb_t)(
        void *ctx, enum wifi_core_ctrl_sta_event event,
        int vif_idx, const char *ifname,
        const struct wifi_core_ctrl_sta_event_info *info);

/* -------------------------------------------------------------------------- */
/* AP definitions                                                             */
/* -------------------------------------------------------------------------- */

/** AP operating band. */
enum wifi_core_ctrl_ap_band {
    WIFI_CORE_CTRL_AP_BAND_2GHZ = 0,
    WIFI_CORE_CTRL_AP_BAND_5GHZ,
};

/** AP channel bandwidth in MHz. */
enum wifi_core_ctrl_ap_bandwidth {
    WIFI_CORE_CTRL_AP_BW_20MHZ = 20,
    WIFI_CORE_CTRL_AP_BW_40MHZ = 40,
    WIFI_CORE_CTRL_AP_BW_80MHZ = 80,
    WIFI_CORE_CTRL_AP_BW_160MHZ = 160,
};

/** AP security/authentication mode. */
enum wifi_core_ctrl_ap_security {
    WIFI_CORE_CTRL_AP_SECURITY_OPEN = 0,
    WIFI_CORE_CTRL_AP_SECURITY_WPA2_PSK,
    WIFI_CORE_CTRL_AP_SECURITY_WPA3_SAE,
    WIFI_CORE_CTRL_AP_SECURITY_WPA2_WPA3_MIXED,
};

/** AP pairwise/group cipher. */
enum wifi_core_ctrl_ap_cipher {
    WIFI_CORE_CTRL_AP_CIPHER_NONE = 0,
    WIFI_CORE_CTRL_AP_CIPHER_CCMP,
    WIFI_CORE_CTRL_AP_CIPHER_TKIP,
};

/** AP channel selection mode. */
enum wifi_core_ctrl_ap_channel_mode {
    WIFI_CORE_CTRL_AP_CHANNEL_FIXED = 0,
    WIFI_CORE_CTRL_AP_CHANNEL_ACS,
};

/** STA+AP coexistence channel policy. */
enum wifi_core_ctrl_ap_coex_channel_policy {
    /** AP channel is configured independently when the platform supports it. */
    WIFI_CORE_CTRL_AP_COEX_CHANNEL_INDEPENDENT = 0,
    /** AP follows the connected STA channel. */
    WIFI_CORE_CTRL_AP_COEX_CHANNEL_FOLLOW_STA,
};

/** Upstream packet forwarding mode for AP clients. */
enum wifi_core_ctrl_ap_forward_mode {
    /** AP provides only local network access. */
    WIFI_CORE_CTRL_AP_FORWARD_NONE = 0,
    /** Forward AP client traffic through NAT. */
    WIFI_CORE_CTRL_AP_FORWARD_NAT,
    /** Bridge AP client traffic to an upstream interface. */
    WIFI_CORE_CTRL_AP_FORWARD_BRIDGE,
};

/** AP runtime/lifecycle event. */
enum wifi_core_ctrl_ap_event {
    WIFI_CORE_CTRL_AP_STARTED = 0,
    WIFI_CORE_CTRL_AP_START_FAILED,
    WIFI_CORE_CTRL_AP_STOPPED,
    WIFI_CORE_CTRL_AP_STA_CONNECTED,
    WIFI_CORE_CTRL_AP_STA_DISCONNECTED,
    WIFI_CORE_CTRL_AP_STA_REJECTED,
    WIFI_CORE_CTRL_AP_DHCP_LEASE_ASSIGNED,
    WIFI_CORE_CTRL_AP_CHANNEL_CHANGED,
    WIFI_CORE_CTRL_AP_STA_EAPOL_SUCCESS,
    WIFI_CORE_CTRL_AP_STA_EAPOL_FAILED,
};

/**
 * AP-specific error values returned by AP control APIs.
 * APIs return 0 on success and a negative value on failure.
 */
enum wifi_core_ctrl_ap_error {
    WIFI_CORE_CTRL_AP_OK                 = 0,
    WIFI_CORE_CTRL_AP_ERR_INVALID_PARAM  = -1,
    WIFI_CORE_CTRL_AP_ERR_INVALID_SSID   = -2,
    WIFI_CORE_CTRL_AP_ERR_INVALID_PSK    = -3,
    WIFI_CORE_CTRL_AP_ERR_INVALID_CHANNEL= -4,
    WIFI_CORE_CTRL_AP_ERR_NOT_SUPPORTED  = -5,
    WIFI_CORE_CTRL_AP_ERR_NO_RESOURCE    = -6,
    WIFI_CORE_CTRL_AP_ERR_BUSY           = -7,
    WIFI_CORE_CTRL_AP_ERR_NOT_STARTED    = -8,
    WIFI_CORE_CTRL_AP_ERR_ALREADY_STARTED= -9,
    WIFI_CORE_CTRL_AP_ERR_ACS_FAILED     = -10,
    WIFI_CORE_CTRL_AP_ERR_INTERNAL       = -11,
};

/** ACS configuration. */
struct wifi_core_ctrl_ap_acs_config {
    /** Nonzero enables automatic channel selection. */
    int enabled;

    /**
     * Channel used when ACS scan/selection fails.
     * 0 means implementation default. The requirement recommends CH6 on 2.4 GHz.
     */
    unsigned int fallback_channel;

    /**
     * Nonzero prefers 1/6/11 when selecting a 2.4 GHz channel.
     */
    int prefer_non_overlapping_2ghz;

    /**
     * Nonzero allows runtime channel reselection when supported.
     * This is optional and may be ignored by implementations that do not support it.
     */
    int runtime_reselect;
};

/** Wireless/802.11 parameters for SoftAP. */
struct wifi_core_ctrl_ap_wireless_config {
    /** AP SSID, 1..WIFI_CORE_CTRL_MAX_SSID_LEN bytes. */
    char ssid[WIFI_CORE_CTRL_MAX_SSID_LEN + 1];

    /**
     * AP passphrase. Used by WPA2/WPA3 modes.
     * WPA2-PSK requires 8..63 characters.
     */
    char psk[WIFI_CORE_CTRL_AP_MAX_PSK_LEN + 1];

    enum wifi_core_ctrl_ap_security security;
    enum wifi_core_ctrl_ap_cipher cipher;
    enum wifi_core_ctrl_ap_band band;
    enum wifi_core_ctrl_ap_bandwidth bandwidth;
    enum wifi_core_ctrl_ap_channel_mode channel_mode;

    /** Fixed channel when channel_mode is WIFI_CORE_CTRL_AP_CHANNEL_FIXED. */
    unsigned int channel;

    /** ISO/IEC 3166-1 alpha-2 country code, e.g. "CN", "JP". */
    char country_code[WIFI_CORE_CTRL_COUNTRY_CODE_LEN + 1];

    /** Nonzero hides SSID broadcast. */
    int hidden_ssid;

    /** Maximum number of associated STAs. 0 means implementation default. */
    unsigned int max_sta;

    /** Nonzero prevents direct traffic between associated STAs. */
    int client_isolation;

    /** Group key rekey interval in seconds. 0 means implementation default. */
    unsigned int gtk_rekey_interval_sec;

    struct wifi_core_ctrl_ap_acs_config acs;

    /** Extra vendor IE attached to Beacon / Probe Response (raw binary). */
    uint8_t vendor_elements[WIFI_CORE_CTRL_AP_MAX_VENDOR_IE_LEN];
    /** Number of valid bytes in vendor_elements; 0 means not set. */
    size_t vendor_elements_len;

    /** Extra IE attached to (Re)Association Response (raw binary). */
    uint8_t assocresp_elements[WIFI_CORE_CTRL_AP_MAX_VENDOR_IE_LEN];
    /** Number of valid bytes in assocresp_elements; 0 means not set. */
    size_t assocresp_elements_len;
};

/** DHCP server configuration for AP clients. */
struct wifi_core_ctrl_ap_dhcp_config {
    /** Nonzero enables the built-in DHCP server. */
    int enabled;

    /** DHCP address pool start, e.g. "192.168.4.2". */
    char pool_start[WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN];

    /** DHCP address pool end, e.g. "192.168.4.100". */
    char pool_end[WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN];

    /** Lease duration in seconds. 0 means implementation default. */
    unsigned int lease_time_sec;
};

/** IP and packet-forwarding configuration associated with SoftAP. */
struct wifi_core_ctrl_ap_network_config {
    /** AP interface IPv4 address, default recommendation: 192.168.4.1. */
    char ip_addr[WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN];

    /** AP interface IPv4 netmask, e.g. 255.255.255.0. */
    char netmask[WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN];

    struct wifi_core_ctrl_ap_dhcp_config dhcp;

    /** Optional DNS proxy/domain redirection support. */
    int dns_proxy_enabled;

    /** Optional upstream forwarding method. */
    enum wifi_core_ctrl_ap_forward_mode forward_mode;
};

/** STA+AP coexistence configuration. */
struct wifi_core_ctrl_ap_coex_config {
    /** Nonzero allows STA and AP operation at the same time. */
    int enabled;

    enum wifi_core_ctrl_ap_coex_channel_policy channel_policy;
};

/**
 * Complete AP configuration used by wifi_core_ctrl_ap_set_config().
 * Wireless and network-service parameters are kept in separate substructures.
 */
struct wifi_core_ctrl_ap_config {
    struct wifi_core_ctrl_ap_wireless_config wireless;
    struct wifi_core_ctrl_ap_network_config network;
    struct wifi_core_ctrl_ap_coex_config coex;
};

/** Runtime AP status returned by wifi_core_ctrl_ap_get_status(). */
struct wifi_core_ctrl_ap_status {
    /** Nonzero when SoftAP is running. */
    int started;

    /** Actual operating band/channel/bandwidth. */
    enum wifi_core_ctrl_ap_band band;
    unsigned int channel;
    unsigned int freq_mhz;
    enum wifi_core_ctrl_ap_bandwidth bandwidth;

    enum wifi_core_ctrl_ap_security security;
    enum wifi_core_ctrl_ap_cipher cipher;

    /** Number of currently associated STAs. */
    unsigned int sta_count;

    /** Nonzero when the operating channel was selected by ACS. */
    int acs_used;

    /** Nonzero when ACS failed and fallback_channel was used. */
    int acs_fallback_used;
};

/** Information about one STA currently associated with the AP. */
struct wifi_core_ctrl_ap_sta_info {
    uint8_t mac[WIFI_CORE_CTRL_MAC_ADDR_LEN];

    /** IPv4 address assigned to the STA; empty if not known/assigned. */
    char ip_addr[WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN];

    /** Current RSSI in dBm when available. */
    int rssi;

    /** Association duration in seconds. */
    unsigned int connected_time_sec;

    /** Nonzero when the STA has completed authorization/security handshake. */
    int authorized;
};

/** Extra information associated with an AP event callback. */
struct wifi_core_ctrl_ap_event_info {
    /** STA MAC for STA/DHCP events; all zeros when not applicable. */
    uint8_t sta_mac[WIFI_CORE_CTRL_MAC_ADDR_LEN];

    /** STA IPv4 address for DHCP events; empty when not applicable. */
    char sta_ip_addr[WIFI_CORE_CTRL_IPV4_ADDR_STR_LEN];

    /** 802.11 status/reason code when applicable. */
    int status_code;
    int reason;

    /** AP-specific error code for AP_START_FAILED or similar events. */
    int error_code;

    /** EAPOL 事件：认证结果（enum wifi_core_ctrl_eapol_result）*/
    int eapol_result;

    /** Actual AP channel when available, otherwise 0. */
    unsigned int channel;
};

typedef void (*wifi_core_ctrl_ap_event_cb_t)(
        void *ctx, enum wifi_core_ctrl_ap_event event,
        int vif_idx, const char *ifname,
        const struct wifi_core_ctrl_ap_event_info *info);

/* -------------------------------------------------------------------------- */
/* P2P definitions                                                            */
/* -------------------------------------------------------------------------- */

#define WIFI_CORE_CTRL_P2P_DEV_NAME_MAX_LEN   32
#define WIFI_CORE_CTRL_P2P_SSID_POSTFIX_MAX   16

/** WPS provisioning method used during P2P connection. */
enum wifi_core_ctrl_p2p_wps_method {
    WIFI_CORE_CTRL_P2P_WPS_NONE = 0,
    WIFI_CORE_CTRL_P2P_WPS_PBC,
    WIFI_CORE_CTRL_P2P_WPS_PIN_DISPLAY,
    WIFI_CORE_CTRL_P2P_WPS_PIN_KEYPAD,
};

/** Parameters for wifi_core_ctrl_p2p_connect(). */
struct wifi_core_ctrl_p2p_connect_params {
    /** Peer P2P device address. */
    uint8_t peer_addr[WIFI_CORE_CTRL_MAC_ADDR_LEN];

    /** GO intent 0..15; -1 means implementation default. */
    int go_intent;

    /** Nonzero to allow/reuse a persistent group. */
    int persistent;

    /** Nonzero to join an existing persistent group. */
    int join;

    /** WPS provisioning method. */
    enum wifi_core_ctrl_p2p_wps_method wps_method;

    /** PIN used when wps_method is WIFI_CORE_CTRL_P2P_WPS_PIN_KEYPAD. */
    char pin[9];

    /** Preferred operating frequency in MHz; 0 means unspecified. */
    unsigned int freq_mhz;
};

/**
 * P2P operating configuration.
 *
 * listen_channel/oper_channel/oper_reg_class constrain the P2P operating
 * channel. They take effect on the local device when it becomes GO. When
 * this device is a Group Client the operating channel is decided by the GO
 * (the client only follows), so these fields cannot force 2.4 GHz in that
 * role.
 */
struct wifi_core_ctrl_p2p_config {
    /** P2P device name, e.g. "DIRECT-xy". */
    char device_name[WIFI_CORE_CTRL_P2P_DEV_NAME_MAX_LEN + 1];

    /** GO intent 0..15; -1 means the implementation default. */
    int go_intent;

    /** Nonzero to allow persistent groups. */
    int persistent;

    /** SSID postfix appended to P2P group SSIDs. */
    char ssid_postfix[WIFI_CORE_CTRL_P2P_SSID_POSTFIX_MAX + 1];

    /** P2P listen channel (e.g. 1 for 2.4 GHz CH1); 0 means unset. */
    int listen_channel;

    /** P2P operating channel (e.g. 6 for 2.4 GHz CH6); 0 means unset. */
    int oper_channel;

    /** P2P operating class (e.g. 81 for 2.4 GHz global/CN); 0 means unset. */
    int oper_reg_class;
};

/* -------------------------------------------------------------------------- */
/* STA APIs                                                                   */
/* -------------------------------------------------------------------------- */

int wifi_core_ctrl_add_network(int vif_idx);
int wifi_core_ctrl_set_network_ssid(int vif_idx, int network_id,
                                    const char *ssid);
/**
 * @brief Get the LIST_NETWORKS response text for @p vif_idx.
 *
 * On success the control client allocates a NUL-terminated string and stores
 * it in @p *resp_out; the caller owns it and must release it with
 * wifi_core_ctrl_free_result(). On failure no usable string is guaranteed, so
 * initialize @p *resp_out to NULL and free it unconditionally
 * (wifi_core_ctrl_free_result() accepts NULL).
 *
 * @return 0 on success, negative error code on failure.
 */
int wifi_core_ctrl_list_networks(int vif_idx, char **resp_out);
int wifi_core_ctrl_set_network_key_mgmt(int vif_idx, int network_id,
                                        const char *key_mgmt);
int wifi_core_ctrl_select_network(int vif_idx, int network_id);
int wifi_core_ctrl_enable_network(int vif_idx, int network_id);
int wifi_core_ctrl_set_network_psk(int vif_idx, int network_id,
                                   const char *psk);
int wifi_core_ctrl_set_network_proto(int vif_idx, int network_id,
                                     const char *proto);
int wifi_core_ctrl_disconnect(int vif_idx);

/**
 * @brief Get the STATUS response text for @p vif_idx.
 *
 * On success the control client allocates a NUL-terminated string and stores
 * it in @p *resp_out; the caller owns it and must release it with
 * wifi_core_ctrl_free_result(). On failure no usable string is guaranteed, so
 * initialize @p *resp_out to NULL and free it unconditionally
 * (wifi_core_ctrl_free_result() accepts NULL).
 *
 * @return 0 on success, negative error code on failure.
 */
int wifi_core_ctrl_status(int vif_idx, char **resp_out);
int wifi_core_ctrl_sta_scan(
        const struct wifi_core_ctrl_sta_scan_params *params);

/**
 * @brief Get the SCAN_RESULTS response text of the most recent scan.
 *
 * On success the control client allocates a NUL-terminated string and stores
 * it in @p *resp_out; the caller owns it and must release it with
 * wifi_core_ctrl_free_result(). On failure no usable string is guaranteed, so
 * initialize @p *resp_out to NULL and free it unconditionally
 * (wifi_core_ctrl_free_result() accepts NULL).
 *
 * @return 0 on success, negative error code on failure.
 */
int wifi_core_ctrl_sta_scan_results(char **resp_out);

/** Release a response allocated by the control client (NULL is accepted). */
void wifi_core_ctrl_free_result(char *resp);
int wifi_core_ctrl_sta_event_register(wifi_core_ctrl_sta_event_cb_t cb,
                                      void *ctx);

/* -------------------------------------------------------------------------- */
/* AP APIs                                                                    */
/* -------------------------------------------------------------------------- */

/** Configure AP parameters. Configuration takes effect on the next AP start. */
int wifi_core_ctrl_ap_set_config(
        int vif_idx, const struct wifi_core_ctrl_ap_config *config);

/** Read the currently configured AP parameters. */
int wifi_core_ctrl_ap_get_config(
        int vif_idx, struct wifi_core_ctrl_ap_config *config);

/** Start/stop SoftAP operation. */
int wifi_core_ctrl_ap_start(int vif_idx);
int wifi_core_ctrl_ap_stop(int vif_idx);

/** Query AP runtime state, including the actual ACS-selected channel. */
int wifi_core_ctrl_ap_get_status(
        int vif_idx, struct wifi_core_ctrl_ap_status *status);

/**
 * Query associated STAs.
 * On input, *num_sta is the capacity of sta_list.
 * On output, *num_sta is the number of entries written/required.
 */
int wifi_core_ctrl_ap_get_sta_list(
        int vif_idx, struct wifi_core_ctrl_ap_sta_info *sta_list,
        unsigned int *num_sta);

/** Disconnect one associated STA by MAC address. */
int wifi_core_ctrl_ap_kick_sta(
        int vif_idx, const uint8_t mac[WIFI_CORE_CTRL_MAC_ADDR_LEN]);

/** Register AP lifecycle/STA/DHCP event callback. */
int wifi_core_ctrl_ap_event_register(wifi_core_ctrl_ap_event_cb_t cb,
                                     void *ctx);

/** Restore the implementation-defined/default AP configuration. */
int wifi_core_ctrl_ap_restore_default(int vif_idx);

/* -------------------------------------------------------------------------- */
/* P2P APIs                                                                   */
/* -------------------------------------------------------------------------- */

/** Start P2P device discovery. */
int wifi_core_ctrl_p2p_find(int vif_idx, int timeout_sec, int social_only);

/** Stop P2P device discovery. */
int wifi_core_ctrl_p2p_stop_find(int vif_idx);

/** Enter P2P listen-only state. */
int wifi_core_ctrl_p2p_listen(int vif_idx, int timeout_sec);

/** Connect to a P2P peer (group formation). */
int wifi_core_ctrl_p2p_connect(
        int vif_idx, const struct wifi_core_ctrl_p2p_connect_params *params);

/** Start a P2P group as GO, optionally pinned to a preferred frequency. */
int wifi_core_ctrl_p2p_group_add(int vif_idx, unsigned int freq_mhz);

/** Remove the P2P group identified by group_ifname. */
int wifi_core_ctrl_p2p_group_remove(int vif_idx, const char *group_ifname);

/** Disconnect one P2P client from a local group. */
int wifi_core_ctrl_p2p_remove_client(
        int vif_idx, const uint8_t peer_addr[WIFI_CORE_CTRL_MAC_ADDR_LEN]);

/** Apply P2P operating configuration (see struct wifi_core_ctrl_p2p_config). */
int wifi_core_ctrl_p2p_set_config(
        int vif_idx, const struct wifi_core_ctrl_p2p_config *config);

int wifi_core_ctrl_init(void);

#ifdef __cplusplus
}
#endif

#endif /* _WIFI_CORE_CTRL_CLIENT_H_ */