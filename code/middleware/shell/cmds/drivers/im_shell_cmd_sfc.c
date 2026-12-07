/**
 * @file im_shell_cmd_sfc.c
 * @brief SFC read/write diagnostic commands.
 *
 * The command set is fixed and always registered; only the Flash type
 * selected by MIDDLEWARE_SFC_TYPE is present in the firmware, so the commands
 * of the other type answer with a build hint instead of vanishing.
 *
 * The commands cover the SFC access levels:
 * - sfc_fs_read / sfc_fs_write: byte range of one file (only when the DFS
 *   middleware is enabled); the command brings the Flash stack up first when
 *   the chip parameter block (CDT command table plus partitions) is missing,
 *   and mounts the volume of the target path on demand.
 * - sfc_nor_dma_read / sfc_nor_dma_write, sfc_nor_cpu_read /
 *   sfc_nor_cpu_write: raw NOR transfers on the selected data path.
 * - sfc_nand_dma_read / sfc_nand_dma_write, sfc_nand_cpu_read /
 *   sfc_nand_cpu_write, sfc_nand_erase: raw NAND access with
 *   block/page/column addressing, a bad-block guard and ECC reporting.
 *
 * Every command takes a start position (Flash byte address, NAND block/page/
 * column or file offset) and a length; the raw commands additionally select
 * single-line or quad-line phases. The raw transfers run on the middleware
 * flash device, so they use the board timing and share the device lock with
 * the file system when DFS is enabled.
 * A raw write or erase that falls inside a partition whose volume is mounted
 * is refused on both Flash types: the file system keeps its own view of those
 * blocks, so changing them behind its back leaves the volume inconsistent. A
 * partition without a mounted volume is only reported, and reads never warn.
 *
 * Read commands print a hex dump plus a checksum of the whole buffer, write
 * commands print the same checksum, so a write/read pair can be compared
 * without counting bytes.
 */
#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <im_cache.h>
#include <im_sfc_device.h>

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#include <im_sfc_nor.h>
#endif

#if defined(CONFIG_MIDDLEWARE_SFC_NAND)
#include <im_sfc_nand.h>
#endif

#if defined(CONFIG_DFS)
#include <fcntl.h>
#include <dfs_device.h>
#include <dfs_fs.h>
#include <dfs_posix.h>

#include <filesystem_init.h>
#include <im_mtd.h>

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#include <im_mtd_block_device.h>
#endif

#if defined(CONFIG_MIDDLEWARE_SFC_NAND)
#include <im_mtd_nand_device.h>
#include <im_mtd_raw.h>
#endif
#endif

/** @brief Maximum number of bytes one command moves.
 *  @note Override at build time with -DIM_SHELL_SFC_MAX_LENGTH=<bytes> when a
 *        command has to cover a larger range. */
#ifndef IM_SHELL_SFC_MAX_LENGTH
#define IM_SHELL_SFC_MAX_LENGTH (16U * 1024U)
#endif

/** @brief Bytes dumped by the read commands before the output is truncated. */
#ifndef IM_SHELL_SFC_DUMP_BYTES
#define IM_SHELL_SFC_DUMP_BYTES (256U)
#endif

/** @brief Bytes printed per dump line. */
#define IM_SHELL_SFC_DUMP_WIDTH (16U)

/** @brief Index of the first payload argument of a write command. */
#define IM_SHELL_SFC_FIRST_DATA_ARG (4)

/** @brief Chunk size used to extend a file up to the requested offset. */
#define IM_SHELL_SFC_GAP_CHUNK (64U)

/** @brief Command field value that marks a missing Flash command. */
#define IM_SHELL_SFC_CMD_UNSUPPORTED (0xFFFFU)

/** @brief Size of one partition name inside a Burner parameter block. */
#define IM_SHELL_SFC_PARTITION_NAME_MAX (32U)

/** @brief Mount-point buffer: "/" plus a partition name plus a terminator. */
#define IM_SHELL_SFC_MOUNT_PATH_MAX (IM_SHELL_SFC_PARTITION_NAME_MAX + 2U)

/** @brief SPI line mode used by one mid-layer transfer. */
typedef enum {
    IM_SHELL_SFC_LINE_SINGLE = 0U, /**< Standard single-line SPI phases. */
    IM_SHELL_SFC_LINE_QUAD = 1U,   /**< Quad-line SPI phases. */
} im_shell_sfc_line_t;

static bool im_shell_sfc_text_equals(const char *text, const char *expected)
{
    char ch;

    if ((text == NULL) || (expected == NULL)) {
        return false;
    }

    while ((*text != '\0') && (*expected != '\0')) {
        ch = *text;
        if ((ch >= 'A') && (ch <= 'Z')) {
            ch = (char)(ch - 'A' + 'a');
        }
        if (ch != *expected) {
            return false;
        }
        text++;
        expected++;
    }

    return (*text == '\0') && (*expected == '\0');
}

static bool im_shell_sfc_parse_u64(const char *text, uint64_t *value_out)
{
    char *end;
    unsigned long long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0')) {
        return false;
    }
    value = strtoull(text, &end, 0);
    if ((end == text) || (*end != '\0')) {
        return false;
    }
    *value_out = (uint64_t)value;

    return true;
}

static bool im_shell_sfc_parse_u32(const char *text, uint32_t *value_out)
{
    uint64_t value;

    if (!im_shell_sfc_parse_u64(text, &value) || (value > UINT32_MAX)) {
        return false;
    }
    *value_out = (uint32_t)value;

    return true;
}

static bool im_shell_sfc_parse_line(const char *text, im_shell_sfc_line_t *line_out)
{
    if ((text == NULL) || (line_out == NULL)) {
        return false;
    }

    if (im_shell_sfc_text_equals(text, "1") ||
        im_shell_sfc_text_equals(text, "single") ||
        im_shell_sfc_text_equals(text, "sgl") ||
        im_shell_sfc_text_equals(text, "standard")) {
        *line_out = IM_SHELL_SFC_LINE_SINGLE;
        return true;
    }
    if (im_shell_sfc_text_equals(text, "4") ||
        im_shell_sfc_text_equals(text, "quad") ||
        im_shell_sfc_text_equals(text, "qio") ||
        im_shell_sfc_text_equals(text, "quad_io")) {
        *line_out = IM_SHELL_SFC_LINE_QUAD;
        return true;
    }

    return false;
}

static const char *im_shell_sfc_line_name(im_shell_sfc_line_t line)
{
    return (line == IM_SHELL_SFC_LINE_QUAD) ? "quad" : "single";
}

static const char *im_shell_sfc_path_name(hal_sfc_operation_mode_t operation_mode)
{
    return (operation_mode == HAL_SFC_OPERATION_DMA) ? "dma" : "cpu";
}

/* FNV-1a 32-bit: the write and the read command print the same value for the
 * same content, which makes a write/read pair comparable at a glance. */
static uint32_t im_shell_sfc_checksum(const uint8_t *data, uint32_t length)
{
    uint32_t hash = 2166136261U;
    uint32_t index;

    for (index = 0U; index < length; index++) {
        hash ^= data[index];
        hash *= 16777619U;
    }

    return hash;
}

static void im_shell_sfc_dump(const uint8_t *data, uint32_t length)
{
    uint32_t shown = (length > IM_SHELL_SFC_DUMP_BYTES) ? IM_SHELL_SFC_DUMP_BYTES
                                                        : length;
    uint32_t index;

    for (index = 0U; index < shown; index++) {
        if ((index % IM_SHELL_SFC_DUMP_WIDTH) == 0U) {
            im_shell_printf("%04x:", (unsigned int)index);
        }
        im_shell_printf(" %02x", (unsigned int)data[index]);
        if (((index % IM_SHELL_SFC_DUMP_WIDTH) == (IM_SHELL_SFC_DUMP_WIDTH - 1U)) ||
            (index == (shown - 1U))) {
            im_shell_printf("\r\n");
        }
    }
    if (shown < length) {
        im_shell_printf("... first %u of %u bytes shown\r\n",
                        (unsigned int)shown, (unsigned int)length);
    }
}

/* The payload bytes are already stored in buffer[0..payload_size-1]; without
 * a payload the range is filled with an address-derived ramp. */
static void im_shell_sfc_pattern_fill(uint8_t *buffer,
                                     uint32_t length,
                                     uint32_t seed,
                                     uint32_t payload_size)
{
    uint32_t index;

    if (payload_size != 0U) {
        for (index = payload_size; index < length; index++) {
            buffer[index] = buffer[index % payload_size];
        }
        return;
    }

    for (index = 0U; index < length; index++) {
        buffer[index] = (uint8_t)(seed + index);
    }
}

/* -------------------------------------------------------------------------
 * Partition guard shared by the raw commands
 * ------------------------------------------------------------------------- */
#if defined(CONFIG_DFS)
/* The file system keeps its own view of a mounted volume, so a raw write or
 * erase inside its partitions desynchronises that view from the Flash: yaffs
 * then walks a volume whose content changed behind its back. A write that hits
 * a mounted volume is refused, one that hits a partition without a mounted
 * volume is only reported; a read cannot change anything and stays quiet. */
static bool im_shell_sfc_partition_guard(const char *command,
                                         im_mtd_t *mtd,
                                         uint32_t offset,
                                         uint32_t length,
                                         bool is_write)
{
    const im_mtd_partition_t *part;
    uint32_t count = 0U;
    uint32_t index;
    bool refused = false;

    if ((mtd == NULL) || (im_mtd_partition_count(mtd, &count) != IM_OK)) {
        return false;
    }

    for (index = 0U; index < count; index++) {
        char mount_path[IM_SHELL_SFC_MOUNT_PATH_MAX];
        device_t device;

        if (im_mtd_partition_get(mtd, index, &part) != IM_OK) {
            continue;
        }
        if ((offset >= (part->offset + part->size)) ||
            ((offset + length) <= part->offset)) {
            continue;
        }
        if (!is_write) {
            continue;
        }

        device = device_find(part->name);
        if ((device != NULL) &&
            (dfs_filesystem_mounted_path_copy(device, mount_path,
                                              sizeof(mount_path)) == IM_OK)) {
            im_shell_printf("%s: range 0x%08x..0x%08x is inside partition '%s' "
                            "mounted on %s\r\n", command, (unsigned int)offset,
                            (unsigned int)(offset + length - 1U), part->name,
                            mount_path);
            im_shell_printf("%s: refusing to change a mounted volume; run "
                            "umount %s or use the sfc_fs_* commands\r\n",
                            command, mount_path);
            refused = true;
            continue;
        }

        im_shell_printf("%s: warning: range 0x%08x..0x%08x is inside partition "
                        "'%s' (0x%08x..0x%08x), which carries no mounted "
                        "volume\r\n", command, (unsigned int)offset,
                        (unsigned int)(offset + length - 1U), part->name,
                        (unsigned int)part->offset,
                        (unsigned int)(part->offset + part->size - 1U));
    }

    return refused;
}
#endif /* CONFIG_DFS */

/* -------------------------------------------------------------------------
 * NOR commands
 * ------------------------------------------------------------------------- */
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
static void im_shell_sfc_usage_raw(const char *command, bool is_write)
{
    if (is_write) {
        im_shell_printf("usage: %s <address> <length> <1|4> [byte ...]\r\n",
                        command);
    } else {
        im_shell_printf("usage: %s <address> <length> <1|4>\r\n", command);
    }
    im_shell_printf("       address  NOR Flash byte address inside the chip\r\n");
    im_shell_printf("       length   bytes to move, 1..%u\r\n",
                    (unsigned int)IM_SHELL_SFC_MAX_LENGTH);
    im_shell_printf("       1|4      single-line or quad-line SPI phases\r\n");
    if (!is_write) {
        return;
    }
    im_shell_printf("       byte     payload bytes (0x00..0xff); they repeat over the\r\n");
    im_shell_printf("                whole range, the default is an address-derived ramp\r\n");
    im_shell_printf("       note     page program only clears bits: program an erased area\r\n");
}

static im_sfc_nor_t *im_shell_sfc_nor_get(const char *command)
{
    im_sfc_nor_t *nor;
    error_code_t ret;

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    nor = im_sfc_device_nor_get(IM_SFC_DEVICE_ID_DEFAULT);

    if ((ret != IM_OK) || (nor == NULL)) {
        im_shell_printf("%s: NOR device is not ready\r\n", command);
        im_shell_printf("     device start status=%d; check the board SFC "
                        "registration and the NOR parameter block\r\n",
                        (int)ret);
        im_shell_printf("     (a device in the XIP, error or busy state also "
                        "reports not ready)\r\n");
    }

    return nor;
}

/* Serialize the transfer with the file system and keep the NOR state machine
 * truthful while the mid-layer object is driven directly. */
static error_code_t im_shell_sfc_nor_begin(im_sfc_nor_t *nor)
{
    error_code_t ret = IM_OK;

    os_mutex_lock(&nor->lock);
    if (nor->state == IM_SFC_NOR_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
    } else if (nor->state == IM_SFC_NOR_STATE_ERROR) {
        ret = IM_ERR_INVALID_STATE;
    } else if (nor->state != IM_SFC_NOR_STATE_READY) {
        ret = IM_ERR_BUSY;
    } else {
        nor->state = IM_SFC_NOR_STATE_BUSY;
    }
    if (ret != IM_OK) {
        os_mutex_unlock(&nor->lock);
    }

    return ret;
}

static void im_shell_sfc_nor_end(im_sfc_nor_t *nor)
{
    if (nor->sfc.state == IM_SFC_STATE_ERROR) {
        nor->state = IM_SFC_NOR_STATE_ERROR;
    } else if (nor->sfc.state == IM_SFC_STATE_XIP) {
        nor->state = IM_SFC_NOR_STATE_XIP;
    } else {
        nor->state = IM_SFC_NOR_STATE_READY;
    }
    os_mutex_unlock(&nor->lock);
}

/* Quad phases only reach the array when the device entered quad mode and the
 * parameter block describes the quad command. */
static bool im_shell_sfc_quad_is_available(const im_sfc_nor_t *nor, bool is_write)
{
    const im_sfc_nor_cmd_info_t *cmd_info = is_write ? &nor->flash_info.write_quad
                                                     : &nor->flash_info.read_quad;

    return nor->quad_enabled && (cmd_info->command != IM_SHELL_SFC_CMD_UNSUPPORTED);
}

static error_code_t im_shell_sfc_raw_transfer(im_sfc_nor_t *nor,
                                             hal_sfc_operation_mode_t operation_mode,
                                             hal_sfc_direction_t direction,
                                             uint8_t command_index,
                                             uint32_t address,
                                             uint8_t *buffer,
                                             uint32_t length)
{
    im_sfc_cdt_transfer_t transfer;

    transfer = (im_sfc_cdt_transfer_t){0};
    transfer.execution.command_index = command_index;
    transfer.execution.data_enabled = true;
    transfer.execution.direction = direction;
    transfer.execution.row_address = address;
    transfer.execution.data_transfer.operation_mode = operation_mode;
    transfer.execution.data_transfer.transfer_length = length;
    if (direction == HAL_SFC_DIRECTION_READ) {
        transfer.buffers.rx_buffer = buffer;
    } else {
        transfer.buffers.tx_buffer = buffer;
    }

    return im_sfc_cdt_transfer(&nor->sfc, &transfer, 0U);
}

/* One data phase on the selected data path. A DMA operand must own whole
 * cache lines, so an unaligned buffer is bounced through the mid-layer bounce
 * buffer; a program inside one page must stay a single transfer, therefore a
 * chunk that does not fit the bounce buffer is rejected instead of split. */
static error_code_t im_shell_sfc_raw_move(im_sfc_nor_t *nor,
                                         hal_sfc_operation_mode_t operation_mode,
                                         hal_sfc_direction_t direction,
                                         uint8_t command_index,
                                         uint32_t address,
                                         uint8_t *buffer,
                                         uint32_t length)
{
    uint8_t *bounce;
    uint32_t bounce_size;
    uint32_t offset = 0U;
    uint32_t chunk;
    error_code_t ret;

    if ((operation_mode != HAL_SFC_OPERATION_DMA) ||
        im_sfc_dma_buffer_alignment_is_valid(buffer, length)) {
        return im_shell_sfc_raw_transfer(nor, operation_mode, direction,
                                         command_index, address, buffer,
                                         length);
    }

    bounce = nor->sfc.dma_bounce;
    bounce_size = nor->sfc.dma_bounce_size;
    if ((bounce == NULL) || (bounce_size == 0U) ||
        ((direction == HAL_SFC_DIRECTION_WRITE) && (length > bounce_size))) {
        return IM_ERR_UNSUPPORTED;
    }

    while (offset < length) {
        chunk = length - offset;
        if (chunk > bounce_size) {
            chunk = bounce_size;
        }
        if (direction == HAL_SFC_DIRECTION_WRITE) {
            memcpy(bounce, &buffer[offset], chunk);
        }
        ret = im_shell_sfc_raw_transfer(nor, operation_mode, direction,
                                        command_index, address + offset,
                                        bounce, chunk);
        if (ret != IM_OK) {
            return ret;
        }
        if (direction == HAL_SFC_DIRECTION_READ) {
            memcpy(&buffer[offset], bounce, chunk);
        }
        offset += chunk;
    }

    return IM_OK;
}

static error_code_t im_shell_sfc_flash_move(im_sfc_nor_t *nor,
                                           hal_sfc_operation_mode_t operation_mode,
                                           im_shell_sfc_line_t line,
                                           hal_sfc_direction_t direction,
                                           uint32_t address,
                                           uint8_t *buffer,
                                           uint32_t length)
{
    uint32_t page_size;
    uint32_t page_remaining;
    uint32_t chunk;
    uint8_t command_index;
    error_code_t ret;

    if (direction == HAL_SFC_DIRECTION_READ) {
        command_index = (line == IM_SHELL_SFC_LINE_QUAD)
                            ? IM_SFC_NOR_CDT_READ_QUAD
                            : IM_SFC_NOR_CDT_READ_STANDARD;

        return im_shell_sfc_raw_move(nor, operation_mode, direction,
                                     command_index, address, buffer, length);
    }

    /* The program chain carries the write enable, the page program and the
     * WIP poll; it never crosses a page boundary. */
    command_index = (line == IM_SHELL_SFC_LINE_QUAD)
                        ? IM_SFC_NOR_CDT_WRITE_QUAD_ENABLE
                        : IM_SFC_NOR_CDT_WRITE_STANDARD_ENABLE;
    page_size = nor->flash_info.page_size;
    if (page_size == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    page_remaining = page_size - (address % page_size);
    while (length > 0U) {
        chunk = (page_remaining > length) ? length : page_remaining;
        ret = im_shell_sfc_raw_move(nor, operation_mode, direction,
                                    command_index, address, buffer, chunk);
        if (ret != IM_OK) {
            return ret;
        }
        address += chunk;
        buffer += chunk;
        length -= chunk;
        page_remaining = page_size;
    }

    return IM_OK;
}

static int im_shell_sfc_raw_command(int argc, char *argv[],
                                    hal_sfc_operation_mode_t operation_mode,
                                    bool is_write)
{
    im_shell_sfc_line_t line;
    im_sfc_nor_t *nor;
    uint8_t *buffer;
    uint32_t address;
    uint32_t length;
    uint32_t payload_size = 0U;
    uint32_t index;
    uint32_t value;
    error_code_t status;

    if ((argc < IM_SHELL_SFC_FIRST_DATA_ARG) ||
        !im_shell_sfc_parse_u32(argv[1], &address) ||
        !im_shell_sfc_parse_u32(argv[2], &length) ||
        !im_shell_sfc_parse_line(argv[3], &line) || (length == 0U) ||
        (length > IM_SHELL_SFC_MAX_LENGTH) || (!is_write && (argc != 4))) {
        im_shell_printf("%s: invalid arguments\r\n", argv[0]);
        im_shell_sfc_usage_raw(argv[0], is_write);
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if (is_write) {
        payload_size = (uint32_t)(argc - IM_SHELL_SFC_FIRST_DATA_ARG);
        if (payload_size > length) {
            im_shell_printf("%s: %u payload bytes exceed the %u-byte length\r\n",
                            argv[0], (unsigned int)payload_size,
                            (unsigned int)length);
            im_shell_sfc_usage_raw(argv[0], true);
            return -(int)IM_ERR_INVALID_PARAM;
        }
    }

    nor = im_shell_sfc_nor_get(argv[0]);
    if (nor == NULL) {
        return -(int)IM_ERR_NO_DEVICE;
    }
    if ((address > nor->flash_info.chip_size) ||
        (length > (nor->flash_info.chip_size - address))) {
        im_shell_printf("%s: range 0x%08x..0x%08x is outside the "
                        "%u-byte chip\r\n",
                        argv[0], (unsigned int)address,
                        (unsigned int)(address + length - 1U),
                        (unsigned int)nor->flash_info.chip_size);
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if ((line == IM_SHELL_SFC_LINE_QUAD) &&
        !im_shell_sfc_quad_is_available(nor, is_write)) {
        const im_sfc_nor_cmd_info_t *cmd_info = is_write
                                                    ? &nor->flash_info.write_quad
                                                    : &nor->flash_info.read_quad;

        im_shell_printf("%s: quad line is not usable (quad %s, quad command %s)\r\n",
                        argv[0], nor->quad_enabled ? "enabled" : "disabled",
                        (cmd_info->command == IM_SHELL_SFC_CMD_UNSUPPORTED)
                            ? "missing from the parameter block"
                            : "present");
        return -(int)IM_ERR_UNSUPPORTED;
    }

#if defined(CONFIG_DFS)
    if (im_shell_sfc_partition_guard(argv[0], im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT),
                                     address, length, is_write)) {
        return -(int)IM_ERR_UNSUPPORTED;
    }
#endif

    /* A cache-line-aligned buffer lets the DMA path run without the
     * mid-layer bounce buffer whenever the length is a cache-line multiple. */
    buffer = sys_cache_aligned_malloc(length);
    if (buffer == NULL) {
        im_shell_printf("%s: allocation of %u bytes failed\r\n", argv[0],
                        (unsigned int)length);
        return -(int)IM_ERR_NO_MEMORY;
    }

    if (is_write) {
        for (index = 0U; index < payload_size; index++) {
            if (!im_shell_sfc_parse_u32(argv[IM_SHELL_SFC_FIRST_DATA_ARG + index],
                                        &value) || (value > UINT8_MAX)) {
                im_shell_printf("%s: payload byte %u is invalid\r\n", argv[0],
                                (unsigned int)index);
                sys_cache_free(buffer);
                im_shell_sfc_usage_raw(argv[0], true);
                return -(int)IM_ERR_INVALID_PARAM;
            }
            buffer[index] = (uint8_t)value;
        }
        im_shell_sfc_pattern_fill(buffer, length, address, payload_size);
    }

    status = im_shell_sfc_nor_begin(nor);
    if (status == IM_OK) {
        status = im_shell_sfc_flash_move(nor, operation_mode, line,
                                         is_write ? HAL_SFC_DIRECTION_WRITE
                                                  : HAL_SFC_DIRECTION_READ,
                                         address, buffer, length);
        im_shell_sfc_nor_end(nor);
    }
    if (status != IM_OK) {
        im_shell_printf("%s: %s of %u bytes @0x%08x failed status=%d\r\n",
                        argv[0], is_write ? "write" : "read",
                        (unsigned int)length, (unsigned int)address,
                        (int)status);
        if (nor->state == IM_SFC_NOR_STATE_XIP) {
            im_shell_printf("%s: XIP is active; leave XIP with "
                            "im_sfc_nor_xip_disable() before a raw transfer\r\n",
                            argv[0]);
        }
        sys_cache_free(buffer);
        return -(int)status;
    }

    im_shell_printf("%s: %s %u bytes @0x%08x line=%s path=%s checksum=0x%08x\r\n",
                    argv[0], is_write ? "wrote" : "read", (unsigned int)length,
                    (unsigned int)address, im_shell_sfc_line_name(line),
                    im_shell_sfc_path_name(operation_mode),
                    (unsigned int)im_shell_sfc_checksum(buffer, length));
    if (!is_write) {
        im_shell_sfc_dump(buffer, length);
    }
    sys_cache_free(buffer);

    return 0;
}

#else /* CONFIG_MIDDLEWARE_SFC_NOR */

/* Only one MIDDLEWARE_SFC_TYPE is part of a firmware, so the NOR commands of
 * a NAND build cannot reach the chip: they stay registered and explain the
 * mismatch instead of disappearing from the shell. */
static int im_shell_sfc_raw_command(int argc, char *argv[],
                                    hal_sfc_operation_mode_t operation_mode,
                                    bool is_write)
{
    (void)operation_mode;
    (void)is_write;

    im_shell_printf("%s: this firmware is built for the NAND SFC type\r\n",
                    (argc > 0) ? argv[0] : "sfc");
    im_shell_printf("     NOR access needs CONFIG_MIDDLEWARE_SFC_NOR\r\n");

    return -(int)IM_ERR_UNSUPPORTED;
}
#endif /* CONFIG_MIDDLEWARE_SFC_NOR */

static int im_shell_sfc_nor_dma_read_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_raw_command(argc, argv, HAL_SFC_OPERATION_DMA, false);
}

static int im_shell_sfc_nor_dma_write_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_raw_command(argc, argv, HAL_SFC_OPERATION_DMA, true);
}

static int im_shell_sfc_nor_cpu_read_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_raw_command(argc, argv, HAL_SFC_OPERATION_CPU, false);
}

static int im_shell_sfc_nor_cpu_write_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_raw_command(argc, argv, HAL_SFC_OPERATION_CPU, true);
}

/* -------------------------------------------------------------------------
 * NAND commands
 * ------------------------------------------------------------------------- */
#if defined(CONFIG_MIDDLEWARE_SFC_NAND)

/** @brief Index of the first payload argument of a NAND write command. */
#define IM_SHELL_SFC_NAND_FIRST_DATA_ARG (6)

/** @brief Erase failures reported one by one before the summary line of a
 *         block-range erase takes over. */
#define IM_SHELL_SFC_ERASE_FAILURE_REPORTS (8U)

static void im_shell_sfc_usage_nand(const char *command, bool is_write)
{
    if (is_write) {
        im_shell_printf("usage: %s <block> <page> <column> <length> <1|4> "
                        "[byte ...]\r\n", command);
    } else {
        im_shell_printf("usage: %s <block> <page> <column> <length> <1|4>\r\n",
                        command);
    }
    im_shell_printf("       block    block index inside the chip\r\n");
    im_shell_printf("       page     page index inside the block\r\n");
    im_shell_printf("       column   byte offset inside the page, data then spare\r\n");
    im_shell_printf("       length   bytes to move, 1..%u, inside the page\r\n",
                    (unsigned int)IM_SHELL_SFC_MAX_LENGTH);
    im_shell_printf("       1|4      single-line or quad-line SPI phases\r\n");
    if (!is_write) {
        return;
    }
    im_shell_printf("       byte     payload bytes (0x00..0xff); they repeat over the\r\n");
    im_shell_printf("                whole range, the default is a column-derived ramp\r\n");
    im_shell_printf("       note     a page accepts one program per erase: erase the block\r\n");
    im_shell_printf("                first (sfc_nand_erase), never program a bad block and\r\n");
    im_shell_printf("                keep out of volumes that are mounted\r\n");
}

static void im_shell_sfc_usage_nand_erase(const char *command)
{
    im_shell_printf("usage: %s <block> [count]\r\n", command);
    im_shell_printf("       block    first block index inside the chip\r\n");
    im_shell_printf("       count    number of blocks to erase, default 1\r\n");
    im_shell_printf("       note     erasing drops the factory bad-block marker and the\r\n");
    im_shell_printf("                whole block content; a range inside a mounted volume\r\n");
    im_shell_printf("                is refused\r\n");
    im_shell_printf("       note     count > 1 wipes a whole run, e.g. '%s 4 1020' to\r\n",
                    command);
    im_shell_printf("                re-create the 'data' volume from scratch\r\n");
}

static im_sfc_nand_t *im_shell_sfc_nand_get(const char *command)
{
    im_sfc_nand_t *nand;
    error_code_t ret;

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);

    if ((ret != IM_OK) || (nand == NULL)) {
        im_shell_printf("%s: NAND device is not ready\r\n", command);
        im_shell_printf("     device start status=%d; check the board SFC "
                        "registration and the NAND parameter block\r\n",
                        (int)ret);
        im_shell_printf("     (a device in the error or busy state also reports "
                        "not ready)\r\n");
    }

    return nand;
}

/* Serialize the transfer with the file system and keep the NAND state machine
 * truthful while the mid-layer object is driven directly. */
static error_code_t im_shell_sfc_nand_begin(im_sfc_nand_t *nand)
{
    error_code_t ret = IM_OK;

    os_mutex_lock(&nand->lock);
    if (nand->state == IM_SFC_NAND_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
    } else if (nand->state == IM_SFC_NAND_STATE_ERROR) {
        ret = IM_ERR_INVALID_STATE;
    } else if (nand->state != IM_SFC_NAND_STATE_READY) {
        ret = IM_ERR_BUSY;
    } else {
        nand->state = IM_SFC_NAND_STATE_BUSY;
    }
    if (ret != IM_OK) {
        os_mutex_unlock(&nand->lock);
    }

    return ret;
}

static void im_shell_sfc_nand_end(im_sfc_nand_t *nand)
{
    if (nand->sfc.state == IM_SFC_STATE_ERROR) {
        nand->state = IM_SFC_NAND_STATE_ERROR;
    } else {
        nand->state = IM_SFC_NAND_STATE_READY;
    }
    os_mutex_unlock(&nand->lock);
}

/* A NAND row address is block << pages-per-block shift | page. */
static uint32_t im_shell_sfc_nand_row_address(uint32_t block, uint32_t page)
{
    return (block << IM_SFC_NAND_PAGE_SHIFT) | page;
}

/* Chips with plane selection use page-address bit 6 as the plane index and the
 * chip forwards it on column bit 12. That address bit is the low bit of the
 * block field, so it sits at IM_SFC_NAND_PAGE_SHIFT in a row address; a part
 * with another block size would need the plane bit taken from its datasheet
 * again instead of from the row layout. */
_Static_assert(IM_SFC_NAND_PAGE_SHIFT == 6U,
               "plane select reads page-address bit 6; check the row layout");

static uint32_t im_shell_sfc_nand_column_address(uint32_t row,
                                                uint32_t column,
                                                bool plane_select)
{
    if (plane_select && ((row & (1U << IM_SFC_NAND_PAGE_SHIFT)) != 0U)) {
        column |= IM_SFC_NAND_PLANE_COLUMN_MASK;
    }

    return column;
}

/* Quad phases only reach the array when the QE field was applied and the chip
 * table describes quad cache read/program load commands. */
static bool im_shell_sfc_nand_quad_is_available(const im_sfc_nand_t *nand)
{
    return nand->quad_enabled && nand->flash_info.need_quad;
}

/* One feature-register read through the CPU FIFO, mirroring the middleware. */
static error_code_t im_shell_sfc_nand_feature_get(im_sfc_nand_t *nand,
                                                 uint8_t address,
                                                 uint8_t *value_out)
{
    im_sfc_cdt_transfer_t transfer;

    transfer = (im_sfc_cdt_transfer_t){0};
    transfer.execution.command_index = IM_SFC_NAND_CDT_GET_FEATURE;
    transfer.execution.data_enabled = true;
    transfer.execution.direction = HAL_SFC_DIRECTION_READ;
    transfer.execution.status_address0 = address;
    transfer.execution.data_transfer.operation_mode = HAL_SFC_OPERATION_CPU;
    transfer.execution.data_transfer.transfer_length = 1U;
    transfer.buffers.rx_buffer = value_out;

    return im_sfc_cdt_transfer(&nand->sfc, &transfer, 0U);
}

/* A NAND data phase starts the whole hardware chain: page read and OIP poll
 * before the cache read, write enable and execute plus OIP poll after the
 * program load. */
static error_code_t im_shell_sfc_nand_transfer(im_sfc_nand_t *nand,
                                              hal_sfc_operation_mode_t operation_mode,
                                              hal_sfc_direction_t direction,
                                              uint8_t command_index,
                                              uint32_t row,
                                              uint32_t column,
                                              uint8_t *buffer,
                                              uint32_t length)
{
    im_sfc_cdt_transfer_t transfer;

    transfer = (im_sfc_cdt_transfer_t){0};
    transfer.execution.command_index = command_index;
    transfer.execution.data_enabled = true;
    transfer.execution.direction = direction;
    transfer.execution.row_address = row;
    transfer.execution.column_address = column;
    transfer.execution.status_address0 = IM_SFC_NAND_STATUS_REGISTER;
    transfer.execution.data_transfer.operation_mode = operation_mode;
    transfer.execution.data_transfer.transfer_length = length;
    if (direction == HAL_SFC_DIRECTION_READ) {
        transfer.buffers.rx_buffer = buffer;
    } else {
        transfer.buffers.tx_buffer = buffer;
    }

    return im_sfc_cdt_transfer(&nand->sfc, &transfer, 0U);
}

/* One page data phase on the selected data path. A program must reach the chip
 * as a single transfer, so an unaligned DMA buffer is bounced through the
 * mid-layer bounce buffer and a range larger than that buffer is rejected
 * instead of split. */
static error_code_t im_shell_sfc_nand_move(im_sfc_nand_t *nand,
                                          hal_sfc_operation_mode_t operation_mode,
                                          hal_sfc_direction_t direction,
                                          uint8_t command_index,
                                          uint32_t row,
                                          uint32_t column,
                                          uint8_t *buffer,
                                          uint32_t length)
{
    uint8_t *bounce;
    uint32_t bounce_size;
    uint32_t offset = 0U;
    uint32_t chunk;
    error_code_t ret;

    if ((operation_mode != HAL_SFC_OPERATION_DMA) ||
        im_sfc_dma_buffer_alignment_is_valid(buffer, length)) {
        return im_shell_sfc_nand_transfer(nand, operation_mode, direction,
                                          command_index, row, column, buffer,
                                          length);
    }

    bounce = nand->sfc.dma_bounce;
    bounce_size = nand->sfc.dma_bounce_size;
    if ((bounce == NULL) || (bounce_size == 0U) ||
        ((direction == HAL_SFC_DIRECTION_WRITE) && (length > bounce_size))) {
        return IM_ERR_UNSUPPORTED;
    }

    while (offset < length) {
        chunk = length - offset;
        if (chunk > bounce_size) {
            chunk = bounce_size;
        }
        if (direction == HAL_SFC_DIRECTION_WRITE) {
            memcpy(bounce, &buffer[offset], chunk);
        }
        ret = im_shell_sfc_nand_transfer(nand, operation_mode, direction,
                                         command_index, row, column + offset,
                                         bounce, chunk);
        if (ret != IM_OK) {
            return ret;
        }
        if (direction == HAL_SFC_DIRECTION_READ) {
            memcpy(&buffer[offset], bounce, chunk);
        }
        offset += chunk;
    }

    return IM_OK;
}

/* The chip latches the ECC result of the last page read in its status
 * register; report the raw fields the way the mid-layer does. */
static bool im_shell_sfc_nand_ecc_read(im_sfc_nand_t *nand,
                                       uint8_t *status_out,
                                       uint8_t *count_out)
{
    const im_sfc_nand_ecc_layout_t *layout = &nand->flash_info.ecc_layout;
    uint8_t status_byte = 0U;
    uint8_t count_byte = 0U;

    if (layout->status.mask == 0U) {
        return false;
    }
    if (im_shell_sfc_nand_feature_get(nand, layout->status.address,
                                      &status_byte) != IM_OK) {
        return false;
    }
    *status_out = (uint8_t)((status_byte & layout->status.mask) >>
                            layout->status.shift);
    *count_out = 0U;
    if ((layout->count.mask != 0U) &&
        (im_shell_sfc_nand_feature_get(nand, layout->count.address,
                                       &count_byte) == IM_OK)) {
        *count_out = (uint8_t)((count_byte & layout->count.mask) >>
                               layout->count.shift);
    }

    return true;
}

/* A failed program latches P_FAIL in the status register. */
static error_code_t im_shell_sfc_nand_program_check(im_sfc_nand_t *nand)
{
    uint8_t status_byte = 0U;
    error_code_t ret = im_shell_sfc_nand_feature_get(nand,
                                                     IM_SFC_NAND_STATUS_REGISTER,
                                                     &status_byte);

    if (ret != IM_OK) {
        return ret;
    }
    if ((status_byte & IM_SFC_NAND_STATUS_P_FAIL_MASK) != 0U) {
        return IM_ERR_IO;
    }

    return IM_OK;
}

/* A failed erase latches E_FAIL in the status register. */
static error_code_t im_shell_sfc_nand_erase_check(im_sfc_nand_t *nand)
{
    uint8_t status_byte = 0U;
    error_code_t ret = im_shell_sfc_nand_feature_get(nand,
                                                     IM_SFC_NAND_STATUS_REGISTER,
                                                     &status_byte);

    if (ret != IM_OK) {
        return ret;
    }
    if ((status_byte & IM_SFC_NAND_STATUS_E_FAIL_MASK) != 0U) {
        return IM_ERR_IO;
    }

    return IM_OK;
}

/* A factory-marked bad block cannot hold data, so refuse to program it. */
static bool im_shell_sfc_nand_bad_block_refuse(const char *command,
                                               im_sfc_nand_t *nand,
                                               uint32_t block)
{
    bool is_bad = false;

    if (im_sfc_nand_is_bad_block(nand, block, &is_bad) != IM_OK) {
        return false;
    }
    if (is_bad) {
        im_shell_printf("%s: block %u is marked bad; program skipped\r\n",
                        command, (unsigned int)block);
    }

    return is_bad;
}

static uint8_t im_shell_sfc_nand_command_index(im_shell_sfc_line_t line,
                                               bool is_write)
{
    if (is_write) {
        return (line == IM_SHELL_SFC_LINE_QUAD) ? IM_SFC_NAND_CDT_WRITE_ENABLE_QUAD
                                                : IM_SFC_NAND_CDT_WRITE_ENABLE;
    }

    return (line == IM_SHELL_SFC_LINE_QUAD) ? IM_SFC_NAND_CDT_READ_PAGE_QUAD
                                            : IM_SFC_NAND_CDT_READ_PAGE;
}

#if defined(CONFIG_DFS)
/* Flash byte offset of one NAND page position, used by the partition guard. */
static uint32_t im_shell_sfc_nand_flash_offset(const im_sfc_nand_t *nand,
                                              uint32_t block,
                                              uint32_t page,
                                              uint32_t column)
{
    uint32_t block_size = nand->flash_info.page_size *
                          nand->flash_info.pages_per_block;

    return (block * block_size) + (page * nand->flash_info.page_size) + column;
}

#endif /* CONFIG_DFS */

static int im_shell_sfc_nand_command(int argc, char *argv[],
                                     hal_sfc_operation_mode_t operation_mode,
                                     bool is_write)
{
    im_shell_sfc_line_t line;
    im_sfc_nand_t *nand;
    uint8_t *buffer;
    uint32_t block;
    uint32_t page;
    uint32_t column;
    uint32_t column_address;
    uint32_t length;
    uint32_t page_total;
    uint32_t payload_size = 0U;
    uint32_t row;
    uint32_t index;
    uint32_t value;
    uint8_t command_index;
    uint8_t ecc_status = 0U;
    uint8_t ecc_count = 0U;
    bool ecc_valid = false;
    error_code_t status;

    if ((argc < IM_SHELL_SFC_NAND_FIRST_DATA_ARG) ||
        !im_shell_sfc_parse_u32(argv[1], &block) ||
        !im_shell_sfc_parse_u32(argv[2], &page) ||
        !im_shell_sfc_parse_u32(argv[3], &column) ||
        !im_shell_sfc_parse_u32(argv[4], &length) ||
        !im_shell_sfc_parse_line(argv[5], &line) || (length == 0U) ||
        (length > IM_SHELL_SFC_MAX_LENGTH) ||
        (!is_write && (argc != IM_SHELL_SFC_NAND_FIRST_DATA_ARG))) {
        im_shell_printf("%s: invalid arguments\r\n", argv[0]);
        im_shell_sfc_usage_nand(argv[0], is_write);
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if (is_write) {
        payload_size = (uint32_t)(argc - IM_SHELL_SFC_NAND_FIRST_DATA_ARG);
        if (payload_size > length) {
            im_shell_printf("%s: %u payload bytes exceed the %u-byte length\r\n",
                            argv[0], (unsigned int)payload_size,
                            (unsigned int)length);
            im_shell_sfc_usage_nand(argv[0], true);
            return -(int)IM_ERR_INVALID_PARAM;
        }
    }

    nand = im_shell_sfc_nand_get(argv[0]);
    if (nand == NULL) {
        return -(int)IM_ERR_NO_DEVICE;
    }
    page_total = nand->flash_info.page_size + nand->flash_info.spare_size;
    if ((block >= nand->flash_info.block_count) ||
        (page >= nand->flash_info.pages_per_block) || (column > page_total) ||
        (length > (page_total - column))) {
        im_shell_printf("%s: block %u page %u column %u length %u is outside "
                        "the chip (%u blocks, %u pages/block, %u bytes/page)\r\n",
                        argv[0], (unsigned int)block, (unsigned int)page,
                        (unsigned int)column, (unsigned int)length,
                        (unsigned int)nand->flash_info.block_count,
                        (unsigned int)nand->flash_info.pages_per_block,
                        (unsigned int)page_total);
        return -(int)IM_ERR_INVALID_PARAM;
    }
#if defined(CONFIG_DFS)
    if (im_shell_sfc_partition_guard(
            argv[0], im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT),
            im_shell_sfc_nand_flash_offset(nand, block, page, column), length,
            is_write)) {
        return -(int)IM_ERR_UNSUPPORTED;
    }
#endif
    if ((line == IM_SHELL_SFC_LINE_QUAD) &&
        !im_shell_sfc_nand_quad_is_available(nand)) {
        im_shell_printf("%s: quad line is not usable (QE %s, chip quad %s)\r\n",
                        argv[0], nand->quad_enabled ? "set" : "clear",
                        nand->flash_info.need_quad ? "capable" : "incapable");
        return -(int)IM_ERR_UNSUPPORTED;
    }
    if (is_write && im_shell_sfc_nand_bad_block_refuse(argv[0], nand, block)) {
        return -(int)IM_ERR_UNSUPPORTED;
    }

    /* A cache-line-aligned buffer lets the DMA path run without the
     * mid-layer bounce buffer whenever the length is a cache-line multiple. */
    buffer = sys_cache_aligned_malloc(length);
    if (buffer == NULL) {
        im_shell_printf("%s: allocation of %u bytes failed\r\n", argv[0],
                        (unsigned int)length);
        return -(int)IM_ERR_NO_MEMORY;
    }

    if (is_write) {
        for (index = 0U; index < payload_size; index++) {
            if (!im_shell_sfc_parse_u32(argv[IM_SHELL_SFC_NAND_FIRST_DATA_ARG + index],
                                        &value) || (value > UINT8_MAX)) {
                im_shell_printf("%s: payload byte %u is invalid\r\n", argv[0],
                                (unsigned int)index);
                sys_cache_free(buffer);
                im_shell_sfc_usage_nand(argv[0], true);
                return -(int)IM_ERR_INVALID_PARAM;
            }
            buffer[index] = (uint8_t)value;
        }
        im_shell_sfc_pattern_fill(buffer, length, column, payload_size);
    }

    row = im_shell_sfc_nand_row_address(block, page);
    column_address = im_shell_sfc_nand_column_address(row, column,
                                                      nand->flash_info.plane_select);
    command_index = im_shell_sfc_nand_command_index(line, is_write);

    status = im_shell_sfc_nand_begin(nand);
    if (status == IM_OK) {
        status = im_shell_sfc_nand_move(nand, operation_mode,
                                        is_write ? HAL_SFC_DIRECTION_WRITE
                                                 : HAL_SFC_DIRECTION_READ,
                                        command_index, row, column_address,
                                        buffer, length);
        if ((status == IM_OK) && is_write) {
            status = im_shell_sfc_nand_program_check(nand);
        } else if ((status == IM_OK) && !is_write) {
            ecc_valid = im_shell_sfc_nand_ecc_read(nand, &ecc_status, &ecc_count);
        }
        im_shell_sfc_nand_end(nand);
    }

    if (status != IM_OK) {
        im_shell_printf("%s: %s block=%u page=%u column=%u length=%u failed "
                        "status=%d\r\n",
                        argv[0], is_write ? "write" : "read",
                        (unsigned int)block, (unsigned int)page,
                        (unsigned int)column, (unsigned int)length,
                        (int)status);
        if ((status == IM_ERR_IO) && is_write) {
            im_shell_printf("%s: the chip reported a program failure\r\n",
                            argv[0]);
        }
        sys_cache_free(buffer);
        return -(int)status;
    }

    im_shell_printf("%s: %s block=%u page=%u column=%u length=%u line=%s "
                    "path=%s checksum=0x%08x\r\n",
                    argv[0], is_write ? "wrote" : "read",
                    (unsigned int)block, (unsigned int)page,
                    (unsigned int)column, (unsigned int)length,
                    im_shell_sfc_line_name(line),
                    im_shell_sfc_path_name(operation_mode),
                    (unsigned int)im_shell_sfc_checksum(buffer, length));
    if (!is_write) {
        if (ecc_valid) {
            im_shell_printf("  ecc status=%u count=%u\r\n",
                            (unsigned int)ecc_status, (unsigned int)ecc_count);
        }
        im_shell_sfc_dump(buffer, length);
    }
    sys_cache_free(buffer);

    return 0;
}

/* Write enable, block erase and the OIP poll form one hardware chain. */
static error_code_t im_shell_sfc_nand_erase_block(im_sfc_nand_t *nand,
                                                 uint32_t block)
{
    im_sfc_cdt_transfer_t transfer;
    error_code_t status;

    transfer = (im_sfc_cdt_transfer_t){0};
    transfer.execution.command_index = IM_SFC_NAND_CDT_ERASE_ENABLE;
    transfer.execution.direction = HAL_SFC_DIRECTION_READ;
    transfer.execution.row_address = im_shell_sfc_nand_row_address(block, 0U);
    transfer.execution.status_address0 = IM_SFC_NAND_STATUS_REGISTER;
    transfer.execution.data_transfer.operation_mode = HAL_SFC_OPERATION_CPU;

    status = im_shell_sfc_nand_begin(nand);
    if (status == IM_OK) {
        status = im_sfc_cdt_transfer(&nand->sfc, &transfer, 0U);
        if (status == IM_OK) {
            status = im_shell_sfc_nand_erase_check(nand);
        }
        im_shell_sfc_nand_end(nand);
    }

    return status;
}

static int im_shell_sfc_nand_erase_command(int argc, char *argv[])
{
    im_sfc_nand_t *nand;
    uint32_t block;
    uint32_t count = 1U;
    uint32_t erased = 0U;
    uint32_t failures = 0U;
    uint32_t reported = 0U;
    uint32_t index;
    error_code_t status;
    error_code_t first_failure = IM_OK;

    if ((argc < 2) || (argc > 3) || !im_shell_sfc_parse_u32(argv[1], &block) ||
        ((argc == 3) && !im_shell_sfc_parse_u32(argv[2], &count)) ||
        (count == 0U)) {
        im_shell_printf("%s: invalid arguments\r\n", argv[0]);
        im_shell_sfc_usage_nand_erase(argv[0]);
        return -(int)IM_ERR_INVALID_PARAM;
    }

    nand = im_shell_sfc_nand_get(argv[0]);
    if (nand == NULL) {
        return -(int)IM_ERR_NO_DEVICE;
    }
    if ((block >= nand->flash_info.block_count) ||
        (count > (nand->flash_info.block_count - block))) {
        im_shell_printf("%s: blocks %u..%u are outside the %u-block chip\r\n",
                        argv[0], (unsigned int)block,
                        (unsigned int)(block + count - 1U),
                        (unsigned int)nand->flash_info.block_count);
        return -(int)IM_ERR_INVALID_PARAM;
    }
#if defined(CONFIG_DFS)
    if (im_shell_sfc_partition_guard(
            argv[0], im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT),
            im_shell_sfc_nand_flash_offset(nand, block, 0U, 0U),
            count * nand->flash_info.page_size * nand->flash_info.pages_per_block,
            true)) {
        return -(int)IM_ERR_UNSUPPORTED;
    }
#endif

    /* One failure must not stop a whole-volume wipe: the remaining blocks are
     * still erased and the summary reports what was left behind. */
    for (index = 0U; index < count; index++) {
        status = im_shell_sfc_nand_erase_block(nand, block + index);
        if (status != IM_OK) {
            failures++;
            if (first_failure == IM_OK) {
                first_failure = status;
            }
            if (reported < IM_SHELL_SFC_ERASE_FAILURE_REPORTS) {
                reported++;
                im_shell_printf("%s: erase of block %u failed status=%d\r\n",
                                argv[0], (unsigned int)(block + index),
                                (int)status);
                if (status == IM_ERR_IO) {
                    im_shell_printf("%s: the chip reported an erase failure\r\n",
                                    argv[0]);
                }
            }
            continue;
        }
        erased++;
    }

    if (count == 1U) {
        if (failures == 0U) {
            im_shell_printf("%s: erased block %u\r\n", argv[0],
                            (unsigned int)block);
            return 0;
        }
        return -(int)first_failure;
    }

    im_shell_printf("%s: erased %u of %u blocks %u..%u%s\r\n", argv[0],
                    (unsigned int)erased, (unsigned int)count,
                    (unsigned int)block, (unsigned int)(block + count - 1U),
                    (failures == 0U) ? "" : " (see the failures above)");

    return (failures == 0U) ? 0 : -(int)first_failure;
}

#else /* CONFIG_MIDDLEWARE_SFC_NAND */

/* Only one MIDDLEWARE_SFC_TYPE is part of a firmware, so the NAND commands of
 * a NOR build cannot reach the chip: they stay registered and explain the
 * mismatch instead of disappearing from the shell. */
static int im_shell_sfc_nand_command(int argc, char *argv[],
                                     hal_sfc_operation_mode_t operation_mode,
                                     bool is_write)
{
    (void)operation_mode;
    (void)is_write;

    im_shell_printf("%s: this firmware is built for the NOR SFC type\r\n",
                    (argc > 0) ? argv[0] : "sfc");
    im_shell_printf("     NAND access needs CONFIG_MIDDLEWARE_SFC_NAND\r\n");

    return -(int)IM_ERR_UNSUPPORTED;
}

static int im_shell_sfc_nand_erase_command(int argc, char *argv[])
{
    im_shell_printf("%s: this firmware is built for the NOR SFC type\r\n",
                    (argc > 0) ? argv[0] : "sfc");
    im_shell_printf("     NAND access needs CONFIG_MIDDLEWARE_SFC_NAND\r\n");

    return -(int)IM_ERR_UNSUPPORTED;
}

#endif /* CONFIG_MIDDLEWARE_SFC_NAND */

static int im_shell_sfc_nand_dma_read_handler(int argc, char *argv[],
                                              void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_nand_command(argc, argv, HAL_SFC_OPERATION_DMA, false);
}

static int im_shell_sfc_nand_dma_write_handler(int argc, char *argv[],
                                               void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_nand_command(argc, argv, HAL_SFC_OPERATION_DMA, true);
}

static int im_shell_sfc_nand_cpu_read_handler(int argc, char *argv[],
                                              void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_nand_command(argc, argv, HAL_SFC_OPERATION_CPU, false);
}

static int im_shell_sfc_nand_cpu_write_handler(int argc, char *argv[],
                                               void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_nand_command(argc, argv, HAL_SFC_OPERATION_CPU, true);
}

static int im_shell_sfc_nand_erase_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_nand_erase_command(argc, argv);
}

/* -------------------------------------------------------------------------
 * File-system commands
 * ------------------------------------------------------------------------- */
#if defined(CONFIG_DFS)
/* The file-system commands sit on the mid layer, which matches the chip
 * against the Burner parameter block: without a valid block the SDK device
 * never reaches READY and no partition device exists, so no volume can be
 * mounted either. The bring-up below mirrors test/g32s10/module/sfc/stress:
 * NOR rebuilds the chip command table (CDT) from a hand-built chain and
 * programs the parameter block, NAND erases and programs the partition table
 * through the mid layer, and both re-create the partition device afterwards. A
 * block that is already valid is left untouched, and a chip the built-in table
 * does not describe is reported instead of guessed at. */

/** @brief Partition a provisioned parameter block describes. */
#define IM_SHELL_SFC_DATA_PARTITION ("data")

/** @brief Program page used while the parameter block is written. */
#define IM_SHELL_SFC_PARAM_PAGE_SIZE (256U)

/** @brief Clock used while the parameter block is written: the part is not
 *         identified yet, so the bring-up runs at the lowest rate. */
#define IM_SHELL_SFC_PARAM_CLOCK_HZ (10U * 1000000U)

/** @brief Data partition of a provisioned NOR parameter block; the layout
 *         matches test/g32s10/module/sfc/stress. */
#define IM_SHELL_SFC_NOR_DATA_OFFSET (0x100000U)
#define IM_SHELL_SFC_NOR_DATA_SIZE   (0xC00000U)

/** @brief First block of the data partition of a provisioned NAND parameter
 *         block. */
#define IM_SHELL_SFC_NAND_DATA_BLOCK (4U)

/** @brief JEDEC read-ID command used to identify the chip before the parameter
 *         block is known. */
#define IM_SHELL_SFC_CMD_READ_ID (0x009FU)

/** @brief File system the automatic mount uses; the SDK pairs elm with NOR and
 *         yaffs with NAND. */
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#define IM_SHELL_SFC_FS_TYPE ("elm")
#else
#define IM_SHELL_SFC_FS_TYPE ("yaffs")
#endif

static bool im_shell_sfc_path_under(const char *path, const char *mount_path)
{
    size_t length = strlen(mount_path);

    if (strncmp(path, mount_path, length) != 0) {
        return false;
    }

    return (path[length] == '\0') || (path[length] == '/');
}

/* Mount the volume of @p device_name at "/<device_name>" when the target path
 * lives on it and the device is not mounted yet. A volume without a file
 * system is not formatted here: the command reports the mkfs hint and leaves
 * the Flash content alone. */
static error_code_t im_shell_sfc_fs_mount(const char *command,
                                          const char *path,
                                          const char *device_name)
{
    char mount_path[IM_SHELL_SFC_MOUNT_PATH_MAX];
    char mounted_path[IM_SHELL_SFC_MOUNT_PATH_MAX];
    device_t device;
    error_code_t ret;

    device = device_find(device_name);
    if (device == NULL) {
        im_shell_printf("%s: partition device %s is missing\r\n", command,
                        device_name);
        return IM_ERR_NOT_FOUND;
    }

    (void)snprintf(mount_path, sizeof(mount_path), "/%s", device_name);
    if (!im_shell_sfc_path_under(path, mount_path)) {
        return IM_OK;
    }
    if (dfs_filesystem_mounted_path_copy(device, mounted_path,
                                         sizeof(mounted_path)) == IM_OK) {
        return IM_OK;
    }

    ret = im_dfs_mount_point_create(mount_path);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        im_shell_printf("%s: mount point %s create failed status=%d\r\n",
                        command, mount_path, (int)ret);
        return ret;
    }

    if (dfs_mount(device_name, mount_path, IM_SHELL_SFC_FS_TYPE, 0U, NULL) != 0) {
        im_shell_printf("%s: mount %s on %s failed error=%d\r\n", command,
                        device_name, mount_path, im_dfs_get_errno());
        im_shell_printf("     format the volume first: mkfs %s %s\r\n",
                        IM_SHELL_SFC_FS_TYPE, device_name);
        return IM_ERR_IO;
    }
    im_shell_printf("%s: mounted %s on %s\r\n", command, device_name,
                    mount_path);

    return IM_OK;
}

/* The boot-time file_system_init() stops before the file-system layer when the
 * Flash stack is not usable yet, so the bring-up finishes that step: without it
 * no backend is registered and the mount below could not run. Repeating it once
 * the backends are in place is a no-op. */
static error_code_t im_shell_sfc_fs_layer_init(const char *command)
{
    if (dfs_init() < 0) {
        im_shell_printf("%s: DFS init failed\r\n", command);
        return IM_ERR_IO;
    }

    return IM_OK;
}

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
/* CDT slots of the hand-built chain that programs the parameter block; the
 * order matches test/g32s10/module/sfc/stress. */
#define IM_SHELL_SFC_CDT_WREN                (0U)
#define IM_SHELL_SFC_CDT_PAGE_PROGRAM        (1U)
#define IM_SHELL_SFC_CDT_PAGE_PROGRAM_FINISH (2U)
#define IM_SHELL_SFC_CDT_WREN_ERASE          (3U)
#define IM_SHELL_SFC_CDT_SECTOR_ERASE        (4U)
#define IM_SHELL_SFC_CDT_SECTOR_ERASE_FINISH (5U)
#define IM_SHELL_SFC_CDT_READ                (6U)
#define IM_SHELL_SFC_CDT_READ_ID             (7U)

/** @brief One row of the hand-built CDT chain. */
typedef struct {
    uint16_t command;                        /**< SPI command code. */
    uint8_t address_width;                   /**< Address bytes of the row. */
    uint8_t dummy_cycles;                    /**< Dummy cycles of the row. */
    hal_sfc_cdt_address_kind_t address_kind; /**< Address operand of the row. */
    bool data_enabled;                       /**< Enable the data component. */
    bool poll_enabled;                       /**< Poll the Flash status register. */
    bool link_next;                          /**< Continue with the next slot. */
    uint32_t status_expect;                  /**< Status value compared on polls. */
    uint32_t status_mask;                    /**< Status bits compared on polls. */
} im_shell_sfc_cdt_row_t;

/* Chip description used before the parameter block is known: the JEDEC
 * commands every SPI NOR part answers, which is enough to read the ID of the
 * part that is actually fitted. */
static const im_sfc_nor_flash_info_t s_shell_sfc_nor_bootstrap = {
    .read_standard = { 0x0003U, 0U, 3U, HAL_SFC_TRANSFER_STANDARD_SPI },
    .write_standard = { 0x0002U, 0U, 3U, HAL_SFC_TRANSFER_STANDARD_SPI },
    .sector_erase = { 0x0052U, 0U, 3U, HAL_SFC_TRANSFER_STANDARD_SPI },
    .write_enable = { 0x0006U, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI },
    .busy = { 0x0005U, 0U, 0x01U, 0U, 1U, 0U },
};

/* NOR parts the bring-up path can describe. The parameter block carries the
 * chip command table, so a part missing here cannot be provisioned: add its
 * Burner-tool values to extend the list. */
static const im_sfc_nor_flash_info_t s_shell_sfc_nor_chips[] = {
    {
        .name = "ZB25VQ128DSJG",
        .id = 0x5E4018U,
        .read_standard = { 0x0003U, 0U, 3U, HAL_SFC_TRANSFER_STANDARD_SPI },
        .read_quad = { 0x006BU, 8U, 3U, HAL_SFC_TRANSFER_QUAD_INPUT_OUTPUT_SPI },
        .write_standard = { 0x0002U, 0U, 3U, HAL_SFC_TRANSFER_STANDARD_SPI },
        .write_quad = { 0x0032U, 0U, 3U, HAL_SFC_TRANSFER_QUAD_INPUT_OUTPUT_SPI },
        .sector_erase = { 0x0052U, 0U, 3U, HAL_SFC_TRANSFER_STANDARD_SPI },
        .write_enable = { 0x0006U, 0U, 0U, HAL_SFC_TRANSFER_STANDARD_SPI },
        .enter_4byte = { 0xFFFFU, 0xFFU, 0xFFU, 0xFFU },
        .quad_set = { 0x0001U, 9U, 1U, 1U, 2U, 0U },
        .quad_get = { 0x0035U, 1U, 1U, 1U, 1U, 0U },
        .busy = { 0x0005U, 0U, 0x01U, 0U, 1U, 0U },
        .quad_ops_mode = 1U,
        .addr_ops_mode = 0U,
        .t_chsh = 5U,
        .t_slch = 7U,
        .t_shsl_read = 20U,
        .t_shsl_write = 20U,
        .chip_size = 16U * 1024U * 1024U,
        .page_size = IM_SHELL_SFC_PARAM_PAGE_SIZE,
        .erase_size = 32768U,
        .chip_erase_cmd = 0x60U,
    },
};
static error_code_t im_shell_sfc_cdt_entry_put(im_sfc_t *sfc,
                                               uint8_t index,
                                               const im_shell_sfc_cdt_row_t *row)
{
    hal_sfc_cdt_entry_config_t entry;

    entry = (hal_sfc_cdt_entry_config_t){0};
    entry.link_next = row->link_next;
    entry.address_kind = row->address_kind;
    entry.phase.command_enabled = true;
    entry.phase.command = row->command;
    entry.phase.address_width = row->address_width;
    entry.phase.dummy_cycles = row->dummy_cycles;
    entry.phase.data_enabled = row->data_enabled;
    entry.phase.poll_enabled = row->poll_enabled;
    entry.phase.transfer_mode = HAL_SFC_TRANSFER_STANDARD_SPI;
    entry.status_expect = row->status_expect;
    entry.status_mask = row->status_mask;

    return im_sfc_cdt_entry_config(sfc, index, &entry);
}

/* Build the chain from the command table of @p chip: write enable, page
 * program, program poll, erase, erase poll and read, plus the read-ID row that
 * identifies the part itself. */
static error_code_t im_shell_sfc_cdt_build(im_sfc_t *sfc,
                                           const im_sfc_nor_flash_info_t *chip)
{
    const uint32_t busy_expect = (uint32_t)chip->busy.value << chip->busy.bit_shift;
    const uint32_t busy_mask = (uint32_t)chip->busy.mask << chip->busy.bit_shift;
    const im_shell_sfc_cdt_row_t rows[] = {
        { chip->write_enable.command, 0U, 0U, HAL_SFC_CDT_ADDRESS_COLUMN,
          false, false, true, 0U, 0U },
        { chip->write_standard.command, chip->write_standard.address_bytes, 0U,
          HAL_SFC_CDT_ADDRESS_ROW, true, false, true, 0U, 0U },
        { chip->busy.command, 0U, chip->busy.dummy, HAL_SFC_CDT_ADDRESS_COLUMN,
          false, true, false, busy_expect, busy_mask },
        { chip->write_enable.command, 0U, 0U, HAL_SFC_CDT_ADDRESS_COLUMN,
          false, false, true, 0U, 0U },
        { chip->sector_erase.command, chip->sector_erase.address_bytes, 0U,
          HAL_SFC_CDT_ADDRESS_ROW, false, false, true, 0U, 0U },
        { chip->busy.command, 0U, chip->busy.dummy, HAL_SFC_CDT_ADDRESS_COLUMN,
          false, true, false, busy_expect, busy_mask },
        { chip->read_standard.command, chip->read_standard.address_bytes,
          chip->read_standard.dummy_bytes, HAL_SFC_CDT_ADDRESS_ROW, true, false,
          false, 0U, 0U },
        { IM_SHELL_SFC_CMD_READ_ID, 0U, 0U, HAL_SFC_CDT_ADDRESS_COLUMN,
          true, false, false, 0U, 0U },
    };
    uint32_t index;
    uint32_t row_count = (uint32_t)(sizeof(rows) / sizeof(rows[0]));
    error_code_t ret;

    for (index = 0U; index < row_count; index++) {
        ret = im_shell_sfc_cdt_entry_put(sfc, (uint8_t)index, &rows[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t im_shell_sfc_cdt_xfer(im_sfc_t *sfc,
                                          uint8_t command_index,
                                          hal_sfc_direction_t direction,
                                          bool data_enabled,
                                          uint32_t row_address,
                                          uint8_t *buffer,
                                          uint32_t length)
{
    im_sfc_cdt_transfer_t transfer;

    transfer = (im_sfc_cdt_transfer_t){0};
    transfer.execution.command_index = command_index;
    transfer.execution.data_enabled = data_enabled;
    transfer.execution.direction = direction;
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

    return im_sfc_cdt_transfer(sfc, &transfer, 0U);
}

static const im_sfc_nor_flash_info_t *im_shell_sfc_nor_chip_find(uint32_t chip_id)
{
    uint32_t count = (uint32_t)(sizeof(s_shell_sfc_nor_chips) /
                                sizeof(s_shell_sfc_nor_chips[0]));
    uint32_t index;

    for (index = 0U; index < count; index++) {
        if (s_shell_sfc_nor_chips[index].id == chip_id) {
            return &s_shell_sfc_nor_chips[index];
        }
    }

    return NULL;
}

static void im_shell_sfc_nor_params_fill(im_sfc_nor_burner_params_t *params,
                                         const im_sfc_nor_flash_info_t *chip)
{
    (void)memset(params, 0, sizeof(*params));
    params->magic = IM_SFC_NOR_MAGIC;
    params->version = IM_SFC_NOR_VERSION;
    params->flash_info = *chip;
    params->partitions.num_partition_info = 1U;
    params->partitions.partition[0] = (im_sfc_nor_partition_t){
        .name = IM_SHELL_SFC_DATA_PARTITION,
        .size = IM_SHELL_SFC_NOR_DATA_SIZE,
        .offset = IM_SHELL_SFC_NOR_DATA_OFFSET,
        .mask_flags = 0U,
        .manager_mode = 0U,
    };
    params->private_data.fs_erase_size = chip->erase_size;
    params->private_data.uk_quad = 0U;
}

/* Program the parameter block the way the stress case does: identify the part
 * through the bootstrap chain, then erase the sector that hosts the block and
 * page-program it in chunks no larger than one program page, and read it back
 * for a byte-wise verify. */
static error_code_t im_shell_sfc_nor_params_write(const char *command)
{
    im_sfc_nor_burner_params_t *params;
    im_sfc_nor_config_t nor_config;
    im_sfc_config_t sfc_config;
    const im_sfc_nor_flash_info_t *chip;
    const uint8_t *params_bytes;
    uint8_t *verify;
    uint8_t id[3] = {0U};
    uint32_t params_length = (uint32_t)sizeof(im_sfc_nor_burner_params_t);
    uint32_t verify_length = (uint32_t)sizeof(im_sfc_nor_burner_params_t);
    uint32_t param_offset;
    uint32_t chip_id;
    uint32_t offset;
    uint32_t chunk;
    uint32_t index;
    /* The controller object is too large for a shell stack that may be as small
     * as a kilobyte, and only one bring-up runs at a time. */
    static im_sfc_t sfc;
    error_code_t ret;

    (void)im_sfc_nor_config_default(&nor_config);
    param_offset = nor_config.param_offset;

    ret = im_sfc_config_default(&sfc_config);
    if (ret != IM_OK) {
        im_shell_printf("%s: SFC default configuration failed status=%d\r\n",
                        command, (int)ret);
        return ret;
    }
    sfc_config.clock.default_rate_hz = IM_SHELL_SFC_PARAM_CLOCK_HZ;

    /* The parameter block and its verify copy are too large for a shell stack
     * that may be as small as a kilobyte. */
    params = sys_cache_aligned_malloc(params_length + verify_length);
    if (params == NULL) {
        im_shell_printf("%s: allocation of %u bytes failed\r\n", command,
                        (unsigned int)(params_length + verify_length));
        return IM_ERR_NO_MEMORY;
    }
    params_bytes = (const uint8_t *)params;
    verify = (uint8_t *)params + params_length;

    ret = im_sfc_init(&sfc, &sfc_config);
    if (ret != IM_OK) {
        im_shell_printf("%s: SFC init for the parameter block failed status=%d\r\n",
                        command, (int)ret);
        sys_cache_free(params);
        return ret;
    }

    ret = im_shell_sfc_cdt_build(&sfc, &s_shell_sfc_nor_bootstrap);
    if (ret != IM_OK) {
        im_shell_printf("%s: CDT chain build failed status=%d\r\n", command,
                        (int)ret);
        goto out;
    }

    ret = im_shell_sfc_cdt_xfer(&sfc, IM_SHELL_SFC_CDT_READ_ID,
                                HAL_SFC_DIRECTION_READ, true, 0U, id,
                                (uint32_t)sizeof(id));
    if (ret != IM_OK) {
        im_shell_printf("%s: chip ID read failed status=%d\r\n", command,
                        (int)ret);
        goto out;
    }
    chip_id = ((uint32_t)id[0] << 16) | ((uint32_t)id[1] << 8) | (uint32_t)id[2];
    chip = im_shell_sfc_nor_chip_find(chip_id);
    im_shell_printf("%s: chip ID 0x%06x (%s)\r\n", command,
                    (unsigned int)chip_id,
                    (chip != NULL) ? chip->name : "not in the built-in table");
    if (chip == NULL) {
        im_shell_printf("     write the parameter block with the Burner tool\r\n");
        ret = IM_ERR_NOT_FOUND;
        goto out;
    }

    /* The command table of the detected part replaces the bootstrap one, so the
     * block that is written describes the part that is really fitted. */
    ret = im_shell_sfc_cdt_build(&sfc, chip);
    if (ret != IM_OK) {
        im_shell_printf("%s: CDT chain rebuild failed status=%d\r\n", command,
                        (int)ret);
        goto out;
    }

    ret = im_shell_sfc_cdt_xfer(&sfc, IM_SHELL_SFC_CDT_WREN_ERASE,
                                HAL_SFC_DIRECTION_READ, false, param_offset,
                                NULL, 0U);
    if (ret != IM_OK) {
        im_shell_printf("%s: parameter sector erase @0x%06x failed status=%d\r\n",
                        command, (unsigned int)param_offset, (int)ret);
        goto out;
    }

    im_shell_sfc_nor_params_fill(params, chip);
    for (offset = 0U; offset < params_length; offset += chunk) {
        chunk = params_length - offset;
        if (chunk > IM_SHELL_SFC_PARAM_PAGE_SIZE) {
            chunk = IM_SHELL_SFC_PARAM_PAGE_SIZE;
        }
        ret = im_shell_sfc_cdt_xfer(&sfc, IM_SHELL_SFC_CDT_WREN,
                                    HAL_SFC_DIRECTION_WRITE, true,
                                    param_offset + offset,
                                    (uint8_t *)&params_bytes[offset], chunk);
        if (ret != IM_OK) {
            im_shell_printf("%s: parameter write @0x%06x failed status=%d\r\n",
                            command, (unsigned int)(param_offset + offset),
                            (int)ret);
            goto out;
        }
    }

    (void)memset(verify, 0, verify_length);
    ret = im_shell_sfc_cdt_xfer(&sfc, IM_SHELL_SFC_CDT_READ,
                                HAL_SFC_DIRECTION_READ, true, param_offset,
                                verify, verify_length);
    if (ret != IM_OK) {
        im_shell_printf("%s: parameter verify read failed status=%d\r\n",
                        command, (int)ret);
        goto out;
    }
    for (index = 0U; index < verify_length; index++) {
        if (verify[index] != params_bytes[index]) {
            im_shell_printf("%s: parameter verify failed at byte %u: "
                            "wrote 0x%02x read 0x%02x\r\n", command,
                            (unsigned int)index,
                            (unsigned int)params_bytes[index],
                            (unsigned int)verify[index]);
            ret = IM_ERR_IO;
            goto out;
        }
    }
    im_shell_printf("%s: parameter block written: %u bytes @0x%06x "
                    "(command table + %s partition)\r\n", command,
                    (unsigned int)params_length, (unsigned int)param_offset,
                    IM_SHELL_SFC_DATA_PARTITION);

out:
    (void)im_sfc_deinit(&sfc);
    sys_cache_free(params);

    return ret;
}

/* The partition devices are a file-system step, so a NOR stack that came up
 * outside the DFS startup path (parameter block written by this shell) has a
 * READY device whose partitions have no device entry and every mount would
 * fail. Registering them is idempotent, hence done on both paths. */
static error_code_t im_shell_sfc_fs_nor_devices_register(const char *command)
{
    im_mtd_t *mtd = im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT);
    error_code_t ret;

    if (mtd == NULL) {
        im_shell_printf("%s: NOR device is not ready\r\n", command);
        return IM_ERR_NOT_READY;
    }

    ret = im_mtd_block_devices_register(mtd);
    if (ret != IM_OK) {
        im_shell_printf("%s: NOR partition devices register failed status=%d\r\n",
                        command, (int)ret);
    }

    return ret;
}

/* Bring the SDK NOR device up: an already valid parameter block leaves the
 * device READY and nothing is written, otherwise the block is programmed first
 * and the board device is built again from it. Either way the partition
 * devices are registered before the file-system layer runs. */
static error_code_t im_shell_sfc_fs_nor_prepare(const char *command)
{
    error_code_t ret;

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if ((ret == IM_OK) &&
        (im_sfc_device_nor_get(IM_SFC_DEVICE_ID_DEFAULT) != NULL)) {
        return im_shell_sfc_fs_nor_devices_register(command);
    }

    im_shell_printf("%s: NOR parameter block is missing or invalid, writing it\r\n",
                    command);

    ret = im_shell_sfc_nor_params_write(command);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if ((ret != IM_OK) ||
        (im_sfc_device_nor_get(IM_SFC_DEVICE_ID_DEFAULT) == NULL)) {
        im_shell_printf("%s: NOR device start after the parameter write failed "
                        "status=%d\r\n", command, (int)ret);
        return (ret != IM_OK) ? ret : IM_ERR_NOT_READY;
    }

    ret = im_shell_sfc_fs_nor_devices_register(command);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
/* Copy the parameter block out of the chip page by page, because a mid-layer
 * transfer never crosses a page. */
static error_code_t im_shell_sfc_nand_params_read(const char *command,
                                                  im_sfc_nand_t *nand,
                                                  uint32_t param_offset,
                                                  uint32_t block_size,
                                                  uint8_t *params_bytes,
                                                  uint32_t params_length)
{
    uint32_t done = 0U;
    uint32_t offset;
    uint32_t page_remaining;
    uint32_t chunk;
    error_code_t ret;

    while (done < params_length) {
        offset = param_offset + done;
        page_remaining = nand->flash_info.page_size -
                         (offset % nand->flash_info.page_size);
        chunk = params_length - done;
        if (chunk > page_remaining) {
            chunk = page_remaining;
        }
        ret = im_sfc_nand_read(nand, offset / block_size,
                               (offset / nand->flash_info.page_size) %
                                   nand->flash_info.pages_per_block,
                               offset % nand->flash_info.page_size,
                               &params_bytes[done], chunk, 0U);
        if (ret != IM_OK) {
            im_shell_printf("%s: parameter block read @0x%06x failed status=%d\r\n",
                            command, (unsigned int)offset, (int)ret);
            return ret;
        }
        done += chunk;
    }

    return IM_OK;
}

/* Erase the block and program the partition table the way the stress case
 * does; the caller only gets here when the magic does not match. */
static error_code_t im_shell_sfc_nand_params_program(const char *command,
                                                     im_sfc_nand_t *nand,
                                                     uint32_t param_offset,
                                                     uint32_t block_size,
                                                     im_sfc_nand_burner_params_t *params,
                                                     uint32_t params_length)
{
    uint8_t *params_bytes = (uint8_t *)params;
    uint32_t block = param_offset / block_size;
    uint32_t done = 0U;
    uint32_t offset;
    uint32_t page_remaining;
    uint32_t chunk;
    bool is_bad = false;
    error_code_t ret;

    ret = im_sfc_nand_is_bad_block(nand, block, &is_bad);
    if ((ret != IM_OK) || is_bad) {
        im_shell_printf("%s: parameter block %u is unusable status=%d\r\n",
                        command, (unsigned int)block, (int)ret);
        return (ret != IM_OK) ? ret : IM_ERR_IO;
    }

    ret = im_sfc_nand_erase(nand, block, 0U);
    if (ret != IM_OK) {
        im_shell_printf("%s: parameter block %u erase failed status=%d\r\n",
                        command, (unsigned int)block, (int)ret);
        return ret;
    }

    (void)memset(params, 0, params_length);
    params->magic = IM_SFC_NAND_MAGIC;
    params->partition_num = 1;
    (void)snprintf(params->partition[0].name, sizeof(params->partition[0].name),
                   "%s", IM_SHELL_SFC_DATA_PARTITION);
    params->partition[0].offset = IM_SHELL_SFC_NAND_DATA_BLOCK * block_size;
    params->partition[0].size =
        (nand->flash_info.block_count - IM_SHELL_SFC_NAND_DATA_BLOCK) * block_size;

    while (done < params_length) {
        offset = param_offset + done;
        page_remaining = nand->flash_info.page_size -
                         (offset % nand->flash_info.page_size);
        chunk = params_length - done;
        if (chunk > page_remaining) {
            chunk = page_remaining;
        }
        ret = im_sfc_nand_write(nand, offset / block_size,
                                (offset / nand->flash_info.page_size) %
                                    nand->flash_info.pages_per_block,
                                offset % nand->flash_info.page_size,
                                &params_bytes[done], chunk, 0U);
        if (ret != IM_OK) {
            im_shell_printf("%s: parameter write @0x%06x failed status=%d\r\n",
                            command, (unsigned int)offset, (int)ret);
            return ret;
        }
        done += chunk;
    }
    im_shell_printf("%s: parameter block written: %u bytes @0x%06x "
                    "(1 %s partition @block %u)\r\n", command,
                    (unsigned int)params_length, (unsigned int)param_offset,
                    IM_SHELL_SFC_DATA_PARTITION,
                    (unsigned int)IM_SHELL_SFC_NAND_DATA_BLOCK);

    return IM_OK;
}

/* Re-init so the partition snapshot is parsed from the block that is on the
 * chip now, and hand the first partition of the fresh table back. */
static error_code_t im_shell_sfc_nand_device_rebuild(const char *command,
                                                     im_sfc_nand_t **nand_out,
                                                     const im_sfc_nand_partition_t **part_out)
{
    im_sfc_nand_t *nand;
    error_code_t ret;

    ret = im_sfc_device_stop(IM_SFC_DEVICE_ID_DEFAULT);
    if (ret != IM_OK) {
        im_shell_printf("%s: NAND device stop before re-init failed status=%d\r\n",
                        command, (int)ret);
        return ret;
    }
    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if (ret != IM_OK) {
        im_shell_printf("%s: NAND re-init failed status=%d\r\n", command,
                        (int)ret);
        return ret;
    }
    nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
    if (nand == NULL) {
        im_shell_printf("%s: NAND device is not ready after the re-init\r\n",
                        command);
        return IM_ERR_NOT_READY;
    }
    if ((nand->partitions.num_partition_info == 0U) ||
        (nand->partitions.partition[0].name[0] == '\0')) {
        im_shell_printf("%s: NAND partition table is empty after the re-init\r\n",
                        command);
        return IM_ERR_NOT_FOUND;
    }
    *nand_out = nand;
    *part_out = &nand->partitions.partition[0];

    return IM_OK;
}

/* Rebuild the MTD partition table and register the partition device again: the
 * initial filesystem setup registered the devices of the previous table. */
static error_code_t im_shell_sfc_nand_partition_register(const char *command,
                                                         im_mtd_t *mtd,
                                                         im_sfc_nand_t *nand,
                                                         const im_sfc_nand_partition_t *part)
{
    uint32_t partition_index = UINT32_MAX;
    uint32_t index;
    error_code_t ret;

    if (device_find(part->name) != NULL) {
        ret = im_mtd_nand_device_unregister(part->name);
        if (ret != IM_OK) {
            im_shell_printf("%s: NAND device unregister(%s) failed status=%d\r\n",
                            command, part->name, (int)ret);
            return ret;
        }
    }
    ret = im_mtd_detach(mtd);
    if (ret != IM_OK) {
        im_shell_printf("%s: MTD detach failed status=%d\r\n", command,
                        (int)ret);
        return ret;
    }
    ret = im_mtd_raw_attach(mtd, nand);
    if (ret != IM_OK) {
        im_shell_printf("%s: MTD raw attach failed status=%d\r\n", command,
                        (int)ret);
        return ret;
    }

    for (index = 0U; index < mtd->partition_count; index++) {
        if (strcmp(mtd->partition[index].name, part->name) == 0) {
            partition_index = index;
            break;
        }
    }
    if (partition_index == UINT32_MAX) {
        im_shell_printf("%s: partition %s is missing after the re-attach\r\n",
                        command, part->name);
        return IM_ERR_NOT_FOUND;
    }

    ret = im_mtd_nand_device_register(part->name, mtd, partition_index);
    if (ret != IM_OK) {
        im_shell_printf("%s: NAND device register(%s) failed status=%d\r\n",
                        command, part->name, (int)ret);
        return ret;
    }
    im_shell_printf("%s: NAND partition device %s offset=%lu size=%lu\r\n",
                    command, part->name, (unsigned long)part->offset,
                    (unsigned long)part->size);

    return IM_OK;
}

/* Program the partition table the way the stress case does and bring the
 * partition device up on the table that is on the chip now: read the block
 * back, rewrite it when the magic does not match, re-init the device so the
 * new table is parsed, and register the partition device again. */
static error_code_t im_shell_sfc_nand_params_write(const char *command)
{
    im_sfc_nand_burner_params_t *params;
    im_sfc_nand_config_t nand_config;
    const im_sfc_nand_partition_t *part;
    im_sfc_nand_t *nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
    im_mtd_t *mtd = im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT);
    uint32_t params_length = (uint32_t)sizeof(im_sfc_nand_burner_params_t);
    uint32_t param_offset;
    uint32_t block_size;
    error_code_t ret;

    if ((nand == NULL) || (mtd == NULL)) {
        im_shell_printf("%s: NAND device is not ready\r\n", command);
        return IM_ERR_NOT_READY;
    }

    (void)im_sfc_nand_config_default(&nand_config);
    param_offset = nand_config.param_offset;

    block_size = nand->flash_info.page_size * nand->flash_info.pages_per_block;
    if ((block_size == 0U) || (nand->flash_info.page_size == 0U)) {
        im_shell_printf("%s: NAND geometry is invalid\r\n", command);
        return IM_ERR_INVALID_STATE;
    }

    /* The parameter block is too large for a shell stack that may be as small
     * as a kilobyte. */
    params = sys_cache_aligned_malloc(params_length);
    if (params == NULL) {
        im_shell_printf("%s: allocation of %u bytes failed\r\n", command,
                        (unsigned int)params_length);
        return IM_ERR_NO_MEMORY;
    }

    (void)memset(params, 0, params_length);
    ret = im_shell_sfc_nand_params_read(command, nand, param_offset, block_size,
                                        (uint8_t *)params, params_length);
    if (ret != IM_OK) {
        goto out;
    }

    if (params->magic == IM_SFC_NAND_MAGIC) {
        im_shell_printf("%s: NAND parameter block is already valid\r\n",
                        command);
    } else {
        ret = im_shell_sfc_nand_params_program(command, nand, param_offset,
                                               block_size, params,
                                               params_length);
        if (ret != IM_OK) {
            goto out;
        }
    }

    ret = im_shell_sfc_nand_device_rebuild(command, &nand, &part);
    if (ret == IM_OK) {
        mtd = im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT);
        if (mtd == NULL) {
            im_shell_printf("%s: NAND MTD is not ready after the re-init\r\n",
                            command);
            ret = IM_ERR_NOT_READY;
        } else {
            ret = im_shell_sfc_nand_partition_register(command, mtd, nand, part);
        }
    }

out:
    sys_cache_free(params);

    return ret;
}

/* Bring the SDK NAND device up: a partition table that is already parsed means
 * the parameter block is valid, otherwise the block is written first like the
 * stress case does. */
static error_code_t im_shell_sfc_fs_nand_prepare(const char *command)
{
    im_sfc_nand_t *nand;
    error_code_t ret;

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if (ret != IM_OK) {
        im_shell_printf("%s: NAND device start failed status=%d\r\n", command,
                        (int)ret);
        return ret;
    }

    nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
    if (nand == NULL) {
        im_shell_printf("%s: NAND device is not ready\r\n", command);
        return IM_ERR_NOT_READY;
    }
    if (nand->partitions.num_partition_info != 0U) {
        return IM_OK;
    }

    im_shell_printf("%s: NAND parameter block is missing or invalid, writing it\r\n",
                    command);

    ret = im_shell_sfc_nand_params_write(command);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
#else
#endif
/* Bring up everything a file-system command needs: the Flash stack, the
 * partition device of the target path and the volume itself. Steps that are
 * already done are skipped, so a flash that is fully initialized is never
 * written to. */
static error_code_t im_shell_sfc_fs_prepare(const char *command, const char *path)
{
    error_code_t ret;

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    im_sfc_nor_t *nor;
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    im_sfc_nand_t *nand;
#else
    (void)command;
    (void)path;

    return IM_ERR_UNSUPPORTED;
#endif

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    ret = im_shell_sfc_fs_nor_prepare(command);
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    ret = im_shell_sfc_fs_nand_prepare(command);
#endif
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_shell_sfc_fs_layer_init(command);
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    nor = im_sfc_device_nor_get(IM_SFC_DEVICE_ID_DEFAULT);
    if ((nor == NULL) || (nor->partitions.num_partition_info == 0U)) {
        im_shell_printf("%s: NOR partition table is empty\r\n", command);
        return IM_ERR_NOT_FOUND;
    }

    return im_shell_sfc_fs_mount(command, path, nor->partitions.partition[0].name);
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
    if ((nand == NULL) || (nand->partitions.num_partition_info == 0U)) {
        im_shell_printf("%s: NAND partition table is empty\r\n", command);
        return IM_ERR_NOT_FOUND;
    }

    return im_shell_sfc_fs_mount(command, path, nand->partitions.partition[0].name);
#endif
}

static void im_shell_sfc_usage_fs(const char *command, bool is_write)
{
    if (is_write) {
        im_shell_printf("usage: %s <path> <offset> <length> [byte ...]\r\n",
                        command);
    } else {
        im_shell_printf("usage: %s <path> <offset> <length>\r\n", command);
    }
    im_shell_printf("       path     file on a mounted volume, e.g. /data/test.bin\r\n");
    im_shell_printf("       offset   file offset in bytes\r\n");
    im_shell_printf("       length   bytes to move, 1..%u\r\n",
                    (unsigned int)IM_SHELL_SFC_MAX_LENGTH);
    im_shell_printf("       note     the Flash stack is brought up first: a missing\r\n");
    im_shell_printf("                parameter block is written and /<partition> is\r\n");
    im_shell_printf("                mounted on demand, and nothing is written when the\r\n");
    im_shell_printf("                block is already valid\r\n");
    if (!is_write) {
        return;
    }
    im_shell_printf("       byte     payload bytes (0x00..0xff); they repeat over the\r\n");
    im_shell_printf("                whole range, the default is an offset-derived ramp\r\n");
    im_shell_printf("       note     the file is created when missing and extended when\r\n");
    im_shell_printf("                needed\r\n");
}

/* Extend a file up to @p offset so a write behind the end of the file starts
 * from defined content instead of a file-system-defined gap. */
static int im_shell_sfc_fs_fill_gap(int fd, uint64_t offset)
{
    static const uint8_t zeros[IM_SHELL_SFC_GAP_CHUNK];
    uint64_t remaining = offset;
    int ret;

    while (remaining > 0U) {
        uint32_t chunk = (remaining > sizeof(zeros)) ? (uint32_t)sizeof(zeros)
                                                    : (uint32_t)remaining;

        ret = write(fd, zeros, chunk);
        if (ret != (int)chunk) {
            return -1;
        }
        remaining -= chunk;
    }

    return 0;
}

static int im_shell_sfc_fs_command(int argc, char *argv[], bool is_write)
{
    const char *path;
    uint8_t *buffer;
    uint64_t offset;
    uint32_t length;
    uint32_t payload_size = 0U;
    uint32_t index;
    uint32_t done = 0U;
    uint32_t value;
    off_t size;
    error_code_t status;
    int fd;
    int ret;

    if ((argc < 4) || !im_shell_sfc_parse_u64(argv[2], &offset) ||
        !im_shell_sfc_parse_u32(argv[3], &length) || (length == 0U) ||
        (length > IM_SHELL_SFC_MAX_LENGTH) ||
        (offset > ((uint64_t)INT32_MAX - (uint64_t)length)) ||
        (!is_write && (argc != 4))) {
        im_shell_printf("%s: invalid arguments\r\n", argv[0]);
        im_shell_sfc_usage_fs(argv[0], is_write);
        return -(int)IM_ERR_INVALID_PARAM;
    }
    path = argv[1];
    if (is_write) {
        payload_size = (uint32_t)(argc - IM_SHELL_SFC_FIRST_DATA_ARG);
        if (payload_size > length) {
            im_shell_printf("%s: %u payload bytes exceed the %u-byte length\r\n",
                            argv[0], (unsigned int)payload_size,
                            (unsigned int)length);
            im_shell_sfc_usage_fs(argv[0], true);
            return -(int)IM_ERR_INVALID_PARAM;
        }
    }

    status = im_shell_sfc_fs_prepare(argv[0], path);
    if (status != IM_OK) {
        return -(int)status;
    }

    buffer = sys_cache_aligned_malloc(length);
    if (buffer == NULL) {
        im_shell_printf("%s: allocation of %u bytes failed\r\n", argv[0],
                        (unsigned int)length);
        return -(int)IM_ERR_NO_MEMORY;
    }

    if (is_write) {
        for (index = 0U; index < payload_size; index++) {
            if (!im_shell_sfc_parse_u32(argv[IM_SHELL_SFC_FIRST_DATA_ARG + index],
                                        &value) || (value > UINT8_MAX)) {
                im_shell_printf("%s: payload byte %u is invalid\r\n", argv[0],
                                (unsigned int)index);
                sys_cache_free(buffer);
                im_shell_sfc_usage_fs(argv[0], true);
                return -(int)IM_ERR_INVALID_PARAM;
            }
            buffer[index] = (uint8_t)value;
        }
        im_shell_sfc_pattern_fill(buffer, length, (uint32_t)offset, payload_size);
    }

    fd = open(path, is_write ? (O_RDWR | O_CREAT) : O_RDONLY, 0666);
    if (fd < 0) {
        im_shell_printf("%s: open %s failed error=%d\r\n", argv[0], path,
                        im_dfs_get_errno());
        sys_cache_free(buffer);
        return -(int)IM_ERR_IO;
    }

    if (is_write) {
        size = lseek(fd, 0, SEEK_END);
        if ((size < 0) || ((uint64_t)size < offset &&
                           (im_shell_sfc_fs_fill_gap(fd, offset - (uint64_t)size) < 0))) {
            im_shell_printf("%s: %s extend failed error=%d\r\n", argv[0], path,
                            im_dfs_get_errno());
            (void)close(fd);
            sys_cache_free(buffer);
            return -(int)IM_ERR_IO;
        }
    }
    if (lseek(fd, (off_t)offset, SEEK_SET) < 0) {
        im_shell_printf("%s: seek %s to %llu failed error=%d\r\n", argv[0], path,
                        (unsigned long long)offset, im_dfs_get_errno());
        (void)close(fd);
        sys_cache_free(buffer);
        return -(int)IM_ERR_IO;
    }

    while (done < length) {
        ret = is_write ? write(fd, &buffer[done], length - done)
                       : read(fd, &buffer[done], length - done);
        if (ret <= 0) {
            break;
        }
        done += (uint32_t)ret;
    }
    if (close(fd) < 0) {
        im_shell_printf("%s: close %s failed error=%d\r\n", argv[0], path,
                        im_dfs_get_errno());
        done = 0U;
    }

    if (done != length) {
        im_shell_printf("%s: %s %s moved %u of %u bytes @%llu\r\n", argv[0],
                        is_write ? "write" : "read", path, (unsigned int)done,
                        (unsigned int)length, (unsigned long long)offset);
        if (!is_write && (done > 0U)) {
            im_shell_sfc_dump(buffer, done);
        }
        sys_cache_free(buffer);
        return -(int)IM_ERR_IO;
    }

    im_shell_printf("%s: %s %u bytes @%llu of %s checksum=0x%08x\r\n", argv[0],
                    is_write ? "wrote" : "read", (unsigned int)length,
                    (unsigned long long)offset, path,
                    (unsigned int)im_shell_sfc_checksum(buffer, length));
    if (!is_write) {
        im_shell_sfc_dump(buffer, length);
    }
    sys_cache_free(buffer);

    return 0;
}

static int im_shell_sfc_fs_read_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_fs_command(argc, argv, false);
}

static int im_shell_sfc_fs_write_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    return im_shell_sfc_fs_command(argc, argv, true);
}
#endif

#define SFC_COMMAND(_name, _usage, _help, _handler) \
    { .name = (_name), .usage = (_usage), .help = (_help), \
      .handler = (_handler), .user_ctx = NULL }

static const im_shell_command_t s_sfc_commands[] = {
#if defined(CONFIG_DFS)
    SFC_COMMAND("sfc_fs_read",
                "sfc_fs_read <path> <offset> <length>",
                "read bytes through the file system and dump them",
                im_shell_sfc_fs_read_handler),
    SFC_COMMAND("sfc_fs_write",
                "sfc_fs_write <path> <offset> <length> [byte ...]",
                "write bytes through the file system",
                im_shell_sfc_fs_write_handler),
#endif
    SFC_COMMAND("sfc_nor_dma_read",
                "sfc_nor_dma_read <address> <length> <1|4>",
                "read NOR Flash through the SFC mid layer on the DMA path",
                im_shell_sfc_nor_dma_read_handler),
    SFC_COMMAND("sfc_nor_dma_write",
                "sfc_nor_dma_write <address> <length> <1|4> [byte ...]",
                "write NOR Flash through the SFC mid layer on the DMA path",
                im_shell_sfc_nor_dma_write_handler),
    SFC_COMMAND("sfc_nor_cpu_read",
                "sfc_nor_cpu_read <address> <length> <1|4>",
                "read NOR Flash through the SFC mid layer on the CPU path",
                im_shell_sfc_nor_cpu_read_handler),
    SFC_COMMAND("sfc_nor_cpu_write",
                "sfc_nor_cpu_write <address> <length> <1|4> [byte ...]",
                "write NOR Flash through the SFC mid layer on the CPU path",
                im_shell_sfc_nor_cpu_write_handler),
    SFC_COMMAND("sfc_nand_dma_read",
                "sfc_nand_dma_read <block> <page> <column> <length> <1|4>",
                "read a NAND page through the SFC mid layer on the DMA path",
                im_shell_sfc_nand_dma_read_handler),
    SFC_COMMAND("sfc_nand_dma_write",
                "sfc_nand_dma_write <block> <page> <column> <length> <1|4> "
                "[byte ...]",
                "write a NAND page through the SFC mid layer on the DMA path",
                im_shell_sfc_nand_dma_write_handler),
    SFC_COMMAND("sfc_nand_cpu_read",
                "sfc_nand_cpu_read <block> <page> <column> <length> <1|4>",
                "read a NAND page through the SFC mid layer on the CPU path",
                im_shell_sfc_nand_cpu_read_handler),
    SFC_COMMAND("sfc_nand_cpu_write",
                "sfc_nand_cpu_write <block> <page> <column> <length> <1|4> "
                "[byte ...]",
                "write a NAND page through the SFC mid layer on the CPU path",
                im_shell_sfc_nand_cpu_write_handler),
    SFC_COMMAND("sfc_nand_erase",
                "sfc_nand_erase <block> [count]",
                "erase one NAND block or a run of blocks",
                im_shell_sfc_nand_erase_handler),
};

error_code_t im_shell_cmd_sfc_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < (sizeof(s_sfc_commands) / sizeof(s_sfc_commands[0]));
         index++) {
        ret = im_shell_register_command(&s_sfc_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}
