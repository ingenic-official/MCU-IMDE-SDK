/**
 * @file im_time_ntp.c
 * @brief NTP client: one blocking SNTP query over UDP.
 *
 * The sync policy (when to query, retry and back-off) lives in
 * im_time_service.c; this file only owns the wire format and the query itself.
 */

#include "im_time_service.h"
#include "im_time_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "im_log.h"
#include "im_time.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "os/mutex.h"

#include "im_time_config.h"

#define IM_TIME_NTP_PORT 123
#define IM_TIME_NTP_PACKET_SIZE 48
#define IM_TIME_NTP_DELTA 2208988800UL /* seconds between 1900 and 1970 */

typedef struct {
    uint8_t li_vn_mode; /* 0-1: leap, 2-4: version, 5-7: mode */
    uint8_t stratum;
    uint8_t poll;
    uint8_t precision;
    uint32_t rootDelay;
    uint32_t rootDispersion;
    uint32_t refId;
    uint32_t refTm_s;
    uint32_t refTm_f;
    uint32_t origTm_s;
    uint32_t origTm_f;
    uint32_t rxTm_s;
    uint32_t rxTm_f;
    uint32_t txTm_s; /* Server transmit time */
    uint32_t txTm_f;
} im_time_ntp_packet_t;

/* One blocking round trip at a time; a second caller gets "busy" instead of
 * queueing behind a query that may take seconds. */
static DEFINE_MUTEX(g_time_ntp_lock);

void im_time_ntp_init(void)
{
    os_mutex_init(&g_time_ntp_lock);
}

static bool im_time_is_ip_address(const char *str)
{
    struct in_addr addr;

    return inet_pton(AF_INET, str, &addr) == 1;
}

/* Milliseconds left before the end-to-end deadline, rounded up so that a
 * sub-millisecond remainder does not become an immediate timeout; 0 once the
 * deadline has passed. */
static uint32_t im_time_ms_until(uint64_t deadline_us)
{
    uint64_t now_us = sys_time_get_us();

    if (now_us >= deadline_us) {
        return 0;
    }

    return (uint32_t)((deadline_us - now_us + 999U) / 1000U);
}

static int im_time_set_socket_timeout(int sockfd, int option, uint32_t timeout_ms)
{
    struct timeval tv;

    tv.tv_sec = timeout_ms / 1000U;
    tv.tv_usec = (timeout_ms % 1000U) * 1000U;

    return setsockopt(sockfd, SOL_SOCKET, option, &tv, sizeof(tv));
}

/* A response that fails these checks carries no timestamp worth applying, and
 * applying one bad answer would move the clock to the wrong time. */
static bool im_time_ntp_response_valid(const im_time_ntp_packet_t *packet)
{
    uint8_t leap = (packet->li_vn_mode >> 6) & 0x03;
    uint8_t version = (packet->li_vn_mode >> 3) & 0x07;
    uint8_t mode = packet->li_vn_mode & 0x07;

    /* Mode 4 is "server". We send version 3; most servers echo it, some answer
     * with 4. */
    if (mode != 4 || (version != 3 && version != 4)) {
        return false;
    }
    /* Leap indicator 3: the server itself is not synchronised. */
    if (leap == 3) {
        return false;
    }
    /* Stratum 0 is a kiss-o'-death, 16 and above mean "unsynchronised". */
    if (packet->stratum == 0 || packet->stratum >= 16) {
        return false;
    }
    /* A zero transmit timestamp means the server had no time to report. */
    if (packet->txTm_s == 0) {
        return false;
    }

    return true;
}

error_code_t im_time_ntp_set_server(const char *server)
{
    error_code_t ret;
    size_t len;

    if (server == NULL) {
        IM_LOGE("ntp server address is null");
        return IM_ERR_INVALID_PARAM;
    }

    len = strlen(server);
    if (len >= IM_TIME_SERVER_MAX_LEN) {
        IM_LOGE("ntp server address is too long");
        return IM_ERR_INVALID_PARAM;
    }

    IM_LOGI("ntp server ip %s", server);

    ret = im_time_set_config_server(server);
    if (ret != IM_OK) {
        IM_LOGE("set ntp server failed");
        return IM_ERR_IO;
    }

    ret = im_time_save_config();
    if (ret != IM_OK) {
        IM_LOGE("save time config failed");
        return IM_ERR_IO;
    }

    return IM_OK;
}

error_code_t im_time_ntp_query(uint32_t timeout_ms, uint32_t *utc_epoch)
{
    im_time_config_t cfg;
    int sockfd = -1;
    error_code_t ret = IM_ERR_IO;
    uint32_t ntp_time;
    uint32_t left_ms;
    uint64_t deadline_us;
    struct sockaddr_in serv_addr;
    struct sockaddr_in from;
    im_time_ntp_packet_t packet;
    int bytes_sent;
    int bytes_received;
    socklen_t addr_len;
    struct tm local;
    time_t local_epoch;
    int offset_sec;

    if (utc_epoch == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!os_mutex_try_lock(&g_time_ntp_lock)) {
        IM_LOGW("time sync is busy");
        return IM_ERR_BUSY;
    }

    /* timeout_ms is a deadline for the whole query -- configuration read, DNS
     * lookup, send and receive -- not just the socket receive. The hostname
     * lookup cannot be interrupted, so it is bounded by lwIP's own DNS settings;
     * its cost is charged against the budget and checked right after it. */
    deadline_us = sys_time_get_us() + (uint64_t)timeout_ms * 1000U;

    /* The query yields UTC and is independent of the timezone; only the server
     * is required. The snapshot is taken once, so a configuration change made
     * while the query is in flight cannot tear the strings being used. The
     * result is formatted with the current zone for the log below. */
    if (im_time_get_config(&cfg) != IM_OK) {
        IM_LOGE("read time config failed");
        goto out;
    }
    if (!cfg.server_ip[0]) {
        IM_LOGE("ntp server is not configured");
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    IM_LOGI("ntp_server: %s time zone is: %s", cfg.server_ip, cfg.time_zone);

    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        IM_LOGE("socket create failed");
        goto out;
    }

    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(IM_TIME_NTP_PORT);

    if (im_time_is_ip_address(cfg.server_ip)) {
        if (inet_pton(AF_INET, cfg.server_ip, &serv_addr.sin_addr) <= 0) {
            IM_LOGE("invalid IP address");
            goto out;
        }
    } else {
        struct hostent *host = gethostbyname(cfg.server_ip);

        if (!host) {
            goto out;
        }
        memcpy(&serv_addr.sin_addr.s_addr, host->h_addr, host->h_length);
    }

    left_ms = im_time_ms_until(deadline_us);
    if (left_ms == 0) {
        IM_LOGE("NTP query timed out before sending");
        goto out;
    }

    memset(&packet, 0, IM_TIME_NTP_PACKET_SIZE);
    packet.li_vn_mode = 0x1B; /* LI 0, version 3, mode 3 (client) */

    /* Bound the send too, so an unresolved ARP entry cannot outlive the
     * deadline. The receive timeout is refreshed with what is left afterwards. */
    if (im_time_set_socket_timeout(sockfd, SO_SNDTIMEO, left_ms) < 0) {
        IM_LOGE("failed to set socket timeout");
        goto out;
    }

    bytes_sent = sendto(sockfd, &packet, IM_TIME_NTP_PACKET_SIZE, 0,
                        (struct sockaddr *)&serv_addr, sizeof(serv_addr));
    if (bytes_sent < 0) {
        IM_LOGE("failed to send NTP request");
        goto out;
    }

    left_ms = im_time_ms_until(deadline_us);
    if (left_ms == 0) {
        IM_LOGE("NTP query timed out before receiving");
        goto out;
    }
    if (im_time_set_socket_timeout(sockfd, SO_RCVTIMEO, left_ms) < 0) {
        IM_LOGE("failed to set socket timeout");
        goto out;
    }

    memset(&from, 0, sizeof(from));
    addr_len = sizeof(from);
    bytes_received = recvfrom(sockfd, &packet, IM_TIME_NTP_PACKET_SIZE, 0,
                              (struct sockaddr *)&from, &addr_len);
    if (bytes_received < 0) {
        IM_LOGE("failed to receive NTP response");
        goto out;
    }

    /* The buffer is a full packet, so a short read is a short packet rather
     * than truncation. */
    if (bytes_received < (int)IM_TIME_NTP_PACKET_SIZE) {
        IM_LOGE("short NTP response: %d bytes", bytes_received);
        goto out;
    }
    if (from.sin_addr.s_addr != serv_addr.sin_addr.s_addr ||
        from.sin_port != serv_addr.sin_port) {
        IM_LOGE("NTP response from an unexpected source");
        goto out;
    }
    if (!im_time_ntp_response_valid(&packet)) {
        IM_LOGE("invalid NTP response (li_vn_mode=0x%02x stratum=%u)",
                (unsigned)packet.li_vn_mode, (unsigned)packet.stratum);
        goto out;
    }

    /* txTm_s is seconds since 1900 in a 32-bit field, so it rolls over into
     * NTP era 1 on 2036-02-07 06:28:16 UTC. The subtraction below is unsigned,
     * so an era-1 value wraps into the right Unix time too -- and the two
     * limits coincide: the conversion stays correct until the Unix epoch
     * itself leaves uint32_t, 2106-02-07 06:28:15 UTC. Do not "fix" this with
     * era-specific handling: the epoch type would have to change first. */
    ntp_time = ntohl(packet.txTm_s);
    *utc_epoch = ntp_time - IM_TIME_NTP_DELTA;

    offset_sec = im_time_get_timezone_offset();
    local_epoch = (time_t)((int64_t)*utc_epoch + offset_sec);
    if (gmtime_r(&local_epoch, &local) != NULL) {
        IM_LOGI("ntp time: %04d-%02d-%02d %02d:%02d:%02d UTC%c%d:%02d",
                local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                local.tm_hour, local.tm_min, local.tm_sec,
                offset_sec < 0 ? '-' : '+',
                (offset_sec < 0 ? -offset_sec : offset_sec) / 3600,
                ((offset_sec < 0 ? -offset_sec : offset_sec) % 3600) / 60);
    }
    ret = IM_OK;

out:
    if (sockfd >= 0) {
        close(sockfd);
    }
    os_mutex_unlock(&g_time_ntp_lock);

    return ret;
}
