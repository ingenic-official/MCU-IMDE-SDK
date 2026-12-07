/* Copyright (C) 2026 SeekwaveTech */

#ifndef INGENIC_BTSTACK_PORT_H
#define INGENIC_BTSTACK_PORT_H

#include "swtbt_hci.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*swtbt_stack_port_app_init_fn)(void);

/*
 * Fill BTstack host RX/wake hooks into an application-owned load config.
 * Call before swtbt_drv_load(). Does not load the driver and does not touch
 * NV / BD_ADDR / fs_ops / log path fields — those stay application policy.
 */
void swtbt_stack_port_bind_drv_cfg(swtbt_drv_load_cfg_t *cfg);

/* Call once from the application's dedicated Host task, AFTER swtbt_drv_load().
 * Initializes the fixed library configuration, FreeRTOS run loop, SeekWave HCI
 * transport adapter, L2CAP and SM; calls app_init on that task BEFORE HCI
 * power-on, then enters the run loop.
 * The application owns: swtbt_drv_load/unload, task creation, shell,
 * profiles/service registration. This call runs until the run loop is stopped.
 * All later protocol API calls must execute on this same Host/run-loop task.
 * The exported btstack_config.h must match the binary and cannot be overridden
 * to add pools/profiles to an already built library.
 */
void swtbt_stack_port_run(swtbt_stack_port_app_init_fn app_init);

#ifdef __cplusplus
}
#endif

#endif /* INGENIC_BTSTACK_PORT_H */
