#ifndef TNPU_LIST_H
#define TNPU_LIST_H

#include <stddef.h>

struct tnpu_list {
	struct tnpu_list *next;
	struct tnpu_list *prev;
};

static inline void tnpu_list_init(struct tnpu_list *list)
{
	list->next = list;
	list->prev = list;
}

static inline int tnpu_list_empty(const struct tnpu_list *list)
{
	return list->next == list;
}

static inline void tnpu_list_insert(struct tnpu_list *node,
		struct tnpu_list *prev, struct tnpu_list *next)
{
	next->prev = node;
	node->next = next;
	node->prev = prev;
	prev->next = node;
}

static inline void tnpu_list_add(struct tnpu_list *node,
		struct tnpu_list *head)
{
	tnpu_list_insert(node, head, head->next);
}

static inline void tnpu_list_add_tail(struct tnpu_list *node,
		struct tnpu_list *head)
{
	tnpu_list_insert(node, head->prev, head);
}

static inline void tnpu_list_del(struct tnpu_list *node)
{
	node->prev->next = node->next;
	node->next->prev = node->prev;
	tnpu_list_init(node);
}

static inline void *tnpu_list_next_entry(const struct tnpu_list *node,
		const struct tnpu_list *head, unsigned long offset)
{
	if (node == head)
		return NULL;
	return (char *)node - offset;
}

#define TNPU_LIST_ENTRY(ptr, type, member) \
	((type *)((char *)(ptr) - offsetof(type, member)))

#define TNPU_LIST_FOR_EACH_ENTRY(pos, head, member) \
	for (struct tnpu_list *_node = (head)->next; \
		_node != (head) && \
		((pos) = TNPU_LIST_ENTRY(_node, __typeof__(*(pos)), member), 1); \
		_node = _node->next)

#define TNPU_LIST_FOR_EACH(pos, head) \
	for ((pos) = (head)->next; (pos) != (head); (pos) = (pos)->next)

#define TNPU_LIST_FOR_EACH_SAFE(pos, next, head) \
	for ((pos) = (head)->next, (next) = (pos)->next; \
		(pos) != (head); \
		(pos) = (next), (next) = (pos)->next)

#define TNPU_LIST_FOR_EACH_ENTRY_SAFE(pos, next, head, member) \
	for (struct tnpu_list *_node = (head)->next, *_next; \
		_node != (head) && \
		((_next = _node->next), \
		 (pos) = TNPU_LIST_ENTRY(_node, __typeof__(*(pos)), member), \
		 (next) = tnpu_list_next_entry(_next, (head), \
			offsetof(__typeof__(*(next)), member)), 1); \
		_node = _next)

#endif /* TNPU_LIST_H */
