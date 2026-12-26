/*
 * Copyright (c) 2023, Ingenic Semiconductor
 *
 */

#ifndef __MSC_SDIO_IO_H__
#define __MSC_SDIO_IO_H__

#include <stdint.h>
#include "msc-sdio-cis.h"

void msc_sdio_claim_host(struct msc_host *host);

void msc_sdio_release_host(struct msc_host *host);

error_code_t msc_sdio_enable_func(struct sdio_func *func);

error_code_t msc_sdio_disable_func(struct sdio_func *func);

error_code_t msc_sdio_set_block_size(struct sdio_func *func, uint32_t blksz);

error_code_t msc_sdio_readb(struct sdio_func *func, uint32_t addr, uint8_t *value_out);

error_code_t msc_sdio_writeb(struct sdio_func *func, uint8_t value, uint32_t addr);

error_code_t msc_sdio_writeb_readb(struct sdio_func *func, uint8_t write_byte,
                                   uint32_t addr, uint8_t *value_out);

error_code_t msc_sdio_memcpy_fromio(struct sdio_func *func, void *dst,
                                    uint32_t addr, uint32_t count);

error_code_t msc_sdio_memcpy_toio(struct sdio_func *func, uint32_t addr,
                                  const void *src, uint32_t count);

error_code_t msc_sdio_readsb(struct sdio_func *func, void *dst, uint32_t addr, uint32_t count);

error_code_t msc_sdio_writesb(struct sdio_func *func, uint32_t addr,
                              const void *src, uint32_t count);

error_code_t msc_sdio_readw(struct sdio_func *func, uint32_t addr, uint16_t *value_out);

error_code_t msc_sdio_writew(struct sdio_func *func, uint16_t value, uint32_t addr);

error_code_t msc_sdio_readl(struct sdio_func *func, uint32_t addr, uint32_t *value_out);

error_code_t msc_sdio_writel(struct sdio_func *func, uint32_t value, uint32_t addr);

error_code_t msc_sdio_f0_readb(struct sdio_func *func, uint32_t addr, uint8_t *value_out);

error_code_t msc_sdio_f0_writeb(struct sdio_func *func, uint8_t value, uint32_t addr);

#endif /* __MSC_SDIO_IO_H__ */
