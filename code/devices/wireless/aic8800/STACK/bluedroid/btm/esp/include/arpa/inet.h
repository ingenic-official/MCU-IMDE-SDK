/* STUB: ARMCC has no POSIX inet; keep unless bt_defs.h stops including it. */
#ifndef ARPA_INET_H
#define ARPA_INET_H

#include <stdint.h>

/* ARMCC/ThreadX has no POSIX arpa/inet.h. bt_defs.h includes it for
 * htons/ntohs/htonl/ntohl. target is little-endian (CPU_LITTLE_ENDIAN). */

static inline uint16_t
htons(uint16_t x)
{
	return (uint16_t)((x << 8) | (x >> 8));
}

static inline uint16_t
ntohs(uint16_t x)
{
	return htons(x);
}

static inline uint32_t
htonl(uint32_t x)
{
	return ((x & 0x000000ffu) << 24) |
	       ((x & 0x0000ff00u) << 8) |
	       ((x & 0x00ff0000u) >> 8) |
	       ((x & 0xff000000u) >> 24);
}

static inline uint32_t
ntohl(uint32_t x)
{
	return htonl(x);
}

#endif
