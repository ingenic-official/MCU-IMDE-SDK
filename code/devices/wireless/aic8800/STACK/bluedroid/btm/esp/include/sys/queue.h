/* STUB: STAILQ for pkt_queue.c; keep unless that TU is dropped. */
#ifndef SYS_QUEUE_H
#define SYS_QUEUE_H

#define STAILQ_HEAD(name, type) \
	struct name { \
		struct type *stqh_first; \
		struct type **stqh_last; \
	}

#define STAILQ_ENTRY(type) \
	struct { \
		struct type *stqe_next; \
	}

#define STAILQ_FIRST(head) ((head)->stqh_first)
#define STAILQ_NEXT(elm, field) ((elm)->field.stqe_next)

#define STAILQ_INIT(head) do { \
	(head)->stqh_first = NULL; \
	(head)->stqh_last = &(head)->stqh_first; \
} while (0)

#define STAILQ_INSERT_TAIL(head, elm, field) do { \
	STAILQ_NEXT((elm), field) = NULL; \
	*(head)->stqh_last = (elm); \
	(head)->stqh_last = &STAILQ_NEXT((elm), field); \
} while (0)

#define STAILQ_REMOVE_HEAD(head, field) do { \
	if (((head)->stqh_first = STAILQ_NEXT((head)->stqh_first, field)) == NULL) { \
		(head)->stqh_last = &(head)->stqh_first; \
	} \
} while (0)

#endif
