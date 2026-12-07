/**
 * @file im_mem_mgmt_shell.h
 * @brief Shell command for the mem_mgmt component.
 */
#ifndef IM_MEM_MGMT_SHELL_H
#define IM_MEM_MGMT_SHELL_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the "mem_mgmt" shell command
 *
 * Commands:
 *   mem_mgmt                  print every registered module
 *   mem_mgmt <module>         print one module
 *   mem_mgmt help             print usage
 *
 * @return IM_OK on success, otherwise an error code from im_shell_register_command()
 * @note Called once by the SDK during shell initialisation when
 *       CONFIG_DEBUG_TOOLS_MEM_MGMT and CONFIG_MIDDLEWARE_SHELL are enabled.
 */
error_code_t im_shell_cmd_mem_mgmt_register(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_MEM_MGMT_SHELL_H */
