/*
 * Copyright (C) 2024, Ingenic Semiconductor Co.,Ltd.
 * Author: Keven <keven.ywhan@ingenic.com>
 */

/*
 * G32S10 SPL boot head configuration tool.
 *
 * Writes the BootROM container of an SPL image: declared length, burn
 * parameter version, firmware secure boot enable, AES parameters, the NAND
 * body CRC7 and, optionally, the SPL environment block.
 *
 * Ported from the reference implementation shipped with the SPL tree
 * (scripts/tool/spl_head_config.c).  The reference selects its behaviour at
 * compile time through Kconfig symbols; this port takes the same inputs as
 * command-line options so one binary can serve every configuration that the
 * SDK packaging step needs.  Field semantics and byte layout are unchanged.
 *
 * The declared length is the number of bytes the BootROM loads and the range
 * the CRC7 and the signature cover: [0x800, length).  For an encrypted image
 * the packaging order is encrypt -> CRC7 -> sign, mirroring the BootROM
 * order of CRC7 check, signature verification, then decryption.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <getopt.h>

#include "spl_head_config.h"

#define SPL_MAX_SIZE        (1 * 1024 * 1024)
#define SPL_HEAD_SIZE       (2 * 1024)
#define SPL_ALIGN_SIZE      64

/*
 * BootROM clock parameters used by the SPL environment block.  Silicon keeps
 * the reference values (PLL 576 MHz, H2 200/PCLK 100 MHz); the FPGA build has
 * no such clock tree and uses a single register poke instead.
 */
#define SEL_SCLKA       2
#define SEL_CPU         1
#define SEL_H0          1
#define SEL_H2          1
#define DIV_PCLK        8
#define DIV_H2          4
#define DIV_H0          4
#define DIV_L2          2
#define DIV_CPU         1

#define CPCCR_CFG       (((SEL_SCLKA & 3) << 30)        \
                 | ((SEL_CPU & 3) << 28)        \
                 | ((SEL_H0 & 3) << 26)         \
                 | ((SEL_H2 & 3) << 24)         \
                 | (((DIV_PCLK - 1) & 0xf) << 16)   \
                 | (((DIV_H2 - 1) & 0xf) << 12)     \
                 | (((DIV_H0 - 1) & 0xf) << 8)      \
                 | (((DIV_L2 - 1) & 0xf) << 4)      \
                 | (((DIV_CPU - 1) & 0xf) << 0))

#define BOOTROM_PLLFREQ_SILICON 576000000
#define BOOTROM_PLLFREQ_FPGA    0

enum spl_boot_mode {
    SPL_BOOT_NAND,
    SPL_BOOT_NOR,
    SPL_BOOT_MMC,
};

enum spl_env_mode {
    SPL_ENV_NONE,
    SPL_ENV_SILICON,
    SPL_ENV_FPGA,
};

typedef struct {
    enum spl_boot_mode boot;
    enum spl_env_mode env;
    int secure_boot;        /* firmware_secure_boot_en */
    int aes_enable;         /* write aes_mode/key_cfg_mode */
    int aes_mode;
    int aes_key_cfg_mode;
    int msc_index;          /* 0 or 1, only for --boot mmc */
    int keep_length;        /* keep the length already stored in the head */
    int pad_to_align;       /* pad the file to SPL_ALIGN_SIZE */
} spl_head_options_t;

/* Descriptor lists copied into the SPL environment block. */
static const cpm_desc_t silicon_sfc_desc[11] = {
    /* saddr,        paddr,           value,     poll_h_mask,  poll_l_mask */

    /* APLL = 600 MHz
     * PLLM:100(0x64); PLLN:0x1; PLLOD1:0x4; PLLOD2:0x1;
     * (((0x64) << 20) | ((0x1) << 14) | ((0x4) << 11) | ((0x1) << 8))
     */
    {0x10000010,    0x10000010, 0x06406101, 0x8,    0x0},
    /* MPLL = 1200 MHz
     * PLLM:100(0x64); PLLN:0x1; PLLOD1:0x2; PLLOD2:0x1;
     * (((0x64) << 20) | ((0x1) << 14) | ((0x2) << 11) | ((0x1) << 8))
     */
    {0x10000014,    0x10000014, 0x06405101, 0x8,    0x0},

    /* CPCCR: set dividers, then switch clock source */
    {0x10000000,    0x100000d4, 0x557b5510, 0x0,    0x7},
    {0x1000002c,    0x100000d4, 0x610003b5, 0x0,    0x18},
    {0x10000000,    0x100000d4, 0x9a0b5510, 0x3c000000, 0x0},
    {0x1000002c,    0x100000d4, 0x410003b5, 0xc0000000, 0x0},

    /* SFC clock: 60 MHz * 1/2 = 30 MHz */
    {0x10000058,    0x10000058, 0x60000113, 0x0,    0x10000000},

    {0xffffffff,    0xffffffff, 0x00000000, 0x0,    0x0},
};

static const cpm_desc_t silicon_msc0_desc[11] = {
    {0x10000010,    0x10000010, 0x06406101, 0x8,    0x0},
    {0x10000014,    0x10000014, 0x06405101, 0x8,    0x0},
    {0x10000000,    0x100000d4, 0x557b5510, 0x0,    0x7},
    {0x1000002c,    0x100000d4, 0x610003b5, 0x0,    0x18},
    {0x10000000,    0x100000d4, 0x9a0b5510, 0x3c000000, 0x0},
    {0x1000002c,    0x100000d4, 0x410003b5, 0xc0000000, 0x0},
    /* MSC0 clock: 50 MHz */
    {0x10000068,    0x10000068, 0x60000005, 0x0,    0x10000000},
    {0xffffffff,    0xffffffff, 0x00000000, 0x0,    0x0},
};

static const cpm_desc_t silicon_msc1_desc[11] = {
    {0x10000010,    0x10000010, 0x06406101, 0x8,    0x0},
    {0x10000014,    0x10000014, 0x06405101, 0x8,    0x0},
    {0x10000000,    0x100000d4, 0x557b5510, 0x0,    0x7},
    {0x1000002c,    0x100000d4, 0x610003b5, 0x0,    0x18},
    {0x10000000,    0x100000d4, 0x9a0b5510, 0x3c000000, 0x0},
    {0x1000002c,    0x100000d4, 0x410003b5, 0xc0000000, 0x0},
    /* MSC1 clock: 50 MHz */
    {0x100000A4,    0x100000A4, 0x60000005, 0x0,    0x10000000},
    {0xffffffff,    0xffffffff, 0x00000000, 0x0,    0x0},
};

static const cpm_desc_t fpga_desc[11] = {
    {0x10011110,    0x00000000, 0x55555555, 0x0,    0x0},
    {0xffffffff,    0xffffffff, 0x00000000, 0x0,    0x0},
};

typedef struct {
    unsigned int pll_freq;
    unsigned int cpccr;
    const cpm_desc_t *desc;
} spl_env_profile_t;

static const unsigned char crc7_syndrome_table[256] = {
    0x00, 0x09, 0x12, 0x1b, 0x24, 0x2d, 0x36, 0x3f,
    0x48, 0x41, 0x5a, 0x53, 0x6c, 0x65, 0x7e, 0x77,
    0x19, 0x10, 0x0b, 0x02, 0x3d, 0x34, 0x2f, 0x26,
    0x51, 0x58, 0x43, 0x4a, 0x75, 0x7c, 0x67, 0x6e,
    0x32, 0x3b, 0x20, 0x29, 0x16, 0x1f, 0x04, 0x0d,
    0x7a, 0x73, 0x68, 0x61, 0x5e, 0x57, 0x4c, 0x45,
    0x2b, 0x22, 0x39, 0x30, 0x0f, 0x06, 0x1d, 0x14,
    0x63, 0x6a, 0x71, 0x78, 0x47, 0x4e, 0x55, 0x5c,
    0x64, 0x6d, 0x76, 0x7f, 0x40, 0x49, 0x52, 0x5b,
    0x2c, 0x25, 0x3e, 0x37, 0x08, 0x01, 0x1a, 0x13,
    0x7d, 0x74, 0x6f, 0x66, 0x59, 0x50, 0x4b, 0x42,
    0x35, 0x3c, 0x27, 0x2e, 0x11, 0x18, 0x03, 0x0a,
    0x56, 0x5f, 0x44, 0x4d, 0x72, 0x7b, 0x60, 0x69,
    0x1e, 0x17, 0x0c, 0x05, 0x3a, 0x33, 0x28, 0x21,
    0x4f, 0x46, 0x5d, 0x54, 0x6b, 0x62, 0x79, 0x70,
    0x07, 0x0e, 0x15, 0x1c, 0x23, 0x2a, 0x31, 0x38,
    0x41, 0x48, 0x53, 0x5a, 0x65, 0x6c, 0x77, 0x7e,
    0x09, 0x00, 0x1b, 0x12, 0x2d, 0x24, 0x3f, 0x36,
    0x58, 0x51, 0x4a, 0x43, 0x7c, 0x75, 0x6e, 0x67,
    0x10, 0x19, 0x02, 0x0b, 0x34, 0x3d, 0x26, 0x2f,
    0x73, 0x7a, 0x61, 0x68, 0x57, 0x5e, 0x45, 0x4c,
    0x3b, 0x32, 0x29, 0x20, 0x1f, 0x16, 0x0d, 0x04,
    0x6a, 0x63, 0x78, 0x71, 0x4e, 0x47, 0x5c, 0x55,
    0x22, 0x2b, 0x30, 0x39, 0x06, 0x0f, 0x14, 0x1d,
    0x25, 0x2c, 0x37, 0x3e, 0x01, 0x08, 0x13, 0x1a,
    0x6d, 0x64, 0x7f, 0x76, 0x49, 0x40, 0x5b, 0x52,
    0x3c, 0x35, 0x2e, 0x27, 0x18, 0x11, 0x0a, 0x03,
    0x74, 0x7d, 0x66, 0x6f, 0x50, 0x59, 0x42, 0x4b,
    0x17, 0x1e, 0x05, 0x0c, 0x33, 0x3a, 0x21, 0x28,
    0x5f, 0x56, 0x4d, 0x44, 0x7b, 0x72, 0x69, 0x60,
    0x0e, 0x07, 0x1c, 0x15, 0x2a, 0x23, 0x38, 0x31,
    0x46, 0x4f, 0x54, 0x5d, 0x62, 0x6b, 0x70, 0x79
};

static inline unsigned char crc7_byte(unsigned char crc, unsigned char data)
{
    return crc7_syndrome_table[(crc << 1) ^ data];
}

static unsigned char crc7(unsigned char crc, const char *buffer, int len)
{
    while (len--)
        crc = crc7_byte(crc, *buffer++);
    return crc;
}

static void spl_env_dump(const spl_env_params_t *p)
{
    int i;

    printf("spl env: id=%c%c%c%c length=%u pll_freq=%u cpccr=0x%08x\n",
           ((const char *)&p->id)[0], ((const char *)&p->id)[1],
           ((const char *)&p->id)[2], ((const char *)&p->id)[3],
           p->length, p->pll_freq, p->cpccr.d32);

    for (i = 0; i < 4; i++)
        printf("  nand_timing[%d] = 0x%08x\n", i, p->nand_timing.nand_timing[i]);

    for (i = 0; i < 11; i++) {
        const cpm_desc_t *desc = &p->cpm_desc[i];

        if (desc->set_addr == 0xffffffff && desc->poll_addr == 0xffffffff)
            break;
        printf("  desc[%d]: saddr=0x%08x paddr=0x%08x value=0x%08x hi=0x%08x lo=0x%08x\n",
               i, desc->set_addr, desc->poll_addr, desc->value,
               desc->poll_h_mask, desc->poll_l_mask);
    }
}

/**
 * Fill the SPL environment block.
 *
 * @param params  Environment block inside the SPL head.
 * @param spl_len Declared SPL length, copied into the block.
 * @param profile Clock parameters selected by --env.
 */
static void spl_env_config(spl_env_params_t *params, unsigned int spl_len,
               const spl_env_profile_t *profile)
{
    const char valid_id[4] = {'I', 'N', 'G', 'E'};
    int i;

    memcpy(&params->id, valid_id, sizeof(valid_id));
    params->length = spl_len;
    params->pll_freq = profile->pll_freq;
    params->cpccr.d32 = profile->cpccr;

    /* NAND timing is not used on this SoC; the BootROM expects zeros. */
    for (i = 0; i < 4; i++)
        params->nand_timing.nand_timing[i] = 0;

    for (i = 0; i < 11; i++)
        memcpy(&params->cpm_desc[i], &profile->desc[i], sizeof(cpm_desc_t));

    spl_env_dump(params);
}

/**
 * Pad the image with zeros up to SPL_ALIGN_SIZE bytes.
 *
 * Padding keeps the encrypted body block aligned for the AES step and the
 * signature slot at a fixed offset.  The declared length is written later by
 * spl_head_write(), so this function only appends bytes.
 *
 * @param file_name Image to pad, modified in place.
 * @return 0 on success, -1 on I/O error.
 */
static int pad_file_to_64(const char *file_name)
{
    char padding[SPL_ALIGN_SIZE] = {0};
    FILE *fp;
    long file_size;
    size_t padding_len;

    fp = fopen(file_name, "rb+");
    if (!fp) {
        fprintf(stderr, "failed to open %s: %s\n", file_name, strerror(errno));
        return -1;
    }

    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    if (file_size < 0 || (size_t)file_size > SPL_MAX_SIZE) {
        fprintf(stderr, "%s: unsupported image size %ld\n", file_name, file_size);
        fclose(fp);
        return -1;
    }

    padding_len = (SPL_ALIGN_SIZE - ((size_t)file_size % SPL_ALIGN_SIZE)) % SPL_ALIGN_SIZE;
    if (padding_len > 0) {
        if (fwrite(padding, 1, padding_len, fp) != padding_len) {
            fprintf(stderr, "%s: failed to pad %zu bytes\n", file_name, padding_len);
            fclose(fp);
            return -1;
        }
        printf("padding %zu bytes 0\n", padding_len);
    }

    fclose(fp);
    return 0;
}

static const spl_env_profile_t *spl_env_select(const spl_head_options_t *opt)
{
    static spl_env_profile_t profile;

    switch (opt->env) {
    case SPL_ENV_NONE:
        return NULL;
    case SPL_ENV_FPGA:
        profile.pll_freq = BOOTROM_PLLFREQ_FPGA;
        profile.cpccr = 0;
        profile.desc = fpga_desc;
        return &profile;
    case SPL_ENV_SILICON:
    default:
        profile.pll_freq = BOOTROM_PLLFREQ_SILICON;
        profile.cpccr = CPCCR_CFG;
        if (opt->boot == SPL_BOOT_MMC)
            profile.desc = opt->msc_index == 1 ? silicon_msc1_desc
                               : silicon_msc0_desc;
        else
            profile.desc = silicon_sfc_desc;
        return &profile;
    }
}

/**
 * Write the BootROM container of an SPL image.
 *
 * Sets the declared length, the burn parameter version, firmware secure boot
 * enable, the AES parameters, the NAND body CRC7 and the optional SPL
 * environment block.  Every other byte of the container is left untouched.
 *
 * @param file_name Image to update, modified in place.
 * @param opt       Field selection, see spl_head_options_t.
 * @return 0 on success, -1 on error.
 */
static int spl_head_write(const char *file_name, const spl_head_options_t *opt)
{
    const spl_env_profile_t *profile = spl_env_select(opt);
    sfc_boot_head_t *sfc_head = NULL;
    msc_boot_head_t *msc_head = NULL;
    unsigned char *buf = NULL;
    unsigned int length;
    FILE *fp = NULL;
    long file_size;
    size_t head_size;
    size_t count;
    int ret = -1;

    buf = calloc(1, SPL_MAX_SIZE);
    if (!buf) {
        fprintf(stderr, "failed to allocate %u bytes: %s\n", SPL_MAX_SIZE, strerror(errno));
        return -1;
    }

    fp = fopen(file_name, "rb+");
    if (!fp) {
        fprintf(stderr, "failed to open %s: %s\n", file_name, strerror(errno));
        free(buf);
        return -1;
    }

    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    rewind(fp);
    if (file_size < SPL_HEAD_SIZE || file_size > SPL_MAX_SIZE) {
        fprintf(stderr, "%s: unsupported image size %ld\n", file_name, file_size);
        goto out_close;
    }

    count = fread(buf, 1, (size_t)file_size, fp);
    if (count != (size_t)file_size) {
        fprintf(stderr, "%s: short read (%zu of %ld)\n", file_name, count, file_size);
        goto out_close;
    }
    rewind(fp);

    /* The declared length is what the BootROM loads and what CRC/signature cover. */
    if (opt->keep_length) {
        length = (unsigned int)buf[0x10] | ((unsigned int)buf[0x11] << 8) |
             ((unsigned int)buf[0x12] << 16) | ((unsigned int)buf[0x13] << 24);
        if (length < SPL_HEAD_SIZE || length > (unsigned int)file_size) {
            fprintf(stderr, "%s: stored length 0x%x is outside [0x%x, 0x%lx]\n",
                file_name, length, SPL_HEAD_SIZE, file_size);
            goto out_close;
        }
    } else {
        length = (unsigned int)file_size;
    }

    if (opt->boot == SPL_BOOT_MMC) {
        msc_head = (msc_boot_head_t *)buf;
        head_size = sizeof(*msc_head);
        msc_head->length = length;
        if (opt->aes_enable) {
            msc_head->aes_mode = (unsigned char)opt->aes_mode;
            msc_head->aes_key_cfg_mode = (unsigned char)opt->aes_key_cfg_mode;
        }
        if (profile)
            spl_env_config(&msc_head->spl_env, length, profile);
    } else {
        sfc_head = (sfc_boot_head_t *)buf;
        head_size = sizeof(*sfc_head);
        sfc_head->length = length;
        /*
         * The burning tool parses the payload from this versioned block.
         * A wrong version breaks its SFC initialisation, so it is fixed to 1.
         */
        sfc_head->burn_params_version = 1;
        sfc_head->firmware_secure_boot_en = opt->secure_boot ? 1 : 0;
        if (opt->aes_enable) {
            sfc_head->aes_mode = (unsigned char)opt->aes_mode;
            sfc_head->aes_key_cfg_mode = (unsigned char)opt->aes_key_cfg_mode;
        }
        if (opt->boot == SPL_BOOT_NAND) {
            sfc_head->flash.nand.crc =
                crc7(0, (const char *)buf + SPL_HEAD_SIZE,
                     (int)length - SPL_HEAD_SIZE);
            printf("length=0x%x nand crc=0x%02x\n", length,
                   sfc_head->flash.nand.crc);
        }
        if (profile)
            spl_env_config(&sfc_head->spl_env, length, profile);
    }

    count = fwrite(buf, 1, head_size, fp);
    if (count != head_size) {
        fprintf(stderr, "%s: short write (%zu of %zu)\n", file_name, count, head_size);
        goto out_close;
    }
    ret = 0;

out_close:
    fclose(fp);
    free(buf);
    return ret;
}

static void usage(const char *prog)
{
    printf("Usage: %s <spl.bin> [options]\n"
           "\n"
           "Options:\n"
           "  --boot nand|nor|mmc        Boot container layout (default nand)\n"
           "                             nand: SFC head with NAND CRC7\n"
           "                             nor : SFC head without CRC7\n"
           "                             mmc : MSC head\n"
           "  --msc-index 0|1            MSC controller for --boot mmc (default 0)\n"
           "  --secure-boot 0|1          firmware_secure_boot_en (default 0)\n"
           "  --aes 0|1                  write the AES parameter fields (default 0)\n"
           "  --aes-mode 0|1|2|3         AES mode byte, requires --aes 1\n"
           "  --aes-key-cfg-mode 0..7    key storage mode, requires --aes 1\n"
           "  --length file|keep         declared length: whole file (default) or\n"
           "                             the value already stored in the head\n"
           "  --env none|silicon|fpga    fill the SPL environment block (default none)\n"
           "  --pad 0|1                  pad the file to 64 bytes (default 1)\n"
           "  -h, --help                 show this message\n",
           prog);
}

static int parse_int_arg(const char *name, const char *value, int min, int max)
{
    char *end = NULL;
    long parsed;

    errno = 0;
    parsed = strtol(value, &end, 0);
    if (errno || !end || *end != '\0' || parsed < min || parsed > max) {
        fprintf(stderr, "%s: invalid value '%s', expected %d..%d\n",
            name, value, min, max);
        exit(2);
    }
    return (int)parsed;
}

int main(int argc, char *argv[])
{
    spl_head_options_t opt = {
        .boot = SPL_BOOT_NAND,
        .env = SPL_ENV_NONE,
        .secure_boot = 0,
        .aes_enable = 0,
        .aes_mode = 0,
        .aes_key_cfg_mode = 0,
        .msc_index = 0,
        .keep_length = 0,
        .pad_to_align = 1,
    };
    static const struct option long_opts[] = {
        {"boot",        required_argument,  NULL, 'b'},
        {"msc-index",       required_argument,  NULL, 'm'},
        {"secure-boot",     required_argument,  NULL, 's'},
        {"aes",         required_argument,  NULL, 'a'},
        {"aes-mode",        required_argument,  NULL, 'A'},
        {"aes-key-cfg-mode",    required_argument,  NULL, 'C'},
        {"length",      required_argument,  NULL, 'l'},
        {"env",         required_argument,  NULL, 'e'},
        {"pad",         required_argument,  NULL, 'p'},
        {"help",        no_argument,        NULL, 'h'},
        {NULL,          0,          NULL, 0},
    };
    const char *file_name;
    int ch;

    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }

    while ((ch = getopt_long(argc, argv, "h", long_opts, NULL)) != -1) {
        switch (ch) {
        case 'b':
            if (!strcmp(optarg, "nand"))
                opt.boot = SPL_BOOT_NAND;
            else if (!strcmp(optarg, "nor"))
                opt.boot = SPL_BOOT_NOR;
            else if (!strcmp(optarg, "mmc"))
                opt.boot = SPL_BOOT_MMC;
            else {
                fprintf(stderr, "--boot: expected nand, nor or mmc\n");
                return 2;
            }
            break;
        case 'm':
            opt.msc_index = parse_int_arg("--msc-index", optarg, 0, 1);
            break;
        case 's':
            opt.secure_boot = parse_int_arg("--secure-boot", optarg, 0, 1);
            break;
        case 'a':
            opt.aes_enable = parse_int_arg("--aes", optarg, 0, 1);
            break;
        case 'A':
            opt.aes_mode = parse_int_arg("--aes-mode", optarg, 0, 3);
            break;
        case 'C':
            /* 0..7 is the key storage mode range the BootROM decodes
             * (fpga_bootrom include/aes.h); the head only carries the
             * number. */
            opt.aes_key_cfg_mode = parse_int_arg("--aes-key-cfg-mode", optarg, 0, 7);
            break;
        case 'l':
            if (!strcmp(optarg, "keep"))
                opt.keep_length = 1;
            else if (!strcmp(optarg, "file"))
                opt.keep_length = 0;
            else {
                fprintf(stderr, "--length: expected file or keep\n");
                return 2;
            }
            break;
        case 'e':
            if (!strcmp(optarg, "none"))
                opt.env = SPL_ENV_NONE;
            else if (!strcmp(optarg, "silicon"))
                opt.env = SPL_ENV_SILICON;
            else if (!strcmp(optarg, "fpga"))
                opt.env = SPL_ENV_FPGA;
            else {
                fprintf(stderr, "--env: expected none, silicon or fpga\n");
                return 2;
            }
            break;
        case 'p':
            opt.pad_to_align = parse_int_arg("--pad", optarg, 0, 1);
            break;
        case 'h':
            usage(argv[0]);
            return 0;
        default:
            usage(argv[0]);
            return 2;
        }
    }
    if (optind != argc - 1) {
        fprintf(stderr, "expected exactly one image path\n");
        usage(argv[0]);
        return 2;
    }
    file_name = argv[optind];

    if (opt.pad_to_align && pad_file_to_64(file_name))
        return 1;

    if (spl_head_write(file_name, &opt)) {
        fprintf(stderr, "config spl head failed\n");
        return 1;
    }

    printf("configured %s: boot=%s length=%s secure_boot=%d aes=%d env=%s\n",
           file_name,
           opt.boot == SPL_BOOT_NAND ? "nand" :
           opt.boot == SPL_BOOT_NOR ? "nor" : "mmc",
           opt.keep_length ? "keep" : "file",
           opt.secure_boot, opt.aes_enable,
           opt.env == SPL_ENV_NONE ? "none" :
           opt.env == SPL_ENV_SILICON ? "silicon" : "fpga");
    return 0;
}
