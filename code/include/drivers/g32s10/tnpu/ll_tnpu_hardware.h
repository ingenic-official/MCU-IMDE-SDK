/* CCU registers, IMPID 0x150 (g32s10); V0 window at CCU + 0x1000. */
#ifndef LL_TNPU_HARDWARE_H
#define LL_TNPU_HARDWARE_H

#define TNPU_CCU_PMA_COUNT              (8)

struct tnpu_ccu_regs {
	volatile unsigned int ccsr;                     /* 0x000 */
	volatile unsigned int reserved_0[0x3];
	volatile unsigned int time_l;                   /* 0x010 */
	volatile unsigned int time_h;                   /* 0x014 */
	volatile unsigned int time_cmp_l;               /* 0x018 */
	volatile unsigned int time_cmp_h;               /* 0x01C */
	volatile unsigned int irq_mask_l;               /* 0x020 */
	volatile unsigned int irq_mask_h;               /* 0x024 */
	volatile unsigned int irq_pend_l;               /* 0x028 */
	volatile unsigned int irq_pend_h;               /* 0x02c */
	volatile unsigned int error_epc;                /* 0x030 */
	volatile unsigned int index;                    /* 0x034 */
	volatile unsigned int impid;                    /* 0x038 */
	volatile unsigned int reserved_1[1];            /* 0x03C */
	volatile unsigned int pma0[TNPU_CCU_PMA_COUNT]; /* 0x040-0x05C  */
	volatile unsigned int pma1[TNPU_CCU_PMA_COUNT]; /* 0x060-0x07C  */
	volatile unsigned int reserved_2[1];
	volatile unsigned int nna_int_type;             /* 0x084 */
	volatile unsigned int mscr;                     /* 0x088 */
	volatile unsigned int dram_match;               /* 0x08C */
	volatile unsigned int reserved_3[24];
	volatile unsigned int csrr;                     /* 0x0F0 */
	volatile unsigned int reserved_4[2];
	volatile unsigned int cscr;                     /* 0x0FC */
	volatile unsigned int becr;                     /* 0x100 */
};

struct tnpu_ccu_slave_regs {
	volatile unsigned int reserved_0[1];            /* 0x0 */
	volatile unsigned int crer;                     /* 0x4 */
	volatile unsigned int fromhost;                 /* 0x8 */
	volatile unsigned int tohost;                   /* 0xc */
};

#endif /* LL_TNPU_HARDWARE_H */
