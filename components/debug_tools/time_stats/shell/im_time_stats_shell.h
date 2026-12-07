/**
 * @file im_time_stats_shell.h
 * @brief Shell command for the time_stats component.
 */
#ifndef IM_TIME_STATS_SHELL_H
#define IM_TIME_STATS_SHELL_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the "time_stats" shell command
 *
 * Commands:
 *   time_stats                  print every registered module
 *   time_stats <module>         print one module
 *   time_stats clean <module>   clear the counters of one module
 *   time_stats help             print usage
 *
 * @return IM_OK on success, otherwise an error code from im_shell_register_command()
 * @note Called once by the SDK during shell initialisation when
 *       CONFIG_DEBUG_TOOLS_TIME_STATS and CONFIG_MIDDLEWARE_SHELL are enabled.
 */
error_code_t im_shell_cmd_time_stats_register(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_TIME_STATS_SHELL_H */
