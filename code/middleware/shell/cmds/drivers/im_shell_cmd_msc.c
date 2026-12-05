#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <im_msc.h>

static void msc_usage(const char *command)
{
    if (command != NULL && strcmp(command, "msc_read") == 0)
        im_shell_printf("usage: msc_read <ctrl_id> <start_addr> <size>\r\n");
    else
        im_shell_printf("usage: msc_write <ctrl_id> <start_addr> <byte...>\r\n");
}

static bool parse_u64(const char *text, uint64_t *out)
{
    char *end;
    unsigned long long value;

    if (text == NULL || out == NULL || text[0] == '\0')
        return false;
    value = strtoull(text, &end, 0);
    if (end == text || *end != '\0')
        return false;
    *out = (uint64_t)value;
    return true;
}

static bool parse_u32(const char *text, uint32_t *out)
{
    uint64_t value;

    if (!parse_u64(text, &value) || value > UINT32_MAX)
        return false;
    *out = (uint32_t)value;
    return true;
}

static int report_status(const char *operation, uint32_t ctrl_id,
                         error_code_t status)
{
    im_shell_printf("%s failed: ctrl=%lu status=%d\r\n", operation,
                    (unsigned long)ctrl_id, (int)status);
    return -(int)status;
}

static error_code_t block_get(uint32_t ctrl_id, im_msc_blk_t **block_out,
                              im_msc_blk_info_t *info_out)
{
    im_msc_device_t *device = im_msc_device_get(ctrl_id);
    error_code_t status;

    if (device == NULL)
        return IM_ERR_NO_DEVICE;
    status = im_msc_blk_get(device, block_out);
    if (status != IM_OK)
        return status;
    return im_msc_blk_info_get(*block_out, info_out);
}

static error_code_t byte_range_get(const im_msc_blk_info_t *info,
                                   uint64_t start, uint32_t size,
                                   uint64_t *first_lba_out,
                                   uint32_t *block_count_out,
                                   uint32_t *first_offset_out)
{
    uint64_t capacity;
    uint64_t end;
    uint64_t last_lba;
    uint32_t block_size;

    if (info == NULL || first_lba_out == NULL || block_count_out == NULL ||
        first_offset_out == NULL || size == 0U)
        return IM_ERR_INVALID_PARAM;
    block_size = info->geometry.logical_block_size;
    if (block_size == 0U || info->geometry.block_count >
        UINT64_MAX / block_size)
        return IM_ERR_INVALID_PARAM;
    capacity = info->geometry.block_count * block_size;
    if (start >= capacity || size > capacity - start)
        return IM_ERR_INVALID_PARAM;
    end = start + size;
    *first_lba_out = start / block_size;
    last_lba = (end - 1U) / block_size;
    if (last_lba - *first_lba_out + 1U > UINT32_MAX)
        return IM_ERR_INVALID_PARAM;
    *block_count_out = (uint32_t)(last_lba - *first_lba_out + 1U);
    *first_offset_out = (uint32_t)(start % block_size);
    return IM_OK;
}

static int cmd_msc_read(int argc, char **argv, void *context)
{
    im_msc_blk_t *block;
    im_msc_blk_info_t info;
    uint64_t start;
    uint64_t first_lba;
    uint32_t ctrl_id;
    uint32_t size;
    uint32_t block_count;
    uint32_t first_offset;
    uint32_t completed = 0U;
    uint32_t allocation_size;
    uint32_t index;
    uint8_t *buffer;
    error_code_t status;

    (void)context;
    if (argc != 4 || !parse_u32(argv[1], &ctrl_id) ||
        !parse_u64(argv[2], &start) || !parse_u32(argv[3], &size) ||
        size == 0U) {
        im_shell_printf("msc_read failed: invalid arguments\r\n");
        msc_usage(argv[0]);
        return -(int)IM_ERR_INVALID_PARAM;
    }
    status = block_get(ctrl_id, &block, &info);
    if (status != IM_OK)
        return report_status("msc_read", ctrl_id, status);
    status = byte_range_get(&info, start, size, &first_lba, &block_count,
                            &first_offset);
    if (status != IM_OK)
        return report_status("msc_read range", ctrl_id, status);
    if (block_count > UINT32_MAX / info.geometry.logical_block_size)
        return report_status("msc_read range", ctrl_id,
                             IM_ERR_INVALID_PARAM);
    allocation_size = block_count * info.geometry.logical_block_size;
    buffer = malloc(allocation_size);
    if (buffer == NULL)
        return report_status("msc_read allocation", ctrl_id,
                             IM_ERR_NO_MEMORY);
    status = im_msc_blk_read(block, first_lba, block_count, buffer,
                             &completed);
    if (status == IM_OK && completed != block_count)
        status = IM_ERR_IO;
    if (status == IM_OK) {
        for (index = 0U; index < size; ++index)
            im_shell_printf("%02x%s", buffer[first_offset + index],
                            (index & 15U) == 15U ? "\r\n" : " ");
        if ((size & 15U) != 0U)
            im_shell_printf("\r\n");
    }
    free(buffer);
    return status == IM_OK ? 0 : report_status("msc_read", ctrl_id, status);
}

static int cmd_msc_write(int argc, char **argv, void *context)
{
    im_msc_blk_t *block;
    im_msc_blk_info_t info;
    uint64_t start;
    uint64_t first_lba;
    uint64_t lba;
    uint32_t ctrl_id;
    uint32_t size;
    uint32_t block_count;
    uint32_t first_offset;
    uint32_t payload_offset = 0U;
    uint32_t block_index;
    uint32_t completed;
    uint32_t value;
    uint8_t *payload;
    uint8_t *scratch;
    error_code_t status;

    (void)context;
    if (argc < 4 || !parse_u32(argv[1], &ctrl_id) ||
        !parse_u64(argv[2], &start)) {
        im_shell_printf("msc_write failed: invalid arguments\r\n");
        msc_usage(argv[0]);
        return -(int)IM_ERR_INVALID_PARAM;
    }
    size = (uint32_t)(argc - 3);
    payload = malloc(size);
    if (payload == NULL)
        return report_status("msc_write allocation", ctrl_id,
                             IM_ERR_NO_MEMORY);
    for (block_index = 0U; block_index < size; ++block_index) {
        if (!parse_u32(argv[block_index + 3U], &value) || value > UINT8_MAX) {
            free(payload);
            im_shell_printf("msc_write failed: byte %lu is invalid\r\n",
                            (unsigned long)block_index);
            msc_usage(argv[0]);
            return -(int)IM_ERR_INVALID_PARAM;
        }
        payload[block_index] = (uint8_t)value;
    }
    status = block_get(ctrl_id, &block, &info);
    if (status != IM_OK)
        goto out;
    status = byte_range_get(&info, start, size, &first_lba, &block_count,
                            &first_offset);
    if (status != IM_OK)
        goto out;
    scratch = malloc(info.geometry.logical_block_size);
    if (scratch == NULL) {
        status = IM_ERR_NO_MEMORY;
        goto out;
    }
    for (block_index = 0U; block_index < block_count; ++block_index) {
        uint32_t offset = block_index == 0U ? first_offset : 0U;
        uint32_t chunk = info.geometry.logical_block_size - offset;
        const uint8_t *write_buffer;

        if (chunk > size - payload_offset)
            chunk = size - payload_offset;
        lba = first_lba + block_index;
        if (offset != 0U || chunk != info.geometry.logical_block_size) {
            status = im_msc_blk_read(block, lba, 1U, scratch, &completed);
            if (status != IM_OK || completed != 1U) {
                if (status == IM_OK)
                    status = IM_ERR_IO;
                im_shell_printf("msc_write failed: read-modify-read lba=%llu status=%d\r\n",
                                (unsigned long long)lba, (int)status);
                break;
            }
            memcpy(scratch + offset, payload + payload_offset, chunk);
            write_buffer = scratch;
        } else {
            write_buffer = payload + payload_offset;
        }
        status = im_msc_blk_write(block, lba, 1U, write_buffer, &completed);
        if (status != IM_OK || completed != 1U) {
            if (status == IM_OK)
                status = IM_ERR_IO;
            im_shell_printf("msc_write failed: write lba=%llu status=%d\r\n",
                            (unsigned long long)lba, (int)status);
            break;
        }
        payload_offset += chunk;
    }
    free(scratch);
out:
    free(payload);
    return status == IM_OK ? 0 : report_status("msc_write", ctrl_id, status);
}

static const im_shell_command_t s_commands[] = {
    { "msc_read", "msc_read <ctrl_id> <start_addr> <size>",
      "read bytes from an MSC device", cmd_msc_read, NULL },
    { "msc_write", "msc_write <ctrl_id> <start_addr> <byte...>",
      "write bytes to an MSC device", cmd_msc_write, NULL },
};

error_code_t im_shell_cmd_msc_register(void)
{
    uint32_t index;

    for (index = 0U; index < sizeof(s_commands) / sizeof(s_commands[0]);
         ++index) {
        error_code_t status = im_shell_register_command(&s_commands[index]);

        if (status != IM_OK)
            return status;
    }
    return IM_OK;
}
