#ifndef V1_CPU_H
#define V1_CPU_H

#include "csr.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * V1 CPU interrupt bit masks.
 */
#define V1_CPU_LOCAL_INTERRUPT_SW   ((uintptr_t)CSR_MIE_MSIE)
#define V1_CPU_LOCAL_INTERRUPT_TMR  ((uintptr_t)CSR_MIE_MTIE)
#define V1_CPU_LOCAL_INTERRUPT_EXT  ((uintptr_t)CSR_MIE_MEIE)

/*
 * Compatibility aliases for migrated legacy code.
 */
#define RISCV_CPU_LOCAL_INTERRUPT_SW   V1_CPU_LOCAL_INTERRUPT_SW
#define RISCV_CPU_LOCAL_INTERRUPT_TMR  V1_CPU_LOCAL_INTERRUPT_TMR
#define RISCV_CPU_LOCAL_INTERRUPT_EXT  V1_CPU_LOCAL_INTERRUPT_EXT

typedef enum {
    V1_CPU_INTERRUPT_ID_BASE = 0,
    V1_CPU_INTERRUPT_ID_SW = V1_CPU_INTERRUPT_ID_BASE + 3,
    V1_CPU_INTERRUPT_ID_TMR = V1_CPU_INTERRUPT_ID_BASE + 7,
    V1_CPU_INTERRUPT_ID_EXT = V1_CPU_INTERRUPT_ID_BASE + 11,
} v1_cpu_interrupt_id_t;

typedef v1_cpu_interrupt_id_t riscv_cpu_interrupt_id_e;

typedef union {
    struct {
        uint32_t uie : 1;
        uint32_t sie : 1;
        uint32_t reserved1 : 1;
        uint32_t mie : 1;
        uint32_t reserved2 : 1;
        uint32_t spie : 1;
        uint32_t reserved3 : 1;
        uint32_t mpie : 1;
        uint32_t spp : 1;
        uint32_t reserved4 : 2;
        uint32_t mpp : 2;
        uint32_t fs : 2;
        uint32_t xs : 2;
        uint32_t mprv : 1;
        uint32_t sum : 1;
        uint32_t mxr : 1;
        uint32_t tvm : 1;
        uint32_t tw : 1;
        uint32_t tsr : 1;
        uint32_t reserved5 : 8;
        uint32_t sd : 1;
    } bits;
    uint32_t value;
} v1_cpu_mstatus_t;

typedef enum {
    V1_CPU_MSTATUS_FS_OFF = 0,
    V1_CPU_MSTATUS_FS_INITIAL = 1,
    V1_CPU_MSTATUS_FS_CLEAN = 2,
    V1_CPU_MSTATUS_FS_DIRTY = 3,
} v1_cpu_mstatus_fs_t;

typedef enum {
    V1_CPU_MSTATUS_XS_OFF = 0,
    V1_CPU_MSTATUS_XS_INITIAL = 1,
    V1_CPU_MSTATUS_XS_CLEAN = 2,
    V1_CPU_MSTATUS_XS_DIRTY = 3,
} v1_cpu_mstatus_xs_t;

typedef v1_cpu_mstatus_t mstatus_t;
typedef v1_cpu_mstatus_fs_t mstatus_fs_e;
typedef v1_cpu_mstatus_xs_t mstatus_xs_e;

typedef struct {
    uint32_t fflags : 5;
    uint32_t frm : 3;
    uint32_t reserved : 24;
} v1_cpu_fcsr_t;

typedef v1_cpu_fcsr_t fcsr_t;

#define V1_CPU_FCSR_FLAG_INVALID_OPERATION  0x01U
#define V1_CPU_FCSR_FLAG_DIVIDE_BY_ZERO     0x02U
#define V1_CPU_FCSR_FLAG_OVERFLOW           0x04U
#define V1_CPU_FCSR_FLAG_UNDERFLOW          0x08U
#define V1_CPU_FCSR_FLAG_INEXACT_RESULT     0x10U

#define FCSR_EXC_FFLAG_INVALID_OPERATION  V1_CPU_FCSR_FLAG_INVALID_OPERATION
#define FCSR_EXC_FFLAG_DIVIDE_BY_ZERO     V1_CPU_FCSR_FLAG_DIVIDE_BY_ZERO
#define FCSR_EXC_FFLAG_OVERFLOW           V1_CPU_FCSR_FLAG_OVERFLOW
#define FCSR_EXC_FFLAG_UNDERFLOW          V1_CPU_FCSR_FLAG_UNDERFLOW
#define FCSR_EXC_FFLAG_INEXACT_RESULT     V1_CPU_FCSR_FLAG_INEXACT_RESULT

#define V1_CPU_NAME "riscv1"
#define CPU_NAME "riscv"

#define VCSR CSR_VCSR

#define VXU_VCSR_BIT_FIELD_WIDTH_XFLAGS      5U
#define VXU_VCSR_BIT_FIELD_OFFSET_XFLAGS     0U
#define VXU_VCSR_BIT_FIELD_WIDTH_XRM         3U
#define VXU_VCSR_BIT_FIELD_OFFSET_XRM \
    (VXU_VCSR_BIT_FIELD_OFFSET_XFLAGS + VXU_VCSR_BIT_FIELD_WIDTH_XFLAGS)
#define VXU_VCSR_BIT_FIELD_WIDTH_XENABLE     5U
#define VXU_VCSR_BIT_FIELD_OFFSET_XENABLE \
    (VXU_VCSR_BIT_FIELD_OFFSET_XRM + VXU_VCSR_BIT_FIELD_WIDTH_XRM)
#define VXU_VCSR_BIT_FIELD_WIDTH_XCAUSE      5U
#define VXU_VCSR_BIT_FIELD_OFFSET_XCAUSE \
    (VXU_VCSR_BIT_FIELD_OFFSET_XENABLE + VXU_VCSR_BIT_FIELD_WIDTH_XENABLE)
#define VXU_VCSR_BIT_FIELD_WIDTH_RESERVED    14U
#define VXU_VCSR_BIT_FIELD_OFFSET_RESERVED \
    (VXU_VCSR_BIT_FIELD_OFFSET_XCAUSE + VXU_VCSR_BIT_FIELD_WIDTH_XCAUSE)

typedef enum {
    XCAUSE_NONE = 0,
    XCAUSE_ILLEGAL_INSTRUCTION = 0x2,
    XCAUSE_LOAD_ACCESS_FAULT = 0x5,
    XCAUSE_STORE_ACCESS_FAULT = 0x7,
    XCAUSE_FLOATING_POINT_EXCEPTION = 0xa,
    XCAUSE_LOAD_PAGE_FAULT = 0xd,
    XCAUSE_STORE_PAGE_FAULT = 0xe,
} XCAUSE_e;

typedef enum {
    XENABLE_DISABLE = 0,
    XENABLE_ENABLE_1 = 1,
    XENABLE_ENABLE_2 = 2,
    XENABLE_ENABLE_3 = 3,
    XENABLE_ENABLE_4 = 4,
    XENABLE_ALL = 31,
} XENABLE_e;

typedef enum {
    XRM_RNE = 0,
    XRM_RTZ = 1,
    XRM_RDN = 2,
    XRM_RUP = 3,
    XRM_RMM = 4,
} XRM_e;

typedef enum {
    XFLAGS_NONE = 0,
    XFLAGS_INEXACT = 1,
    XFLAGS_UNDERFLOW = 2,
    XFLAGS_OVERFLOW = 3,
    XFLAGS_DIVISION_BY_ZERO = 4,
    XFLAGS_INVALID = 5,
    XFLAGS_ALL = 31,
} XFLAGS_e;

typedef union {
    uint32_t _w;
    struct {
        XFLAGS_e Xflags : 5;
        XRM_e Xrm : 3;
        XENABLE_e Xenables : 5;
        XCAUSE_e Xcause : 5;
        uint32_t Reserved : 14;
    } _b;
} VCSR_Register_t;

typedef VCSR_Register_t v1_cpu_vcsr_t;

static inline uintptr_t v1_cpu_get_hart_id(void)
{
    uintptr_t hart_id;

    __asm__ volatile("csrr %0, mhartid" : "=r"(hart_id));
    return hart_id;
}

static inline uintptr_t v1_cpu_read_mstatus(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mstatus" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_mie(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mie" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_mip(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mip" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_mcause(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mcause" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_mepc(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mepc" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_mtval(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mtval" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_marchid(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, marchid" : "=r"(value));
    return value;
}

static inline uintptr_t v1_cpu_read_mimpid(void)
{
    uintptr_t value;

    __asm__ volatile("csrr %0, mimpid" : "=r"(value));
    return value;
}

static inline uint32_t v1_cpu_read_fcsr(void)
{
    uint32_t value;

    __asm__ volatile("csrr %0, 0x003" : "=r"(value));
    return value;
}

static inline void v1_cpu_write_fcsr(uint32_t value)
{
    __asm__ volatile("csrw 0x003, %0" : : "r"(value) : "memory");
}

static inline uint32_t v1_cpu_read_vcsr(void)
{
    uint32_t value;

    __asm__ volatile("csrr %0, 0x813" : "=r"(value));
    return value;
}

static inline void v1_cpu_write_vcsr(uint32_t value)
{
    __asm__ volatile("csrw 0x813, %0" : : "r"(value) : "memory");
}

static inline void v1_cpu_write_mtvec(uintptr_t value)
{
    __asm__ volatile("csrw mtvec, %0" : : "r"(value) : "memory");
}

static inline void v1_cpu_irq_enable(void)
{
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_MIE;
    __asm__ volatile("csrs mstatus, %0" : : "r"(mask) : "memory");
}

static inline void v1_cpu_irq_disable(void)
{
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_MIE;
    __asm__ volatile("csrc mstatus, %0" : : "r"(mask) : "memory");
}

static inline uintptr_t v1_cpu_irq_save(void)
{
    uintptr_t mstatus;
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_MIE;
    __asm__ volatile("csrrc %0, mstatus, %1"
                     : "=r"(mstatus)
                     : "r"(mask)
                     : "memory");
    return mstatus & mask;
}

static inline void v1_cpu_irq_restore(uintptr_t saved_mie)
{
    uintptr_t mask;

    mask = (uintptr_t)CSR_MSTATUS_MIE;
    if ((saved_mie & mask) != 0U) {
        __asm__ volatile("csrs mstatus, %0" : : "r"(mask) : "memory");
    } else {
        __asm__ volatile("csrc mstatus, %0" : : "r"(mask) : "memory");
    }
}

static inline void v1_cpu_local_irq_enable(uintptr_t irq_mask)
{
    __asm__ volatile("csrs mie, %0" : : "r"(irq_mask) : "memory");
}

static inline void v1_cpu_local_irq_disable(uintptr_t irq_mask)
{
    __asm__ volatile("csrc mie, %0" : : "r"(irq_mask) : "memory");
}

static inline void v1_cpu_fence_rw_rw(void)
{
    __asm__ volatile("fence iorw, iorw" : : : "memory");
}

static inline void v1_cpu_fence_i(void)
{
    __asm__ volatile("fence.i" : : : "memory");
}

static inline void v1_cpu_wfi(void)
{
    __asm__ volatile("wfi");
}

static inline void v1_cpu_nop(void)
{
    __asm__ volatile("nop");
}

void v1_cpu_interrupt_global_enable(void);
void v1_cpu_interrupt_global_disable(void);
uintptr_t v1_cpu_save_and_disable_global_int(void);
void v1_cpu_restore_global_interrupts(uintptr_t saved_mstatus_mie);
void v1_cpu_interrupt_software_enable(void);
void v1_cpu_interrupt_software_disable(void);
void v1_cpu_interrupt_mtimer_enable(void);
void v1_cpu_interrupt_mtimer_disable(void);
void v1_cpu_interrupt_external_enable(void);
void v1_cpu_interrupt_external_disable(void);
void v1_cpu_interrupt_local_enable(v1_cpu_interrupt_id_t id);
void v1_cpu_interrupt_local_disable(v1_cpu_interrupt_id_t id);
uint32_t v1_cpu_get_instruction_length(uintptr_t pc);
uint32_t v1_cpu_enable_fpu(void);
uint32_t v1_cpu_disable_fpu(void);
uint32_t v1_cpu_enable_aie_vector(void);
uint32_t v1_cpu_disable_aie_vector(void);
uint32_t v1_cpu_enable_aie_vector_exception(void);
uint32_t v1_cpu_disable_aie_vector_exception(void);
const char *v1_cpu_get_aie_exception_cause_name(uint32_t cause);
void v1_cpu_print_mstatus(void);
void v1_cpu_interrupt_regs_info(void);
void v1_cpu_reg_info_fcsr(uint32_t fcsr_value);
void v1_cpu_reg_info_floating_point(const uint32_t *fp_registers);
void v1_cpu_vcsr_info(v1_cpu_vcsr_t vcsr);
void v1_cpu_dump_vector_registers_raw_byte(const void *frame,
                                           size_t vreg_len_byte,
                                           const char *regs_name,
                                           int num_regs);
void v1_cpu_dump_vector_registers_raw_halfword(const void *frame,
                                               size_t vreg_len_byte,
                                               const char *regs_name,
                                               int num_regs);
void v1_cpu_dump_vector_registers_raw_word(const void *frame,
                                           size_t vreg_len_byte,
                                           const char *regs_name,
                                           int num_regs);
void v1_cpu_dump_vector_registers_raw_double(const void *frame,
                                             size_t vreg_len_byte,
                                             const char *regs_name,
                                             int num_regs);
void v1_cpu_dump_vector_registers_128bit(const void *frame,
                                         size_t vreg_len_byte,
                                         const char *regs_name,
                                         int num_regs);

/*
 * Compatibility API names kept for old riscv_cpu.c callers.
 */
uintptr_t riscv_cpu_myhart_id(void);
void riscv_cpu_interrupt_global_enable(void);
void riscv_cpu_interrupt_global_disable(void);
uint32_t riscv_cpu_save_and_disable_global_int(void);
void riscv_cpu_restore_global_interrupts(uint32_t saved_mstatus_mie);
void riscv_cpu_interrupt_software_enable(void);
void riscv_cpu_interrupt_software_disable(void);
void riscv_cpu_interrupt_mtimer_enable(void);
void riscv_cpu_interrupt_mtimer_disable(void);
void riscv_cpu_interrupt_external_enable(void);
void riscv_cpu_interrupt_external_disable(void);
void riscv_cpu_interrupt_local_enable(riscv_cpu_interrupt_id_e id);
void riscv_cpu_interrupt_local_disable(riscv_cpu_interrupt_id_e id);
uint32_t arch_enable_fpu(void);
uint32_t arch_disable_fpu(void);
uint32_t arch_get_vcsr(void);
uint32_t arch_enable_ingenic_aie_vector(void);
uint32_t arch_disable_ingenic_aie_vector(void);
uint32_t arch_enable_ingenic_aie_vector_exception(void);
uint32_t arch_disable_ingenic_aie_vector_exception(void);
void print_mstatus(void);
void riscv_cpu_interrupt_regs_info(void);
void riscv_cpu_reg_info_fcsr(uint32_t fcsr_value);
void riscv_cpu_reg_info_floating_point(uint32_t *fp_registers_ptr);
void arch_vcsr_info(VCSR_Register_t vcsr);
void arch_dump_vector_registers_raw_byte(void *frame,
                                         size_t vreg_len_byte,
                                         char *regs_name,
                                         int num_regs);
void arch_dump_vector_registers_raw_halfword(void *frame,
                                             size_t vreg_len_byte,
                                             char *regs_name,
                                             int num_regs);
void arch_dump_vector_registers_raw_word(void *frame,
                                         size_t vreg_len_byte,
                                         char *regs_name,
                                         int num_regs);
void arch_dump_vector_registers_raw_double(void *frame,
                                           size_t vreg_len_byte,
                                           char *regs_name,
                                           int num_regs);
void arch_dump_vector_registers_128bit(void *frame,
                                       size_t vreg_len_byte,
                                       char *regs_name,
                                       int num_regs);
void arch_dump_ingenic_aie_vector_registers(uint32_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* V1_CPU_H */
