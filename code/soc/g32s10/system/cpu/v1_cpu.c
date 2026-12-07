#include "v1_cpu.h"

#include <inttypes.h>

#include "im_config.h"
#include "im_log.h"
#include "lds_symbol.h"
#include "portcontext_aie.h"
#include "soc/cpu_regs.h"

const char *XcauseStrings[1U << VXU_VCSR_BIT_FIELD_WIDTH_XCAUSE] = {
    [XCAUSE_NONE] = "No Exception",
    [XCAUSE_ILLEGAL_INSTRUCTION] = "Illegal Instruction",
    [XCAUSE_LOAD_ACCESS_FAULT] = "Load Access Fault",
    [XCAUSE_STORE_ACCESS_FAULT] = "Store Access Fault",
    [XCAUSE_FLOATING_POINT_EXCEPTION] = "Floating Point Exception",
    [XCAUSE_LOAD_PAGE_FAULT] = "Load Page Fault",
    [XCAUSE_STORE_PAGE_FAULT] = "Store Page Fault",
};

static const char *s_v1_cpu_fp_abi_names[32] = {
    "ft0",  "ft1",  "ft2",  "ft3",  "ft4",  "ft5",  "ft6",  "ft7",
    "fs0",  "fs1",  "fa0",  "fa1",  "fa2",  "fa3",  "fa4",  "fa5",
    "fa6",  "fa7",  "fs2",  "fs3",  "fs4",  "fs5",  "fs6",  "fs7",
    "fs8",  "fs9",  "fs10", "fs11", "ft8",  "ft9",  "ft10", "ft11",
};

void v1_cpu_interrupt_global_enable(void)
{
    v1_cpu_irq_enable();
}

void v1_cpu_interrupt_global_disable(void)
{
    v1_cpu_irq_disable();
}

uintptr_t v1_cpu_save_and_disable_global_int(void)
{
    return v1_cpu_irq_save();
}

void v1_cpu_restore_global_interrupts(uintptr_t saved_mstatus_mie)
{
    v1_cpu_irq_restore(saved_mstatus_mie);
}

void v1_cpu_interrupt_software_enable(void)
{
    v1_cpu_local_irq_enable(V1_CPU_LOCAL_INTERRUPT_SW);
}

void v1_cpu_interrupt_software_disable(void)
{
    v1_cpu_local_irq_disable(V1_CPU_LOCAL_INTERRUPT_SW);
}

void v1_cpu_interrupt_mtimer_enable(void)
{
    v1_cpu_local_irq_enable(V1_CPU_LOCAL_INTERRUPT_TMR);
}

void v1_cpu_interrupt_mtimer_disable(void)
{
    v1_cpu_local_irq_disable(V1_CPU_LOCAL_INTERRUPT_TMR);
}

void v1_cpu_interrupt_external_enable(void)
{
    v1_cpu_local_irq_enable(V1_CPU_LOCAL_INTERRUPT_EXT);
}

void v1_cpu_interrupt_external_disable(void)
{
    v1_cpu_local_irq_disable(V1_CPU_LOCAL_INTERRUPT_EXT);
}

void v1_cpu_interrupt_local_enable(v1_cpu_interrupt_id_t id)
{
    uintptr_t bit_mask;

    if ((uint32_t)id >= 32U) {
        return;
    }

    bit_mask = (uintptr_t)1UL << (uint32_t)id;
    v1_cpu_local_irq_enable(bit_mask);
}

void v1_cpu_interrupt_local_disable(v1_cpu_interrupt_id_t id)
{
    uintptr_t bit_mask;

    if ((uint32_t)id >= 32U) {
        return;
    }

    bit_mask = (uintptr_t)1UL << (uint32_t)id;
    v1_cpu_local_irq_disable(bit_mask);
}

uint32_t v1_cpu_get_instruction_length(uintptr_t pc)
{
    uint16_t instruction_low_halfword;

    if (!IS_HALFWORD_ALIGNED(pc) || !IS_IN_TEXT_SEGMENT(pc)) {
        return 4U;
    }

    instruction_low_halfword = *(const uint16_t *)pc;
    return ((instruction_low_halfword & 0x3U) == 0x3U) ? 4U : 2U;
}

uint32_t v1_cpu_enable_fpu(void)
{
    uintptr_t previous;
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_FS_DIRTY;
    __asm__ volatile("csrrs %0, mstatus, %1"
                     : "=r"(previous)
                     : "r"(mask)
                     : "memory");
    return (uint32_t)previous;
}

uint32_t v1_cpu_disable_fpu(void)
{
    uintptr_t previous;
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_FS_MASK;
    __asm__ volatile("csrrc %0, mstatus, %1"
                     : "=r"(previous)
                     : "r"(mask)
                     : "memory");
    return (uint32_t)previous;
}

uint32_t v1_cpu_enable_aie_vector(void)
{
    uintptr_t previous;
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_XS_DIRTY;
    __asm__ volatile("csrrs %0, mstatus, %1"
                     : "=r"(previous)
                     : "r"(mask)
                     : "memory");
    return (uint32_t)previous;
}

uint32_t v1_cpu_disable_aie_vector(void)
{
    uintptr_t previous;
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_XS_MASK;
    __asm__ volatile("csrrc %0, mstatus, %1"
                     : "=r"(previous)
                     : "r"(mask)
                     : "memory");
    return (uint32_t)previous;
}

uint32_t v1_cpu_enable_aie_vector_exception(void)
{
    uint32_t vcsr;
    uint32_t mask;

    mask = (uint32_t)XENABLE_ALL << VXU_VCSR_BIT_FIELD_OFFSET_XENABLE;
    vcsr = v1_cpu_read_vcsr() | mask;
    v1_cpu_write_vcsr(vcsr);
    return vcsr;
}

uint32_t v1_cpu_disable_aie_vector_exception(void)
{
    uint32_t vcsr;
    uint32_t mask;

    mask = (uint32_t)XENABLE_ALL << VXU_VCSR_BIT_FIELD_OFFSET_XENABLE;
    vcsr = v1_cpu_read_vcsr() & ~mask;
    v1_cpu_write_vcsr(vcsr);
    return vcsr;
}

const char *v1_cpu_get_aie_exception_cause_name(uint32_t cause)
{
    if ((cause >= (1U << VXU_VCSR_BIT_FIELD_WIDTH_XCAUSE)) ||
        (XcauseStrings[cause] == NULL)) {
        return "Unknown Exception";
    }

    return XcauseStrings[cause];
}

void v1_cpu_print_mstatus(void)
{
    uint32_t mstatus_value;

    mstatus_value = (uint32_t)v1_cpu_read_mstatus();
    IM_LOGI("MSTATUS: 0x%08" PRIx32
            " (uie:%" PRIu32
            " sie:%" PRIu32
            " mie:%" PRIu32
            " mpie:%" PRIu32
            " spie:%" PRIu32
            " spp:%" PRIu32
            " mpp:%" PRIu32
            " fs:%" PRIu32
            " xs:%" PRIu32
            " mprv:%" PRIu32
            " sum:%" PRIu32
            " mxr:%" PRIu32
            " tvm:%" PRIu32
            " tw:%" PRIu32
            " tsr:%" PRIu32
            " sd:%" PRIu32
            ")",
            mstatus_value,
            (mstatus_value >> 0) & 1U,
            (mstatus_value >> 1) & 1U,
            (mstatus_value >> 3) & 1U,
            (mstatus_value >> 7) & 1U,
            (mstatus_value >> 5) & 1U,
            (mstatus_value >> 8) & 1U,
            (mstatus_value >> 11) & 0x3U,
            (mstatus_value >> 13) & 0x3U,
            (mstatus_value >> 15) & 0x3U,
            (mstatus_value >> 17) & 1U,
            (mstatus_value >> 18) & 1U,
            (mstatus_value >> 19) & 1U,
            (mstatus_value >> 20) & 1U,
            (mstatus_value >> 21) & 1U,
            (mstatus_value >> 22) & 1U,
            (mstatus_value >> 31) & 1U);
}

void v1_cpu_interrupt_regs_info(void)
{
    uint32_t mie_value;
    uint32_t mip_value;

    mie_value = (uint32_t)v1_cpu_read_mie();
    mip_value = (uint32_t)v1_cpu_read_mip();

    IM_LOGI("MIE:0x%08" PRIx32 " (msie:%" PRIu32 " mtie:%" PRIu32 " meie:%" PRIu32 ")",
            mie_value,
            (mie_value >> 3) & 1U,
            (mie_value >> 7) & 1U,
            (mie_value >> 11) & 1U);
    IM_LOGI("MIP:0x%08" PRIx32 " (msip:%" PRIu32 " mtip:%" PRIu32 " meip:%" PRIu32 ")",
            mip_value,
            (mip_value >> 3) & 1U,
            (mip_value >> 7) & 1U,
            (mip_value >> 11) & 1U);
    v1_cpu_print_mstatus();
}

void v1_cpu_reg_info_fcsr(uint32_t fcsr_value)
{
    union {
        uint32_t value;
        v1_cpu_fcsr_t bits;
    } fcsr;

    fcsr.value = fcsr_value;

    IM_LOGI("FCSR: 0x%08" PRIx32, fcsr.value);
    IM_LOGI("fflags:0x%02x frm:%u", fcsr.bits.fflags, fcsr.bits.frm);

    if ((fcsr.bits.fflags & V1_CPU_FCSR_FLAG_INVALID_OPERATION) != 0U) {
        IM_LOGI("fflags: invalid operation");
    }
    if ((fcsr.bits.fflags & V1_CPU_FCSR_FLAG_DIVIDE_BY_ZERO) != 0U) {
        IM_LOGI("fflags: divide by zero");
    }
    if ((fcsr.bits.fflags & V1_CPU_FCSR_FLAG_OVERFLOW) != 0U) {
        IM_LOGI("fflags: overflow");
    }
    if ((fcsr.bits.fflags & V1_CPU_FCSR_FLAG_UNDERFLOW) != 0U) {
        IM_LOGI("fflags: underflow");
    }
    if ((fcsr.bits.fflags & V1_CPU_FCSR_FLAG_INEXACT_RESULT) != 0U) {
        IM_LOGI("fflags: inexact result");
    }

    switch (fcsr.bits.frm) {
    case 0U:
        IM_LOGI("frm: round to nearest, ties to even");
        break;
    case 1U:
        IM_LOGI("frm: round towards zero");
        break;
    case 2U:
        IM_LOGI("frm: round down (towards -infinity)");
        break;
    case 3U:
        IM_LOGI("frm: round up (towards +infinity)");
        break;
    case 4U:
        IM_LOGI("frm: round to nearest, ties to max magnitude");
        break;
    default:
        IM_LOGI("frm: invalid rounding mode");
        break;
    }
}

void v1_cpu_reg_info_floating_point(const uint32_t *fp_registers)
{
    uint32_t index;

    if (fp_registers == NULL) {
        return;
    }

    for (index = 0U; index < 32U; index++) {
        IM_LOGI("f%" PRIu32 "_%s: 0x%08" PRIx32,
                index,
                s_v1_cpu_fp_abi_names[index],
                fp_registers[index]);
    }
}

void soc_init_cpu_regs(struct cpu_regs *regs)
{
    uint32_t index;
#if defined(CONFIG_SAVE_FPU_CONTEXT) && defined(__riscv_flen)
    uintptr_t old_mstatus;
    uintptr_t old_fs;
#endif

    if (regs == NULL) {
        return;
    }

    for (index = 0U; index < 32U; index++) {
        regs->fp[index] = 0U;
    }

#if defined(CONFIG_SAVE_FPU_CONTEXT) && defined(__riscv_flen)
    old_mstatus = (uintptr_t)v1_cpu_enable_fpu();
    regs->fcsr = v1_cpu_read_fcsr();
    old_fs = old_mstatus & (uintptr_t)CSR_MSTATUS_FS_MASK;
    __asm__ volatile("csrc mstatus, %0" : : "r"((uintptr_t)CSR_MSTATUS_FS_MASK) : "memory");
    if (old_fs != 0UL) {
        __asm__ volatile("csrs mstatus, %0" : : "r"(old_fs) : "memory");
    }
#else
    regs->fcsr = 0U;
#endif
}

void v1_cpu_vcsr_info(v1_cpu_vcsr_t vcsr)
{
    IM_LOGI("VCSR: 0x%08" PRIx32 " (Xcause:%u \"%s\" Xenables:0x%x Xrm:%u Xflags:0x%x)",
            vcsr._w,
            (unsigned int)vcsr._b.Xcause,
            v1_cpu_get_aie_exception_cause_name((uint32_t)vcsr._b.Xcause),
            (unsigned int)vcsr._b.Xenables,
            (unsigned int)vcsr._b.Xrm,
            (unsigned int)vcsr._b.Xflags);
}

void v1_cpu_dump_vector_registers_raw_byte(const void *frame,
                                           size_t vreg_len_byte,
                                           const char *regs_name,
                                           int num_regs)
{
    const uint8_t *register_bytes;
    int reg_index;

    if ((frame == NULL) || (regs_name == NULL) || (num_regs <= 0)) {
        return;
    }

    register_bytes = (const uint8_t *)frame;
    for (reg_index = 0; reg_index < num_regs; reg_index++) {
        size_t byte_index;

        for (byte_index = 0U; byte_index < vreg_len_byte; byte_index++) {
            IM_LOGI("%s%d[%u]=0x%02x",
                    regs_name,
                    reg_index,
                    (unsigned int)byte_index,
                    register_bytes[(size_t)reg_index * vreg_len_byte +
                                   byte_index]);
        }
    }
}

void v1_cpu_dump_vector_registers_raw_halfword(const void *frame,
                                               size_t vreg_len_byte,
                                               const char *regs_name,
                                               int num_regs)
{
    const uint16_t *register_halfwords;
    size_t halfwords_per_reg;
    int reg_index;

    if ((frame == NULL) || (regs_name == NULL) || (num_regs <= 0)) {
        return;
    }

    register_halfwords = (const uint16_t *)frame;
    halfwords_per_reg = vreg_len_byte / sizeof(uint16_t);
    for (reg_index = 0; reg_index < num_regs; reg_index++) {
        size_t halfword_index;

        for (halfword_index = 0U; halfword_index < halfwords_per_reg;
             halfword_index++) {
            IM_LOGI("%s%d[%u]=0x%04x",
                    regs_name,
                    reg_index,
                    (unsigned int)halfword_index,
                    register_halfwords[(size_t)reg_index * halfwords_per_reg +
                                       halfword_index]);
        }
    }
}

void v1_cpu_dump_vector_registers_raw_word(const void *frame,
                                           size_t vreg_len_byte,
                                           const char *regs_name,
                                           int num_regs)
{
    const uint32_t *register_words;
    size_t words_per_reg;
    int reg_index;

    if ((frame == NULL) || (regs_name == NULL) || (num_regs <= 0)) {
        return;
    }

    register_words = (const uint32_t *)frame;
    words_per_reg = vreg_len_byte / sizeof(uint32_t);
    for (reg_index = 0; reg_index < num_regs; reg_index++) {
        size_t word_index;

        for (word_index = 0U; word_index < words_per_reg; word_index++) {
            IM_LOGI("%s%d[%u]=0x%08" PRIx32,
                    regs_name,
                    reg_index,
                    (unsigned int)word_index,
                    register_words[(size_t)reg_index * words_per_reg +
                                   word_index]);
        }
    }
}

void v1_cpu_dump_vector_registers_raw_double(const void *frame,
                                             size_t vreg_len_byte,
                                             const char *regs_name,
                                             int num_regs)
{
    const uint64_t *register_doubles;
    size_t doubles_per_reg;
    int reg_index;

    if ((frame == NULL) || (regs_name == NULL) || (num_regs <= 0)) {
        return;
    }

    register_doubles = (const uint64_t *)frame;
    doubles_per_reg = vreg_len_byte / sizeof(uint64_t);
    for (reg_index = 0; reg_index < num_regs; reg_index++) {
        size_t double_index;

        for (double_index = 0U; double_index < doubles_per_reg;
             double_index++) {
            IM_LOGI("%s%d[%u]=0x%08x%08x",
                    regs_name,
                    reg_index,
                    (unsigned int)double_index,
                    (unsigned int)(register_doubles[
                        (size_t)reg_index * doubles_per_reg + double_index] >> 32),
                    (unsigned int)register_doubles[
                        (size_t)reg_index * doubles_per_reg + double_index]);
        }
    }
}

void v1_cpu_dump_vector_registers_128bit(const void *frame,
                                         size_t vreg_len_byte,
                                         const char *regs_name,
                                         int num_regs)
{
    const uint64_t *register_doubles;
    size_t doubles_per_reg;
    int reg_index;

    if ((frame == NULL) || (regs_name == NULL) || (num_regs <= 0) ||
        (vreg_len_byte < 16U)) {
        return;
    }

    register_doubles = (const uint64_t *)frame;
    doubles_per_reg = vreg_len_byte / sizeof(uint64_t);
    for (reg_index = 0; reg_index < num_regs; reg_index++) {
        const uint64_t *reg_ptr;

        reg_ptr = &register_doubles[(size_t)reg_index * doubles_per_reg];
        IM_LOGI("%s%d=0x%08x%08x 0x%08x%08x",
                regs_name,
                reg_index,
                (unsigned int)(reg_ptr[0] >> 32),
                (unsigned int)reg_ptr[0],
                (unsigned int)(reg_ptr[1] >> 32),
                (unsigned int)reg_ptr[1]);
    }
}

uintptr_t riscv_cpu_myhart_id(void)
{
    return v1_cpu_get_hart_id();
}

void riscv_cpu_interrupt_global_enable(void)
{
    v1_cpu_interrupt_global_enable();
}

void riscv_cpu_interrupt_global_disable(void)
{
    v1_cpu_interrupt_global_disable();
}

uint32_t riscv_cpu_save_and_disable_global_int(void)
{
    return (uint32_t)v1_cpu_save_and_disable_global_int();
}

void riscv_cpu_restore_global_interrupts(uint32_t saved_mstatus_mie)
{
    v1_cpu_restore_global_interrupts((uintptr_t)saved_mstatus_mie);
}

void riscv_cpu_interrupt_software_enable(void)
{
    v1_cpu_interrupt_software_enable();
}

void riscv_cpu_interrupt_software_disable(void)
{
    v1_cpu_interrupt_software_disable();
}

void riscv_cpu_interrupt_mtimer_enable(void)
{
    v1_cpu_interrupt_mtimer_enable();
}

void riscv_cpu_interrupt_mtimer_disable(void)
{
    v1_cpu_interrupt_mtimer_disable();
}

void riscv_cpu_interrupt_external_enable(void)
{
    v1_cpu_interrupt_external_enable();
}

void riscv_cpu_interrupt_external_disable(void)
{
    v1_cpu_interrupt_external_disable();
}

void riscv_cpu_interrupt_local_enable(riscv_cpu_interrupt_id_e id)
{
    v1_cpu_interrupt_local_enable((v1_cpu_interrupt_id_t)id);
}

void riscv_cpu_interrupt_local_disable(riscv_cpu_interrupt_id_e id)
{
    v1_cpu_interrupt_local_disable((v1_cpu_interrupt_id_t)id);
}

uint32_t arch_enable_fpu(void)
{
    return v1_cpu_enable_fpu();
}

uint32_t arch_disable_fpu(void)
{
    return v1_cpu_disable_fpu();
}

uint32_t arch_get_vcsr(void)
{
    return v1_cpu_read_vcsr();
}

uint32_t arch_enable_ingenic_aie_vector(void)
{
    return v1_cpu_enable_aie_vector();
}

uint32_t arch_disable_ingenic_aie_vector(void)
{
    return v1_cpu_disable_aie_vector();
}

uint32_t arch_enable_ingenic_aie_vector_exception(void)
{
    return v1_cpu_enable_aie_vector_exception();
}

uint32_t arch_disable_ingenic_aie_vector_exception(void)
{
    return v1_cpu_disable_aie_vector_exception();
}

void print_mstatus(void)
{
    v1_cpu_print_mstatus();
}

void riscv_cpu_interrupt_regs_info(void)
{
    v1_cpu_interrupt_regs_info();
}

void riscv_cpu_reg_info_fcsr(uint32_t fcsr_value)
{
    v1_cpu_reg_info_fcsr(fcsr_value);
}

void riscv_cpu_reg_info_floating_point(uint32_t *fp_registers_ptr)
{
    v1_cpu_reg_info_floating_point(fp_registers_ptr);
}

void arch_vcsr_info(VCSR_Register_t vcsr)
{
    v1_cpu_vcsr_info(vcsr);
}

void arch_dump_vector_registers_raw_byte(void *frame,
                                         size_t vreg_len_byte,
                                         char *regs_name,
                                         int num_regs)
{
    v1_cpu_dump_vector_registers_raw_byte(frame,
                                          vreg_len_byte,
                                          regs_name,
                                          num_regs);
}

void arch_dump_vector_registers_raw_halfword(void *frame,
                                             size_t vreg_len_byte,
                                             char *regs_name,
                                             int num_regs)
{
    v1_cpu_dump_vector_registers_raw_halfword(frame,
                                              vreg_len_byte,
                                              regs_name,
                                              num_regs);
}

void arch_dump_vector_registers_raw_word(void *frame,
                                         size_t vreg_len_byte,
                                         char *regs_name,
                                         int num_regs)
{
    v1_cpu_dump_vector_registers_raw_word(frame,
                                          vreg_len_byte,
                                          regs_name,
                                          num_regs);
}

void arch_dump_vector_registers_raw_double(void *frame,
                                           size_t vreg_len_byte,
                                           char *regs_name,
                                           int num_regs)
{
    v1_cpu_dump_vector_registers_raw_double(frame,
                                            vreg_len_byte,
                                            regs_name,
                                            num_regs);
}

void arch_dump_vector_registers_128bit(void *frame,
                                       size_t vreg_len_byte,
                                       char *regs_name,
                                       int num_regs)
{
    v1_cpu_dump_vector_registers_128bit(frame,
                                        vreg_len_byte,
                                        regs_name,
                                        num_regs);
}

void arch_dump_ingenic_aie_vector_registers(uint32_t *frame)
{
#if defined(CONFIG_SAVE_AIE_CONTEXT)
    size_t vr_len;
    size_t vm_len;
    uint32_t *vm_frame;

    if (frame == NULL) {
        return;
    }

    vr_len = (size_t)AIE_VR_LEN;
    vm_len = (size_t)AIE_PR_LEN;

    v1_cpu_dump_vector_registers_raw_word(frame, vr_len, "vp", 32);
    vm_frame = frame + (32U * vr_len) / sizeof(uint32_t);

    if (vm_len >= sizeof(uint32_t)) {
        v1_cpu_dump_vector_registers_raw_word(vm_frame, vm_len, "pr", 4);
    } else if (vm_len == sizeof(uint16_t)) {
        v1_cpu_dump_vector_registers_raw_halfword(vm_frame, vm_len, "pr", 4);
    } else {
        v1_cpu_dump_vector_registers_raw_byte(vm_frame, vm_len, "pr", 4);
    }
#else
    (void)frame;
    IM_LOGW("AIE vector dump requires CONFIG_SAVE_AIE_CONTEXT");
#endif
}
