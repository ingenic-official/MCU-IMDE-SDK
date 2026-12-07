/**
 * @file time_stats_sample.c
 * @brief Timing statistics demo for the debug_tools component.
 *
 * Registers one module with three stages, measures a small synthetic workload
 * and prints the resulting statistics.
 */
#include <string.h>

#include <systick.h>

#include <common/im_config.h>
#include <common/im_log.h>

#include "time_statistics.h"

#define TIME_SAMPLE_MODULE_NAME  "time_stats"
#define TIME_SAMPLE_ROUNDS       5U
#define TIME_SAMPLE_BUFFER_SIZE  1024U

enum {
    TIME_SAMPLE_STAGE_INIT = 0,
    TIME_SAMPLE_STAGE_WORK,
    TIME_SAMPLE_STAGE_CLEAN,
};

static uint8_t s_work_buffer[TIME_SAMPLE_BUFFER_SIZE];

static void time_sample_busy_work(uint32_t loops)
{
    volatile uint32_t acc = 0;
    uint32_t i;

    for (i = 0; i < loops; i++) {
        acc += i * 3U + 1U;
    }

    (void)acc;
}

int time_stats_sample_run(void)
{
    static const char *const stage_names[] = {"init", "work", "clean"};
    uint32_t stage_id[TIME_SAMPLE_STAGE_CLEAN + 1];
    int module_index;
    int i;
    uint32_t round;

    IM_LOGI("[time] timing statistics sample start");

    im_time_stats_init();
    module_index = im_time_stats_register_module(TIME_SAMPLE_MODULE_NAME);
    if (module_index < 0) {
        IM_LOGE("[time] register module failed");
        return -1;
    }

    for (i = 0; i <= TIME_SAMPLE_STAGE_CLEAN; i++) {
        stage_id[i] = im_time_stats_add_stage((uint16_t)module_index, stage_names[i]);
        if (stage_id[i] == 0U) {
            IM_LOGE("[time] add stage %s failed", stage_names[i]);
            return -1;
        }
    }

    im_time_stats_set_stage_thresholds(stage_id[TIME_SAMPLE_STAGE_WORK], 1.0f, 4.0f);

    for (round = 0; round < TIME_SAMPLE_ROUNDS; round++) {
        im_time_stats_start(stage_id[TIME_SAMPLE_STAGE_INIT]);
        memset(s_work_buffer, (int)(round + 1U), sizeof(s_work_buffer));
        im_time_stats_end(stage_id[TIME_SAMPLE_STAGE_INIT]);

        im_time_stats_start(stage_id[TIME_SAMPLE_STAGE_WORK]);
        time_sample_busy_work(2000U + round * 2000U);
        systick_delay_us(500U + round * 250U);
        im_time_stats_end(stage_id[TIME_SAMPLE_STAGE_WORK]);

        im_time_stats_start(stage_id[TIME_SAMPLE_STAGE_CLEAN]);
        memset(s_work_buffer, 0, sizeof(s_work_buffer));
        im_time_stats_end(stage_id[TIME_SAMPLE_STAGE_CLEAN]);
    }

    /* Component API: standard report layout */
    (void)im_time_stats_print_module(TIME_SAMPLE_MODULE_NAME);

    IM_LOGI("[time] timing statistics sample done");
    return 0;
}
