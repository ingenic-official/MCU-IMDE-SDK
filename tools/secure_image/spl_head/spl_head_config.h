/*
 * Copyright (C) 2024, Ingenic Semiconductor Co.,Ltd.
 * Author: Keven <keven.ywhan@ingenic.com>
 */

#ifndef SPL_HEAD_CONFIG_H
#define SPL_HEAD_CONFIG_H

#include <stdint.h>

/*
 * BootROM container layouts of the G32S10 SPL image.
 *
 * The first 64 bytes carry the boot parameters consumed by the BootROM and by
 * the burning tool; everything from offset 0x40 on is the optional SPL
 * environment block.  Offsets are fixed:
 *   0x000 magic / flash parameters / burn parameter version
 *   0x010 declared SPL length
 *   0x014 AES parameters
 *   0x017 firmware secure boot enable
 *   0x040 SPL environment block
 *   0x200 RSA signature
 *   0x400 RSA modulus
 *   0x600 AES key
 *   0x620 AES IV
 *   0x800 SPL body
 */

/* NOR flash boot parameters of the container head. */
typedef struct {
    unsigned char flash_type;           /* 0xAA: NOR flash, 0x00: NAND flash */
    unsigned char reserved_0;           /* reserved */
    unsigned char xip_en;               /* execute-in-place enable */
    unsigned char reserved_1;           /* reserved */
} nor_flash_t;

/* NAND flash boot parameters of the container head. */
typedef struct {
    unsigned char flash_type;           /* 0xAA: NOR flash, 0x00: NAND flash */
    unsigned char crc;                  /* CRC7 over the stored SPL body */
    unsigned char ppb;                  /* bytes per page */
    unsigned char bpp;                  /* pages per block */
} nand_flash_t;

/* CPCCR clock divider register written by the BootROM from the SPL env block. */
typedef union {
    uint32_t d32;                       /* raw register value */
    struct {
        unsigned int cdiv: 4;           /* CPU clock divider */
        unsigned int l2cdiv: 4;         /* L2 clock divider */
        unsigned int h0div: 4;          /* AHB0 clock divider */
        unsigned int h2div: 4;          /* AHB2 clock divider */
        unsigned int pdiv: 4;           /* APB clock divider */
        unsigned int ce_ahb2: 1;        /* AHB2 clock enable */
        unsigned int ce_ahb0: 1;        /* AHB0 clock enable */
        unsigned int ce_cpu: 1;         /* CPU clock enable */
        unsigned int gate_sclka: 1;     /* SCLKA clock gate */
        unsigned int sel_h2pll: 2;      /* H2 PLL source */
        unsigned int sel_h0pll: 2;      /* H0 PLL source */
        unsigned int sel_cpll: 2;       /* CPU PLL source */
        unsigned int sel_src: 2;        /* system clock source */
    } b;
} reg_cpccr_t;

/* NAND timing registers written by the BootROM from the SPL env block. */
typedef union {
    uint32_t nand_timing[4];            /* raw register value */
    struct {
        unsigned set_rw: 8;
        unsigned wait_rw: 8;
        unsigned hold_rw: 8;
        unsigned set_cs: 8;
        unsigned wait_cs: 8;
        unsigned trr: 8;
        unsigned tedo: 8;
        unsigned trpre: 8;
        unsigned twpre: 8;
        unsigned tds: 8;
        unsigned tdh: 8;
        unsigned twpst: 8;
        unsigned tdqsre: 8;
        unsigned trhw: 8;
        unsigned t1: 8;
        unsigned t2: 8;
    } b;
} nand_timing_t;

/* One clock/power register write performed by the BootROM before the SPL runs. */
typedef struct {
    unsigned int set_addr;              /* register to write */
    unsigned int poll_addr;             /* register to poll */
    unsigned int value;                 /* value to write */
    unsigned int poll_h_mask;           /* bits that must read back set */
    unsigned int poll_l_mask;           /* bits that must read back clear */
} cpm_desc_t;

/* SPL environment block at offset 0x40: PLL and NAND setup run by the BootROM. */
typedef struct {
    unsigned int id;                    /* block identifier, "INGE" */
    unsigned int length;                /* SPL length covered by this block */
    unsigned int pll_freq;              /* PLL frequency in Hz, 0 when unused */
    reg_cpccr_t cpccr;                  /* CPCCR value applied by the BootROM */
    nand_timing_t nand_timing;          /* NAND timing, zero on this SoC */
    cpm_desc_t cpm_desc[11];            /* clock/power descriptor list */
} spl_env_params_t;

/* SFC (NOR/NAND) boot head. */
typedef struct {
    unsigned char flash_addr_len[8];    /* flash address/length parameters */
    union {
        nor_flash_t nor;
        nand_flash_t nand;
    } flash;
    unsigned char reserved_0[3];
    unsigned char burn_params_version;  /* burn parameter version, 0 or 1 */
    unsigned int length;                /* declared SPL length in bytes */
    unsigned char aes_mode;             /* 0: AES128-CBC 1: AES256-CBC 2: AES128-ECB 3: AES256-ECB */
    unsigned char reserved_0x015;       /* not used; this tool always writes 0 */
    unsigned char aes_key_cfg_mode;     /* AES key configuration mode */
    unsigned char firmware_secure_boot_en; /* 1: BootROM verifies the SPL signature */
    unsigned char reserved1[39];        /* padding up to offset 0x40 */
    spl_env_params_t spl_env;           /* SPL environment block at offset 0x40 */
} sfc_boot_head_t;

/* MSC (SD/MMC) boot head. */
typedef struct {
    unsigned int check_id;              /* MSC boot head identifier */
    unsigned char reserved_0[12];
    unsigned int length;                /* declared SPL length in bytes */
    unsigned char aes_mode;
    unsigned char reserved_0x015;       /* not used; this tool always writes 0 */
    unsigned char aes_key_cfg_mode;
    unsigned char reserved_1[40];       /* padding up to offset 0x40 */
    spl_env_params_t spl_env;
} msc_boot_head_t;

#endif /* SPL_HEAD_CONFIG_H */
