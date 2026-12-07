/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <stdio.h>
#include <ffs.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <systick.h>
#include <im_config.h>
#include "msc-core.h"
#include "msc-sd.h"

//#define MSC_DEBUG

#ifdef MSC_DEBUG
#define MSC_DBG(...)                    printf("[MSC] Debug:"), printf(__VA_ARGS__)
#define MSC_WARN(...)                   printf("[MSC] Warn:"), printf(__VA_ARGS__)
#define MSC_ERR(...)                    printf("[MSC] Err:"), printf(__VA_ARGS__)
#else
#define MSC_DBG(...)
#define MSC_WARN(...)
#define MSC_ERR(...)                    printf("[MSC] Err:"), printf(__VA_ARGS__)
#endif

#define CONFIG_MSC_MAX_BLK_COUNT        (65535)
#define MSC_CORE_TIMEOUT_US             (60 * 1000 * 1000) /* 1 minute timeout */

static bool msc_csd_perm_w_protect(struct msc_card *card)
{
    return card->csd.w_protect;
}

static error_code_t msc_card_range_validate(const struct msc_card *card,
                                            uint32_t start_blk,
                                            uint32_t count_blk,
                                            uint32_t block_size)
{
    uint64_t total_blocks;

    if (card == NULL || block_size == 0U)
        return IM_ERR_INVALID_PARAM;
    total_blocks = (card->card_capacity * 1024ULL) / block_size;
    if ((uint64_t)start_blk > total_blocks ||
        (uint64_t)count_blk > total_blocks - start_blk)
        return IM_ERR_INVALID_PARAM;
    return IM_OK;
}

static error_code_t msc_set_blocklen(struct msc_card *card, uint32_t len)
{
    struct msc_host *msc = card->host;
    struct msc_cmd cmd = {0};
    error_code_t status;

    cmd.opcode      = MSC_SET_BLOCKLEN;
    cmd.arg         = len;
    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_AC;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    return status;
}

/*
 * msc read ops
 */
static error_code_t msc_read_blocks(struct msc_card *card, void *buffer,
                                    uint32_t start_blk, uint32_t count_blk)
{
    struct msc_host *msc = card->host;
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};
    error_code_t command_status;

    if (count_blk > 1)
    {
        // printf("[%s:%d] MSC_READ_MULTIPLE_BLOCK\n", __FUNCTION__, __LINE__);
        cmd.opcode  = MSC_READ_MULTIPLE_BLOCK;
    }
    else
    {
        // printf("[%s:%d] MSC_READ_SINGLE_BLOCK\n", __FUNCTION__, __LINE__);
        cmd.opcode  = MSC_READ_SINGLE_BLOCK;
    }

    if (msc_card_blockaddr(card)) {
        /* high capacity */
        cmd.arg     = start_blk;
    } else {
        /* capacity < 2GiB 操作以字节为单位 */
        cmd.arg     = start_blk << 9;   /* 默认大小: 512Byte */
    }

    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_ADTC;

    data.blksz      = card->csd.rd_blk_len;
    data.blocks     = count_blk;
    data.flags      = MSC_DATA_READ;
    data.dest       = buffer;

    command_status = msc_send_cmd_data(msc, &cmd, &data);
    if (command_status != IM_OK) {
        printf("%s send read command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return command_status;
    }

    if (count_blk > 1) {
        cmd.opcode  = MSC_STOP_TRANSMISSION;
        cmd.arg     = 0;
        cmd.resp_type = MSC_RSP_R1B;
        command_status = msc_send_cmd_data(msc, &cmd, NULL);
        if (command_status != IM_OK) {
            printf("msc failed to send stop cmd\n");
            return command_status;
        }
    }

    /* Waiting for the ready status */
    uint32_t status = 0;
    uint64_t timeout_us = systick_get_time_us() + MSC_CORE_TIMEOUT_US;
    do {
        command_status = msc_send_status(card, &status);
        if (command_status != IM_OK)
            return command_status;

        if (systick_get_time_us() > timeout_us) {
            printf("msc_read_blocks timeout\n");
            return IM_ERR_TIMEOUT;
        }
    } while( (!(status & R1_READY_FOR_DATA) ||
            (R1_CURRENT_STATE(status) == R1_STATE_PRG)) );

    return IM_OK;
}

static error_code_t msc_blk_read(struct msc_card *card, uint32_t start,
                                 uint32_t count_blks, void *buffer,
                                 uint32_t *completed_blocks_out)
{
    struct msc_csd *csd = &card->csd;
    uint32_t cur = 0, blocks_todo = count_blks;
    uint32_t block_size = csd->rd_blk_len;

    if (completed_blocks_out == NULL ||
        (buffer == NULL && count_blks != 0U))
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    if (count_blks == 0)
        return IM_OK;
    {
        error_code_t status = msc_card_range_validate(
            card, start, count_blks, block_size);
        if (status != IM_OK)
            return status;
    }

    /* 使用CSD中定义的默认大小,无需重新发送set block length的命令 */
    {
        error_code_t status = msc_set_blocklen(card, block_size);
        if (status != IM_OK)
            return status;
    }

    do {
        cur = (blocks_todo > CONFIG_MSC_MAX_BLK_COUNT) ?  CONFIG_MSC_MAX_BLK_COUNT : blocks_todo;
        error_code_t status = msc_read_blocks(card, buffer, start, cur);
        if (status != IM_OK)
            return status;

        blocks_todo -= cur;
        start += cur;
        buffer += cur * block_size;
        *completed_blocks_out += cur;
    } while (blocks_todo > 0);

    return IM_OK;
}

/*
 * msc write ops
 */
static error_code_t msc_write_blocks(struct msc_card *card,
                                     const void *buffer,
                                     uint32_t start_blk,
                                     uint32_t count_blk)
{
    struct msc_host *msc = card->host;
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};
    uint64_t capacity = card->card_capacity << 10;
    error_code_t command_status;

    if ((uint64_t)start_blk + count_blk >
        capacity / card->csd.wr_blk_len) {
        return IM_ERR_INVALID_PARAM;
    }

    if (count_blk > 1)
    {
        // printf("[%s:%d] MSC_WRITE_MULTIPLE_BLOCK\n", __FUNCTION__, __LINE__);
        cmd.opcode  = MSC_WRITE_MULTIPLE_BLOCK;
    }
    else
    {
        // printf("[%s:%d] MSC_WRITE_SINGLE_BLOCK\n", __FUNCTION__, __LINE__);
        cmd.opcode  = MSC_WRITE_BLOCK;
    }

    if (msc_card_blockaddr(card)) {
        /* high capacity */
        cmd.arg     = start_blk;
    } else {
        /* capacity < 2GiB 操作以字节为单位 */
        cmd.arg     = start_blk << 9;   /* 默认大小: 512Byte */
    }

    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_ADTC;

    data.blksz      = card->csd.wr_blk_len;
    data.blocks     = count_blk;
    data.flags      = MSC_DATA_WRITE;
    data.src        = buffer;

    command_status = msc_send_cmd_data(msc, &cmd, &data);
    if (command_status != IM_OK) {
        printf("%s write command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return command_status;
    }

    if (count_blk > 1) {
        cmd.opcode = MSC_STOP_TRANSMISSION;
        cmd.arg = 0;
        cmd.resp_type = MSC_RSP_R1B;
        command_status = msc_send_cmd_data(msc, &cmd, NULL);
        if (command_status != IM_OK) {
            printf("msc failed to send stop cmd\n");
            return command_status;
        }
    }

    /* Waiting for the ready status */
    uint32_t status = 0;
    uint64_t timeout_us = systick_get_time_us() + MSC_CORE_TIMEOUT_US;
    do {
        command_status = msc_send_status(card, &status);
        if (command_status != IM_OK)
            return command_status;

        if (systick_get_time_us() > timeout_us) {
            printf("msc_write_blocks timeout\n");
            return IM_ERR_TIMEOUT;
        }
    } while( (!(status & R1_READY_FOR_DATA) ||
            (R1_CURRENT_STATE(status) == R1_STATE_PRG)) );

    return IM_OK;
}

static error_code_t msc_blk_write(struct msc_card *card, uint32_t start_blk,
                                  uint32_t count_blk, const void *buffer,
                                  uint32_t *completed_blocks_out)
{
    struct msc_csd *csd = &card->csd;
    uint32_t cur = 0, blocks_todo = count_blk;

    if (completed_blocks_out == NULL ||
        (buffer == NULL && count_blk != 0U))
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    if (count_blk == 0)
        return IM_OK;
    {
        error_code_t status = msc_card_range_validate(
            card, start_blk, count_blk, csd->wr_blk_len);
        if (status != IM_OK)
            return status;
    }

    if (msc_csd_perm_w_protect(card)) {
        printf("msc write failed(NO PERM). write is protected.\n");
        return IM_ERR_READ_ONLY;
    }

    /* 使用CSD中定义的默认大小,无需重新发送set block length的命令 */
    {
        error_code_t status = msc_set_blocklen(card, card->csd.wr_blk_len);
        if (status != IM_OK)
            return status;
    }

    do {
        cur = (blocks_todo > CONFIG_MSC_MAX_BLK_COUNT) ?  CONFIG_MSC_MAX_BLK_COUNT : blocks_todo;
        error_code_t status = msc_write_blocks(card, buffer, start_blk, cur);
        if (status != IM_OK)
            return status;

        blocks_todo -= cur;
        start_blk += cur;
        buffer += cur * csd->wr_blk_len;
        *completed_blocks_out += cur;
    } while (blocks_todo > 0);

    return IM_OK;
}

/*
 * erase 操作的单元是 erase group， 在CSD/EXT_CSD中定义
 * trim  操作的单元是 write block，即 512 Bytes(或在CSD中定义)
 * discard 和 trim类似。
 * discard 和trim区别是， device执行完之后， host再去读取被擦除的地址得到的内容不同。
 *                      trim命令之后返回全0或全1，
 *                      discard命令之后，可能返回部分或者全部的original data，由device厂家决定 JEDEC没有强制要求
 *
 * device 对 discard/erase/trim实际执行的操作都是把设定范围内的address标记起来，说明这些地址已经被擦除，而执行flash实际的擦除是要等sanitize命令
 * discard 以write block作为操作单元，可以覆盖到erase 和 trim的地址范围，而host知道已经被擦除的范围可以不关心其实际的是否执行完成擦除。
 *
 */

/*
 * function1: erase group    : MSC_ERASE_ARG
 * function2: erase trim     : MSC_SECURE_TRIM1_ARG
 * function3: erase discard  : MSC_DISCARD_ARG
 */
static error_code_t msc_do_erase(struct msc_card *card, uint32_t start_blk,
                                 uint32_t count_blk, uint32_t erase_arg)
{
    struct msc_host *msc = card->host;
    struct msc_cmd cmd = {0};
    error_code_t command_status;

    if (msc_csd_perm_w_protect(card)) {
        printf("msc erase failed(NO PERM). write is protected.\n");
        return IM_ERR_READ_ONLY;
    }

    /*
     * high_capacity 的设备的操作(参数)以block为单位，
     * 非high_capacity 设备操作(参数)以Byte为单位
     */

    /*
     * msc erase start block
     */
    memset(&cmd, 0x00, sizeof(struct msc_cmd));
    if (msc_card_sd(card))
        cmd.opcode  = SD_ERASE_WR_BLK_START;
    else
        cmd.opcode  = MSC_ERASE_GROUP_START;

    if (msc_card_blockaddr(card)) {
        /* high capacity */
        cmd.arg     = start_blk;
    } else {
        /* capacity < 2GiB 操作以字节为单位 */
        cmd.arg     = start_blk << 9;   /* 默认大小: 512Byte */
    }

    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_AC;

    command_status = msc_send_cmd_data(msc, &cmd, NULL);
    if (command_status != IM_OK) {
        printf("%s send start erase command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return command_status;
    }

    /*
     * msc erase end block
     */
    memset(&cmd, 0x00, sizeof(struct msc_cmd));
    if (msc_card_sd(card))
        cmd.opcode  = SD_ERASE_WR_BLK_END;
    else
        cmd.opcode  = MSC_ERASE_GROUP_END;

    if (msc_card_blockaddr(card)) {
        /* high capacity */
        uint32_t end_blk = start_blk + count_blk - 1U;
        cmd.arg     = end_blk;
    } else {
        /* capacity < 2GiB 操作以字节为单位 */
        uint32_t end_blk = ((start_blk + count_blk) << 9) - 1U;
        cmd.arg     = end_blk;
    }

    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_AC;

    command_status = msc_send_cmd_data(msc, &cmd, NULL);
    if (command_status != IM_OK) {
        printf("%s send end erase command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return command_status;
    }

    /*
     * msc doing erase
     */
    memset(&cmd, 0x00, sizeof(struct msc_cmd));
    cmd.opcode      = MSC_ERASE;
    cmd.arg         = erase_arg;
    cmd.resp_type   = MSC_RSP_R1B | MSC_CMD_AC;

    command_status = msc_send_cmd_data(msc, &cmd, NULL);
    if (command_status != IM_OK) {
        printf("%s send doing erase command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return command_status;
    }

    /* Check status to be sure of no errors */
    uint32_t status = 0;
    uint64_t erase_timeout_us = MSC_CORE_TIMEOUT_US;
    if (msc_card_emmc(card) && erase_arg == MSC_SECURE_TRIM1_ARG &&
        card->secure_trim_timeout_ms != 0U) {
        uint64_t groups = card->erase_group_blocks != 0U ?
            ((uint64_t)count_blk + card->erase_group_blocks - 1U) /
            card->erase_group_blocks : 1U;
        erase_timeout_us = (uint64_t)card->secure_trim_timeout_ms *
                           1000ULL * groups;
        if (erase_timeout_us > MSC_CORE_TIMEOUT_US)
            erase_timeout_us = MSC_CORE_TIMEOUT_US;
    }
    uint64_t timeout_us = systick_get_time_us() + erase_timeout_us;
    do {
        command_status = msc_send_status(card, &status);
        if (command_status != IM_OK)
            return command_status;

        if (systick_get_time_us() > timeout_us) {
            printf("msc_do_trim timeout\n");
            return IM_ERR_TIMEOUT;
        }
    } while( (!(status & R1_READY_FOR_DATA) ||
            (R1_CURRENT_STATE(status) == R1_STATE_PRG)) );

    if (msc_card_emmc(card) && erase_arg == MSC_SECURE_TRIM1_ARG) {
        memset(&cmd, 0, sizeof(cmd));
        cmd.opcode = MSC_ERASE;
        cmd.arg = MSC_SECURE_TRIM2_ARG;
        cmd.resp_type = MSC_RSP_R1B | MSC_CMD_AC;
        command_status = msc_send_cmd_data(msc, &cmd, NULL);
        if (command_status != IM_OK) {
            printf("%s send secure trim phase 2 command failed\n",
                   __FUNCTION__);
            return command_status;
        }
        timeout_us = systick_get_time_us() + erase_timeout_us;
        do {
            command_status = msc_send_status(card, &status);
            if (command_status != IM_OK)
                return command_status;
            if (systick_get_time_us() > timeout_us) {
                printf("msc secure trim phase 2 timeout\n");
                return IM_ERR_TIMEOUT;
            }
        } while (!(status & R1_READY_FOR_DATA) ||
                 R1_CURRENT_STATE(status) == R1_STATE_PRG);
    }

    return IM_OK;
}


static error_code_t msc_blk_erase(struct msc_card *card, uint32_t start_blk,
                                  uint32_t count_blk)
{
    if (count_blk == 0U || (count_blk - 1U) > UINT32_MAX - start_blk)
        return IM_ERR_INVALID_PARAM;
    {
        error_code_t status = msc_card_range_validate(
            card, start_blk, count_blk, card->csd.wr_blk_len);
        if (status != IM_OK)
            return status;
    }
    if (msc_card_sd(card)) {
        /* SD Card Only Support MSC_ERASE_ARG */
        if (card->erase_group_blocks == 0U)
            return IM_ERR_UNSUPPORTED;
        return msc_do_erase(card, start_blk, count_blk, MSC_ERASE_ARG);
    } else {
        if ((card->sec_feature_support & EXT_CSD_SEC_ER_EN) == 0U ||
            card->secure_trim_granularity_blocks == 0U)
            return IM_ERR_UNSUPPORTED;
        return msc_do_erase(card, start_blk, count_blk, MSC_SECURE_TRIM1_ARG);
    }
}

error_code_t msc_card_block_set_ops(struct msc_card_ops *card_ops)
{
    if (card_ops) {
        card_ops->read = msc_blk_read;
        card_ops->write = msc_blk_write;
        card_ops->erase = msc_blk_erase;
        return IM_OK;
    }

    return IM_ERR_INVALID_PARAM;
}
