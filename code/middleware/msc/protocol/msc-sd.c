/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <systick.h>
#include <im_config.h>

#define SD_SIZE_16K   (16UL * 1024UL)
#define SD_SIZE_32K   (32UL * 1024UL)
#define SD_SIZE_64K   (64UL * 1024UL)
#define SD_SIZE_128K  (128UL * 1024UL)
#define SD_SIZE_256K  (256UL * 1024UL)
#define SD_SIZE_512K  (512UL * 1024UL)
#define SD_SIZE_1M    (1024UL * 1024UL)
#define SD_SIZE_2M    (2UL * SD_SIZE_1M)
#define SD_SIZE_4M    (4UL * SD_SIZE_1M)
#define SD_SIZE_8M    (8UL * SD_SIZE_1M)
#define SD_SIZE_16M   (16UL * SD_SIZE_1M)
#define SD_SIZE_32M   (32UL * SD_SIZE_1M)
#define SD_SIZE_64M   (64UL * SD_SIZE_1M)
#include "msc-core.h"
#include "msc-host.h"
#include "msc-card-block.h"
#include "msc-sd.h"

//#define DEBUG_DEVICE_INFO
//#define DUPM_DEVICE_INFO
//#define MSC_SD_DEBUG

#ifdef MSC_SD_DEBUG
#define MSC_SD_DBG(...)                 printf("[SD] Debug:"), printf(__VA_ARGS__)
#define MSC_SD_WARN(...)                printf("[SD] Warn:"), printf(__VA_ARGS__)
#define MSC_SD_ERR(...)                 printf("[SD] Err:"), printf(__VA_ARGS__)
#else
#define MSC_SD_DBG(...)
#define MSC_SD_WARN(...)
#define MSC_SD_ERR(...)                 printf("[MSC] Err:"), printf(__VA_ARGS__)
#endif

error_code_t msc_all_get_cid(struct msc_host *msc, uint32_t *cid);
error_code_t msc_select_card(struct msc_card *card);
error_code_t msc_get_csd(struct msc_card *card, uint32_t *csd);

static const unsigned int tran_exp[] = {
    10000,      100000,     1000000,    10000000,
    0,          0,          0,          0
};

static const unsigned char tran_mant[] = {
    0,  10, 12, 13, 15, 20, 25, 30,
    35, 40, 45, 50, 55, 60, 70, 80,
};

static const unsigned int tacc_exp[] = {
    1,  10, 100,    1000,   10000,  100000, 1000000,    10000000,
};

static const unsigned int tacc_mant[] = {
    0,  10, 12, 13, 15, 20, 25, 30,
    35, 40, 45, 50, 55, 60, 70, 80,
};

static const unsigned int sd_au_size[] = {
    0,                  SD_SIZE_16K / 512,   SD_SIZE_32K / 512, SD_SIZE_64K / 512,
    SD_SIZE_128K / 512, SD_SIZE_256K / 512,  SD_SIZE_512K / 512, SD_SIZE_1M / 512,
    SD_SIZE_2M / 512,   SD_SIZE_4M / 512,    SD_SIZE_8M / 512, (SD_SIZE_8M + SD_SIZE_4M) / 512,
    SD_SIZE_16M / 512,  (SD_SIZE_16M + SD_SIZE_8M) / 512, SD_SIZE_32M / 512, SD_SIZE_64M / 512,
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

#define ___constant_swab32(x)         ((uint32_t)(              \
    (((uint32_t)(x) & (uint32_t)0x000000ffUL) << 24) |          \
    (((uint32_t)(x) & (uint32_t)0x0000ff00UL) <<  8) |          \
    (((uint32_t)(x) & (uint32_t)0x00ff0000UL) >>  8) |          \
    (((uint32_t)(x) & (uint32_t)0xff000000UL) >> 24)))

static inline uint32_t be32_to_cpu(uint32_t val)
{
    return ___constant_swab32(val);
}
static uint32_t sd_get_host_max_current(struct msc_host *msc)
{
    uint32_t voltage = 1 << msc->min_voltage;
    uint32_t max_current;

    switch (voltage) {
    case MSC_VDD_165_195:
        max_current = msc->max_current_180;
        break;
    case MSC_VDD_29_30:
    case MSC_VDD_30_31:
        max_current = msc->max_current_300;
        break;
    case MSC_VDD_32_33:
    case MSC_VDD_33_34:
        max_current = msc->max_current_330;
        break;
    default:
        max_current = 0;
        break;
    }

    return max_current;
}

static error_code_t msc_app_cmd(struct msc_host *msc, struct msc_card *card)
{
    error_code_t status;
    struct msc_cmd cmd = {0};

    cmd.opcode = MSC_APP_CMD;
    cmd.retries = 0;

    if (card) {
        cmd.arg = card->rca << 16;
        cmd.resp_type = MSC_RSP_R1 | MSC_CMD_AC;
    } else {
        cmd.arg = 0;
        cmd.resp_type =  MSC_RSP_R1 | MSC_CMD_BCR;
    }

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    /* Check that card supported application commands */
    if (!(cmd.resp[0] & R1_APP_CMD))
        return IM_ERR_UNSUPPORTED;

    return IM_OK;
}

static error_code_t msc_send_app_cmd_data(struct msc_host *msc,
        struct msc_card *card, struct msc_cmd* cmd, struct msc_data* data,
        uint32_t retries)
{
    error_code_t status = IM_OK;
    uint32_t i;

    /*
     * 先发送APP_CMD,设备在接收到APP_CMD之后，Card设备设置APP_CMD标志，使用non standard version解析后续的命令
     * 当设备接收到non-ACMD命令后，Card设备清除APP_CMD标志.
     * 不使用retries重试单个CMD,需要按照设备接受的格式APP_CMD + CMD重试
     */
    for (i = 0; i <= retries; i++) {
        status = msc_app_cmd(msc, card);
        if (status != IM_OK)
            continue;

        cmd->retries = 0;
        status = msc_send_cmd_data(msc, cmd, data);
        if (status == IM_OK)
            break;
    }

    return status;
}

/*
 * SD operations
 */
static error_code_t msc_send_app_op_cond(struct msc_host *msc, uint32_t ocr,
                                         uint32_t *rocr)
{
    struct msc_cmd cmd = {0};
    error_code_t status = IM_OK;
    int i = 0;

    cmd.opcode = SD_APP_OP_COND;
    cmd.arg = ocr;
    cmd.resp_type = MSC_RSP_R3 | MSC_CMD_BCR;
    cmd.retries = 3;

    for (i=0; i<100; i++) {
        status = msc_send_app_cmd_data(msc, NULL, &cmd, NULL, cmd.retries);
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

static error_code_t msc_sd_send_if_cond(struct msc_host *msc, uint32_t ocr)
{
    struct msc_cmd cmd = {0};
    error_code_t status;
    const uint8_t test_pattern = 0xAA;
    uint8_t result_pattern;

    /*
     * To support SD 2.0 cards, we must always invoke SD_SEND_IF_COND
     * before SD_APP_OP_COND. This command will harmlessly fail for
     * SD 1.0 cards.
     */
    cmd.opcode      = SD_SEND_IF_COND;
    cmd.arg         = ((ocr & 0xFF8000) != 0) << 8 | test_pattern;
    cmd.resp_type   = MSC_RSP_R7;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    result_pattern = cmd.resp[0] & 0xFF;

    if (result_pattern != test_pattern)
        return IM_ERR_IO;

    return IM_OK;
}

static error_code_t msc_get_card_relative_addr(struct msc_host *msc,
                                               uint32_t *rca)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    cmd.opcode      = SD_SEND_RELATIVE_ADDR;
    cmd.arg         = 0;
    cmd.resp_type   = MSC_RSP_R6 | MSC_CMD_BCR;

    status = msc_send_cmd_data(msc, &cmd, NULL);
    if (status != IM_OK)
        return status;

    *rca = cmd.resp[0] >> 16;

    return IM_OK;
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
    printf("=================Device CSD Structure===========\n");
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

    printf("SD version              : %d\n",        csd->msca_vsn);
    printf("Device Command Class    : 0x%x\n",      csd->cmd_class);
    printf("Read Block Lenght       : %d Byte\n",   csd->rd_blk_len);
    printf("Write Block Lenght      : %d Byte\n",   csd->wr_blk_len);
    printf("Card Erase Group Size   : %d Bytes\n",  card->erase_size);
    printf("Max Freq                : %d MHz\n",    card->max_data_rate / 1000 / 1000);
    printf("Device Capacity         : %lld KBytes\n", card->card_capacity);
#endif

}

static void __msc_debug_dump_device_configure(struct msc_card *card)
{
#ifndef DEBUG_DEVICE_INFO
    (void)card;
#endif
#ifdef MSC_SD_DEBUG
    uint32_t max_rate = card->sw_caps.hs_max_dtr;
    uint32_t bus_mode = card->sw_caps.sd3_bus_mode;
    char *bus_mode_str;
    if (bus_mode & SD_MODE_HIGH_SPEED)
        bus_mode_str = "High-Speed";
    else if (bus_mode & SD_MODE_UHS_DDR50)
        bus_mode_str = "UHS-DDR50";
    else if (bus_mode & SD_MODE_UHS_SDR104)
        bus_mode_str = "UHS-SDR104";
    else if (bus_mode & SD_MODE_UHS_SDR50)
        bus_mode_str = "UHS-SDR50";
    else if (bus_mode & SD_MODE_UHS_SDR25)
        bus_mode_str = "UHS-SDR25";
    else if (bus_mode & SD_MODE_UHS_SDR12)
        bus_mode_str = "UHS-SDR12";
    else
        bus_mode_str = "bus mode unsupport";

    char *bus_width_str;
    if (card->host->bus_width == MSC_BUS_WIDTH_4)
        bus_width_str = "4";
    else if (card->host->bus_width == MSC_BUS_WIDTH_1)
        bus_width_str = "1";
    else
        bus_width_str = "unsupport";

    MSC_SD_DBG("%s: SD Card max rate=%dMHz, bus mode:%s, bus width:%s\n",
               card->host->name, max_rate / 1000000,
               bus_mode_str, bus_width_str);
#endif
}

static error_code_t msc_all_send_cid(struct msc_host *msc, uint32_t *cid)
{
    return msc_all_get_cid(msc, cid);
}

/*
 * Given a 128-bit response, decode to our card CSD structure.
 */
static error_code_t msc_sd_parse_csd(struct msc_card *card)
{
    struct msc_csd *csd = &card->csd;
    uint32_t *resp = card->raw_csd;
    uint32_t e, m;

    memset(csd, 0x00, sizeof(struct msc_csd));

    csd->structure = UNSTUFF_BITS(resp, 126, 2);
    switch (csd->structure) {
    case 0:
        m = UNSTUFF_BITS(resp, 115, 4);
        e = UNSTUFF_BITS(resp, 112, 3);
        csd->taac           = (tacc_exp[e] * tacc_mant[m] + 9) / 10;
        csd->nsac           = UNSTUFF_BITS(resp, 104, 8);

        m = UNSTUFF_BITS(resp, 99, 4);
        e = UNSTUFF_BITS(resp, 96, 3);
        csd->tran_speed     = tran_exp[e] * tran_mant[m];
        csd->cmd_class      = UNSTUFF_BITS(resp, 84, 12);

        csd->c_size         = UNSTUFF_BITS(resp, 62, 12);
        csd->c_size_mult    = UNSTUFF_BITS(resp, 47, 3);

        csd->rd_blk_len     = UNSTUFF_BITS(resp, 80, 4);
        csd->rd_blk_part    = UNSTUFF_BITS(resp, 79, 1);
        csd->wr_blk_misalign= UNSTUFF_BITS(resp, 78, 1);
        csd->rd_blk_misalign= UNSTUFF_BITS(resp, 77, 1);
        csd->dsr_imp        = UNSTUFF_BITS(resp, 76, 1);
        csd->r2w_factor     = UNSTUFF_BITS(resp, 26, 3);
        csd->wr_blk_len     = UNSTUFF_BITS(resp, 22, 4);
        csd->wr_blk_partial = UNSTUFF_BITS(resp, 21, 1);
        csd->w_protect      = 0;

        if (UNSTUFF_BITS(resp, 46, 1)) {
            card->erase_size = 1;
        } else if (csd->wr_blk_len >= 9) {
            card->erase_size = UNSTUFF_BITS(resp, 39, 7) + 1;
            card->erase_size <<= csd->wr_blk_len - 9;
        }


        /* Device Capacity */
        m = csd->c_size;
        e = csd->c_size_mult;
        card->card_capacity = (m + 1) << (e + 2);
        break;

    case 1:
        /*
         * SDHC/SDXC协议使用block-addressed,传递块设备地址的未验证，
         * 待设备验证
         */

        /* 设置block addressed标志，在块设备的读写接口中检查该标志 */
        msc_card_set_blockaddr(card);
        csd->taac           = 0; /* Unused */
        csd->nsac           = 0; /* Unused */

        m = UNSTUFF_BITS(resp, 99, 4);
        e = UNSTUFF_BITS(resp, 96, 3);
        csd->tran_speed     = tran_exp[e] * tran_mant[m];
        csd->cmd_class      = UNSTUFF_BITS(resp, 84, 12);

        csd->c_size         = UNSTUFF_BITS(resp, 48, 22);

        /* SDXC cards have a minimum C_SIZE of 0x00FFFF */
        if (csd->c_size >= 0xFFFF) {
            //msc_card_set_ext_capacity(card);
        }

        csd->rd_blk_len     = 9;
        csd->rd_blk_part    = 0;
        csd->wr_blk_misalign= 0;
        csd->rd_blk_misalign= 0;
        csd->r2w_factor     = 4; /* Unuse */
        csd->wr_blk_len     = 9;
        csd->wr_blk_partial = 0;

        card->erase_size = 1;

        /* Device Capacity */
        m = UNSTUFF_BITS(resp, 48, 22);
        card->card_capacity = (1 + m) << 10;
        break;

    default:
        printf("%s unrecognised CSD structure version %d\n", card->host->name, csd->structure);
        return IM_ERR_INVALID_PARAM;

    }

    /*
     * 重新调整 Read/Write Block单位(Byte)
     */
    csd->rd_blk_len = 1 << csd->rd_blk_len;
    csd->wr_blk_len = 1 << csd->wr_blk_len;

    /* Card infomation */
    card->tacc_ns = csd->taac;
    card->tacc_clks = csd->nsac * 100;

    card->max_data_rate = csd->tran_speed;

    card->card_blk_size = csd->rd_blk_len;
    card->card_capacity *= card->card_blk_size;
    card->card_capacity >>= 10; /* unit:KByte */
    if (card->card_blk_size != 0U &&
        ((uint64_t)card->erase_size * 512U) % card->card_blk_size == 0U) {
        card->erase_group_blocks = (uint32_t)(
            ((uint64_t)card->erase_size * 512U) / card->card_blk_size);
    }

    struct msc_cid *cid = &card->cid;
    printf("SD-Nand Device:%c%c%c%c%c%c:%lx Capacity %lld MB\n", cid->prod_name[0],
                                                    cid->prod_name[1],
                                                    cid->prod_name[2],
                                                    cid->prod_name[3],
                                                    cid->prod_name[4],
                                                    cid->prod_name[5],
                                                    (unsigned long)card->rca,
                                                    card->card_capacity / 1024);
    return IM_OK;
}

/*
 * Given the decoded CSD structure, decode the raw CID to our CID structure.
 */
static void msc_sd_decode_cid(struct msc_card *card)
{
    uint32_t *resp = card->raw_cid;
    struct msc_cid *cid = &card->cid;

    memset(cid, 0x00, sizeof(struct msc_cid));

    cid->manfid         = UNSTUFF_BITS(resp, 120, 8);
    cid->oemid          = UNSTUFF_BITS(resp, 104, 16);
    cid->prod_name[0]   = UNSTUFF_BITS(resp, 96, 8);
    cid->prod_name[1]   = UNSTUFF_BITS(resp, 88, 8);
    cid->prod_name[2]   = UNSTUFF_BITS(resp, 80, 8);
    cid->prod_name[3]   = UNSTUFF_BITS(resp, 72, 8);
    cid->prod_name[4]   = UNSTUFF_BITS(resp, 64, 8);
    cid->serial         = UNSTUFF_BITS(resp, 24, 32);
    cid->year           = UNSTUFF_BITS(resp, 12, 8);
    cid->month          = UNSTUFF_BITS(resp, 8, 4);

    cid->year += 2000;   /* SD Cards year offset */
}

/*
 * Given a 64-bit response, decode to our card SCR structure.
 */
static error_code_t msc_decode_scr(struct msc_card *card)
{
    struct sd_scr *scr = &card->scr;
    uint32_t scr_struct;
    uint32_t resp[4];

    resp[3] = card->raw_scr[1];
    resp[2] = card->raw_scr[0];

    scr_struct = UNSTUFF_BITS(resp, 60, 4);
    if (scr_struct != 0) {
        printf("%s unrecognised SCR structure version %lu\n",
               card->host->name, (unsigned long)scr_struct);
        return IM_ERR_INVALID_PARAM;
    }

    scr->sda_vsn = UNSTUFF_BITS(resp, 56, 4);
    scr->bus_widths = UNSTUFF_BITS(resp, 48, 4);
    if (scr->sda_vsn == SCR_SPEC_VER_2) {
        /* Check if Physical Layer Spec v3.0 is supported */
        scr->sda_spec3 = UNSTUFF_BITS(resp, 47, 1);
    }

    if (scr->sda_spec3)
        scr->cmds = UNSTUFF_BITS(resp, 32, 2);

    return IM_OK;
}

static error_code_t msc_sd_switch(struct msc_card *card, int mode, int group,
    uint8_t value, uint8_t *resp)
{
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};
    error_code_t status;

    mode = !!mode;
    value &= 0x0F;

    cmd.opcode      =  SD_SWITCH;
    cmd.arg         =  mode << 31 | 0x00FFFFFF;
    cmd.arg         &= ~(0xF << (group * 4));
    cmd.arg         |= value << (group * 4);
    cmd.resp_type   =  MSC_RSP_R1 | MSC_CMD_ADTC;

    data.blksz      = 64;
    data.blocks     = 1;
    data.flags      = MSC_DATA_READ;
    data.dest       = (char *)resp;

    status = msc_send_cmd_data(card->host, &cmd, &data);
    if (status != IM_OK) {
        printf("%s send sd switch command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return status;
    }

    return IM_OK;
}

error_code_t msc_app_set_bus_width(struct msc_card *card, int width)
{
    struct msc_cmd cmd = {0};
    error_code_t status;

    cmd.retries     = 3;
    cmd.opcode      = SD_APP_SET_BUS_WIDTH;
    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_AC;

    switch (width) {
    case MSC_BUS_WIDTH_1:
        cmd.arg     = SD_BUS_WIDTH_1;
        break;
    case MSC_BUS_WIDTH_4:
        cmd.arg     = SD_BUS_WIDTH_4;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    status = msc_send_app_cmd_data(card->host, card, &cmd, NULL, cmd.retries);
    if (status != IM_OK) {
        printf("%s: sd set bus width(%d) failed", card->host->name, width);
        return status;
    }

    return IM_OK;
}

static error_code_t msc_app_sd_status(struct msc_card *card, void *ssr)
{
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};
    error_code_t status;

    status = msc_app_cmd(card->host, card);
    if (status != IM_OK)
        return status;

    cmd.opcode      = SD_APP_SD_STATUS;
    cmd.arg         = 0;
    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_ADTC;

    data.blksz      = 64;
    data.blocks     = 1;
    data.flags      = MSC_DATA_READ;
    data.dest       = ssr;

    status = msc_send_cmd_data(card->host, &cmd, &data);
    if (status != IM_OK) {
        printf("%s send sd status command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        return status;
    }

    return IM_OK;
}

static error_code_t msc_app_send_scr(struct msc_card *card, uint32_t *scr)
{
    struct msc_cmd cmd = {0};
    struct msc_data data = {0};
    error_code_t status;
    void *data_buf;

    status = msc_app_cmd(card->host, card);
    if (status != IM_OK)
        return status;

    data_buf = malloc(sizeof(card->raw_scr));
    if (data_buf == NULL)
        return IM_ERR_NO_MEMORY;

    cmd.opcode      = SD_APP_SEND_SCR;
    cmd.arg         = 0;
    cmd.resp_type   = MSC_RSP_R1 | MSC_CMD_ADTC;

    data.blksz      = 8;
    data.blocks     = 1;
    data.flags      = MSC_DATA_READ;
    data.dest       = data_buf;

    status = msc_send_cmd_data(card->host, &cmd, &data);
    if (status != IM_OK) {
        printf("%s send scr command CMD%lu failed\n", __FUNCTION__,
               (unsigned long)cmd.opcode);
        free(data_buf);
        return status;
    }

    memcpy(scr, data_buf, sizeof(card->raw_scr));
    free(data_buf);

    scr[0] = be32_to_cpu(scr[0]);
    scr[1] = be32_to_cpu(scr[1]);

    return IM_OK;
}


static error_code_t msc_read_ssr(struct msc_card *card)
{
    uint32_t au, es, et, eo;
    error_code_t status;
    int i;
    uint32_t *ssr;

    if (!(card->csd.cmd_class & CCC_APP_SPEC)) {
        printf("%s: card lacks mandatory SD Status function\n", card->host->name);
        return IM_OK;
    }

    ssr = malloc(64);
    if (ssr == NULL)
        return IM_ERR_NO_MEMORY;

    status = msc_app_sd_status(card, ssr);
    if (status != IM_OK) {
        printf("%s: problem reading SD Status register\n", card->host->name);
        status = IM_OK;
        goto out;
    }

    for (i=0; i<16; i++)
        ssr[i] = be32_to_cpu(ssr[i]);

    /* decode SSR */
    au = UNSTUFF_BITS(ssr, 428 - 384, 4);
    if (au) {
        if (au <= 9 || card->scr.sda_spec3) {
            card->ssr.au = sd_au_size[au];
            es = UNSTUFF_BITS(ssr, 408 - 384, 16);
            et = UNSTUFF_BITS(ssr, 402 - 384, 6);
            if (es && et) {
                eo = UNSTUFF_BITS(ssr, 400 - 384, 2);
                card->ssr.erase_timeout = (et * 1000) / es;
                card->ssr.erase_offset = eo * 1000;
            }
        } else {
            printf("%s: SD Status: Invalid Allocation Unit size\n", card->host->name);
        }
    } /* end of if(au) ... */

out:
    free(ssr);
    return status;
}

/*
 * Fetches and decodes switch information
 */
static error_code_t msc_read_switch(struct msc_card *card)
{
    error_code_t status;
    uint8_t *switch_status;

    if (card->scr.sda_vsn < SCR_SPEC_VER_1)
        return IM_OK;

    if (!(card->csd.cmd_class & CCC_SWITCH)) {
        printf("%s: card lacks mandatory switch function; performance may suffer\n",
               card->host->name);
        return IM_OK;
    }

    switch_status = malloc(64);
    if (switch_status == NULL) {
        printf("%s: could not allocate a buffer for switch capabilities\n", card->host->name);
        return IM_ERR_NO_MEMORY;
    }

    /*
     * Find out the card's support bits with a mode 0 operation.
     * The argument does not matter, as the support bits do not
     * change with the arguments.
     */
    status = msc_sd_switch(card, 0, 0, 0, switch_status);
    if (status != IM_OK) {
        /*
         * If the host or the card can't do the switch, fail more gracefully.
         */
        if (status != IM_ERR_INVALID_PARAM && status != IM_ERR_UNSUPPORTED)
            goto out;

        printf("%s: problem reading Bus Speed modes\n", card->host->name);
        status = IM_OK;

        goto out;
    }

    if (switch_status[13] & SD_MODE_HIGH_SPEED)
        card->sw_caps.hs_max_dtr = HIGH_SPEED_MAX_DTR;

    if (card->scr.sda_spec3) {
        card->sw_caps.sd3_bus_mode = switch_status[13];
        /* Driver Strengths supported by the card */
        card->sw_caps.sd3_drv_type = switch_status[9];
    }

out:
    free(switch_status);

    return status;
}

static error_code_t sd_set_bus_speed_mode(struct msc_card *card,
                                          uint8_t *switch_status)
{
    error_code_t status;
    uint32_t timing = 0;

    switch (card->sd_bus_speed) {
    case UHS_SDR104_BUS_SPEED:
        timing = MSC_TIMING_UHS_SDR104;
        card->sw_caps.uhs_max_dtr = UHS_SDR104_MAX_DTR;
        break;
    case UHS_DDR50_BUS_SPEED:
        timing = MSC_TIMING_UHS_DDR50;
        card->sw_caps.uhs_max_dtr = UHS_DDR50_MAX_DTR;
        break;
    case UHS_SDR50_BUS_SPEED:
        timing = MSC_TIMING_UHS_SDR50;
        card->sw_caps.uhs_max_dtr = UHS_SDR50_MAX_DTR;
        break;
    case UHS_SDR25_BUS_SPEED:
        timing = MSC_TIMING_UHS_SDR25;
        card->sw_caps.uhs_max_dtr = UHS_SDR25_MAX_DTR;
        break;
    case UHS_SDR12_BUS_SPEED:
        timing = MSC_TIMING_UHS_SDR12;
        card->sw_caps.uhs_max_dtr = UHS_SDR12_MAX_DTR;
        break;
    default:
        return IM_OK;
    }

    status = msc_sd_switch(card, 1, 0, card->sd_bus_speed, switch_status);
    if (status != IM_OK)
        return status;

    if ((switch_status[16] & 0xF) != card->sd_bus_speed)
        printf("%s: Problem setting bus speed mode!\n", card->host->name);
    else {
        status = msc_set_timing(card->host, timing);
        if (status != IM_OK)
            return status;
        status = msc_set_clock(card->host, card->sw_caps.uhs_max_dtr);
        if (status != IM_OK)
            return status;
    }

    return IM_OK;
}

static const char *sd_uhs_bus_speed_name(uint32_t bus_speed)
{
    switch (bus_speed) {
    case UHS_SDR104_BUS_SPEED:
        return "sdr104";
    case UHS_DDR50_BUS_SPEED:
        return "ddr50";
    case UHS_SDR50_BUS_SPEED:
        return "sdr50";
    case UHS_SDR25_BUS_SPEED:
        return "sdr25";
    case UHS_SDR12_BUS_SPEED:
        return "sdr12";
    default:
        return "unknown";
    }
}

static error_code_t sd_set_current_limit(struct msc_card *card,
                                         uint8_t *switch_status)
{
    int current_limit = SD_SET_CURRENT_NO_CHANGE;
    error_code_t status;
    uint32_t max_current;

    /*
     * Current limit switch is only defined for SDR50, SDR104, and DDR50
     * bus speed modes. For other bus speed modes, we do not change the
     * current limit.
     */
    if ((card->sd_bus_speed != UHS_SDR50_BUS_SPEED) &&
        (card->sd_bus_speed != UHS_SDR104_BUS_SPEED) &&
        (card->sd_bus_speed != UHS_DDR50_BUS_SPEED) )
        return IM_OK;

    /*
     * Host has different current capabilities when operating at
     * different voltages, so find out its max current first.
     */
    max_current = sd_get_host_max_current(card->host);

    if (max_current >= 800)
        current_limit = SD_SET_CURRENT_LIMIT_800;
    else if (max_current >= 600)
        current_limit = SD_SET_CURRENT_LIMIT_600;
    else if (max_current >= 400)
        current_limit = SD_SET_CURRENT_LIMIT_400;
    else if (max_current >= 200)
        current_limit = SD_SET_CURRENT_LIMIT_200;

    if (current_limit != SD_SET_CURRENT_NO_CHANGE) {
        status = msc_sd_switch(card, 1, 3, current_limit, switch_status);
        if (status != IM_OK)
            return status;

        if (((switch_status[15] >> 4) & 0x0F) != current_limit)
            printf("%s: Problem setting current limit!\n", card->host->name);
    }

    return IM_OK;
}

static void sd_update_bus_speed_mode(struct msc_card *card)
{
    /*
     * If the host doesn't support any of the UHS-I modes, fallback on
     * default speed.
     */
    if (!msc_host_uhs(card->host)) {
        card->sd_bus_speed = 0;
        return ;
    }

    if ( (card->host->capacity & MSC_CAP_UHS_SDR104) &&
        (card->sw_caps.sd3_bus_mode & SD_MODE_UHS_SDR104)) {

            card->sd_bus_speed = UHS_SDR104_BUS_SPEED;
    } else if ( (card->host->capacity & MSC_CAP_UHS_DDR50) &&
        (card->sw_caps.sd3_bus_mode & SD_MODE_UHS_DDR50) ) {

            card->sd_bus_speed = UHS_DDR50_BUS_SPEED;
    } else if ( (card->host->capacity & (MSC_CAP_UHS_SDR104 | MSC_CAP_UHS_SDR50) ) &&
        (card->sw_caps.sd3_bus_mode & SD_MODE_UHS_SDR50) ) {

            card->sd_bus_speed = UHS_SDR50_BUS_SPEED;
    } else if ( (card->host->capacity & (MSC_CAP_UHS_SDR104 | MSC_CAP_UHS_SDR50 |
        MSC_CAP_UHS_SDR25) ) &&
        (card->sw_caps.sd3_bus_mode & SD_MODE_UHS_SDR25) ) {

            card->sd_bus_speed = UHS_SDR25_BUS_SPEED;
    } else if ( (card->host->capacity & (MSC_CAP_UHS_SDR104 | MSC_CAP_UHS_SDR50 |
        MSC_CAP_UHS_SDR25 | MSC_CAP_UHS_SDR12) ) &&
        (card->sw_caps.sd3_bus_mode & SD_MODE_UHS_SDR12) ) {

            card->sd_bus_speed = UHS_SDR12_BUS_SPEED;
    }
}

static uint32_t sd_uhs_bus_speed_mode_bit(uint32_t bus_speed)
{
    switch (bus_speed) {
    case UHS_SDR104_BUS_SPEED:
        return SD_MODE_UHS_SDR104;
    case UHS_DDR50_BUS_SPEED:
        return SD_MODE_UHS_DDR50;
    case UHS_SDR50_BUS_SPEED:
        return SD_MODE_UHS_SDR50;
    case UHS_SDR25_BUS_SPEED:
        return SD_MODE_UHS_SDR25;
    case UHS_SDR12_BUS_SPEED:
        return SD_MODE_UHS_SDR12;
    default:
        return 0U;
    }
}

error_code_t msc_sd_switch_uhs_bus_speed(struct msc_card *card,
                                         uint32_t bus_speed,
                                         uint32_t max_frequency_hz)
{
    uint8_t *switch_status;
    uint32_t mode_bit;
    uint32_t old_speed;
    uint32_t old_f_max;
    bool signaling_1v8;
    error_code_t status;

    if (card == NULL || card->host == NULL || card->host->drv == NULL)
        return IM_ERR_INVALID_PARAM;
    if (!msc_card_sd(card))
        return IM_ERR_UNSUPPORTED;
    if (max_frequency_hz == 0U)
        return IM_ERR_INVALID_PARAM;
    mode_bit = sd_uhs_bus_speed_mode_bit(bus_speed);
    if (mode_bit == 0U)
        return IM_ERR_INVALID_PARAM;
    status = hal_msc_1v8_signaling_get(card->host->drv, &signaling_1v8);
    if (status != IM_OK)
        return status;
    if (!signaling_1v8)
        return IM_ERR_UNSUPPORTED;
    if (!card->scr.sda_spec3 || !(card->csd.cmd_class & CCC_SWITCH))
        return IM_ERR_UNSUPPORTED;
    if ((card->sw_caps.sd3_bus_mode & mode_bit) == 0U) {
        if (bus_speed != UHS_DDR50_BUS_SPEED)
            return IM_ERR_UNSUPPORTED;
        printf("%s: DDR50 not advertised sd3_bus_mode=0x%02lx; "
               "trying CMD6 anyway\n",
               card->host->name,
               (unsigned long)card->sw_caps.sd3_bus_mode);
    }

    switch_status = malloc(64);
    if (switch_status == NULL) {
        printf("%s: could not allocate a buffer for UHS switch\n",
               card->host->name);
        return IM_ERR_NO_MEMORY;
    }

    old_speed = card->sd_bus_speed;
    old_f_max = card->host->f_max;
    card->sd_bus_speed = bus_speed;
    card->host->f_max = max_frequency_hz;

    status = sd_set_current_limit(card, switch_status);
    if (status != IM_OK)
        goto out;

    status = sd_set_bus_speed_mode(card, switch_status);
    if (status != IM_OK)
        goto out;
    if ((switch_status[16] & 0xF) != card->sd_bus_speed) {
        printf("%s: UHS bus speed mismatch request=%s(%u) selected=%u "
               "status16=0x%02x\n",
               card->host->name, sd_uhs_bus_speed_name(card->sd_bus_speed),
               (unsigned int)card->sd_bus_speed,
               (unsigned int)(switch_status[16] & 0xF), switch_status[16]);
        status = IM_ERR_IO;
        goto out;
    }

    if (card->host->timing == MSC_TIMING_UHS_SDR50 ||
        card->host->timing == MSC_TIMING_UHS_SDR104 ||
        card->host->timing == MSC_TIMING_UHS_DDR50) {
        status = msc_execute_tuning(card);
        if (status != IM_OK) {
            if (card->host->timing == MSC_TIMING_UHS_DDR50) {
                /*
                 * CMD19 is available in SD DDR50, but unlike SDR104 it is not
                 * mandatory.  Keep the configured DDR50 mode so the later data
                 * transfer test validates the real controller/card behavior.
                 */
                printf("%s: ddr50 tuning failed\n", card->host->name);
                status = IM_OK;
            } else if (card->host->timing == MSC_TIMING_UHS_SDR50) {
                printf("%s: sdr50 tuning failed\n", card->host->name);
            }
        }
    }

out:
    if (status != IM_OK) {
        card->sd_bus_speed = old_speed;
        card->host->f_max = old_f_max;
    }
    free(switch_status);
    return status;
}

/*
 * Test if the card supports high-speed mode and, if so, switch to it.
 */
error_code_t msc_sd_switch_hs(struct msc_card *card, bool *switched_out)
{
    error_code_t status;
    uint8_t *switch_status;

    if (card == NULL || switched_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *switched_out = false;

    if (card->scr.sda_vsn < SCR_SPEC_VER_1)
        return IM_OK;

    if (!(card->csd.cmd_class & CCC_SWITCH))
        return IM_OK;

    if (!(card->host->capacity & MSC_CAP_SD_HIGHSPEED)) {
        return msc_set_timing(card->host, MSC_TIMING_LEGACY);
    }

    if (card->sw_caps.hs_max_dtr == 0)
        return IM_OK;

    switch_status = malloc(64);
    if (switch_status == NULL) {
        printf("%s: could not allocate a buffer for switch capabilities\n", card->host->name);
        return IM_ERR_NO_MEMORY;
    }

    status = msc_sd_switch(card, 1, 0, 1, switch_status);
    if (status != IM_OK) {
        printf("%s: msc sd switch hs failed: %d\n", card->host->name,
               status);
        goto out;
    }

    if ((switch_status[16] & 0xF) != 1) {
        printf("%s: Problem switching card into high-speed mode!\n", card->host->name);
        status = IM_OK;
        goto out;
    }
    *switched_out = true;

out:
    free(switch_status);

    return status;
}

uint32_t msc_sd_get_max_clock(struct msc_card *card)
{
    uint32_t max_dtr = (uint32_t)-1;

    if (msc_card_hs(card->host)) {
        if (max_dtr > card->sw_caps.hs_max_dtr)
            max_dtr = card->sw_caps.hs_max_dtr;
    } else if (max_dtr > card->max_data_rate) {
        max_dtr = card->max_data_rate;
    }

    return max_dtr;
}

/*
 * UHS-I specific initialization procedure
 */
static error_code_t msc_sd_init_uhs_card(struct msc_card *card)
{
    error_code_t status = IM_OK;
    uint8_t *switch_status;

    if (!card->scr.sda_spec3)
        return IM_OK;

    if (!(card->csd.cmd_class & CCC_SWITCH))
        return IM_OK;

    switch_status = malloc(64);
    if (switch_status == NULL) {
        printf("%s: could not allocate a buffer for switch capabilities\n", card->host->name);
        return IM_ERR_NO_MEMORY;
    }

    /*
     * Set 4-bit bus width
     */
    if ((card->host->capacity & MSC_CAP_4_BIT_DATA) &&
        (card->scr.bus_widths & SD_SCR_BUS_WIDTH_4)) {

        status = msc_app_set_bus_width(card, MSC_BUS_WIDTH_4);
        if (status != IM_OK)
            goto out;

        status = msc_set_bus_width(card->host, MSC_BUS_WIDTH_4);
        if (status != IM_OK)
            goto out;
    }

    /*
     * Select the bus speed mode depending on host and card capability.
     */
    sd_update_bus_speed_mode(card);

    /*
     * Set the driver strength for the card(暂未实现)
     */

    /*
     * Set current limit for the card
     */
    status = sd_set_current_limit(card, switch_status);
    if (status != IM_OK)
        goto out;

    /*
     * Set bus speed mode of the card
     */
    status = sd_set_bus_speed_mode(card, switch_status);
    if (status != IM_OK)
        goto out;
    if ((switch_status[16] & 0xF) != card->sd_bus_speed) {
        printf("%s: Problem setting bus speed mode! request=%s(%u) selected=%u "
               "status16=0x%02x\n",
               card->host->name, sd_uhs_bus_speed_name(card->sd_bus_speed),
               (unsigned int)card->sd_bus_speed,
               (unsigned int)(switch_status[16] & 0xF), switch_status[16]);
        status = IM_ERR_IO;
        goto out;
    }

    /*
     * Tuning is mandatory for SDR104.  G32S10/PWK also runs CMD19 for DDR50
     * as an optional calibration step and continues if it fails.
     */
    if ((card->host->timing == MSC_TIMING_UHS_SDR50 ||
        card->host->timing == MSC_TIMING_UHS_DDR50 ||
        card->host->timing == MSC_TIMING_UHS_SDR104) ) {

        status = msc_execute_tuning(card);
        if (status != IM_OK &&
            card->host->timing == MSC_TIMING_UHS_DDR50) {
            printf("%s: ddr50 tuning failed\n", card->host->name);
            status = IM_OK;
        }
    }

out:
    free(switch_status);

    return status;
}

static error_code_t msc_sd_setup_card(struct msc_card *card)
{
    error_code_t status;

    /* Fetch SCR from card */
    status = msc_app_send_scr(card, card->raw_scr);
    if (status != IM_OK)
        return status;

    status = msc_decode_scr(card);
    if (status != IM_OK)
        return status;

    /*
     * Fetch and process SD Status register.
     */
    status = msc_read_ssr(card);
    if (status != IM_OK)
        return status;

    /*
     * Erase init depends on CSD and SSR
     * 设置可以擦除的块大小：设置为固定
     */
    //msc_init_erase(card);

    /*
     * Fetch switch information from card.
     */
    status = msc_read_switch(card);
    if (status != IM_OK)
        return status;

    return IM_OK;
}

static error_code_t msc_sd_get_cid(struct msc_host *msc, uint32_t ocr,
                                   uint32_t *cid, uint32_t *rocr)
{
    error_code_t status;
    int max_current;
    uint32_t pocr = ocr;
    int retries = 3;

try_again:
    if (!retries) {
        ocr &= ~SD_OCR_S18R;
        printf("%s Skipping voltage switch\n", msc->name);
    }

    /*
     * Since we're changing the OCR value, we seem to
     * need to tell some cards to go back to the idle
     * state.  We wait 1ms to give cards time to
     * respond.
     */
    status = msc_go_idle(msc);
    if (status != IM_OK)
        return status;

    /*
     * If SD_SEND_IF_COND indicates an SD 2.0
     * compliant card and we should set bit 30
     * of the ocr to indicate that we can handle
     * block-addressed SDHC cards.
     */
    status = msc_sd_send_if_cond(msc, ocr);
    if (status == IM_OK)
        ocr |= SD_OCR_CCS;

    /*
     * If the host supports one of UHS-I modes, request the card
     * to switch to 1.8V signaling level. If the card has failed
     * repeatedly to switch however, skip this.
     */
    if (retries && msc_host_uhs(msc))
        ocr |= SD_OCR_S18R;

    /*
     * If the host can supply more than 150mA at current voltage,
     * XPC should be set to 1.
     */
    max_current = sd_get_host_max_current(msc);
    if (max_current > 150)
        ocr |= SD_OCR_XPC;

    status = msc_send_app_op_cond(msc, ocr, rocr);
    if (status != IM_OK)
        return status;

    if (rocr &&  (*rocr & 0x41000000) == 0x41000000) {
        status = msc_set_signal_voltage(msc, MSC_SIGNAL_VOLTAGE_180, pocr);
        if (status == IM_ERR_NOT_READY) {
            retries--;
            goto try_again;
        } else if (status != IM_OK) {
            retries = 0;
            goto try_again;
        }
    }

    return msc_all_send_cid(msc, cid);
}

static error_code_t msc_sd_init_card(struct msc_host *msc, uint32_t ocr)
{
    error_code_t status;
    bool high_speed_enabled;
    uint32_t cid[4];
    uint32_t rocr = 0;
    struct msc_card *card;

    status = msc_sd_get_cid(msc, ocr, cid, &rocr);
    if (status != IM_OK) {
        printf("%s sd get cid failed\n", msc->name);
        return status;
    }

    card = malloc(sizeof(struct msc_card));
    if (card == NULL) {
        printf("malloc SD card failed.\n");
        status = IM_ERR_NO_MEMORY;
        goto err;
    }

    memset(card, 0x00, sizeof(struct msc_card));
    card->type = MSC_TYPE_SD;
    card->host = msc;
    memcpy(card->raw_cid, cid, sizeof(card->raw_cid));

    /*
     * For native busses: get card RCA and quit open drain mode.
     */
    status = msc_get_card_relative_addr(msc, &card->rca);
    if (status != IM_OK)
        goto err1;

    /*
     * Get Card CSD information from SD (Card-Specific Data)
     */
    status = msc_get_csd(card, card->raw_csd);
    if (status != IM_OK)
        goto err1;

    msc_sd_decode_cid(card);

    status = msc_sd_parse_csd(card);
    if (status != IM_OK)
        goto err1;

    /*
     * Select card, as all following commands rely on that.
     */
    status = msc_select_card(card);
    if (status != IM_OK)
        goto err1;

    status = msc_sd_setup_card(card);
    if (status != IM_OK)
        goto err1;

    __msc_debug_dump_device_info(card);
    /* Initialization sequence for UHS-I cards */
    if (rocr & SD_ROCR_S18A) {
        status = msc_sd_init_uhs_card(card);
        if (status != IM_OK)
            goto err1;

    } else {
        /*
         * Attempt to change to high-speed (if supported)
         */
        status = msc_sd_switch_hs(card, &high_speed_enabled);
        if (status != IM_OK)
            goto err1;
        if (high_speed_enabled) {
            status = msc_set_timing(card->host, MSC_TIMING_SD_HS);
            if (status != IM_OK)
                goto err1;
        }

        /*
         * Set bus speed.
         */
        status = msc_set_clock(card->host, msc_sd_get_max_clock(card));
        if (status != IM_OK)
            goto err1;

        /*
         * Switch to wider bus (if supported).
         */
        if ((card->host->capacity & MSC_CAP_4_BIT_DATA) &&
            (card->scr.bus_widths & SD_SCR_BUS_WIDTH_4)) {
            status = msc_app_set_bus_width(card, MSC_BUS_WIDTH_4);
            if (status != IM_OK)
                goto err1;

            status = msc_set_bus_width(card->host, MSC_BUS_WIDTH_4);
            if (status != IM_OK)
                goto err1;
        }
    }

    __msc_debug_dump_device_configure(card);

    /* card ops */
    card->ops = malloc(sizeof(struct msc_card_ops));
    if (card->ops == NULL) {
        printf("malloc sd card ops failed.\n");
        status = IM_ERR_NO_MEMORY;
        goto err2;
    }

    status = msc_card_block_set_ops(card->ops);
    if (status != IM_OK) {
        free(card->ops);
        card->ops = NULL;
        goto err2;
    }

    msc->card = card;

    return IM_OK;

err2:
err1:
    free(card);
err:
    return status;
}

error_code_t msc_attach_sd(struct msc_host *msc)
{
    error_code_t status;
    uint32_t ocr, rocr;

    status = msc_send_app_op_cond(msc, 0, &ocr);
    if (status != IM_OK)
        return status;

    /*
     * Can we support the voltage(s) of the card(s)?
     */
    status = msc_select_voltage(msc, ocr, &rocr);
    if (status != IM_OK)
        return status;

    /*
     * Detect and init the SD Card.
     */
    status = msc_sd_init_card(msc, rocr);
    if (status != IM_OK) {
        printf("SD Card init failed\n");
        return status;
    }

    printf("detect SD Successfully\n");

    return IM_OK;
}
