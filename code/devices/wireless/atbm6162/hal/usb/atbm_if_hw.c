/**************************************************************************************************************
 * altobeam RTOS wifi hmac source code 
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/
/**************************************************************************************************************
 * 函数名: atbm_build_wsm_header_v0
 *
 * 功能描述:
 *   USB 平台 v0 HIF 的最终硬件头补齐函数。软件 WSM 头已由 atbmwifi_tx_build_wsm_v0()
 *   构建完成，本函数补齐 USB 传输长度、USB header flag、usb_id 和 WSM TX 序列号。
 *
 * 在 TX 流程中的位置:
 *   atbm_hmac_xmit_data() -> atbm_dev_build_hw_hdr() -> 本函数 -> USB 聚合/URB 提交
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，提供 wsm_tx_seq
 *   @encap:   本包封装上下文，data 指向 struct wsm_hdr_tx_v0
 *
 * 处理流程:
 *   1. 将 encap->tx_len 写入 enc_hdr.total_len 和 common.total_len
 *   2. 将 common.flag 同步到 enc_hdr.flag
 *   3. 生成 USB 传输长度，v0 USB 最小传输长度补到 1538 字节
 *   4. 写入 USB 固定 mark、bit6 标志和低 5 位序列号
 *   5. 保存原始 WSM id 到 usb_id
 *   6. 清除旧 WSM seq，并写入当前 hw_priv->wsm_tx_seq
 *
 * 注意事项:
 *   - USB v0 与 SDIO v0 的差异主要在 usb_len 最小长度、usb_hdr.flag 和 usb_id
 *   - encap->tx_len 会被更新为实际 USB 传输长度
 **************************************************************************************************************/
static void atbm_build_wsm_header_v0(struct atbmwifi_common *hw_priv, struct tx_encap *encap){
	struct wsm_hdr_tx_v0 *wsm_tx = (struct wsm_hdr_tx_v0 *)encap->data;

	wsm_tx->enc_hdr.total_len = wsm_tx->u.common.total_len = atbm_cpu_to_le16(encap->tx_len);
	wsm_tx->enc_hdr.flag = wsm_tx->u.common.flag;
	wsm_tx->u.usb_hdr.usb_len = atbm_cpu_to_le16(wsm_tx->u.common.total_len);
	if (wsm_tx->u.usb_hdr.usb_len <1538)
		wsm_tx->u.usb_hdr.usb_len =atbm_cpu_to_le16(1538);
	encap->tx_len = atbm_le16_to_cpu(wsm_tx->u.usb_hdr.usb_len);
	wsm_tx->u.usb_hdr.flag = atbm_cpu_to_le16(0xe569)<<16;
	wsm_tx->u.usb_hdr.flag |= atbm_cpu_to_le16(ATBM_BIT(6));
	wsm_tx->u.usb_hdr.flag |= atbm_cpu_to_le16((hw_priv->wsm_tx_seq & 0x1f));
	wsm_tx->u.usb_hdr.usb_id = wsm_tx->id;
	/* 步骤 6.4: 设置 WSM 序列号 */
	/* 清除旧的序列号 */
	wsm_tx->id &= atbm_cpu_to_le32(~WSM_TX_SEQ(WSM_TX_SEQ_MAX));
	/* 设置新的序列号 */
	wsm_tx->id |= atbm_cpu_to_le32(WSM_TX_SEQ(hw_priv->wsm_tx_seq));
}

/**************************************************************************************************************
 * 函数名: atbm_build_wsm_header_v1
 *
 * 功能描述:
 *   USB 平台 v1 HIF 的最终硬件头补齐函数。v1 仍复用 WSM v0 软件头，但 USB 传输头
 *   使用 fixed mark、total_len、4 字节对齐长度和 EncFlags 高 8 位 checksum。
 *
 * 在 TX 流程中的位置:
 *   atbm_hmac_xmit_data() -> atbm_dev_build_hw_hdr() -> 本函数 -> USB URB 提交
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，提供 wsm_tx_seq
 *   @encap:   本包封装上下文，data 指向 struct wsm_hdr_tx_v0
 *
 * 处理流程:
 *   1. 写入 common.mark 0xe569 和 common.total_len
 *   2. 将 encap->tx_len 按 4 字节对齐，满足 USB 聚合传输要求
 *   3. 计算前 19 字节 checksum，写入 EncFlags[31:24]
 *   4. 清除旧 WSM seq，并写入当前 hw_priv->wsm_tx_seq
 *
 * 注意事项:
 *   - 与 SDIO v1 相比，USB v1 会显式写 common.total_len
 *   - ATBM_QUEUE_8023_FRAMES 打开时需先清除旧 checksum，避免快速路径复用旧值
 **************************************************************************************************************/
static void atbm_build_wsm_header_v1(struct atbmwifi_common *hw_priv, struct tx_encap *encap){
	struct wsm_hdr_tx_v0 *wsm_tx = (struct wsm_hdr_tx_v0 *)encap->data;

	wsm_tx->u.common.mark = atbm_cpu_to_le16(0xe569);
	wsm_tx->u.common.total_len = atbm_cpu_to_le16(encap->tx_len);
	encap->tx_len = ATBM_ALIGN(encap->tx_len, 4);
#if ATBM_QUEUE_8023_FRAMES
	wsm_tx->enc_hdr.EncFlags &= ~atbm_cpu_to_le32(0xff << 24);	
#endif
	wsm_tx->enc_hdr.EncFlags |= atbm_cpu_to_le32(atbm_checksum_u8((atbm_uint8*)wsm_tx, 19) << 24);	
	/* 步骤 6.4: 设置 WSM 序列号 */
	/* 清除旧的序列号 */
	wsm_tx->id &= atbm_cpu_to_le32(~WSM_TX_SEQ(WSM_TX_SEQ_MAX));
	/* 设置新的序列号 */
	wsm_tx->id |= atbm_cpu_to_le32(WSM_TX_SEQ(hw_priv->wsm_tx_seq));
}

/**************************************************************************************************************
 * 函数名: atbm_build_wsm_header_v2
 *
 * 功能描述:
 *   USB 平台 v2 HIF/硬件重建路径的最终硬件头补齐函数。WSM v2 基础头已由
 *   atbmwifi_tx_build_wsm_v2() 构建，本函数补齐命令帧对齐、WSM seq、total_len、mark、
 *   CMD 标志和硬件头 checksum。
 *
 * 在 TX 流程中的位置:
 *   atbm_hmac_xmit_data() -> atbm_dev_build_hw_hdr() -> 本函数 -> USB URB 提交
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，提供 wsm_tx_seq
 *   @encap:   本包封装上下文，data 指向 struct wsm_tx_v2
 *
 * 处理流程:
 *   1. 命令帧按 512 字节对齐，满足 v2 命令传输要求
 *   2. 清除旧 WSM seq，并写入当前 hw_priv->wsm_tx_seq
 *   3. 写入 hw_hdr.total_len 和固定 mark 0xA5
 *   4. 将 encap->cmd 编码到 hw_word2
 *   5. 对 v2 硬件头前 22 字节计算 checksum，并写入 hw_word2
 *
 * 注意事项:
 *   - 当前 USB v2 与 SDIO v2 的最终字段基本一致，但后续提交路径不同：USB 进入 URB，SDIO 进入 MsgQ
 *   - v2 的重建模板索引、TID、AID/link id 等基础字段在 atbmwifi_tx_h_wsm_v2() 中已经写入
 **************************************************************************************************************/
static void atbm_build_wsm_header_v2(struct atbmwifi_common *hw_priv, struct tx_encap *encap){
	struct wsm_tx_v2 *wsm_tx = (struct wsm_tx_v2 *)encap->data;

	if(encap->cmd){
		encap->tx_len = ATBM_ALIGN(encap->tx_len, 512);
	}

	wsm_tx->id &= atbm_cpu_to_le32(~WSM_TX_SEQ(WSM_TX_SEQ_MAX));
	wsm_tx->id |= atbm_cpu_to_le32(WSM_TX_SEQ(hw_priv->wsm_tx_seq));

	/*word0*/ 
	wsm_tx->hw_hdr.total_len  = atbm_le16_to_cpu(encap->tx_len);
	wsm_tx->hw_hdr.mark       = 0xA5;

	/*word 2*/
	wsm_tx->hw_hdr.hw_word2 |= atbm_le32_to_cpu(ATBM_HW_TX_WORD2_CMD(encap->cmd));
	wsm_tx->hw_hdr.hw_word2 |= atbm_le32_to_cpu(ATBM_HW_TX_WORD2_CSUM(atbm_checksum_u8(encap->data,22)));
}

