/* STUB: btc_spp.c event group; bitword only. drop when ESP SPP VFS path is ifdef'd out. */
#ifndef ADAPT_FREERTOS_EVENT_GROUPS_H
#define ADAPT_FREERTOS_EVENT_GROUPS_H

#include "freertos/FreeRTOS.h"
#include "osi/allocator.h"

typedef uint32_t EventBits_t;
typedef EventBits_t *EventGroupHandle_t;

static inline EventGroupHandle_t
xEventGroupCreate(void)
{
	EventBits_t *bits = (EventBits_t *)osi_malloc(sizeof(EventBits_t));

	if (bits != NULL) {
		*bits = 0;
	}
	return bits;
}

static inline void
vEventGroupDelete(EventGroupHandle_t group)
{
	osi_free(group);
}

static inline EventBits_t
xEventGroupSetBits(EventGroupHandle_t group, EventBits_t bits)
{
	if (group == NULL) {
		return 0;
	}
	*group |= bits;
	return *group;
}

static inline EventBits_t
xEventGroupClearBits(EventGroupHandle_t group, EventBits_t bits)
{
	EventBits_t prev;

	if (group == NULL) {
		return 0;
	}
	prev = *group;
	*group &= ~bits;
	return prev;
}

static inline EventBits_t
xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits_to_wait,
                    BaseType_t clear_on_exit, BaseType_t wait_all,
                    TickType_t ticks)
{
	EventBits_t val;

	(void)clear_on_exit;
	(void)wait_all;
	(void)ticks;
	if (group == NULL) {
		return 0;
	}
	val = *group & bits_to_wait;
	return val;
}

#endif
