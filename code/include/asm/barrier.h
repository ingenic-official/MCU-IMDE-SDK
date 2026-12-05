#ifndef ASM_BARRIER_H
#define ASM_BARRIER_H

#define nop() __asm__ volatile("nop")
#define barrier() __asm__ volatile("" : : : "memory")
#define RISCV_FENCE(p, s) __asm__ volatile("fence " #p ", " #s : : : "memory")

#define mb() RISCV_FENCE(iorw, iorw)
#define rmb() RISCV_FENCE(ir, ir)
#define wmb() RISCV_FENCE(ow, ow)
#define iob() mb()
#define dma_wmb() mb()
#define dma_rmb() mb()
#define smp_mb() barrier()
#define smp_rmb() barrier()
#define smp_wmb() barrier()
#define smp_llsc_mb() mb()
#define smp_mb__before_llsc() smp_llsc_mb()
#define smp_mb__after_spinlock() mb()
#define nudge_writes() mb()
#define cpu_relax() __asm__ volatile("nop" : : : "memory")

#endif /* ASM_BARRIER_H */
