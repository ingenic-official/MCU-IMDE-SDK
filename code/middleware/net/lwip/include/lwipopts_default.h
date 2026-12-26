/*
 * Copyright (c) 2001-2003 Swedish Institute of Computer Science.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
 * SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT
 * OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY
 * OF SUCH DAMAGE.
 */

/*
 * lwIP performance profile.
 *
 * This file is a snapshot of the active lwipopts.h configuration. It keeps
 * the large packet queues and TCP buffers used by the current high-throughput
 * configuration. Select it by replacing the active lwipopts.h or force-
 * including it before lwip/opt.h.
 */

#ifndef LWIP_LWIPOPTS_H
#define LWIP_LWIPOPTS_H

#include "im_config.h"

#define LWIP_IPV4                  1
#define LWIP_NETIF_LOOPBACK        1
#ifdef CONFIG_MIDDLEWARE_NET_LWIP_IPV6
#define LWIP_IPV6                  CONFIG_MIDDLEWARE_NET_LWIP_IPV6
#else
#define LWIP_IPV6                  0
#endif

#define NO_SYS                     0
#define LWIP_SOCKET                (NO_SYS==0)
#define LWIP_NETCONN               (NO_SYS==0)
#define LWIP_NETIF_API             (NO_SYS==0)
#define MEM_LIBC_MALLOC            1

#define LWIP_IGMP                  LWIP_IPV4
#define LWIP_ICMP                  LWIP_IPV4

#define LWIP_SNMP                  0
#define MIB2_STATS                 LWIP_SNMP
#ifdef LWIP_HAVE_MBEDTLS
#define LWIP_SNMP_V3               (LWIP_SNMP)
#endif

#define LWIP_DNS                   LWIP_UDP
#define DNS_SERVER_ADDRESS(ipaddr) IP_ADDR4(ipaddr, 223, 5, 5, 5)

#define LWIP_MDNS_RESPONDER        0

#define LWIP_NUM_NETIF_CLIENT_DATA 1

#define TCP_LISTEN_BACKLOG         1

#define LWIP_COMPAT_SOCKETS        1
#define LWIP_SO_RCVTIMEO           1
#define LWIP_SO_SNDTIMEO           1
#define LWIP_SO_RCVBUF             1

#define LWIP_TCPIP_CORE_LOCKING      1
#define LWIP_CHECKSUM_CTRL_PER_NETIF 1

#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_EXT_STATUS_CALLBACK  1

#ifdef LWIP_DEBUG

#define LWIP_DBG_MIN_LEVEL         0
#define PPP_DEBUG                  LWIP_DBG_OFF
#define MEM_DEBUG                  LWIP_DBG_OFF
#define MEMP_DEBUG                 LWIP_DBG_OFF
#define PBUF_DEBUG                 LWIP_DBG_OFF
#define API_LIB_DEBUG              LWIP_DBG_OFF
#define API_MSG_DEBUG              LWIP_DBG_OFF
#define TCPIP_DEBUG                LWIP_DBG_OFF
#define NETIF_DEBUG                LWIP_DBG_OFF
#define SOCKETS_DEBUG              LWIP_DBG_OFF
#define DNS_DEBUG                  LWIP_DBG_OFF
#define AUTOIP_DEBUG               LWIP_DBG_OFF
#define DHCP_DEBUG                 LWIP_DBG_OFF
#define IP_DEBUG                   LWIP_DBG_OFF
#define IP_REASS_DEBUG             LWIP_DBG_OFF
#define ICMP_DEBUG                 LWIP_DBG_OFF
#define IGMP_DEBUG                 LWIP_DBG_OFF
#define UDP_DEBUG                  LWIP_DBG_OFF
#define TCP_DEBUG                  LWIP_DBG_OFF
#define TCP_INPUT_DEBUG            LWIP_DBG_OFF
#define TCP_OUTPUT_DEBUG           LWIP_DBG_OFF
#define TCP_RTO_DEBUG              LWIP_DBG_OFF
#define TCP_CWND_DEBUG             LWIP_DBG_OFF
#define TCP_WND_DEBUG              LWIP_DBG_OFF
#define TCP_FR_DEBUG               LWIP_DBG_OFF
#define TCP_QLEN_DEBUG             LWIP_DBG_OFF
#define TCP_RST_DEBUG              LWIP_DBG_OFF
#endif

#define LWIP_DBG_TYPES_ON          (LWIP_DBG_ON|LWIP_DBG_TRACE|LWIP_DBG_STATE|LWIP_DBG_FRESH|LWIP_DBG_HALT)

/* ---------- Memory options ---------- */
#define MEM_ALIGNMENT                4U
#define MEM_SIZE                     (64 * 1024)

#define MEMP_NUM_RAW_PCB             3
#define MEMP_NUM_UDP_PCB             8
#define MEMP_NUM_TCP_PCB             5
#define MEMP_NUM_TCP_PCB_LISTEN      8
#define MEMP_NUM_SYS_TIMEOUT         17

#define MEMP_NUM_NETBUF              32
#define MEMP_NUM_NETCONN             8
#define MEMP_NUM_TCPIP_MSG_API       8
#define MEMP_NUM_TCPIP_MSG_INPKT     24

/* ---------- Pbuf options ---------- */
#define PBUF_POOL_BUFSIZE  LWIP_MEM_ALIGN_SIZE(TCP_MSS+40+PBUF_LINK_HLEN)
#define SYS_LIGHTWEIGHT_PROT        (NO_SYS==0)

/* ---------- TCP options ---------- */
#define LWIP_TCP                1
#define TCP_TTL                 255

#define LWIP_ALTCP              (LWIP_TCP)
#ifdef LWIP_HAVE_MBEDTLS
#define LWIP_ALTCP_TLS          (LWIP_TCP)
#define LWIP_ALTCP_TLS_MBEDTLS  (LWIP_TCP)
#endif

#define MAC_TXQ_DEPTH                 128
#define MAC_RXQ_DEPTH                 64

#define TCP_SND_QUEUELEN              (4 * TCP_SND_BUF/TCP_MSS)
#define IP_REASS_MAX_PBUFS            (32)
#define MEMP_NUM_REASSDATA            LWIP_MIN((IP_REASS_MAX_PBUFS), 5)

#define TCP_MSS                       (1500 - 40)
#define TCP_WND                       (16 * TCP_MSS)
#define TCP_SND_BUF                   (16 * TCP_MSS)

#define TCP_QUEUE_OOSEQ          1
#define MEMP_NUM_TCP_SEG         ((4 * TCP_SND_BUF) / TCP_MSS)
#define MEMP_NUM_PBUF            (TCP_SND_BUF / TCP_MSS / 2)
#define PBUF_POOL_SIZE           50
#define LWIP_WND_SCALE           1
#define TCP_RCV_SCALE            4
#define TCP_SNDLOWAT             LWIP_MIN(LWIP_MAX(((TCP_SND_BUF) / 4), (2 * TCP_MSS) + 1), (TCP_SND_BUF)-1)

#define CHECKSUM_CHECK_IP        0
#define CHECKSUM_CHECK_UDP       0
#define CHECKSUM_CHECK_TCP       0
#define CHECKSUM_GEN_UDP         0

/* ---------- ARP options ---------- */
#define LWIP_ARP                 1
#define ARP_TABLE_SIZE           10
#define ARP_QUEUEING             1

/* ---------- IP options ---------- */
#define IP_FORWARD               1
#define IP_REASSEMBLY            1
#define IP_FRAG                  1
#define IPV6_FRAG_COPYHEADER     1

/* ---------- ICMP options ---------- */
#define ICMP_TTL                 255

/* ---------- DHCP options ---------- */
#define LWIP_DHCP                LWIP_UDP
#define DHCP_DOES_ARP_CHECK      (LWIP_DHCP)

/* ---------- AUTOIP options ---------- */
#define LWIP_AUTOIP              (LWIP_DHCP)
#define LWIP_DHCP_AUTOIP_COOP    (LWIP_DHCP && LWIP_AUTOIP)

/* ---------- UDP options ---------- */
#define LWIP_UDP                 1
#define LWIP_UDPLITE             LWIP_UDP
#define UDP_TTL                  255

/* ---------- RAW options ---------- */
#define LWIP_RAW                 1

/* ---------- Statistics options ---------- */
#define LWIP_STATS               1
#define LWIP_STATS_DISPLAY       1

#if LWIP_STATS
#define LINK_STATS               1
#define IP_STATS                 1
#define ICMP_STATS               1
#define IGMP_STATS               1
#define IPFRAG_STATS             1
#define UDP_STATS                1
#define TCP_STATS                1
#define MEM_STATS                1
#define MEMP_STATS               1
#define PBUF_STATS               1
#define SYS_STATS                1
#endif

/* ---------- NETBIOS options ---------- */
#define LWIP_NETBIOS_RESPOND_NAME_QUERY 1

/* ---------- PPP options ---------- */
#define PPP_SUPPORT              1

#if PPP_SUPPORT
#define NUM_PPP                  1
#define PPPOE_SUPPORT            1
#define PPPOS_SUPPORT            1
#define PAP_SUPPORT              1
#define CHAP_SUPPORT             1
#define MSCHAP_SUPPORT           0
#define CBCP_SUPPORT             0
#define CCP_SUPPORT              0
#define VJ_SUPPORT               0
#define MD5_SUPPORT              1
#endif

#define DEFAULT_THREAD_STACKSIZE     4096
#define DEFAULT_RAW_RECVMBOX_SIZE    8
#define DEFAULT_UDP_RECVMBOX_SIZE    16
#define DEFAULT_TCP_RECVMBOX_SIZE    32
#define DEFAULT_ACCEPTMBOX_SIZE      4

#define TCPIP_MBOX_SIZE              32
#define TCPIP_THREAD_PRIO            3
#define TCPIP_THREAD_STACKSIZE       DEFAULT_THREAD_STACKSIZE
#define LWIP_NETIF_TX_SINGLE_PBUF    1

#ifdef CONFIG_WIRELESS_ATBM6162
#define PBUF_LINK_ENCAPSULATION_HLEN 100
#elif defined(CONFIG_WIRELESS_AIC8800)
#define PBUF_LINK_ENCAPSULATION_HLEN 28
#define LWIP_SUPPORT_CUSTOM_PBUF     1
#define LWIP_NETCONN_SEM_PER_THREAD  0
#elif defined(CONFIG_WIRELESS_SKW6621)
#define PBUF_LINK_ENCAPSULATION_HLEN 20
#define LWIP_SUPPORT_CUSTOM_PBUF     1
#else
#define PBUF_LINK_ENCAPSULATION_HLEN 0
#endif

#endif /* LWIP_LWIPOPTS_H */
