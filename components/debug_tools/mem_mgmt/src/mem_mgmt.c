#include <string.h>
#include <stdio.h>
#include <common/im_cache.h>
#include <systick.h>
#include <os/mutex.h>
#include <common/im_log.h>
#include "mem_mgmt.h"

static DEFINE_MUTEX(mem_mgmt);

/* Module list holding the statistics of every registered module */
static im_mem_module_info *s_module_list = NULL;

/* Next module id to hand out; 0 means invalid */
static uint32_t mem_mgmt_module_id = 1;

/**
 * @brief Find a module by its id
 * @param module_id Module id
 * @param pre_module Returns the previous module in the list
 * @return NULL on failure, otherwise the matching module
 */
static im_mem_module_info *im_find_mem_module_by_id(uint32_t module_id, im_mem_module_info **pre_module)
{
    im_mem_module_info *module = s_module_list;
    while (module != NULL) {
        if (module->module_id == module_id) {
            return module;
        }
        if (pre_module != NULL) {
            *pre_module = module;
        }
        module = module->next;
    }
    return NULL;
}

/**
 * @brief Find a module by its name
 * @param module_name Module name
 * @return NULL on failure, otherwise the matching module
 */
static im_mem_module_info *im_find_mem_module_by_name(const char *module_name)
{
    im_mem_module_info *module = s_module_list;
    while (module != NULL) {
        if (strcmp(module->module_name, module_name) == 0) {
            return module;
        }
        module = module->next;
    }
    return NULL;
}

/**
 * @brief Locate the module and the block that own a memory address
 * @param module_id Module id; 0 searches every module
 * @param address Address of the memory block
 * @param ppre_module Returns the previous module in the list
 * @param module Returns the module that owns the block
 * @param pcur_block Returns the matching block
 * @param pprev_block Returns the previous block inside the module
 * @return 1 when not found, 0 when found
 */
static uint8_t find_block_info(uint32_t module_id, void *address, im_mem_module_info **ppre_module,
                               im_mem_module_info **module, im_mem_block_info **pcur_block,
                               im_mem_block_info **pprev_block)
{
    im_mem_module_info *cur_module = NULL;
    im_mem_module_info *pre_module = NULL;
    im_mem_block_info *cur_block, *prev_block;

    /* module_id == 0 searches every module */
    if (module_id != 0) {
        cur_module = im_find_mem_module_by_id(module_id, &pre_module);
        if (cur_module == NULL) {
            IM_LOGE("no module found\n");
            return 1;
        }
    } else {
        IM_LOGI("Warning: No module id. Please pass the module id.\n");
        cur_module = s_module_list;
        pre_module = NULL;
    }

    while (cur_module != NULL) {
        prev_block = NULL;
        cur_block = cur_module->first_block;
        while (cur_block != NULL) {
            if (cur_block->address == address) {
                *module = cur_module;
                *pcur_block = cur_block;
                *ppre_module = pre_module;
                *pprev_block = prev_block;
                return 0;
            }
            prev_block = cur_block;
            cur_block = cur_block->next;
        }

        /* Only one module has to be searched */
        if (module_id != 0) {
            break;
        }
        pre_module = cur_module;
        cur_module = cur_module->next;
    }

    return 1;
}

uint8_t im_mem_module_exists(const char *module_name)
{
    if (module_name == NULL) {
        return 1;
    }
    os_mutex_lock(&mem_mgmt);
    im_mem_module_info *module = s_module_list;
    while (module != NULL) {
        if (strcmp(module->module_name, module_name) == 0) {
            os_mutex_unlock(&mem_mgmt);
            return 0;
        }
        module = module->next;
    }
    os_mutex_unlock(&mem_mgmt);
    return 1;
}

im_mem_module_info *im_get_mem_module_list(void)
{
    os_mutex_lock(&mem_mgmt);
    im_mem_module_info *module_list = s_module_list;
    os_mutex_unlock(&mem_mgmt);

    return module_list;
}

void im_mem_mgmt_init(void)
{
    s_module_list = NULL;
    mem_mgmt_module_id = 1;
}

uint32_t im_mem_module_register(const char *module_name)
{
    if (module_name == NULL) {
        return 0;
    }
    uint32_t module_id = 0;
    os_mutex_lock(&mem_mgmt);
    /* Already registered? Reuse the existing id */
    if (im_find_mem_module_by_name(module_name) != NULL) {
        im_mem_module_info *cur_module = im_find_mem_module_by_name(module_name);
        module_id = cur_module->module_id;
        os_mutex_unlock(&mem_mgmt);
        return module_id;
    }

    /* Allocate a new module entry */
    im_mem_module_info *new_module = (im_mem_module_info *)sys_cache_legacy_aligned_malloc(sizeof(im_mem_module_info));
    if (new_module == NULL) {
        os_mutex_unlock(&mem_mgmt);
        return 0;
    }

    memset(new_module, 0, sizeof(im_mem_module_info));
    new_module->module_id = mem_mgmt_module_id++;
    new_module->module_name = module_name;
    new_module->first_block = NULL;
    new_module->next = NULL;

    /* Insert at the head of the list */
    if (s_module_list == NULL) {
        s_module_list = new_module;
    } else {
        new_module->next = s_module_list;
        s_module_list = new_module;
    }
    module_id = new_module->module_id;
    os_mutex_unlock(&mem_mgmt);

    return module_id;
}

void *im_mem_mgmt_malloc(uint32_t module_id, const char *stage, size_t size)
{
    if (module_id == 0 || stage == NULL || size == 0) {
        IM_LOGE("param invalid\n");
        return NULL;
    }

    os_mutex_lock(&mem_mgmt);

    /* Look up the module by id */
    im_mem_module_info *module = im_find_mem_module_by_id(module_id, NULL);
    if (module == NULL) {
        IM_LOGE("module id invalid\n");
        os_mutex_unlock(&mem_mgmt);
        return NULL;
    }

    /* Allocate the user buffer */
    void *ptr = sys_cache_legacy_aligned_malloc(size);
    if (ptr == NULL) {
        IM_LOGE("malloc failed\n");
        os_mutex_unlock(&mem_mgmt);
        return NULL;
    }

    /* Allocate the tracking record */
    im_mem_block_info *block = (im_mem_block_info *)sys_cache_legacy_aligned_malloc(sizeof(im_mem_block_info));
    if (block == NULL) {
        IM_LOGE("malloc block failed\n");
        free(ptr);
        os_mutex_unlock(&mem_mgmt);
        return NULL;
    }

    block->stage_name = stage;
    block->address = ptr;
    block->size = size;
    block->status = IM_MEM_BLOCK_ALLOCATED;
    block->next = NULL;

    /* Update the module counters */
    module->total_allocations++;
    module->current_used += size;
    module->total_allocated += size;

    /* Insert the record at the head of the module block list */
    block->next = module->first_block;
    module->first_block = block;

    os_mutex_unlock(&mem_mgmt);

    return ptr;
}

void im_mem_mgmt_free(uint32_t module_id, void *ptr)
{
    if (ptr == NULL) {
        IM_LOGE("ptr is NULL\n");
        return;
    }

    IM_LOGI("module_id:%u\n", (unsigned)module_id);
    os_mutex_lock(&mem_mgmt);

    im_mem_module_info *module = NULL;
    im_mem_module_info *pre_module = NULL;
    im_mem_block_info *block = NULL;
    im_mem_block_info *prev_block = NULL;
    if (!find_block_info(module_id, ptr, &pre_module, &module, &block, &prev_block)) {
        module->total_frees++;
        module->current_used -= block->size;
        block->status = IM_MEM_BLOCK_FREED;
        /* Unlink the tracking record */
        if (prev_block == NULL) {
            module->first_block = block->next;
        } else {
            prev_block->next = block->next;
        }
        if (block != NULL) {
            free(block);
        }

        /* Every block of this module is freed, so drop the module as well */
        if (module->first_block == NULL) {
            if (pre_module == NULL) {
                s_module_list = module->next;
            } else {
                pre_module->next = module->next;
            }
            if (module != NULL) {
                free(module);
            }
        }
    }
    free(ptr);
    os_mutex_unlock(&mem_mgmt);
}

/*
 * Report layout follows the established mem_mgmt report: a global summary,
 * then one block per module with its live allocations.
 */
#define IM_MEM_MGMT_LINE "-------------------------------------------------------------\n"

/* Caller must hold the mem_mgmt mutex */
static void im_mem_mgmt_print_one(const im_mem_module_info *module)
{
    const im_mem_block_info *block;

    printf("module: %s\n", module->module_name);
    printf("Total allocated: %d KB | Current used: %d KB\n",
           (int)(module->total_allocated / 1024), (int)(module->current_used / 1024));
    printf("Allocation count: %d | Free count: %d\n",
           (int)module->total_allocations, (int)module->total_frees);

    printf(IM_MEM_MGMT_LINE);
    printf("%-12s %-13s %-12s %s\n", "Name", "Addr", "Size(KB)", "Status");
    printf(IM_MEM_MGMT_LINE);

    block = module->first_block;
    if (block == NULL) {
        printf("ALL Block Memory Are Freed!\n");
    } else {
        while (block != NULL) {
            printf("%-12s 0x%08X %-3s %-11d %s\n",
                   block->stage_name,
                   (unsigned int)(uintptr_t)block->address,
                   "",
                   (int)(block->size / 1024),
                   (block->status == IM_MEM_BLOCK_FREED) ? "Freed" : "Allocated");
            block = block->next;
        }
    }

    printf(IM_MEM_MGMT_LINE);
    printf("\n");
}

void im_mem_mgmt_print_all(void)
{
    const im_mem_module_info *module;
    uint32_t total_modules = 0;
    size_t total_used = 0;
    size_t total_allocated = 0;
    uint32_t total_allocations = 0;
    uint32_t total_frees = 0;

    /* The list is walked without the lock, same as the reference report code:
     * use it for debugging only, not while other tasks may free their last
     * block of a module. */
    if (s_module_list == NULL) {
        printf("All Memory Are Freed\n");
        return;
    }

    for (module = s_module_list; module != NULL; module = module->next) {
        total_modules++;
        total_used += module->current_used;
        total_allocated += module->total_allocated;
        total_allocations += module->total_allocations;
        total_frees += module->total_frees;
    }

    printf("==================Global Memory Statistics===================\n");
    printf("Total modules: %d\n", (int)total_modules);
    printf("Total system used: %d KB | Total system allocated: %d KB\n",
           (int)(total_used / 1024), (int)(total_allocated / 1024));
    printf("Total allocations: %d | Total frees: %d\n",
           (int)total_allocations, (int)total_frees);
    printf("\n");
    printf("==============Module Memory Statistics Summary===============\n");

    for (module = s_module_list; module != NULL; module = module->next) {
        im_mem_mgmt_print_one(module);
    }
}

int im_mem_mgmt_print_module(const char *module_name)
{
    const im_mem_module_info *module;

    if (module_name == NULL) {
        return -1;
    }

    for (module = s_module_list; module != NULL; module = module->next) {
        if (strcmp(module->module_name, module_name) == 0) {
            break;
        }
    }
    if (module == NULL) {
        printf("Module Memory Freed Or Module Name Not Exist\n");
        return -1;
    }

    printf("==============Module Memory Statistics Summary===============\n");
    im_mem_mgmt_print_one(module);
    return 0;
}
