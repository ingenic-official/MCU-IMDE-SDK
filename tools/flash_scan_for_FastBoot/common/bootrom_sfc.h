#ifndef __S10_SFC_H__
#define __S10_SFC_H__

#define JZ_MAX_SFC_NUM  1
#define SFC_BASE                (0x13440000) /* S10 base on T32 */
#define SFC_OFFSET              (0x10000)    /* S10 not need */

#define SFC_GLB0(n)             (SFC_BASE +(n)*SFC_OFFSET+ 0x0000)              /*S10 */
#define SFC_DEV_CONF(n)         (SFC_BASE +(n)*SFC_OFFSET+ 0x0004)              /*S10 */
#define SFC_DEV_STA_EXP(n)      (SFC_BASE +(n)*SFC_OFFSET+ 0x0008)              /*S10 */
#define SFC_DEV_STA_RT(n)       (SFC_BASE +(n)*SFC_OFFSET+ 0x000c)              /*S10 */
#define SFC_DEV_STA_MSK(n)      (SFC_BASE +(n)*SFC_OFFSET+ 0x0010)              /*S10 */
#define SFC_TRAN_CONF0(n,m)     (SFC_BASE +(n)*SFC_OFFSET+ 0x0014 + (m * 4))    /*S10 modify SFC_TRAN_CONF -> SFC_TRAN_CONF0 */
#define SFC_TRAN_LEN(n)         (SFC_BASE +(n)*SFC_OFFSET+ 0x002c)              /*S10 */
#define SFC_DEV_ADDR(n,m)       (SFC_BASE +(n)*SFC_OFFSET+ 0x0030 + (m * 4))    /*S10 */
#define SFC_DEV_ADDR_PLUS(n,m)  (SFC_BASE +(n)*SFC_OFFSET+ 0x0048 + (m * 4))    /*S10 */
#define SFC_MEM_ADDR(n)         (SFC_BASE +(n)*SFC_OFFSET+ 0x0060)              /*S10 */
#define SFC_TRIG(n)             (SFC_BASE +(n)*SFC_OFFSET+ 0x0064)              /*S10 */
#define SFC_SR(n)               (SFC_BASE +(n)*SFC_OFFSET+ 0x0068)              /*S10 */
#define SFC_SCR(n)              (SFC_BASE +(n)*SFC_OFFSET+ 0x006c)              /*S10 */
#define SFC_INTC(n)             (SFC_BASE +(n)*SFC_OFFSET+ 0x0070)              /*S10 */
#define SFC_FSM(n)              (SFC_BASE +(n)*SFC_OFFSET+ 0x0074)              /*S10 */
#define SFC_CGE(n)              (SFC_BASE +(n)*SFC_OFFSET+ 0x0078)              /*S10 */
#define SFC_GLB1(n)             (SFC_BASE +(n)*SFC_OFFSET+ 0x0094)              /*S10 */
#define SFC_TRAN_CONF1(n,m)     (SFC_BASE +(n)*SFC_OFFSET+ 0x009c + (m * 4))    /*S10 */
#define SFC_RM_DR(n)            (SFC_BASE +(n)*SFC_OFFSET+ 0x1000)              /*S10 */

/* SFC Global0 Register (SFC_GLB0) */
#define DES_EN                  (1 << 15)                       /*S10  ADD */
#define CDT_EN                  (1 << 14)                       /*S10  ADD */
#define TRAN_DIR                (1 << 13)                       /*S10  */
#define THRESHOLD_OFFSET        (7)                             /*S10  */
#define THRESHOLD_MSK           (0x3f << THRESHOLD_OFFSET)       /*S10  */
#define OP_MODE                 (1 << 6)                        /*S10  */
#define PHASE_NUM_OFFSET        (3)                             /*S10  */
#define PHASE_NUM_MSK           (0x7 << PHASE_NUM_OFFSET)       /*S10  */
#define WP_EN                   (1 << 2)                        /*S10  */
#define BURST_MD_OFFSET         (0)                             /*S10  */
#define BURST_MD_MSK            (0x3 << BURST_MD_OFFSET)        /*S10  */

/* SFC Global1 Register (SFC_GLB1) */
#define SOFT_RESET_OFFSET   (15)                        /*S10  ADD */
#define SOFT_RESET_MSK      (0x3f << SOFT_RESET_OFFSET) /*S10  ADD */
#define SOFT_RESET          (10 << SOFT_RESET_OFFSET)    /*S10  ADD */
#define MODE_BIT_OFFSET         (5)                     /*S10  ADD */
#define MODE_BIT_MSK            (0xff << MODE_BIT_OFFSET)                /*S10  ADD */
#define XIP_EN                  (0x1 << 4)
#define DQS_EN                  (1 << 2)                /*S10  ADD */
#define CHIP_SEL_OFFSET         (0)                     /*S10  ADD */
#define CHIP_SEL_MSK            (3 << CHIP_SEL_OFFSET)  /*S10  ADD */

/* SFC Device Configure Register (SFC_DEV_CONF) */
#define STA_ENDIAN              (31)                    /*S10  ADD */
#define SMP_DELAY_OFFSET        (16)                    /*S10  */
#define SMP_DELAY_MSK           (0x1f << SMP_DELAY_OFFSET) /*S10  modify 0x3->0x1f */
#define CMD_TYPE                (1 << 15)                /*S10  */
#define STA_TYPE_OFFSET         (13)                     /*S10  */
#define STA_TYPE_MSK            (0x3 << STA_TYPE_OFFSET) /*S10  */
#define THOLD_OFFSET            (11)                     /*S10  */
#define THOLD_MSK               (0x3 << THOLD_OFFSET)    /*S10  */
#define TSETUP_OFFSET           (9)                      /*S10  */
#define TSETUP_MSK              (0x3 << TSETUP_OFFSET)   /*S10  */
#define TSH_OFFSET              (5)                      /*S10  */
#define TSH_MSK                 (0xf << TSH_OFFSET)      /*S10  */
#define CPHA                    (1 << 4)                 /*S10  */
#define CPOL                    (1 << 3)                 /*S10  */
#define CEDL                    (1 << 2)                 /*S10  */
#define HOLDDL                  (1 << 1)                 /*S10  */
#define WPDL                    (1 << 0)                 /*S10  */

/* SFC Transfer Configure0 Register (phase0-phase5) (SFC_TRAN_CONF0(n)) */
#define CLK_MODE_OFFSET         (29)                    /*S10 modify TRAN_MODE_OFFSET->CLK_MODE_OFFSET */
#define CLK_MODE_MSK            (0x7 << CLK_MODE_OFFSET)        /*S10 modify TRAN_MODE_MSK->CLK_MODE_MSK */
#define ADDR_WIDTH_OFFSET       (26)                    /*S10 */
#define ADDR_WIDTH_MSK          (0x7 << ADDR_WIDTH_OFFSET)        /*S10 */
#define POLLEN                  (1 << 25)                /*S10 */
#define CMDEN                   (1 << 24)                /*S10 */
#define FMAT                    (1 << 23)                /*S10 */
#define DMYBITS_OFFSET          (17)                    /*S10 */
#define DMYBITS_MSK             (0x3f << DMYBITS_OFFSET)        /*S10 */
#define DATEEN                  (1 << 16)                /*S10 */
#define CMD_OFFSET              (0)                    /*S10 */
#define CMD_MSK                 (0xffff << CMD_OFFSET)            /*S10 */

/* SFC Transfer Configure1 Register (phase0-phase5) (SFC_TRAN_CONF1(n)) */
#define DATA_ENDIAN             (1 << 18)                /*S10 ADD */
#define WORD_UNIT_OFFSET        (16)                    /*S10 ADD */
#define WORD_UNIT_MSK           (3 << WORD_UNIT_OFFSET)            /*S10 ADD */
#define TRAN_MODE_OFFSET        (4)                    /*S10 ADD */
#define TRAN_MODE_MSK           (0xf << TRAN_MODE_OFFSET)        /*S10 ADD */

#define DUAL_MODE               (0x2)
#define QUAD_MODE               (0x6)

/* SFC Trigger Register (SFC_TRIG) */
#define FLUSH                   (1 << 2)                /*S10 */
#define STOP                    (1 << 1)                /*S10 */
#define START                   (1 << 0)                /*S10 */

/* SFC Status Register (SFC_SR) */
#define FIFONUM_OFFSET          (16)                    /*S10 */
#define FIFONUM_MSK             (0x7f << FIFONUM_OFFSET)        /*S10 */
#define BUSY_OFFSET             (5)                     /*S10 */
#define BUSY_MSK                (0x3 << BUSY_OFFSET)    /*S10 */
#define END                     (1 << 4)                /*S10 */
#define TRAN_REQ                (1 << 3)                /*S10 */
#define RECE_REQ                (1 << 2)                /*S10 */
#define OVER                    (1 << 1)                /*S10 */
#define UNDER                   (1 << 0)                /*S10 */

/* SFC Status Clear Register (SFC_SCR) */
#define CLR_END                 (1 << 4)                /*S10 */
#define CLR_TREQ                (1 << 3)                /*S10 */
#define CLR_RREQ                (1 << 2)                /*S10 */
#define CLR_OVER                (1 << 1)                /*S10 */
#define CLR_UNDER               (1 << 0)                /*S10 */

/* SFC Interrupt Controller Register (SFC_INTC) */
#define MASK_END                (1 << 4)                /*S10 */
#define MASK_TREQ               (1 << 3)                /*S10 */
#define MASK_RREQ               (1 << 2)                /*S10 */
#define MASK_OVER               (1 << 1)                /*S10 */
#define MASK_UNDR               (1 << 0)                /*S10 */

/* SFC FSM Register (SFC_FSM) */
#define FSM_AHB_OFFSET          (16)                    /*S10 */
#define FSM_AHB_MSK             (0xf << FSM_AHB_OFFSET) /*S10 */
#define FSM_SPI_OFFSET          (8)                     /*S10 modify 11->8 */
#define FSM_SPI_MSK             (0xff << FSM_SPI_OFFSET) /*S10 modify 1f->ff */
#define FSM_DMAC_OFFSET         (4)                     /*S10 delete FSM_CLK; modify 3->4 */
#define FSM_DMAC_MSK            (0x7 << FSM_DMAC_OFFSET) /*S10 */
#define FSM_RMC_OFFSET          (0)                     /*S10 */
#define FSM_RMC_MSK             (0x7 << FSM_RMC_OFFSET) /*S10 */

/*S10delete SFC_CGE */

//For SPI NAND flash get feature
#define SPINAND_IS_BUSY         (0x1 << 0)

#define SFC_FIFO_LEN            (63)    /* 64 entries x 32 bits wide data FIFO */
#define THRESHOLD               (31)

#endif /* __S10_SFC_H__ */
