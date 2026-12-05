#ifndef IRQ_ACC_H
#define IRQ_ACC_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Setup IRQ ACC hardware state.
 * @note On V0 bare-metal ACC builds, this programs ACC MSP/PSP/MINTCTRL. On
 *       V0 non-ACC builds, it clears ACC CSR state. FreeRTOS ACC setup is
 *       handled by the FreeRTOS port.
 */
error_code_t irq_acc_setup(void);

#ifdef __cplusplus
}
#endif

#endif /* IRQ_ACC_H */
