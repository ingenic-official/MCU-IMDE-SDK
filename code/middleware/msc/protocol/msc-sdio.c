/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <systick.h>
#include <im_config.h>
#include <common/im_cache.h>
#include <common/im_utils.h>

#include "msc-core.h"
#include "msc-sd.h"
#include "msc-host.h"
#include "msc-sdio.h"
#include "msc-sdio-cis.h"
#include "msc-sdio-io.h"

#ifdef MSC_DEBUG
#define MSC_DBG(...)                    printf("[SDIO] Debug:"), printf(__VA_ARGS__)
#define MSC_WARN(...)                   printf("[SDIO] Warn:"), printf(__VA_ARGS__)
#define MSC_ERR(...)                    printf("[SDIO] Error:"), printf(__VA_ARGS__)
#else
#define MSC_DBG(...)
#define MSC_WARN(...)
#define MSC_ERR(...)                    printf("[SDIO] Error:"), printf(__VA_ARGS__)
#endif

error_code_t msc_select_card(struct msc_card *card);
error_code_t msc_app_set_bus_width(struct msc_card *card, int width);
error_code_t msc_sd_switch_hs(struct msc_card *card, bool *switched_out);
uint32_t msc_sd_get_max_clock(struct msc_card *card);

/*
 * SDIO operations
 */
static error_code_t msc_send_io_op_cond(struct msc_host *msc, uint32_t ocr,
                                        uint32_t *rocr)
{
    struct msc_cmd cmd = {0};
    error_code_t status = IM_OK;
    int i = 0;

    cmd.opcode = SD_IO_SEND_OP_COND;
    cmd.arg = ocr;
    cmd.resp_type = MSC_RSP_R4 | MSC_CMD_BCR;
    cmd.retries = 3;

    for (i = 0; i < 100; i++) {
        status = msc_send_cmd_data(msc, &cmd, NULL);
        if (status != IM_OK)
            break;

        if (ocr == 0)
            break;

        /* wait until reset completes */
        if (cmd.resp[0] & MSC_CARD_BUSY)
            break;

        status = IM_ERR_TIMEOUT;
        systick_delay_ms(10U);
    }

    if (rocr)
        *rocr = cmd.resp[0];

    return status;
}

static error_code_t msc_sdio_get_card_address(struct msc_host *msc,
                                              uint32_t *rca)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    cmd.opcode = MSC_SET_RELATIVE_ADDR;
    cmd.arg = 0;
    cmd.resp_type = MSC_RSP_R6 | MSC_CMD_BCR;
    cmd.retries = 3;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    *rca = cmd.resp[0] >> 16;

    return IM_OK;
}

static error_code_t msc_io_rw_direct_host(struct msc_host *msc, bool write,
                                          uint32_t fn, uint32_t addr,
                                          uint8_t in, uint8_t *out)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    /* sanity check */
    if (msc == NULL || fn > SDIO_MAX_FUNCS || (addr & ~0x1FFFFU) != 0U)
        return IM_ERR_INVALID_PARAM;

    cmd.opcode = SD_IO_RW_DIRECT;
    cmd.arg = write ? 0x80000000 : 0x00000000;
    cmd.arg |= fn << 28;
    cmd.arg |= (write && out) ? 0x08000000 : 0x00000000;
    cmd.arg |= (addr << 9);
    cmd.arg |= in;
    cmd.resp_type = MSC_RSP_R5 | MSC_CMD_AC;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK) {
        MSC_ERR("%s: CMD52 fn%lu addr=0x%lx wr=%d ret=%d cmd_err=%d "
                "resp0=0x%08lx\n",
                msc->name, (unsigned long)fn, (unsigned long)addr, write,
                status, (int)cmd.error, (unsigned long)cmd.resp[0]);
        return status;
    }

    if (R5_STATUS(cmd.resp[0]) != 0U) {
        MSC_ERR("%s: CMD52 fn%lu addr=0x%lx wr=%d R5 resp0=0x%08lx\n",
                msc->name, (unsigned long)fn, (unsigned long)addr, write,
                (unsigned long)cmd.resp[0]);
    }

    if (cmd.resp[0] & R5_ERROR) {
        return IM_ERR_IO;
    } else if (cmd.resp[0] & R5_FUNCTION_NUMBER) {
        return IM_ERR_INVALID_PARAM;
    } else if (cmd.resp[0] & R5_OUT_OF_RANGE) {
        return IM_ERR_INVALID_PARAM;
    }

    if (out)
        *out = cmd.resp[0] & 0xFF;

    return IM_OK;
}

error_code_t sdio_io_rw_direct(struct msc_card *card, bool write, uint32_t fn,
                               uint32_t addr, uint8_t in, uint8_t *out)
{
    if (card == NULL)
        return IM_ERR_INVALID_PARAM;
    return msc_io_rw_direct_host(card->host, write, fn, addr, in, out);
}

static error_code_t sdio_io_rw_extended_data(struct msc_card *card, int write,
                                             uint32_t fn, uint32_t addr, int incr_addr,
                                             uint8_t *buf,
                                             const struct msc_sg_entry *sgs,
                                             uint32_t sg_count, uint32_t blocks,
                                             uint32_t blksz)
{
    struct msc_host *msc;
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};
    uint64_t total_bytes;
    uint64_t last_addr;
    int ret;

    if (card == NULL || card->host == NULL || fn > SDIO_MAX_FUNCS ||
        blksz == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((sgs == NULL && buf == NULL) ||
        (sgs != NULL && (buf != NULL || sg_count == 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    if (blocks > 511U || (blocks == 0U && blksz > 512U)) {
        return IM_ERR_INVALID_PARAM;
    }

    total_bytes = (uint64_t)(blocks == 0U ? 1U : blocks) * blksz;
    if (total_bytes > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    /* sanity check */
    if (addr & ~0x1FFFFU)
        return IM_ERR_INVALID_PARAM;

    last_addr = (uint64_t)addr + total_bytes - 1U;
    if (incr_addr && last_addr > 0x1FFFFU) {
        return IM_ERR_INVALID_PARAM;
    }

    msc = card->host;
    if ((msc->max_req_size != 0U && total_bytes > msc->max_req_size) ||
        (msc->max_blk_size != 0U && blksz > msc->max_blk_size) ||
        (blocks != 0U && msc->max_blk_count != 0U &&
         blocks > msc->max_blk_count)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* cmd */
    cmd.opcode      = SD_IO_RW_EXTENDED;
    cmd.arg         = write ? 0x80000000 : 0x00000000;
    cmd.arg         |= fn << 28;
    cmd.arg         |= incr_addr ? 0x04000000 : 0x00000000;
    cmd.arg         |= addr << 9;
    if (blocks == 0)
        cmd.arg     |= (blksz == 512) ? 0 : blksz;  /* byte mode */
    else
        cmd.arg     |= 0x08000000 | blocks;         /* block mode */

    cmd.resp_type   = MSC_RSP_R5 | MSC_CMD_ADTC;

    /* data */
    /* Code in host drivers/fwk assumes that "blocks" always is >=1 */
    data.blksz      = blksz;
    data.blocks     = blocks ? blocks : 1;

    if (sgs != NULL) {
        data.sgs = sgs;
        data.sg_count = sg_count;
    } else if (write) {
        data.src    = (const char *)buf;
    } else {
        data.dest   = (char *)buf;
    }

    if (write) {
        data.flags = MSC_DATA_WRITE;
    } else {
        data.flags = MSC_DATA_READ;
    }

    ret = msc_send_cmd_data(msc, &cmd, &data);
    if (ret) {
        MSC_ERR("%s: CMD53 fn%lu addr=0x%lx wr=%d blksz=%lu blocks=%lu "
                "ret=%d cmd_err=%d data_err=%d resp0=0x%08lx\n",
                msc->name, (unsigned long)fn, (unsigned long)addr, write,
                (unsigned long)blksz, (unsigned long)blocks, ret,
                (int)cmd.error, (int)data.error, (unsigned long)cmd.resp[0]);
        return ret;
    }

    if (cmd.error)
        return cmd.error;

    if (data.error)
        return data.error;

    if (R5_STATUS(cmd.resp[0]) != 0U) {
        MSC_ERR("%s: CMD53 fn%lu addr=0x%lx wr=%d blksz=%lu blocks=%lu "
                "R5 resp0=0x%08lx\n",
                msc->name, (unsigned long)fn, (unsigned long)addr, write,
                (unsigned long)blksz, (unsigned long)blocks,
                (unsigned long)cmd.resp[0]);
    }

    if (cmd.resp[0] & R5_ERROR) {
        return IM_ERR_IO;
    }
    if (cmd.resp[0] & R5_FUNCTION_NUMBER) {
        return IM_ERR_INVALID_PARAM;
    }
    if (cmd.resp[0] & R5_OUT_OF_RANGE) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t sdio_io_rw_extended(struct msc_card *card, bool write,
                                 uint32_t fn, uint32_t addr, bool incr_addr,
                                 uint8_t *buf, uint32_t blocks,
                                 uint32_t blksz)
{
    return sdio_io_rw_extended_data(card, write, fn, addr, incr_addr, buf,
                                    NULL, 0U, blocks, blksz);
}

error_code_t sdio_io_rw_extended_sg(struct msc_card *card, bool write, uint32_t fn,
                                    uint32_t addr, bool incr_addr,
                                    const struct msc_sg_entry *sgs, uint32_t sg_count,
                                    uint32_t blocks, uint32_t blksz)
{
    return sdio_io_rw_extended_data(card, write, fn, addr, incr_addr, NULL,
                                    sgs, sg_count, blocks, blksz);
}


static error_code_t sdio_read_cccr(struct msc_card *card)
{
    error_code_t status = IM_OK;
    uint32_t cccr_version;
    uint8_t data;
    uint8_t speed;

    memset(&card->cccr, 0x00, sizeof(struct sdio_cccr));

    status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_CCCR, 0, &data);
    if (status != IM_OK)
        goto out;

    cccr_version = data & 0x0F;

    if (cccr_version > SDIO_CCCR_REV_3_00) {
        MSC_ERR("%s: unrecognised CCCR structure version:%lu\n",
                card->host->name, (unsigned long)cccr_version);
        return IM_ERR_INVALID_PARAM;
    }

    card->cccr.sd_version = (data & 0xF0) >> 4;

    status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_CAPS, 0, &data);
    if (status != IM_OK)
        goto out;

    if (data & SDIO_CCCR_CAP_SMB)
        card->cccr.multi_block = 1;
    if (data & SDIO_CCCR_CAP_LSC)
        card->cccr.low_speed = 1;
    if (data & SDIO_CCCR_CAP_4BLS)
        card->cccr.wide_bus = 1;

    if (cccr_version >= SDIO_CCCR_REV_1_10) {
        status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_POWER, 0, &data);
        if (status != IM_OK)
            goto out;

        if (data & SDIO_POWER_SMPC)
            card->cccr.high_power = 1;
    }

    if (cccr_version >= SDIO_CCCR_REV_1_20) {
        status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_SPEED, 0, &speed);
        if (status != IM_OK)
            goto out;

        card->scr.sda_spec3 = 0;
        card->sw_caps.sd3_bus_mode = 0;
        card->sw_caps.sd3_drv_type = 0;

        /* if no uhs mode ensure we check for high speed */
        if (!card->sw_caps.sd3_bus_mode) {
            if (speed & SDIO_SPEED_SHS) {
                card->cccr.high_speed = 1;
                card->sw_caps.hs_max_dtr = 50 * 1000000;
            } else {
                card->cccr.high_speed = 0;
                card->sw_caps.hs_max_dtr = 25 * 1000000;
            }
        }
    }

out:
    return status;
}

static error_code_t sdio_enable_wide(struct msc_card *card,
                                     bool *enabled_out)
{
    error_code_t status;
    uint8_t ctrl;

    if (enabled_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *enabled_out = false;

    if (!(card->host->capacity & MSC_CAP_4_BIT_DATA))
        return IM_OK;

    if (card->cccr.low_speed && !card->cccr.wide_bus)
        return IM_OK;

    status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_IF, 0, &ctrl);
    if (status != IM_OK)
        return status;

    if ( (ctrl & SDIO_BUS_WIDTH_MASK) == SDIO_BUS_WIDTH_RESERVED)
        printf("%s: SDIO_CCCR_IF is invalid: 0x%02x\n", card->host->name, ctrl);

    /* set as 4-bit bus width */
    ctrl &= ~SDIO_BUS_WIDTH_MASK;
    ctrl |= SDIO_BUS_WIDTH_4BIT;

    status = sdio_io_rw_direct(card, true, 0, SDIO_CCCR_IF, ctrl, NULL);
    if (status != IM_OK)
        return status;
    *enabled_out = true;
    return IM_OK;
}

/*
 * If desired, disconnect the pull-up resistor on CD/DAT[3] (pin 1)
 * of the card. This may be required on certain setups of boards,
 * controllers and embedded sdio device which do not need the card's
 * pull-up. As a result, card detection is disabled and power is saved.
 */
static error_code_t sdio_disable_cd(struct msc_card *card)
{
    error_code_t status;
    uint8_t ctrl;

    if (!msc_card_disable_cd(card))
        return IM_OK;

    status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_IF, 0, &ctrl);
    if (status != IM_OK)
        return status;

    ctrl |= SDIO_BUS_CD_DISABLE;

    return sdio_io_rw_direct(card, true, 0, SDIO_CCCR_IF, ctrl, NULL);
}

error_code_t sdio_reset(struct msc_host *msc)
{
    error_code_t status;
    uint8_t abort;

    /*
     * SDIO Simplified Specification V2.0, 4.4 Reset for SDIO
     */
    status = msc_io_rw_direct_host(msc, false, 0, SDIO_CCCR_ABORT, 0,
                                   &abort);
    if (status != IM_OK)
        abort = 0x08;
    else
        abort |= 0x08;

    return msc_io_rw_direct_host(msc, true, 0, SDIO_CCCR_ABORT, abort, NULL);
}

error_code_t msc_send_if_cond(struct msc_host *msc, uint32_t ocr)
{
    static const uint8_t test_pattern = 0xAA;
    struct msc_cmd cmd = {0};
    uint8_t result_pattern;
    error_code_t status;

    /*
     * To support SD 2.0 cards, we must always invoke SD_SEND_IF_COND
     * before SD_APP_OP_COND. This command will harmlessly fail for
     * SD 1.0 cards.
     */
    cmd.opcode = SD_SEND_IF_COND;
    cmd.arg = ((ocr & 0xFF8000) != 0) << 8 | test_pattern;
    cmd.resp_type = MSC_RSP_R7 | MSC_CMD_BCR;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    result_pattern = cmd.resp[0] & 0xFF;

    if (result_pattern != test_pattern)
        return IM_ERR_IO;

    return IM_OK;
}

static error_code_t sdio_enable_4bit_bus(struct msc_card *card)
{
    bool enabled;
    error_code_t status = sdio_enable_wide(card, &enabled);

    if (status != IM_OK || !enabled)
        return status;
    return msc_set_bus_width(card->host, MSC_BUS_WIDTH_4);
}


/*
 * Test if the card supports high-speed mode and, if so, switch to it.
 */
static error_code_t msc_sdio_switch_hs(struct msc_card *card, bool enable,
                                       bool *switched_out)
{
    error_code_t status;
    uint8_t speed;

    if (switched_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *switched_out = false;

    if (!(card->host->capacity & MSC_CAP_SD_HIGHSPEED))
        return IM_OK;

    if (!card->cccr.high_speed)
        return IM_OK;

    status = sdio_io_rw_direct(card, false, 0, SDIO_CCCR_SPEED, 0, &speed);
    if (status != IM_OK)
        return status;

    if (enable)
        speed |= SDIO_SPEED_EHS;
    else
        speed &= ~SDIO_SPEED_EHS;

    status = sdio_io_rw_direct(card, true, 0, SDIO_CCCR_SPEED, speed, NULL);
    if (status != IM_OK)
        return status;
    *switched_out = true;
    return IM_OK;
}


/*
 * Enable SDIO/combo card's high-speed mode. Return 0/1 if [not]supported.
 */
static error_code_t sdio_enable_hs(struct msc_card *card, bool *enabled_out)
{
    return msc_sdio_switch_hs(card, true, enabled_out);
}

static unsigned msc_sdio_get_max_clock(struct msc_card *card)
{
    unsigned int max_dtr;

    if (msc_card_hs(card->host)) {
        /*
         * The SDIO specification doesn't mention how
         * the CIS transfer speed register relates to
         * high-speed, but it seems that 50 MHz is
         * mandatory.
         */
        max_dtr = 50 *1000000;
    } else {
        max_dtr = card->cis.max_dtr;
    }

    return max_dtr;
}


static error_code_t sdio_read_fbr(struct sdio_func *func)
{
    error_code_t status;
    unsigned char data;

    /*
     * 强制 必须支持standard SDIO card attached
     * 对于non-standard SDIO card attached不做判断，不做处理
     */
    status = sdio_io_rw_direct(func->card, false, 0,
        SDIO_FBR_BASE(func->num) + SDIO_FBR_STD_IF, 0, &data);
    if (status != IM_OK)
        goto out;

    data &= 0x0F;

    if (data == 0x0F) {
        status = sdio_io_rw_direct(func->card, false, 0,
            SDIO_FBR_BASE(func->num) + SDIO_FBR_STD_IF_EXT, 0, &data);
        if (status != IM_OK)
            goto out;
    }

    func->class = data;

out:
    return status;
}

static error_code_t sdio_remove_func(struct sdio_func *func)
{
    error_code_t status = IM_OK;

    if (func->irq_handler != NULL)
        status = msc_sdio_release_irq(func);
    sdio_free_func_cis(func);

    func->card = NULL;

    if (func->tmpbuf)
        free(func->tmpbuf);

    free(func);

    return status;
}

static error_code_t sdio_init_func(struct msc_card *card, uint32_t fn)
{
    error_code_t status = IM_ERR_NO_MEMORY;
    struct sdio_func *func;

    assert(fn <= SDIO_MAX_FUNCS);

    func = malloc(sizeof(struct sdio_func));
    if (!func) {
        printf("sdio alloc function failed\n");
        return IM_ERR_NO_MEMORY;
    }

    memset(func, 0x00, sizeof(struct sdio_func));

    /*
     * allocate buffer separately to make sure it's properly aligned for
     * DMA usage (incl. 64 bit DMA)
     */
    func->tmpbuf = sys_cache_aligned_malloc(4U);
    if (!func->tmpbuf)
        goto fail;

    func->card = card;
    func->num = fn;

    /*
     * 必须支持 standard SDIO card attached
     * non-standard SDIO card 不做判断处理
     */
    status = sdio_read_fbr(func);
    if (status != IM_OK)
        goto fail;

    status = sdio_read_func_cis(func);
    if (status != IM_OK)
        goto fail;

    status = msc_sdio_set_block_size(func, 0U);
    if (status != IM_OK)
        goto fail;

    card->sdio_func[fn - 1] = func;

    return IM_OK;

fail:
    sdio_remove_func(func);
    card->sdio_func[fn - 1] = NULL;
    return status;
}

/*
 * Handle the detection and initialisation of a card.
 */
static error_code_t sdio_card_init(struct msc_host *msc, uint32_t ocr)
{
    error_code_t status;
    bool high_speed_enabled;
    uint32_t rocr;
    struct msc_card *card = NULL;

    /*
     * Inform the card of the voltage
     */
    status = msc_send_io_op_cond(msc, ocr, &rocr);
    if (status != IM_OK)
        return status;

    /*
     * Allocate card structure.
     */
    card = malloc(sizeof(struct msc_card));
    if (card == NULL) {
        MSC_ERR("malloc sdio card failed.\n");
        status = IM_ERR_NO_MEMORY;
        goto err;
    }
    memset(card, 0x00, sizeof(struct msc_card));

    if (rocr & R4_MEMORY_PRESENT) {
        MSC_ERR("sdio driver now not support Type:MSC_TYPE_SD_COMBO\n");
        status = IM_ERR_UNSUPPORTED;
        goto err1;
    }

    /* Now Drvier Only Support SDIO Card,
     * not support type: MSC_TYPE_SD_COMBO
     */
    card->type = MSC_TYPE_SDIO;
    card->host = msc;

    status = msc_sdio_get_card_address(msc, &card->rca);
    if (status != IM_OK)
        goto err1;

    /*
     * Select card, as all following commands rely on that.
     */
    status = msc_select_card(card);
    if (status != IM_OK)
       goto err1;

    /*
     * Read the common registers.
     */
    status = sdio_read_cccr(card);
    if (status != IM_OK)
        goto err1;

    /*
     * Read the common CIS tuples.
     */
    status = sdio_read_common_cis(card);
    if (status != IM_OK)
        goto err1;

    /*
     * If needed, disconnect card detection pull-up resistor.
     */
    status = sdio_disable_cd(card);
    if (status != IM_OK)
        goto err1;

    /* Switch to high-speed if both host and card support it. */
    status = sdio_enable_hs(card, &high_speed_enabled);
    if (status != IM_OK)
        goto err1;
    if (high_speed_enabled) {
        status = msc_set_timing(card->host, MSC_TIMING_SD_HS);
        if (status != IM_OK)
            goto err1;
    }

    status = msc_set_clock(card->host, msc_sdio_get_max_clock(card));
    if (status != IM_OK)
        goto err1;

    if (card->host->capacity & MSC_CAP_4_BIT_DATA) {
        status = sdio_enable_4bit_bus(card);
        if (status != IM_OK)
            goto err1;
    }

    msc->card = card;

    return IM_OK;

err1:
    sdio_free_common_cis(card);
    free(card);
err:
    return status;
}

static error_code_t sdio_reset_comm_init_card(struct msc_host *msc,
                                              uint32_t ocr,
                                              struct msc_card *oldcard)
{
    struct msc_card *card;
    uint32_t rocr = 0U;
    error_code_t status;

    card = calloc(1U, sizeof(*card));
    if (card == NULL)
        return IM_ERR_NO_MEMORY;

    card->host = msc;

    status = msc_send_io_op_cond(msc, ocr, &rocr);
    if (status != IM_OK)
        goto out;

    if (rocr & R4_MEMORY_PRESENT) {
        status = IM_ERR_UNSUPPORTED;
        goto out;
    }

    card->type = MSC_TYPE_SDIO;

    status = msc_sdio_get_card_address(msc, &card->rca);
    if (status != IM_OK)
        goto out;

    status = msc_select_card(card);
    if (status != IM_OK)
        goto out;

    status = sdio_read_cccr(card);
    if (status != IM_OK)
        goto out;

    status = sdio_read_common_cis(card);
    if (status != IM_OK)
        goto out;

    if (!msc_card_sdio(oldcard) ||
        card->cis.vendor != oldcard->cis.vendor ||
        card->cis.device != oldcard->cis.device) {
        status = IM_ERR_NOT_FOUND;
        goto out;
    }

    oldcard->rca = card->rca;
    oldcard->cccr = card->cccr;
    oldcard->cis = card->cis;
    oldcard->scr = card->scr;
    oldcard->sw_caps = card->sw_caps;

out:
    sdio_free_common_cis(card);
    free(card);
    return status;
}

/**
 * @brief Reset the SDIO link and re-enumerate the card.
 *
 * Drops back to 1-bit legacy mode, re-runs identification, and re-applies the
 * high-speed / clock / 4-bit configuration of the initial enumeration.  The
 * card object stays valid so existing SDIO function objects keep working.
 *
 * @param card Card currently bound to the host.
 * @return IM_OK on success, or the first error of the reset sequence.
 */
error_code_t msc_sdio_reset_comm(struct msc_card *card)
{
    struct msc_host *msc;
    uint32_t ocr = 0U;
    uint32_t rocr = 0U;
    bool need_release;
    error_code_t status;

    if (card == NULL || card->host == NULL)
        return IM_ERR_INVALID_PARAM;

    if (!msc_card_sdio(card))
        return IM_ERR_UNSUPPORTED;

    msc = card->host;
    if (msc->card != card)
        return IM_ERR_INVALID_PARAM;

    need_release = !msc->claimed;
    if (need_release)
        msc_sdio_claim_host(msc);

    status = msc_set_bus_width(msc, MSC_BUS_WIDTH_1);
    if (status != IM_OK)
        goto out;

    status = msc_set_timing(msc, MSC_TIMING_LEGACY);
    if (status != IM_OK)
        goto out;

    status = msc_set_clock(msc, msc->f_min);
    if (status != IM_OK)
        goto out;

    /*
     * Some SDIO cards do not answer CMD5 reliably after only CMD0 when they
     * were already working in 4-bit/high-speed mode, so run the full reset
     * sequence before re-probing.  A card that just lost power has no RCA
     * yet, so the CMD52 inside sdio_reset() may fail; that is expected and
     * the re-enumeration below (CMD0/CMD5/CMD3/CMD7) still owns the result.
     */
    (void)sdio_reset(msc);
    systick_delay_ms(1U);

    status = msc_go_idle(msc);
    if (status != IM_OK)
        goto out;
    systick_delay_ms(1U);

    /* SDIO-only cards may reject CMD8; continue with CMD5 probing. */
    status = msc_send_if_cond(msc, msc->voltages);
    if (status != IM_OK) {
        MSC_DBG("%s: SEND_IF_COND ignored: %d\n", msc->name, (int)status);
    }
    systick_delay_ms(1U);

    status = msc_send_io_op_cond(msc, 0U, &ocr);
    if (status != IM_OK)
        goto out;

    status = msc_select_voltage(msc, ocr, &rocr);
    if (status != IM_OK)
        goto out;

    status = sdio_reset_comm_init_card(msc, rocr, card);
    if (status != IM_OK)
        goto out;

    /* Restore the bus configuration used by the initial enumeration. */
    status = sdio_disable_cd(card);
    if (status != IM_OK)
        goto out;

    {
        bool high_speed_enabled = false;

        status = sdio_enable_hs(card, &high_speed_enabled);
        if (status != IM_OK)
            goto out;
        if (high_speed_enabled) {
            status = msc_set_timing(msc, MSC_TIMING_SD_HS);
            if (status != IM_OK)
                goto out;
        }
    }

    status = msc_set_clock(msc, msc_sdio_get_max_clock(card));
    if (status != IM_OK)
        goto out;

    if (msc->capacity & MSC_CAP_4_BIT_DATA) {
        status = sdio_enable_4bit_bus(card);
        if (status != IM_OK)
            goto out;
    }

out:
    if (status != IM_OK)
        MSC_ERR("%s: Error resetting SDIO communications (%d)\n",
                msc->name, (int)status);

    if (need_release)
        msc_sdio_release_host(msc);

    return status;
}

/*
 * Starting point for SDIO card init.
 */
error_code_t msc_attach_sdio(struct msc_host *msc)
{
    error_code_t status;
    uint32_t ocr, rocr;
    struct msc_card *card;

    status = msc_send_io_op_cond(msc, 0, &ocr);
    if (status != IM_OK) {
        printf("%s: SDIO IO op cond failed: %d\n", msc->name, (int)status);
        return status;
    }

    /* 简化SDIO Driver 不支持电压范围:VDD_165_195 */
    if (ocr & MSC_VDD_165_195) {
        ocr &= ~MSC_VDD_165_195;
        printf("Now Can't support the low voltage SDIO card\n");
    }

    status = msc_select_voltage(msc, ocr, &rocr);
    if (status != IM_OK) {
        printf("%s not support the voltage(s) of the card(s): %d\n",
               msc->name, (int)status);
        return status;
    }

    /*
     * Detect and init the card
     */
    status = sdio_card_init(msc, rocr);
    if (status != IM_OK) {
        printf("SDIO card init failed: %d\n", (int)status);
        return status;
    }

    /*
     * The number of functions on the card is encoded inside
     * the ocr.
     *
     * funcs_num 范围是0~7, 该计数不包括I/O Card function0上的公共区域
     * function 初始化计数从1开始
     */
    uint32_t i;
    uint32_t funcs_num = (ocr & 0x70000000U) >> 28;
    card = msc->card;

    /*
     * Initialize all present functions.
     */
    card->sdio_funcs = 0;
    for (i = 0; i < funcs_num; i++, card->sdio_funcs++) {
        status = sdio_init_func(card, i + 1);
        if (status != IM_OK)
            goto remove;
    }

    printf("detect SDIO Successfully.... \n");

    return IM_OK;

remove:
    for (i = 0; i < msc->card->sdio_funcs; i++) {
        if (msc->card->sdio_func[i]) {
            (void)sdio_remove_func(msc->card->sdio_func[i]);
            msc->card->sdio_func[i] = NULL;
        }
    }

    sdio_free_common_cis(msc->card);
    free(msc->card);
    msc->card = NULL;
    return status;
}

error_code_t msc_detach_sdio(struct msc_host *msc)
{
    uint32_t index;
    error_code_t first = IM_OK;

    if (msc == NULL || msc->card == NULL || !msc_card_sdio(msc->card))
        return IM_ERR_INVALID_PARAM;
    for (index = 0U; index < msc->card->sdio_funcs; ++index) {
        if (msc->card->sdio_func[index] != NULL) {
            error_code_t status =
                sdio_remove_func(msc->card->sdio_func[index]);
            if (status != IM_OK && first == IM_OK)
                first = status;
            msc->card->sdio_func[index] = NULL;
        }
    }
    msc->card->sdio_single_irq = NULL;
    sdio_free_common_cis(msc->card);
    free(msc->card);
    msc->card = NULL;
    return first;
}
