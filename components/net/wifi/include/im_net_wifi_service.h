/**
 * @file im_net_wifi_service.h
 * @brief Wi-Fi station service: saved-profile reconnection and notifications.
 *
 * The service owns the middleware adapter's single event callback and runs the
 * connect/retry/failover state machine on its own worker thread. Callers are
 * notified of the outcome, and of the link acquiring an IPv4 address, through
 * im_net_wifi_service_subscribe_result().
 */
#ifndef IM_NET_WIFI_SERVICE_H
#define IM_NET_WIFI_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------- API */

/**
 * @brief How a connection attempt ended, plus the follow-up IP notification
 *
 * The four outcomes are deliberately distinct: a driver that reports a failure
 * must not be visible to the caller as a timeout, because the two mean
 * different things to the user ("wrong password" versus "no answer at all").
 *
 * IM_NET_WIFI_CONNECT_RESULT_GOT_IP is not an attempt outcome: it follows a
 * CONNECTED result when the netif acquires a non-zero IPv4 address. A
 * subscriber therefore sees one outcome per attempt and, after a successful
 * one, at most one GOT_IP notification.
 */
typedef enum {
    /** The link came up. */
    IM_NET_WIFI_CONNECT_RESULT_CONNECTED = 0,
    /**
     * The driver reported that the join failed -- typically a rejected
     * password or an access point that refused the association.
     */
    IM_NET_WIFI_CONNECT_RESULT_FAILED,
    /**
     * The attempt's join deadline expired and no driver result arrived at all.
     * Some joins are reported by no vendor event (a wrong password ends in
     * WPA_EVENT__CONNECT_TIMEOUT, which emits nothing), so the service gives up
     * on such an attempt by itself.
     */
    IM_NET_WIFI_CONNECT_RESULT_TIMEOUT,
    /**
     * The service abandoned the attempt before the driver answered it, because
     * Wi-Fi was switched off (im_net_wifi_service_disconnect()).
     */
    IM_NET_WIFI_CONNECT_RESULT_CANCELLED,
    /**
     * The netif acquired a non-zero IPv4 address after a successful join.
     * This is not an attempt outcome: it follows
     * IM_NET_WIFI_CONNECT_RESULT_CONNECTED, usually once the DHCP lease
     * completes. Static IPv4 is present as soon as the link comes up, so it is
     * reported right after CONNECTED. A link-down resets the state, so the
     * next successful join reports it again.
     */
    IM_NET_WIFI_CONNECT_RESULT_GOT_IP,
} im_net_wifi_connect_result_t;

/** @brief Callback receiving an attempt's outcome or a GOT_IP notification. */
typedef void (*im_net_wifi_result_cb_t)(im_net_wifi_connect_result_t result);

/**
 * @brief Initialise the configuration and start the reconnection thread
 *
 * Idempotent. It brings up the middleware WiFi adapter when the application has
 * not done so yet (im_net_wifi_init() + im_net_wifi_start()), registers the
 * service as the adapter's single event callback, and starts the reconnection
 * thread.
 *
 * The board's own bring-up (power GPIO and SDIO controller registration) must
 * already have run -- see board_wifi_init() on the g32s107 EVB -- because the
 * adapter's init powers the device and starts the MSC controller.
 *
 * Idempotent: a second call, and a call while the service is already running,
 * returns IM_OK without doing anything.
 *
 * A failed call may be retried; nothing is left half-started.
 *
 * @return IM_OK when the reconnection is running. Otherwise the adapter's error
 *         code (the adapter failed to init/start, or the event callback could
 *         not be registered), or IM_ERR_NO_MEMORY when the thread could not be
 *         created. A configuration that failed to load is logged and leaves the
 *         service idle rather than absent, so it is not an error: the API still
 *         works, and it declines every request the way it declines one made
 *         while the switch is off.
 */
error_code_t im_net_wifi_service_init(void);

/**
 * @brief Reconnection: connect (again) to the active saved network
 *
 * Called after the configuration has been changed -- by the application's
 * connect dialog, by the Wi-Fi switch or by BLE provisioning. It clears a
 * previous im_net_wifi_service_disconnect() and forces a fresh join, even when the
 * link is currently up, because the active network may be a different one by
 * now. The active network is the preferred network and is tried first; the
 * other saved networks are temporary failover candidates if it does not come
 * up. Automatic failover does not replace this preference, so it is retried
 * first on the next boot.
 *
 * Never blocks: the request is stored and executed by the service thread. The
 * outcome is reported to the subscribers of
 * im_net_wifi_service_subscribe_result().
 *
 * If an attempt is already running it is superseded: that attempt is not
 * reported at all, and the outcome the caller then receives is the one of the
 * attempt this call starts.
 *
 * The request is a manual attempt for the configuration's active profile, which
 * is the network the caller has just saved. It is issued whether or not the
 * persisted switch is on.
 *
 * Not idempotent: every accepted call starts a new attempt, superseding the one
 * in flight.
 *
 * @return IM_OK when accepted, IM_ERR_NOT_READY when the driver is not up or
 *         the service is not initialised, IM_ERR_NOT_FOUND when there is no
 *         usable saved network
 */
error_code_t im_net_wifi_service_reconnect(void);

/**
 * @brief Reconnection: stop it and drop the link
 *
 * The caller is expected to have switched Wi-Fi off: the automatic reconnection
 * is what the switch gates, and with the switch still on the driver's own
 * link-down event would start it again. (The application's DISABLE handler
 * writes the switch before calling this.)
 *
 * An attempt that is still running when this is called is reported to the
 * result subscribers as IM_NET_WIFI_CONNECT_RESULT_CANCELLED.
 *
 * Stopping the reconnection is idempotent: calling this while it is already
 * stopped is harmless and still drops the link.
 *
 * @return IM_OK, or the driver's error code when the link could not be dropped
 *         (IM_ERR_NOT_READY when the adapter is not running). The reconnection
 *         has stopped either way -- the driver may legitimately report a
 *         failure when the link was already down, so a repeated call can
 *         return an error while having had the intended effect.
 */
error_code_t im_net_wifi_service_disconnect(void);

/**
 * @brief Hold the reconnection back while the radio is used for something else
 *
 * With hold == true the attempt in flight is abandoned and no new one is
 * started, so a scan can take over the radio. With hold == false the
 * reconnection resumes by itself as soon as the link is down.
 *
 * An attempt abandoned this way is NOT reported as over: the driver's join is
 * still running and may yet succeed, in which case it is reported as
 * IM_NET_WIFI_CONNECT_RESULT_CONNECTED. A join that fails after the hold is
 * not reported at all -- only automatic attempts are abandoned here, and no
 * caller is waiting on those. The result of the attempt the reconnection makes
 * once the hold is released is reported normally.
 *
 * Idempotent: holding an already held reconnection, or releasing a released
 * one, changes nothing and returns IM_OK.
 *
 * @param hold true to hold, false to release
 * @return IM_OK, or IM_ERR_NOT_READY when the service is not initialised
 */
error_code_t im_net_wifi_service_set_reconnect_hold(bool hold);

/**
 * @brief The network the reconnection is on
 *
 * That is the attempt in flight, otherwise the associated network, otherwise
 * the configured preferred profile. The middleware's connect result carries
 * no identity, so this is what names the attempt: the application labels what
 * it shows the user with it. Never blocks and uses no heap.
 *
 * While an attempt is running it names that attempt's network. With no attempt
 * in flight it prefers the current associated link, which can be a temporary
 * failover network, and falls back to the configured preferred profile when
 * disconnected.
 *
 * @param out      Caller buffer
 * @param out_size Capacity of the caller buffer; a name that does not fit is
 *                 refused rather than truncated, so pass an
 *                 IM_NET_WIFI_SSID_MAX_LEN (im_net_wifi_config.h) buffer
 * @return IM_OK when there is a network to report, IM_ERR_NOT_FOUND when there
 *         is none, IM_ERR_INVALID_PARAM when the buffer is unusable or too
 *         small for the name; out holds an empty string unless IM_OK is
 *         returned
 */
error_code_t im_net_wifi_service_get_ssid(char *out, size_t out_size);

/**
 * @brief Wi-Fi link status reported by im_net_wifi_service_get_status()
 *
 * A connected link without an IPv4 address is distinct from a usable one: the
 * netif is up but DHCP may still be running. The same transition is published
 * as IM_NET_WIFI_CONNECT_RESULT_GOT_IP by
 * im_net_wifi_service_subscribe_result().
 */
typedef enum {
    /** The Wi-Fi adapter is not initialized. */
    IM_NET_WIFI_STATUS_UNINIT = 0,
    /** Not connected: link down, connecting, or the handshake is pending. */
    IM_NET_WIFI_STATUS_LINK_DOWN,
    /** Connected, but the netif has no non-zero IPv4 address yet. */
    IM_NET_WIFI_STATUS_LINK_UP,
    /** Connected with a non-zero IPv4 address. */
    IM_NET_WIFI_STATUS_AVAILABLE,
} im_net_wifi_status_t;

/**
 * @brief Report the current Wi-Fi link status
 *
 * Mirrors the adapter's CONNECT_SUCCESS/DISCONNECTED events, so for a secured
 * network LINK_UP/AVAILABLE appear only after the EAPOL/4-way handshake, and
 * the status drops back to LINK_DOWN as soon as the link is lost.
 *
 * The IPv4 address is read from the netif on every call; an associated link
 * whose DHCP client has not leased an address yet is LINK_UP.  Static IPv4 is
 * already present when the link comes up, so it reports AVAILABLE directly.
 *
 * Never blocks and uses no heap.
 *
 * @return Current status; UNINIT before the adapter is initialized
 */
im_net_wifi_status_t im_net_wifi_service_get_status(void);

/**
 * @brief Be told how a connection attempt ended, and when it gets an IP
 *
 * The callback receives exactly one outcome per attempt that ends:
 *  - IM_NET_WIFI_CONNECT_RESULT_CONNECTED: the link is up.
 *  - IM_NET_WIFI_CONNECT_RESULT_FAILED: the driver reported the join failed.
 *  - IM_NET_WIFI_CONNECT_RESULT_TIMEOUT: the service's join deadline expired
 *    without any driver result (a wrong password emits nothing at all).
 *  - IM_NET_WIFI_CONNECT_RESULT_CANCELLED: the service abandoned the attempt,
 *    because im_net_wifi_service_disconnect() was called while it was running.
 *
 * After a CONNECTED outcome the callback may receive one additional
 * IM_NET_WIFI_CONNECT_RESULT_GOT_IP notification when the netif acquires a
 * non-zero IPv4 address: for DHCP once the lease completes, for static IPv4
 * immediately after CONNECTED. It is not an attempt outcome -- it is never
 * followed by another outcome for the same attempt, and a link-down clears the
 * state so the next successful join reports it again. A subscriber that only
 * cares about attempt outcomes must ignore it.
 *
 * A caller never has to infer TIMEOUT from the absence of FAILED: FAILED is
 * only published for a failure the driver actually reported. Attempts that are
 * replaced by a newer request, or abandoned by
 * im_net_wifi_service_set_reconnect_hold(), are not reported -- see those
 * functions.
 *
 * The callback runs on the service thread. It must not block and must not call
 * back into the service: take a snapshot and hand a message on, exactly like
 * the middleware's own event callback.
 *
 * Same registration shape as im_time_service_subscribe_time_updated(): a small
 * table (six callbacks), a repeat registration of the same callback is a no-op,
 * and there is no unsubscribe -- the registration lasts for the life of the
 * program.
 *
 * @param cb Callback; must not be NULL
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when cb is NULL,
 *         IM_ERR_NO_MEMORY when the table is full
 */
error_code_t im_net_wifi_service_subscribe_result(im_net_wifi_result_cb_t cb);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_WIFI_SERVICE_H */
