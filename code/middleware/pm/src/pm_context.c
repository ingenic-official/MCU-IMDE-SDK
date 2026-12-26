/**
 * @file pm_context.c
 * @brief PM module suspend/resume around CPU context save/restore.
 */

#include "pm_context.h"

#include "im_irq_port.h"

error_code_t pm_suspend(void)
{
    return im_irq_port_suspend();
}

error_code_t pm_resume(void)
{
    error_code_t ret = im_irq_port_resume();

    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    return ret;
}
