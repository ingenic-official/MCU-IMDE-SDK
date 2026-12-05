#ifndef IM_TIME_STATISTICS_H
#define IM_TIME_STATISTICS_H
#include <stdint.h>

/* Maximum number of modules */
#define IM_TIME_STATS_MAX_MODULES 12
/* Maximum number of stages per module */
#define IM_TIME_STATS_MAX_STAGES_PER_MODULE 8
/* Module name length in bytes, including the terminator */
#define IM_TIME_STATS_MODULE_NAME_LEN 16
/* Stage name length in bytes, including the terminator */
#define IM_TIME_STATS_STAGE_NAME_LEN 16
/* Composite id base: module index * INDEX_BASE + stage index (both 1-based) */
#define IM_TIME_STATS_INDEX_BASE 1000

/* Per-stage statistics */
typedef struct {
    char stage_name[IM_TIME_STATS_STAGE_NAME_LEN]; /* Stage name */
    uint64_t total_time_ns;                        /* Accumulated time in nanoseconds */
    uint64_t min_time_ns;                          /* Minimum duration in nanoseconds */
    uint64_t max_time_ns;                          /* Maximum duration in nanoseconds */
    uint32_t total_count;                          /* Number of samples */
    uint32_t count_below_low;                      /* Samples below threshold_low */
    uint32_t count_between;                        /* Samples between low and high */
    uint32_t count_above_high;                     /* Samples at or above threshold_high */
    float threshold_low;                           /* Low threshold in milliseconds */
    float threshold_high;                          /* High threshold in milliseconds */
    uint8_t thresholds_set;                        /* Non-zero once thresholds are set */
} im_time_stats_stage_t;

/* Module information: name plus the statistics of every stage */
typedef struct {
    char module_name[IM_TIME_STATS_MODULE_NAME_LEN];                   /* Module name */
    uint8_t in_use;                                                    /* Slot is registered */
    uint8_t first_count;                                               /* First sample recorded */
    uint64_t module_start_time;                                        /* Time of the first start */
    uint8_t stage_count;                                               /* Number of stages added */
    im_time_stats_stage_t stages[IM_TIME_STATS_MAX_STAGES_PER_MODULE]; /* Per-stage statistics */
} im_time_stats_module_info_t;

/* Global statistics area */
typedef struct {
    im_time_stats_module_info_t modules[IM_TIME_STATS_MAX_MODULES];    /* All modules */
    uint64_t start_time[IM_TIME_STATS_MAX_MODULES]
                       [IM_TIME_STATS_MAX_STAGES_PER_MODULE];          /* Per-stage start time */
    float threshold_low;                                               /* Low threshold in milliseconds */
    float threshold_high;                                              /* High threshold in milliseconds */
    int thresholds_set;                                                /* Thresholds configured */
} im_time_stats_t;

extern im_time_stats_t g_im_time_stats;

/**
 * @brief Initialise the statistics module
 * @note Clears every registered module; call once at startup.
 */
void im_time_stats_init(void);

/**
 * @brief Register a module and return its index
 * @param module_name Module name, copied into the module slot
 * @return module_index, or -1 on failure
 */
int im_time_stats_register_module(const char *module_name);

/**
 * @brief Unregister a module
 * @param module_index Module index
 * @return 0 on success, -1 on failure
 */
int im_time_stats_unregister_module(int module_index);

/**
 * @brief Clear the counters of every stage of a module
 * @param module_name Module name
 */
void im_time_stats_clean_module_count(const char *module_name);

/**
 * @brief Add a stage to a module
 * @param module_index Module index
 * @param stage_name Stage name, copied into the stage slot
 * @return Composite id on success, 0 on failure
 */
uint32_t im_time_stats_add_stage(uint16_t module_index, const char *stage_name);

/**
 * @brief Check whether a module name is registered
 * @param module_name Module name
 * @return 1 if registered, 0 otherwise
 */
int im_time_stats_module_exists(const char *module_name);

/**
 * @brief Set the threshold range of a stage, in milliseconds
 * @param composite_id Composite id returned by im_time_stats_add_stage()
 * @param low Low threshold in milliseconds, must be greater than 0
 * @param high High threshold in milliseconds, must be greater than low
 */
void im_time_stats_set_stage_thresholds(uint32_t composite_id, float low, float high);
/**
 * @brief Start timing a stage
 * @param composite_id Composite id returned by im_time_stats_add_stage()
 */
void im_time_stats_start(uint32_t composite_id);

/**
 * @brief Stop timing a stage and update its statistics
 * @param composite_id Composite id returned by im_time_stats_add_stage()
 */
void im_time_stats_end(uint32_t composite_id);

/**
 * @brief Print the statistics of every registered module
 *
 * Output format is the standard time_stats report layout:
 * a summary banner, one block per module (Counts / Min / Max / Avg in ms, fps,
 * and threshold percentages when the stage has thresholds set).
 *
 * @note Uses printf, so the component links stdio. No lock is taken while
 *       printing; a concurrent end() may change a value between two lines.
 */
void im_time_stats_print_all(void);

/**
 * @brief Print one module by name, same format as im_time_stats_print_all()
 * @param module_name Registered module name
 * @return 0 on success, -1 when module_name is NULL or not registered
 */
int im_time_stats_print_module(const char *module_name);

#endif // IM_TIME_STATISTICS_H
