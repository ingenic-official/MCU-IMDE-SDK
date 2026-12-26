/**
 * @file atbm_os_sdio.h
 * @brief ATBM SDIO abstraction — mapped to proj MSC SDIO transport layer.
 */
#ifndef ATBM_OS_SDIO_H
#define ATBM_OS_SDIO_H

#include "atbm_type.h"
#include "msc-sdio.h"
#include "msc-sdio-cis.h"

/*
 * The ATBM vendor code uses `atbm_sdio_func` everywhere.
 * In the proj MSC layer the type is `struct sdio_func`.
 */
#define atbm_sdio_func  sdio_func

struct atbm_sdio_device_id {
    char id[8];
};

/*
 * NOTE: atbm_sdio_register_init / atbm_sdio_register_deinit are defined
 * by the vendor code (hal/sdio/atbm_sdio.c).  Do not redeclare here.
 */

/* Host claim / release (mutex-based) */
void atbm_sdio_claim_host(struct atbm_sdio_func *func);
void atbm_sdio_release_host(struct atbm_sdio_func *func);

/* Function enable / disable */
atbm_int32 atbm_sdio_enable_func(struct atbm_sdio_func *func);
void       atbm_sdio_disable_func(struct atbm_sdio_func *func);

/* Private driver data */
void       atbm_sdio_set_drvdata(struct atbm_sdio_func *func, void *priv);
void      *atbm_sdio_get_drvdata(struct atbm_sdio_func *func);

/* IRQ */
int  atbm_sdio_claim_irq(struct atbm_sdio_func *func,
                         void (*irq_handle)(struct atbm_sdio_func *func));
int  atbm_sdio_release_irq(struct atbm_sdio_func *func);

/* Data transfer */
int           __atbm_sdio_memcpy_fromio(struct atbm_sdio_func *func,
                                        void *dst, unsigned int addr,
                                        int count);
int           __atbm_sdio_memcpy_toio(struct atbm_sdio_func *func,
                                      unsigned int addr, void *src,
                                      int count);
unsigned char atbm_sdio_f0_readb(struct atbm_sdio_func *func,
                                 unsigned int addr, int *retval);
void          atbm_sdio_f0_writeb(struct atbm_sdio_func *func,
                                  unsigned char regdata, unsigned int addr,
                                  int *retval);

/* Block size */
int           atbm_sdio_set_blocksize(struct atbm_sdio_func *func,
                                      int blocksize);
atbm_uint32   atbm_sdio_alignsize(struct atbm_sdio_func *func,
                                  atbm_uint32 size);

void atbm_sdio_gpioirq_en(struct atbm_sdio_func *func, atbm_uint8 en);

/* Check for function 4 */
struct atbm_sdio_func *atbm_sdio_check_init_func4(struct atbm_sdio_func *func);

/* Exported from the SDIO probe path */
extern int  atbm_sdio_probe(struct atbm_sdio_func *func,
                           const struct atbm_sdio_device_id *id);

/* SDIO host IRQ control */
void atbm_sdio_host_enable_irq(int enable);

/* The platform owns enumeration; the vendor register path is bypassed. */
int  atbm_sdio_register_init(void);
void atbm_sdio_register_deinit(void);

#endif /* ATBM_OS_SDIO_H */
