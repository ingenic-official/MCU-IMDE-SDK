/*
 *
 * Maps AIC8800 driver's Linux-style SDIO type/function names to
 *
 * Strategy:
 *   1. #define field aliases → struct field name mapping
 *   2. inline wrappers   → API name / signature differences
 *   3. new types          → sdio_device_id, sdio_driver_t (not in SDK)
 */
#ifndef _AIC_SDIO_BRIDGE_H_
#define _AIC_SDIO_BRIDGE_H_

#include <msc-core.h>
#include <msc-sdio-io.h>
#include <msc-sdio-irq.h>
#include <msc-sdio-cis.h>
#include <msc-sdio.h>

#include "sdio_def.h"

#define mmc_card   msc_card
#define mmcsd_card msc_card
#define mmc_host   msc_host

/* struct msc_card fields */
#define sdio_function     sdio_func      /* card->sdio_function[i] → sdio_func[i] */
#define sdio_function_num sdio_funcs     /* card->sdio_function_num → sdio_funcs */

/* struct sdio_cis fields */
#define manufacturer vendor              /* cis.manufacturer → cis.vendor */
#define product      device              /* cis.product → cis.device */

/* struct sdio_func fields */
#define func_code    class               /* func->func_code → func->class */
#define max_blk_size max_blksize         /* func->max_blk_size → max_blksize */
#define cur_blk_size cur_blksize         /* func->cur_blk_size → cur_blksize */

/* ====================================================================
 * 3. MMC/MSC capability flag aliases
 * ==================================================================== */
#define MMCSD_SUP_SDIO_IRQ  (1 << 5)
#define MMC_CAP_SDIO_IRQ     MSC_CAP_SDIO_IRQ
#define MMC_CAP_4_BIT_DATA   MSC_CAP_4_BIT_DATA
#define MMC_CAP_SD_HIGHSPEED MSC_CAP_SD_HIGHSPEED
#define MMC_CAP_NONREMOVABLE (1 << 8)
#define MMC_VDD_33_34        (1 << 6)
#define MMC_VDD_32_33        (1 << 7)

/* ====================================================================
 * 4. Inline wrappers — map AIC8800 driver's Linux-style SDIO API
 *    to proj MSC msc_sdio_*() functions.
 *    Proj MSC returns error_code_t with output via pointer parameters;
 * ==================================================================== */

/* sdio_io_readb(func, addr, &err) → msc_sdio_readb(func, addr, &value_out)
 * returns error_code_t, value via &value_out */
static inline uint8_t sdio_io_readb(struct sdio_func *func,
                                    unsigned int addr, int *err_ret)
{
    uint8_t value = 0;
    error_code_t e = msc_sdio_readb(func, addr, &value);
    if (err_ret != NULL) {
        *err_ret = (e == IM_OK) ? 0 : -1;
    }
    return value;
}

/* sdio_io_writeb(func, addr, data) → msc_sdio_writeb(func, data, addr)
 * returns error_code_t */
static inline int sdio_io_writeb(struct sdio_func *func,
                                 unsigned int addr, uint8_t data)
{
    error_code_t e = msc_sdio_writeb(func, data, addr);
    return (e == IM_OK) ? 0 : -1;
}

/* sdio_io_rw_extended_block(func, write, addr, incr_addr, buf, count)
 * → msc_sdio_readsb() / msc_sdio_writesb() */
static inline int sdio_io_rw_extended_block(struct sdio_func *func,
                                            int write, unsigned int addr,
                                            int incr_addr, uint8_t *buf,
                                            int count)
{
    error_code_t e;
    (void)incr_addr;
    if (write) {
        e = msc_sdio_writesb(func, addr, buf, (uint32_t)count);
    } else {
        e = msc_sdio_readsb(func, buf, addr, (uint32_t)count);
    }
    return (e == IM_OK) ? 0 : -1;
}

/* sdio_attach_irq(func, handler) → msc_sdio_claim_irq(func, handler) */
static inline int sdio_attach_irq(struct sdio_func *func,
                                  sdio_irq_handler_t *handler)
{
    error_code_t e = msc_sdio_claim_irq(func, handler);
    return (e == IM_OK) ? 0 : -1;
}

/* sdio_detach_irq(func) → msc_sdio_release_irq(func) */
#define sdio_detach_irq(func) \
    ((msc_sdio_release_irq(func) == IM_OK) ? 0 : -1)

/* sdio_enable_func(func) → msc_sdio_enable_func(func) */
#define sdio_enable_func(func) \
    ((msc_sdio_enable_func(func) == IM_OK) ? 0 : -1)

/* sdio_claim_irq → msc_sdio_claim_irq */
#define sdio_claim_irq(func, handler) \
    ((msc_sdio_claim_irq(func, handler) == IM_OK) ? 0 : -1)

/* sdio_release_irq → msc_sdio_release_irq */
#define sdio_release_irq(func) \
    ((msc_sdio_release_irq(func) == IM_OK) ? 0 : -1)

/* ====================================================================
 * 5. Types not present in SDK — defined here for AIC8800 driver
 * ==================================================================== */

#define SDIO_VENDOR_ID_AIC8800D80  0xc8a1
#define SDIO_DEVICE_ID_AIC8800D80  0x0082

struct sdio_device_id {
    uint8_t  class_id;
    uint16_t vendor;
    uint16_t device;
};

struct sdio_driver_t {
    int  (*probe)(struct msc_card *card);
    int  (*remove)(struct msc_card *card);
    char *name;
    struct sdio_device_id *id;
};

/* Declared in sdio_bus.c */
extern int sdio_register_driver(struct sdio_driver_t *drv);
extern void sdio_bus_card_add(struct msc_card *card);
extern int sdio_bus_probe(struct msc_card *card);
extern int sdio_bus_remove(struct msc_card *card);

#endif /* _AIC_SDIO_BRIDGE_H_ */
