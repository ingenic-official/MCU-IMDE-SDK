#include "irq_acc.h"

#include <stdint.h>

#include "csr.h"
#include "im_config.h"
#include "im_error.h"

#if defined(CONFIG_BUILD_CORE_V0)
#include "lds_symbol.h"
#endif

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_ACC_MODE) && \
    !defined(CONFIG_OS_BACKEND_FREERTOS)
#define SOC_IRQ_ACC_MINTCTRL_VALUE    0xFU /* ACC_MODE | TAIL_CHAIN | MIE | MSP */
#endif

error_code_t irq_acc_setup(void)
{
#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_ACC_MODE) && \
    !defined(CONFIG_OS_BACKEND_FREERTOS)
    csr_write(CSR_MSP, (uintptr_t)&_irq_stack_end);
    csr_write(CSR_PSP, (uintptr_t)&_user_stack_end);
    csr_write(CSR_MINTCTRL, SOC_IRQ_ACC_MINTCTRL_VALUE);
#elif defined(CONFIG_BUILD_CORE_V0) && !defined(CONFIG_IRQ_ACC_MODE)
    csr_write(CSR_MSP, 0U);
    csr_write(CSR_PSP, 0U);
    csr_write(CSR_MINTCTRL, 0U);
#endif
    /* V0 ACC FreeRTOS programs MSP/PSP/MINTCTRL in the FreeRTOS port. */
    /* V1 does not use ACC CSR setup in this path. */
    return IM_OK;
}
