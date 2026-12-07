/**
 * @file mem_mgmt_sample.c
 * @brief Memory accounting demo for the debug_tools component.
 *
 * Allocates several buffers through im_mem_mgmt_malloc(), prints the per-module
 * accounting report, then releases them through im_mem_mgmt_free().
 */
#include <common/im_log.h>

#include "mem_mgmt.h"

#define MEM_SAMPLE_MODULE_NAME  "mem_mgmt"
#define MEM_SAMPLE_ROUNDS       5U
#define MEM_SAMPLE_BASE_BYTES   1024U

int mem_mgmt_sample_run(void)
{
    void *buffers[MEM_SAMPLE_ROUNDS] = {0};
    uint32_t module_id;
    uint32_t round;
    int ret = 0;

    IM_LOGI("[mem] memory accounting sample start");

    im_mem_mgmt_init();
    module_id = im_mem_module_register(MEM_SAMPLE_MODULE_NAME);
    if (module_id == 0U) {
        IM_LOGE("[mem] register module failed");
        return -1;
    }

    for (round = 0; round < MEM_SAMPLE_ROUNDS; round++) {
        const size_t bytes = (size_t)MEM_SAMPLE_BASE_BYTES * (round + 1U);

        buffers[round] = im_mem_mgmt_malloc(module_id, "sample-buffer", bytes);
        if (buffers[round] == NULL) {
            IM_LOGE("[mem] round %u: allocation of %u bytes failed",
                    (unsigned)round, (unsigned)bytes);
            ret = -1;
            break;
        }

        IM_LOGI("[mem] round %u: allocated %u bytes at %p",
                (unsigned)round, (unsigned)bytes, buffers[round]);
    }

    /* Component API: prints the standard mem_mgmt report */
    im_mem_mgmt_print_all();

    for (round = 0; round < MEM_SAMPLE_ROUNDS; round++) {
        if (buffers[round] != NULL) {
            im_mem_mgmt_free(module_id, buffers[round]);
            buffers[round] = NULL;
        }
    }

    IM_LOGI("[mem] memory accounting sample done");
    return ret;
}
