/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <systick.h>
#include <im_config.h>
#include "msc-core.h"
#include "msc-host.h"
#include "msc-card-block.h"

//#define DEBUG_DEVICE_INFO
//#define DUPM_DEVICE_INFO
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

/*
 * 声明
 */
static error_code_t _msc_select_card(struct msc_host *msc,
                                     struct msc_card *card);


static const unsigned int tran_exp[] = {
    10000,      100000,     1000000,    10000000,
    0,          0,          0,          0
};

static const unsigned char tran_mant[] = {
    0,  10, 12, 13, 15, 20, 25, 30,
    35, 40, 45, 50, 55, 60, 70, 80,
};

static const unsigned int tacc_exp[] = {
    1,  10, 100,    1000,   10000,  100000, 1000000, 10000000,
};

static const unsigned int tacc_mant[] = {
    0,  10, 12, 13, 15, 20, 25, 30,
    35, 40, 45, 50, 55, 60, 70, 80,
};

#define UNSTUFF_BITS(resp, start, size)                         \
    ({                                                          \
        const int __size = size;                                \
        const uint32_t __mask = (__size < 32 ? 1U << __size : 0U) - 1U; \
        const int __off = 3 - ((start) / 32);                   \
        const int __shft = (start) & 31;                        \
        uint32_t __res;                                         \
                                                                \
        __res = resp[__off] >> __shft;                          \
        if (__size + __shft > 32)                               \
            __res |= resp[__off-1] << ((32 - __shft) % 32);     \
        __res & __mask;                                         \
    })


/*
 * Get Card IDentification(CID) information
 */
error_code_t msc_all_get_cid(struct msc_host *msc, uint32_t *cid)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    assert(cid);

    cmd.opcode = MSC_ALL_SEND_CID;
    cmd.arg = 0;
    cmd.resp_type =  MSC_RSP_R2 | MSC_CMD_BCR;
    cmd.retries = 3;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    memcpy(cid, cmd.resp, sizeof(uint32_t) * 4);

    return IM_OK;
}

error_code_t msc_get_csd(struct msc_card *card, uint32_t *csd)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    cmd.opcode      = MSC_SEND_CSD;
    cmd.arg         = card->rca << 16;
    cmd.resp_type   = MSC_RSP_R2 | MSC_CMD_AC;
    status = msc_send_cmd_data(card->host, &cmd, NULL);
    if (status != IM_OK)
        return status;

    memcpy(csd, cmd.resp, sizeof(uint32_t) * 4 );

    return IM_OK;
}

error_code_t msc_select_card(struct msc_card *card)
{
    assert(card != NULL);

    return _msc_select_card(card->host, card);
}

/******************************************************************************
 * Get Device OCR(Operation Conditions Register)
 * OCR Bit                   High Voltage              Dual Voltage
 *                           MutimediaCard           MutimediaCard and eMMC
 * [6:0]    Reserved           000 000b                 000 000b
 * [7]      1.70 - 1.95V       0b                       1b
 * [14:8]   2.00 - 2.60V       000 0000b                000 0000b
 * [23:15]  2.70 - 3.60V       1 1111 1111b             1 1111 1111b
 * [28:24]  Reserved           0 0000b                  0 0000b
 * [30:29]  Access Mode        00b(Byte mode)           00b(Byte mode)
 *                             10b(Sector Mode)         10b(Sector Mode)
 * [31]     Card PowerUP Status bit(busy)
 */
static error_code_t msc_send_op_cond(struct msc_host *msc, uint32_t ocr,
                                     uint32_t *rocr)
{
    struct msc_cmd cmd = {0};
    error_code_t status = IM_OK;
    int i = 0;

    cmd.opcode = MSC_SEND_OP_COND;
    cmd.arg = ocr;
    cmd.resp_type = MSC_RSP_R3 | MSC_CMD_BCR;
    cmd.retries = 3;

    for (i = 0; i < 100; i++) {
        status = msc_send_cmd_data(msc, &cmd, NULL);
        if (status != IM_OK)
            break;

        /* if we're just probing, do a single pass */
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

static error_code_t msc_set_card_relative_addr(struct msc_host *msc,
                                               uint32_t rca)
{
    struct msc_cmd cmd = {0};

    cmd.opcode      = MSC_SET_RELATIVE_ADDR;
    cmd.arg         = rca << 16;
    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_AC;

    return msc_send_cmd_data(msc, &cmd, NULL);
}

static void __msc_debug_dump_device_info(struct msc_card *card)
{
#ifndef DEBUG_DEVICE_INFO
    (void)card;
#endif
#ifdef DEBUG_DEVICE_INFO
    struct msc_csd *csd = &card->csd;
    struct msc_cid *cid = &card->cid;

    /*
     * Dump CSD
     */
#ifdef DUPM_DEVICE_INFO
    printf("csd_resp[0]             : 0x%x\n",      card->raw_csd[0]);
    printf("csd_resp[1]             : 0x%x\n",      card->raw_csd[1]);
    printf("csd_resp[2]             : 0x%x\n",      card->raw_csd[2]);
    printf("csd_resp[3]             : 0x%x\n",      card->raw_csd[3]);

    printf("CSD structure version   : %d\n",        csd->structure);
    printf("TAAC                    : 0x%x\n",      csd->taac);
    printf("NSAC                    : 0x%x\n",      csd->nsac);
    printf("Tran Speed              : %d\n",        csd->tran_speed);
    printf("C_SIZE                  : %d\n",        csd->c_size);
    printf("C_SIZE_MULT             : %d\n",        csd->c_size_mult);
    printf("Read to Write Factor    : %d\n",        csd->r2w_factor);

    printf("Card TACC Clks          : %d\n",        card->tacc_clks);
    printf("Card TACC ns            : %d\n",        card->tacc_ns);
    printf("\n");
#endif

    printf("=================Device Information===========\n");
    /*
     * Dump CID
     */
    printf("ManufacturerID          : 0x%X\n", cid->manfid);
    printf("OEMID                   : 0x%X\n", cid->oemid);
    printf("ProductName             : %c%c%c%c%c%c\n", cid->prod_name[0],
                                                       cid->prod_name[1],
                                                       cid->prod_name[2],
                                                       cid->prod_name[3],
                                                       cid->prod_name[4],
                                                       cid->prod_name[5]);

    printf("eMMC version            : %d\n",        csd->msca_vsn);
    printf("Device Command Class    : 0x%x\n",      csd->cmd_class);
    printf("Read Block Lenght       : %d Byte\n",   csd->rd_blk_len);
    printf("Write Block Lenght      : %d Byte\n",   csd->wr_blk_len);
    printf("Card Erase Group Size   : %d Bytes\n",  card->erase_size);
    printf("Max Freq                : %d MHz\n",    card->max_data_rate / 1000 / 1000);
    printf("Device Capacity         : %lld KBytes\n", card->card_capacity);
#endif

}

static void msc_parse_cid(struct msc_card *card)
{
    struct msc_cid *cid = &card->cid;
    uint32_t *resp = card->raw_cid;

    cid->manfid         = UNSTUFF_BITS(resp, 120, 8);
    cid->oemid          = UNSTUFF_BITS(resp, 104, 8);
    cid->prod_name[0]   = UNSTUFF_BITS(resp, 96, 8);
    cid->prod_name[1]   = UNSTUFF_BITS(resp, 88, 8);
    cid->prod_name[2]   = UNSTUFF_BITS(resp, 80, 8);
    cid->prod_name[3]   = UNSTUFF_BITS(resp, 72, 8);
    cid->prod_name[4]   = UNSTUFF_BITS(resp, 64, 8);
    cid->prod_name[5]   = UNSTUFF_BITS(resp, 56, 8);
    cid->prod_version   = UNSTUFF_BITS(resp, 48, 8);
    cid->serial         = UNSTUFF_BITS(resp, 16, 32);
    cid->year           = UNSTUFF_BITS(resp, 8, 8);

}

/*
 * Given a 128-bit response, decode to our card CSD structure.
 */
static error_code_t msc_parse_csd(struct msc_card *card)
{
    struct msc_csd *csd = &card->csd;
    uint32_t *resp = card->raw_csd;
    uint32_t e, m;
    /*
     * We only understand CSD structure v1.1 and v1.2.
     * v1.2 has extra information in bits 15, 11 and 10.
     * We also support eMMC v4.4 & v4.41.
     */
    csd->structure = UNSTUFF_BITS(resp, 126, 2);
    if (csd->structure == 0) {
        MSC_ERR("%s: unrecognised CSD structure version %d\n",
                card->host->name, csd->structure);
        return IM_ERR_INVALID_PARAM;
    }
    csd->msca_vsn       = UNSTUFF_BITS(resp, 122, 4);

    csd->taac           = UNSTUFF_BITS(resp, 112, 8);
    csd->nsac           = UNSTUFF_BITS(resp, 104, 8);

    csd->tran_speed     = UNSTUFF_BITS(resp, 96, 8);
    csd->cmd_class      = UNSTUFF_BITS(resp, 84, 12);
    csd->rd_blk_len     = UNSTUFF_BITS(resp, 80, 4);
    csd->rd_blk_part    = UNSTUFF_BITS(resp, 79, 1);
    csd->wr_blk_misalign= UNSTUFF_BITS(resp, 78, 1);
    csd->rd_blk_misalign= UNSTUFF_BITS(resp, 77, 1);
    csd->dsr_imp        = UNSTUFF_BITS(resp, 76, 1);
    csd->c_size         = UNSTUFF_BITS(resp, 62, 12);
    csd->c_size_mult    = UNSTUFF_BITS(resp, 47, 3);
    csd->r2w_factor     = UNSTUFF_BITS(resp, 26, 3);
    csd->wr_blk_len     = UNSTUFF_BITS(resp, 22, 4);
    csd->wr_blk_partial = UNSTUFF_BITS(resp, 21, 1);
    csd->w_protect      = UNSTUFF_BITS(resp, 13, 1);
    csd->csd_crc        = UNSTUFF_BITS(resp, 1, 7);

    if (csd->wr_blk_len >= 9) {
        /*
         * erase size : calculate from csd value
         */
        int a, b;
        a = UNSTUFF_BITS(resp, 42, 5);
        b = UNSTUFF_BITS(resp, 37, 5);
        card->erase_size = (a + 1) * (b + 1);
        card->erase_size <<= (csd->wr_blk_len - 9); /* Default unit: Block(512B) */
        card->erase_size *= 512; /* unit Bytes */
    }

    card->card_blk_size = 1 << csd->rd_blk_len;

    /*
     * Device Capacity(Up to 2GB)
     */
    m = csd->c_size;
    e = csd->c_size_mult;
    card->card_capacity = (m + 1) << (e + 2);
    card->card_capacity *= card->card_blk_size;
    card->card_capacity >>= 10; /* unit:KByte */

    /*
     * Device Support Max Rate
     */
    e = csd->tran_speed & 0x07;
    m = (csd->tran_speed & 0x78) >> 3;
    card->max_data_rate = tran_exp[e] * tran_mant[m];

    card->tacc_clks = csd->nsac * 100;

    e = csd->taac & 0x07;
    m = (csd->taac & 0x78) >> 3;
    card->tacc_ns   = (tacc_exp[e] * tacc_mant[m] + 9) / 10;

    /*
     * 重新调整 Read/Write Block单位(Byte)
     */
    csd->rd_blk_len = 1 << csd->rd_blk_len;
    csd->wr_blk_len = 1 << csd->wr_blk_len;

    return IM_OK;
}

static error_code_t _msc_select_card(struct msc_host *msc,
                                     struct msc_card *card)
{
    struct msc_cmd cmd = {0};

    cmd.opcode = MSC_SELECT_CARD;
    if (card) {
        cmd.arg = card->rca << 16;
        cmd.resp_type = MSC_RSP_R1 | MSC_CMD_AC;
    } else {
        cmd.arg = 0;
        cmd.resp_type = MSC_RSP_NONE | MSC_CMD_AC;
    }

    return msc_send_cmd_data(msc, &cmd, NULL);
}

static error_code_t msc_send_ext_csd(struct msc_card *card, uint8_t *buf)
{
    struct msc_host *msc = card->host;
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};

    cmd.opcode      = MSC_SEND_EXT_CSD;
    cmd.arg         = 0;
    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_ADTC;

    data.blksz      = 512;
    data.blocks     = 1;
    data.flags      = MSC_DATA_READ;
    data.dest       = (char *)buf;

    return msc_send_cmd_data(msc, &cmd, &data);
}

static error_code_t msc_get_ext_csd(struct msc_card *card,
                                    uint8_t **new_ext_csd)
{
    error_code_t status;
    uint8_t *ext_csd;

    *new_ext_csd = NULL;

    if (card->csd.msca_vsn < CSD_SPEC_VER_4)
        return IM_OK;

    /*
     * As the ext_csd is so large and mostly unused, we don't store the
     * raw block in msc_card.
     */
    ext_csd = malloc(512);
    if (ext_csd == NULL) {
        MSC_ERR("%s could not allocate a buffer to receive the ext_csd.\n", card->host->name);
        return IM_ERR_NO_MEMORY;
    }

    status = msc_send_ext_csd(card, ext_csd);
    if (status != IM_OK) {
        free(ext_csd);
        return status;
    }

#ifdef DUPM_DEVICE_INFO
    printf("================Dump EXT_CSD====================\n");
    int i = 0;
    for (i=0; i < 512; i++) {
        if ( (i != 0) && (i % 16 == 0) ) {
            printf("\n");
        }
        printf("%02x:", ext_csd[i]);
    }
    printf("\n");
#endif
    *new_ext_csd = ext_csd;

    return IM_OK;
}

static error_code_t msc_parse_ext_csd(struct msc_card *card, uint8_t *ext_csd)
{
    int ext_csd_ver = 0;

    if (card == NULL || ext_csd == NULL) {
        MSC_ERR("msc parse ext csd failed, invaild argument\n");
        return IM_ERR_INVALID_PARAM;
    }

    ext_csd_ver = ext_csd[EXT_CSD_REV];
    if (ext_csd_ver > 8) {
        MSC_ERR("%s: unrecognised EXT_CSD revision %d\n", card->host->name, ext_csd_ver);
        return IM_ERR_INVALID_PARAM;
    }

    if (ext_csd_ver >= 2) {
        /*
         * According to the JEDEC Standard, the value of
         * ext_csd's capacity is valid if the value is more
         * than 2GB
         */
        uint64_t capacity = 0;
        uint64_t sectors;
        sectors = ext_csd[EXT_CSD_SEC_CNT] << 0
                   | ext_csd[EXT_CSD_SEC_CNT + 1] << 8
                   | ext_csd[EXT_CSD_SEC_CNT + 2] << 16
                   | ext_csd[EXT_CSD_SEC_CNT + 3] << 24;
        capacity = sectors * card->card_blk_size;
        capacity >>= 10;  /* unit: KByte */

        /* Cards with density > 2GiB are sector addressed */
        if (sectors > (2u * 1024 * 1024 * 1024) / card->card_blk_size) {
            msc_card_set_blockaddr(card);
        }
        card->card_capacity = capacity;
    }

    /*
     * Check whether GROUP_DEF is set, if yes, read out
     * group size from ext_csd directly, else calculate
     * the group size from the csd value.
     */
    if (ext_csd[EXT_CSD_ERASE_GROUP_DEF]) {
        /* High-density erase definition. Unit:512KByte */
        card->erase_size = ext_csd[EXT_CSD_HC_ERASE_GRP_SIZE] * 512 * 1024;

    }
    if (card->card_blk_size != 0U &&
        card->erase_size % card->card_blk_size == 0U)
        card->erase_group_blocks = card->erase_size / card->card_blk_size;
    card->sec_feature_support = ext_csd[EXT_CSD_SEC_FEATURE_SUPPORT];
    card->sec_trim_mult = ext_csd[EXT_CSD_SEC_TRIM_MULT];
    card->erased_mem_content = ext_csd[EXT_CSD_ERASED_MEM_CONT];
    if ((card->sec_feature_support & EXT_CSD_SEC_ER_EN) != 0U &&
        card->card_blk_size != 0U &&
        card->csd.wr_blk_len % card->card_blk_size == 0U) {
        card->secure_trim_granularity_blocks =
            card->csd.wr_blk_len / card->card_blk_size;
        card->secure_trim_timeout_ms =
            300U * (ext_csd[EXT_CSD_ERASE_TIMEOUT_MULT] != 0U ?
                    ext_csd[EXT_CSD_ERASE_TIMEOUT_MULT] : 1U) *
            (card->sec_trim_mult != 0U ? card->sec_trim_mult : 1U);
    }

    /*
     * Update Device Max Freq & Support Type
     */
    int card_type = ext_csd[EXT_CSD_CARD_TYPE];

    card->card_type = (uint8_t)card_type;
    int cap = card->host->capacity;
    int cap2 = card->host->capacity2;
    if ((card_type & EXT_CSD_CARD_TYPE_HS200_1_8V) &&
        (cap2 & MSC_CAP2_HS200_1_8V_SDR)) {
        card->max_data_rate = 200 * 1000 * 1000;
        card->msc_avail_type = EXT_CSD_CARD_TYPE_HS200_1_8V;

    } else if ((card_type & EXT_CSD_CARD_TYPE_DDR_1_8V) &&
               (cap & MSC_CAP_EMMC_DDR52) &&
               (cap & MSC_CAP_EMMC_HIGHSPEED)) {
        card->max_data_rate = 52 * 1000 * 1000;
        card->msc_avail_type = EXT_CSD_CARD_TYPE_DDR_1_8V;

    } else if ( (card_type & EXT_CSD_CARD_TYPE_HS) && (cap & MSC_CAP_EMMC_HIGHSPEED) ) {
        card->max_data_rate = 52 * 1000 * 1000;
        card->msc_avail_type = EXT_CSD_CARD_TYPE_HS_52;

    } else {
        card->max_data_rate = 26 * 1000 * 1000;
        card->msc_avail_type = EXT_CSD_CARD_TYPE_HS_26;
    }

    /*
     * store the partition info of eMMC
     */
    if ((ext_csd[EXT_CSD_PARTITION_SUPPORT] & EXT_CSD_PART_SUPPORT_PART_EN)
            || ext_csd[EXT_CSD_BOOT_MULT]) {
        card->part_config = ext_csd[EXT_CSD_PART_CONFIG];
    }

    card->capacity_boot = ext_csd[EXT_CSD_BOOT_MULT] << 17;
    card->capacity_rpmb = ext_csd[EXT_CSD_RPMB_MULT] << 17;
    int i = 0;
    for (i = 0; i < 4; i++) {
        int index = EXT_CSD_GP_SIZE_MULT + i * 3;
        card->capacity_gp[i] = (ext_csd[index + 2] << 16)
                + (ext_csd[index + 1] << 8)
                + (ext_csd[index]);

        card->capacity_gp[i] *= ext_csd[EXT_CSD_HC_ERASE_GRP_SIZE];
        card->capacity_gp[i] *= ext_csd[EXT_CSD_HC_WP_GRP_SIZE];
    }

    card->ext_csd = ext_csd;

    struct msc_cid *cid = &card->cid;
    printf("eMMC Device:%c%c%c%c%c%c Capacity %lld MB\n", cid->prod_name[0],
                                                    cid->prod_name[1],
                                                    cid->prod_name[2],
                                                    cid->prod_name[3],
                                                    cid->prod_name[4],
                                                    cid->prod_name[5],
                                                    card->card_capacity / 1024);

    return IM_OK;
}

static error_code_t msc_switch(struct msc_card *card, uint8_t cmd_sets,
                               uint8_t index, uint8_t value)
{
    struct msc_cmd cmd = {0};
    struct msc_host *msc = card->host;
    error_code_t status;
    uint32_t card_status;

    cmd.opcode          = MSC_SWITCH;
    cmd.arg             = (MSC_SWITCH_MODE_WRITE_BYTE << 24) |
                          (index << 16) | (value << 8) | cmd_sets;
    cmd.resp_type       = MSC_RSP_R1B;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    /* Must check status to be sure of no errors */
    do {
        error_code_t command_status = msc_send_status(card, &card_status);
        if (command_status != IM_OK)
            return command_status;

    } while(R1_CURRENT_STATE(card_status) == R1_STATE_PRG);

    return IM_OK;
}

static error_code_t msc_compare_ext_csds(struct msc_card *card,
                                         uint8_t *ext_csd, int bus_width)
{
    error_code_t status;
    uint8_t *bw_ext_csd = NULL;

    if (bus_width == MSC_BUS_WIDTH_1)
        return IM_OK;

    status = msc_get_ext_csd(card, &bw_ext_csd);
    if (status != IM_OK)
        goto out;

    /* only compare read only fields */
    bool identical =
        ext_csd[EXT_CSD_PARTITION_SUPPORT] ==
            bw_ext_csd[EXT_CSD_PARTITION_SUPPORT] &&
        ext_csd[EXT_CSD_ERASED_MEM_CONT] ==
            bw_ext_csd[EXT_CSD_ERASED_MEM_CONT] &&
        ext_csd[EXT_CSD_REV] == bw_ext_csd[EXT_CSD_REV] &&
        ext_csd[EXT_CSD_STRUCTURE] == bw_ext_csd[EXT_CSD_STRUCTURE] &&
        ext_csd[EXT_CSD_CARD_TYPE] == bw_ext_csd[EXT_CSD_CARD_TYPE] &&
        ext_csd[EXT_CSD_S_A_TIMEOUT] == bw_ext_csd[EXT_CSD_S_A_TIMEOUT] &&
        ext_csd[EXT_CSD_HC_WP_GRP_SIZE] ==
            bw_ext_csd[EXT_CSD_HC_WP_GRP_SIZE] &&
        ext_csd[EXT_CSD_ERASE_TIMEOUT_MULT] ==
            bw_ext_csd[EXT_CSD_ERASE_TIMEOUT_MULT] &&
        ext_csd[EXT_CSD_HC_ERASE_GRP_SIZE] ==
            bw_ext_csd[EXT_CSD_HC_ERASE_GRP_SIZE] &&
        ext_csd[EXT_CSD_SEC_TRIM_MULT] ==
            bw_ext_csd[EXT_CSD_SEC_TRIM_MULT] &&
        ext_csd[EXT_CSD_SEC_ERASE_MULT] ==
            bw_ext_csd[EXT_CSD_SEC_ERASE_MULT] &&
        ext_csd[EXT_CSD_SEC_FEATURE_SUPPORT] ==
            bw_ext_csd[EXT_CSD_SEC_FEATURE_SUPPORT] &&
        ext_csd[EXT_CSD_TRIM_MULT] == bw_ext_csd[EXT_CSD_TRIM_MULT] &&
        ext_csd[EXT_CSD_SEC_CNT + 0] == bw_ext_csd[EXT_CSD_SEC_CNT + 0] &&
        ext_csd[EXT_CSD_SEC_CNT + 1] == bw_ext_csd[EXT_CSD_SEC_CNT + 1] &&
        ext_csd[EXT_CSD_SEC_CNT + 2] == bw_ext_csd[EXT_CSD_SEC_CNT + 2] &&
        ext_csd[EXT_CSD_SEC_CNT + 3] == bw_ext_csd[EXT_CSD_SEC_CNT + 3];
    status = identical ? IM_OK : IM_ERR_IO;

out:
    if (bw_ext_csd)
        free(bw_ext_csd);

    return status;
}

static error_code_t msc_select_ddr_bus_width(struct msc_card *card)
{
    error_code_t status;

    /* Change to High Speed Mode */
    status = msc_switch(card, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_BUS_WIDTH,
                        EXT_CSD_DDR_BUS_WIDTH_4);
    if (status != IM_OK)
        MSC_ERR("MSC EXT_CSD_HS_TIMING Change mode error\n");

    return status;
}

static error_code_t msc_select_bus_width(struct msc_card *card,
                                         uint32_t *bus_width_out)
{
    uint32_t ext_csd_bits[] = {
            EXT_CSD_BUS_WIDTH_4,
            EXT_CSD_BUS_WIDTH_1
    };

    uint32_t bus_widths[] = {
            MSC_BUS_WIDTH_4,
            MSC_BUS_WIDTH_1
    };

    error_code_t status = IM_OK;
    size_t index = 0U;

    if (bus_width_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *bus_width_out = MSC_BUS_WIDTH_1;

    uint8_t *ext_csd = card->ext_csd;
    if (ext_csd == NULL)
        return IM_ERR_INVALID_PARAM;

    /*
     * Version 4 supports high-speed
     */
    if (card->csd.msca_vsn < CSD_SPEC_VER_4)
        return IM_OK;


    /*
    * Unlike SD, MSC cards dont have a configuration register to notify
    * supported bus width. So bus test command should be run to identify
    * the supported bus width or compare the ext csd values of current
    * bus width and ext csd values of 1 bit mode read earlier.
    */
    index = (card->host->capacity & MSC_CAP_4_BIT_DATA) ? 0U : 1U;

    for (; index < sizeof(ext_csd_bits) / sizeof(uint32_t); index++) {
        status = msc_switch(card, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_BUS_WIDTH,
                            ext_csd_bits[index]);
        if (status != IM_OK)
            continue;

        uint8_t bus_width = bus_widths[index];
        status = msc_set_bus_width(card->host, bus_width);
        if (status != IM_OK)
            continue;

        /*
         * 检查一下切换到对应的bus宽度是否有效
         */
        status = msc_compare_ext_csds(card, ext_csd, bus_width);
        if (status == IM_OK)
            break;
    }

    if (index == sizeof(bus_widths) / sizeof(bus_widths[0]))
        return status != IM_OK ? status : IM_ERR_IO;
    *bus_width_out = bus_widths[index];
    MSC_DBG("eMMC selected bus width index %u\n", (unsigned int)index);
    return IM_OK;
}

/*
 * Activate wide bus and DDR if supported.
 */
static error_code_t msc_select_hs_ddr(struct msc_card *card)
{
    error_code_t status;

    status = msc_switch(card, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_HS_TIMING,
                        EXT_CSD_TIMING_HS);
    if (status != IM_OK)
        return status;
    status = msc_select_ddr_bus_width(card);
    if (status != IM_OK)
        return status;

    status = msc_set_bus_width(card->host, MSC_BUS_WIDTH_4);
    if (status != IM_OK)
        return status;
    status = msc_set_timing(card->host, MSC_TIMING_EMMC_DDR52);
    if (status != IM_OK)
        return status;

    return IM_OK;
}

/*
 * Switch to the high-speed mode
 */
static error_code_t msc_select_hs(struct msc_card *card)
{
    error_code_t status;
    int value;

    value = EXT_CSD_TIMING_HS ;
    status = msc_switch(card, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_HS_TIMING, value);
    if (status != IM_OK) {
        MSC_ERR("MSC EXT_CSD_HS_TIMING Change mode(to %s) error\n", "high-speed");
        return status;
    }

    return msc_set_timing(card->host, MSC_TIMING_EMMC_HS);
}

/*
 * Execute tuning sequence to seek the proper bus operating
 * conditions for HS200 and HS400, which sends CMD21 to the device.
 */
static error_code_t msc_hs200_tuning(struct msc_card *card)
{
    return msc_execute_tuning(card);
}

/*
 * For device supporting HS200 mode, the following sequence
 * should be done before executing the tuning process.
 * 1. set the desired bus width(4-bit or 8-bit, 1-bit is not supported)
 * 2. switch to HS200 mode
 * 3. set the clock to > 52Mhz and <=200MHz
 */
static error_code_t msc_select_hs200(struct msc_card *card)
{
    error_code_t status;
    uint32_t bus_width;
    int value;
    /* 设置电压 1.2V or 1.8V */

    // msc_select_driver_type(card);
    int driver_strength = 1;

    /*
     * Set the bus width(4 or 8) with host's support and
     * switch to HS200 mode if bus width is set successfully.
     */
    status = msc_select_bus_width(card, &bus_width);
    if (status != IM_OK)
        return status;
    if (bus_width != MSC_BUS_WIDTH_4) {
        /* HS200模式只支持数据宽度 4 or 8 */
        printf("msc select bus width failed\n");
        return IM_ERR_UNSUPPORTED;
    }

    value = EXT_CSD_TIMING_HS200 | driver_strength << EXT_CSD_DRV_STR_SHIFT;
    status = msc_switch(card, EXT_CSD_CMD_SET_NORMAL, EXT_CSD_HS_TIMING, value);
    if (status != IM_OK) {
        MSC_ERR("MSC EXT_CSD_HS_TIMING Change mode(to %s) error\n", "hs200");
        return status;
    }

    return msc_set_timing(card->host, MSC_TIMING_EMMC_HS200);
}


/*
 * Activate High Speed or HS200 mode if supported.
 */
static error_code_t msc_select_timing(struct msc_card *card)
{
    error_code_t status = IM_OK;
    char *timing_str = "default";
    if (card->msc_avail_type & EXT_CSD_CARD_TYPE_HS200) {
        timing_str = "hs200";
        status = msc_select_hs200(card);

    } else if ((card->msc_avail_type & EXT_CSD_CARD_TYPE_DDR_52) &&
               (card->host->capacity & MSC_CAP_EMMC_DDR52)) {
        timing_str = "ddr52";
        status = msc_select_hs_ddr(card);

    } else if ((card->msc_avail_type & EXT_CSD_CARD_TYPE_HS) &&
               (card->host->capacity & MSC_CAP_EMMC_HIGHSPEED)) {
        timing_str = "high-speed";
        status = msc_select_hs(card);
    }

    if (status != IM_OK) {
        printf("%s switch to %s failed\n", card->host->name, timing_str);
        return status;
    }

    status = msc_set_clock(card->host, card->max_data_rate);
    if (status != IM_OK)
        return status;

    MSC_DBG("%s work mode is %s\n", card->host->name, timing_str);
    return IM_OK;
}

static error_code_t msc_card_init(struct msc_host *msc, uint32_t ocr)
{
    error_code_t status;
    uint32_t bus_width;
    uint32_t rocr;
    uint32_t cid[4];
    uint8_t *ext_csd = NULL;
    struct msc_card *card = NULL;

    /*
     * Since we're changing the OCR value, we seem to
     * need to tell some cards to go back to the idle
     * state.  We wait 1ms to give cards time to
     * respond.
     * msc_go_idle is needed for eMMC that are asleep
     */
    status = msc_go_idle(msc);
    if (status != IM_OK)
        goto err;

    /*
     * bit:30=1b indicates that we support high capacity
     * Access Mode is Sector Mode
     */
    status = msc_send_op_cond(msc, ocr | (1 << 30), &rocr);
    if (status != IM_OK)
        goto err;

    /*
     * Get Card CID information
     */
    status = msc_all_get_cid(msc, cid);
    if (status != IM_OK)
        goto err;

    card = malloc(sizeof(struct msc_card));
    if (card == NULL) {
        printf("malloc msc card failed.\n");
        status = IM_ERR_NO_MEMORY;
        goto err;
    }

    memset(card, 0x00, sizeof(struct msc_card));
    card->type = MSC_TYPE_EMMC;
    card->rca = 0x1; /* Host 分配设备地址， 从1开始 */
    card->host = msc;
    memcpy(card->raw_cid, cid, sizeof(card->raw_cid));

    msc_parse_cid(card);

    /*
     * Set Card RCA address
     */
    status = msc_set_card_relative_addr(msc, card->rca);
    if (status != IM_OK)
        goto err1;

    /*
     * Get Card CSD information (Card-Specific Data)
     */
    status = msc_get_csd(card, card->raw_csd);
    if (status != IM_OK)
        goto err1;

    status = msc_parse_csd(card);
    if (status != IM_OK)
        goto err1;

    status = msc_select_card(card);
    if (status != IM_OK)
        goto err1;

    /*
     * Get and process extended CSD
     */
    status = msc_get_ext_csd(card, &ext_csd);
    if (status != IM_OK)
        goto err1;

    status = msc_parse_ext_csd(card, ext_csd);
    if (status != IM_OK)
        goto err2;

    if (!(msc_card_blockaddr(card)) && (rocr & (1<<30)))
        msc_card_set_blockaddr(card);

    __msc_debug_dump_device_info(card);

    /*
     * set bus speed
     */
    status = msc_select_timing(card);
    if (status != IM_OK)
        goto err2;

    /*
     * set bus width
     */
    if (msc_card_hs200(card->host) ) {
        status = msc_hs200_tuning(card);
        if (status != IM_OK)
            goto err2;

    } else if (!msc_card_ddr52(card->host)) {
        status = msc_select_bus_width(card, &bus_width);
        if (status != IM_OK)
            goto err2;
    }

    /* card ops */
    card->ops = malloc(sizeof(struct msc_card_ops));
    if (card->ops == NULL) {
        printf("malloc card ops failed.\n");
        status = IM_ERR_NO_MEMORY;
        goto err3;
    }

    status = msc_card_block_set_ops(card->ops);
    if (status != IM_OK) {
        free(card->ops);
        card->ops = NULL;
        goto err3;
    }

    msc->card = card;

    free(ext_csd);
    card->ext_csd = NULL;

    return IM_OK;

err3:
err2:
    free(ext_csd);
err1:
    free(card);
err:
    return status;
}

error_code_t msc_attach_emmc(struct msc_host *msc)
{
    error_code_t status;
    uint32_t ocr= 0;

    status = msc_send_op_cond(msc, 0, &ocr);
    if (status != IM_OK)
        return status;

    status = msc_select_voltage(msc, ocr, &ocr);
    if (status != IM_OK)
        return status;

    status = msc_card_init(msc, ocr);
    if (status != IM_OK) {
        printf("MSC card init failed\n");
        return status;
    }

    printf("detect EMMC Successfully ....\n");

    return IM_OK;
}
