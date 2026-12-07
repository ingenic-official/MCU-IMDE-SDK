#ifndef _OS_DEF_H_
#define _OS_DEF_H_

#include <stddef.h>
#include <os/os_list.h>
#include <stdint.h>

/**
 * @file os_def.h
 * @brief Common OS abstraction type aliases.
 */

/** Wait queue node list head type used by synchronization primitives. */
typedef struct list_head wait_queue_t;

#endif /* _OS_DEF_H_ */
