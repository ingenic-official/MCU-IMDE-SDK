#include "msc_card.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msc-emmc.h"
#include "msc-core.h"
#include "msc-sd.h"
#include "msc_attachment.h"
#include <drivers/g32s10/msc/hal_msc.h>
#include "msc_ctrl.h"

extern error_code_t msc_register_device(
    struct msc_attachment *device_config, struct msc_card **card_out);
extern error_code_t msc_unregister_device(
    struct msc_attachment *device_config);

struct msc_card_handle {
    struct msc_card *legacy;
    struct msc_attachment *attachment;
    uint32_t controller;
    error_code_t removal_reason;
    bool test_fixture;
    im_msc_card_info_t test_info;
    const msc_card_test_ops_t *test_ops;
    void *test_context;
};

static error_code_t card_ready(msc_card_t *card);

error_code_t msc_card_attach(uint32_t controller, void *attachment,
                             msc_card_t **card_out)
{
    struct msc_card *legacy;
    struct msc_card_handle *card;

    if (attachment == NULL || card_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *card_out = NULL;
    card = malloc(sizeof(*card));
    if (card == NULL)
        return IM_ERR_NO_MEMORY;
    memset(card, 0, sizeof(*card));
    error_code_t status = msc_register_device(attachment, &legacy);
    if (status != IM_OK) {
        free(card);
        return status;
    }
    card->legacy = legacy;
    card->attachment = attachment;
    card->controller = controller;
    card->removal_reason = IM_OK;
    *card_out = card;
    return IM_OK;
}

error_code_t msc_card_detach(msc_card_t *card)
{
    error_code_t status;

    if (card == NULL || card->legacy == NULL || card->attachment == NULL)
        return IM_ERR_INVALID_PARAM;
    status = msc_unregister_device(card->attachment);
    card->legacy = NULL;
    card->attachment = NULL;
    free(card);
    return status;
}

error_code_t msc_card_get_geometry(msc_card_t *card,
                                   im_storage_block_geometry_t *geometry_out)
{
    if (card == NULL || geometry_out == NULL)
        return IM_ERR_INVALID_PARAM;
    if (card->test_fixture) {
        geometry_out->logical_block_size = card->test_info.block_size;
        geometry_out->block_count = card->test_info.block_count;
        geometry_out->erase_granularity_blocks = 0U;
        geometry_out->flags = 0U;
        return geometry_out->logical_block_size == 0U ? IM_ERR_IO : IM_OK;
    }
    if (card->legacy == NULL)
        return IM_ERR_INVALID_PARAM;
    if (card->legacy->card_blk_size == 0U)
        return IM_ERR_IO;
    geometry_out->logical_block_size = card->legacy->card_blk_size;
    geometry_out->block_count = (card->legacy->card_capacity * 1024ULL) /
                                card->legacy->card_blk_size;
    if (msc_card_sd(card->legacy))
        geometry_out->erase_granularity_blocks =
            card->legacy->erase_group_blocks;
    else if (msc_card_emmc(card->legacy))
        geometry_out->erase_granularity_blocks =
            card->legacy->secure_trim_granularity_blocks;
    else
        geometry_out->erase_granularity_blocks = 0U;
    geometry_out->flags = 0U;
    return IM_OK;
}

error_code_t msc_card_info_get(msc_card_t *card,
                               im_msc_card_info_t *info_out)
{
    error_code_t status;

    if (card == NULL || info_out == NULL)
        return IM_ERR_INVALID_PARAM;
    status = card_ready(card);
    if (status != IM_OK)
        return status;
    if (card->test_fixture) {
        *info_out = card->test_info;
        return IM_OK;
    }
    switch (card->legacy->type) {
    case MSC_TYPE_EMMC:
        info_out->type = MSC_CARD_EMMC;
        break;
    case MSC_TYPE_SD:
        info_out->type = MSC_CARD_SD;
        break;
    case MSC_TYPE_SDIO:
        info_out->type = MSC_CARD_SDIO;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }
    info_out->block_size = card->legacy->card_blk_size;
    if (info_out->block_size == 0U)
        return IM_ERR_IO;
    info_out->block_count =
        (card->legacy->card_capacity * 1024ULL) / info_out->block_size;
    info_out->read_only = msc_card_readonly(card->legacy) != 0U;
    info_out->erased_byte_valid = msc_card_emmc(card->legacy) &&
        (card->legacy->sec_feature_support & EXT_CSD_SEC_ER_EN) != 0U;
    info_out->erased_byte = card->legacy->erased_mem_content != 0U ?
        0xffU : 0x00U;
    memcpy(info_out->raw_cid, card->legacy->raw_cid,
           sizeof(info_out->raw_cid));
    return IM_OK;
}

error_code_t msc_card_io_state_get(msc_card_t *card,
                                   im_msc_io_state_t *state_out)
{
    struct msc_host *host;
    bool signaling_1v8;
    uint32_t actual_frequency;
    error_code_t status;

    if (card == NULL || state_out == NULL)
        return IM_ERR_INVALID_PARAM;
    status = card_ready(card);
    if (status != IM_OK)
        return status;
    if (card->test_fixture || card->legacy == NULL ||
        card->legacy->host == NULL || card->legacy->host->drv == NULL)
        return IM_ERR_UNSUPPORTED;
    host = card->legacy->host;
    switch (host->timing) {
    case MSC_TIMING_LEGACY:
        state_out->speed_mode = IM_MSC_SPEED_LEGACY;
        break;
    case MSC_TIMING_EMMC_HS:
        state_out->speed_mode = IM_MSC_SPEED_EMMC_HS;
        break;
    case MSC_TIMING_SD_HS:
        state_out->speed_mode = IM_MSC_SPEED_SD_HS;
        break;
    case MSC_TIMING_UHS_SDR12:
        state_out->speed_mode = IM_MSC_SPEED_SD_SDR12;
        break;
    case MSC_TIMING_UHS_SDR25:
        state_out->speed_mode = IM_MSC_SPEED_SD_SDR25;
        break;
    case MSC_TIMING_UHS_SDR50:
        state_out->speed_mode = IM_MSC_SPEED_SD_SDR50;
        break;
    case MSC_TIMING_UHS_SDR104:
        state_out->speed_mode = IM_MSC_SPEED_SD_SDR104;
        break;
    case MSC_TIMING_UHS_DDR50:
        state_out->speed_mode = IM_MSC_SPEED_SD_DDR50;
        break;
    case MSC_TIMING_EMMC_DDR52:
        state_out->speed_mode = IM_MSC_SPEED_EMMC_DDR52;
        break;
    case MSC_TIMING_EMMC_HS200:
        state_out->speed_mode = IM_MSC_SPEED_EMMC_HS200;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }
    if (host->bus_width == MSC_BUS_WIDTH_1)
        state_out->bus_width = 1U;
    else if (host->bus_width == MSC_BUS_WIDTH_4)
        state_out->bus_width = 4U;
    else
        return IM_ERR_UNSUPPORTED;
    state_out->target_frequency_hz = host->clock;
    status = msc_ctrl_real_clk_get(host->index, &actual_frequency);
    if (status != IM_OK)
        return status;
    state_out->actual_frequency_hz = actual_frequency;
    status = hal_msc_1v8_signaling_get(host->drv, &signaling_1v8);
    if (status != IM_OK)
        return status;
    state_out->signal_voltage = signaling_1v8 ?
        IM_MSC_SIGNAL_VOLTAGE_1V8 : IM_MSC_SIGNAL_VOLTAGE_3V3;
    return IM_OK;
}

bool msc_card_mode_supported(msc_card_t *card,
                             im_msc_speed_mode_t speed_mode)
{
    uint8_t card_type;
    uint8_t sd_mode_bit;

    if (card == NULL || card->legacy == NULL)
        return false;
    if (msc_card_sd(card->legacy)) {
        if (speed_mode == IM_MSC_SPEED_LEGACY)
            return true;
        if (speed_mode == IM_MSC_SPEED_SD_HS)
            return card->legacy->sw_caps.hs_max_dtr != 0U;
        switch (speed_mode) {
        case IM_MSC_SPEED_SD_SDR12:
            sd_mode_bit = SD_MODE_UHS_SDR12;
            break;
        case IM_MSC_SPEED_SD_SDR25:
            sd_mode_bit = SD_MODE_UHS_SDR25;
            break;
        case IM_MSC_SPEED_SD_SDR50:
            sd_mode_bit = SD_MODE_UHS_SDR50;
            break;
        case IM_MSC_SPEED_SD_SDR104:
            sd_mode_bit = SD_MODE_UHS_SDR104;
            break;
        case IM_MSC_SPEED_SD_DDR50:
            sd_mode_bit = SD_MODE_UHS_DDR50;
            break;
        default:
            return false;
        }
        {
            bool supported =
                (card->legacy->sw_caps.sd3_bus_mode & sd_mode_bit) != 0U;

            if (!supported && speed_mode == IM_MSC_SPEED_SD_DDR50) {
                const char *name = card->legacy->host != NULL ?
                    card->legacy->host->name : "MSC";

                printf("%s: DDR50 capability check failed sd3_bus_mode=0x%02lx "
                       "need=0x%02x sda_spec3=%u hs_max=%lu\n",
                       name,
                       (unsigned long)card->legacy->sw_caps.sd3_bus_mode,
                       SD_MODE_UHS_DDR50, card->legacy->scr.sda_spec3,
                       (unsigned long)card->legacy->sw_caps.hs_max_dtr);
            }
            return supported;
        }
    }
    if (!msc_card_emmc(card->legacy))
        return false;
    card_type = card->legacy->card_type;
    if (speed_mode == IM_MSC_SPEED_LEGACY)
        return true;
    if (speed_mode == IM_MSC_SPEED_EMMC_HS)
        return (card_type & EXT_CSD_CARD_TYPE_HS) != 0U;
    if (speed_mode == IM_MSC_SPEED_EMMC_DDR52)
        return (card_type & EXT_CSD_CARD_TYPE_DDR_1_8V) != 0U;
    if (speed_mode == IM_MSC_SPEED_EMMC_HS200)
        return (card_type & EXT_CSD_CARD_TYPE_HS200_1_8V) != 0U;
    return false;
}

error_code_t msc_card_switch_sd_uhs(msc_card_t *card,
                                    im_msc_speed_mode_t speed_mode,
                                    uint32_t max_frequency_hz,
                                    uint8_t bus_width)
{
    uint32_t bus_speed;
    error_code_t status;

    if (card == NULL)
        return IM_ERR_INVALID_PARAM;
    status = card_ready(card);
    if (status != IM_OK)
        return status;
    if (card->test_fixture || card->legacy == NULL ||
        !msc_card_sd(card->legacy))
        return IM_ERR_UNSUPPORTED;
    if (bus_width != 4U)
        return IM_ERR_UNSUPPORTED;
    switch (speed_mode) {
    case IM_MSC_SPEED_SD_SDR12:
        bus_speed = UHS_SDR12_BUS_SPEED;
        break;
    case IM_MSC_SPEED_SD_SDR25:
        bus_speed = UHS_SDR25_BUS_SPEED;
        break;
    case IM_MSC_SPEED_SD_SDR50:
        bus_speed = UHS_SDR50_BUS_SPEED;
        break;
    case IM_MSC_SPEED_SD_SDR104:
        bus_speed = UHS_SDR104_BUS_SPEED;
        break;
    case IM_MSC_SPEED_SD_DDR50:
        bus_speed = UHS_DDR50_BUS_SPEED;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }
    return msc_sd_switch_uhs_bus_speed(card->legacy, bus_speed,
                                       max_frequency_hz);
}

error_code_t msc_card_sdio_function_get(
    msc_card_t *card, uint8_t function_number,
    struct sdio_func **function_out)
{
    error_code_t status;

    if (function_out == NULL || function_number == 0U)
        return IM_ERR_INVALID_PARAM;
    *function_out = NULL;
    status = card_ready(card);
    if (status != IM_OK)
        return status;
    if (card->test_fixture || !msc_card_sdio(card->legacy))
        return IM_ERR_UNSUPPORTED;
    if (function_number > card->legacy->sdio_funcs)
        return IM_ERR_NOT_FOUND;
    *function_out = card->legacy->sdio_func[function_number - 1U];
    return *function_out == NULL ? IM_ERR_NOT_FOUND : IM_OK;
}

static error_code_t card_ready(msc_card_t *card)
{
    if (card == NULL || (!card->test_fixture && card->legacy == NULL))
        return IM_ERR_NO_DEVICE;
    return card->removal_reason == IM_OK ? IM_OK : card->removal_reason;
}

error_code_t msc_card_read(msc_card_t *card, uint64_t lba,
                           void *buffer, uint32_t blocks,
                           uint32_t *completed_blocks_out)
{
    error_code_t ready = card_ready(card);
    if (completed_blocks_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    if (ready != IM_OK)
        return ready;
    if ((buffer == NULL && blocks != 0U) || lba > UINT32_MAX ||
        (card->test_fixture && (card->test_ops == NULL ||
                                card->test_ops->read == NULL)))
        return IM_ERR_INVALID_PARAM;
    if (card->test_fixture)
        return card->test_ops->read(card->test_context, lba, blocks, buffer,
                                    completed_blocks_out);
    if (card->legacy->ops == NULL || card->legacy->ops->read == NULL)
        return IM_ERR_INVALID_PARAM;
    return card->legacy->ops->read(card->legacy, (uint32_t)lba, blocks,
                                   buffer, completed_blocks_out);
}

error_code_t msc_card_write(msc_card_t *card, uint64_t lba,
                            const void *buffer, uint32_t blocks,
                            uint32_t *completed_blocks_out)
{
    error_code_t ready = card_ready(card);
    if (completed_blocks_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    if (ready != IM_OK)
        return ready;
    if ((buffer == NULL && blocks != 0U) || lba > UINT32_MAX ||
        (card->test_fixture && (card->test_ops == NULL ||
                                card->test_ops->write == NULL)))
        return IM_ERR_INVALID_PARAM;
    if (card->test_fixture)
        return card->test_ops->write(card->test_context, lba, blocks, buffer,
                                     completed_blocks_out);
    if (card->legacy->ops == NULL || card->legacy->ops->write == NULL)
        return IM_ERR_INVALID_PARAM;
    return card->legacy->ops->write(card->legacy, (uint32_t)lba, blocks,
                                    buffer, completed_blocks_out);
}

error_code_t msc_card_erase(msc_card_t *card, uint64_t lba,
                            uint32_t blocks)
{
    error_code_t ready = card_ready(card);
    if (ready != IM_OK)
        return ready;
    if (lba > UINT32_MAX ||
        (card->test_fixture && (card->test_ops == NULL ||
                                card->test_ops->erase == NULL)))
        return IM_ERR_INVALID_PARAM;
    if (card->test_fixture)
        return card->test_ops->erase(card->test_context, lba, blocks);
    if (card->legacy->ops == NULL || card->legacy->ops->erase == NULL)
        return IM_ERR_INVALID_PARAM;
    {
        return card->legacy->ops->erase(card->legacy, (uint32_t)lba,
                                        blocks);
    }
}

error_code_t msc_card_cancel(msc_card_t *card, error_code_t reason)
{
    if (card == NULL || card->legacy == NULL)
        return IM_ERR_NO_DEVICE;
    if (reason != IM_ERR_TIMEOUT && reason != IM_ERR_NO_DEVICE)
        return IM_ERR_INVALID_PARAM;
    card->removal_reason = reason;
    (void)msc_ctrl_cancel(card->controller, reason);
    return IM_OK;
}

error_code_t msc_card_test_create(const im_msc_card_info_t *info,
                                  const msc_card_test_ops_t *ops,
                                  void *context, msc_card_t **card_out)
{
    msc_card_t *card;

    if (info == NULL || ops == NULL || card_out == NULL ||
        info->block_size == 0U || info->block_count == 0U)
        return IM_ERR_INVALID_PARAM;
    *card_out = NULL;
    card = malloc(sizeof(*card));
    if (card == NULL)
        return IM_ERR_NO_MEMORY;
    memset(card, 0, sizeof(*card));
    card->test_fixture = true;
    card->test_info = *info;
    card->test_ops = ops;
    card->test_context = context;
    card->removal_reason = IM_OK;
    *card_out = card;
    return IM_OK;
}

error_code_t msc_card_test_info_set(msc_card_t *card,
                                    const im_msc_card_info_t *info)
{
    if (card == NULL || info == NULL || !card->test_fixture ||
        info->block_size == 0U || info->block_count == 0U)
        return IM_ERR_INVALID_PARAM;
    card->test_info = *info;
    return IM_OK;
}

void msc_card_test_destroy(msc_card_t *card)
{
    if (card != NULL && card->test_fixture)
        free(card);
}
