/* Copyright (C) 2026 SeekwaveTech */

/**
 * @title Linked List
 *
 */

#ifndef BTSTACK_LINKED_LIST_H
#define BTSTACK_LINKED_LIST_H

#include "btstack_bool.h"

#if defined __cplusplus
extern "C" {
#endif

/* API_START */
	
typedef struct swtbt_stack_linked_item {
    struct swtbt_stack_linked_item *next; // <-- next element in list, or NULL
} swtbt_stack_linked_item_t;

typedef swtbt_stack_linked_item_t * swtbt_stack_linked_list_t;

typedef struct {
	int advance_on_next;
    swtbt_stack_linked_item_t * prev;	// points to the item before the current one
    swtbt_stack_linked_item_t * curr;	// points to the current item (to detect item removal)
} swtbt_stack_linked_list_iterator_t;


/**
 * @brief Test if list is empty.
 * @param list
 * @return true if list is empty
 */
bool swtbt_stack_linked_list_empty(swtbt_stack_linked_list_t * list);

/**
 * @brief Add item to list as first element.
 * @param list
 * @param item
 * @return true if item was added, false if item already in list
 */
bool swtbt_stack_linked_list_add(swtbt_stack_linked_list_t * list, swtbt_stack_linked_item_t *item);

/**
 * @brief Add item to list as last element.
 * @param list
 * @param item
 * @return true if item was added, false if item already in list
 */
bool swtbt_stack_linked_list_add_tail(swtbt_stack_linked_list_t * list, swtbt_stack_linked_item_t *item);

/**
 * @brief Pop (get + remove) first element.
 * @param list
 * @return first element or NULL if list is empty
 */
swtbt_stack_linked_item_t * swtbt_stack_linked_list_pop(swtbt_stack_linked_list_t * list);

/**
 * @brief Remove item from list
 * @param list
 * @param item
 * @return true if item was removed, false if it is no't in list
 */
bool swtbt_stack_linked_list_remove(swtbt_stack_linked_list_t * list, swtbt_stack_linked_item_t *item);

/**
 * @brief Get first element.
 * @param list
 * @return first element or NULL if list is empty
 */
swtbt_stack_linked_item_t * swtbt_stack_linked_list_get_first_item(swtbt_stack_linked_list_t * list);

/**
 * @breif Get previous element
 * @param list
 * @param item
 * @return previous element or NULL if not found or element was first in liest
 */
swtbt_stack_linked_item_t * swtbt_stack_linked_list_get_previous_item(swtbt_stack_linked_list_t * list, swtbt_stack_linked_item_t * item);

/**
 * @brief Get last element.
 * @param list
 * @return first element or NULL if list is empty
 */
swtbt_stack_linked_item_t * swtbt_stack_linked_list_get_last_item(swtbt_stack_linked_list_t * list);

/**
 * @brief Counts number of items in list
 * @return number of items in list
 */
int swtbt_stack_linked_list_count(swtbt_stack_linked_list_t * list);

/**
 * @brief Split list into matching and not-matching items based on a criteria
 * @param input list of items
 * @param matches list of matching items
 * @param other all other items
 * @param predicate is called with linked list item and context, returns true if item matches
 * @param context
 */
void swtbt_stack_linked_list_split(swtbt_stack_linked_list_t * input,
                                swtbt_stack_linked_list_t * matches,
                                swtbt_stack_linked_list_t * other,
                                bool (*predicate)(const swtbt_stack_linked_item_t *item, void * context), void * context);

/**
 * @brief Filter matching items into second list
 * @param input list of items
 * @param matches list of matching items
 * @param predicate is called with linked list item and context, returns true if item matches
 * @param context
 */
void swtbt_stack_linked_list_filter(swtbt_stack_linked_list_t * input,
                                swtbt_stack_linked_list_t * matches,
                                bool (*predicate)(const swtbt_stack_linked_item_t *item, void * context), void * context);

/**
 * @brief Initialize Linked List Iterator
 * @note robust against removal of current element by swtbt_stack_linked_list_remove
 * @param it iterator context
 * @param list
 */
void swtbt_stack_linked_list_iterator_init(swtbt_stack_linked_list_iterator_t * it, swtbt_stack_linked_list_t * list);

/**
 * @brief Has next element
 * @param it iterator context
 * @return true if next element is available
 */
bool swtbt_stack_linked_list_iterator_has_next(swtbt_stack_linked_list_iterator_t * it);

/**
 * @brief Get next list eleemnt
 * @param it iterator context
 * @return list element
 */
swtbt_stack_linked_item_t * swtbt_stack_linked_list_iterator_next(swtbt_stack_linked_list_iterator_t * it);

/**
 * @brief Remove current list element from list
 * @param it iterator context
 */
void swtbt_stack_linked_list_iterator_remove(swtbt_stack_linked_list_iterator_t * it);

/* API_END */

void test_linked_list(void);


#if defined __cplusplus
}
#endif

#endif // BTSTACK_LINKED_LIST_H
