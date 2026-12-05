/* Platform address map, interrupt line and firmware ABI; select the platform
 * with __TNPU_FW_T33__ / __TNPU_FW_G32S10__. */
#ifndef LL_TNPU_IOMAP_H
#define LL_TNPU_IOMAP_H

#ifdef __TNPU_FW_G32S10__

/* No alias: both cores see the same addresses. */
#define TNPU_CCU_PADDR              (0x15700000)
#define TNPU_CCU_IOADDR             (0x15700000)
#define TNPU_CCU_SIZE               (0x1000)
#define TNPU_DRAM_PADDR             (0x15608000)
#define TNPU_DRAM_IOADDR            (0x15608000)
#define TNPU_DRAM_SIZE              (0x1000)
#define TNPU_CCU_V0_OFFSET          (0x1000)

#elif defined(__TNPU_FW_T33__)

/* MIPS KSEG1 aliases; the small core only sees PADDR. */
#define TNPU_CCU_PADDR              (0x12700000)
#define TNPU_CCU_IOADDR             (0xb2700000)
#define TNPU_CCU_SIZE               (0x1000)
#define TNPU_DRAM_PADDR             (0x12608000)
#define TNPU_DRAM_IOADDR            (0xb2608000)
#define TNPU_DRAM_SIZE              (0x1000)

/* T33 INTC line (no SDK enum). */
#define TNPU_IRQ_NUM                (8)

#else
#error "no TNPU platform selected"
#endif /* __TNPU_FW_XX */

/* Firmware protocol; keep in sync with tnpu_boot.h. */
#define TNPU_FROMHOST_CMD_NEWJOB        (1)

#define TNPU_TOHOST_RET_DONE            (1)
#define TNPU_TOHOST_RET_EXL             (2)
#define TNPU_TOHOST_RET_TNNA            (4)
#define TNPU_TOHOST_RET_CVA             (5)
#define TNPU_TOHOST_RET_STACK           (6)
#define TNPU_TOHOST_RET_INTC            (7)

#define TNPU_CCU_SOFT_RESET_CMD_SET     (0x80000000)
#define TNPU_CCU_SOFT_RESET_CMD_RELEASE (0)

#define TNPU_CCU_BECR_SET               (1 << 0)
#define TNPU_CCU_BECR_V0_IDLE           (1 << 1)
#define TNPU_CCU_BECR_ORAM_IDLE         (1 << 2)

#define TNPU_CCU_CCSR_SLEEP_MASK        (1 << 3)

/* SRAM: info block, then stack up to the top. */
#define TNPU_SRAM_INFO_OFFSET           (0x48)
#define TNPU_SRAM_STACK_OFFSET          (0x400)
#define TNPU_SRAM_STACK_SIZE            (TNPU_DRAM_SIZE - TNPU_SRAM_STACK_OFFSET)
#define TNPU_SRAM_STACK_TOP             (TNPU_DRAM_IOADDR + TNPU_DRAM_SIZE)
#define TNPU_SRAM_MAGIC_NUM             (4)
#define TNPU_SRAM_MAGIC_VALUE           (0xA5A5A5A5)

/* ccu_base/sram_base must be set before the core reset is released. */
struct tnpu_sram_info {
	volatile unsigned int ccu_base;
	volatile unsigned int sram_base;
	volatile unsigned int uart_base;
	volatile unsigned int version;
	volatile unsigned int done_id;
	volatile unsigned int pc;
	volatile unsigned int arg0;
	volatile unsigned int arg1;
	volatile unsigned int arg2;
	volatile unsigned int arg3;
	volatile unsigned int start_l;
	volatile unsigned int start_h;
	volatile unsigned int end_l;
	volatile unsigned int end_h;
};

union tnpu_sram_stack {
	volatile unsigned int magic[TNPU_SRAM_MAGIC_NUM];
	unsigned char stack[TNPU_SRAM_STACK_SIZE];
};

#endif /* LL_TNPU_IOMAP_H */
