#include "im_sfc_nor.h"

#include <string.h>

#include "im_cache.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

static error_code_t im_sfc_nor_state_check(im_sfc_nor_t *nor)
{
    if (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (nor->state == IM_SFC_NOR_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (nor->state != IM_SFC_NOR_STATE_READY) {
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

static void im_sfc_nor_state_sync(im_sfc_nor_t *nor)
{
    if (nor->sfc.state == IM_SFC_STATE_ERROR) {
        nor->state = IM_SFC_NOR_STATE_ERROR;
    } else if (nor->sfc.state == IM_SFC_STATE_XIP) {
        nor->state = IM_SFC_NOR_STATE_XIP;
    } else {
        nor->state = IM_SFC_NOR_STATE_READY;
    }
}

static void im_sfc_nor_phase_from_cmd(hal_sfc_phase_config_t *phase,
                                      const im_sfc_nor_cmd_info_t *cmd_info,
                                      bool data_enabled)
{
    *phase = (hal_sfc_phase_config_t){0};
    phase->command_enabled = true;
    phase->address_width = cmd_info->address_bytes;
    phase->dummy_cycles = cmd_info->dummy_bytes;
    phase->data_enabled = data_enabled;
    phase->command = cmd_info->command;
    phase->transfer_mode = (hal_sfc_transfer_mode_t)cmd_info->transfer_mode;
}

static void im_sfc_nor_phase_from_status(hal_sfc_phase_config_t *phase,
                                         const im_sfc_nor_st_info_t *st_info,
                                         bool data_enabled,
                                         bool poll_enabled)
{
    *phase = (hal_sfc_phase_config_t){0};
    phase->command_enabled = true;
    phase->address_width = 0U;
    phase->dummy_cycles = st_info->dummy;
    phase->data_enabled = data_enabled;
    phase->poll_enabled = poll_enabled;
    phase->command = st_info->command;
    phase->transfer_mode = HAL_SFC_TRANSFER_STANDARD_SPI;
}

static bool im_sfc_nor_cmd_info_is_unsupported(const im_sfc_nor_cmd_info_t *cmd_info)
{
    return (cmd_info != NULL) && (cmd_info->command == 0xFFFFU);
}

static bool im_sfc_nor_st_info_is_unsupported(const im_sfc_nor_st_info_t *st_info)
{
    return (st_info != NULL) && (st_info->command == 0xFFFFU);
}

/** One CDT build recipe row: command row or hardware-polling status row. */
typedef struct {
    uint8_t entry_index;                     /**< CDT slot to program. */
    const im_sfc_nor_cmd_info_t *cmd_info;  /**< Command row source; NULL selects the status row below. */
    const im_sfc_nor_st_info_t *st_info;    /**< Status row source; used only when cmd_info is NULL. */
    bool link_next;                          /**< Continue with the next CDT entry. */
    hal_sfc_cdt_address_kind_t address_kind; /**< Flash address operand. */
    bool data_enabled;                       /**< Enable the data component. */
    bool poll_enabled;                       /**< Enable hardware status polling; meaningful for status rows. */
} im_sfc_nor_cdt_recipe_t;

static void im_sfc_nor_cdt_entry_build(hal_sfc_cdt_entry_config_t *entry,
                                       const im_sfc_nor_cdt_recipe_t *recipe,
                                       const hal_sfc_phase_config_t *phase,
                                       uint32_t status_expect,
                                       uint32_t status_mask)
{
    *entry = (hal_sfc_cdt_entry_config_t){0};
    entry->link_next = recipe->link_next;
    entry->address_kind = recipe->address_kind;
    entry->phase = *phase;
    entry->status_expect = status_expect;
    entry->status_mask = status_mask;
}

static error_code_t im_sfc_nor_cdt_recipes_apply(im_sfc_t *sfc,
                                                 const im_sfc_nor_cdt_recipe_t *recipes,
                                                 uint32_t recipe_count)
{
    hal_sfc_cdt_entry_config_t entry;
    hal_sfc_phase_config_t phase;
    uint32_t status_expect;
    uint32_t status_mask;
    uint32_t index;
    error_code_t ret;

    for (index = 0U; index < recipe_count; index++) {
        status_expect = 0U;
        status_mask = 0U;

        if (recipes[index].cmd_info != NULL) {
            if (im_sfc_nor_cmd_info_is_unsupported(recipes[index].cmd_info)) {
                continue;
            }

            im_sfc_nor_phase_from_cmd(&phase,
                                      recipes[index].cmd_info,
                                      recipes[index].data_enabled);
        } else if (recipes[index].st_info != NULL) {
            if (im_sfc_nor_st_info_is_unsupported(recipes[index].st_info)) {
                continue;
            }

            im_sfc_nor_phase_from_status(&phase,
                                         recipes[index].st_info,
                                         recipes[index].data_enabled,
                                         recipes[index].poll_enabled);
            status_expect = (uint32_t)recipes[index].st_info->value <<
                            recipes[index].st_info->bit_shift;
            status_mask = (uint32_t)recipes[index].st_info->mask <<
                          recipes[index].st_info->bit_shift;
        } else {
            return IM_ERR_INVALID_PARAM;
        }

        im_sfc_nor_cdt_entry_build(&entry, &recipes[index], &phase, status_expect, status_mask);
        ret = im_sfc_cdt_entry_config(sfc, recipes[index].entry_index, &entry);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t im_sfc_nor_cdt_default_build(im_sfc_t *sfc)
{
    const im_sfc_nor_cmd_info_t reset_enable = {
        IM_SFC_NOR_CMD_RESET_ENABLE, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t reset = {
        IM_SFC_NOR_CMD_RESET, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t read_id = {
        IM_SFC_NOR_CMD_READ_ID, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t get_status = {
        IM_SFC_NOR_CMD_READ_STATUS, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t get_status_1 = {
        IM_SFC_NOR_CMD_READ_STATUS_1, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t get_status_2 = {
        IM_SFC_NOR_CMD_READ_STATUS_2, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t read_standard = {
        IM_SFC_NOR_CMD_READ_DEFAULT, 0U, IM_SFC_NOR_DEFAULT_ADDRESS_BYTES, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    /* 槽位 | 命令 | 状态 | 连下条 | 地址方式 | 数据 | poll */
    const im_sfc_nor_cdt_recipe_t recipes[] = {
        { IM_SFC_NOR_CDT_RESET_ENABLE,  &reset_enable,  NULL, true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_RESET,         &reset,         NULL, false, HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_READ_ID,       &read_id,       NULL, false, HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
        { IM_SFC_NOR_CDT_GET_STATUS,    &get_status,    NULL, false, HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
        { IM_SFC_NOR_CDT_GET_STATUS_1,  &get_status_1,  NULL, false, HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
        { IM_SFC_NOR_CDT_GET_STATUS_2,  &get_status_2,  NULL, false, HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
        { IM_SFC_NOR_CDT_READ_STANDARD, &read_standard, NULL, false, HAL_SFC_CDT_ADDRESS_ROW,    true,  false },
    };

    return im_sfc_nor_cdt_recipes_apply(sfc, recipes, IM_ARRAY_SIZE(recipes));
}

static error_code_t im_sfc_nor_cdt_full_build(im_sfc_t *sfc,
                                              const im_sfc_nor_flash_info_t *flash_info)
{
    const im_sfc_nor_cmd_info_t chip_erase = {
        flash_info->chip_erase_cmd, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t die_select = {
        IM_SFC_NOR_CMD_DIE_SELECT, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    const im_sfc_nor_cmd_info_t read_active_die_id = {
        IM_SFC_NOR_CMD_READ_DIE_ID, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI,
    };
    /* 槽位 | 命令 | 状态 | 连下条 | 地址方式 | 数据 | poll */
    const im_sfc_nor_cdt_recipe_t recipes[] = {
        { IM_SFC_NOR_CDT_READ_STANDARD,           &flash_info->read_standard,  NULL,              false, HAL_SFC_CDT_ADDRESS_ROW,    true,  false },
        { IM_SFC_NOR_CDT_READ_QUAD,               &flash_info->read_quad,      NULL,              false, HAL_SFC_CDT_ADDRESS_ROW,    true,  false },
        { IM_SFC_NOR_CDT_WRITE_STANDARD_ENABLE,   &flash_info->write_enable,   NULL,              true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_WRITE_STANDARD,          &flash_info->write_standard, NULL,              true,  HAL_SFC_CDT_ADDRESS_ROW,    true,  false },
        { IM_SFC_NOR_CDT_WRITE_STANDARD_FINISH,   NULL,                        &flash_info->busy, false, HAL_SFC_CDT_ADDRESS_COLUMN, false, true  },
        { IM_SFC_NOR_CDT_WRITE_QUAD_ENABLE,       &flash_info->write_enable,   NULL,              true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_WRITE_QUAD,              &flash_info->write_quad,     NULL,              true,  HAL_SFC_CDT_ADDRESS_ROW,    true,  false },
        { IM_SFC_NOR_CDT_WRITE_QUAD_FINISH,       NULL,                        &flash_info->busy, false, HAL_SFC_CDT_ADDRESS_COLUMN, false, true  },
        { IM_SFC_NOR_CDT_ERASE_WRITE_ENABLE,      &flash_info->write_enable,   NULL,              true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_ERASE,                   &flash_info->sector_erase,   NULL,              true,  HAL_SFC_CDT_ADDRESS_ROW,    false, false },
        { IM_SFC_NOR_CDT_ERASE_FINISH,            NULL,                        &flash_info->busy, false, HAL_SFC_CDT_ADDRESS_COLUMN, false, true  },
        { IM_SFC_NOR_CDT_WRITE_ENABLE,            &flash_info->write_enable,   NULL,              false, HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_EN_4BYTE,                &flash_info->enter_4byte,    NULL,              false, HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_CHIP_ERASE_WRITE_ENABLE, &flash_info->write_enable,   NULL,              true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_CHIP_ERASE,              &chip_erase,                 NULL,              true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_CHIP_ERASE_FINISH,       NULL,                        &flash_info->busy, false, HAL_SFC_CDT_ADDRESS_COLUMN, false, true  },
        { IM_SFC_NOR_CDT_DIE_SELECT,              &die_select,                 NULL,              false, HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
        { IM_SFC_NOR_CDT_READ_ACTIVE_DIE_ID,      &read_active_die_id,         NULL,              false, HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
    };
    /* 槽位 | 命令 | 状态 | 连下条 | 地址方式 | 数据 | poll */
    const im_sfc_nor_cdt_recipe_t quad_recipes[] = {
        { IM_SFC_NOR_CDT_QUAD_SET_ENABLE, &flash_info->write_enable, NULL,                  true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, false },
        { IM_SFC_NOR_CDT_QUAD_SET,        NULL,                      &flash_info->quad_set, true,  HAL_SFC_CDT_ADDRESS_COLUMN, true,  false },
        { IM_SFC_NOR_CDT_QUAD_FINISH,     NULL,                      &flash_info->busy,     true,  HAL_SFC_CDT_ADDRESS_COLUMN, false, true  },
        { IM_SFC_NOR_CDT_QUAD_GET,        NULL,                      &flash_info->quad_get, false, HAL_SFC_CDT_ADDRESS_COLUMN, false, true  },
    };
    error_code_t ret;

    ret = im_sfc_nor_cdt_recipes_apply(sfc, recipes, IM_ARRAY_SIZE(recipes));
    if (ret != IM_OK) {
        return ret;
    }

    if (flash_info->quad_ops_mode != 0U) {
        ret = im_sfc_nor_cdt_recipes_apply(sfc,
                                           quad_recipes,
                                           IM_ARRAY_SIZE(quad_recipes));
    }

    return ret;
}

static error_code_t im_sfc_nor_cdt_command(im_sfc_t *sfc,
                                           uint8_t command_index,
                                           bool data_enabled,
                                           hal_sfc_direction_t direction,
                                           uint32_t row_address,
                                           uint32_t transfer_length,
                                           uint8_t *buffer,
                                           hal_sfc_operation_mode_t operation_mode,
                                           uint32_t timeout_ms)
{
    im_sfc_cdt_transfer_t transfer;

    transfer = (im_sfc_cdt_transfer_t){0};
    transfer.execution.command_index = command_index;
    transfer.execution.data_enabled = data_enabled;
    transfer.execution.direction = direction;
    transfer.execution.column_address = 0U;
    transfer.execution.row_address = row_address;
    transfer.execution.data_transfer.operation_mode = operation_mode;
    transfer.execution.data_transfer.transfer_length = transfer_length;
    if (data_enabled) {
        if (direction == HAL_SFC_DIRECTION_READ) {
            transfer.buffers.rx_buffer = buffer;
        } else {
            transfer.buffers.tx_buffer = buffer;
        }
    }

    return im_sfc_cdt_transfer(sfc, &transfer, timeout_ms);
}

/* A NOR row address is a plain byte address, so a chunk only advances it. */
static error_code_t im_sfc_nor_cdt_bounce(im_sfc_t *sfc,
                                          uint8_t command_index,
                                          hal_sfc_direction_t direction,
                                          uint32_t row_address,
                                          uint32_t transfer_length,
                                          uint8_t *buffer,
                                          uint32_t timeout_ms)
{
    uint32_t offset = 0U;
    uint32_t chunk;
    error_code_t ret;

    if ((sfc->dma_bounce == NULL) || (sfc->dma_bounce_size == 0U)) {
        return IM_ERR_INVALID_STATE;
    }
    /* One write must reach the Flash as a single program: a second pass would run
     * the CDT program entry again on the same page. */
    if ((direction == HAL_SFC_DIRECTION_WRITE) &&
        (transfer_length > sfc->dma_bounce_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    while (offset < transfer_length) {
        chunk = transfer_length - offset;
        if (chunk > sfc->dma_bounce_size) {
            chunk = sfc->dma_bounce_size;
        }
        if (direction == HAL_SFC_DIRECTION_WRITE) {
            memcpy(sfc->dma_bounce, &buffer[offset], chunk);
        }
        ret = im_sfc_nor_cdt_command(sfc,
                                     command_index,
                                     true,
                                     direction,
                                     row_address + offset,
                                     chunk,
                                     sfc->dma_bounce,
                                     HAL_SFC_OPERATION_DMA,
                                     timeout_ms);
        if (ret != IM_OK) {
            return ret;
        }
        if (direction == HAL_SFC_DIRECTION_READ) {
            memcpy(&buffer[offset], sfc->dma_bounce, chunk);
        }
        offset += chunk;
    }

    return IM_OK;
}

/* Data-phase entry: picks the data path and bounces unaligned DMA buffers. */
static error_code_t im_sfc_nor_cdt_data_command(im_sfc_t *sfc,
                                                uint8_t command_index,
                                                hal_sfc_direction_t direction,
                                                uint32_t row_address,
                                                uint32_t transfer_length,
                                                uint8_t *buffer,
                                                uint32_t timeout_ms)
{
    hal_sfc_operation_mode_t operation_mode = im_sfc_data_path_select(transfer_length);

    if ((operation_mode == HAL_SFC_OPERATION_DMA) &&
        !im_sfc_dma_buffer_alignment_is_valid(buffer, transfer_length)) {
        return im_sfc_nor_cdt_bounce(sfc,
                                     command_index,
                                     direction,
                                     row_address,
                                     transfer_length,
                                     buffer,
                                     timeout_ms);
    }

    return im_sfc_nor_cdt_command(sfc,
                                  command_index, 
                                  true, 
                                  direction,
                                  row_address,
                                  transfer_length, 
                                  buffer,
                                  operation_mode, 
                                  timeout_ms);
}

static error_code_t im_sfc_nor_flash_reset(im_sfc_t *sfc)
{
    error_code_t ret;

    ret = im_sfc_nor_cdt_command(sfc,
                                 IM_SFC_NOR_CDT_RESET_ENABLE,
                                 false,
                                 HAL_SFC_DIRECTION_READ,
                                 0U,
                                 0U,
                                 NULL,
                                 HAL_SFC_OPERATION_CPU,
                                 0U);
    if (ret == IM_OK) {
        sys_time_delay_us(100U);
    }

    return ret;
}

static error_code_t im_sfc_nor_read_chip_id(im_sfc_t *sfc, uint32_t *chip_id_out)
{
    uint8_t chip_id[3] = {0U};
    error_code_t ret;

    ret = im_sfc_nor_cdt_command(sfc,
                                 IM_SFC_NOR_CDT_READ_ID,
                                 true,
                                 HAL_SFC_DIRECTION_READ,
                                 0U,
                                 (uint32_t)sizeof(chip_id),
                                 chip_id,
                                 HAL_SFC_OPERATION_CPU,
                                 0U);
    if (ret != IM_OK) {
        return ret;
    }

    *chip_id_out = ((uint32_t)chip_id[0] << 16) |
                   ((uint32_t)chip_id[1] << 8) |
                   (uint32_t)chip_id[2];

    return IM_OK;
}

static error_code_t im_sfc_nor_flash_read(im_sfc_t *sfc,
                                          uint32_t address,
                                          uint32_t length,
                                          uint8_t *buffer)
{
    return im_sfc_nor_cdt_command(sfc,
                                  IM_SFC_NOR_CDT_READ_STANDARD,
                                  true,
                                  HAL_SFC_DIRECTION_READ,
                                  address,
                                  length,
                                  buffer,
                                  HAL_SFC_OPERATION_CPU,
                                  0U);
}

static error_code_t im_sfc_nor_clock_switch(im_sfc_nor_t *nor,
                                            uint32_t clock_rate_hz,
                                            uint8_t sample_delay,
                                            uint32_t *actual_hz_out)
{
    im_sfc_clock_timing_t timing;
    uint32_t max_hz;
    uint32_t rate_hz;

    max_hz = nor->quad_supported ? IM_SFC_CLOCK_MAX_QUAD_HZ : IM_SFC_CLOCK_MAX_STANDARD_HZ;
    rate_hz = (clock_rate_hz > max_hz) ? max_hz : clock_rate_hz;

    timing.hold_ns = nor->flash_info.t_chsh;
    timing.setup_ns = nor->flash_info.t_slch;
    timing.deselect_ns = (nor->flash_info.t_shsl_read > nor->flash_info.t_shsl_write) ?
                         nor->flash_info.t_shsl_read : nor->flash_info.t_shsl_write;
    timing.sample_delay = sample_delay;

    return im_sfc_clock_config(&nor->sfc, rate_hz, &timing, actual_hz_out);
}

error_code_t im_sfc_nor_clock_config(im_sfc_nor_t *nor,
                                     uint32_t clock_rate_hz,
                                     uint8_t sample_delay,
                                     uint32_t *actual_hz_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);

    if (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }

    if (os_mutex_try_lock(&nor->lock) == 0) {
        return IM_ERR_BUSY;
    }
    ret = im_sfc_nor_state_check(nor);
    if (ret == IM_OK) {
        nor->state = IM_SFC_NOR_STATE_BUSY;
        ret = im_sfc_nor_clock_switch(nor, clock_rate_hz, sample_delay, actual_hz_out);
        im_sfc_nor_state_sync(nor);
    }
    os_mutex_unlock(&nor->lock);

    return ret;
}

static error_code_t im_sfc_nor_quad_mode_enter(im_sfc_t *sfc, im_sfc_nor_t *nor)
{
    const im_sfc_nor_flash_info_t *flash_info = &nor->flash_info;
    uint32_t data;
    error_code_t ret;

    if (flash_info->quad_ops_mode == 0U) {
        nor->quad_enabled = true;

        return IM_OK;
    } else if (flash_info->quad_ops_mode != 1U) {
        return IM_OK;
    }

    if (im_sfc_nor_cmd_info_is_unsupported(&flash_info->write_enable) ||
        im_sfc_nor_st_info_is_unsupported(&flash_info->quad_set)) {
        IM_LOGE("sfc nor: quad entry commands are not configured");
        return IM_ERR_UNSUPPORTED;
    }

    data = ((uint32_t)flash_info->quad_set.value & flash_info->quad_set.mask) <<
           flash_info->quad_set.bit_shift;
    ret = im_sfc_nor_cdt_command(sfc,
                                 IM_SFC_NOR_CDT_QUAD_SET_ENABLE,
                                 true,
                                 HAL_SFC_DIRECTION_WRITE,
                                 0U,
                                 flash_info->quad_set.length,
                                 (uint8_t *)&data,
                                 HAL_SFC_OPERATION_CPU,
                                 0U);
    if (ret != IM_OK) {
        return ret;
    }

    nor->quad_enabled = true;

    return IM_OK;
}

static error_code_t im_sfc_nor_4byte_mode_enter(im_sfc_t *sfc, im_sfc_nor_t *nor)
{
    const im_sfc_nor_flash_info_t *flash_info = &nor->flash_info;
    error_code_t ret;

    if (flash_info->chip_size <= IM_SFC_NOR_SIZE_16M) {
        nor->address_4byte = false;

        return IM_OK;
    }

    if (flash_info->addr_ops_mode == 0U) {
        if (im_sfc_nor_cmd_info_is_unsupported(&flash_info->enter_4byte)) {
            IM_LOGE("sfc nor: enter_4byte command is not configured");
            return IM_ERR_UNSUPPORTED;
        }

        ret = im_sfc_nor_cdt_command(sfc,
                                     IM_SFC_NOR_CDT_EN_4BYTE,
                                     false,
                                     HAL_SFC_DIRECTION_READ,
                                     0U,
                                     0U,
                                     NULL,
                                     HAL_SFC_OPERATION_CPU,
                                     0U);
    } else if (flash_info->addr_ops_mode == 1U) {
        if (im_sfc_nor_cmd_info_is_unsupported(&flash_info->enter_4byte) ||
            im_sfc_nor_cmd_info_is_unsupported(&flash_info->write_enable)) {
            IM_LOGE("sfc nor: 4-byte entry commands are not configured");
            return IM_ERR_UNSUPPORTED;
        }

        ret = im_sfc_nor_cdt_command(sfc,
                                     IM_SFC_NOR_CDT_WRITE_ENABLE,
                                     false,
                                     HAL_SFC_DIRECTION_READ,
                                     0U,
                                     0U,
                                     NULL,
                                     HAL_SFC_OPERATION_CPU,
                                     0U);
        if (ret != IM_OK) {
            return ret;
        }

        ret = im_sfc_nor_cdt_command(sfc,
                                     IM_SFC_NOR_CDT_EN_4BYTE,
                                     false,
                                     HAL_SFC_DIRECTION_READ,
                                     0U,
                                     0U,
                                     NULL,
                                     HAL_SFC_OPERATION_CPU,
                                     0U);
    } else {
        nor->address_4byte = false;

        return IM_OK;
    }

    if (ret == IM_OK) {
        nor->address_4byte = true;
    }

    return ret;
}

error_code_t im_sfc_nor_config_default(im_sfc_nor_config_t *config_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(config_out != NULL);

    ret = im_sfc_config_default(&config_out->sfc_config);
    if (ret != IM_OK) {
        return ret;
    }

    config_out->clock_rate_hz = IM_SFC_NOR_DEFAULT_CLOCK_HZ;
    config_out->param_offset  = (uint32_t)CONFIG_MIDDLEWARE_SFC_NOR_PARAM_OFFSET;
    config_out->sample_delay_work = IM_SFC_DEFAULT_SAMPLE_DELAY;

    return IM_OK;
}

error_code_t im_sfc_nor_init(im_sfc_nor_t *nor, const im_sfc_nor_config_t *config)
{
    im_sfc_nor_burner_params_t *params = NULL;
    uint8_t sample_delay_work;
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);
    IM_PARAM_CHECK(config != NULL);
    if (nor->state == IM_SFC_NOR_STATE_BUSY) {
        return IM_ERR_BUSY;
    }
    if (nor->state == IM_SFC_NOR_STATE_READY) {
        return IM_ERR_ALREADY_EXISTS;
    }
    if (config->sample_delay_work > HAL_SFC_SAMPLE_DELAY_CODE_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    sample_delay_work = (config->sample_delay_work == 0U) ?
                        IM_SFC_DEFAULT_SAMPLE_DELAY : config->sample_delay_work;

    ret = im_sfc_init(&nor->sfc, &config->sfc_config);
    if (ret != IM_OK) {
        return ret;
    }

    nor->flash_info = (im_sfc_nor_flash_info_t){0};
    nor->chip_id = 0U;
    nor->quad_supported = false;
    nor->quad_enabled = false;
    nor->address_4byte = false;

    os_mutex_init(&nor->lock);

    ret = im_sfc_nor_cdt_default_build(&nor->sfc);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_sfc_nor_flash_reset(&nor->sfc);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_sfc_nor_read_chip_id(&nor->sfc, &nor->chip_id);
    if (ret != IM_OK) {
        goto out;
    }

    params = sys_cache_aligned_malloc(sizeof(*params));
    if (params == NULL) {
        ret = IM_ERR_NO_MEMORY;
        goto out;
    }

    ret = im_sfc_nor_flash_read(&nor->sfc,
                                config->param_offset,
                                (uint32_t)sizeof(*params),
                                (uint8_t *)params);
    if (ret != IM_OK) {
        goto out;
    }

    if ((params->magic != IM_SFC_NOR_MAGIC) || (params->version != IM_SFC_NOR_VERSION)) {
        ret = IM_ERR_NO_DEVICE;
        goto out;
    }

    nor->flash_info = params->flash_info;
    nor->partitions = params->partitions;
    nor->quad_supported = (params->private_data.uk_quad != 0U);

    if (nor->chip_id != nor->flash_info.id) {
        ret = IM_ERR_NOT_FOUND;
        goto out;
    }

    if (config->clock_rate_hz != 0U) {
        ret = im_sfc_nor_clock_switch(nor,
                                      config->clock_rate_hz,
                                      sample_delay_work,
                                      NULL);
        if (ret != IM_OK) {
            goto out;
        }
    }

    ret = im_sfc_nor_cdt_full_build(&nor->sfc, &nor->flash_info);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_sfc_nor_quad_mode_enter(&nor->sfc, nor);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_sfc_nor_4byte_mode_enter(&nor->sfc, nor);
    if (ret != IM_OK) {
        goto out;
    }

    nor->state = IM_SFC_NOR_STATE_READY;
    sys_cache_free(params);

    return IM_OK;

out:
    sys_cache_free(params);
    im_sfc_deinit(&nor->sfc);
    os_mutex_uninit(&nor->lock);
    nor->flash_info = (im_sfc_nor_flash_info_t){0};
    nor->chip_id = 0U;
    nor->quad_supported = false;
    nor->quad_enabled = false;
    nor->address_4byte = false;
    nor->state = IM_SFC_NOR_STATE_UNINITIALIZED;

    return ret;
}

error_code_t im_sfc_nor_deinit(im_sfc_nor_t *nor)
{
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);

    if (nor->state == IM_SFC_NOR_STATE_BUSY) {
        return IM_ERR_BUSY;
    }
    if (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }

    ret = im_sfc_deinit(&nor->sfc);
    if (ret != IM_OK) {
        return ret;
    }

    os_mutex_uninit(&nor->lock);
    nor->flash_info = (im_sfc_nor_flash_info_t){0};
    nor->chip_id = 0U;
    nor->quad_supported = false;
    nor->quad_enabled = false;
    nor->address_4byte = false;
    nor->state = IM_SFC_NOR_STATE_UNINITIALIZED;

    return IM_OK;
}

im_sfc_nor_state_t im_sfc_nor_get_state(const im_sfc_nor_t *nor)
{
    return (nor != NULL) ? (im_sfc_nor_state_t)nor->state : IM_SFC_NOR_STATE_UNINITIALIZED;
}

error_code_t im_sfc_nor_read(im_sfc_nor_t *nor,
                             uint32_t address,
                             uint32_t length,
                             uint8_t *buffer,
                             uint32_t timeout_ms)
{
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(length != 0U);
    if ((address > nor->flash_info.chip_size) ||
        (length > (nor->flash_info.chip_size - address))) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&nor->lock);
    ret = im_sfc_nor_state_check(nor);
    if (ret != IM_OK) {
        os_mutex_unlock(&nor->lock);

        return ret;
    }

    nor->state = IM_SFC_NOR_STATE_BUSY;
    ret = im_sfc_nor_cdt_data_command(&nor->sfc,
                                      nor->quad_enabled ? IM_SFC_NOR_CDT_READ_QUAD :
                                                          IM_SFC_NOR_CDT_READ_STANDARD,
                                      HAL_SFC_DIRECTION_READ,
                                      address,
                                      length,
                                      buffer,
                                      timeout_ms);
    im_sfc_nor_state_sync(nor);
    os_mutex_unlock(&nor->lock);

    return ret;
}

error_code_t im_sfc_nor_write(im_sfc_nor_t *nor,
                              uint32_t address,
                              uint32_t length,
                              const uint8_t *buffer,
                              uint32_t timeout_ms)
{
    uint32_t page_size;
    uint32_t page_remaining;
    uint32_t transfer_length;
    uint8_t command_index;
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(length != 0U);
    if ((address > nor->flash_info.chip_size) ||
        (length > (nor->flash_info.chip_size - address))) {
        return IM_ERR_INVALID_PARAM;
    }
    page_size = nor->flash_info.page_size;
    if (page_size == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&nor->lock);
    ret = im_sfc_nor_state_check(nor);
    if (ret != IM_OK) {
        os_mutex_unlock(&nor->lock);

        return ret;
    }

    nor->state = IM_SFC_NOR_STATE_BUSY;
    command_index = nor->quad_enabled ? IM_SFC_NOR_CDT_WRITE_QUAD_ENABLE :
                                        IM_SFC_NOR_CDT_WRITE_STANDARD_ENABLE;
    page_remaining = page_size - (address % page_size);
    ret = IM_OK;
    while (length > 0U) {
        if (page_remaining > length) {
            transfer_length = length;
        } else {
            transfer_length = page_remaining;
        }

        ret = im_sfc_nor_cdt_data_command(&nor->sfc,
                                          command_index,
                                          HAL_SFC_DIRECTION_WRITE,
                                          address,
                                          transfer_length,
                                          (uint8_t *)buffer,
                                          timeout_ms);
        if (ret != IM_OK) {
            break;
        }

        address += transfer_length;
        buffer += transfer_length;
        length -= transfer_length;
        page_remaining = page_size;
    }
    im_sfc_nor_state_sync(nor);
    os_mutex_unlock(&nor->lock);

    return ret;
}

error_code_t im_sfc_nor_erase(im_sfc_nor_t *nor,
                              uint32_t address,
                              uint32_t length,
                              uint32_t timeout_ms)
{
    uint32_t erase_size;
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);
    IM_PARAM_CHECK(length != 0U);
    erase_size = nor->flash_info.erase_size;
    if ((erase_size == 0U) ||
        ((address % erase_size) != 0U) ||
        ((length % erase_size) != 0U) ||
        (address > nor->flash_info.chip_size) ||
        (length > (nor->flash_info.chip_size - address))) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&nor->lock);
    ret = im_sfc_nor_state_check(nor);
    if (ret != IM_OK) {
        os_mutex_unlock(&nor->lock);

        return ret;
    }

    nor->state = IM_SFC_NOR_STATE_BUSY;
    ret = IM_OK;
    while (length > 0U) {
        ret = im_sfc_nor_cdt_command(&nor->sfc,
                                     IM_SFC_NOR_CDT_ERASE_WRITE_ENABLE,
                                     false,
                                     HAL_SFC_DIRECTION_READ,
                                     address,
                                     0U,
                                     NULL,
                                     HAL_SFC_OPERATION_CPU,
                                     timeout_ms);
        if (ret != IM_OK) {
            break;
        }

        address += erase_size;
        length -= erase_size;
    }
    im_sfc_nor_state_sync(nor);
    os_mutex_unlock(&nor->lock);

    return ret;
}

error_code_t im_sfc_nor_xip_enable(im_sfc_nor_t *nor,
                                   const im_sfc_xip_config_t *config)
{
    im_sfc_xip_config_t effective_config;
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);

    os_mutex_lock(&nor->lock);
    ret = im_sfc_nor_state_check(nor);
    if (ret != IM_OK) {
        os_mutex_unlock(&nor->lock);

        return ret;
    }

    if (config != NULL) {
        effective_config = *config;
    } else {
        ret = im_sfc_xip_config_default(&effective_config);
        if (ret != IM_OK) {
            os_mutex_unlock(&nor->lock);

            return ret;
        }
    }
    /* The XIP read phase address field carries the Flash address bytes plus the
     * continuous-read mode byte, as the Boot ROM XIP entry does (addr_len is 4
     * for a 3-byte Flash address). */
    effective_config.read_phase.phase.address_width = (nor->address_4byte ? 4U : 3U) + 1U;
    effective_config.preset_cdt_index = IM_SFC_NOR_CDT_XIP_PRESET;

    nor->state = IM_SFC_NOR_STATE_BUSY;
    ret = im_sfc_xip_enable(&nor->sfc, &effective_config);
    if (ret == IM_OK) {
        nor->state = IM_SFC_NOR_STATE_XIP;
    } else {
        im_sfc_nor_state_sync(nor);
    }
    os_mutex_unlock(&nor->lock);

    return ret;
}

error_code_t im_sfc_nor_xip_disable(im_sfc_nor_t *nor, uint32_t timeout_ms)
{
    error_code_t ret;

    IM_PARAM_CHECK(nor != NULL);

    os_mutex_lock(&nor->lock);
    if (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED) {
        os_mutex_unlock(&nor->lock);

        return IM_ERR_NOT_READY;
    }
    if (nor->state == IM_SFC_NOR_STATE_ERROR) {
        os_mutex_unlock(&nor->lock);

        return IM_ERR_INVALID_STATE;
    }
    if (nor->state != IM_SFC_NOR_STATE_XIP) {
        os_mutex_unlock(&nor->lock);

        return IM_ERR_BUSY;
    }

    nor->state = IM_SFC_NOR_STATE_BUSY;
    ret = im_sfc_xip_disable(&nor->sfc, timeout_ms);
    if (ret == IM_OK) {
        nor->state = IM_SFC_NOR_STATE_READY;
    } else {
        im_sfc_nor_state_sync(nor);
    }
    os_mutex_unlock(&nor->lock);

    return ret;
}
