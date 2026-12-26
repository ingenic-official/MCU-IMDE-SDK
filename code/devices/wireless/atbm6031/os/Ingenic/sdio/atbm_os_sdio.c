/**
 * @file atbm_os_sdio.c
 * @brief ATBM SDIO adaptation — uses proj MSC SDIO directly.
 *
 * The ATBM vendor code calls through the atbm_sdio_* wrappers.
 * We map those to the proj MSC SDIO (msc-sdio.h, msc-sdio-io.h, msc-sdio-irq.h)
 * and use the shared im_wifi_sdio_transport for the init/probe path.
 */
#include "atbm_os_sdio.h"
#include "atbm_os_debug.h"
#include "atbm_os_spinlock.h"
#include "atbm_os_thread.h"

#include "msc-sdio-io.h"
#include "msc-sdio-irq.h"
#include "os/mutex.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

/* --------------------------------------------------------------------------
 *  Static inline wrappers adapting msc_sdio_* to the sdio_* API expected
 *  by the ATBM vendor porting layer.
 * -------------------------------------------------------------------------- */

static inline uint16_t sdio_readw(struct sdio_func *func, unsigned int addr,
                                  int *err_ret)
{
    uint16_t    val;
    error_code_t ec = msc_sdio_readw(func, (uint32_t)addr, &val);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
    return val;
}

static inline void sdio_writew(struct sdio_func *func, uint16_t b,
                               unsigned int addr, int *err_ret)
{
    error_code_t ec = msc_sdio_writew(func, b, (uint32_t)addr);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
}

static inline uint32_t sdio_readl(struct sdio_func *func, unsigned int addr,
                                  int *err_ret)
{
    uint32_t    val;
    error_code_t ec = msc_sdio_readl(func, (uint32_t)addr, &val);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
    return val;
}

static inline void sdio_writel(struct sdio_func *func, uint32_t b,
                               unsigned int addr, int *err_ret)
{
    error_code_t ec = msc_sdio_writel(func, b, (uint32_t)addr);
    if (err_ret != NULL) {
        *err_ret = (int)ec;
    }
}

/* --------------------------------------------------------------------------
 *  Alignment helper
 * -------------------------------------------------------------------------- */

#define __ATBM_SDIO_ALIGNSIZE(blks, sz)  ((sz) + (blks) - ((sz) % (blks)))
#define ATBM_SDIO_ALIGNSIZE(blks, sz)    \
    (((sz) % (blks) == 0) ? (sz) : __ATBM_SDIO_ALIGNSIZE(blks, sz))

/* --------------------------------------------------------------------------
 *  Host-claim mutex (shared across all functions)
 * -------------------------------------------------------------------------- */

static DEFINE_MUTEX(g_cmd_mutex);

void atbm_sdio_claim_host(struct atbm_sdio_func *func)
{
    (void)func;
    os_mutex_lock(&g_cmd_mutex);
}

void atbm_sdio_release_host(struct atbm_sdio_func *func)
{
    (void)func;
    os_mutex_unlock(&g_cmd_mutex);
}

/* --------------------------------------------------------------------------
 *  Stub init / deinit — the real init is in im_wifi_atbm6162.c
 * -------------------------------------------------------------------------- */

/*
 * NOTE: atbm_sdio_register_init / atbm_sdio_register_deinit are defined
 * by the vendor source (hal/sdio/atbm_sdio.c).  Because ATBM_JZ_ADAPT is
 * defined, atbm_sdio_init() returns 0 directly and never calls
 * atbm_sdio_register_init(), so g_cmd_mutex is initialised with a static
 * initialiser (DEFINE_MUTEX) to match the reference port.
 */

int atbm_sdio_register_init(void)
{
    return 0;
}

void atbm_sdio_register_deinit(void)
{
}

void atbm_sdio_host_enable_irq(int enable)
{
    (void)enable;
    /*
     * SDIO IRQ mode: the MSC SDIO irq worker thread re-enables the host IRQ
     * after each handler invocation, so nothing to do here.  GPIO IRQ mode is
     * intentionally not supported in this port.
     */
}

/* --------------------------------------------------------------------------
 *  Function 4 — not used on ATBM6162
 * -------------------------------------------------------------------------- */

struct atbm_sdio_func *atbm_sdio_check_init_func4(struct atbm_sdio_func *func)
{
    (void)func;
    return ATBM_NULL;
}

/* --------------------------------------------------------------------------
 *  Private driver data
 * -------------------------------------------------------------------------- */

void atbm_sdio_set_drvdata(struct atbm_sdio_func *func, void *priv)
{
    func->priv = priv;
}

void *atbm_sdio_get_drvdata(struct atbm_sdio_func *func)
{
    return func->priv;
}

/* --------------------------------------------------------------------------
 *  Function enable / disable
 * -------------------------------------------------------------------------- */

atbm_int32 atbm_sdio_enable_func(struct atbm_sdio_func *func)
{
    return msc_sdio_enable_func(func);
}

void atbm_sdio_disable_func(struct atbm_sdio_func *func)
{
    msc_sdio_disable_func(func);
}

/* --------------------------------------------------------------------------
 *  IRQ — use the MSC SDIO IRQ path directly
 * -------------------------------------------------------------------------- */

/*
 * Only the SDIO in-band interrupt is supported here (the reference port's
 * CONFIG_WIRELESS_ATBM_IRQ=0x0 mode).  The old GPIO-IRQ mode
 * (CONFIG_WIRELESS_ATBM_IRQ=0x1) is intentionally not ported.
 */
int atbm_sdio_claim_irq(struct atbm_sdio_func *func,
                        void (*irq_handle)(struct atbm_sdio_func *func))
{
    return msc_sdio_claim_irq(func, irq_handle);
}

int atbm_sdio_release_irq(struct atbm_sdio_func *func)
{
    return msc_sdio_release_irq(func);
}

/* No-op: GPIO IRQ mode is not supported, SDIO IRQ needs no gating. */
void atbm_sdio_gpioirq_en(struct atbm_sdio_func *func, atbm_uint8 en)
{
    (void)func;
    (void)en;
}

/* --------------------------------------------------------------------------
 *  Data transfer
 * -------------------------------------------------------------------------- */

int __atbm_sdio_memcpy_fromio(struct atbm_sdio_func *func,
                              void *dst, unsigned int addr, int count)
{
    int ret;
    /* Bulk DMA path requires a 4-byte aligned buffer and length. */
    if ((((unsigned long)dst) & 3U) || ((unsigned int)count & 3U)) {
            iot_printf("Read Data & Len must be 4 align, dst=%p, count=%d\n",
                       dst, count);
    }
    /* Optimised paths for 16/32-bit aligned single-word reads. */
    switch (count) {
    case sizeof(atbm_uint16):
        *(atbm_uint16 *)dst = sdio_readw(func, addr, &ret);
        return ret;
    case sizeof(atbm_uint32):
        *(atbm_uint32 *)dst = sdio_readl(func, addr, &ret);
        return ret;
    default:
        break;
    }

    return msc_sdio_memcpy_fromio(func, dst, addr, (uint32_t)count);
}

int __atbm_sdio_memcpy_toio(struct atbm_sdio_func *func,
                            unsigned int addr, void *src, int count)
{
    int ret;
    /* Bulk DMA path requires a 4-byte aligned buffer and length. */
    if ((((unsigned long)src) & 3U) || ((unsigned int)count & 3U)) {
            iot_printf("Write Data & Len must be 4 align, src=%p, count=%d\n",
                       src, count);
    }
    /* Optimised paths for 16/32-bit aligned single-word writes. */
    switch (count) {
    case sizeof(atbm_uint16):
        sdio_writew(func, *(uint16_t *)src, addr, &ret);
        return ret;
    case sizeof(atbm_uint32):
        sdio_writel(func, *(uint32_t *)src, addr, &ret);
        return ret;
    default:
        break;
    }

    return msc_sdio_memcpy_toio(func, addr, src, (uint32_t)count);
}

unsigned char atbm_sdio_f0_readb(struct atbm_sdio_func *func,
                                 unsigned int addr, int *retval)
{
    uint8_t val;
    int    ret;

    ret = msc_sdio_f0_readb(func, addr, &val);
    if (retval != NULL) {
        *retval = ret;
    }
    return val;
}

void atbm_sdio_f0_writeb(struct atbm_sdio_func *func,
                         unsigned char regdata, unsigned int addr,
                         int *retval)
{
    int ret;

    ret = msc_sdio_f0_writeb(func, regdata, addr);
    if (retval != NULL) {
        *retval = ret;
    }
}

/* --------------------------------------------------------------------------
 *  Block size
 * -------------------------------------------------------------------------- */

int atbm_sdio_set_blocksize(struct atbm_sdio_func *func, int blksize)
{
    unsigned char blk[2];
    uint8_t in, out;
    int ret;

    if ((blksize <= 0) || (blksize > 512))
    {
        iot_printf("set bksize err :%d\r\n",blksize);
        return -1;
    }

    blk[0] = (blksize >> 0) & 0xff;
    blk[1] = (blksize >> 8) & 0xff;
    in = blk[0];

    ret = sdio_io_rw_direct(func->card, 1, 0, (int)0x110, in, &out);
    if (!ret)
    {
        in = blk[1];
        ret = sdio_io_rw_direct(func->card, 1, 0, (int)0x111, in, &out);
    }

    if (!ret)
    {
        func->cur_blksize = blksize;
        //debug
        func->max_blksize = blksize;
        return 0;
    }
    iot_printf("sdio_set_block_size(%d) err, ret = %d\r\n", blksize, ret);
    return -1;
}

atbm_uint32 atbm_sdio_alignsize(struct atbm_sdio_func *func, atbm_uint32 size)
{
    atbm_uint32 block_size = func->cur_blksize;

    if ((block_size == 0U) || (size == 0U)) {
        iot_printf("atbm_sdio_alignsize err\n");
        return size;
    }

    return ATBM_SDIO_ALIGNSIZE(block_size, size);
}
