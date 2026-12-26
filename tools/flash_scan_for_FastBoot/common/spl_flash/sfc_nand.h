/*
 * Copyright (C) 2024, Ingenic Semiconductor Co.,Ltd.
 * Author: Keven <keven.ywhan@ingenic.com>
 */

#ifndef __SFC_NAND_H__
#define __SFC_NAND_H__

#include "sfc_flash.h"

/* some manufacture with unusual method */
#define MANUFACTURE_PID1_IGNORE 0x00

#define WINBOND_VID             0xef
#define WINBOND_PID0            0xaa
#define WINBOND_PID1            0x21

#define GIGADEVICE_VID          0xc8

#define GD5F1GQ4UC_PID          0xb1
#define GD5F2GQ4UC_PID          0xb2
#define GD5F1GQ4RC_PID          0xa1
#define GD5F2GQ4RC_PID          0xa2
//#define GD5FxGQ4xC_PID1         0x48


/* Buswidth is 16 bit */
#define NAND_BUSWIDTH_16        0x00000002
#define NAND_BUSWIDTH_8         0x00000001

#define DEF_TIM_VAL             (0x00000027)

typedef union sfc_tranconf_r {
	/** raw register data */
	unsigned int d32;
	/** register bits */
	struct {
		unsigned cmd:16;
		unsigned data_en:1;
		unsigned dmy_bits:6;
		unsigned phase_format:1;
		unsigned cmd_en:1;
		unsigned poll_en:1;
		unsigned addr_width:3;
		unsigned tran_mode:3;
	} reg;
} sfc_tranconf_r;

struct jz_sfc {
	sfc_tranconf_r tranconf;
	unsigned int  addr;
	unsigned int  len;
	unsigned int  addr_plus;
};

#define  SFC_SEND_COMMAND(sfc, a, b, c, d, e, f, g)   do{       \
	((struct jz_sfc *)sfc)->tranconf.d32 = 0;		\
	((struct jz_sfc *)sfc)->tranconf.reg.cmd_en = 1;	\
	((struct jz_sfc *)sfc)->tranconf.reg.cmd = a;	        \
	((struct jz_sfc *)sfc)->len = b;                        \
	((struct jz_sfc *)sfc)->addr = c;                       \
	((struct jz_sfc *)sfc)->tranconf.reg.addr_width = d;    \
	((struct jz_sfc *)sfc)->addr_plus = 0;                  \
	((struct jz_sfc *)sfc)->tranconf.reg.dmy_bits = e;      \
	((struct jz_sfc *)sfc)->tranconf.reg.data_en = f;       \
	((struct jz_sfc *)sfc)->tranconf.reg.tran_mode = 0;     \
	if(a == CMD_FR_CACHE_QUAD) {                            \
		sfc_tranconf1_init(TRAN_CONF1_SPI_QUAD);        \
	} else {                                                \
		sfc_tranconf1_init(TRAN_CONF1_SPI_STANDARD);    \
	}                                                       \
	sfc_send_cmd(sfc, g);                                   \
} while(0)


struct jz_spi_nand_support {
	unsigned char name[32];
	unsigned int id_manufactory;
	unsigned int device_id;
	unsigned int page_size;

	unsigned char addr_len;
	unsigned char ecc_bit;
	unsigned char bit_counts;

	unsigned char eccstat_count;
	unsigned char eccerrstatus[2];
} __attribute__((aligned(4)));


static struct jz_spi_nand_support nand_support_table[] = {
	{
		.name           = "GD5F1GM7UE",
		.id_manufactory = 0xc8,
		.device_id      = 0x91,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2},
	},
	{
		.name           = "GD5F2GM7UE",
		.id_manufactory = 0xc8,
		.device_id      = 0x92,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2},
	},
	{
		.name           = "XCSP1AAPK-IT",
		.id_manufactory = 0x8c,
		.device_id      = 0x01,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2},
	},
	{
		.name           = "XCSP2AAPK-IT",
		.id_manufactory = 0x8c,
		.device_id      = 0xa1,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2},
	},
	{
		.name           = "GD5F1GM7UE",
		.id_manufactory = 0xc8,
		.device_id      = 0x91,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2},
	},
	{
		.name           = "GD5F2GM7UE",
		.id_manufactory = 0xc8,
		.device_id      = 0x92,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2},
	},
	{
		.name           = "GD5F1GQ",
		.id_manufactory = 0xc8,
		.device_id      = 0x51,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 3,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2}
	},

	{
		.name           = "GD5F1GQ5RE",
		.id_manufactory = 0xc8,
		.device_id      = 0x51,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 4,
		.bit_counts     = 3,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2}
	},

	{
		.name           = "FS35SQA001G",
		.id_manufactory = 0xcd,
		.device_id      = 0x71,
		.page_size      = 2048,
		.addr_len       = 2,
		.ecc_bit        = 3,
		.bit_counts     = 2,
		.eccstat_count  = 1,
		.eccerrstatus   = {0x2}
	},

};

#endif /* __SFC_NAND_H__ */

