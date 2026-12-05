#ifndef BASE_H
#define BASE_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SRAM_BASE        0x80000000UL
#define SRAM_SIZE_BYTES  (16UL * 1024UL * 1024UL)

#ifndef EXTAL_CLOCK_HZ
#define EXTAL_CLOCK_HZ 24000000UL
#endif


#define BUS_MONITOR_IOBASE  0x13390000

/* TNPU Base */
#define TNPU_CCU_IOBASE     0x15700000       /*!< Address base of TNPU */
#define TNPU_DRAM_IOBASE    0x15608000       /*!< Address base of TNPU DRAM */

/* AHB1 BUS Devices Base */
#define PSRAM_IOBASE        0x133A1000
#define MSC0_IOBASE         0x13300000
#define MSC1_IOBASE         0x13310000
#define IPU_IOBASE          0x13320000
#define I2D_IOBASE          0x13330000
#define DPU_IOBASE          0x13340000
#define ISP0_IOBASE         0x13350000
#define ISP1_IOBASE         0x13360000
#define JPEGE_IOBASE        0x13200000
#define JPEGD_IOBASE        0x13210000
#define MSCALER_IOBASE      0x132A0000

#define INTC0_IOBASE        0x12300000       /*!< Address base of PLIC_V0 */
#define INTC1_IOBASE        0x12B00000       /*!< Address base of PLIC_V1 */

#define CLINT_CTRL_HP_IOBASE 0x12A00000UL     /*!< Address base of CLINT_HP */
#define CLINT_CTRL_LP_IOBASE 0x12180000UL     /*!< Address base of CLINT_LP */

/* AHB_MCU BUS Devices Base */
#define AHB_MAN_IOBASE  0x13600000
#define PDMA1_IOBASE    0x13610000
#define SADC0_IOBASE    0x13720000
#define SADC1_IOBASE    0x13730000
#define TCU_IOBASE      0x13740000
#define HP_WDT_IOBASE   0x13740000
#define PWM_IOBASE      0x13750000


/* AHB2 BUS Devices Base */
#define HARB_IOBASE     0x13400000
#define NEMC_IOBASE     0x13410000
#define PDMA0_IOBASE    0x13420000
#define AES_IOBASE      0x13430000
#define SFC_IOBASE      0x13440000
#define XIP_IOBASE      0x16000000
#define PWMA_IOBASE     0x13450000
#define CAN0_IOBASE     0x13460000      /* 64KB, CAN0*/
#define CAN1_IOBASE     0x13470000      /* 64KB, CAN1*/
#define SC_HASH_IOBASE  0x13480000
#define TPC_IOBASE      0x13490000
#define EFUSE_IOBASE    0x134A0000
#define GMAC_IOBASE     0x134B0000      /* 64KB, GMAC/MAC */
#define SC_RSA_IOBASE   0x134C0000
#define OTG_IOBASE      0x13500000

/* APB BUS Devices Base */
#define CPM_IOBASE          0x10000000
/* AIC base_addr is 0x100D1000 in LP, base_addr is 0x10001000 in HP */
#define AIC_IOBASE          0x100D1000
#define CODEC_IOBASE        0x100D2000
#define CSI_IOBASE          0x10003000
#define CSI_PHY_IOBASE      0x10004000
#define DSI_IOBASE          0x10005000
#define DSI_PHY_IOBASE      0x10006000
#define UART2_IOBASE        0x10007000
#define UART3_IOBASE        0x10008000
#define UART4_IOBASE        0x10009000
#define UART5_IOBASE        0x1000A000
#define UART6_IOBASE        0x1000B000
#define UART7_IOBASE        0x1000C000
#define SPI1_IOBASE         0x1000D000
#define SPI_SLV1_IOBASE     0x1000E000
#define DTRNG_IOBASE        0x134d0000
#define USB_PHY_IOBASE      0x10012000
#define GPIOA_BASE          0x10020000
#define GPIOB_BASE          0x10021000
#define GPIOC_BASE          0x10022000
#define GPIOD_BASE          0x100C3000
#define GPIOE_BASE          0x10024000
#define UART0_IOBASE        0x100C8000
#define UART1_IOBASE        0x100C9000
#define I2C0_IOBASE         0x100CA000
#define I2C1_IOBASE         0x10010000
#define I2C1_END_ADDR       0x10010FFF
#define I2C2_IOBASE         0x10011000
#define I2C2_END_ADDR       0x10011FFF
#define SPI0_IOBASE         0x100CB000
#define SPI_SLV0_IOBASE     0x100CC000
#define AON_IOBASE          0x100CD000
#define LP_WDT_IOBASE       0x100CE000

#define MIPI_CSI_IOBASE     0x10073000 /* 4KB,  */
#define MIPI_PHY_IOBASE     0x10076000 /* 4KB,  */

/* V0 CCU register base address. */
#define V0_CCU_IOBASE       0x12100000UL

#ifdef __cplusplus
}
#endif

#endif /* BASE_H */
