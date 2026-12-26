/*
 * Copyright (C) 2024, Ingenic Semiconductor Co.,Ltd.
 * Author: Keven <keven.ywhan@ingenic.com>
 */

#ifndef __SFC_FLASH_H__
#define __SFC_FLASH_H__

#define CONFIG_SFC_MIN_ALIGN	(0x1000)

/* flash cmd list */
#define CMD_WREN     		0x06    /* Write Enable */
#define CMD_WRDI                0x04    /* Write Disable */
#define CMD_RDSR                0x05    /* Read Status Register */
#define CMD_RDSR_1              0x35    /* Read Status1 Register */
#define CMD_RDSR_2              0x15    /* Read Status2 Register */
#define CMD_WRSR                0x01    /* Write Status Register */
#define CMD_WRSR_1              0x31    /* Write Status1 Register */
#define CMD_WRSR_2              0x11    /* Write Status2 Register */
#define CMD_READ                0x03    /* Read Data */
#define CMD_FAST_READ           0x0B    /* Read Data at high speed */
#define CMD_DUAL_READ           0x3b    /* Read Data at QUAD fast speed*/
#define CMD_QUAD_READ           0x6b    /* Read Data at QUAD fast speed*/
#define CMD_QUAD_IO_FAST_READ   0xeb    /* Read Data at QUAD IO fast speed*/
#define CMD_PP                  0x02    /* Page Program(write data) */
#define CMD_QPP                 0x32    /* QUAD Page Program(write data) */
#define CMD_SE                  0xD8    /* Sector Erase */
#define CMD_BE                  0xC7    /* Bulk or Chip Erase */
#define CMD_DP                  0xB9    /* Deep Power-Down */
#define CMD_RES                 0xAB    /* Release from Power-Down and Read Electronic Signature */
#define CMD_RDID                0x9F    /* Read Identification */
#define CMD_SR_WIP              (1 << 0)
#define CMD_SR_QEP              (1 << 1)
#define CMD_ERASE_4K            0x20
#define CMD_ERASE_32K           0x52
#define CMD_ERASE_64K           0xd8
#define CMD_ERASE_CE            0x60
#define CMD_EN4B                0xB7
#define CMD_EX4B                0xE9
#define CMD_READ4               0x13    /* Read Data */
#define CMD_FAST_READ4          0x0C    /* Read Data at high speed */
#define CMD_PP_4B               0x12    /* Page Program(write data) */
#define CMD_ERASE_4K_4B         0x21
#define CMD_ERASE_32K_4B        0x5C
#define CMD_ERASE_64K_4B        0xDC
#define CMD_ENOTP               0x3A
#define CMD_EXOTP               0x04
#define CMD_DREAD               0x3b
#define CMD_2READ               0xbb
#define CMD_QREAD               0x6b

#define CMD_PARD                0x13    /* page read */
#define CMD_PE                  0x10    /* program execute*/
#define CMD_PRO_LOAD            0x02    /* program load */
#define CMD_PRO_RDM             0x84    /* program random */
#define CMD_ERASE_128K          0xd8
#define CMD_R_CACHE             0x03    /* read from cache */
#define CMD_FR_CACHE            0x0b    /* fast read from cache */
#define CMD_FR_CACHE_QUAD       0x6b
#define CMD_GET_FEATURE         0x0f
#define CMD_SET_FEATURE         0x1f

#define FEATURE_REG_PROTECT     0xa0
#define FEATURE_REG_FEATURE1    0xb0
#define FEATURE_REG_STATUS1     0xc0
#define FEATURE_REG_FEATURE2    0xd0
#define FEATURE_REG_STATUS2     0xf0

#define BITS_ECC_EN             (1 << 4)
#define BITS_BUF_EN             (1 << 3)  /*notice: only use by winbond*/
#define BITS_QUAD_EN            (1 << 0)

struct spi_quad_mode {
	unsigned char dummy_byte;
	unsigned char RDSR_CMD;
	unsigned char WRSR_CMD;
	unsigned int RDSR_DATA;		//the data is write the spi status register for QE bit
	unsigned int RD_DATA_SIZE;	//the data is write the spi status register for QE bit
	unsigned int WRSR_DATA;		//this bit should be the flash QUAD mode enable
	unsigned int WD_DATA_SIZE;	//the data is write the spi status register for QE bit
	unsigned char cmd_read;
	unsigned char sfc_mode;
	unsigned char otp_ops_mode;
};

struct jz_spi_support {
	unsigned char name[32];
	unsigned int id_manufactory;
	unsigned int id_device;

	unsigned int size;
	unsigned int page_size;
	unsigned int oobsize;
	unsigned int sector_size;
	unsigned int block_size;
	unsigned int addr_len;
	unsigned int page_num;

	unsigned int *page_list;
	unsigned short column_cmdaddr_bits;	/* read from cache ,the bits of cmd + addr */
	struct spi_quad_mode quad_mode;
};

struct spi_flash {
	unsigned int size;             /* Total flash size */
	unsigned int page_size;	       /* Write (page) size */
	unsigned int sector_size;      /* Erase (sector) size */
	unsigned int addr_len;        /* flash address size (byte) */
};


#endif /* __SFC_FLASH_H__ */

