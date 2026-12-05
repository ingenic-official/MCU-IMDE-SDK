#include <string.h>
#include <stdio.h>
#include <systick.h>
#include <common/im_log.h>
#include <os/mutex.h>
#include "time_statistics.h"

im_time_stats_t g_im_time_stats = {0};
static DEFINE_MUTEX(time_stats);

/**
 * @brief Build the composite id of one stage
 * @param module_index Module index
 * @param stage_index Stage index inside the module
 * @return module id * IM_TIME_STATS_INDEX_BASE + stage number (both 1-based)
 */
static uint32_t generate_composite_id(uint16_t module_index, uint16_t stage_index)
{
    return (uint32_t)((module_index + 1) * IM_TIME_STATS_INDEX_BASE + (stage_index + 1));
}

/**
 * @brief Split a composite id into module index and stage index
 * @param composite_id Composite id
 * @param module_index Returns the module index
 * @param stage_index Returns the stage index inside the module
 * @return -1 on failure, 0 on success
 */
static int parse_composite_id(uint32_t composite_id, uint16_t *module_index, uint16_t *stage_index)
{
    uint16_t module_seq = (uint16_t)(composite_id / IM_TIME_STATS_INDEX_BASE);
    /* The stage number is 1-based, convert it to a 0-based index */
    uint16_t stage_seq = composite_id % IM_TIME_STATS_INDEX_BASE;
    *module_index = module_seq - 1;
    *stage_index = stage_seq - 1;

    if (*module_index >= IM_TIME_STATS_MAX_MODULES) {
        IM_LOGE("module_index:%d invalid\n", *module_index);
        return -1;
    }
    if (*stage_index >= g_im_time_stats.modules[*module_index].stage_count) {
        IM_LOGE("stage index:%d invalid\n", *stage_index);
        return -1;
    }
    if (!g_im_time_stats.modules[*module_index].in_use) {
        IM_LOGE("modules:%d not register\n", *module_index);
        return -1;
    }
    return 0;
}

void im_time_stats_init(void)
{
    memset(&g_im_time_stats, 0, sizeof(im_time_stats_t));
    g_im_time_stats.thresholds_set = 0;
    g_im_time_stats.threshold_low = 0.0f;
    g_im_time_stats.threshold_high = 0.0f;
}

int im_time_stats_register_module(const char *module_name)
{
    if (module_name == NULL) {
        IM_LOGE("module name is NULL\n");
        return -1;
    }
    if (strlen(module_name) > IM_TIME_STATS_MODULE_NAME_LEN) {
        IM_LOGE("module name is too long\n");
        return -1;
    }

    os_mutex_lock(&time_stats);
    int module_index = -1;

    /* Reuse the slot when the module name is already registered */
    for (int i = 0; i < IM_TIME_STATS_MAX_MODULES; i++) {
        if (g_im_time_stats.modules[i].in_use &&
            strncmp(g_im_time_stats.modules[i].module_name, module_name, IM_TIME_STATS_MODULE_NAME_LEN - 1) == 0) {
            module_index = i;
            break;
        }
    }

    /* Otherwise allocate a free slot */
    if (module_index == -1) {
        for (int i = 0; i < IM_TIME_STATS_MAX_MODULES; i++) {
            if (!g_im_time_stats.modules[i].in_use) {
                strncpy(g_im_time_stats.modules[i].module_name, module_name, IM_TIME_STATS_MODULE_NAME_LEN - 1);
                g_im_time_stats.modules[i].module_name[IM_TIME_STATS_MODULE_NAME_LEN - 1] = '\0';
                g_im_time_stats.modules[i].in_use = 1;
                memset(g_im_time_stats.modules[i].stages, 0, sizeof(im_time_stats_stage_t) * IM_TIME_STATS_MAX_STAGES_PER_MODULE);
                module_index = i;
                break;
            }
        }
    }
    os_mutex_unlock(&time_stats);
    IM_LOGI("module_index:%d\n", module_index);

    return module_index;
}

int im_time_stats_unregister_module(int module_index)
{
    if (module_index < 0) {
        IM_LOGE("module_index: %d invalid\n", module_index);
        return -1;
    }
    os_mutex_lock(&time_stats);

    /* Only an in-use entry has to be cleared */
    if (g_im_time_stats.modules[module_index].in_use) {
        memset(&g_im_time_stats.modules[module_index], 0, sizeof(g_im_time_stats.modules[module_index]));
        memset(&g_im_time_stats.start_time[module_index], 0, sizeof(g_im_time_stats.start_time[module_index]));
    } else {
        IM_LOGE("module_index: %d not register\n", module_index);
        os_mutex_unlock(&time_stats);
        return -1;
    }
    os_mutex_unlock(&time_stats);

    return 0;
}

void im_time_stats_clean_module_count(const char *module_name)
{
    if (module_name == NULL) {
        IM_LOGE("module name is NULL\n");
        return;
    }
    os_mutex_lock(&time_stats);
    IM_LOGI("clear %s module count\n", module_name);
    for (int i = 0; i < IM_TIME_STATS_MAX_MODULES; i++) {
        if (g_im_time_stats.modules[i].in_use &&
            strncmp(g_im_time_stats.modules[i].module_name, module_name, IM_TIME_STATS_MODULE_NAME_LEN - 1) == 0) {
            g_im_time_stats.modules[i].first_count = 0;
            g_im_time_stats.modules[i].module_start_time = 0;
            for (int j = 0; j <= g_im_time_stats.modules[i].stage_count; j++) {
                g_im_time_stats.modules[i].stages[j].total_time_ns = 0;
                g_im_time_stats.modules[i].stages[j].min_time_ns = 0;
                g_im_time_stats.modules[i].stages[j].max_time_ns = 0;
                g_im_time_stats.modules[i].stages[j].total_count = 0;
                g_im_time_stats.modules[i].stages[j].count_below_low = 0;
                g_im_time_stats.modules[i].stages[j].count_between = 0;
                g_im_time_stats.modules[i].stages[j].count_above_high = 0;
            }
            break;
        }
    }
    os_mutex_unlock(&time_stats);
}

uint32_t im_time_stats_add_stage(uint16_t module_index, const char *stage_name)
{
    if (module_index >= IM_TIME_STATS_MAX_MODULES) {
        IM_LOGE("module_index:%d invalid\n", module_index);
        return 0;
    }
    if (stage_name == NULL) {
        IM_LOGE("stage name is NULL\n");
        return 0;
    }
    if (strlen(stage_name) > IM_TIME_STATS_STAGE_NAME_LEN) {
        IM_LOGE("stage name is too long\n");
        return -1;
    }
    if (!g_im_time_stats.modules[module_index].in_use) {
        IM_LOGE("modules:%d not register\n", module_index);
        return 0;
    }
    os_mutex_lock(&time_stats);
    im_time_stats_module_info_t *module = &g_im_time_stats.modules[module_index];

    /* Reject new stages once the per-module limit is reached */
    if (module->stage_count >= IM_TIME_STATS_MAX_STAGES_PER_MODULE) {
        os_mutex_unlock(&time_stats);
        return 0;
    }

    uint16_t stage_index = module->stage_count;
    im_time_stats_stage_t *new_stage = &module->stages[stage_index];
    strncpy(new_stage->stage_name, stage_name, IM_TIME_STATS_STAGE_NAME_LEN - 1);
    new_stage->stage_name[IM_TIME_STATS_STAGE_NAME_LEN - 1] = '\0';
    /* Update the module stage count */
    module->stage_count++;
    /* Build the composite id */
    uint32_t composite_id = generate_composite_id(module_index, stage_index);
    os_mutex_unlock(&time_stats);

    IM_LOGI("composite_id:%u\n", (unsigned)composite_id);
    return composite_id;
}

int im_time_stats_module_exists(const char *module_name)
{
    int exists = 0;
    if (module_name == NULL)
        return 0;

    os_mutex_lock(&time_stats);
    for (int i = 0; i < IM_TIME_STATS_MAX_MODULES; i++) {
        if (g_im_time_stats.modules[i].in_use &&
            strncmp(g_im_time_stats.modules[i].module_name, module_name, IM_TIME_STATS_MODULE_NAME_LEN - 1) == 0) {
            exists = 1;
            break;
        }
    }

    os_mutex_unlock(&time_stats);
    return exists;
}

void im_time_stats_set_stage_thresholds(uint32_t composite_id, float low, float high)
{
    uint16_t module_index;
    uint16_t stage_index;

    // Parse and validate the composite id
    if (low <= 0 || high <= low) {
        IM_LOGE("thresholds invalid\n");
        return;
    }
    if (parse_composite_id(composite_id, &module_index, &stage_index)) {
        IM_LOGE("parse composite id failed\n");
        return;
    }
    os_mutex_lock(&time_stats);
    im_time_stats_stage_t *stage = &g_im_time_stats.modules[module_index].stages[stage_index];
    stage->threshold_low = low;
    stage->threshold_high = high;
    stage->thresholds_set = 1;
    os_mutex_unlock(&time_stats);
}

void im_time_stats_start(uint32_t composite_id)
{
    uint16_t module_index;
    uint16_t stage_index;

    if (parse_composite_id(composite_id, &module_index, &stage_index)) {
        IM_LOGE("parse composite id failed\n");
        return;
    }
    /* Record the start time */
    g_im_time_stats.start_time[module_index][stage_index] = systick_get_time_ns();
    if (!g_im_time_stats.modules[module_index].first_count) {
        g_im_time_stats.modules[module_index].module_start_time = systick_get_time_ns();
        g_im_time_stats.modules[module_index].first_count = 1;
    }
}

void im_time_stats_end(uint32_t composite_id)
{
    uint16_t module_index;
    uint16_t stage_index;
    if (parse_composite_id(composite_id, &module_index, &stage_index)) {
        IM_LOGE("parse composite id failed\n");
        return;
    }
    /* Read the end time and compute the elapsed time */
    uint64_t end_time = systick_get_time_ns();
    uint64_t start_time = g_im_time_stats.start_time[module_index][stage_index];
    uint64_t duration_ns = end_time - start_time;
    if (duration_ns <= 0) {
        IM_LOGE("duration_ns invalid\n");
        return;
    }

    os_mutex_lock(&time_stats);
    im_time_stats_stage_t *stage_stats = &g_im_time_stats.modules[module_index].stages[stage_index];

    /* Update the total count and the total time */
    stage_stats->total_count++;
    stage_stats->total_time_ns += duration_ns;

    /* Update the min and max values */
    if (stage_stats->total_count == 1) {
        stage_stats->min_time_ns = duration_ns;
        stage_stats->max_time_ns = duration_ns;
    } else {
        if (duration_ns < stage_stats->min_time_ns) {
            stage_stats->min_time_ns = duration_ns;
        }
        if (duration_ns > stage_stats->max_time_ns) {
            stage_stats->max_time_ns = duration_ns;
        }
    }
    /* Update the threshold bucket counters */
    if (stage_stats->thresholds_set) {
        float duration_ms = (float)duration_ns / 1000000.0f;

        if (duration_ms < stage_stats->threshold_low) {
            stage_stats->count_below_low++;
        } else if (duration_ms < stage_stats->threshold_high) {
            stage_stats->count_between++;
        } else {
            stage_stats->count_above_high++;
        }
    }
    os_mutex_unlock(&time_stats);
}

/**
 * @brief 92 dashes used by the report layout
 */
#define IM_TIME_STATS_DASH_LINE \
    "--------------------------------------------------------------------------------------------"

/**
 * @brief Print one module in the standard report layout
 * @param module_index Module index in g_im_time_stats.modules
 * @note No lock is taken: a concurrent end() may update a
 *       field between two prints, the output stays readable but is not a snapshot.
 */
static void im_time_stats_print_one(uint16_t module_index)
{
    im_time_stats_module_info_t *module;
    int stage;

    if (module_index >= IM_TIME_STATS_MAX_MODULES) {
        return;
    }
    module = &g_im_time_stats.modules[module_index];
    if (!module->in_use) {
        return;
    }

    printf("\n");
    printf("\nModule: %s", module->module_name);
    printf("\n");

    for (stage = 0; stage < module->stage_count; stage++) {
        im_time_stats_stage_t *stats = &module->stages[stage];
        float avg_ms;
        float min_ms;
        float max_ms;
        float fps = 0.0f;
        float below_low_percent;
        float between_percent;
        float above_high_percent;

        if (stats->total_count == 0) {
            continue;
        }

        avg_ms = (float)stats->total_time_ns / (1000000.0f * (float)stats->total_count);
        min_ms = (float)stats->min_time_ns / 1000000.0f;
        max_ms = (float)stats->max_time_ns / 1000000.0f;

        if (stats->total_time_ns > 0 && module->module_start_time > 0) {
            uint64_t end_time_ns = systick_get_time_ns();
            uint64_t total_time_ns = end_time_ns - module->module_start_time;

            if (total_time_ns > 0) {
                fps = (float)stats->total_count / ((float)total_time_ns / 1000000000.0f);
            }
        }

        below_low_percent = (float)stats->count_below_low / (float)stats->total_count * 100.0f;
        between_percent = (float)stats->count_between / (float)stats->total_count * 100.0f;
        above_high_percent = (float)stats->count_above_high / (float)stats->total_count * 100.0f;

        /* Header; the %-2s placeholders keep the column spacing of the report */
        printf("\n%-11s %-10s %-12s %-12s %-12s %-6s", "", "Counts", "Min(ms)", "Max(ms)", "Avg(ms)", "fps");
        if (stats->thresholds_set) {
            printf("  <%.0fms(%%) %-2s %.0f-%.0fms(%%) %-2s >%.0fms(%%)",
                   (double)stats->threshold_low, "",
                   (double)stats->threshold_low, (double)stats->threshold_high, "",
                   (double)stats->threshold_high);
        }

        /* Stage name followed by the dash line */
        printf("\n%-12s", stats->stage_name);
        printf("%s", IM_TIME_STATS_DASH_LINE);

        /* Data row */
        printf("\n%-11s %-10u %-12.2f %-12.2f %-12.2f %-6.2f",
               "", (unsigned)stats->total_count,
               (double)min_ms, (double)max_ms, (double)avg_ms, (double)fps);
        if (stats->thresholds_set) {
            printf("  %-11.1f %-13.1f %-11.1f",
                   (double)below_low_percent, (double)between_percent, (double)above_high_percent);
        }
        printf("\n");
    }
}

void im_time_stats_print_all(void)
{
    int i;

    printf("\n======================================== Time Statistics Summary ========================================");
    for (i = 0; i < IM_TIME_STATS_MAX_MODULES; i++) {
        if (g_im_time_stats.modules[i].in_use) {
            im_time_stats_print_one((uint16_t)i);
        }
    }
    printf("\n=========================================================================================================\n");
}

int im_time_stats_print_module(const char *module_name)
{
    int found = -1;
    int i;

    if (module_name == NULL) {
        return -1;
    }

    os_mutex_lock(&time_stats);
    for (i = 0; i < IM_TIME_STATS_MAX_MODULES; i++) {
        if (g_im_time_stats.modules[i].in_use &&
            strncmp(g_im_time_stats.modules[i].module_name, module_name,
                    IM_TIME_STATS_MODULE_NAME_LEN - 1) == 0) {
            found = i;
            break;
        }
    }
    os_mutex_unlock(&time_stats);

    if (found < 0) {
        return -1;
    }

    printf("\n======================================== Time Statistics Summary ========================================");
    im_time_stats_print_one((uint16_t)found);
    printf("\n=========================================================================================================\n");
    return 0;
}
