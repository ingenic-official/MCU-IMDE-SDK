#include "../../im_shell_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lwip/icmp.h"
#include "lwip/inet.h"
#include "lwip/inet_chksum.h"
#include "lwip/ip.h"
#include "lwip/ip_addr.h"
#include "lwip/mem.h"
#include "lwip/netdb.h"
#include "lwip/opt.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"

#define IM_SHELL_PING_RCV_TIMEO_MS 1000U
#define IM_SHELL_PING_DELAY_MS     1000U
#define IM_SHELL_PING_ID           0xAFAFU
#define IM_SHELL_PING_DATA_SIZE    32U
#define IM_SHELL_PING_MAX_DATA     1472U

static void im_shell_cmd_ping_help(void)
{
    im_shell_printf("usage: ping <host_address> [count] [interval_ms] [packet_size] [timeout_ms]\r\n");
    im_shell_printf("       ping 192.168.1.1\r\n");
    im_shell_printf("       ping 192.168.1.1 4 1000 32 1000\r\n");
}

static bool im_shell_cmd_ping_parse_i32(const char *text, int32_t *value_out)
{
    char *end;
    long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    value = strtol(text, &end, 0);
    if ((end == text) || (*end != '\0')) {
        return false;
    }

    *value_out = (int32_t)value;
    return true;
}

static void im_shell_cmd_ping_prepare_echo(struct icmp_echo_hdr *iecho,
                                           uint16_t len,
                                           uint16_t seq_num)
{
    size_t index;
    size_t data_len;

    data_len = (size_t)len - sizeof(struct icmp_echo_hdr);

    ICMPH_TYPE_SET(iecho, ICMP_ECHO);
    ICMPH_CODE_SET(iecho, 0);
    iecho->chksum = 0;
    iecho->id = IM_SHELL_PING_ID;
    iecho->seqno = lwip_htons(seq_num);

    for (index = 0; index < data_len; index++) {
        ((uint8_t *)iecho)[sizeof(struct icmp_echo_hdr) + index] = (uint8_t)index;
    }

    iecho->chksum = inet_chksum(iecho, len);
}

static err_t im_shell_cmd_ping_send(int sock,
                                    const ip_addr_t *target_addr,
                                    uint32_t data_size,
                                    uint16_t seq_num)
{
    struct icmp_echo_hdr *iecho;
    struct sockaddr_in to;
    uint32_t ping_size;
    int ret;

    ping_size = (uint32_t)sizeof(struct icmp_echo_hdr) + data_size;
    if (ping_size > UINT16_MAX) {
        return ERR_VAL;
    }

    iecho = (struct icmp_echo_hdr *)malloc(ping_size);
    if (iecho == NULL) {
        return ERR_MEM;
    }

    im_shell_cmd_ping_prepare_echo(iecho, (uint16_t)ping_size, seq_num);

    (void)memset(&to, 0, sizeof(to));
    to.sin_len = sizeof(to);
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = ip_addr_get_ip4_u32(target_addr);

    ret = lwip_sendto(sock,
                      iecho,
                      (size_t)ping_size,
                      0,
                      (const struct sockaddr *)&to,
                      sizeof(to));
    free(iecho);

    return (ret == (int)ping_size) ? ERR_OK : ERR_VAL;
}

static int im_shell_cmd_ping_recv(int sock,
                                  const struct in_addr *target_in,
                                  uint32_t data_size,
                                  uint16_t seq_num,
                                  int *ttl_out)
{
    uint8_t *buffer;
    size_t buffer_size;
    int ret;

    if ((target_in == NULL) || (ttl_out == NULL)) {
        return -1;
    }

    buffer_size = sizeof(struct ip_hdr) + sizeof(struct icmp_echo_hdr) + data_size;
    buffer = (uint8_t *)malloc(buffer_size);
    if (buffer == NULL) {
        return -1;
    }

    while (true) {
        struct sockaddr_in from;
        socklen_t from_len;
        struct ip_hdr *iphdr;
        struct icmp_echo_hdr *iecho;
        uint16_t iphdr_len;

        from_len = sizeof(from);
        ret = lwip_recvfrom(sock,
                            buffer,
                            buffer_size,
                            0,
                            (struct sockaddr *)&from,
                            &from_len);
        if (ret <= 0) {
            break;
        }

        if (from.sin_addr.s_addr != target_in->s_addr) {
            continue;
        }

        if (ret < (int)(sizeof(struct ip_hdr) + sizeof(struct icmp_echo_hdr))) {
            continue;
        }

        iphdr = (struct ip_hdr *)buffer;
        iphdr_len = (uint16_t)(IPH_HL(iphdr) * 4U);
        if ((iphdr_len < sizeof(struct ip_hdr)) ||
            (ret < (int)(iphdr_len + sizeof(struct icmp_echo_hdr)))) {
            continue;
        }

        iecho = (struct icmp_echo_hdr *)(buffer + iphdr_len);
        if ((ICMPH_TYPE(iecho) == ICMP_ER) &&
            (ICMPH_CODE(iecho) == 0) &&
            (iecho->id == IM_SHELL_PING_ID) &&
            (iecho->seqno == lwip_htons(seq_num))) {
            *ttl_out = IPH_TTL(iphdr);
            break;
        }
    }

    free(buffer);
    return ret;
}

static int im_shell_cmd_ping_run(const char *target_name,
                                 int32_t count,
                                 uint32_t interval_ms,
                                 uint32_t data_size,
                                 uint32_t timeout_ms)
{
    struct timeval timeout;
    struct addrinfo hint;
    struct addrinfo *res;
    struct sockaddr_in *addr_in;
    struct in_addr target_in;
    ip_addr_t target_addr;
    int sock;
    uint32_t send_count;
    uint16_t seq_num;

    timeout.tv_sec = (long)(timeout_ms / 1000U);
    timeout.tv_usec = (long)((timeout_ms % 1000U) * 1000U);
    res = NULL;
    sock = -1;
    send_count = 0U;
    seq_num = 0U;

    (void)memset(&hint, 0, sizeof(hint));
    hint.ai_family = AF_INET;

    if (lwip_getaddrinfo(target_name, NULL, &hint, &res) != 0) {
        im_shell_printf("ping: unknown host %s\r\n", target_name);
        return -1;
    }

    addr_in = (struct sockaddr_in *)res->ai_addr;
    target_in = addr_in->sin_addr;
    inet_addr_to_ip4addr(ip_2_ip4(&target_addr), &target_in);
    IP_SET_TYPE_VAL(target_addr, IPADDR_TYPE_V4);
    lwip_freeaddrinfo(res);

    sock = lwip_socket(AF_INET, SOCK_RAW, IP_PROTO_ICMP);
    if (sock < 0) {
        im_shell_printf("ping: create socket failed\r\n");
        return -1;
    }

    if (lwip_setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0) {
        im_shell_printf("ping: set receive timeout failed\r\n");
        (void)lwip_close(sock);
        return -1;
    }

    while (true) {
        int ttl = 0;
        int recv_len;
        uint32_t recv_start_ms;
        uint32_t elapsed_ms;

        seq_num++;
        if (im_shell_cmd_ping_send(sock, &target_addr, data_size, seq_num) == ERR_OK) {
            recv_start_ms = sys_now();
            recv_len = im_shell_cmd_ping_recv(sock, &target_in, data_size, seq_num, &ttl);
            if (recv_len >= 0) {
                elapsed_ms = sys_now() - recv_start_ms;
                im_shell_printf("%d bytes from %s icmp_seq=%lu ttl=%d time=%lu ms\r\n",
                                recv_len,
                                inet_ntoa(target_in),
                                (unsigned long)send_count,
                                ttl,
                                (unsigned long)elapsed_ms);
            } else {
                im_shell_printf("From %s icmp_seq=%lu timeout\r\n",
                                inet_ntoa(target_in),
                                (unsigned long)send_count);
            }
        } else {
            im_shell_printf("Send %s - error\r\n", inet_ntoa(target_in));
        }

        send_count++;
        if ((count > 0) && (send_count >= (uint32_t)count)) {
            break;
        }

        if (interval_ms != 0U) {
            sys_arch_msleep(interval_ms);
        }
    }

    (void)lwip_close(sock);
    return 0;
}

static int im_shell_cmd_ping_handler(int argc, char *argv[], void *user_ctx)
{
    int32_t count;
    int32_t interval_ms;
    int32_t data_size;
    int32_t timeout_ms;
    int32_t value;

    (void)user_ctx;

    count = 4;
    interval_ms = (int32_t)IM_SHELL_PING_DELAY_MS;
    data_size = (int32_t)IM_SHELL_PING_DATA_SIZE;
    timeout_ms = (int32_t)IM_SHELL_PING_RCV_TIMEO_MS;

    if ((argc < 2) || (argc > 6)) {
        im_shell_cmd_ping_help();
        return -1;
    }

    if (argc >= 3) {
        if (!im_shell_cmd_ping_parse_i32(argv[2], &value) || (value <= 0)) {
            im_shell_printf("count <= 0 or invalid, not supported\r\n");
            return -1;
        }
        count = value;
    }

    if (argc >= 4) {
        if (!im_shell_cmd_ping_parse_i32(argv[3], &value) || (value < 0)) {
            im_shell_printf("interval_ms < 0 or invalid, not supported\r\n");
            return -1;
        }
        interval_ms = value;
    }

    if (argc >= 5) {
        if (!im_shell_cmd_ping_parse_i32(argv[4], &value) || (value <= 0)) {
            im_shell_printf("packet_size <= 0 or invalid, not supported\r\n");
            return -1;
        }
        if ((uint32_t)value > IM_SHELL_PING_MAX_DATA) {
            im_shell_printf("packet_size too large, max %lu bytes\r\n",
                            (unsigned long)IM_SHELL_PING_MAX_DATA);
            return -1;
        }
        data_size = value;
    }

    if (argc >= 6) {
        if (!im_shell_cmd_ping_parse_i32(argv[5], &value) || (value <= 0)) {
            im_shell_printf("timeout_ms <= 0 or invalid, not supported\r\n");
            return -1;
        }
        timeout_ms = value;
    }

    return im_shell_cmd_ping_run(argv[1],
                                 count,
                                 (uint32_t)interval_ms,
                                 (uint32_t)data_size,
                                 (uint32_t)timeout_ms);
}

static const im_shell_command_t s_shell_ping_command = {
    .name = "ping",
    .usage = "ping <host_address> [count] [interval_ms] [packet_size] [timeout_ms]",
    .help = "send ICMP echo requests through lwIP",
    .handler = im_shell_cmd_ping_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_ping_register(void)
{
    return im_shell_register_command(&s_shell_ping_command);
}
