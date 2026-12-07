/*
 * Copyright (c) 2023, Ingenic Semiconductor
 *
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <im_config.h>
#include <systick.h>
#include <common/im_utils.h>

#include "msc-host.h"
#include "msc-sdio.h"
#include "msc-sdio-io.h"

//#define MSC_DEBUG

#ifdef MSC_DEBUG
#define MSC_CORE_DBG(...)               printf("[SDIO-IO]"), printf(__VA_ARGS__)
#define MSC_CORE_WARN(...)              printf("[SDIO-IO]"), printf(__VA_ARGS__)
#define MSC_CORE_ERR(...)               printf("[SDIO-IO] Err:"), printf(__VA_ARGS__)
#else
#define MSC_CORE_DBG(...)
#define MSC_CORE_WARN(...)
#define MSC_CORE_ERR(...)               printf("[SDIO-IO] Err:"), printf(__VA_ARGS__)
#endif


#define __le16_to_cpup(x)               (*(uint16_t *)(x))
#define __cpu_to_le16(x)                ((uint16_t)(x))
#define __le32_to_cpup(x)               (*(uint32_t *)(x))
#define __cpu_to_le32(x)                ((uint32_t)(x))

#define le16_to_cpup                    __le16_to_cpup
#define cpu_to_le16                     __cpu_to_le16
#define le32_to_cpup                    __le32_to_cpup
#define cpu_to_le32                     __cpu_to_le32

/**
 * msc_sdio_claim_host - exclusively claim a bus for a certain SDIO function
 * @func: SDIO function that will be accessed
 *
 * Claim a bus for a set of operations. The SDIO function given
 * is used to figure out which bus is relevant.
 */
void msc_sdio_claim_host(struct msc_host *host)
{
    thread_ptr_t current = os_thread_get_current();

    /* Keep native recursive take/give depth aligned with SDIO claims. */
    os_mutex_lock(&host->mutex);

    if (host->claimed && host->claim_thread == current) {
        ++host->claim_depth;
        return;
    }

    host->claimed = 1;
    host->claim_thread = current;
    host->claim_depth = 1U;
}

/**
 * msc_sdio_release_host - release a bus for a certain SDIO function
 * @func: SDIO function that was accessed
 *
 * Release a bus, allowing others to claim the bus for their
 * operations.
 */
void msc_sdio_release_host(struct msc_host *host)
{
    if (host->claim_thread != os_thread_get_current() ||
        host->claim_depth == 0U)
        return;

    if (--host->claim_depth == 0U) {
        host->claimed = 0;
        host->claim_thread = NULL;
    }

    os_mutex_unlock(&host->mutex);
}


/**
 * msc_sdio_enable_func  enables a SDIO function for usage
 * @func: SDIO function to enable
 *
 * Powers up and activates a SDIO function so that register
 * access is possible.
 */
error_code_t msc_sdio_enable_func(struct sdio_func *func)
{
    error_code_t status;
    unsigned char reg;
    uint32_t start_ms;

    if (func == NULL || func->card == NULL)
        return IM_ERR_INVALID_PARAM;

    MSC_CORE_DBG("SDIO: Enabling device...\n");

    status = sdio_io_rw_direct(func->card, false, 0, SDIO_CCCR_IOEx, 0,
                               &reg);
    if (status != IM_OK)
        goto err;

    reg |= 1 << func->num;

    status = sdio_io_rw_direct(func->card, true, 0, SDIO_CCCR_IOEx, reg,
                               NULL);
    if (status != IM_OK)
        goto err;

    start_ms = systick_get_time_ms();

    while (1) {
        status = sdio_io_rw_direct(func->card, false, 0, SDIO_CCCR_IORx, 0,
                                   &reg);
        if (status != IM_OK)
            goto err;
        if (reg & (1 << func->num))
            break;
        status = IM_ERR_TIMEOUT;
        if ((uint32_t)(systick_get_time_ms() - start_ms) >=
            func->enable_timeout)
            goto err;
    }

    MSC_CORE_DBG("SDIO: Enabled device\n");

    return IM_OK;

err:
    printf("SDIO: Failed to enable device\n");
    return status;
}


/**
 * msc_sdio_disable_func  disable a SDIO function
 * @func: SDIO function to disable
 *
 * Powers down and deactivates a SDIO function. Register access
 * to this function will fail until the function is reenabled.
 */
error_code_t msc_sdio_disable_func(struct sdio_func *func)
{
    error_code_t status;
    unsigned char reg;

    if (func == NULL || func->card == NULL)
        return IM_ERR_INVALID_PARAM;

    MSC_CORE_DBG("SDIO: Disabling device...\n");

    status = sdio_io_rw_direct(func->card, false, 0, SDIO_CCCR_IOEx, 0,
                               &reg);
    if (status != IM_OK)
        goto err;

    reg &= ~(1 << func->num);

    status = sdio_io_rw_direct(func->card, true, 0, SDIO_CCCR_IOEx, reg,
                               NULL);
    if (status != IM_OK)
        goto err;

    MSC_CORE_DBG("SDIO: Disabled device\n");

    return IM_OK;

err:
    printf("SDIO: Failed to disable device\n");
    return status;
}

/**
 * msc_sdio_set_block_size - set the block size of an SDIO function
 * @func: SDIO function to change
 * @blksz: new block size or 0 to use the default.
 *
 * The default block size is the largest supported by both the function
 * and the host, with a maximum of 512 to ensure that arbitrarily sized
 * data transfer use the optimal (least) number of commands.
 *
 * A driver may call this to override the default block size set by the
 * core. This can be used to set a block size greater than the maximum
 * that reported by the card; it is the driver's responsibility to ensure
 * it uses a value that the card supports.
 *
 * Returns IM_OK on success or a specific IM_ERR_* status from the host/card.
 *
 */
error_code_t msc_sdio_set_block_size(struct sdio_func *func, uint32_t blksz)
{
    error_code_t status;

    if (func == NULL || func->card == NULL || func->card->host == NULL)
        return IM_ERR_INVALID_PARAM;
    if (blksz > func->card->host->max_blk_size)
        return IM_ERR_INVALID_PARAM;

    if (blksz == 0) {
        blksz = min(func->max_blksize, func->card->host->max_blk_size);
        blksz = min(blksz, (uint32_t)512U);
    }

    status = sdio_io_rw_direct(func->card, true, 0,
        SDIO_FBR_BASE(func->num) + SDIO_FBR_BLKSIZE,
        blksz & 0xff, NULL);
    if (status != IM_OK)
        return status;

    status = sdio_io_rw_direct(func->card, true, 0,
        SDIO_FBR_BASE(func->num) + SDIO_FBR_BLKSIZE + 1,
        (blksz >> 8) & 0xff, NULL);
    if (status != IM_OK)
        return status;

    func->cur_blksize = blksz;

    return IM_OK;
}

/*
 * Calculate the maximum byte mode transfer size
 */
static inline unsigned int sdio_max_byte_size(struct sdio_func *func)
{
    unsigned int mval = func->card->host->max_blk_size;

    if (msc_blksz_for_byte_mode(func->card))
        mval = min(mval, (unsigned int)func->cur_blksize);
    else
        mval = min(mval, (unsigned int)func->max_blksize);

    if (msc_card_broken_byte_mode_512(func->card))
        return min(mval, 511U);

    return min(mval, 512U); /* maximum size for byte mode */
}


/*
 * Split an arbitrarily sized data transfer into several
 * IO_RW_EXTENDED commands.
 */
static error_code_t sdio_io_rw_ext_helper(struct sdio_func *func, bool write,
    uint32_t addr, bool incr_addr, uint8_t *buf, uint32_t size)
{
    unsigned int remainder = size;
    unsigned int max_blocks;
    unsigned int blocks;
    error_code_t status;

    if (func == NULL || func->card == NULL || buf == NULL || size == 0U ||
        func->cur_blksize == 0U) {
        static uint32_t last_report_ms;
        uint32_t now_ms = systick_get_time_ms();

        /* 寄存器访问密集时会频繁命中，每秒最多打印一条 */
        if ((uint32_t)(now_ms - last_report_ms) >= 1000U) {
            last_report_ms = now_ms;
            MSC_CORE_ERR("CMD53 invalid param: func=%p num=%u buf=%p "
                         "size=%lu cur_blksize=%lu\n",
                         (void *)func,
                         (unsigned int)(func != NULL ? func->num : 0U),
                         (void *)buf, (unsigned long)size,
                         (unsigned long)(func != NULL ?
                                         func->cur_blksize : 0U));
        }
        return IM_ERR_INVALID_PARAM;
    }

    /* Do the bulk of the transfer using block mode (if supported). */
    if (func->card->cccr.multi_block && (size > sdio_max_byte_size(func))) {
        /* Blocks per command is limited by host count, host transfer
         * size and the maximum for IO_RW_EXTENDED of 511 blocks. */
        max_blocks = min((unsigned int)func->card->host->max_blk_count, 511U);

        while (remainder >= func->cur_blksize) {

            blocks = remainder / (func->cur_blksize);
            if (blocks > max_blocks)
                blocks = max_blocks;
            size = blocks * (func->cur_blksize);

            status = sdio_io_rw_extended(func->card, write,
                func->num, addr, incr_addr, buf,
                blocks, func->cur_blksize);
            if (status != IM_OK)
                return status;

            remainder -= size;
            buf += size;
            if (incr_addr)
                addr += size;
        }
    }

    /* Write the remainder using byte mode. */
    while (remainder > 0) {
        size = min(remainder, sdio_max_byte_size(func));

        /* Indicate byte mode by setting "blocks" = 0 */
        status = sdio_io_rw_extended(func->card, write, func->num, addr,
                                     incr_addr, buf, 0, size);
        if (status != IM_OK)
            return status;

        remainder -= size;
        buf += size;
        if (incr_addr)
            addr += size;
    }

    return IM_OK;
}

/**
 * msc_sdio_readb - read a single byte from a SDIO function
 * @func: SDIO function to access
 * @addr: address to read
 * @value_out: destination for the value read from the card
 *
 * Reads a single byte from the address space of a given SDIO
 * function. If there is a problem reading the address, 0xff
 * The error status is returned and no value is produced on failure.
 */
error_code_t msc_sdio_readb(struct sdio_func *func, uint32_t addr,
                            uint8_t *value_out)
{
    if (func == NULL || func->card == NULL || value_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *value_out = 0U;
    return sdio_io_rw_direct(func->card, false, func->num, addr, 0,
                             value_out);
}

/**
 * msc_sdio_writeb - write a single byte to a SDIO function
 * @func: SDIO function to access
 * @b: byte to write
 * @addr: address to write to
 * @value_out: destination for the value read from the card
 *
 * Writes a single byte to the address space of a given SDIO
 * function. The transfer status is returned directly.
 */
error_code_t msc_sdio_writeb(struct sdio_func *func, uint8_t value,
                             uint32_t addr)
{
    if (func == NULL || func->card == NULL)
        return IM_ERR_INVALID_PARAM;
    return sdio_io_rw_direct(func->card, true, func->num, addr, value, NULL);
}

/**
 * msc_sdio_writeb_readb - write and read a byte from SDIO function
 * @func: SDIO function to access
 * @write_byte: byte to write
 * @addr: address to write to
 * @value_out: destination for the value read from the card
 *
 * Performs a RAW (Read after Write) operation as defined by SDIO spec -
 * single byte is written to address space of a given SDIO function and
 * response is read back from the same address, both using single request.
 * If there is a problem with the operation, 0xff is returned and
 * The error status is returned directly.
 */
error_code_t msc_sdio_writeb_readb(struct sdio_func *func,
                                   uint8_t write_byte, uint32_t addr,
                                   uint8_t *value_out)
{
    if (func == NULL || func->card == NULL || value_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *value_out = 0U;
    return sdio_io_rw_direct(func->card, true, func->num, addr, write_byte,
                             value_out);
}

/**
 * msc_sdio_memcpy_fromio - read a chunk of memory from a SDIO function
 * @func: SDIO function to access
 * @dst: buffer to store the data
 * @addr: address to begin reading from
 * @count: number of bytes to read
 *
 * Reads from the address space of a given SDIO function. Return
 * value indicates if the transfer succeeded or not.
 */
error_code_t msc_sdio_memcpy_fromio(struct sdio_func *func, void *dst,
                                    uint32_t addr, uint32_t count)
{
    return sdio_io_rw_ext_helper(func, false, addr, true, dst, count);
}

/**
 * msc_sdio_memcpy_toio - write a chunk of memory to a SDIO function
 * @func: SDIO function to access
 * @addr: address to start writing to
 * @src: buffer that contains the data to write
 * @count: number of bytes to write
 *
 * Writes to the address space of a given SDIO function. Return
 * value indicates if the transfer succeeded or not.
 */
error_code_t msc_sdio_memcpy_toio(struct sdio_func *func, uint32_t addr,
                                  const void *src, uint32_t count)
{
    return sdio_io_rw_ext_helper(func, true, addr, true, (uint8_t *)src,
                                 count);
}

/**
 * msc_sdio_readsb - read from a FIFO on a SDIO function
 * @func: SDIO function to access
 * @dst: buffer to store the data
 * @addr: address of (single byte) FIFO
 * @count: number of bytes to read
 *
 * Reads from the specified FIFO of a given SDIO function. Return
 * value indicates if the transfer succeeded or not.
 */
error_code_t msc_sdio_readsb(struct sdio_func *func, void *dst, uint32_t addr,
                             uint32_t count)
{
    return sdio_io_rw_ext_helper(func, false, addr, false, dst, count);
}

/**
 * msc_sdio_writesb - write to a FIFO of a SDIO function
 * @func: SDIO function to access
 * @addr: address of (single byte) FIFO
 * @src: buffer that contains the data to write
 * @count: number of bytes to write
 *
 * Writes to the specified FIFO of a given SDIO function. Return
 * value indicates if the transfer succeeded or not.
 */
error_code_t msc_sdio_writesb(struct sdio_func *func, uint32_t addr,
                              const void *src, uint32_t count)
{
    return sdio_io_rw_ext_helper(func, true, addr, false, (uint8_t *)src,
                                 count);
}

/**
 * msc_sdio_readw - read a 16 bit integer from a SDIO function
 * @func: SDIO function to access
 * @addr: address to read
 * @value_out: destination for the value read from the card
 *
 * Reads a 16 bit integer from the address space of a given SDIO
 * function. If there is a problem reading the address, 0xffff
 * The error status is returned and no value is produced on failure.
 */
error_code_t msc_sdio_readw(struct sdio_func *func, uint32_t addr,
                            uint16_t *value_out)
{
    if (func == NULL || func->tmpbuf == NULL || value_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *value_out = 0U;
    error_code_t status =
        msc_sdio_memcpy_fromio(func, func->tmpbuf, addr, 2U);
    if (status != IM_OK)
        return status;
    *value_out = le16_to_cpup((uint16_t *)func->tmpbuf);
    return IM_OK;
}

/**
 * msc_sdio_writew - write a 16 bit integer to a SDIO function
 * @func: SDIO function to access
 * @b: integer to write
 * @addr: address to write to
 * @value_out: destination for the value read from the card
 *
 * Writes a 16 bit integer to the address space of a given SDIO
 * function. The transfer status is returned directly.
 */
error_code_t msc_sdio_writew(struct sdio_func *func, uint16_t value,
                             uint32_t addr)
{
    if (func == NULL || func->tmpbuf == NULL)
        return IM_ERR_INVALID_PARAM;
    *(uint16_t *)func->tmpbuf = cpu_to_le16(value);
    return msc_sdio_memcpy_toio(func, addr, func->tmpbuf, 2U);
}

/**
 * msc_sdio_readl - read a 32 bit integer from a SDIO function
 * @func: SDIO function to access
 * @addr: address to read
 * @value_out: destination for the value read from the card
 *
 * Reads a 32 bit integer from the address space of a given SDIO
 * function. If there is a problem reading the address,
 * The error status is returned and no value is produced on failure.
 */
error_code_t msc_sdio_readl(struct sdio_func *func, uint32_t addr,
                            uint32_t *value_out)
{
    if (func == NULL || func->tmpbuf == NULL || value_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *value_out = 0U;
    error_code_t status =
        msc_sdio_memcpy_fromio(func, func->tmpbuf, addr, 4U);
    if (status != IM_OK)
        return status;
    *value_out = le32_to_cpup((uint32_t *)func->tmpbuf);
    return IM_OK;
}

/**
 * msc_sdio_writel - write a 32 bit integer to a SDIO function
 * @func: SDIO function to access
 * @b: integer to write
 * @addr: address to write to
 * @value_out: destination for the value read from the card
 *
 * Writes a 32 bit integer to the address space of a given SDIO
 * function. The transfer status is returned directly.
 */
error_code_t msc_sdio_writel(struct sdio_func *func, uint32_t value,
                             uint32_t addr)
{
    if (func == NULL || func->tmpbuf == NULL)
        return IM_ERR_INVALID_PARAM;
    *(uint32_t *)func->tmpbuf = cpu_to_le32(value);
    return msc_sdio_memcpy_toio(func, addr, func->tmpbuf, 4U);
}

/**
 * msc_sdio_f0_readb - read a single byte from SDIO function 0
 * @func: an SDIO function of the card
 * @addr: address to read
 * @value_out: destination for the value read from the card
 *
 * Reads a single byte from the address space of SDIO function 0.
 * If there is a problem reading the address, 0xff is returned
 * The error status is returned and no value is produced on failure.
 */
error_code_t msc_sdio_f0_readb(struct sdio_func *func, uint32_t addr,
                               uint8_t *value_out)
{
    if (func == NULL || func->card == NULL || value_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *value_out = 0U;
    return sdio_io_rw_direct(func->card, false, 0, addr, 0, value_out);
}

/**
 * msc_sdio_f0_writeb - write a single byte to SDIO function 0
 * @func: an SDIO function of the card
 * @b: byte to write
 * @addr: address to write to
 * @value_out: destination for the value read from the card
 *
 * Writes a single byte to the address space of SDIO function 0.
 * The transfer status is returned directly.
 *
 * Only writes to the vendor specific CCCR registers (0xF0 -
 * 0xFF) are permitted; writes outside this range return
 * IM_ERR_INVALID_PARAM.
 */
error_code_t msc_sdio_f0_writeb(struct sdio_func *func, uint8_t value,
                                uint32_t addr)
{
    if (func == NULL || func->card == NULL)
        return IM_ERR_INVALID_PARAM;

    if ((addr < 0xF0 || addr > 0xFF) && (!msc_card_lenient_fn0(func->card))) {
        return IM_ERR_INVALID_PARAM;
    }

    return sdio_io_rw_direct(func->card, true, 0, addr, value, NULL);
}
