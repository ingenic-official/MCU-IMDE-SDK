#ifndef SOC_CPU_REGS_H
#define SOC_CPU_REGS_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct cpu_regs {
    uint32_t fp[32] __attribute__((aligned(8)));
    uint32_t fcsr;
} cpu_regs_t;

void soc_init_cpu_regs(struct cpu_regs *regs);

#ifdef __cplusplus
}
#endif

#endif /* SOC_CPU_REGS_H */
