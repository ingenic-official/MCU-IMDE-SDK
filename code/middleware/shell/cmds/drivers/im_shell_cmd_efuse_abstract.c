/**
 * @file im_shell_cmd_efuse_abstract.c
 * @brief 面向硬件校验的只读 EFUSE 分区命令。
 *
 * 使用方法：
 *
 *   1. efuse_segments
 *     列出分区编号、名称、OTP 字节范围、长度和 AHB 映射范围。
 *
 *   2. efuse_show <segment|number> [byte_offset] [size]
 *     [efuse_show all]
 *      efuse_show <分区名|段号> <分区内字节偏移> <读取长度>
 *     读取指定分区的原始字节。byte_offset 相对于分区起始地址。
 *     未指定 size 时，显示从 byte_offset 到分区末尾的全部数据。
 *     efuse_show all 以紧凑表格读取全部 38 个分区的 32 bit 小端数据。
 *     示例：
 *       efuse_show CHIP_ID
 *       efuse_show PROT
 *       efuse_show SPECIAL 0 1
 *       efuse_show 11 0 4
 *
 *     所有分区默认整段读取命令：
 *       efuse_show CHIP_ID
 *       efuse_show PROT
 *       efuse_show SPECIAL
 *       efuse_show PROT_BK
 *       efuse_show RETENT
 *       efuse_show SCBOOT
 *       efuse_show OS_KEY
 *       efuse_show USER_KEY
 *       efuse_show SCBOOT_BK
 *       efuse_show PSRAM_INIT_PROT
 *       efuse_show PSRAM_TYPE
 *       efuse_show PSRAM_CFG_REG
 *       efuse_show PSRAM_TPU
 *       efuse_show PSRAM_TRST
 *       efuse_show PSRAM_TCEM
 *       efuse_show PSRAM_THS_INIT
 *       efuse_show PSRAM_TDPD_INIT
 *       efuse_show PSRAM_THS
 *       efuse_show PSRAM_TXPHS
 *       efuse_show PSRAM_TXHS
 *       efuse_show PSRAM_TDPD
 *       efuse_show PSRAM_TXPDPD
 *       efuse_show PSRAM_TXDPD
 *       efuse_show PSRAM_COMMAND_TIMING
 *       efuse_show PSRAM_RW_LATENCY
 *       efuse_show PSRAM_MR_INIT
 *       efuse_show PSRAM_CSN_DUMMY
 *       efuse_show PSRAM_TCQLZ
 *       efuse_show PSRAM_MEMORY_SPECIAL
 *       efuse_show PSRAM_TRP
 *       efuse_show PSRAM_RWDS_CTRL
 *       efuse_show PSRAM_TRWR
 *       efuse_show PSRAM_RESERVED0
 *       efuse_show PSRAM_RESERVED1
 *       efuse_show PSRAM_RESERVED2
 *       efuse_show RESERVED
 *       efuse_show SPECIAL_BK
 *       efuse_show OSC_TRIM
 *
 *   3. efuse_check <segment|number> <byte_offset> <bit_offset> <bit_count> <expected>
 *      efuse_check <分区名|段号> <分区内字节偏移> <bit起始偏移> <bit数量> <期望值>
 *     将一个小端 bit 字段与硬件预设值进行比较。
 *     参数说明：
 *       segment|number  分区名称，或对照表中 1 - 38 的分区编号
 *       byte_offset     相对于分区起始地址的字节偏移，0 表示第一个字节
 *       bit_offset      相对于 byte_offset 起始 32 bit 小端数据的 bit 偏移
 *       bit_count       要检查的 bit 数，范围为 1 - 32
 *       expected        该 bit 字段的预设值
 *     读取公式：
 *       实际值 = (小端读取值 >> bit_offset) & ((1 << bit_count) - 1)
 *     示例：
 *       efuse_check PROT 0 0 1 0
 *       efuse_check PROT 0 8 1 0
 *       efuse_check SPECIAL 0 0 2 0
 *       efuse_check SPECIAL 0 7 1 0
 *       efuse_check PSRAM_TYPE 0 0 32 0x12345678
 *     匹配结果以 PASS 或 FAIL 结尾；FAIL 时返回 IM_ERR_IO。
 *     [efuse_check all]
 *     读取全部 38 个分区，并与 256 字节期望数组逐字节比较。
 *
 * 分区选择方式：
 *   - 使用 PROT、PSRAM_TYPE 等分区名，不区分大小写。
 *   - 使用对照表中的分区编号，范围为 1 - 38。
 *
 * 安全约束：
 *   本组命令不会以可编程方式打开会话，不会申请 VDDQ 引脚，也不会调用
 *   EFUSE 写接口。对于超过 32 bit 的数据，请使用 efuse_show 读取。
 */
#include "../../im_shell_internal.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "efuse_regs.h"
#include "hal_efuse.h"
#include "im_efuse.h"

#define IM_SHELL_EFUSE_ABSTRACT_BYTES_PER_LINE       4U
#define IM_SHELL_EFUSE_ABSTRACT_MAX_FIELD_BITS       32U
#define IM_SHELL_EFUSE_ABSTRACT_EXPECTED_SIZE        0x100U
#define IM_SHELL_EFUSE_ABSTRACT_GROUP_SEPARATOR      "--------------------------------"

/* !!!按 OTP 绝对字节地址填写期望值；当前全部为 0，!!!占位待测试人员替换!!! shell命令：[efuse_check all]*/
static const uint8_t s_im_shell_efuse_abstract_expected
    [IM_SHELL_EFUSE_ABSTRACT_EXPECTED_SIZE] = {
    /* ------------------ 1. 芯片ID，段1，12字节 ------------------ */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,

    /* ------------------ 2. 保护位，段2，2字节 ------------------ */
    0x00, 0x00,

    /* ------------------ 3. 特殊功能，段3，2字节 ------------------ */
    0x00, 0x00,

    /* ------------------ 4. 保护备份，段4，2字节 ------------------ */
    0x00, 0x00,

    /* ------------------ 5. 保持区，段5，14字节 ------------------ */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    /* ------------------ 6. 密钥区，段6-9，96字节 ------------------ */
    /* 段6 SCBOOT，0x20 - 0x3F */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 段7 OS_KEY，0x40 - 0x4F */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 段8 USER_KEY，0x50 - 0x5F */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 段9 SCBOOT_BK，0x60 - 0x7F */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    /* ------------------ 7. PSRAM保护位，段10，4字节 ------------------ */
    0x00, 0x00, 0x00, 0x00,

    /* ------------------ 8. PSRAM参数区，段11-32，88字节 ------------------ */
    /* 段11 PSRAM_TYPE，0x84 - 0x87 */
    0x00, 0x00, 0x00, 0x00,
    /* 段12 PSRAM_CFG_REG，0x88 - 0x8B */
    0x00, 0x00, 0x00, 0x00,
    /* 段13 PSRAM_TPU，0x8C - 0x8F */
    0x00, 0x00, 0x00, 0x00,
    /* 段14 PSRAM_TRST，0x90 - 0x93 */
    0x00, 0x00, 0x00, 0x00,
    /* 段15 PSRAM_TCEM，0x94 - 0x97 */
    0x00, 0x00, 0x00, 0x00,
    /* 段16 PSRAM_THS_INIT，0x98 - 0x9B */
    0x00, 0x00, 0x00, 0x00,
    /* 段17 PSRAM_TDPD_INIT，0x9C - 0x9F */
    0x00, 0x00, 0x00, 0x00,
    /* 段18 PSRAM_THS，0xA0 - 0xA3 */
    0x00, 0x00, 0x00, 0x00,
    /* 段19 PSRAM_TXPHS，0xA4 - 0xA7 */
    0x00, 0x00, 0x00, 0x00,
    /* 段20 PSRAM_TXHS，0xA8 - 0xAB */
    0x00, 0x00, 0x00, 0x00,
    /* 段21 PSRAM_TDPD，0xAC - 0xAF */
    0x00, 0x00, 0x00, 0x00,
    /* 段22 PSRAM_TXPDPD，0xB0 - 0xB3 */
    0x00, 0x00, 0x00, 0x00,
    /* 段23 PSRAM_TXDPD，0xB4 - 0xB7 */
    0x00, 0x00, 0x00, 0x00,
    /* 段24 PSRAM_COMMAND_TIMING，0xB8 - 0xBB */
    0x00, 0x00, 0x00, 0x00,
    /* 段25 PSRAM_RW_LATENCY，0xBC - 0xBF */
    0x00, 0x00, 0x00, 0x00,
    /* 段26 PSRAM_MR_INIT，0xC0 - 0xC3 */
    0x00, 0x00, 0x00, 0x00,
    /* 段27 PSRAM_CSN_DUMMY，0xC4 - 0xC7 */
    0x00, 0x00, 0x00, 0x00,
    /* 段28 PSRAM_TCQLZ，0xC8 - 0xCB */
    0x00, 0x00, 0x00, 0x00,
    /* 段29 PSRAM_MEMORY_SPECIAL，0xCC - 0xCF */
    0x00, 0x00, 0x00, 0x00,
    /* 段30 PSRAM_TRP，0xD0 - 0xD3 */
    0x00, 0x00, 0x00, 0x00,
    /* 段31 PSRAM_RWDS_CTRL，0xD4 - 0xD7 */
    0x00, 0x00, 0x00, 0x00,
    /* 段32 PSRAM_TRWR，0xD8 - 0xDB */
    0x00, 0x00, 0x00, 0x00,

    /* ------------------ 9. PSRAM保留区，段33-35，12字节 ------------------ */
    /* 段33 PSRAM_RESERVED0，0xDC - 0xDF */
    0x00, 0x00, 0x00, 0x00,
    /* 段34 PSRAM_RESERVED1，0xE0 - 0xE3 */
    0x00, 0x00, 0x00, 0x00,
    /* 段35 PSRAM_RESERVED2，0xE4 - 0xE7 */
    0x00, 0x00, 0x00, 0x00,

    /* ------------------ 10. 保留区，段36，21字节 ------------------ */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,

    /* ------------------ 11. 特殊功能备份，段37，2字节 ------------------ */
    0x00, 0x00,

    /* ------------------ 12. 晶振校准区，段38，1字节 ------------------ */
    0x00,
};

static void im_shell_efuse_abstract_usage(void)
{
    im_shell_printf("usage: efuse_segments\r\n");
    im_shell_printf("       efuse_show <segment|number> [byte_offset] [size]\r\n");
    im_shell_printf("       efuse_show all\r\n");
    im_shell_printf("       efuse_check <segment|number> <byte_offset> "
                    "<bit_offset> <bit_count> <expected>\r\n");
    im_shell_printf("       efuse_check all\r\n");
    im_shell_printf("  segment: case-insensitive segment name\r\n");
    im_shell_printf("  number: table segment number 1 - %u\r\n",
                    (unsigned int)HAL_EFUSE_SEGMENT_ID_COUNT);
    im_shell_printf("  bit ranges are little-endian, bit_offset is relative "
                    "to byte_offset\r\n");
    im_shell_printf("  all commands are read-only; no VDDQ GPIO is used\r\n");
}

static bool im_shell_efuse_abstract_parse_u32(const char *text,
                                               uint32_t *value_out)
{
    char *end;
    unsigned long long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0') ||
        (text[0] == '-')) {
        return false;
    }

    errno = 0;
    value = strtoull(text, &end, 0);
    if ((errno == ERANGE) || (end == text) || (*end != '\0') ||
        (value > UINT32_MAX)) {
        return false;
    }

    *value_out = (uint32_t)value;
    return true;
}

static bool im_shell_efuse_abstract_equal_ci(const char *left,
                                              const char *right)
{
    if ((left == NULL) || (right == NULL)) {
        return false;
    }

    while ((*left != '\0') && (*right != '\0')) {
        if (toupper((unsigned char)*left) != toupper((unsigned char)*right)) {
            return false;
        }
        left++;
        right++;
    }
    return (*left == '\0') && (*right == '\0');
}

static bool im_shell_efuse_abstract_parse_segment_number(
    const char *text, hal_efuse_segment_id_t *segment_out)
{
    const char *cursor;
    char *end;
    unsigned long value;

    if ((text == NULL) || (segment_out == NULL) || (text[0] == '\0')) {
        return false;
    }
    for (cursor = text; *cursor != '\0'; cursor++) {
        if (!isdigit((unsigned char)*cursor)) {
            return false;
        }
    }

    value = strtoul(text, &end, 10);
    if ((end == text) || (*end != '\0') || (value == 0UL) ||
        (value > (unsigned long)HAL_EFUSE_SEGMENT_ID_COUNT)) {
        return false;
    }

    *segment_out = (hal_efuse_segment_id_t)(value - 1UL);
    return true;
}

static bool im_shell_efuse_abstract_parse_segment(
    const char *text, hal_efuse_segment_id_t *segment_out)
{
    hal_efuse_segment_id_t segment;

    if ((text == NULL) || (segment_out == NULL)) {
        return false;
    }

    if (im_shell_efuse_abstract_parse_segment_number(text, segment_out)) {
        return true;
    }
    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);

        if ((info != NULL) &&
            im_shell_efuse_abstract_equal_ci(text, info->name)) {
            *segment_out = segment;
            return true;
        }
    }
    return false;
}

static error_code_t im_shell_efuse_abstract_read(
    const hal_efuse_segment_info_t *info, uint32_t byte_offset,
    uint32_t size_bytes, uint8_t *data_out)
{
    im_efuse_handle_t handle = {0};
    error_code_t ret;
    error_code_t close_ret;

    ret = im_efuse_open(&handle, NULL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_efuse_read(&handle, info->start_byte + byte_offset, data_out,
                        size_bytes);
    close_ret = im_efuse_close(&handle);
    if ((ret == IM_OK) && (close_ret != IM_OK)) {
        ret = close_ret;
    }
    return ret;
}

static void im_shell_efuse_abstract_print_segment(
    uint32_t number, const hal_efuse_segment_info_t *info)
{
    uint32_t mapped_start =
        (uint32_t)(EFUSE_MAPPED_IOBASE + info->start_byte);
    uint32_t mapped_end =
        (uint32_t)(EFUSE_MAPPED_IOBASE + info->start_byte +
                   info->size_bytes - 1U);

    im_shell_printf("%2lu  %-24s otp=0x%02lx - 0x%02lx size=%lu "
                    "ahb=0x%08lx - 0x%08lx\r\n",
                    (unsigned long)number, info->name,
                    (unsigned long)info->start_byte,
                    (unsigned long)(info->start_byte + info->size_bytes - 1U),
                    (unsigned long)info->size_bytes,
                    (unsigned long)mapped_start,
                    (unsigned long)mapped_end);
}

static void im_shell_efuse_abstract_print_group(
    hal_efuse_segment_id_t segment)
{
    const char *title = NULL;

    switch (segment) {
    case HAL_EFUSE_SEGMENT_CHIP_ID:
        title = "1. 芯片ID，段1，12字节";
        break;
    case HAL_EFUSE_SEGMENT_PROT:
        title = "2. 保护位，段2，2字节";
        break;
    case HAL_EFUSE_SEGMENT_SPECIAL:
        title = "3. 特殊功能，段3，2字节";
        break;
    case HAL_EFUSE_SEGMENT_PROT_BK:
        title = "4. 保护备份，段4，2字节";
        break;
    case HAL_EFUSE_SEGMENT_RETENT:
        title = "5. 保持区，段5，14字节";
        break;
    case HAL_EFUSE_SEGMENT_SCBOOT:
        title = "6. 密钥区，段6-9，96字节";
        break;
    case HAL_EFUSE_SEGMENT_PSRAM_INIT_PROT:
        title = "7. PSRAM保护位，段10，4字节";
        break;
    case HAL_EFUSE_SEGMENT_PSRAM_TYPE:
        title = "8. PSRAM参数区，段11-32，88字节";
        break;
    case HAL_EFUSE_SEGMENT_PSRAM_RESERVED0:
        title = "9. PSRAM保留区，段33-35，12字节";
        break;
    case HAL_EFUSE_SEGMENT_RESERVED:
        title = "10. 保留区，段36，21字节";
        break;
    case HAL_EFUSE_SEGMENT_SPECIAL_BK:
        title = "11. 特殊功能备份，段37，2字节";
        break;
    case HAL_EFUSE_SEGMENT_OSC_TRIM:
        title = "12. 晶振校准区，段38，1字节";
        break;
    default:
        break;
    }

    if (title != NULL) {
        im_shell_printf("%s %s %s\r\n",
                        IM_SHELL_EFUSE_ABSTRACT_GROUP_SEPARATOR, title,
                        IM_SHELL_EFUSE_ABSTRACT_GROUP_SEPARATOR);
    }
}

static void im_shell_efuse_abstract_print_bytes(uint32_t byte_offset,
                                                const uint8_t *data,
                                                uint32_t size_bytes)
{
    uint32_t index;

    for (index = 0U; index < size_bytes;
         index += IM_SHELL_EFUSE_ABSTRACT_BYTES_PER_LINE) {
        uint32_t count = size_bytes - index;
        uint32_t column;

        if (count > IM_SHELL_EFUSE_ABSTRACT_BYTES_PER_LINE) {
            count = IM_SHELL_EFUSE_ABSTRACT_BYTES_PER_LINE;
        }
        im_shell_printf("  +%02lx:", (unsigned long)(byte_offset + index));
        for (column = 0U; column < count; column++) {
            im_shell_printf(" %02x",
                            (unsigned int)data[index + column]);
        }
        im_shell_printf("\r\n");
    }
}

static uint32_t im_shell_efuse_abstract_unpack_le(const uint8_t *data,
                                                  uint32_t size_bytes);

static int im_shell_efuse_abstract_show_all(void)
{
    im_efuse_handle_t handle = {0};
    hal_efuse_segment_id_t segment;
    uint32_t ok_count = 0U;
    uint32_t failed_count = 0U;
    error_code_t ret;
    error_code_t close_ret;

    ret = im_efuse_open(&handle, NULL);
    if (ret != IM_OK) {
        im_shell_printf("efuse_show all: open failed ret=%d\r\n", (int)ret);
        return -(int)ret;
    }

    im_shell_printf("efuse_show all (read-only, little-endian u32):\r\n");
    im_shell_printf("ID  %-20s %-11s  %4s  %-6s  DATA\r\n",
                    "SEGMENT", "OTP", "SIZE", "STATUS");
    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);
        uint8_t data[IM_EFUSE_MAX_BYTES];
        uint32_t offset;

        im_shell_efuse_abstract_print_group(segment);
        if ((info == NULL) || (info->size_bytes == 0U) ||
            (info->size_bytes > IM_EFUSE_MAX_BYTES)) {
            im_shell_printf("%2lu  %-20s %-11s  %4s  %-6s  "
                            "metadata error\r\n",
                            (unsigned long)segment + 1U,
                            (info != NULL) ? info->name : "UNKNOWN",
                            "-", "-", "FAIL");
            failed_count++;
            continue;
        }

        im_shell_printf("%2lu  %-20s 0x%02lx - 0x%02lx  %4lu  ",
                        (unsigned long)segment + 1U, info->name,
                        (unsigned long)info->start_byte,
                        (unsigned long)(info->start_byte + info->size_bytes -
                                        1U),
                        (unsigned long)info->size_bytes);
        ret = im_efuse_read(&handle, info->start_byte, data,
                            info->size_bytes);
        if (ret != IM_OK) {
            im_shell_printf("%-6s  ret=%d\r\n", "FAIL", (int)ret);
            failed_count++;
            continue;
        }
            im_shell_printf("%-6s  ", "PASS");
        for (offset = 0U; offset < info->size_bytes; offset += sizeof(uint32_t)) {
            uint32_t count = info->size_bytes - offset;
            uint32_t value;

            if (count > sizeof(uint32_t)) {
                count = sizeof(uint32_t);
            }
            value = im_shell_efuse_abstract_unpack_le(&data[offset], count);
            im_shell_printf("0x%08lx%s", (unsigned long)value,
                            (offset + count < info->size_bytes) ? " " : "");
        }
        im_shell_printf("\r\n");
        ok_count++;
    }

    close_ret = im_efuse_close(&handle);
    im_shell_printf("efuse_show all: PASS=%lu FAIL=%lu\r\n",
                    (unsigned long)ok_count,
                    (unsigned long)failed_count);
    if ((failed_count != 0U) || (close_ret != IM_OK)) {
        return -(int)((close_ret != IM_OK) ? close_ret : IM_ERR_IO);
    }
    return 0;
}

static void im_shell_efuse_abstract_print_words(const char *label,
                                                const uint8_t *data,
                                                uint32_t size_bytes)
{
    uint32_t offset;

    im_shell_printf("%s:[", label);
    for (offset = 0U; offset < size_bytes; offset += sizeof(uint32_t)) {
        uint32_t count = size_bytes - offset;
        uint32_t value;

        if (count > sizeof(uint32_t)) {
            count = sizeof(uint32_t);
        }
        value = im_shell_efuse_abstract_unpack_le(&data[offset], count);
        im_shell_printf("%s0x%08lx", (offset == 0U) ? "" : " ",
                        (unsigned long)value);
    }
    im_shell_printf("]");
}

static int im_shell_efuse_abstract_check_all(void)
{
    im_efuse_handle_t handle = {0};
    hal_efuse_segment_id_t segment;
    uint32_t pass_count = 0U;
    uint32_t fail_count = 0U;
    uint32_t ignore_count = 0U;
    error_code_t ret;
    error_code_t close_ret;

    ret = im_efuse_open(&handle, NULL);
    if (ret != IM_OK) {
        im_shell_printf("efuse_check all: open failed ret=%d\r\n", (int)ret);
        return -(int)ret;
    }

    im_shell_printf("efuse_check all (read-only, expected map):\r\n");
    im_shell_printf("ID  %-20s %-11s  %4s  %-6s  DETAIL\r\n",
                    "SEGMENT", "OTP", "SIZE", "STATUS");
    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);
        const uint8_t *expected;
        uint8_t data[IM_EFUSE_MAX_BYTES];
        uint32_t offset;

        im_shell_efuse_abstract_print_group(segment);
        if ((info == NULL) || (info->size_bytes == 0U) ||
            (info->size_bytes > IM_EFUSE_MAX_BYTES) ||
            ((info->start_byte + info->size_bytes) >
             IM_SHELL_EFUSE_ABSTRACT_EXPECTED_SIZE)) {
            im_shell_printf("%2lu  %-20s %-11s  %4s  %-6s  "
                            "actual:[unavailable] expected:[unavailable]\r\n",
                            (unsigned long)segment + 1U,
                            (info != NULL) ? info->name : "UNKNOWN",
                            "-", "-", "FAIL");
            fail_count++;
            continue;
        }

        expected = &s_im_shell_efuse_abstract_expected[info->start_byte];
        im_shell_printf("%2lu  %-20s 0x%02lx - 0x%02lx  %4lu  ",
                        (unsigned long)segment + 1U, info->name,
                        (unsigned long)info->start_byte,
                        (unsigned long)(info->start_byte + info->size_bytes -
                                        1U),
                        (unsigned long)info->size_bytes);
        ret = im_efuse_read(&handle, info->start_byte, data,
                            info->size_bytes);
        if (ret != IM_OK) {
            im_shell_printf("%-6s  actual:[unavailable(ret=%d)] ",
                            "FAIL", (int)ret);
            im_shell_efuse_abstract_print_words("expected", expected,
                                                info->size_bytes);
            im_shell_printf("\r\n");
            fail_count++;
            continue;
        }

        if (segment == HAL_EFUSE_SEGMENT_CHIP_ID) {
            im_shell_printf("%-6s  ", "IGNORE");
            im_shell_efuse_abstract_print_words("actual", data,
                                                info->size_bytes);
            im_shell_printf(" expected:[ignored]\r\n");
            ignore_count++;
            continue;
        }

        for (offset = 0U; offset < info->size_bytes; offset++) {
            if (data[offset] != expected[offset]) {
                break;
            }
        }
        if (offset == info->size_bytes) {
            im_shell_printf("%-6s  ", "PASS");
            im_shell_efuse_abstract_print_words("actual", data,
                                                info->size_bytes);
            im_shell_printf(" ");
            im_shell_efuse_abstract_print_words("expected", expected,
                                                info->size_bytes);
            im_shell_printf("\r\n");
            pass_count++;
            continue;
        }

        im_shell_printf("%-6s  ", "FAIL");
        im_shell_efuse_abstract_print_words("actual", data, info->size_bytes);
        im_shell_printf(" ");
        im_shell_efuse_abstract_print_words("expected", expected,
                                            info->size_bytes);
        im_shell_printf(" mismatch=+0x%02lx", (unsigned long)offset);
        im_shell_printf("\r\n");
        fail_count++;
    }

    close_ret = im_efuse_close(&handle);
    im_shell_printf("efuse_check all: PASS=%lu FAIL=%lu IGNORE=%lu\r\n",
                    (unsigned long)pass_count, (unsigned long)fail_count,
                    (unsigned long)ignore_count);
    if ((fail_count != 0U) || (close_ret != IM_OK)) {
        return -(int)((close_ret != IM_OK) ? close_ret : IM_ERR_IO);
    }
    return 0;
}

int im_shell_cmd_efuse_abstract_check_all_run(void)
{
    return im_shell_efuse_abstract_check_all();
}

static int im_shell_efuse_abstract_segments_handler(int argc, char *argv[],
                                                    void *user_ctx)
{
    hal_efuse_segment_id_t segment;

    (void)argv;
    (void)user_ctx;
    if (argc != 1) {
        im_shell_efuse_abstract_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    im_shell_printf("EFUSE segments (read-only):\r\n");
    for (segment = HAL_EFUSE_SEGMENT_CHIP_ID;
         segment < HAL_EFUSE_SEGMENT_ID_COUNT; segment++) {
        const hal_efuse_segment_info_t *info =
            hal_efuse_get_segment_info(segment);

        if (info != NULL) {
            im_shell_efuse_abstract_print_segment((uint32_t)segment + 1U,
                                                  info);
        }
    }
    return 0;
}

static int im_shell_efuse_abstract_show_handler(int argc, char *argv[],
                                                void *user_ctx)
{
    const hal_efuse_segment_info_t *info;
    hal_efuse_segment_id_t segment;
    uint8_t data[IM_EFUSE_MAX_BYTES];
    uint32_t byte_offset = 0U;
    uint32_t size_bytes;
    error_code_t ret;

    (void)user_ctx;
    if ((argc == 2) && im_shell_efuse_abstract_equal_ci(argv[1], "all")) {
        return im_shell_efuse_abstract_show_all();
    }
    if ((argc < 2) || ((argc == 2) &&
        ((strcmp(argv[1], "help") == 0) ||
         (strcmp(argv[1], "--help") == 0) ||
         (strcmp(argv[1], "-h") == 0)))) {
        im_shell_efuse_abstract_usage();
        return (argc < 2) ? -(int)IM_ERR_INVALID_PARAM : 0;
    }
    if ((argc > 4) ||
        !im_shell_efuse_abstract_parse_segment(argv[1], &segment) ||
        ((argc >= 3) &&
         !im_shell_efuse_abstract_parse_u32(argv[2], &byte_offset))) {
        im_shell_efuse_abstract_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    info = hal_efuse_get_segment_info(segment);
    if ((info == NULL) || (info->size_bytes == 0U) ||
        (byte_offset >= info->size_bytes)) {
        im_shell_printf("efuse_show: segment offset is outside %s\r\n",
                        (info != NULL) ? info->name : "the selected segment");
        return -(int)IM_ERR_INVALID_PARAM;
    }
    size_bytes = info->size_bytes - byte_offset;
    if ((argc == 4) &&
        (!im_shell_efuse_abstract_parse_u32(argv[3], &size_bytes) ||
         (size_bytes == 0U))) {
        im_shell_efuse_abstract_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if ((size_bytes > IM_EFUSE_MAX_BYTES) ||
        (size_bytes > (info->size_bytes - byte_offset))) {
        im_shell_printf("efuse_show: size must be 1 - %lu for %s at +0x%lx\r\n",
                        (unsigned long)(info->size_bytes - byte_offset),
                        info->name, (unsigned long)byte_offset);
        return -(int)IM_ERR_INVALID_PARAM;
    }

    /* The full CHIP_ID read uses the dedicated middleware entry; partial reads
     * still need the generic segment reader. */
    if ((segment == HAL_EFUSE_SEGMENT_CHIP_ID) && (byte_offset == 0U) &&
        (size_bytes == info->size_bytes)) {
        ret = im_efuse_read_chip_id(sizeof(data), data);
    } else {
        ret = im_shell_efuse_abstract_read(info, byte_offset, size_bytes, data);
    }
    if (ret != IM_OK) {
        im_shell_printf("efuse_show: read %s failed ret=%d\r\n", info->name,
                        (int)ret);
        return -(int)ret;
    }

    im_shell_printf("efuse_show: %s segment=%lu otp=0x%02lx size=%lu "
                    "ahb=0x%08lx\r\n",
                    info->name, (unsigned long)segment + 1U,
                    (unsigned long)(info->start_byte + byte_offset),
                    (unsigned long)size_bytes,
                    (unsigned long)(EFUSE_MAPPED_IOBASE + info->start_byte +
                                    byte_offset));
    im_shell_efuse_abstract_print_bytes(byte_offset, data, size_bytes);
    return 0;
}

static uint32_t im_shell_efuse_abstract_unpack_le(const uint8_t *data,
                                                  uint32_t size_bytes)
{
    uint32_t value = 0U;
    uint32_t index;

    for (index = 0U; index < size_bytes; index++) {
        value |= (uint32_t)data[index] << (8U * index);
    }
    return value;
}

static uint32_t im_shell_efuse_abstract_bit_mask(uint32_t bit_count)
{
    if (bit_count >= 32U) {
        return UINT32_MAX;
    }
    return ((uint32_t)1U << bit_count) - 1U;
}

static int im_shell_efuse_abstract_check_handler(int argc, char *argv[],
                                                 void *user_ctx)
{
    const hal_efuse_segment_info_t *info;
    hal_efuse_segment_id_t segment;
    uint8_t data[sizeof(uint32_t)];
    uint32_t byte_offset;
    uint32_t bit_offset;
    uint32_t bit_count;
    uint32_t expected;
    uint32_t total_bits;
    uint32_t read_bytes;
    uint32_t actual;
    uint32_t mask;
    error_code_t ret;

    (void)user_ctx;
    if ((argc == 2) &&
        ((strcmp(argv[1], "help") == 0) ||
         (strcmp(argv[1], "--help") == 0) ||
         (strcmp(argv[1], "-h") == 0))) {
        im_shell_efuse_abstract_usage();
        return 0;
    }
    if ((argc == 2) && im_shell_efuse_abstract_equal_ci(argv[1], "all")) {
        return im_shell_efuse_abstract_check_all();
    }
    if ((argc != 6) ||
        !im_shell_efuse_abstract_parse_segment(argv[1], &segment) ||
        !im_shell_efuse_abstract_parse_u32(argv[2], &byte_offset) ||
        !im_shell_efuse_abstract_parse_u32(argv[3], &bit_offset) ||
        !im_shell_efuse_abstract_parse_u32(argv[4], &bit_count) ||
        !im_shell_efuse_abstract_parse_u32(argv[5], &expected) ||
        (bit_count == 0U) ||
        (bit_count > IM_SHELL_EFUSE_ABSTRACT_MAX_FIELD_BITS) ||
        (bit_offset >= IM_SHELL_EFUSE_ABSTRACT_MAX_FIELD_BITS)) {
        im_shell_efuse_abstract_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    total_bits = bit_offset + bit_count;
    if (total_bits > IM_SHELL_EFUSE_ABSTRACT_MAX_FIELD_BITS) {
        im_shell_printf("efuse_check: bit_offset + bit_count must be <= 32\r\n");
        return -(int)IM_ERR_INVALID_PARAM;
    }
    mask = im_shell_efuse_abstract_bit_mask(bit_count);
    if (expected > mask) {
        im_shell_printf("efuse_check: expected value exceeds %lu-bit field\r\n",
                        (unsigned long)bit_count);
        return -(int)IM_ERR_INVALID_PARAM;
    }

    info = hal_efuse_get_segment_info(segment);
    read_bytes = (total_bits + 7U) / 8U;
    if ((info == NULL) ||
        (byte_offset >= info->size_bytes) ||
        (read_bytes > (info->size_bytes - byte_offset))) {
        im_shell_printf("efuse_check: range is outside %s\r\n",
                        (info != NULL) ? info->name : "the selected segment");
        return -(int)IM_ERR_INVALID_PARAM;
    }

    ret = im_shell_efuse_abstract_read(info, byte_offset, read_bytes, data);
    if (ret != IM_OK) {
        im_shell_printf("efuse_check: read %s failed ret=%d\r\n", info->name,
                        (int)ret);
        return -(int)ret;
    }

    actual = (im_shell_efuse_abstract_unpack_le(data, read_bytes) >>
              bit_offset) & mask;
    im_shell_printf("efuse_check: %s +0x%lx bits[%lu:%lu] actual=0x%lx "
                    "expected=0x%lx %s\r\n",
                    info->name, (unsigned long)byte_offset,
                    (unsigned long)(bit_offset + bit_count - 1U),
                    (unsigned long)bit_offset, (unsigned long)actual,
                    (unsigned long)expected,
                    (actual == expected) ? "PASS" : "FAIL");
    return (actual == expected) ? 0 : -(int)IM_ERR_IO;
}

static const im_shell_command_t s_im_shell_efuse_abstract_commands[] = {
    {
        .name = "efuse_segments",
        .usage = "efuse_segments",
        .help = "list EFUSE segment names and address ranges (read-only)",
        .handler = im_shell_efuse_abstract_segments_handler,
        .user_ctx = NULL,
    },
    {
        .name = "efuse_show",
        .usage = "efuse_show <segment|number> [byte_offset] [size] | all",
        .help = "read one segment or all segments (read-only)",
        .handler = im_shell_efuse_abstract_show_handler,
        .user_ctx = NULL,
    },
    {
        .name = "efuse_check",
        .usage = "efuse_check <segment|number> <byte_offset> <bit_offset> "
                 "<bit_count> <expected> | all",
        .help = "compare one EFUSE bit range with a preset value (read-only)",
        .handler = im_shell_efuse_abstract_check_handler,
        .user_ctx = NULL,
    },
};

error_code_t im_shell_cmd_efuse_abstract_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < (sizeof(s_im_shell_efuse_abstract_commands) /
                              sizeof(s_im_shell_efuse_abstract_commands[0]));
         index++) {
        ret = im_shell_register_command(
            &s_im_shell_efuse_abstract_commands[index]);
        if (ret != IM_OK) {
            while (index > 0U) {
                index--;
                (void)im_shell_unregister_command(
                    s_im_shell_efuse_abstract_commands[index].name);
            }
            return ret;
        }
    }
    return IM_OK;
}
