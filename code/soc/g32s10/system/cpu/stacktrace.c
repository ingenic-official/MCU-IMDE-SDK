#include "stacktrace.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "im_config.h"
#include "im_log.h"

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_BUILD_CORE_V1)
#error "Stacktrace target cannot be both V0 and V1"
#elif defined(CONFIG_BUILD_CORE_V1)
#include "lds_symbol.h"
#elif defined(CONFIG_BUILD_CORE_V0)
extern unsigned int __text_start;
extern unsigned int __text_end;
extern unsigned int _user_stack_start;
extern unsigned int _user_stack_end;
extern unsigned int _user_heap_start;
extern unsigned int _user_heap_end;
extern unsigned int __sram_text_start __attribute__((weak));
extern unsigned int __sram_text_end __attribute__((weak));
#else
#error "Stacktrace target must select V0 or V1"
#endif

#define STACKTRACE_MAX_FRAMES          16U
#define STACKTRACE_PROLOGUE_SCAN_BYTES 384U
#define STACKTRACE_LINE_BUFFER_SIZE    128U

typedef struct {
    uintptr_t stack_size;
    uintptr_t ra_offset;
    bool has_stack_adjust;
    bool has_ra_save;
} stacktrace_frame_info_t;

typedef struct {
    uintptr_t address;
    const char *name;
} stacktrace_symbol_entry_t;

extern const uint8_t __stacktrace_symbol_index_start[];
extern const uint8_t __stacktrace_symbol_index_end[];

static bool stacktrace_range_contains(uintptr_t address,
                                      size_t size,
                                      uintptr_t start,
                                      uintptr_t end)
{
    uintptr_t range_end;

    range_end = address + (uintptr_t)size;
    return (range_end >= address) && (address >= start) && (range_end <= end);
}

#if defined(CONFIG_BUILD_CORE_V0)
static bool stacktrace_is_normal_text_range(uintptr_t address, size_t size)
{
    return stacktrace_range_contains(address,
                                     size,
                                     (uintptr_t)&__text_start,
                                     (uintptr_t)&__text_end);
}

static bool stacktrace_is_sram_text_range(uintptr_t address, size_t size)
{
    uintptr_t start;
    uintptr_t end;

    start = (uintptr_t)&__sram_text_start;
    end = (uintptr_t)&__sram_text_end;
    if ((start == 0U) || (end <= start)) {
        return false;
    }

    return stacktrace_range_contains(address, size, start, end);
}
#endif

static bool stacktrace_is_stack_range(uintptr_t address, size_t size)
{
#if defined(CONFIG_BUILD_CORE_V0)
    return stacktrace_range_contains(address,
                                     size,
                                     (uintptr_t)&_user_stack_start,
                                     (uintptr_t)&_user_stack_end) ||
           stacktrace_range_contains(address,
                                     size,
                                     (uintptr_t)&_user_heap_start,
                                     (uintptr_t)&_user_heap_end);
#else
    return stacktrace_range_contains(address,
                                     size,
                                     (uintptr_t)&_user_stack_start,
                                     (uintptr_t)&_user_heap_end);
#endif
}

static bool stacktrace_is_text_range(uintptr_t address, size_t size)
{
#if defined(CONFIG_BUILD_CORE_V0)
    return stacktrace_is_normal_text_range(address, size) ||
           stacktrace_is_sram_text_range(address, size);
#else
    return stacktrace_range_contains(address,
                                     size,
                                     TEXT_SEGMENT_START,
                                     TEXT_SEGMENT_END);
#endif
}

static uintptr_t stacktrace_text_start_for_pc(uintptr_t pc)
{
#if defined(CONFIG_BUILD_CORE_V0)
    if (stacktrace_is_sram_text_range(pc, sizeof(uint16_t))) {
        return (uintptr_t)&__sram_text_start;
    }

    return (uintptr_t)&__text_start;
#else
    (void)pc;
    return TEXT_SEGMENT_START;
#endif
}

bool stacktrace_lookup_symbol(uintptr_t address,
                              stacktrace_symbol_t *symbol_out)
{
    const stacktrace_symbol_entry_t *symbols;
    size_t symbol_count;
    size_t left;
    size_t right;
    size_t best;

    if (symbol_out != NULL) {
        symbol_out->name = NULL;
        symbol_out->address = 0U;
        symbol_out->offset = 0U;
    }

    if (symbol_out == NULL) {
        return false;
    }

    symbols = (const stacktrace_symbol_entry_t *)
        (const void *)__stacktrace_symbol_index_start;
    symbol_count = ((uintptr_t)__stacktrace_symbol_index_end -
                    (uintptr_t)__stacktrace_symbol_index_start) /
                   sizeof(stacktrace_symbol_entry_t);
    if (symbol_count == 0U) {
        return false;
    }

    left = 0U;
    right = symbol_count;
    best = symbol_count;

    while (left < right) {
        size_t middle;

        middle = left + ((right - left) / 2U);
        if (symbols[middle].address <= address) {
            best = middle;
            left = middle + 1U;
        } else {
            right = middle;
        }
    }

    if ((best >= symbol_count) || (symbols[best].name == NULL)) {
        return false;
    }

    symbol_out->name = symbols[best].name;
    symbol_out->address = symbols[best].address;
    symbol_out->offset = address - symbols[best].address;
    return true;
}

static bool stacktrace_is_code_address(uintptr_t address)
{
    return (address != 0U) && ((address & 0x1U) == 0U) &&
           stacktrace_is_text_range(address, sizeof(uint16_t));
}

static uint16_t stacktrace_read_u16(uintptr_t address)
{
    return *(const uint16_t *)address;
}

static uint32_t stacktrace_read_u32_from_u16(uintptr_t address)
{
    uint32_t lower;
    uint32_t upper;

    lower = (uint32_t)stacktrace_read_u16(address);
    upper = (uint32_t)stacktrace_read_u16(address + sizeof(uint16_t));
    return lower | (upper << 16U);
}

static bool stacktrace_is_compressed_instruction(uint16_t opcode)
{
    return (opcode & 0x3U) != 0x3U;
}

static int32_t stacktrace_sign_extend(uint32_t value, uint32_t bits)
{
    uint32_t sign_bit;

    sign_bit = (uint32_t)1U << (bits - 1U);
    return (int32_t)((value ^ sign_bit) - sign_bit);
}

static bool stacktrace_decode_sp_adjust(uint32_t instruction,
                                        bool is_compressed,
                                        int32_t *adjust_out)
{
    if (adjust_out == NULL) {
        return false;
    }

    if (is_compressed) {
        uint16_t insn;

        insn = (uint16_t)instruction;
        if ((insn & 0xEF83U) == 0x0101U) {
            uint32_t raw_imm;

            raw_imm = ((uint32_t)(insn >> 2U) & 0x1FU) |
                      ((uint32_t)(insn >> 7U) & 0x20U);
            *adjust_out = stacktrace_sign_extend(raw_imm, 6U);
            return *adjust_out != 0;
        }

        if ((insn & 0xEF83U) == 0x6101U) {
            uint32_t raw_imm;

            raw_imm = (((uint32_t)insn >> 3U) & 0x200U) |
                      ((uint32_t)insn & 0x10U) |
                      (((uint32_t)insn << 3U) & 0x40U) |
                      (((uint32_t)insn << 2U) & 0x180U) |
                      (((uint32_t)insn << 3U) & 0x20U);
            *adjust_out = stacktrace_sign_extend(raw_imm, 10U);
            return *adjust_out != 0;
        }

        return false;
    }

    if ((instruction & 0x000FFFFFU) == 0x00010113U) {
        *adjust_out = stacktrace_sign_extend(instruction >> 20U, 12U);
        return *adjust_out != 0;
    }

    return false;
}

static bool stacktrace_decode_ra_store(uint32_t instruction,
                                       bool is_compressed,
                                       uintptr_t *offset_out)
{
    if (offset_out == NULL) {
        return false;
    }

    if (is_compressed) {
        uint16_t insn;

        insn = (uint16_t)instruction;
        if ((insn & 0xE07FU) == 0xC006U) {
            *offset_out = (uintptr_t)(((uint32_t)(insn >> 1U) & 0xC0U) |
                                      ((uint32_t)(insn >> 7U) & 0x3CU));
            return true;
        }

        return false;
    }

    if ((instruction & 0x01FFF07FU) == 0x00112023U) {
        *offset_out = (uintptr_t)((((instruction >> 25U) & 0x7FU) << 5U) |
                                  ((instruction >> 7U) & 0x1FU));
        return true;
    }

    return false;
}

static bool stacktrace_is_jump_instruction(uint32_t instruction,
                                           bool is_compressed)
{
    if (is_compressed) {
        uint16_t insn;

        insn = (uint16_t)instruction;
        return ((insn & 0xE003U) == 0xA001U) ||
               ((insn & 0xE003U) == 0x2001U) ||
               ((insn & 0xF07FU) == 0x8002U) ||
               ((insn & 0xF07FU) == 0x9002U);
    }

    return ((instruction & 0x7FU) == 0x6FU) ||
           ((instruction & 0x707FU) == 0x67U);
}

static bool stacktrace_parse_prologue_range(uintptr_t start,
                                            uintptr_t end,
                                            stacktrace_frame_info_t *info_out)
{
    uintptr_t cursor;
    bool found;

    if ((info_out == NULL) || (start >= end)) {
        return false;
    }

    cursor = start & ~(uintptr_t)0x1U;
    found = false;
    *info_out = (stacktrace_frame_info_t){0};

    while ((cursor + sizeof(uint16_t)) <= end) {
        uint16_t halfword;
        uint32_t instruction;
        bool is_compressed;
        size_t instruction_size;
        int32_t sp_adjust;
        uintptr_t ra_offset;

        if (!stacktrace_is_text_range(cursor, sizeof(uint16_t))) {
            break;
        }

        halfword = stacktrace_read_u16(cursor);
        is_compressed = stacktrace_is_compressed_instruction(halfword);
        if (is_compressed) {
            instruction = (uint32_t)halfword;
            instruction_size = sizeof(uint16_t);
        } else {
            if (!stacktrace_is_text_range(cursor, sizeof(uint32_t)) ||
                ((cursor + sizeof(uint32_t)) > end)) {
                break;
            }
            instruction = stacktrace_read_u32_from_u16(cursor);
            instruction_size = sizeof(uint32_t);
        }

        if (stacktrace_is_jump_instruction(instruction, is_compressed)) {
            break;
        }

        if (stacktrace_decode_sp_adjust(instruction,
                                        is_compressed,
                                        &sp_adjust) &&
            (sp_adjust < 0)) {
            info_out->stack_size = (uintptr_t)(-sp_adjust);
            info_out->has_stack_adjust = true;
            info_out->has_ra_save = false;
            info_out->ra_offset = 0U;
            found = true;
        } else if (info_out->has_stack_adjust &&
                   !info_out->has_ra_save &&
                   stacktrace_decode_ra_store(instruction,
                                              is_compressed,
                                              &ra_offset)) {
            info_out->ra_offset = ra_offset;
            info_out->has_ra_save = true;
            found = true;
        }

        cursor += instruction_size;
    }

    return found;
}

static bool stacktrace_decode_frame(uintptr_t pc,
                                    stacktrace_frame_info_t *info_out)
{
    stacktrace_symbol_t symbol;
    uintptr_t text_start;
    uintptr_t start;

    if ((info_out == NULL) || !stacktrace_is_code_address(pc)) {
        return false;
    }

    if (stacktrace_lookup_symbol(pc, &symbol) &&
        (symbol.address != 0U) &&
        (symbol.address <= pc) &&
        stacktrace_is_code_address(symbol.address)) {
        start = symbol.address;
    } else {
        text_start = stacktrace_text_start_for_pc(pc);
        start = (pc > STACKTRACE_PROLOGUE_SCAN_BYTES) ?
                (pc - STACKTRACE_PROLOGUE_SCAN_BYTES) :
                text_start;
        if (start < text_start) {
            start = text_start;
        }
    }

    if (!stacktrace_parse_prologue_range(start, pc, info_out)) {
        *info_out = (stacktrace_frame_info_t){0};
    }

    return true;
}

static bool stacktrace_has_seen(const uintptr_t *frames,
                                size_t frame_count,
                                uintptr_t frame)
{
    size_t index;

    for (index = 0U; index < frame_count; index++) {
        if (frames[index] == frame) {
            return true;
        }
    }

    return false;
}

static bool stacktrace_unwind_next(uintptr_t *sp,
                                   uintptr_t *pc,
                                   uintptr_t *ra)
{
    stacktrace_frame_info_t info;
    uintptr_t next_pc;

    if ((sp == NULL) || (pc == NULL) || (ra == NULL) ||
        !stacktrace_decode_frame(*pc, &info)) {
        return false;
    }

    if (info.has_ra_save) {
        uintptr_t ra_slot;

        ra_slot = *sp + info.ra_offset;
        if ((ra_slot < *sp) ||
            !stacktrace_is_stack_range(ra_slot, sizeof(uint32_t))) {
            return false;
        }
        next_pc = (uintptr_t)(*(const uint32_t *)ra_slot);
    } else {
        next_pc = *ra;
    }

    if (info.has_stack_adjust) {
        uintptr_t next_sp;

        next_sp = *sp + info.stack_size;
        if ((next_sp <= *sp) ||
            !stacktrace_is_stack_range(next_sp, sizeof(uint32_t))) {
            return false;
        }
        *sp = next_sp;
    }

    *ra = 0U;
    *pc = next_pc;
    return stacktrace_is_code_address(next_pc);
}

uint32_t stacktrace_collect_frames(uintptr_t sp,
                                   uintptr_t pc,
                                   uintptr_t ra,
                                   uintptr_t *frames_out,
                                   uint32_t max_frames)
{
    uint32_t frame_count;

    if ((frames_out == NULL) || (max_frames == 0U)) {
        return 0U;
    }

    frame_count = 0U;
    while ((frame_count < max_frames) && stacktrace_is_code_address(pc)) {
        if (stacktrace_has_seen(frames_out, frame_count, pc)) {
            break;
        }

        frames_out[frame_count] = pc;
        frame_count++;

        if (!stacktrace_unwind_next(&sp, &pc, &ra)) {
            break;
        }
    }

    return frame_count;
}

static void stacktrace_emit_line(stacktrace_write_line_t write_line,
                                 void *user_ctx,
                                 const char *line)
{
    if ((write_line != NULL) && (line != NULL)) {
        write_line(line, user_ctx);
    }
}

static void stacktrace_format_frame(char *line,
                                    size_t line_size,
                                    uint32_t frame_index,
                                    uintptr_t pc)
{
    stacktrace_symbol_t symbol;

    if (stacktrace_lookup_symbol(pc, &symbol) &&
        (symbol.name != NULL) &&
        (symbol.address != 0U) &&
        (symbol.address <= pc)) {
        (void)snprintf(line,
                       line_size,
                       "#%lu pc=0x%08lx <%s+0x%lx>",
                       (unsigned long)frame_index,
                       (unsigned long)pc,
                       symbol.name,
                       (unsigned long)(pc - symbol.address));
    } else {
        (void)snprintf(line,
                       line_size,
                       "#%lu pc=0x%08lx",
                       (unsigned long)frame_index,
                       (unsigned long)pc);
    }
}

void stacktrace_dump_raw(uintptr_t sp,
                         uintptr_t pc,
                         uintptr_t ra,
                         stacktrace_write_line_t write_line,
                         void *user_ctx)
{
    uintptr_t frames[STACKTRACE_MAX_FRAMES];
    uint32_t frame_count;
    uint32_t index;
    char line[STACKTRACE_LINE_BUFFER_SIZE];

    if (write_line == NULL) {
        return;
    }

    stacktrace_emit_line(write_line, user_ctx, "call trace:");
    frame_count = stacktrace_collect_frames(sp,
                                            pc,
                                            ra,
                                            frames,
                                            STACKTRACE_MAX_FRAMES);
    if (frame_count == 0U) {
        (void)snprintf(line,
                       sizeof(line),
                       "#0 pc=0x%08lx",
                       (unsigned long)pc);
        stacktrace_emit_line(write_line, user_ctx, line);
        return;
    }

    for (index = 0U; index < frame_count; index++) {
        stacktrace_format_frame(line,
                                sizeof(line),
                                index,
                                frames[index]);
        stacktrace_emit_line(write_line, user_ctx, line);
    }
}

static void stacktrace_log_line(const char *line, void *user_ctx)
{
    (void)user_ctx;
    IM_LOGE("%s", line);
}

void stacktrace_dump_context(uintptr_t sp, uintptr_t pc, uintptr_t ra)
{
    stacktrace_dump_raw(sp, pc, ra, stacktrace_log_line, NULL);
}

void stacktrace_dump_current(void)
{
    uintptr_t sp_value;
    uintptr_t ra_value;

    __asm__ volatile("mv %0, sp" : "=r"(sp_value));
    __asm__ volatile("mv %0, ra" : "=r"(ra_value));

stacktrace_current_pc:
    stacktrace_dump_raw(sp_value,
                        (uintptr_t)&&stacktrace_current_pc,
                        ra_value,
                        stacktrace_log_line,
                        NULL);
}

void dump_stack(void)
{
    stacktrace_dump_current();
}
