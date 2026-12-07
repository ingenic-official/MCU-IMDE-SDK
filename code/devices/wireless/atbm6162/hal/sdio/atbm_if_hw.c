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
 *   SDIO 平台 v0 HIF 的最终硬件头补齐函数。软件 WSM 头已由 atbmwifi_tx_build_wsm_v0()
 *   构建完成，本函数补齐 SDIO 固件期望的长度校验 mark 和 WSM TX 序列号。
 *
 * 在 TX 流程中的位置:
 *   atbm_hmac_xmit_data() -> atbm_dev_build_hw_hdr() -> 本函数 -> SDIO 聚合/写入
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，提供 wsm_tx_seq
 *   @encap:   本包封装上下文，data 指向 struct wsm_hdr_tx_v0
 *
 * 处理流程:
 *   1. 读取 total_len 的低/高字节并计算长度和
 *   2. 按 v0 SDIO 规则生成 common.mark，供固件校验帧长度
 *   3. 清除旧 WSM seq，并写入当前 hw_priv->wsm_tx_seq
 *
 * 注意事项:
 *   - v0 SDIO 不在这里改变 encap->tx_len，对齐由后续聚合拷贝按 align_size 处理
 *   - 该函数只处理平台硬件头，不重新构建 WSM 软件头
 **************************************************************************************************************/
static void atbm_build_wsm_header_v0(struct atbmwifi_common *hw_priv, struct tx_encap *encap){
	struct wsm_hdr_tx_v0 *wsm_tx = (struct wsm_hdr_tx_v0 *)encap->data;
	atbm_uint16 wsm_len_u16[2];
	atbm_uint16 wsm_len_sum;

	wsm_tx->u.common.total_len = atbm_cpu_to_le16(encap->tx_len);
	wsm_len_u16[0] = encap->tx_len & 0xff;
	wsm_len_u16[1] = (encap->tx_len >> 8) & 0xff;
	wsm_len_sum = wsm_len_u16[0] + wsm_len_u16[1];
	if (wsm_len_sum & ATBM_BIT(8)){
	  wsm_tx->u.common.mark = atbm_cpu_to_le16(((wsm_len_sum + 1) & 0xff) << 8);
	}else{
	  wsm_tx->u.common.mark = atbm_cpu_to_le16((wsm_len_sum & 0xff) << 8);
	}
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
 *   SDIO 平台 v1 HIF 的最终硬件头补齐函数。v1 仍复用 WSM v0 软件头，但 SDIO 传输头
 *   使用固定 mark、4 字节对齐长度和 EncFlags 高 8 位 checksum。
 *
 * 在 TX 流程中的位置:
 *   atbm_hmac_xmit_data() -> atbm_dev_build_hw_hdr() -> 本函数 -> atbm_sdio_process_tx()
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，提供 wsm_tx_seq
 *   @encap:   本包封装上下文，data 指向 struct wsm_hdr_tx_v0
 *
 * 处理流程:
 *   1. 写入 SDIO v1 固定同步 mark 0xe569
 *   2. 将 tx_len 按 4 字节对齐，满足 SDIO 总线传输要求
 *   3. 计算前 19 字节 checksum，写入 EncFlags[31:24]
 *   4. 清除旧 WSM seq，并写入当前 hw_priv->wsm_tx_seq
 *
 * 注意事项:
 *   - ATBM_QUEUE_8023_FRAMES 打开时会先清除旧 checksum，避免复用 skb 头导致 checksum 叠加
 *   - 该函数是 Coeus 等 v1 HIF 在 SDIO 平台上的最终组包差异点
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
 *   SDIO 平台 v2 HIF/硬件重建路径的最终硬件头补齐函数。WSM v2 基础头已由
 *   atbmwifi_tx_build_wsm_v2() 构建，本函数补齐命令帧对齐、WSM seq、total_len、mark、
 *   CMD 标志和硬件头 checksum。
 *
 * 在 TX 流程中的位置:
 *   atbm_hmac_xmit_data() -> atbm_dev_build_hw_hdr() -> 本函数 -> atbm_sdio_process_tx()
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，提供 wsm_tx_seq
 *   @encap:   本包封装上下文，data 指向 struct wsm_tx_v2
 *
 * 处理流程:
 *   1. 命令帧按 512 字节对齐，满足 v2 SDIO 命令传输要求
 *   2. 清除旧 WSM seq，并写入当前 hw_priv->wsm_tx_seq
 *   3. 写入 hw_hdr.total_len 和固定 mark 0xA5
 *   4. 将 encap->cmd 编码到 hw_word2
 *   5. 对 v2 硬件头前 22 字节计算 checksum，并写入 hw_word2
 *
 * 注意事项:
 *   - v2 的 802.11/802.3 重建信息在 atbmwifi_tx_h_wsm_v2() 中已写入 hw_word1/hw_word2
 *   - 本函数只补齐与 SDIO 实际传输相关的最终字段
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

