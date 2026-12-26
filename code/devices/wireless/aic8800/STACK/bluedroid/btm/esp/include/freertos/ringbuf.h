/* STUB: btc_spp.c ringbuf; empty/fail. drop when ESP SPP VFS path is ifdef'd out. */
#ifndef ADAPT_FREERTOS_RINGBUF_H
#define ADAPT_FREERTOS_RINGBUF_H

#include "freertos/FreeRTOS.h"

typedef void *RingbufHandle_t;

typedef enum {
	RINGBUF_TYPE_NOSPLIT = 0,
	RINGBUF_TYPE_ALLOWSPLIT,
	RINGBUF_TYPE_BYTEBUF
} RingbufferType_t;

static inline RingbufHandle_t
xRingbufferCreate(size_t buf_size, RingbufferType_t type)
{
	(void)buf_size;
	(void)type;
	return NULL;
}

static inline void
vRingbufferDelete(RingbufHandle_t ringbuf)
{
	(void)ringbuf;
}

static inline uint8_t *
xRingbufferReceiveUpTo(RingbufHandle_t ringbuf, size_t *item_size,
                       TickType_t ticks, size_t n)
{
	(void)ringbuf;
	(void)ticks;
	(void)n;
	if (item_size != NULL) {
		*item_size = 0;
	}
	return NULL;
}

static inline void
vRingbufferReturnItem(RingbufHandle_t ringbuf, void *item)
{
	(void)ringbuf;
	(void)item;
}

static inline void
vRingbufferGetInfo(RingbufHandle_t ringbuf, size_t *free_space,
                   size_t *read_pos, size_t *write_pos,
                   size_t *acquire, size_t *items_waiting)
{
	(void)ringbuf;
	(void)free_space;
	(void)read_pos;
	(void)write_pos;
	(void)acquire;
	if (items_waiting != NULL) {
		*items_waiting = 0;
	}
}

static inline BaseType_t
xRingbufferSend(RingbufHandle_t ringbuf, void *data, size_t size,
                TickType_t ticks)
{
	(void)ringbuf;
	(void)data;
	(void)size;
	(void)ticks;
	return pdFALSE;
}

#endif
