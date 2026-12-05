#include "im_config.h"

.extern risc_v_exception_handler
.extern risc_v_interrupt_handler
.extern risc_v_msoft_interrupt_handler
.extern risc_v_mtimer_interrupt_handler
.extern risc_v_mexternal_interrupt_handler
.extern risc_v_from_host_interrupt_handler
.extern risc_v_main_entry_handler

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_vector, "ax", @progbits
#endif

    .align 10

.option push
.option norelax
.option norvc

.global risc_v_vector_table
risc_v_vector_table:
    j     risc_v_exception_handler              /* IRQ_0  - 0x00 */
    j     risc_v_interrupt_handler              /* IRQ_1  - 0x04 */
    j     risc_v_interrupt_handler              /* IRQ_2  - 0x08 */
    j     risc_v_msoft_interrupt_handler        /* IRQ_3  - 0x0c - Machine mode software IRQ, ID:3 */
    j     risc_v_interrupt_handler              /* IRQ_4  - 0x10 */
    j     risc_v_interrupt_handler              /* IRQ_5  - 0x14 */
    j     risc_v_interrupt_handler              /* IRQ_6  - 0x18 */
    j     risc_v_mtimer_interrupt_handler       /* IRQ_7  - 0x1c - Machine mode timer IRQ, ID:7 */
    j     risc_v_interrupt_handler              /* IRQ_8  - 0x20 */
    j     risc_v_interrupt_handler              /* IRQ_9  - 0x24 */
    j     risc_v_interrupt_handler              /* IRQ_10 - 0x28 */
    j     risc_v_mexternal_interrupt_handler    /* IRQ_11 - 0x2c - Machine mode external IRQ, ID:11 */
    j     risc_v_interrupt_handler              /* IRQ_12 - 0x30 */
    j     risc_v_interrupt_handler              /* IRQ_13 - 0x34 */
    j     risc_v_interrupt_handler              /* IRQ_14 - 0x38 */
    j     risc_v_interrupt_handler              /* IRQ_15 - 0x3c */
    j     risc_v_from_host_interrupt_handler    /* IRQ_16 - 0x40 - V0 machine host notify IRQ, ID:16 */
    j     risc_v_interrupt_handler              /* IRQ_17 - 0x44 */
    j     risc_v_interrupt_handler              /* IRQ_18 - 0x48 */
    j     risc_v_interrupt_handler              /* IRQ_19 - 0x4c */
    j     risc_v_interrupt_handler              /* IRQ_20 - 0x50 */
    j     risc_v_interrupt_handler              /* IRQ_21 - 0x54 */
    j     risc_v_interrupt_handler              /* IRQ_22 - 0x58 */
    j     risc_v_interrupt_handler              /* IRQ_23 - 0x5c */
    j     risc_v_interrupt_handler              /* IRQ_24 - 0x60 */
    j     risc_v_interrupt_handler              /* IRQ_25 - 0x64 */
    j     risc_v_interrupt_handler              /* IRQ_26 - 0x68 */
    j     risc_v_interrupt_handler              /* IRQ_27 - 0x6c */
    j     risc_v_interrupt_handler              /* IRQ_28 - 0x70 */
    j     risc_v_interrupt_handler              /* IRQ_29 - 0x74 */
    j     risc_v_interrupt_handler              /* IRQ_30 - 0x78 */
    j     risc_v_interrupt_handler              /* IRQ_31 - 0x7C */
    j     risc_v_main_entry_handler             /* IRQ_32 - 0x80 - Entry point */

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_ACC_MODE)
#if defined(CONFIG_OS_BACKEND_FREERTOS)
#define ACC_SCHED_IRQ_ENTRY(name)    j     name##_wrapper
#else
#define ACC_SCHED_IRQ_ENTRY(name)    j     name##_handler
#endif

/* ACC MODE external IRQ(1~63) */
    # j     IRQ_RESERVED0_handler                /* 0, 0x80 */
    j     IRQ_TNPU_handler                       /* 1, 0x84 */
    j     IRQ_PSRAM1_handler                     /* 2, 0x88 */
    j     IRQ_PSRAM0_handler                     /* 3, 0x8C */
    j     IRQ_PWM_AUDIO_handler                  /* 4, 0x90 */
    j     IRQ_SFC_handler                        /* 5, 0x94 */
    j     IRQ_EFUSE_handler                      /* 6, 0x98 */
    j     IRQ_RSA_handler                        /* 7, 0x9C */
    j     IRQ_HASH_handler                       /* 8, 0xA0 */
    j     IRQ_AES_handler                        /* 9, 0xA4 */
    j     IRQ_OTG_handler                        /* 10, 0xA8 */
    j     IRQ_GMAC_handler                       /* 11, 0xAC */
    j     IRQ_CAN1_handler                       /* 12, 0xB0 */
    j     IRQ_CAN0_handler                       /* 13, 0xB4 */
    j     IRQ_TPC_handler                        /* 14, 0xB8 */
    j     IRQ_PDMA0_DIP_handler                  /* 15, 0xBC */
    j     IRQ_PDMA0_handler                      /* 16, 0xC0 */
    j     IRQ_H2ARBITER_handler                  /* 17, 0xC4 */
    j     IRQ_ISP1_handler                       /* 18, 0xC8 */
    j     IRQ_ISP0_handler                       /* 19, 0xCC */
    j     IRQ_DPU_handler                        /* 20, 0xD0 */
    j     IRQ_I2D_handler                        /* 21, 0xD4 */
    j     IRQ_IPU_handler                        /* 22, 0xD8 */
    j     IRQ_MSC1_handler                       /* 23, 0xDC */
    j     IRQ_MSC0_handler                       /* 24, 0xE0 */
    j     IRQ_DSITX_handler                      /* 25, 0xE4 */
    j     IRQ_CSIRX_handler                      /* 26, 0xE8 */
    j     IRQ_DTRNG_handler                      /* 27, 0xEC */
    j     IRQ_MONITOR_handler                    /* 28, 0xF0 */
    j     IRQ_SSLV1_handler                      /* 29, 0xF4 */
    j     IRQ_SSI1_handler                       /* 30, 0xF8 */
    j     IRQ_I2C2_handler                       /* 31, 0xFC */

    j     IRQ_I2C1_handler                       /* 32, 0x100 */
    j     IRQ_UART7_handler                      /* 33, 0x104 */
    j     IRQ_UART6_handler                      /* 34, 0x108 */
    j     IRQ_UART5_handler                      /* 35, 0x10C */
    j     IRQ_UART4_handler                      /* 36, 0x110 */
    j     IRQ_UART3_handler                      /* 37, 0x114 */
    j     IRQ_UART2_handler                      /* 38, 0x118 */
    j     IRQ_JPEG_ENC_handler                   /* 39, 0x11C */
    j     IRQ_SCALER_handler                     /* 40, 0x120 */
    j     IRQ_JPEG_DEC_handler                   /* 41, 0x124 */
    j     IRQ_TCU_OST_handler                    /* 42, 0x128 */
    j     IRQ_TCU_WDT_handler                    /* 43, 0x12C */
    j     IRQ_TCU_handler                        /* 44, 0x130 */
    j     IRQ_PWM_handler                        /* 45, 0x134 */
    j     IRQ_SADC0_handler                      /* 46, 0x138 */
    j     IRQ_SADC1_handler                      /* 47, 0x13C */
    j     IRQ_GPIOA_handler                      /* 48, 0x140 */
    j     IRQ_GPIOB_handler                      /* 49, 0x144 */
    j     IRQ_GPIOC_handler                      /* 50, 0x148 */
    j     IRQ_GPIOE_handler                      /* 51, 0x14C */
    j     IRQ_HMAN_MCU_handler                   /* 52, 0x150 */
    j     IRQ_PWM_UPDATE_handler                 /* 53, 0x154 */
    j     IRQ_CPU_V0_handler                     /* 54, 0x158 */
    j     IRQ_PDMA1_handler                      /* 55, 0x15C */
    j     IRQ_PDMA1_DIP_handler                  /* 56, 0x160 */
    j     IRQ_UART0_handler                      /* 57, 0x164 */
    j     IRQ_UART1_handler                      /* 58, 0x168 */
    j     IRQ_I2C0_handler                       /* 59, 0x16C */
    j     IRQ_SSI0_handler                       /* 60, 0x170 */
    j     IRQ_SSLV0_handler                      /* 61, 0x174 */
    j     IRQ_GPIOD_handler                      /* 62, 0x178 */
    j     IRQ_AIC_handler                        /* 63, 0x17C */

/* ACC mode software IRQ */
    ACC_SCHED_IRQ_ENTRY(IRQ_V_MSOFT)             /* 64, 0x180 */
/* ACC mode timer IRQ */
    j     IRQ_V_MTIMER_handler                   /* 65, 0x184 */
/* ACC mode from host IRQ */
    j     IRQ_V_HOST_NOTIFY_handler              /* 66, 0x188 - V0 only host notify IRQ */
#undef ACC_SCHED_IRQ_ENTRY
#endif

.option pop

.section .note.GNU-stack, "", @progbits
