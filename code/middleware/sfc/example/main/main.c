/*
 * SFC middleware example entry.
 *
 * Demonstrates the Common SFC layer (im_sfc.h) only: controller init,
 * hand-built CDT command chains and one synchronous transfer per chain.
 * No NOR/NAND middleware, MTD or DFS involvement and no Burner parameter
 * block requirement.
 *
 * Command chains (opcodes are all from the common JEDEC set, but the chain
 * semantics are NOR-style):
 *   READ_ID  0x9F                  -> read 3 JEDEC ID bytes (NOR/NAND same)
 *   READ     0x03 + 3-byte row     -> read SFC_EXAMPLE_TEST_LENGTH bytes
 *                                     from the NOR array
 *   ERASE    0x06 WREN -> 0x20 sector erase -> 0x05 RDSR poll WIP==0
 *                                     erases the NOR sector under test
 *   WRITE    0x06 WREN -> 0x02 page program -> 0x05 RDSR poll WIP==0
 *                                     programs the NOR array
 *
 * NOR vs NAND differences, kept out of this example on purpose:
 *   - 0x03/0x02 on NOR access the array directly; on NAND they only move
 *     the cache register (0x02 program load needs a 0x10 execute, 0x03
 *     reads back the cache).
 *   - 0x05 RDSR busy-polling is a NOR convention; NAND normally polls the
 *     feature register via 0x0F/0xC0 Get Feature.
 *   - The 3-byte row address is NOR style; NAND splits column/row.
 *
 * The test erases the final 4 KB sector of a 16 MB NOR before programming.
 * That sector must not contain firmware or persistent data.
 */

#include <im_log.h>

#include <string.h>

#include <im_sfc.h>

#define SFC_EXAMPLE_TEST_OFFSET (0x00FFF000U)
#define SFC_EXAMPLE_TEST_LENGTH (32U)

/* Hand-built CDT entries: WREN->SE->FINISH, WREN->PP->FINISH, READ,
 * READ_ID. FINISH is a hardware status poll (RDSR WIP==0). */
enum {
    CDT_ERASE_WREN = 0U,
    CDT_SECTOR_ERASE,
    CDT_ERASE_FINISH,
    CDT_WREN,
    CDT_PAGE_PROGRAM,
    CDT_PROGRAM_FINISH,
    CDT_READ,
    CDT_READ_ID,
};

static im_sfc_t s_sfc;

static error_code_t sfc_example_cdt_entry(uint8_t index,
                                          uint16_t command,
                                          uint8_t address_width,
                                          hal_sfc_cdt_address_kind_t address_kind,
                                          bool data_enabled,
                                          bool poll_enabled,
                                          bool link_next,
                                          uint32_t status_expect,
                                          uint32_t status_mask)
{
    hal_sfc_cdt_entry_config_t entry = {0};

    entry.link_next = link_next;
    entry.address_kind = address_kind;
    entry.phase.command_enabled = true;
    entry.phase.command = command;
    entry.phase.address_width = address_width;
    entry.phase.data_enabled = data_enabled;
    entry.phase.poll_enabled = poll_enabled;
    entry.phase.transfer_mode = HAL_SFC_TRANSFER_STANDARD_SPI;
    entry.status_expect = status_expect;
    entry.status_mask = status_mask;

    return im_sfc_cdt_entry_config(&s_sfc, index, &entry);
}

static error_code_t sfc_example_cdt_build(void)
{
    error_code_t ret;

    ret = sfc_example_cdt_entry(CDT_ERASE_WREN, 0x06U, 0U,
                                HAL_SFC_CDT_ADDRESS_COLUMN,
                                false, false, true, 0U, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sfc_example_cdt_entry(CDT_SECTOR_ERASE, 0x20U, 3U,
                                HAL_SFC_CDT_ADDRESS_ROW,
                                false, false, true, 0U, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sfc_example_cdt_entry(CDT_ERASE_FINISH, 0x05U, 0U,
                                HAL_SFC_CDT_ADDRESS_COLUMN,
                                false, true, false, 0U, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sfc_example_cdt_entry(CDT_WREN, 0x06U, 0U, HAL_SFC_CDT_ADDRESS_COLUMN,
                                false, false, true, 0U, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sfc_example_cdt_entry(CDT_PAGE_PROGRAM, 0x02U, 3U,
                                HAL_SFC_CDT_ADDRESS_ROW,
                                true, false, true, 0U, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sfc_example_cdt_entry(CDT_PROGRAM_FINISH, 0x05U, 0U,
                                HAL_SFC_CDT_ADDRESS_COLUMN,
                                false, true, false, 0U, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sfc_example_cdt_entry(CDT_READ, 0x03U, 3U, HAL_SFC_CDT_ADDRESS_ROW,
                                true, false, false, 0U, 0U);
    if (ret != IM_OK) {
        return ret;
    }

    return sfc_example_cdt_entry(CDT_READ_ID, 0x9FU, 0U,
                                 HAL_SFC_CDT_ADDRESS_COLUMN,
                                 true, false, false, 0U, 0U);
}

static error_code_t sfc_example_cdt_xfer(uint8_t command_index,
                                         bool data_enabled,
                                         hal_sfc_direction_t direction,
                                         uint32_t row_address,
                                         uint8_t *buffer,
                                         uint32_t length)
{
    im_sfc_cdt_transfer_t transfer = {0};

    transfer.execution.command_index = command_index;
    transfer.execution.data_enabled = data_enabled;
    transfer.execution.direction = direction;
    transfer.execution.column_address = 0U;
    transfer.execution.row_address = row_address;
    transfer.execution.data_transfer.operation_mode = HAL_SFC_OPERATION_CPU;
    transfer.execution.data_transfer.transfer_length = length;
    if (data_enabled) {
        if (direction == HAL_SFC_DIRECTION_READ) {
            transfer.buffers.rx_buffer = buffer;
        } else {
            transfer.buffers.tx_buffer = buffer;
        }
    }

    return im_sfc_cdt_transfer(&s_sfc, &transfer, 0U);
}

static void sfc_example_fill_pattern(uint8_t *buffer, uint32_t length)
{
    uint32_t index;

    for (index = 0U; index < length; index++) {
        buffer[index] = (uint8_t)((index * 31U) + 7U);
    }
}

int main(void)
{
    im_sfc_config_t config;
    uint8_t pattern[SFC_EXAMPLE_TEST_LENGTH];
    uint8_t buffer[SFC_EXAMPLE_TEST_LENGTH];
    uint8_t id[3] = {0U};
    error_code_t ret;
    int result;

    im_sfc_config_default(&config);
    config.clock.default_rate_hz = 10U * 1000000U;

    ret = im_sfc_init(&s_sfc, &config);
    if (ret != IM_OK) {
        IM_LOGE("im_sfc_init failed ret=%d", (int)ret);
        return -(int)ret;
    }

    ret = sfc_example_cdt_build();
    if (ret != IM_OK) {
        IM_LOGE("CDT build failed ret=%d", (int)ret);
        result = -(int)ret;
        goto exit;
    }

    ret = sfc_example_cdt_xfer(CDT_READ_ID, true, HAL_SFC_DIRECTION_READ,
                               0U, id, sizeof(id));
    if (ret != IM_OK) {
        IM_LOGE("READ_ID failed ret=%d", (int)ret);
        result = -(int)ret;
        goto exit;
    }
    IM_LOGI("JEDEC ID: %02x %02x %02x", id[0], id[1], id[2]);

    ret = sfc_example_cdt_xfer(CDT_ERASE_WREN, false, HAL_SFC_DIRECTION_WRITE,
                               SFC_EXAMPLE_TEST_OFFSET, NULL, 0U);
    if (ret != IM_OK) {
        IM_LOGE("sector erase failed ret=%d", (int)ret);
        result = -(int)ret;
        goto exit;
    }
    IM_LOGI("sector erase at 0x%08lx done",
            (unsigned long)SFC_EXAMPLE_TEST_OFFSET);

    sfc_example_fill_pattern(pattern, sizeof(pattern));
    ret = sfc_example_cdt_xfer(CDT_WREN, true, HAL_SFC_DIRECTION_WRITE,
                               SFC_EXAMPLE_TEST_OFFSET, pattern,
                               sizeof(pattern));
    if (ret != IM_OK) {
        IM_LOGE("page program chain failed ret=%d", (int)ret);
        result = -(int)ret;
        goto exit;
    }

    (void)memset(buffer, 0, sizeof(buffer));
    ret = sfc_example_cdt_xfer(CDT_READ, true, HAL_SFC_DIRECTION_READ,
                               SFC_EXAMPLE_TEST_OFFSET, buffer, sizeof(buffer));
    if (ret != IM_OK) {
        IM_LOGE("READ failed ret=%d", (int)ret);
        result = -(int)ret;
        goto exit;
    }
    if (memcmp(buffer, pattern, sizeof(pattern)) != 0) {
        IM_LOGE("read-back verify failed");
        result = -(int)IM_ERR_IO;
        goto exit;
    }

    IM_LOGI("SFC common-layer example PASS");
    result = 0;

exit:
    (void)im_sfc_deinit(&s_sfc);
    return result;
}
