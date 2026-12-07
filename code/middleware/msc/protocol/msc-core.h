/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */

#ifndef __MSC_CORE_H__
#define __MSC_CORE_H__

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <msc-emmc.h>
#include <os/os.h>
#include <drivers/g32s10/msc/hal_msc.h>

#define MSC_HOST_SPEC_300              0x2U

/* data bus width */
#define MSC_BUS_WIDTH_MASK              0x3
#define MSC_BUS_WIDTH_1                 0
#define MSC_BUS_WIDTH_4                 2
#define MSC_BUS_WIDTH_8                 3

/*
 * MSC Command Responses
 */
#define MSC_RSP_PRESENT                 (1 << 0)
#define MSC_RSP_136                     (1 << 1)        /* 136 bit response */
#define MSC_RSP_CRC                     (1 << 2)        /* expect valid crc */
#define MSC_RSP_BUSY                    (1 << 3)        /* card may send busy */
#define MSC_RSP_OPCODE                  (1 << 4)        /* response contains opcode */

#define MSC_CMD_MASK                    (3 << 5)        /* non-SPI command type */
#define MSC_CMD_AC                      (0 << 5)
#define MSC_CMD_ADTC                    (1 << 5)
#define MSC_CMD_BC                      (2 << 5)
#define MSC_CMD_BCR                     (3 << 5)


/*
 * These are the native response types, and correspond to valid bit
 * patterns of the above flags.  One additional valid pattern
 * is all zeros, which means we don't expect a response.
 */
#define MSC_RSP_NONE                    (0)
#define MSC_RSP_R1                      (MSC_RSP_PRESENT | MSC_RSP_CRC | MSC_RSP_OPCODE)
#define MSC_RSP_R1B                     (MSC_RSP_PRESENT | MSC_RSP_CRC | \
                                         MSC_RSP_OPCODE | MSC_RSP_BUSY)
#define MSC_RSP_R2                      (MSC_RSP_PRESENT | MSC_RSP_136 | MSC_RSP_CRC)
#define MSC_RSP_R3                      (MSC_RSP_PRESENT)
#define MSC_RSP_R4                      (MSC_RSP_PRESENT)
#define MSC_RSP_R5                      (MSC_RSP_PRESENT | MSC_RSP_CRC | MSC_RSP_OPCODE)
#define MSC_RSP_R6                      (MSC_RSP_PRESENT | MSC_RSP_CRC | MSC_RSP_OPCODE)
#define MSC_RSP_R7                      (MSC_RSP_PRESENT | MSC_RSP_CRC | MSC_RSP_OPCODE)

#define msc_resp_type(cmd)              ((cmd)->resp_type & \
                                         (MSC_RSP_PRESENT | MSC_RSP_136 | \
                                          MSC_RSP_CRC | MSC_RSP_BUSY | \
                                          MSC_RSP_OPCODE))

#define MSC_VDD_165_195                 0x00000080  /* VDD voltage 1.65 - 1.95 */
#define MSC_VDD_20_21                   0x00000100  /* VDD voltage 2.0 ~ 2.1 */
#define MSC_VDD_21_22                   0x00000200  /* VDD voltage 2.1 ~ 2.2 */
#define MSC_VDD_22_23                   0x00000400  /* VDD voltage 2.2 ~ 2.3 */
#define MSC_VDD_23_24                   0x00000800  /* VDD voltage 2.3 ~ 2.4 */
#define MSC_VDD_24_25                   0x00001000  /* VDD voltage 2.4 ~ 2.5 */
#define MSC_VDD_25_26                   0x00002000  /* VDD voltage 2.5 ~ 2.6 */
#define MSC_VDD_26_27                   0x00004000  /* VDD voltage 2.6 ~ 2.7 */
#define MSC_VDD_27_28                   0x00008000  /* VDD voltage 2.7 ~ 2.8 */
#define MSC_VDD_28_29                   0x00010000  /* VDD voltage 2.8 ~ 2.9 */
#define MSC_VDD_29_30                   0x00020000  /* VDD voltage 2.9 ~ 3.0 */
#define MSC_VDD_30_31                   0x00040000  /* VDD voltage 3.0 ~ 3.1 */
#define MSC_VDD_31_32                   0x00080000  /* VDD voltage 3.1 ~ 3.2 */
#define MSC_VDD_32_33                   0x00100000  /* VDD voltage 3.2 ~ 3.3 */
#define MSC_VDD_33_34                   0x00200000  /* VDD voltage 3.3 ~ 3.4 */
#define MSC_VDD_34_35                   0x00400000  /* VDD voltage 3.4 ~ 3.5 */
#define MSC_VDD_35_36                   0x00800000  /* VDD voltage 3.5 ~ 3.6 */

/*
 * OCR bits are mostly in host.h
 */
#define MSC_CARD_BUSY                   0x80000000  /* Card Power up status bit */

/*
 * MSC Erase
 */
#define MSC_ERASE_ARG                   0x00000000
#define MSC_SECURE_ERASE_ARG            0x80000000
#define MSC_TRIM_ARG                    0x00000001
#define MSC_DISCARD_ARG                 0x00000003
#define MSC_SECURE_TRIM1_ARG            0x80000001
#define MSC_SECURE_TRIM2_ARG            0x80008000

#define MSC_SECURE_ARGS                 0x80000000
#define MSC_TRIM_ARGS                   0x00008001

/*
 * power mode
 */
#define MSC_POWER_OFF                   0
#define MSC_POWER_UP                    1
#define MSC_POWER_ON                    2

/*
 * timing specification used
 */
#define MSC_TIMING_LEGACY               0
#define MSC_TIMING_EMMC_HS               1
#define MSC_TIMING_SD_HS                2
#define MSC_TIMING_UHS_SDR12            3
#define MSC_TIMING_UHS_SDR25            4
#define MSC_TIMING_UHS_SDR50            5
#define MSC_TIMING_UHS_SDR104           6
#define MSC_TIMING_UHS_DDR50            7
#define MSC_TIMING_EMMC_DDR52            8
#define MSC_TIMING_EMMC_HS200            9
#define MSC_TIMING_EMMC_HS400            10


/*
 * signalling voltage (1.8V or 3.3V)
 */
#define MSC_SIGNAL_VOLTAGE_330          0
#define MSC_SIGNAL_VOLTAGE_180          1
#define MSC_SIGNAL_VOLTAGE_120          2

/*
 * driver type (A, B, C, D)
 */
#define MSC_SET_DRIVER_TYPE_B           0
#define MSC_SET_DRIVER_TYPE_A           1
#define MSC_SET_DRIVER_TYPE_C           2
#define MSC_SET_DRIVER_TYPE_D           3

struct msc_sg_entry {
    void *addr;
    uint32_t len;
};

struct msc_data {
    union {
        char *dest;
        const char *src;
    };
    uint32_t blksz;      /* data block size */
    uint32_t blocks;     /* number of blocks */
    error_code_t error;  /* data error */
    uint32_t flags;
    uint32_t bytes_xfered; /* 传输完成字节数 */
    /*
     * Optional scatter/gather payload. When NULL, src/dest above describes a
     * single contiguous buffer. The SG array and all payload buffers must
     * remain valid until msc_send_cmd_data() returns.
     */
    const struct msc_sg_entry *sgs;
    uint32_t sg_count;
};

struct msc_cmd {
    uint32_t opcode;
    uint32_t arg;
    uint32_t resp[4];
    uint32_t resp_type;
    uint32_t retries;
    error_code_t error;
};


struct msc_host {
    int index;
    hal_msc_drv_t *drv;
    struct msc_card *card;
    char name[16];
    uint32_t voltages;
    uint32_t capacity;
    uint32_t capacity2;
    uint8_t expected_device_type;

    uint32_t version;       /* host controller version */
    uint32_t bus_width;
    uint32_t power_mode;    /* power supply mode:MSC_POWER_OFF / MSC_POWER_ON / MSC_POWER_UP */
    uint16_t min_voltage;   /* OCR指示支持最低工作电压 */
    uint8_t  timing;        /* timing specification used */
    uint32_t max_current_330;/* for SD Host Controller spec V3.0 */
    uint32_t max_current_300;/* for SD Host Controller spec V3.0 */
    uint32_t max_current_180;/* for SD Host Controller spec V3.0 */

    uint32_t flag;          /* cmddat: cmd & data */
    uint32_t clock;

    uint32_t f_min;
    uint32_t f_max;

    struct mutex mutex;
    thread_cond_t dete_change_cond;
    thread_cond_t dete_change_finish;
    thread_ptr_t detect_thread;
    bool detect_stop;
    error_code_t detect_status;

    uint32_t max_req_size;  /* maximum number of bytes in one req */
    uint32_t max_blk_size;  /* maximum size of one msc block */
    uint32_t max_blk_count; /* maximum number of blocks in one req */

    uint32_t claimed:1; /* host exclusively claimed */
    thread_ptr_t claim_thread;
    uint32_t claim_depth;
    uint32_t sdio_irqs;
    thread_ptr_t sdio_irq_thread;
    thread_waiter_t waiter;
    int sdio_irq_pending;

    error_code_t (*set_ios)(struct msc_host *msc);
    error_code_t (*send_cmd_data)(struct msc_host *msc, struct msc_cmd *cmd, struct msc_data *data);
    error_code_t (*get_card_status)(struct msc_host *msc, bool *present_out);
    error_code_t (*execute_tuning)(struct msc_host *msc, int opcode);  /* for HS200 mode */
    void (*enable_sdio_irq)(struct msc_host *host, int enable);
    bool (*supports_1v8)(struct msc_host *host);
    error_code_t (*set_1v8)(struct msc_host *host, bool enable);

    void *private;
};


error_code_t msc_send_cmd_data(struct msc_host *msc, struct msc_cmd *cmd, struct msc_data *data);
error_code_t msc_send_status(struct msc_card *card, uint32_t *status);
error_code_t msc_go_idle(struct msc_host *msc);
error_code_t msc_execute_tuning(struct msc_card *card);
error_code_t msc_set_bus_width(struct msc_host *msc, uint32_t width);
error_code_t msc_set_clock(struct msc_host *msc, uint32_t clock);
error_code_t msc_set_timing(struct msc_host *msc, uint32_t timing);
error_code_t __msc_set_signal_voltage(struct msc_host *msc, int signal_voltage);
error_code_t msc_set_signal_voltage(struct msc_host *host, int signal_voltage, uint32_t ocr);
error_code_t msc_select_voltage(struct msc_host *msc, uint32_t ocr, uint32_t *selected_ocr_out);

error_code_t msc_core_init(struct msc_host *msc);
void msc_core_deinit(struct msc_host *msc);
error_code_t msc_detect_change(struct msc_host *msc);

error_code_t msc_voltage_switch(struct msc_host *msc, bool enable_1v8);
bool msc_voltage_1v8_check(struct msc_host *msc);
error_code_t msc_ctrl_real_clk_get(int index, uint32_t *rate_out);
error_code_t msc_power_off(struct msc_host *msc);
error_code_t msc_power_cycle(struct msc_host *msc, uint32_t ocr);

#endif /* __MSC_CORE_H__ */
