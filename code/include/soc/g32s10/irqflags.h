#ifndef CPU_IRQFLAGS_H
#define CPU_IRQFLAGS_H

#include "csr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uintptr_t irq_flags_t;

#define local_irq_disable() \
    do { \
        csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE); \
    } while (0)

#define local_irq_enable() \
    do { \
        csr_set_bits(CSR_MSTATUS, CSR_MSTATUS_MIE); \
    } while (0)

#define _local_irq_save() csr_load_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE)

#define local_irq_save(flags) \
    do { \
        (flags) = _local_irq_save(); \
    } while (0)

#define local_irq_restore(flags) \
    do { \
        csr_restore_bits(CSR_MSTATUS, CSR_MSTATUS_MIE, (uintptr_t)(flags)); \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* CPU_IRQFLAGS_H */
