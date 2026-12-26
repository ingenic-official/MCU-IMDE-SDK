/*
 * Copyright (c) 2023, Ingenic Semiconductor
 *
 */

#ifndef __MSC_SDIO_IRQ_H__
#define __MSC_SDIO_IRQ_H__

#include <stdint.h>
#include "msc-sdio-cis.h"

void sdio_run_irqs(struct msc_host *host);

error_code_t msc_sdio_claim_irq(struct sdio_func *func,
                                sdio_irq_handler_t *handler);

error_code_t msc_sdio_release_irq(struct sdio_func *func);

#endif /* __MSC_SDIO_IRQ_H__ */
