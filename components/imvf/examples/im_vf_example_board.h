#ifndef IM_VF_EXAMPLE_BOARD_H
#define IM_VF_EXAMPLE_BOARD_H

/*
 * Hardware hooks for the IMVF examples.  The implementation currently lives
 * next to the examples and is intended to move to the selected BSP later.
 */

#include <stdint.h>
#include <im_error.h>

void im_vf_example_prepare_sensor(void);
error_code_t im_vf_example_prepare_camera_display(uint32_t camera_id);
int im_vf_example_lcd_power_on(const char *name);
void im_vf_example_lcd_power_off(const char *name);
error_code_t im_vf_example_camera_register(uint32_t camera_id);

#endif /* IM_VF_EXAMPLE_BOARD_H */
