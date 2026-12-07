#ifndef CSR_H
#define CSR_H

#include "im_config.h"

#ifndef __ASSEMBLER__
#include "im_types.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Standard machine-mode CSR numbers. */
#define CSR_MSTATUS                 0x300U  /* Machine status register. */
#define CSR_MIE                     0x304U  /* Machine interrupt-enable register. */
#define CSR_MTVEC                   0x305U  /* Machine trap-vector base-address register. */

#define CSR_MSTATUS_MIE             (1UL << 3)
#define CSR_MSTATUS_MPIE            (1UL << 7)
#define CSR_MSTATUS_MPP_MASK        (3UL << 11)
#define CSR_MSTATUS_FS_MASK         (3UL << 13)
#define CSR_MSTATUS_FS_OFF          (0UL << 13)
#define CSR_MSTATUS_FS_INITIAL      (1UL << 13)
#define CSR_MSTATUS_FS_CLEAN        (2UL << 13)
#define CSR_MSTATUS_FS_DIRTY        (3UL << 13)
#define CSR_MSTATUS_XS_MASK         (3UL << 15)
#define CSR_MSTATUS_XS_OFF          (0UL << 15)
#define CSR_MSTATUS_XS_INITIAL      (1UL << 15)
#define CSR_MSTATUS_XS_CLEAN        (2UL << 15)
#define CSR_MSTATUS_XS_DIRTY        (3UL << 15)

#define CSR_MIE_MSIE                (1UL << 3)
#define CSR_MIE_MTIE                (1UL << 7)
#define CSR_MIE_MEIE                (1UL << 11)
#if defined(CONFIG_DRIVER_PLIC_V0)
#define CSR_MIE_MFIE                (1UL << 16)
#endif

#define CSR_MIP_MSIP                (1UL << 3)
#define CSR_MIP_MTIP                (1UL << 7)
#define CSR_MIP_MEIP                (1UL << 11)
#if defined(CONFIG_DRIVER_PLIC_V0)
#define CSR_MIP_MFIP                (1UL << 16)
#endif

#define CSR_MCAUSE_INTERRUPT_MASK   (1UL << 31)
#define CSR_MCAUSE_CODE_MASK        0x7FFFFFFFUL

#define CSR_MCAUSE_SOFTWARE_INT     3U
#define CSR_MCAUSE_TIMER_INT        7U
#define CSR_MCAUSE_EXTERNAL_INT     11U

#define CSR_MCAUSE_EXCEPTION_INSTRUCTION_ADDRESS_MISALIGNED  0U
#define CSR_MCAUSE_EXCEPTION_INSTRUCTION_ACCESS_FAULT        1U
#define CSR_MCAUSE_EXCEPTION_ILLEGAL_INSTRUCTION             2U
#define CSR_MCAUSE_EXCEPTION_BREAKPOINT                      3U
#define CSR_MCAUSE_EXCEPTION_LOAD_ADDRESS_MISALIGNED         4U
#define CSR_MCAUSE_EXCEPTION_LOAD_ACCESS_FAULT               5U
#define CSR_MCAUSE_EXCEPTION_STORE_ADDRESS_MISALIGNED        6U
#define CSR_MCAUSE_EXCEPTION_STORE_ACCESS_FAULT              7U
#define CSR_MCAUSE_EXCEPTION_ECALL_FROM_M_MODE               11U

#define CSR_FCSR                    0x003U  /* Floating-point control and status register. */
#define CSR_VCSR                    0x813U  /* Custom AIE/VXU control and status CSR. */

#define CSR_CACHE_L1_CIVA_DCACHE    0x800U  /* L1 D-cache clean/invalidate-by-address register. */
#define CSR_CACHE_L1_CIVA_ICACHE    0x801U  /* L1 I-cache clean/invalidate-by-address register. */
#define CSR_CACHE_SYNC_IO           0x802U  /* Cache IO synchronization register. */
#define CSR_CACHE_SYNC_IC           0x803U  /* Cache instruction synchronization register. */
#define CSR_CACHE_D_PREF            0x808U  /* D-cache prefetch register. */
#define CSR_CACHE_L2_CIVA           0x5C2U  /* L2 cache clean/invalidate-by-address register. */
#define CSR_CACHE_CISW_DCACHE       0x5C4U  /* D-cache clean/invalidate-by-set-way register. */
#define CSR_CACHE_CISW_ICACHE       0x5C5U  /* I-cache clean/invalidate-by-set-way register. */
#define CSR_CACHE_CISW_L2CACHE      0x5C6U  /* L2 cache clean/invalidate-by-set-way register. */
/* V0 IRQ acceleration CSR numbers. */
#define CSR_MINTCTRL                0x7C3U  /* Interrupt control register. */
#define CSR_MSP                     0x7C4U  /* Machine stack pointer register. */
#define CSR_PSP                     0x7C5U  /* Process stack pointer register. */

#define CSR_MINTCTRL_TAIL_CHAIN     (1UL << 1)

#ifndef __ASSEMBLER__

#define csr_read(csr)                                    \
    ({                                                   \
        uintptr_t value;                                 \
        __asm__ volatile("csrr %0, %1" : "=r"(value) : "i"(csr) : "memory"); \
        value;                                           \
    })

#define csr_write(csr, value)                            \
    do {                                                 \
        __asm__ volatile("csrw %0, %1" : : "i"(csr), "r"((uintptr_t)(value)) : "memory"); \
    } while (0)

#define csr_set_bits(csr, mask)                          \
    do {                                                 \
        __asm__ volatile("csrs %0, %1" : : "i"(csr), "r"((uintptr_t)(mask)) : "memory"); \
    } while (0)

#define csr_clear_bits(csr, mask)                        \
    do {                                                 \
        __asm__ volatile("csrc %0, %1" : : "i"(csr), "r"((uintptr_t)(mask)) : "memory"); \
    } while (0)

#define csr_load_clear_bits(csr, mask)                   \
    ({                                                   \
        uintptr_t value;                                 \
        __asm__ volatile("csrrc %0, %1, %2" : "=r"(value) : "i"(csr), "r"((uintptr_t)(mask)) : "memory"); \
        value & (uintptr_t)(mask);                       \
    })

#define csr_restore_bits(csr, mask, saved)               \
    do {                                                 \
        if (((uintptr_t)(saved) & (uintptr_t)(mask)) != 0U) { \
            csr_set_bits((csr), (mask));                 \
        } else {                                         \
            csr_clear_bits((csr), (mask));               \
        }                                                \
    } while (0)

#endif /* __ASSEMBLER__ */

#ifdef __cplusplus
}
#endif

#endif /* CSR_H */
