/**************************************************************************************************************
 * altobeam RTOS
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/

 
#include "atbm_hal.h"  

extern int atbm_direct_read_reg_32(struct atbmwifi_common *hw_priv, atbm_uint32 addr, atbm_uint32 *val);

/**************************************************************************************************************
 * 函数名: atbm_release_firmware
 *
 * 功能描述:
 *   释放固件资源。在驱动卸载时调用，释放固件占用的内存。
 *
 * 使用场景:
 *   - 由 atbm_usb_module_exit() 调用
 *   - 在驱动卸载时执行
 *
 **************************************************************************************************************/
atbm_void atbm_release_firmware(atbm_void)    
{
	wifi_printk(WIFI_ALWAYS,"atbm_release_firmware\n");
}

/**************************************************************************************************************
 * 函数名: atbm_init_firmware
 *
 * 功能描述:
 *   初始化固件数据。在驱动加载时调用，将固件数据加载到内存。
 *
 * 使用场景:
 *   - 由 atbm_usb_module_init() 调用
 *   - 在驱动加载时执行
 *
 * 返回值:
 *   0: 成功
 *
 **************************************************************************************************************/
int atbm_init_firmware(atbm_void)   
{
	wifi_printk(WIFI_ALWAYS,"atbm_init_firmware\n");
	//atbm_memset(&fw_altobeam,0,sizeof(struct firmware_altobeam));
	return 0; 
}


/**************************************************************************************************************
 * 函数名: atbm_load_firmware_generic
 *
 * 功能描述:
 *   通用固件下载函数。将固件数据分块写入 WiFi 芯片的指定地址。
 *   支持 ICCM、DCCM 和 SRAM 的下载。
 *
 * 使用场景:
 *   - 由 atbm_start_load_firmware() 调用
 *   - 用于下载 ICCM（指令缓存）、DCCM（数据缓存）和 SRAM（BLE 固件）
 *
 * 参数说明:
 *   @priv: WiFi 硬件私有数据结构指针
 *   @data: 固件数据指针
 *   @size: 固件数据大小（字节）
 *   @addr: 下载目标地址（DOWNLOAD_ITCM_ADDR 或 DOWNLOAD_DTCM_ADDR）
 *
 * 返回值:
 *   0:  成功
 *   <0: 失败
 *
 * 实现机制:
 *   1. 分配下载缓冲区
 *   2. 分块下载固件（每块大小为 download_bs）
 *   3. 调用 atbm_fw_write() 写入每个数据块
 *
 * 注意事项:
 *   - 块大小由 chip_priv->download_bs 决定
 *   - 下载地址需要加上 mem_access_bit
 *
 **************************************************************************************************************/
static int atbm_load_firmware_generic(struct atbmwifi_common *priv, const atbm_uint8 *data,atbm_uint32 size,atbm_uint32 addr)
{
	int ret=0;
	atbm_uint32 put = 0;
	atbm_uint8 *buf = ATBM_NULL;

	/* 步骤 1: 分配下载缓冲区 */
	buf = atbm_kmalloc(priv->chip_priv->download_bs*2,ATBM_GFP_KERNEL);
	if (!buf) {
		wifi_printk(WIFI_DBG_ERROR,
			"%s: can't allocate bootloader buffer.\n", __FUNCTION__);
		ret = -ATBM_ENOMEM;
		goto error;
	}

	//if(priv->sbus_ops->bootloader_debug_config)
	//	priv->sbus_ops->bootloader_debug_config(priv->sbus_priv,0);

	/* 步骤 2: 分块下载固件 */
	/*  downloading loop */
	wifi_printk(WIFI_ALWAYS,"%s: addr %x: len %x\n",__FUNCTION__,addr,size);
	for (put = 0; put < size ;put += priv->chip_priv->download_bs) {
		atbm_uint32 tx_size;

		/* 计算当前块大小 */
		/* calculate the block size */
		tx_size  = atbm_min((size - put),(atbm_uint32)priv->chip_priv->download_bs);

		/* 复制数据到下载缓冲区 */
		atbm_memcpy(buf, &data[put], tx_size);

		/* 步骤 3: 写入固件数据块 */
		/* send the block to sram */
		ret = atbm_fw_write(priv,put+addr,buf, tx_size);
		if (ret < 0) {
			wifi_printk(WIFI_DBG_ERROR,
				"%s: can't write block at line %d.\n",
				__FUNCTION__, __LINE__);
			goto error;
		}
	} /* End of bootloader download loop */
error:
	atbm_kfree(buf);
	return ret;
}

#if USE_COMPRESSED_FIRMWARE
static int decopress_callback(CBP *cbp, atbm_uint8 *addr, int offset, int size){
	return atbm_load_firmware_generic(cbp->priv,addr,size,cbp->addr+offset);
}

static int atbm_start_load_firmware(struct atbmwifi_common *priv)
{
	CBP cbp;

	cbp.addr = DOWNLOAD_ITCM_ADDR;
	cbp.priv = priv;
	cbp.cb = decopress_callback;

	fcs_decompress(&fw_code, &cbp);

	cbp.addr = DOWNLOAD_DTCM_ADDR;
	fcs_decompress(&fw_data, &cbp);
}

#else
/**************************************************************************************************************
 * 函数名: atbm_start_load_firmware
 *
 * 功能描述:
 *   开始下载固件。依次下载 ICCM（指令缓存）、DCCM（数据缓存）和 SRAM（BLE 固件）。
 *
 * 使用场景:
 *   - 由 atbm_load_firmware() 调用
 *   - 在 atbm_before_load_firmware() 之后执行
 *
 * 参数说明:
 *   @priv: WiFi 硬件私有数据结构指针
 *
 * 返回值:
 *   0:  成功
 *   <0: 失败
 *
 * 实现机制:
 *   1. 下载 ICCM 到 DOWNLOAD_ITCM_ADDR (0x00000000)
 *   2. 下载 DCCM 到 DOWNLOAD_DTCM_ADDR (0x00800000)
 *   3. 如果有 SRAM 数据（BLE 固件），下载到 hdr->sram_addr
 *
 * 固件结构:
 *   - ICCM: 指令缓存，存放固件代码
 *   - DCCM: 数据缓存，存放固件数据
 *   - SRAM: 可选，存放 BLE 固件
 *
 **************************************************************************************************************/
static int atbm_start_load_firmware(struct atbmwifi_common *priv)
{
	int ret;
	struct firmware_altobeam *fw_altobeam = &priv->chip_priv->fw_altobeam;
	struct firmware_headr* hdr = fw_altobeam->hdr;

	/* 步骤 1: 下载 ICCM（指令缓存） */
	wifi_printk(WIFI_DBG_ERROR,"%s: START DOWNLOAD ICCM=========\n", __FUNCTION__);
	ret = atbm_load_firmware_generic(priv,fw_altobeam->fw_iccm,hdr->iccm_len,DOWNLOAD_ITCM_ADDR|priv->chip_priv->mem_access_bit);
	if(ret<0)
		goto error;

	/* 步骤 2: 下载 DCCM（数据缓存） */
	wifi_printk(WIFI_DBG_ERROR,"%s: START DOWNLOAD DCCM=========\n", __FUNCTION__);
	ret = atbm_load_firmware_generic(priv,fw_altobeam->fw_dccm,hdr->dccm_len,DOWNLOAD_DTCM_ADDR|priv->chip_priv->mem_access_bit);
	if(ret<0)
		goto error;

	/* 步骤 3: 下载 SRAM（BLE 固件，可选） */
	if(hdr->sram_len){
		wifi_printk(WIFI_DBG_ERROR,"START DOWNLOAD BLE SRAM=========\n");
		ret = atbm_load_firmware_generic(priv, fw_altobeam->fw_sram, hdr->sram_len, hdr->sram_addr);
		if(ret<0)
			goto error;
	}
	wifi_printk(WIFI_DBG_ERROR, "%s: FIRMWARE DOWNLOAD SUCCESS\n",__FUNCTION__);
error:
	return ret;
}
#endif

/**************************************************************************************************************
 * 函数名: atbm_load_firmware
 *
 * 功能描述:
 *   固件下载主函数。完成固件下载的完整流程，包括下载前准备、固件下载和下载后处理。
 *
 * 使用场景:
 *   - 由 Atbmwifi_halEntry() 调用
 *   - 在 HAL 层初始化时执行
 *
 * 参数说明:
 *   @hw_priv: WiFi 硬件私有数据结构指针
 *
 * 返回值:
 *   0:  成功
 *   <0: 失败
 *
 * 实现机制:
 *   1. atbm_before_load_firmware(): 下载前准备（配置寄存器、复位 CPU）
 *   2. atbm_start_load_firmware(): 开始下载固件（ICCM、DCCM、SRAM）
 *   3. atbm_after_load_firmware(): 下载后处理（释放 CPU 复位、启动 LMAC）
 *
 * 调用流程:
 *   atbm_load_firmware()
 *       ├── atbm_before_load_firmware()  // 配置寄存器、复位 CPU
 *       ├── atbm_start_load_firmware()   // 下载 ICCM/DCCM/SRAM
 *       └── atbm_after_load_firmware()   // 释放复位、启动 LMAC
 *
 **************************************************************************************************************/
int atbm_load_firmware(struct atbmwifi_common *hw_priv)
{
	int ret;

	/* 步骤 1: 下载前准备 */
	wifi_printk(WIFI_ALWAYS,"atbm_before_load_firmware++\n");
	ret = atbm_before_load_firmware(hw_priv);
	if(ret <0)
		goto out;
	
	/* 步骤 2: 开始下载固件 */
	wifi_printk(WIFI_ALWAYS,"atbm_start_load_firmware++\n");
	ret = atbm_start_load_firmware(hw_priv);
	if(ret <0)
		goto out;
	
	/* 步骤 3: 下载后处理 */
	wifi_printk(WIFI_ALWAYS,"atbm_after_load_firmware++\n");
	ret = atbm_after_load_firmware(hw_priv);
	if(ret <0){
		goto out;
	}
	ret =0;
out:
	return ret;
}
