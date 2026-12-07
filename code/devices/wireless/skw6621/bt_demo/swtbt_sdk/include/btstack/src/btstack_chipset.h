/* Copyright (C) 2026 SeekwaveTech */

/**
 * @title Chipset Driver 
 * 
 * The API implements custom chipset initialization and support of proprietary extensions
 * to set UART baud rate, Bluetooth Address, and similar.
 *
 */

#ifndef BTSTACK_CHIPSET_H
#define BTSTACK_CHIPSET_H

#include <stdint.h>
#include "btstack_util.h"

#if defined __cplusplus
extern "C" {
#endif

typedef enum {
  BTSTACK_CHIPSET_DONE = 0,
  BTSTACK_CHIPSET_VALID_COMMAND,
  BTSTACK_CHIPSET_WARMSTART_REQUIRED,
  BTSTACK_CHIPSET_NO_INIT_SCRIPT,
} swtbt_stack_chipset_result_t;

/* API_START */

typedef struct {
    /**
     * chipset driver name
     */
    const char * name;

    /**
     * init driver
     * allows to reset init script index
     * @param transport_config
     */
    void (*init)(const void * transport_config);

    /**
     * support custom init sequences after RESET command
     * @param  hci_cmd_buffer to store generated command
     * @return result see swtbt_stack_chipset_result_t
     */
    swtbt_stack_chipset_result_t (*next_command)(uint8_t * hci_cmd_buffer); 

    /**
     * provide UART Baud Rate change command.
     * @param baudrate
     * @param hci_cmd_buffer to store generated command
     */
    void (*set_baudrate_command)(uint32_t baudrate, uint8_t *hci_cmd_buffer); 
    
    /** provide Set BD Addr command
     * @param baudrate
     * @param hci_cmd_buffer to store generated command
     */
    void (*set_bd_addr_command)(bd_addr_t addr, uint8_t *hci_cmd_buffer); 

} swtbt_stack_chipset_t;

/* API_END */

#if defined __cplusplus
}
#endif

#endif // BTSTACK_CHIPSET_H
