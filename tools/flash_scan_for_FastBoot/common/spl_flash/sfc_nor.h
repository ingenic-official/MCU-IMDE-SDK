/*
 * Copyright (C) 2024, Ingenic Semiconductor Co.,Ltd.
 * Author: Keven <keven.ywhan@ingenic.com>
 */

#ifndef __SFC_NOR_H__
#define __SFC_NOR_H__

#include "sfc_flash.h"

static struct jz_spi_support jz_spi_support_table[] = {
	{
		.name           = "BL25Q128G",
		.id_manufactory = 0xa14218,
		.page_size      = 256,
		.sector_size    = 32 * 1024,
		.addr_len       = 3,
		.size           = 16 * 1024 * 1024,
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
			.otp_ops_mode = 0,
		},
	},

	{
		.name           = "W25Q128",
		.id_manufactory = 0xef4018,
		.page_size      = 256,
		.sector_size    = (64 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,//the data is write the spi status register for QE bit
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,//his bit should be the flash QUAD mode enable
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name            = "GD25Q128C",
		.id_manufactory  = 0xc84018,
		.page_size       = 256,
		.sector_size     = (64 * 1024),
		.addr_len        = 3,
		.size            = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x2,	// the data is write the spi status register for QE bit
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x2,	// this bit should be the flash QUAD mode enable
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name            = "GD25Q256EYIG",
		.id_manufactory  = 0xc84019,
		.page_size       = 256,
		.sector_size     = (32 * 1024),
		.addr_len        = 4,
		.size            = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,	// the data is write the spi status register for QE bit
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,	// this bit should be the flash QUAD mode enable
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "MX25L128**E",
		.id_manufactory = 0xc22018,
		.page_size      = 256,
		.sector_size    = (64 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,//the data is write the spi status register for QE bit
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,//this bit should be the flash QUAD mode enable
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "ZB25VQ128",
		.id_manufactory = 0x5e4018,
		.page_size      = 256,
		.sector_size    = (64 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x2,//the data is write the spi status register for QE bit
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x2,//this bit should be the flash QUAD mode enable
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "GD25LQ128C",
		.id_manufactory = 0xc86018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "EN25QH64A",
		.id_manufactory = 0x1c7017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
			.otp_ops_mode = 1,
		},
	},

	{
		.name           = "EN25QH128A", /* Quad-mode parameters differ from the programming tool. */
		.id_manufactory = 0x1c7018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
			.otp_ops_mode = 1,
		},
	},

	{
		.name           = "EN25QH256A",
		.id_manufactory = 0x1c7019,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
			.otp_ops_mode = 1,
		},
	},

	{
		.name           = "EN25QX128A",
		.id_manufactory = 0x1c7118,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "GD25Q64C",
		.id_manufactory = 0xc84017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "IS25LP064D",
		.id_manufactory = 0x9d6017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "IS25LP128F",
		.id_manufactory = 0x9d6018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "MX25L6406F",
		.id_manufactory = 0xc22017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "WIN25Q64",
		.id_manufactory = 0xef4017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QH64A",
		.id_manufactory = 0x207017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QH128A",
		.id_manufactory = 0x207018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
			.otp_ops_mode = 1,
		},
	},

	{
		.name           = "XM25QH64B",
		.id_manufactory = 0x206017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QH128B",
		.id_manufactory = 0x206018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QH64C",
		.id_manufactory = 0x204017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QH128C", /* Quad-mode parameters differ from the programming tool. */
		.id_manufactory = 0x204018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QH256C",
		.id_manufactory = 0x204019,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QU128C",
		.id_manufactory = 0x204118,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XM25QU256C",
		.id_manufactory = 0x204119,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "FM25Q64A",
		.id_manufactory = 0xF83217,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "MX25L25645G/35F",
		.id_manufactory = 0xc22019,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "MX25L51245G",
		.id_manufactory = 0xc2201A,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (64 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "W25Q256JV",
		.id_manufactory = 0xef4019,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "W25Q512JV",
		.id_manufactory = 0xef4020,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (64 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "BY25Q64AS",
		.id_manufactory = 0x684017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "BY25Q128AS",
		.id_manufactory = 0x684018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "ZB25VQ64",
		.id_manufactory = 0x5e4017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XT25F64B",
		.id_manufactory = 0x0b4017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XT25F128B",
		.id_manufactory = 0x0b4018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x0200,
			.WD_DATA_SIZE = 2,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "XT25Q128D",
		.id_manufactory = 0x0b6018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "FM25Q128A",
		.id_manufactory = 0xa14018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "FM25W128",
		.id_manufactory = 0xa12818,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "P25Q64H",
		.id_manufactory = 0x856017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "P25Q128H",
		.id_manufactory = 0x856018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "GM25Q64A",
		.id_manufactory = 0x1c4017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "GM25Q128A",
		.id_manufactory = 0x1c4018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "NM25Q64EVB",
		.id_manufactory = 0x522217,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x04,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x04,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "NM25Q128EVB",
		.id_manufactory = 0x522118,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x04,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x04,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "ZD25Q64B",
		.id_manufactory = 0xba3217,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "SK25P128",
		.id_manufactory = 0x256018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR,
			.WRSR_CMD = CMD_WRSR,
			.RDSR_DATA = 0x40,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x40,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "PY25Q64HA",
		.id_manufactory = 0x852017,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (8 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "PY25Q128HA",
		.id_manufactory = 0x852018,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 3,
		.size           = (16 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},

	{
		.name           = "PY25Q256HB",
		.id_manufactory = 0x852019,
		.page_size      = 256,
		.sector_size    = (32 * 1024),
		.addr_len       = 4,
		.size           = (32 * 1024 * 1024),
		.quad_mode = {
			.dummy_byte = 8,
			.RDSR_CMD = CMD_RDSR_1,
			.WRSR_CMD = CMD_WRSR_1,
			.RDSR_DATA = 0x02,
			.RD_DATA_SIZE = 1,
			.WRSR_DATA = 0x02,
			.WD_DATA_SIZE = 1,
			.cmd_read = CMD_QUAD_READ,
#ifdef CONFIG_SFC_QUAD
			.sfc_mode = TRAN_CONF1_SPI_QUAD,
#endif
		},
	},
};



#endif /* __SFC_NOR_H__ */

