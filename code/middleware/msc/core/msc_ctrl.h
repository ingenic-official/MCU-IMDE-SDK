/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */

#ifndef MSC_CTRL_H
#define MSC_CTRL_H

#include <stdint.h>
#include <stddef.h>
#include <drivers/g32s10/msc/hal_msc.h>
#include <drivers/g32s10/msc/msc_pinmux.h>

bool msc_ctrl_exists(uint32_t ctrl_id);
uint32_t msc_ctrl_count(void);
void *msc_ctrl_registered_device_get(uint32_t ctrl_id);
error_code_t msc_ctrl_registered_device_acquire(
    uint32_t ctrl_id, size_t size, void **device_out);
error_code_t msc_ctrl_registered_device_release(uint32_t ctrl_id, void *device);
error_code_t msc_ctrl_start(uint32_t ctrl_id,
                                      const msc_bus_pins_t *pins);
error_code_t msc_ctrl_stop(uint32_t ctrl_id);

struct msc_card;
hal_msc_drv_t *msc_ctrl_get_drv(uint32_t controller);
error_code_t msc_ctrl_cancel(uint32_t ctrl_id, error_code_t reason);

typedef uint32_t                        dma_addr_t;

enum cmd_response_type {
    MSC_CMD_RESP_TYPE_NONE          = 0,  /* length 0 */
    MSC_CMD_RESP_TYPE_LONG          = 1,  /* length 136 */
    MSC_CMD_RESP_TYPE_SHORT         = 2,  /* length 48 */
    MSC_CMD_RESP_TYPE_SHORT_BUSY    = 3,  /* length 48 */
};

#endif /* MSC_CTRL_H */
