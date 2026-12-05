#ifndef __MEM_MGMT_H__
#define __MEM_MGMT_H__

#include <stdint.h>
#include <stdlib.h>

/* Memory block state */
typedef enum { IM_MEM_BLOCK_ALLOCATED, IM_MEM_BLOCK_FREED } im_mem_block_status;

/* One allocation record */
typedef struct im_mem_block_info {
    const char *stage_name;         /* Stage name (borrowed, not copied) */
    void *address;                  /* Start address of the block */
    size_t size;                    /* Block size in bytes */
    im_mem_block_status status;     /* Allocated / freed */
    struct im_mem_block_info *next; /* Next block */
} im_mem_block_info;

/* Per-module accounting summary */
typedef struct im_mem_module_info {
    const char *module_name;         /* Module name (borrowed, not copied) */
    uint32_t module_id;              /* Module id */
    uint32_t total_allocations;      /* Allocation count */
    uint32_t total_frees;            /* Free count */
    size_t current_used;             /* Bytes currently allocated */
    size_t total_allocated;          /* Total bytes allocated */
    size_t total_freed;              /* Total bytes freed */
    im_mem_block_info *first_block;  /* First live block */
    struct im_mem_module_info *next; /* Next module in the list */
} im_mem_module_info;

/**
 * @brief Check whether a module is registered
 * @param module_name Module name
 * @return 0 if the module exists, 1 if it does not
 */
uint8_t im_mem_module_exists(const char *module_name);

/**
 * @brief Get the head of the module list
 * @return Head of the module list
 * @note The lock is released before returning, so the caller must not walk
 *       the list while other tasks may free the last block of a module.
 */
im_mem_module_info *im_get_mem_module_list(void);

/**
 * @brief Initialise the memory accounting module
 * @note Call once at startup; existing records are not freed.
 */
void im_mem_mgmt_init(void);

/**
 * @brief Register a module and return its id
 * @param module_name Module name; the pointer is stored, not copied
 * @return 0 on failure, otherwise the module id (>= 1)
 */
uint32_t im_mem_module_register(const char *module_name);

/**
 * @brief Allocate memory with accounting
 * @param module_id Module id
 * @param stage Stage name; the pointer is stored, not copied
 * @param size Bytes to allocate
 * @return Cache-line aligned buffer, or NULL on failure
 */
void *im_mem_mgmt_malloc(uint32_t module_id, const char *stage, size_t size);

/**
 * @brief Free an accounted buffer
 * @param module_id Module id used for the allocation
 * @param ptr Pointer returned by im_mem_mgmt_malloc()
 * @note When the last block of a module is freed, the module record itself is
 *       released and its id becomes invalid.
 */
void im_mem_mgmt_free(uint32_t module_id, void *ptr);

/**
 * @brief Print the memory accounting report of every registered module
 *
 * Output format: a global summary (module count, total used/allocated, total
 * allocation/free counts), then one block per module with its live
 * allocations. Sizes are printed in KB.
 *
 * @note Uses printf and walks the module/block lists without taking the lock,
 *       so the report must be requested while the tracked modules are not
 *       actively releasing their last block (a debug console command is fine).
 */
void im_mem_mgmt_print_all(void);

/**
 * @brief Print the report of one module
 * @param module_name Module name used at registration
 * @return 0 on success, -1 when module_name is NULL or not registered
 * @note When the name is unknown it prints
 *       "Module Memory Freed Or Module Name Not Exist", like the standard report.
 */
int im_mem_mgmt_print_module(const char *module_name);

#endif /*__MEM_MGMT_H__*/
