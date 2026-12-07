/**
 * iperf-liked network performance tool
 *
 * Ported to the IMDE shell framework:
 *  - command registration through im_shell_register_command();
 *  - output through im_shell_printf();
 *  - worker threads through the SDK os/thread API (os_thread_create/join/delete).
 */

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../im_shell_internal.h"

#include "os/os.h"
#include "os/thread.h"
#include "lwip/inet.h"
#include "lwip/opt.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"

#define IPERF_PORT          5001
#define IPERF_STREAM_ID     3
#define IPERF_BUFSZ         (32 * 1024)
#define IPERF_UDP_SEND_SIZE 1470
#define IPERF_TCP_SEND_SIZE IPERF_BUFSZ
#define IPERF_INTERVAL_MS   1000U
#define IPERF_DURATION_MS   10000U
#define IPERF_UDP_BANDWIDTH 1000000ULL
#define IPERF_UDP_MIN_HEADER_WORDS 3U
#define IPERF_UDP_EXTENDED_HEADER_WORDS 4U
#define IPERF_UDP_MIN_HEADER_SIZE \
    (IPERF_UDP_MIN_HEADER_WORDS * sizeof(uint32_t))
#define IPERF_UDP_EXTENDED_ID_INDEX 3U
#define IPERF_UDP_REQUEST_MAGIC  0x49504651UL
#define IPERF_UDP_FEEDBACK_MAGIC 0x49504642UL
#define IPERF_UDP_FEEDBACK_VERSION_1 1U
#define IPERF_UDP_FEEDBACK_VERSION_2 2U
#define IPERF_UDP_FEEDBACK_INTERVAL 1U
#define IPERF_UDP_FEEDBACK_FINAL    2U
#define IPERF_UDP_FEEDBACK_WORDS_V1 12U
#define IPERF_UDP_FEEDBACK_WORDS_V2 14U
#define IPERF_UDP_IPERF2_LEGACY_HEADER_INDEX 3U
#define IPERF_UDP_IPERF2_HEADER_INDEX 4U
#define IPERF_UDP_IPERF2_SERVER_HEADER_WORDS 10U
#define IPERF_UDP_IPERF2_LEGACY_REPORT_WORDS 13U
#define IPERF_UDP_IPERF2_REPORT_WORDS 14U
#define IPERF_UDP_IPERF2_VERSION1_FLAG 0x80000000UL
#define IPERF_UDP_IPERF2_REPORT_FLAGS IPERF_UDP_IPERF2_VERSION1_FLAG
#define IPERF_UDP_RECEIVE_WORDS     32U
#define IPERF_UDP_REQUEST_INDEX     14U
#define IPERF_UDP_REPORT_RETRIES    3
#define IPERF_UDP_FINISH_SEND_ATTEMPTS 3
#define IPERF_UDP_FINISH_RETRY_MS   250U
#define IPERF_UDP_FINAL_WAIT_MS     5000U
#define IPERF_TCP_RETRY_DELAY_MS    1U
#define IPERF_THREAD_STACKSIZE      4096U
/* At most two workers exist at the same time (iperf_duplex starts a server
 * and a client). */
#define IPERF_MAX_WORKERS           2

#define IPERF_MODE_STOP     0
#define IPERF_MODE_SERVER   1
#define IPERF_MODE_CLIENT   2
/* Server and client workers running at the same time (iperf_duplex). */
#define IPERF_MODE_DUPLEX   3
#define IPERF_UDP_FINISH_ID 0x80000000UL

#define IPERF_HEADER_VERSION_1          ((uint32_t)0x80000000UL)
#define IPERF_HEADER_EXTEND             ((uint32_t)0x40000000UL)
#define IPERF_HEADER_SEQNO_64BIT        ((uint32_t)0x08000000UL)
#define IPERF_HEADER_RUN_NOW            ((uint32_t)0x00000001UL)
#define IPERF_HEADER_UNITS_PPS          ((uint32_t)0x00000002UL)
#define IPERF_PACER_BURST_TICKS         2U
#define IPERF_PACER_MIN_BURST_PACKETS   4U
#define IPERF_PACER_MAX_BACKOFF_TICKS   8U
#define IPERF_UDP_SEQUENCE_WINDOW_BITS  4096U
#define IPERF_UDP_SEQUENCE_BITMAP_WORDS (IPERF_UDP_SEQUENCE_WINDOW_BITS / 32U)
#define IPERF_UDP_REQUEST_FEEDBACK_VERSION_INDEX \
    (IPERF_UDP_REQUEST_INDEX + 2U)

/*
 * Serialize the message and its line terminator as one output unit: the
 * duplex test runs a server and a client worker at the same time, and both
 * print from their own threads.
 */
#define IPERF_LOG(...) \
    do { \
        im_shell_output_lock(); \
        im_shell_printf(__VA_ARGS__); \
        im_shell_printf("\r\n"); \
        im_shell_output_unlock(); \
    } while (0)

/*
 * iPerf 2.0.9 wire-format layouts. The parser converts the network-order
 * fields through uint32_t word arrays, so these types are kept as a reference
 * for the on-wire layout and are not referenced by the current code.
 */
typedef struct {
    uint32_t id;
    uint32_t tv_sec;
    uint32_t tv_usec;
} iperf_udp_legacy_datagram_wire_t;

typedef struct {
    uint32_t id;
    uint32_t tv_sec;
    uint32_t tv_usec;
    uint32_t id_high;
} iperf_udp_datagram_wire_t;

typedef struct {
    uint32_t flags;
    uint32_t num_threads;
    uint32_t port;
    uint32_t buffer_len;
    uint32_t window_size;
    uint32_t amount;
} iperf_udp_client_header_v1_wire_t;

/* The 2.0.9 client header is 36 bytes and follows the UDP datagram header. */
typedef struct {
    uint32_t flags;
    uint32_t num_threads;
    uint32_t port;
    uint32_t buffer_len;
    uint32_t window_size;
    uint32_t amount;
    uint32_t rate;
    uint32_t rate_units;
    uint32_t realtime;
} iperf_udp_legacy_client_header_wire_t;

typedef struct {
    uint32_t type;
    uint32_t length;
    uint32_t flags;
    uint32_t version_upper;
    uint32_t version_lower;
    uint32_t reserved;
    uint32_t rate;
    uint32_t rate_units;
    uint32_t realtime;
} iperf_udp_client_header_extension_wire_t;

typedef struct {
    uint16_t test_flags;
    uint16_t tlv_offset;
    uint32_t version_upper;
    uint32_t version_lower;
} iperf_udp_client_tests_wire_t;

typedef union {
    iperf_udp_client_header_extension_wire_t extension;
    iperf_udp_client_tests_wire_t udp_tests;
} iperf_udp_client_header_payload_wire_t;

typedef struct {
    iperf_udp_client_header_v1_wire_t base;
    iperf_udp_client_header_payload_wire_t payload;
} iperf_udp_client_header_wire_t;

typedef struct {
    uint32_t flags;
    uint32_t total_len_high;
    uint32_t total_len_low;
    uint32_t stop_sec;
    uint32_t stop_usec;
    uint32_t error_count;
    uint32_t out_of_order_count;
    uint32_t datagrams;
    uint32_t jitter_sec;
    uint32_t jitter_usec;
} iperf_udp_server_header_v1_wire_t;

typedef struct {
    uint32_t min_transit_sec;
    uint32_t min_transit_usec;
    uint32_t max_transit_sec;
    uint32_t max_transit_usec;
    uint32_t sum_transit_sec;
    uint32_t sum_transit_usec;
    uint32_t mean_transit_sec;
    uint32_t mean_transit_usec;
    uint32_t m2_transit_sec;
    uint32_t m2_transit_usec;
    uint32_t variance_transit_sec;
    uint32_t variance_transit_usec;
    uint32_t transit_count;
    uint32_t ipg_count;
    uint32_t ipg_sum;
} iperf_udp_server_extension_wire_t;

typedef struct {
    uint32_t error_count_high;
    uint32_t out_of_order_count_high;
    uint32_t datagrams_high;
} iperf_udp_server_extension2_wire_t;

typedef struct {
    iperf_udp_server_header_v1_wire_t base;
    iperf_udp_server_extension_wire_t extension;
    iperf_udp_server_extension2_wire_t extension2;
} iperf_udp_server_header_wire_t;

typedef struct {
    iperf_udp_datagram_wire_t datagram;
    iperf_udp_server_header_wire_t server;
} iperf_udp_server_report_wire_t;

/* The complete 2.0.9 server header is 25 network-order words (100 bytes). */
typedef struct {
    iperf_udp_server_header_v1_wire_t base;
    iperf_udp_server_extension_wire_t extension;
} iperf_udp_legacy_server_header_wire_t;

typedef struct {
    iperf_udp_legacy_datagram_wire_t datagram;
    iperf_udp_legacy_server_header_wire_t server;
} iperf_udp_legacy_server_report_full_wire_t;

typedef struct {
    iperf_udp_legacy_datagram_wire_t datagram;
    iperf_udp_server_header_v1_wire_t server;
} iperf_udp_legacy_server_report_wire_t;

typedef struct {
    uint64_t window_start_packet_id;
    uint64_t highest_packet_id;
    uint32_t received_bitmap[IPERF_UDP_SEQUENCE_BITMAP_WORDS];
    bool initialized;
} iperf_udp_sequence_tracker_t;

typedef struct
{
    int mode;
    char *host;
    /* Peer port used by the client (and by a plain iperf server). */
    int port;
    /* Listen port of the server. It equals port except for iperf_duplex,
     * where -p selects the peer port and -lp the local server port. */
    int local_port;
    uint32_t interval_ms;
    uint32_t duration_ms;
    uint64_t bandwidth_bps;
    uint32_t udp_datagram_size;
    uint32_t tcp_send_size;
} iperf_param_t;

typedef struct
{
    uint32_t type;
    uint32_t start_ms;
    uint32_t end_ms;
    uint64_t bytes;
    uint64_t jitter_q4;
    uint64_t lost;
    uint64_t packets;
    uint64_t out_of_order;
} iperf_udp_report_t;

static iperf_param_t param = {
    .mode = IPERF_MODE_STOP,
    .host = NULL,
    .port = IPERF_PORT,
    .local_port = IPERF_PORT,
    .interval_ms = IPERF_INTERVAL_MS,
    .duration_ms = IPERF_DURATION_MS,
    .bandwidth_bps = IPERF_UDP_BANDWIDTH,
    .udp_datagram_size = IPERF_UDP_SEND_SIZE,
    .tcp_send_size = IPERF_TCP_SEND_SIZE,
};

/*
 * Worker lifecycle
 *
 * The shell command handler and the iperf workers run in different threads.
 * The stop request is a mutex-protected flag (not a volatile mode field), and
 * a new run is only started after every worker of the previous run has been
 * joined. That way param (including param.host) is never rewritten while a
 * worker can still read it, and two server/client workers can never overlap.
 */
static thread_ptr_t s_iperf_workers[IPERF_MAX_WORKERS];
static int s_iperf_worker_count;
static bool s_iperf_stop_requested;
static DEFINE_MUTEX(s_iperf_lock);

static bool iperf_stop_requested(void)
{
    bool stop;

    os_mutex_lock(&s_iperf_lock);
    stop = s_iperf_stop_requested;
    os_mutex_unlock(&s_iperf_lock);
    return stop;
}

static void iperf_request_stop(void)
{
    os_mutex_lock(&s_iperf_lock);
    s_iperf_stop_requested = true;
    os_mutex_unlock(&s_iperf_lock);
}

static bool iperf_workers_live(void)
{
    int i;
    bool live = false;

    os_mutex_lock(&s_iperf_lock);
    for (i = 0; i < s_iperf_worker_count; i++)
    {
        if ((s_iperf_workers[i] != NULL) &&
            (os_thread_get_state(s_iperf_workers[i]) != OS_thread_deleted))
        {
            live = true;
            break;
        }
    }
    os_mutex_unlock(&s_iperf_lock);
    return live;
}

/* Join every worker of the previous run and forget the handles. */
static void iperf_join_workers(void)
{
    thread_ptr_t workers[IPERF_MAX_WORKERS];
    int count;
    int i;

    os_mutex_lock(&s_iperf_lock);
    count = s_iperf_worker_count;
    for (i = 0; i < IPERF_MAX_WORKERS; i++)
    {
        workers[i] = s_iperf_workers[i];
        s_iperf_workers[i] = NULL;
    }
    s_iperf_worker_count = 0;
    os_mutex_unlock(&s_iperf_lock);

    for (i = 0; i < count; i++)
    {
        if (workers[i] != NULL)
        {
            (void)os_thread_join(workers[i], NULL);
        }
    }
}

/*
 * Prepare a new run by reaping the workers of the previous run.
 * Returns 0 when a new run may start, -1 while an unstoppable earlier run is
 * still active.
 */
static int iperf_prepare_run(void)
{
    if (!iperf_workers_live())
    {
        /* Reap workers that have already finished. */
        iperf_join_workers();
        return 0;
    }

    if (!iperf_stop_requested())
    {
        return -1;
    }

    /* The earlier run is already stopping: wait for it to finish. */
    iperf_join_workers();
    return 0;
}

/* Reset the stop flag once the previous run has been fully joined. */
static void iperf_begin_run(void)
{
    os_mutex_lock(&s_iperf_lock);
    s_iperf_stop_requested = false;
    os_mutex_unlock(&s_iperf_lock);
}

static void iperf_stop_and_join(void)
{
    iperf_request_stop();
    iperf_join_workers();
    param.mode = IPERF_MODE_STOP;
}

static void iperf_udp_sequence_reset(iperf_udp_sequence_tracker_t *tracker)
{
    memset(tracker, 0, sizeof(*tracker));
}

static bool iperf_udp_sequence_is_received(
        const iperf_udp_sequence_tracker_t *tracker, uint64_t packet_id)
{
    uint32_t bit_index;
    uint32_t word_index;
    uint32_t bit_mask;

    if (!tracker->initialized || packet_id < tracker->window_start_packet_id ||
        packet_id - tracker->window_start_packet_id >=
            IPERF_UDP_SEQUENCE_WINDOW_BITS) {
        return false;
    }

    bit_index = (uint32_t)(packet_id % IPERF_UDP_SEQUENCE_WINDOW_BITS);
    word_index = bit_index / 32U;
    bit_mask = (uint32_t)1U << (bit_index % 32U);
    return (tracker->received_bitmap[word_index] & bit_mask) != 0U;
}

static void iperf_udp_sequence_set_received(
        iperf_udp_sequence_tracker_t *tracker, uint64_t packet_id)
{
    uint32_t bit_index = (uint32_t)(packet_id % IPERF_UDP_SEQUENCE_WINDOW_BITS);
    uint32_t word_index = bit_index / 32U;
    uint32_t bit_mask = (uint32_t)1U << (bit_index % 32U);

    tracker->received_bitmap[word_index] |= bit_mask;
}

static void iperf_udp_sequence_clear_received(
        iperf_udp_sequence_tracker_t *tracker, uint64_t packet_id)
{
    uint32_t bit_index = (uint32_t)(packet_id % IPERF_UDP_SEQUENCE_WINDOW_BITS);
    uint32_t word_index = bit_index / 32U;
    uint32_t bit_mask = (uint32_t)1U << (bit_index % 32U);

    tracker->received_bitmap[word_index] &= ~bit_mask;
}

/* Move the receive window and return newly confirmed missing sequence IDs. */
static uint64_t iperf_udp_sequence_advance(
        iperf_udp_sequence_tracker_t *tracker, uint64_t packet_id)
{
    uint64_t new_window_start;
    uint64_t evicted_count;
    uint64_t evicted_packet_id;
    uint64_t received_count = 0;
    uint64_t lost_count = 0;

    if (!tracker->initialized || packet_id < tracker->window_start_packet_id ||
        packet_id - tracker->window_start_packet_id <
        IPERF_UDP_SEQUENCE_WINDOW_BITS) {
        return 0;
    }

    new_window_start = packet_id - IPERF_UDP_SEQUENCE_WINDOW_BITS + 1U;
    evicted_count = new_window_start - tracker->window_start_packet_id;
    if (evicted_count >= IPERF_UDP_SEQUENCE_WINDOW_BITS) {
        for (evicted_packet_id = tracker->window_start_packet_id;
             evicted_packet_id < tracker->window_start_packet_id +
                                  IPERF_UDP_SEQUENCE_WINDOW_BITS;
             evicted_packet_id++) {
            if (iperf_udp_sequence_is_received(tracker, evicted_packet_id)) {
                received_count++;
            }
        }
        memset(tracker->received_bitmap, 0, sizeof(tracker->received_bitmap));
        lost_count = evicted_count - received_count;
    } else {
        for (evicted_packet_id = tracker->window_start_packet_id;
             evicted_packet_id < new_window_start;
             evicted_packet_id++) {
            if (!iperf_udp_sequence_is_received(tracker, evicted_packet_id)) {
                lost_count++;
            }
            iperf_udp_sequence_clear_received(tracker, evicted_packet_id);
        }
    }
    tracker->window_start_packet_id = new_window_start;
    return lost_count;
}

typedef enum {
    IPERF_UDP_SEQUENCE_DUPLICATE = 0,
    IPERF_UDP_SEQUENCE_IN_ORDER,
    IPERF_UDP_SEQUENCE_OUT_OF_ORDER,
} iperf_udp_sequence_result_t;

/*
 * Account one data packet. Missing IDs remain in the bitmap window until they
 * are evicted, so a later out-of-order packet cannot inflate the loss count.
 */
static iperf_udp_sequence_result_t iperf_udp_sequence_receive(
        iperf_udp_sequence_tracker_t *tracker, uint64_t packet_id,
        uint64_t *lost_delta)
{
    bool duplicate;

    *lost_delta = 0;

    if (!tracker->initialized) {
        tracker->initialized = true;
        tracker->window_start_packet_id = 0;
        tracker->highest_packet_id = packet_id;
        *lost_delta = iperf_udp_sequence_advance(tracker, packet_id);
        if (packet_id >= tracker->window_start_packet_id) {
            iperf_udp_sequence_set_received(tracker, packet_id);
        }
        return IPERF_UDP_SEQUENCE_IN_ORDER;
    }

    if (packet_id < tracker->window_start_packet_id) {
        /* IDs older than the reorder window can no longer be distinguished
         * from duplicates and are ignored after their loss is confirmed. */
        return IPERF_UDP_SEQUENCE_DUPLICATE;
    }

    duplicate = iperf_udp_sequence_is_received(tracker, packet_id);
    if (duplicate) {
        return IPERF_UDP_SEQUENCE_DUPLICATE;
    }

    if (packet_id > tracker->highest_packet_id) {
        *lost_delta = iperf_udp_sequence_advance(tracker, packet_id);
        tracker->highest_packet_id = packet_id;
        iperf_udp_sequence_set_received(tracker, packet_id);
        return IPERF_UDP_SEQUENCE_IN_ORDER;
    }

    iperf_udp_sequence_set_received(tracker, packet_id);
    return IPERF_UDP_SEQUENCE_OUT_OF_ORDER;
}

/*
 * Finalize all IDs below packet_count. IDs already evicted from the window
 * have been counted by iperf_udp_sequence_advance().
 */
static uint64_t iperf_udp_sequence_finalize(
        iperf_udp_sequence_tracker_t *tracker, uint64_t packet_count)
{
    uint64_t last_packet_id;
    uint64_t packet_id;
    uint64_t lost_count;

    if (!tracker->initialized || packet_count == 0U) {
        return 0;
    }

    last_packet_id = packet_count - 1U;
    lost_count = 0;
    if (last_packet_id > tracker->highest_packet_id) {
        lost_count += iperf_udp_sequence_advance(tracker, last_packet_id);
        tracker->highest_packet_id = last_packet_id;
    }

    for (packet_id = tracker->window_start_packet_id;
         packet_id < packet_count;
         packet_id++) {
        if (!iperf_udp_sequence_is_received(tracker, packet_id)) {
            lost_count++;
        }
    }

    return lost_count;
}

static void iperf_calc_bandwidth(uint64_t bytes, uint64_t elapsed_ms,
                                 unsigned int *integer_out,
                                 unsigned int *decimal_out)
{
    uint64_t data;

    if (elapsed_ms == 0)
    {
        *integer_out = 0;
        *decimal_out = 0;
        return;
    }

    data = bytes * 8 / elapsed_ms;
    *integer_out = (unsigned int)(data / 1000);
    *decimal_out = (unsigned int)(data % 1000);
}

static void iperf_calc_loss_percent(uint64_t lost, uint64_t total,
                                    unsigned int *integer_out,
                                    unsigned int *decimal_out)
{
    uint64_t percent;

    if (total == 0)
    {
        *integer_out = 0;
        *decimal_out = 0;
        return;
    }

    percent = lost * 10000 / total;
    *integer_out = (unsigned int)(percent / 100);
    *decimal_out = (unsigned int)(percent % 100);
}

static void iperf_calc_scaled_value(uint64_t value, uint64_t divisor,
                                    uint64_t *integer_out,
                                    unsigned int *decimal_out)
{
    *integer_out = value / divisor;
    *decimal_out = (unsigned int)(((value % divisor) * 100) / divisor);
}

static void iperf_print_udp_header(int server)
{
    if (server)
    {
        IPERF_LOG("[ ID] Interval       Transfer     Bandwidth       Jitter   "
                  "Lost/Total Datagrams  Out-of-order");
    }
    else
    {
        IPERF_LOG("[ ID] Interval       Transfer     Bandwidth");
    }
}

static void iperf_print_tcp_header(void)
{
    IPERF_LOG("[ ID] Interval       Transfer     Bandwidth");
}

static void iperf_print_udp_report(uint64_t start_ms, uint64_t end_ms,
                                   uint64_t bytes, uint64_t jitter_q4,
                                   uint64_t lost, uint64_t packets,
                                   uint64_t out_of_order,
                                   int server)
{
    uint64_t transfer_integer;
    uint64_t bandwidth_integer;
    uint64_t elapsed_ms = end_ms - start_ms;
    uint64_t bandwidth_bps = 0;
    uint64_t jitter_us = (jitter_q4 + 8) >> 4;
    uint64_t transfer_divisor;
    const char *transfer_unit;
    unsigned int transfer_decimal;
    unsigned int bandwidth_decimal;
    unsigned int loss_integer, loss_decimal;

    if (bytes >= (1024ULL * 1024ULL))
    {
        transfer_divisor = 1024ULL * 1024ULL;
        transfer_unit = "MBytes";
    }
    else
    {
        transfer_divisor = 1024ULL;
        transfer_unit = "KBytes";
    }

    if (elapsed_ms > 0)
    {
        bandwidth_bps = bytes * 8ULL * 1000ULL / elapsed_ms;
    }
    iperf_calc_scaled_value(bytes, transfer_divisor,
                            &transfer_integer, &transfer_decimal);
    iperf_calc_scaled_value(bandwidth_bps, 1000000ULL,
                            &bandwidth_integer, &bandwidth_decimal);

    if (server)
    {
        iperf_calc_loss_percent(lost, packets, &loss_integer, &loss_decimal);
        IPERF_LOG("[%3d] %llu.%02u-%llu.%02u sec  %llu.%02u %s  "
                  "%llu.%02u Mbits/sec  %llu.%03u ms  "
                  "%llu/%llu (%u.%02u%%)  %llu",
                  IPERF_STREAM_ID,
                  (unsigned long long)(start_ms / 1000),
                  (unsigned int)((start_ms % 1000) / 10),
                  (unsigned long long)(end_ms / 1000),
                  (unsigned int)((end_ms % 1000) / 10),
                  (unsigned long long)transfer_integer, transfer_decimal,
                  transfer_unit,
                  (unsigned long long)bandwidth_integer, bandwidth_decimal,
                  (unsigned long long)(jitter_us / 1000),
                  (unsigned int)(jitter_us % 1000),
                  (unsigned long long)lost,
                  (unsigned long long)packets,
                  loss_integer, loss_decimal,
                  (unsigned long long)out_of_order);
    }
    else
    {
        IPERF_LOG("[%3d] %llu.%02u-%llu.%02u sec  %llu.%02u %s  %llu.%02u Mbits/sec",
                  IPERF_STREAM_ID,
                  (unsigned long long)(start_ms / 1000),
                  (unsigned int)((start_ms % 1000) / 10),
                  (unsigned long long)(end_ms / 1000),
                  (unsigned int)((end_ms % 1000) / 10),
                  (unsigned long long)transfer_integer, transfer_decimal,
                  transfer_unit,
                  (unsigned long long)bandwidth_integer, bandwidth_decimal);
    }
}

static uint64_t iperf_udp_get_u64(const uint32_t *words, unsigned int high_index)
{
    return ((uint64_t)ntohl(words[high_index]) << 32) |
           ntohl(words[high_index + 1]);
}

static void iperf_udp_put_u64(uint32_t *words, unsigned int high_index,
                              uint64_t value)
{
    words[high_index] = htonl((uint32_t)(value >> 32));
    words[high_index + 1] = htonl((uint32_t)value);
}

static uint32_t iperf_udp_u64_to_u32(uint64_t value)
{
    return value > UINT32_MAX ? UINT32_MAX : (uint32_t)value;
}

static uint32_t iperf_udp_finish_id(uint64_t packet_count)
{
    uint32_t sequence = packet_count > INT32_MAX ?
                        INT32_MAX : (uint32_t)packet_count;

    return (uint32_t)(-(int32_t)sequence);
}

static uint32_t iperf_udp_finish_packet_count(uint32_t finish_id)
{
    return 0U - finish_id;
}

static const char *iperf_socket_error_text(int error)
{
    switch (error)
    {
        case EAGAIN:
            return "operation would block";
        case EINVAL:
            return "invalid argument";
        case ENOMEM:
            return "out of memory";
        case EMSGSIZE:
            return "message too large";
        case EADDRINUSE:
            return "address already in use";
        case EADDRNOTAVAIL:
            return "address not available";
        case ENETDOWN:
            return "network is down";
        case ENETUNREACH:
            return "network is unreachable";
        case ENOBUFS:
            return "no buffer space";
        case ECONNREFUSED:
            return "connection refused";
        case EHOSTUNREACH:
            return "host is unreachable";
        default:
            return "socket error";
    }
}

static void iperf_log_socket_error(const char *operation, int error)
{
    IPERF_LOG("%s failed: errno %d (%s)", operation, error,
              iperf_socket_error_text(error));
}

static int iperf_udp_parse_custom_feedback(const uint32_t *words,
                                           unsigned int word_count,
                                           iperf_udp_report_t *report)
{
    uint32_t version;

    if (words == NULL || report == NULL || word_count < 2U ||
        ntohl(words[0]) != IPERF_UDP_FEEDBACK_MAGIC)
    {
        return -1;
    }

    version = ntohl(words[1]);
    if ((version == IPERF_UDP_FEEDBACK_VERSION_1 &&
         word_count != IPERF_UDP_FEEDBACK_WORDS_V1) ||
        (version == IPERF_UDP_FEEDBACK_VERSION_2 &&
         word_count != IPERF_UDP_FEEDBACK_WORDS_V2) ||
        (version != IPERF_UDP_FEEDBACK_VERSION_1 &&
         version != IPERF_UDP_FEEDBACK_VERSION_2)) {
        return -1;
    }

    report->type = ntohl(words[2]);
    if (report->type != IPERF_UDP_FEEDBACK_INTERVAL &&
        report->type != IPERF_UDP_FEEDBACK_FINAL)
    {
        return -1;
    }

    report->start_ms = ntohl(words[3]);
    report->end_ms = ntohl(words[4]);
    if (report->end_ms < report->start_ms)
    {
        return -1;
    }

    report->bytes = iperf_udp_get_u64(words, 5);
    report->jitter_q4 = (uint64_t)ntohl(words[7]) << 4;
    report->lost = iperf_udp_get_u64(words, 8);
    report->packets = iperf_udp_get_u64(words, 10);
    report->out_of_order = version == IPERF_UDP_FEEDBACK_VERSION_2 ?
                           iperf_udp_get_u64(words, 12) : 0U;
    return 0;
}

static int iperf_udp_parse_iperf2_at(const uint32_t *words,
                                     unsigned int word_count,
                                     unsigned int header_index,
                                     iperf_udp_report_t *report)
{
    uint32_t flags;
    uint64_t stop_ms;
    uint64_t stop_sec;
    uint64_t stop_usec;
    uint64_t jitter_sec;
    uint64_t jitter_usec;
    uint64_t jitter_us;

    if (word_count < header_index + IPERF_UDP_IPERF2_SERVER_HEADER_WORDS)
    {
        return -1;
    }

    flags = ntohl(words[header_index]);
    if ((flags & IPERF_UDP_IPERF2_VERSION1_FLAG) == 0 || flags == UINT32_MAX)
    {
        return -1;
    }

    stop_sec = ntohl(words[header_index + 3]);
    stop_usec = ntohl(words[header_index + 4]);
    jitter_sec = ntohl(words[header_index + 8]);
    jitter_usec = ntohl(words[header_index + 9]);
    if (stop_usec >= 1000000ULL || jitter_usec >= 1000000ULL)
    {
        return -1;
    }

    stop_ms = stop_sec * 1000ULL + stop_usec / 1000ULL;
    jitter_us = jitter_sec * 1000000ULL + jitter_usec;
    if (stop_ms > UINT32_MAX || jitter_us > (UINT64_MAX >> 4))
    {
        return -1;
    }

    report->type = IPERF_UDP_FEEDBACK_FINAL;
    report->start_ms = 0;
    report->end_ms = (uint32_t)stop_ms;
    report->bytes = iperf_udp_get_u64(words, header_index + 1);
    report->jitter_q4 = jitter_us << 4;
    report->lost = ntohl(words[header_index + 5]);
    report->packets = ntohl(words[header_index + 7]);
    report->out_of_order = ntohl(words[header_index + 6]);
    return 0;
}

static int iperf_udp_parse_iperf2_feedback(const uint32_t *words,
                                           unsigned int word_count,
                                           iperf_udp_report_t *report)
{
    if (word_count < IPERF_UDP_IPERF2_LEGACY_REPORT_WORDS ||
        (ntohl(words[0]) & IPERF_UDP_FINISH_ID) == 0)
    {
        return -1;
    }

    if (word_count >= IPERF_UDP_IPERF2_REPORT_WORDS &&
        iperf_udp_parse_iperf2_at(words, word_count,
                                  IPERF_UDP_IPERF2_HEADER_INDEX,
                                  report) == 0)
    {
        return 0;
    }

    return iperf_udp_parse_iperf2_at(words, word_count,
                                     IPERF_UDP_IPERF2_LEGACY_HEADER_INDEX,
                                     report);
}

static int iperf_udp_send_iperf2_report(int sock,
                                        const struct sockaddr_in *client,
                                        uint32_t *buffer, int request_size,
                                        uint32_t elapsed_ms,
                                        uint64_t bytes, uint64_t jitter_q4,
                                        uint64_t lost, uint64_t packets,
                                        uint64_t out_of_order)
{
    unsigned int header_index;
    unsigned int response_size;
    unsigned int minimum_size;
    uint64_t jitter_us = (jitter_q4 + 8) >> 4;
    int error = 0;
    int i;
    int sent;

    if (request_size >= (int)(IPERF_UDP_EXTENDED_HEADER_WORDS *
                              sizeof(uint32_t)) &&
        ntohl(buffer[IPERF_UDP_EXTENDED_ID_INDEX]) == UINT32_MAX)
    {
        header_index = IPERF_UDP_IPERF2_HEADER_INDEX;
    }
    else
    {
        header_index = IPERF_UDP_IPERF2_LEGACY_HEADER_INDEX;
    }

    minimum_size = (header_index + IPERF_UDP_IPERF2_SERVER_HEADER_WORDS) *
                   sizeof(uint32_t);
    response_size = request_size > (int)minimum_size ?
                    (unsigned int)request_size : minimum_size;
    if ((unsigned int)request_size < response_size)
    {
        memset((uint8_t *)buffer + request_size, 0,
               response_size - (unsigned int)request_size);
    }

    buffer[header_index] = htonl(IPERF_UDP_IPERF2_REPORT_FLAGS);
    iperf_udp_put_u64(buffer, header_index + 1, bytes);
    buffer[header_index + 3] = htonl(elapsed_ms / 1000U);
    buffer[header_index + 4] = htonl((elapsed_ms % 1000U) * 1000U);
    buffer[header_index + 5] = htonl(iperf_udp_u64_to_u32(lost));
    buffer[header_index + 6] = htonl(iperf_udp_u64_to_u32(out_of_order));
    buffer[header_index + 7] = htonl(iperf_udp_u64_to_u32(packets));
    buffer[header_index + 8] = htonl(iperf_udp_u64_to_u32(
                                        jitter_us / 1000000ULL));
    buffer[header_index + 9] = htonl((uint32_t)(jitter_us % 1000000ULL));

    for (i = 0; i < IPERF_UDP_REPORT_RETRIES; i++)
    {
        sent = sendto(sock, buffer, response_size, 0,
                      (const struct sockaddr *)client, sizeof(*client));
        if (sent == (int)response_size)
        {
            return 0;
        }
        error = sent < 0 ? errno : EMSGSIZE;
    }

    iperf_log_socket_error("iperf2 UDP report send", error);
    return -1;
}

static void iperf_udp_send_feedback(int sock,
                                    const struct sockaddr_in *client,
                                    uint32_t type,
                                    uint32_t start_ms, uint32_t end_ms,
                                    uint64_t bytes, uint64_t jitter_q4,
                                    uint64_t lost, uint64_t packets,
                                    uint64_t out_of_order,
                                    uint32_t version,
                                    int retries)
{
    uint32_t feedback[IPERF_UDP_FEEDBACK_WORDS_V2];
    unsigned int word_count;
    uint64_t jitter_us = (jitter_q4 + 8) >> 4;
    int i;

    if (version != IPERF_UDP_FEEDBACK_VERSION_2) {
        version = IPERF_UDP_FEEDBACK_VERSION_1;
    }
    word_count = version == IPERF_UDP_FEEDBACK_VERSION_2 ?
                 IPERF_UDP_FEEDBACK_WORDS_V2 : IPERF_UDP_FEEDBACK_WORDS_V1;

    feedback[0] = htonl(IPERF_UDP_FEEDBACK_MAGIC);
    feedback[1] = htonl(version);
    feedback[2] = htonl(type);
    feedback[3] = htonl(start_ms);
    feedback[4] = htonl(end_ms);
    iperf_udp_put_u64(feedback, 5, bytes);
    feedback[7] = htonl((uint32_t)(jitter_us > UINT32_MAX ?
                                    UINT32_MAX : jitter_us));
    iperf_udp_put_u64(feedback, 8, lost);
    iperf_udp_put_u64(feedback, 10, packets);
    if (version == IPERF_UDP_FEEDBACK_VERSION_2) {
        iperf_udp_put_u64(feedback, 12, out_of_order);
    }

    for (i = 0; i < retries; i++)
    {
        sendto(sock, feedback, word_count * sizeof(uint32_t), 0,
               (const struct sockaddr *)client, sizeof(*client));
    }
}

static int iperf_udp_receive_feedback(int sock,
                                      const struct sockaddr_in *server,
                                      int *final_received)
{
    uint32_t feedback[IPERF_UDP_RECEIVE_WORDS];
    struct sockaddr_in sender;
    socklen_t sender_len;
    int received = 0;

    while (!*final_received)
    {
        iperf_udp_report_t report;
        unsigned int word_count;
        int size;

        memset(&sender, 0, sizeof(sender));
        sender_len = sizeof(sender);
        size = recvfrom(sock, feedback, sizeof(feedback), MSG_DONTWAIT,
                        (struct sockaddr *)&sender, &sender_len);
        if (size < 0)
        {
            int error = errno;

            if (error != EWOULDBLOCK && error != EAGAIN)
            {
                iperf_log_socket_error("UDP feedback receive", error);
                return -1;
            }
            break;
        }
        if (sender.sin_addr.s_addr != server->sin_addr.s_addr ||
            sender.sin_port != server->sin_port)
        {
            continue;
        }

        word_count = (unsigned int)size / sizeof(uint32_t);
        if (iperf_udp_parse_custom_feedback(feedback, word_count, &report) < 0 &&
            iperf_udp_parse_iperf2_feedback(feedback, word_count, &report) < 0)
        {
            continue;
        }

        received++;
        if (report.type == IPERF_UDP_FEEDBACK_FINAL)
        {
            IPERF_LOG("Server Report:");
            iperf_print_udp_header(1);
            iperf_print_udp_report(report.start_ms, report.end_ms,
                                   report.bytes, report.jitter_q4,
                                   report.lost, report.packets,
                                   report.out_of_order, 1);
            *final_received = 1;
        }
    }

    return received;
}

static void iperf_print_tcp_report(uint64_t start_ms, uint64_t end_ms,
                                   uint64_t bytes)
{
    iperf_print_udp_report(start_ms, end_ms, bytes, 0, 0, 0, 0, 0);
}

static void iperf_print_tcp_client_summary(uint64_t bytes,
                                           uint64_t elapsed_ms) {
    IPERF_LOG("Client Summary:");
    iperf_print_tcp_header();
    iperf_print_tcp_report(0, elapsed_ms, bytes);
}

static void iperf_print_tcp_server_report(uint64_t interval_bytes,
                                          uint64_t total_bytes,
                                          uint64_t interval_ms,
                                          uint64_t total_ms) {
    uint64_t start_ms = total_ms > interval_ms ? total_ms - interval_ms : 0;

    if (total_bytes == interval_bytes) {
        IPERF_LOG("Server Report:");
        iperf_print_tcp_header();
    }
    iperf_print_tcp_report(start_ms, total_ms, interval_bytes);
}

static void iperf_print_tcp_server_summary(uint64_t bytes,
                                           uint64_t elapsed_ms) {
    IPERF_LOG("Server Summary:");
    iperf_print_tcp_header();
    iperf_print_tcp_report(0, elapsed_ms, bytes);
}

static void iperf_udp_client(void *thread_param)
{
    int sock = -1;
    int ret;
    int final_received = 0;
    int feedback_received = 0;
    int finish_sent = 0;
    int network_failed = 0;
    int send_error_logged = 0;
    int last_send_error = 0;
    int attempt;
    int send_size;
    uint32_t *buffer = NULL;
    struct sockaddr_in server;
    uint32_t packet_count = 0;
    uint32_t tick, start_tick, report_tick, wait_tick, finish_tick;
    uint64_t interval_sent = 0;
    uint64_t total_sent = 0;
    uint64_t send_failures = 0;
    uint64_t finish_send_failures = 0;
    uint64_t desired_elapsed_ms;

    (void)thread_param;

    send_size = (int)param.udp_datagram_size;

    memset(&server, 0, sizeof(server));
    server.sin_len = sizeof(server);
    server.sin_family = PF_INET;
    server.sin_port = htons(param.port);
    server.sin_addr.s_addr = inet_addr(param.host);
    if (server.sin_addr.s_addr == INADDR_NONE)
    {
        IPERF_LOG("Invalid IPv4 address: %s", param.host);
        goto __exit;
    }

    buffer = malloc(IPERF_BUFSZ);
    if (buffer == NULL)
    {
        IPERF_LOG("No memory!");
        goto __exit;
    }
    memset(buffer, 0x00, IPERF_BUFSZ);
    sock = socket(PF_INET, SOCK_DGRAM, 0);
    if (sock < 0)
    {
        iperf_log_socket_error("UDP socket creation", errno);
        goto __exit;
    }
    if (connect(sock, (const struct sockaddr *)&server, sizeof(server)) < 0)
    {
        iperf_log_socket_error("UDP connect", errno);
        goto __exit;
    }

    IPERF_LOG("Client connecting to %s, UDP port %d", param.host, param.port);
    IPERF_LOG("Sending %d byte datagrams, target %llu bits/sec",
              send_size,
              (unsigned long long)param.bandwidth_bps);
    IPERF_LOG("Client Report:");
    iperf_print_udp_header(0);
    start_tick = sys_now();
    report_tick = start_tick;
    while (!iperf_stop_requested())
    {
        tick = sys_now();
        ret = iperf_udp_receive_feedback(sock, &server, &final_received);
        if (ret < 0)
        {
            network_failed = 1;
            break;
        }
        feedback_received += ret;
        if ((uint32_t)(tick - start_tick) >= param.duration_ms)
        {
            break;
        }
        if ((uint32_t)(tick - report_tick) >= param.interval_ms) {
            iperf_print_udp_report((uint32_t)(report_tick - start_tick),
                                   (uint32_t)(tick - start_tick),
                                   interval_sent, 0, 0, 0, 0, 0);
            report_tick = tick;
            interval_sent = 0;
        }

        desired_elapsed_ms = total_sent * 8ULL * 1000ULL /
                             param.bandwidth_bps;
        if (desired_elapsed_ms > (uint32_t)(tick - start_tick))
        {
            uint64_t delay_ms = desired_elapsed_ms -
                                (uint32_t)(tick - start_tick);

            sys_arch_msleep((uint32_t)(delay_ms > 10 ? 10 : delay_ms));
            continue;
        }

        if (packet_count == INT32_MAX)
        {
            IPERF_LOG("UDP packet sequence limit reached");
            break;
        }

        /*
         * The custom feedback request is only effective on a peer that accepts
         * REQUEST_INDEX+2 words (64 bytes); the V2 marker at word 16 needs 68.
         * For smaller datagrams these writes stay in the buffer but beyond the
         * sent length, so the packet carries only the iperf2 id/timestamp
         * header. Below 12 bytes even that header is truncated and only the
         * leading bytes of the id field go out.
         */
        buffer[0] = htonl(packet_count);
        buffer[1] = htonl(tick / 1000);
        buffer[2] = htonl((tick % 1000) * 1000);
        buffer[IPERF_UDP_EXTENDED_ID_INDEX] = 0;
        buffer[IPERF_UDP_REQUEST_INDEX] = htonl(IPERF_UDP_REQUEST_MAGIC);
        buffer[IPERF_UDP_REQUEST_INDEX + 1] = htonl(param.interval_ms);
        buffer[IPERF_UDP_REQUEST_FEEDBACK_VERSION_INDEX] =
            htonl(IPERF_UDP_FEEDBACK_VERSION_2);
        ret = send(sock, buffer, send_size, 0);
        if (ret == send_size)
        {
            packet_count++;
            interval_sent += (uint64_t)ret;
            total_sent += ret;
        }
        else
        {
            last_send_error = ret < 0 ? errno : EMSGSIZE;
            send_failures++;
            if (!send_error_logged)
            {
                iperf_log_socket_error("UDP data send", last_send_error);
                send_error_logged = 1;
            }
            if (total_sent == 0)
            {
                network_failed = 1;
                break;
            }
            sys_arch_msleep(10);
        }
    }

    tick = sys_now();
    if (interval_sent > 0 && tick != report_tick) {
        iperf_print_udp_report((uint32_t)(report_tick - start_tick),
                               (uint32_t)(tick - start_tick),
                               interval_sent, 0, 0, 0, 0, 0);
    }
    if (total_sent > 0) {
        IPERF_LOG("Client Summary:");
        iperf_print_udp_header(0);
        iperf_print_udp_report(0, (uint32_t)(tick - start_tick),
                               total_sent, 0, 0, 0, 0, 0);
    }
    IPERF_LOG("UDP client sent %u datagrams, %llu bytes; send failures: %llu",
              (unsigned int)packet_count, (unsigned long long)total_sent,
              (unsigned long long)send_failures);
    if (network_failed || total_sent == 0)
    {
        if (total_sent == 0)
        {
            IPERF_LOG("No UDP data was sent; server report wait skipped");
        }
        goto __exit;
    }

    buffer[0] = htonl(iperf_udp_finish_id(packet_count));
    buffer[1] = htonl(tick / 1000);
    buffer[2] = htonl((tick % 1000) * 1000);
    buffer[IPERF_UDP_EXTENDED_ID_INDEX] = htonl(UINT32_MAX);
    buffer[IPERF_UDP_REQUEST_INDEX] = htonl(IPERF_UDP_REQUEST_MAGIC);
    buffer[IPERF_UDP_REQUEST_INDEX + 1] = htonl(param.interval_ms);
    buffer[IPERF_UDP_REQUEST_FEEDBACK_VERSION_INDEX] =
        htonl(IPERF_UDP_FEEDBACK_VERSION_2);

    for (attempt = 0; attempt < IPERF_UDP_FINISH_SEND_ATTEMPTS; attempt++)
    {
        ret = send(sock, buffer, send_size, 0);
        if (ret == send_size)
        {
            finish_sent = 1;
            break;
        }
        last_send_error = ret < 0 ? errno : EMSGSIZE;
        finish_send_failures++;
        sys_arch_msleep(10);
    }
    if (!finish_sent)
    {
        iperf_log_socket_error("UDP finish send", last_send_error);
        IPERF_LOG("UDP finish send failures: %llu",
                  (unsigned long long)finish_send_failures);
        goto __exit;
    }

    wait_tick = sys_now();
    finish_tick = wait_tick;
    while (!final_received &&
           (uint32_t)(sys_now() - wait_tick) < IPERF_UDP_FINAL_WAIT_MS)
    {
        tick = sys_now();
        ret = iperf_udp_receive_feedback(sock, &server, &final_received);
        if (ret < 0)
        {
            network_failed = 1;
            break;
        }
        feedback_received += ret;
        if (!final_received)
        {
            if ((uint32_t)(tick - finish_tick) >=
                IPERF_UDP_FINISH_RETRY_MS)
            {
                ret = send(sock, buffer, send_size, 0);
                if (ret != send_size)
                {
                    last_send_error = ret < 0 ? errno : EMSGSIZE;
                    finish_send_failures++;
                }
                finish_tick = tick;
            }
            sys_arch_msleep(10);
        }
    }
    if (!final_received && !network_failed)
    {
        IPERF_LOG("UDP server report timeout%s",
                  feedback_received ? " (final report missing)" : "");
    }
    if (finish_send_failures > 0)
    {
        IPERF_LOG("UDP finish send failures: %llu (last errno: %d)",
                  (unsigned long long)finish_send_failures,
                  last_send_error);
    }

__exit:
    iperf_request_stop();
    if (sock >= 0)
    {
        close(sock);
    }
    if (buffer != NULL)
    {
        free(buffer);
    }
    IPERF_LOG("iperf udp client exit");
    os_thread_delete(NULL);
}

static void iperf_udp_server(void *thread_param)
{
    int sock = -1;
    uint32_t *buffer = NULL;
    iperf_udp_sequence_tracker_t *sequence_tracker = NULL;
    struct sockaddr_in server;
    struct sockaddr_in sender;
    struct sockaddr_in session_sender;
    socklen_t sender_len;
    int r_size;
    uint64_t interval_recvlen = 0;
    uint64_t feedback_recvlen = 0;
    uint64_t total_recvlen = 0;
    uint32_t start_tick = 0;
    uint32_t report_tick = 0;
    uint32_t feedback_tick = 0;
    uint32_t feedback_interval_ms = 0;
    uint64_t total_received = 0;
    uint64_t total_lost = 0;
    uint64_t total_out_of_order = 0;
    uint64_t report_received = 0;
    uint64_t report_lost = 0;
    uint64_t report_out_of_order = 0;
    uint64_t feedback_received = 0;
    uint64_t feedback_lost = 0;
    uint64_t feedback_out_of_order = 0;
    uint64_t jitter_q4 = 0;
    int64_t previous_transit_us = 0;
    uint32_t pcount = 0;
    uint32_t feedback_version = IPERF_UDP_FEEDBACK_VERSION_1;
    int session_datagram_size = IPERF_UDP_SEND_SIZE;
    int jitter_started = 0;
    int session_active = 0;
    int feedback_enabled = 0;
    uint32_t tick;
    struct timeval timeout;

    (void)thread_param;

    sequence_tracker = malloc(sizeof(*sequence_tracker));
    if (sequence_tracker == NULL)
    {
        IPERF_LOG("No memory for UDP sequence tracker!");
        goto __exit;
    }
    iperf_udp_sequence_reset(sequence_tracker);

    buffer = malloc(IPERF_BUFSZ);
    if (buffer == NULL)
    {
        IPERF_LOG("No memory!");
        goto __exit;
    }
    sock = socket(PF_INET, SOCK_DGRAM, 0);
    if (sock < 0)
    {
        iperf_log_socket_error("UDP server socket creation", errno);
        goto __exit;
    }

    memset(&server, 0, sizeof(server));
    memset(&sender, 0, sizeof(sender));
    memset(&session_sender, 0, sizeof(session_sender));
    server.sin_len = sizeof(server);
    server.sin_family = PF_INET;
    server.sin_port = htons(param.local_port);
    server.sin_addr.s_addr = INADDR_ANY;

    timeout.tv_sec = 0;
    timeout.tv_usec = 200000;
    if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == -1)
    {
        iperf_log_socket_error("UDP server receive timeout setup", errno);
        goto __exit;
    }
    if (bind(sock, (struct sockaddr *)&server, sizeof(struct sockaddr_in)) < 0)
    {
        iperf_log_socket_error("UDP server bind", errno);
        goto __exit;
    }
    IPERF_LOG("Server listening on UDP port %d", param.local_port);
    while (!iperf_stop_requested())
    {
        sender_len = sizeof(sender);
        r_size = recvfrom(sock, buffer, IPERF_BUFSZ, 0,
                          (struct sockaddr *)&sender, &sender_len);
        tick = sys_now();

        if (r_size >= (int)IPERF_UDP_MIN_HEADER_SIZE)
        {
            uint64_t packet_lost = 0;
            iperf_udp_sequence_result_t sequence_result;

            pcount = ntohl(buffer[0]);
            if (session_active &&
                (sender.sin_addr.s_addr != session_sender.sin_addr.s_addr ||
                 sender.sin_port != session_sender.sin_port))
            {
                continue;
            }
            if (pcount & IPERF_UDP_FINISH_ID)
            {
                if (session_active)
                {
                    uint32_t elapsed_ms = (uint32_t)(tick - start_tick);
                    uint64_t finish_packet_count =
                        iperf_udp_finish_packet_count(pcount);
                    uint64_t interval_received;
                    uint64_t interval_lost;
                    uint64_t interval_packets;
                    uint64_t interval_out_of_order;
                    uint64_t total_packets;

                    total_lost += iperf_udp_sequence_finalize(
                            sequence_tracker, finish_packet_count);
                    total_packets = total_received + total_lost;
                    interval_received = total_received - report_received;
                    interval_lost = total_lost - report_lost;
                    interval_packets = interval_received + interval_lost;
                    interval_out_of_order = total_out_of_order -
                                            report_out_of_order;

                    if (interval_recvlen > 0 || interval_packets > 0)
                    {
                        iperf_print_udp_report((uint32_t)(report_tick - start_tick),
                                               (uint32_t)(tick - start_tick),
                                               interval_recvlen, jitter_q4,
                                               interval_lost, interval_packets,
                                               interval_out_of_order, 1);
                    }
                    iperf_print_udp_report(0, elapsed_ms,
                                           total_recvlen, jitter_q4,
                                           total_lost, total_packets,
                                           total_out_of_order, 1);
                    iperf_udp_send_iperf2_report(sock, &session_sender,
                                                 buffer, r_size, elapsed_ms,
                                                 total_recvlen, jitter_q4,
                                                 total_lost, total_packets,
                                                 total_out_of_order);
                    if (feedback_enabled)
                    {
                        iperf_udp_send_feedback(sock, &session_sender,
                                                IPERF_UDP_FEEDBACK_FINAL,
                                                0, elapsed_ms,
                                                total_recvlen, jitter_q4,
                                                total_lost, total_packets,
                                                total_out_of_order,
                                                feedback_version,
                                                IPERF_UDP_REPORT_RETRIES);
                    }
                }
                total_recvlen = 0;
                interval_recvlen = 0;
                feedback_recvlen = 0;
                total_received = 0;
                total_lost = 0;
                total_out_of_order = 0;
                report_received = 0;
                report_lost = 0;
                report_out_of_order = 0;
                feedback_received = 0;
                feedback_lost = 0;
                feedback_out_of_order = 0;
                feedback_interval_ms = 0;
                jitter_q4 = 0;
                previous_transit_us = 0;
                jitter_started = 0;
                session_active = 0;
                feedback_enabled = 0;
                feedback_version = IPERF_UDP_FEEDBACK_VERSION_1;
                iperf_udp_sequence_reset(sequence_tracker);
                continue;
            }

            if (!session_active)
            {
                start_tick = tick;
                report_tick = tick;
                feedback_tick = tick;
                session_sender = sender;
                session_datagram_size = r_size;
                feedback_enabled = 0;
                feedback_version = IPERF_UDP_FEEDBACK_VERSION_1;
                iperf_udp_sequence_reset(sequence_tracker);
                if (r_size >= (int)((IPERF_UDP_REQUEST_INDEX + 2) *
                                    sizeof(uint32_t)) &&
                    ntohl(buffer[IPERF_UDP_REQUEST_INDEX]) ==
                        IPERF_UDP_REQUEST_MAGIC)
                {
                    feedback_interval_ms =
                        ntohl(buffer[IPERF_UDP_REQUEST_INDEX + 1]);
                    if (feedback_interval_ms > 0)
                    {
                        feedback_enabled = 1;
                    }
                    if (r_size >= (int)((
                            IPERF_UDP_REQUEST_FEEDBACK_VERSION_INDEX + 1U) *
                            sizeof(uint32_t)) &&
                        ntohl(buffer[IPERF_UDP_REQUEST_FEEDBACK_VERSION_INDEX]) >=
                            IPERF_UDP_FEEDBACK_VERSION_2)
                    {
                        feedback_version = IPERF_UDP_FEEDBACK_VERSION_2;
                    }
                }
                session_active = 1;
                IPERF_LOG("Client connected from %s, UDP port %d",
                          inet_ntoa(sender.sin_addr), ntohs(sender.sin_port));
                iperf_print_udp_header(1);
            }

            sequence_result = iperf_udp_sequence_receive(
                    sequence_tracker, pcount, &packet_lost);
            total_lost += packet_lost;
            if (sequence_result != IPERF_UDP_SEQUENCE_DUPLICATE)
            {
                uint64_t send_us = (uint64_t)ntohl(buffer[1]) * 1000000ULL +
                                   ntohl(buffer[2]);
                int64_t transit_us = (int64_t)((uint64_t)tick * 1000ULL) -
                                     (int64_t)send_us;

                if (jitter_started)
                {
                    uint64_t delta_us = transit_us >= previous_transit_us ?
                        (uint64_t)(transit_us - previous_transit_us) :
                        (uint64_t)(previous_transit_us - transit_us);

                    jitter_q4 = jitter_q4 + delta_us -
                                ((jitter_q4 + 8) >> 4);
                }
                else
                {
                    jitter_started = 1;
                }
                previous_transit_us = transit_us;

                total_received++;
                if (sequence_result == IPERF_UDP_SEQUENCE_OUT_OF_ORDER)
                {
                    total_out_of_order++;
                }
                interval_recvlen += r_size;
                feedback_recvlen += r_size;
                total_recvlen += r_size;
            }
        }

        if (session_active &&
            (uint32_t)(tick - report_tick) >= param.interval_ms)
        {
            uint64_t interval_received = total_received - report_received;
            uint64_t interval_lost = total_lost - report_lost;
            uint64_t interval_packets = interval_received + interval_lost;
            uint64_t interval_out_of_order = total_out_of_order -
                                             report_out_of_order;

            iperf_print_udp_report((uint32_t)(report_tick - start_tick),
                                   (uint32_t)(tick - start_tick),
                                   interval_recvlen, jitter_q4,
                                   interval_lost, interval_packets,
                                   interval_out_of_order, 1);
            report_tick = tick;
            interval_recvlen = 0;
            report_received = total_received;
            report_lost = total_lost;
            report_out_of_order = total_out_of_order;
        }
        if (session_active && feedback_enabled &&
            (uint32_t)(tick - feedback_tick) >= feedback_interval_ms)
        {
            uint64_t feedback_interval_received = total_received -
                                                  feedback_received;
            uint64_t feedback_interval_lost = total_lost - feedback_lost;
            uint64_t feedback_interval_packets = feedback_interval_received +
                                                 feedback_interval_lost;
            uint64_t feedback_interval_out_of_order = total_out_of_order -
                                                       feedback_out_of_order;

            iperf_udp_send_feedback(sock, &session_sender,
                                    IPERF_UDP_FEEDBACK_INTERVAL,
                                    (uint32_t)(feedback_tick - start_tick),
                                    (uint32_t)(tick - start_tick),
                                    feedback_recvlen, jitter_q4,
                                    feedback_interval_lost,
                                    feedback_interval_packets,
                                    feedback_interval_out_of_order,
                                    feedback_version, 1);
            feedback_tick = tick;
            feedback_recvlen = 0;
            feedback_received = total_received;
            feedback_lost = total_lost;
            feedback_out_of_order = total_out_of_order;
        }
    }
    if (session_active)
    {
        uint32_t elapsed_ms;
        uint64_t interval_received;
        uint64_t interval_lost;
        uint64_t interval_packets;
        uint64_t interval_out_of_order;
        uint64_t total_packets;

        tick = sys_now();
        elapsed_ms = (uint32_t)(tick - start_tick);
        if (sequence_tracker->initialized)
        {
            total_lost += iperf_udp_sequence_finalize(
                    sequence_tracker,
                    sequence_tracker->highest_packet_id + 1U);
        }
        total_packets = total_received + total_lost;
        interval_received = total_received - report_received;
        interval_lost = total_lost - report_lost;
        interval_packets = interval_received + interval_lost;
        interval_out_of_order = total_out_of_order - report_out_of_order;
        if (interval_recvlen > 0 || interval_packets > 0)
        {
            iperf_print_udp_report((uint32_t)(report_tick - start_tick),
                                   (uint32_t)(tick - start_tick),
                                   interval_recvlen, jitter_q4,
                                   interval_lost, interval_packets,
                                   interval_out_of_order, 1);
        }
        iperf_print_udp_report(0, elapsed_ms,
                               total_recvlen, jitter_q4,
                               total_lost, total_packets,
                               total_out_of_order, 1);
        buffer[0] = htonl(iperf_udp_finish_id(total_packets));
        buffer[1] = htonl(tick / 1000U);
        buffer[2] = htonl((tick % 1000U) * 1000U);
        buffer[IPERF_UDP_EXTENDED_ID_INDEX] = htonl(UINT32_MAX);
        iperf_udp_send_iperf2_report(sock, &session_sender, buffer,
                                     session_datagram_size, elapsed_ms,
                                     total_recvlen, jitter_q4,
                                     total_lost, total_packets,
                                     total_out_of_order);
        if (feedback_enabled)
        {
            iperf_udp_send_feedback(sock, &session_sender,
                                    IPERF_UDP_FEEDBACK_FINAL,
                                    0, elapsed_ms,
                                    total_recvlen, jitter_q4,
                                    total_lost, total_packets,
                                    total_out_of_order,
                                    feedback_version,
                                    IPERF_UDP_REPORT_RETRIES);
        }
    }

__exit:
    iperf_request_stop();
    if (buffer != NULL)
    {
        free(buffer);
    }
    if (sequence_tracker != NULL)
    {
        free(sequence_tracker);
    }
    if (sock >= 0)
    {
        close(sock);
    }
    IPERF_LOG("iperf udp server exit");
    os_thread_delete(NULL);
}

static void iperf_client(void *thread_param)
{
    int i;
    int sock;
    int ret;
    int tips = 1;
    uint8_t *send_buf;
    uint64_t sentlen;
    uint64_t total_sent;
    uint64_t tick1, tick2, connect_tick;
    struct sockaddr_in addr;

    send_buf = (uint8_t *) malloc(IPERF_BUFSZ);
    if (!send_buf)
    {
        iperf_request_stop();
        return;
    }

    for (i = 0; i < IPERF_BUFSZ; i ++)
        send_buf[i] = i & 0xff;

    while (!iperf_stop_requested())
    {
        sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock < 0)
        {
            IPERF_LOG("create socket failed!");
            sys_arch_msleep(1000);
            continue;
        }

        {
            struct timeval send_timeout;

            /* Bound the blocking sends so iperf stop can join the worker
             * even when the peer stops reading. */
            send_timeout.tv_sec = 0;
            send_timeout.tv_usec = 200000;
            (void)setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
                             &send_timeout, sizeof(send_timeout));
        }

        addr.sin_family = PF_INET;
        addr.sin_port = htons(param.port);
        addr.sin_addr.s_addr = inet_addr((char *)param.host);

        ret = connect(sock, (const struct sockaddr *)&addr, sizeof(addr));
        if (ret == -1)
        {
            if (tips)
            {
                IPERF_LOG("Connect to iperf server faile, Waiting for the server to open!");
                tips = 0;
            }
            close(sock);
            sys_arch_msleep(1000);
            continue;
        }

        IPERF_LOG("Connect to iperf server successful!");
        sentlen = 0;
        total_sent = 0;

        tick1 = sys_now();
        connect_tick = tick1;
        while (!iperf_stop_requested())
        {
            tick2 = sys_now();
            if (tick2 - connect_tick >= param.duration_ms)
            {
                iperf_request_stop();
                break;
            }
            if (tick2 - tick1 >= 1000)
            {
                long data;
                int integer, decimal;
                data = sentlen * 1000 / 125 / (tick2 - tick1);
                integer = data/1000;
                decimal = data%1000;
                IPERF_LOG("%d.%03d0 Mbps!", integer, decimal);
                tick1 = tick2;
                sentlen = 0;
            }

            ret = send(sock, send_buf, (int)param.tcp_send_size, 0);
            if (ret > 0)
            {
                sentlen += ret;
                total_sent += ret;
            }
            if (ret < 0)
            {
                if (errno == EWOULDBLOCK || errno == EAGAIN)
                {
                    /* Send timeout: re-check duration and stop request. */
                    continue;
                }
                break;
            }
        }

        tick2 = sys_now();
        if (sentlen > 0 && tick2 > tick1)
        {
            unsigned int integer, decimal;

            iperf_calc_bandwidth(sentlen, tick2 - tick1, &integer, &decimal);
            IPERF_LOG("%u.%03u0 Mbps!", integer, decimal);
        }
        if (total_sent > 0)
        {
            iperf_print_tcp_client_summary(total_sent,
                                           tick2 - connect_tick);
        }

        close(sock);
        IPERF_LOG("Disconnected, iperf server shut down!");
        tips = 1;
    }
    iperf_request_stop();
    free(send_buf);
    IPERF_LOG(" iperf tcp client exit");
    os_thread_delete(NULL);
}

static void iperf_server(void *thread_param)
{
    uint8_t *tmp_recv_data=NULL;
    socklen_t sin_size;
    uint64_t tick1, tick2;
    int sock = -1, connected, bytes_received;
    uint64_t recvlen;
    uint64_t total_recvlen;
    uint64_t connect_tick;
    struct sockaddr_in server_addr, client_addr;
    fd_set readset;
    struct timeval timeout;
    struct timeval recv_timeout;

    tmp_recv_data = (uint8_t *)malloc(IPERF_BUFSZ);
    if (tmp_recv_data == NULL)
    {
        IPERF_LOG("No memory!");
        goto __exit;
    }

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        IPERF_LOG("Socket error!");
        goto __exit;
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(param.local_port);
    server_addr.sin_addr.s_addr = INADDR_ANY;
    memset(&(server_addr.sin_zero), 0x0, sizeof(server_addr.sin_zero));

    if (bind(sock, (struct sockaddr *)&server_addr, sizeof(struct sockaddr)) == -1)
    {
        IPERF_LOG("Unable to bind!");
        goto __exit;
    }

    if (listen(sock, 5) == -1)
    {
        IPERF_LOG("Listen error!");
        goto __exit;
    }
    IPERF_LOG("iperf tcp listening ......");
    timeout.tv_sec = 3;
    timeout.tv_usec = 0;

    while (!iperf_stop_requested())
    {
        FD_ZERO(&readset);
        FD_SET(sock, &readset);

        if (select(sock + 1, &readset, NULL, NULL, &timeout) == 0)
            continue;

        sin_size = sizeof(struct sockaddr_in);

        connected = accept(sock, (struct sockaddr *)&client_addr, &sin_size);
        if (connected < 0)
        {
            continue;
        }

        IPERF_LOG("new client connected from (%s, %d)",
                   inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

        {
            int flag = 1;

            setsockopt(connected,
                       IPPROTO_TCP,     /* set option at TCP level */
                       TCP_NODELAY,     /* name of option */
                       (void *) &flag,  /* the cast is historical cruft */
                       sizeof(int));    /* length of option value */
        }

        /* Bound the blocking recv so a stop request (and the join in
         * iperf stop) is not delayed until the peer closes the socket. */
        recv_timeout.tv_sec = 0;
        recv_timeout.tv_usec = 200000;
        (void)setsockopt(connected, SOL_SOCKET, SO_RCVTIMEO,
                         &recv_timeout, sizeof(recv_timeout));

        recvlen = 0;
        total_recvlen = 0;
        tick1 = sys_now();
        connect_tick = tick1;
        while (!iperf_stop_requested())
        {
            bytes_received = recv(connected, tmp_recv_data, IPERF_BUFSZ, 0);
            if (bytes_received < 0)
            {
                int error = errno;

                if (error == EWOULDBLOCK || error == EAGAIN)
                {
                    /* Receive timeout: re-check the stop request. */
                    continue;
                }
                break;
            }
            if (bytes_received == 0)
            {
                break;
            }

            recvlen += bytes_received;
            total_recvlen += bytes_received;

            tick2 = sys_now();
            if (tick2 - tick1 >= 1000)
            {
                iperf_print_tcp_server_report(recvlen, total_recvlen,
                                              tick2 - tick1, tick2 - connect_tick);
                tick1 = tick2;
                recvlen = 0;
            }
        }
        if (total_recvlen > 0)
        {
            tick2 = sys_now();
            iperf_print_tcp_server_summary(total_recvlen, tick2 - connect_tick);
        }
        IPERF_LOG("client disconnected (%s, %d)",
                   inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
        if (connected >= 0) close(connected);
        connected = -1;
    }

__exit:
    iperf_request_stop();
    if (sock >= 0)
        close(sock);

    if (tmp_recv_data!=NULL)
        free(tmp_recv_data);
    IPERF_LOG(" iperf tcp server exit");
    os_thread_delete(NULL);
}

static void iperf_usage(void)
{
    IPERF_LOG("Usage: iperf [-u] [-s|-c host] [-p port] [-i seconds] [-b bandwidth] [-t seconds] [-l length]");
    IPERF_LOG("       iperf [-h| stop]");
    IPERF_LOG("Client/Server:");
    IPERF_LOG("  -p #         server port to listen on/connect to");
    IPERF_LOG("  -i #         UDP report interval in seconds (default 1)");
    IPERF_LOG("Server specific:");
    IPERF_LOG("  -s           run in server mode");
    IPERF_LOG("Client specific:");
    IPERF_LOG("  -c <host>    run in client mode, connecting to <host>");
    IPERF_LOG("  -b #         UDP target bandwidth in bits/sec (default 1M)");
    IPERF_LOG("               K/M/G suffixes are supported");
    IPERF_LOG("  -t #         client test duration in seconds (default 10)");
    IPERF_LOG("  -l #         UDP datagram size / TCP write size in bytes (client only)");
    IPERF_LOG("               default 1470 for UDP, 32768 for TCP; max 32768; K/M are");
    IPERF_LOG("               1000-based. UDP datagrams below 12 bytes carry no complete");
    IPERF_LOG("               iperf header, so peer statistics may be unreliable.");
    IPERF_LOG("Miscellaneous:");
    IPERF_LOG("  -h           print this message and quit");
    IPERF_LOG("  stop         stop iperf program");
    IPERF_LOG("  -u           testing UDP protocol");
    IPERF_LOG("Examples:");
    IPERF_LOG("  iperf -u -s -i 2");
    IPERF_LOG("  iperf -u -c 192.168.1.10 -i 1 -b 10M -t 10");
    IPERF_LOG("  iperf -c 192.168.1.10 -t 30");
    IPERF_LOG("  iperf -u -c 192.168.1.10 -l 500 -b 1M -t 10");
    IPERF_LOG("  iperf -c 192.168.1.10 -l 1500 -t 10");
    IPERF_LOG("  iperf_duplex -c 192.168.1.10   (server and client together)");
}

static void iperf_duplex_usage(void)
{
    IPERF_LOG("Usage: iperf_duplex -c <peer> [-p <peer_port>] [-lp <local_port>]");
    IPERF_LOG("                   [-i seconds] [-b bandwidth] [-t seconds] [-l length]");
    IPERF_LOG("       iperf_duplex [-h| stop]");
    IPERF_LOG("Run an iperf UDP server and an iperf UDP client at the same time:");
    IPERF_LOG("the server listens on <local_port>, the client sends to <peer>:<peer_port>.");
    IPERF_LOG("Both ports default to 5001. Run this command on two peers against each");
    IPERF_LOG("other, or against a PC running 'iperf -u -s' and 'iperf -u -c <board>'.");
    IPERF_LOG("Options:");
    IPERF_LOG("  -c <peer>    peer IPv4 address to send to (required)");
    IPERF_LOG("  -p #         peer UDP port to connect to (default 5001)");
    IPERF_LOG("  -lp #        local UDP port the server listens on (default 5001)");
    IPERF_LOG("  -i #         report interval in seconds (default 1)");
    IPERF_LOG("  -b #         client target bandwidth in bits/sec (default 1M)");
    IPERF_LOG("               K/M/G suffixes are supported");
    IPERF_LOG("  -t #         client test duration in seconds (default 10)");
    IPERF_LOG("  -l #         UDP datagram size in bytes (default 1470, max 32768)");
    IPERF_LOG("  -u           accepted for compatibility; duplex always uses UDP");
    IPERF_LOG("  -h           print this message and quit");
    IPERF_LOG("  stop         stop the duplex test ('iperf stop' works as well)");
    IPERF_LOG("The server stops when the client part of the test finishes.");
    IPERF_LOG("Examples:");
    IPERF_LOG("  iperf_duplex -c 192.168.1.11 -b 9M -t 30");
    IPERF_LOG("  iperf_duplex -c 10.5.4.12 -p 5001 -lp 5001 -b 9M -t 30");
}

static int iperf_parse_uint(const char *text, unsigned long max,
                            unsigned long *value_out)
{
    char *end;
    unsigned long parsed;

    if (text == NULL || text[0] == '\0' || text[0] == '-')
    {
        return -1;
    }

    parsed = strtoul(text, &end, 10);
    if (*end != '\0' || parsed == 0 || parsed > max)
    {
        return -1;
    }

    *value_out = parsed;
    return 0;
}

/*
 * Parse a positive decimal number with an optional K/M/G suffix into a scaled
 * value. Shared by -b (bits/sec) and -l (bytes).
 */
static int iperf_parse_scaled_uint(const char *text, uint64_t *value_out)
{
    char *end;
    unsigned long long parsed;
    uint64_t multiplier = 1;

    if (text == NULL || text[0] == '\0' || text[0] == '-' ||
        text[0] < '0' || text[0] > '9')
    {
        return -1;
    }

    parsed = strtoull(text, &end, 10);
    if (parsed == 0 || parsed == ULLONG_MAX)
    {
        return -1;
    }

    if (*end != '\0')
    {
        if (end[1] != '\0')
        {
            return -1;
        }
        if (*end == 'K' || *end == 'k')
        {
            multiplier = 1000ULL;
        }
        else if (*end == 'M' || *end == 'm')
        {
            multiplier = 1000000ULL;
        }
        else if (*end == 'G' || *end == 'g')
        {
            multiplier = 1000000000ULL;
        }
        else
        {
            return -1;
        }
    }

    if ((uint64_t)parsed > UINT64_MAX / multiplier)
    {
        return -1;
    }
    *value_out = (uint64_t)parsed * multiplier;
    return 0;
}

static int iperf_start_worker(const char *name, thread_func_t worker_func)
{
    thread_ptr_t worker;

    os_mutex_lock(&s_iperf_lock);
    if (s_iperf_worker_count >= IPERF_MAX_WORKERS)
    {
        os_mutex_unlock(&s_iperf_lock);
        IPERF_LOG("iperf: too many %s workers", name);
        return -1;
    }
    os_mutex_unlock(&s_iperf_lock);

    worker = os_thread_create(name, IPERF_THREAD_STACKSIZE, worker_func, NULL);
    if (worker == NULL)
    {
        IPERF_LOG("iperf: create %s thread failed", name);
        return -1;
    }

    os_mutex_lock(&s_iperf_lock);
    s_iperf_workers[s_iperf_worker_count++] = worker;
    os_mutex_unlock(&s_iperf_lock);
    return 0;
}

/*
 * Start the UDP server and client workers of the duplex test. The server is
 * started first so that its socket is already bound before our client begins
 * sending, and so that a server start failure is reported before the client
 * part runs.
 */
static int iperf_start_duplex_workers(void)
{
    if (iperf_start_worker("iperf_udp_s", iperf_udp_server) != 0)
    {
        return -1;
    }

    if (iperf_start_worker("iperf_udp_c", iperf_udp_client) != 0)
    {
        iperf_stop_and_join();
        return -1;
    }

    return 0;
}

static int iperf_tool(int argc, char *argv[], void *user_ctx)
{
    int mode = IPERF_MODE_STOP;
    char *host = NULL;
    int port = IPERF_PORT;
    int use_udp = 0;
    int interval_seen = 0;
    int bandwidth_seen = 0;
    int duration_seen = 0;
    int port_seen = 0;
    int length_seen = 0;
    uint32_t interval_ms = IPERF_INTERVAL_MS;
    uint32_t duration_ms = IPERF_DURATION_MS;
    uint32_t length_bytes = 0;
    uint64_t bandwidth_bps = IPERF_UDP_BANDWIDTH;
    uint64_t length_value = 0;
    unsigned long parsed;
    int i;

    (void)user_ctx;

    if (argc == 1)
    {
        goto __usage;
    }

    if ((argc == 2 && strcmp(argv[1], "stop") == 0) ||
        (argc == 3 &&
         ((strcmp(argv[1], "-u") == 0 && strcmp(argv[2], "stop") == 0) ||
          (strcmp(argv[1], "stop") == 0 && strcmp(argv[2], "-u") == 0))))
    {
        iperf_stop_and_join();
        return 0;
    }

    for (i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "-h") == 0)
        {
            goto __usage;
        }
        else if (strcmp(argv[i], "-u") == 0)
        {
            if (use_udp)
            {
                goto __usage;
            }
            use_udp = 1;
        }
        else if (strcmp(argv[i], "-s") == 0)
        {
            if (mode != IPERF_MODE_STOP)
            {
                goto __usage;
            }
            mode = IPERF_MODE_SERVER;
        }
        else if (strcmp(argv[i], "-c") == 0)
        {
            if (mode != IPERF_MODE_STOP || ++i >= argc ||
                argv[i][0] == '\0' || argv[i][0] == '-')
            {
                goto __usage;
            }
            mode = IPERF_MODE_CLIENT;
            host = argv[i];
        }
        else if (strcmp(argv[i], "-p") == 0)
        {
            if (port_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], 65535, &parsed) < 0)
            {
                goto __usage;
            }
            port = (int)parsed;
            port_seen = 1;
        }
        else if (strcmp(argv[i], "-i") == 0)
        {
            if (interval_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], UINT32_MAX / 1000U, &parsed) < 0)
            {
                goto __usage;
            }
            interval_ms = (uint32_t)parsed * 1000U;
            interval_seen = 1;
        }
        else if (strcmp(argv[i], "-b") == 0)
        {
            if (bandwidth_seen || ++i >= argc ||
                iperf_parse_scaled_uint(argv[i], &bandwidth_bps) < 0)
            {
                goto __usage;
            }
            bandwidth_seen = 1;
        }
        else if (strcmp(argv[i], "-l") == 0)
        {
            if (length_seen || ++i >= argc ||
                iperf_parse_scaled_uint(argv[i], &length_value) < 0 ||
                length_value > IPERF_BUFSZ)
            {
                goto __usage;
            }
            length_bytes = (uint32_t)length_value;
            length_seen = 1;
        }
        else if (strcmp(argv[i], "-t") == 0)
        {
            if (duration_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], UINT32_MAX / 1000U, &parsed) < 0)
            {
                goto __usage;
            }
            duration_ms = (uint32_t)parsed * 1000U;
            duration_seen = 1;
        }
        else
        {
            goto __usage;
        }
    }

    if (mode == IPERF_MODE_STOP ||
        (mode == IPERF_MODE_CLIENT && host == NULL) ||
        (interval_seen && !use_udp) ||
        (duration_seen && mode != IPERF_MODE_CLIENT) ||
        (bandwidth_seen && (!use_udp || mode != IPERF_MODE_CLIENT)) ||
        (length_seen && mode != IPERF_MODE_CLIENT))
    {
        goto __usage;
    }

    /* start iperf: only after the previous run has been fully joined */
    if (iperf_prepare_run() == 0)
    {
        char *host_copy = NULL;

        if (host != NULL)
        {
            size_t host_length = strlen(host) + 1U;

            host_copy = (char *)malloc(host_length);
            if (host_copy != NULL)
            {
                (void)memcpy(host_copy, host, host_length);
            }
            if (host_copy == NULL)
            {
                IPERF_LOG("No memory!");
                return 0;
            }
        }

        iperf_begin_run();
        param.mode = mode;
        param.port = port;
        param.local_port = port;
        param.interval_ms = interval_ms;
        param.duration_ms = duration_ms;
        param.bandwidth_bps = bandwidth_bps;
        /* Like -b/-t/-i, -l is a per-run option: going back to the protocol
         * default when it is not given on this command line. */
        param.udp_datagram_size = IPERF_UDP_SEND_SIZE;
        param.tcp_send_size = IPERF_TCP_SEND_SIZE;
        if (length_seen)
        {
            if (use_udp)
            {
                param.udp_datagram_size = length_bytes;
            }
            else
            {
                param.tcp_send_size = length_bytes;
            }
        }
        if (param.host)
        {
            free(param.host);
        }
        param.host = host_copy;

        if (use_udp)
        {
            if (mode == IPERF_MODE_CLIENT)
            {
                if (iperf_start_worker("iperf_udp_c", iperf_udp_client) != 0)
                {
                    iperf_stop_and_join();
                }
            }
            else
            {
                if (iperf_start_worker("iperf_udp_s", iperf_udp_server) != 0)
                {
                    iperf_stop_and_join();
                }
            }
        }
        else if (mode == IPERF_MODE_CLIENT)
        {
            if (iperf_start_worker("iperf_tcp_c", iperf_client) != 0)
            {
                iperf_stop_and_join();
            }
        }
        else
        {
            if (iperf_start_worker("iperf_tcp_s", iperf_server) != 0)
            {
                iperf_stop_and_join();
            }
        }
    }
    else
    {
        IPERF_LOG("Please stop iperf firstly, by:");
        IPERF_LOG("iperf stop");
    }

    return 0;

__usage:
    iperf_usage();
    return 0;
}

/*
 * iperf_duplex: run a UDP server and a UDP client on this board at the same
 * time. The server listens on the local port (-lp) and the client sends to
 * the peer port (-p), so two boards can run the command against each other
 * while a PC can take part with its own iperf server/client processes.
 */
static int iperf_duplex_tool(int argc, char *argv[], void *user_ctx)
{
    char *host = NULL;
    int peer_port = IPERF_PORT;
    int local_port = IPERF_PORT;
    int peer_port_seen = 0;
    int local_port_seen = 0;
    int interval_seen = 0;
    int bandwidth_seen = 0;
    int duration_seen = 0;
    int length_seen = 0;
    uint32_t interval_ms = IPERF_INTERVAL_MS;
    uint32_t duration_ms = IPERF_DURATION_MS;
    uint32_t length_bytes = IPERF_UDP_SEND_SIZE;
    uint64_t bandwidth_bps = IPERF_UDP_BANDWIDTH;
    uint64_t length_value = 0;
    unsigned long parsed;
    int i;

    (void)user_ctx;

    if (argc == 1)
    {
        goto __usage;
    }

    if ((argc == 2 && strcmp(argv[1], "stop") == 0) ||
        (argc == 3 &&
         ((strcmp(argv[1], "-u") == 0 && strcmp(argv[2], "stop") == 0) ||
          (strcmp(argv[1], "stop") == 0 && strcmp(argv[2], "-u") == 0))))
    {
        iperf_stop_and_join();
        return 0;
    }

    for (i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "-h") == 0)
        {
            goto __usage;
        }
        else if (strcmp(argv[i], "-u") == 0)
        {
            /* UDP is the only protocol of the duplex test; accept the usual
             * iperf UDP flag without changing anything. */
        }
        else if (strcmp(argv[i], "-c") == 0)
        {
            if (host != NULL || ++i >= argc ||
                argv[i][0] == '\0' || argv[i][0] == '-')
            {
                goto __usage;
            }
            host = argv[i];
        }
        else if (strcmp(argv[i], "-p") == 0)
        {
            if (peer_port_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], 65535, &parsed) < 0)
            {
                goto __usage;
            }
            peer_port = (int)parsed;
            peer_port_seen = 1;
        }
        else if (strcmp(argv[i], "-lp") == 0)
        {
            if (local_port_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], 65535, &parsed) < 0)
            {
                goto __usage;
            }
            local_port = (int)parsed;
            local_port_seen = 1;
        }
        else if (strcmp(argv[i], "-i") == 0)
        {
            if (interval_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], UINT32_MAX / 1000U, &parsed) < 0)
            {
                goto __usage;
            }
            interval_ms = (uint32_t)parsed * 1000U;
            interval_seen = 1;
        }
        else if (strcmp(argv[i], "-b") == 0)
        {
            if (bandwidth_seen || ++i >= argc ||
                iperf_parse_scaled_uint(argv[i], &bandwidth_bps) < 0)
            {
                goto __usage;
            }
            bandwidth_seen = 1;
        }
        else if (strcmp(argv[i], "-l") == 0)
        {
            if (length_seen || ++i >= argc ||
                iperf_parse_scaled_uint(argv[i], &length_value) < 0 ||
                length_value > IPERF_BUFSZ)
            {
                goto __usage;
            }
            length_bytes = (uint32_t)length_value;
            length_seen = 1;
        }
        else if (strcmp(argv[i], "-t") == 0)
        {
            if (duration_seen || ++i >= argc ||
                iperf_parse_uint(argv[i], UINT32_MAX / 1000U, &parsed) < 0)
            {
                goto __usage;
            }
            duration_ms = (uint32_t)parsed * 1000U;
            duration_seen = 1;
        }
        else
        {
            goto __usage;
        }
    }

    if (host == NULL)
    {
        goto __usage;
    }

    /* Only start when the previous run has been fully joined. */
    if (iperf_prepare_run() != 0)
    {
        IPERF_LOG("Please stop iperf firstly, by:");
        IPERF_LOG("iperf stop");
        return 0;
    }

    {
        size_t host_length = strlen(host) + 1U;
        char *host_copy = (char *)malloc(host_length);

        if (host_copy == NULL)
        {
            IPERF_LOG("No memory!");
            return 0;
        }
        (void)memcpy(host_copy, host, host_length);

        iperf_begin_run();
        param.mode = IPERF_MODE_DUPLEX;
        param.port = peer_port;
        param.local_port = local_port;
        param.interval_ms = interval_ms;
        param.duration_ms = duration_ms;
        param.bandwidth_bps = bandwidth_bps;
        param.udp_datagram_size = length_bytes;
        param.tcp_send_size = IPERF_TCP_SEND_SIZE;
        if (param.host)
        {
            free(param.host);
        }
        param.host = host_copy;

        IPERF_LOG("Duplex UDP test: server on port %d, peer %s:%d, "
                  "duration %u s, target %llu bits/sec",
                  local_port, host_copy, peer_port,
                  (unsigned int)(duration_ms / 1000U),
                  (unsigned long long)bandwidth_bps);
        if (iperf_start_duplex_workers() != 0)
        {
            iperf_stop_and_join();
        }
    }

    return 0;

__usage:
    iperf_duplex_usage();
    return 0;
}

static const im_shell_command_t s_shell_iperf_command = {
    .name = "iperf",
    .usage = "iperf [-u] [-s|-c host] [-p port] [-i seconds] [-b bandwidth] [-t seconds] [-l length]",
    .help = "iperf 2.0.9 compatible TCP/UDP throughput test",
    .handler = iperf_tool,
    .user_ctx = NULL,
};

static const im_shell_command_t s_shell_iperf_duplex_command = {
    .name = "iperf_duplex",
    .usage = "iperf_duplex -c <peer> [-p <peer_port>] [-lp <local_port>] [-i seconds] [-b bandwidth] [-t seconds] [-l length]",
    .help = "run an iperf UDP server and client at the same time (duplex test)",
    .handler = iperf_duplex_tool,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_iperf_register(void)
{
    error_code_t ret;

    ret = im_shell_register_command(&s_shell_iperf_command);
    if (ret != IM_OK)
    {
        return ret;
    }

    return im_shell_register_command(&s_shell_iperf_duplex_command);
}
