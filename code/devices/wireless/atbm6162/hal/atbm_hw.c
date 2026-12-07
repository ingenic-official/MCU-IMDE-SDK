/**************************************************************************************************************
 * altobeam RTOS wifi hmac source code 
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/
#ifndef LINUX_OS
#include <string.h>
#include <stdio.h>
#endif
#include "atbm_hal.h"
#include "atbm_hw.h"
#include "svn_version.h"
#include "atbm_if_hw.c"

extern int wsm_recovery(struct atbmwifi_common *hw_priv);
extern int atbm_hmac_receive_data(struct sbus_priv *self, unsigned int addr, atbm_void *dst, int count);
extern int atbm_rx_bh_cb(struct atbmwifi_common *hw_priv, struct atbm_buff *skb, ATBM_BOOL checkseq);
extern int ht40_to_ht20;

#define FW_CRONUS_USB_WIFI_FIRMWARE_NAME "firmware_cronus_usb_notxconfirm.h"
#define FW_CRONUS_USB_COMBO_FIRMWARE_NAME "firmware_cronus_usb_combo_notxconfirm.h"
#define FW_CRONUS_SDIO_WIFI_FIRMWARE_NAME "firmware_cronus_sdio_notxconfirm.h"
#define FW_CRONUS_SDIO_COMBO_FIRMWARE_NAME "firmware_cronus_sdio_combo_notxconfirm.h"
#define FW_CRONUS_LITE_USB_WIFI_FIRMWARE_NAME "firmware_cronus_lite_usb_notxconfirm.h"
#define FW_CRONUS_LITE_USB_COMBO_FIRMWARE_NAME "firmware_cronus_lite_usb_combo_notxconfirm.h"
#define FW_CRONUS_LITE_SDIO_WIFI_FIRMWARE_NAME "firmware_cronus_lite_sdio_notxconfirm.h"
#define FW_CRONUS_LITE_SDIO_COMBO_FIRMWARE_NAME "firmware_cronus_lite_sdio_combo_notxconfirm.h"
#define FW_OCEANUS_USB_WIFI_FIRMWARE_NAME "firmware_oceanus_usb_notxconfirm.h"
#define FW_OCEANUS_USB_COMBO_FIRMWARE_NAME "firmware_oceanus_usb_combo_notxconfirm.h"
#define FW_OCEANUS_SDIO_WIFI_FIRMWARE_NAME "firmware_oceanus_sdio_notxconfirm.h"
#define FW_OCEANUS_SDIO_COMBO_FIRMWARE_NAME "firmware_oceanus_sdio_combo_notxconfirm.h"
#define FW_COEUS_USB_WIFI_FIRMWARE_NAME "firmware_coeus_usb_notxconfirm.h"
#define FW_COEUS_SDIO_WIFI_FIRMWARE_NAME "firmware_coeus_sdio_notxconfirm.h"
#define FW_OCEANUS_LITE_USB_WIFI_FIRMWARE_NAME "firmware_oceanus_lite_usb_notxconfirm.h"
#define FW_OCEANUS_LITE_USB_COMBO_FIRMWARE_NAME "firmware_oceanus_lite_usb_combo_notxconfirm.h"
#define FW_OCEANUS_LITE_SDIO_WIFI_FIRMWARE_NAME "firmware_oceanus_lite_sdio_notxconfirm.h"
#define FW_OCEANUS_LITE_SDIO_COMBO_FIRMWARE_NAME "firmware_oceanus_lite_sdio_combo_notxconfirm.h"
#define FW_DEMETER_USB_WIFI_FIRMWARE_NAME "firmware_demeter_usb_notxconfirm.h"
#define FW_DEMETER_USB_COMBO_FIRMWARE_NAME "firmware_demeter_usb_combo_notxconfirm.h"
#define FW_DEMETER_SDIO_WIFI_FIRMWARE_NAME "firmware_demeter_sdio_notxconfirm.h"
#define FW_DEMETER_SDIO_COMBO_FIRMWARE_NAME "firmware_demeter_sdio_combo_notxconfirm.h"
#define FW_LETO_USB_WIFI_FIRMWARE_NAME "firmware_leto_usb_notxconfirm.h"
#define FW_LETO_USB_COMBO_FIRMWARE_NAME "firmware_leto_usb_combo_notxconfirm.h"
#define FW_LETO_SDIO_WIFI_FIRMWARE_NAME "firmware_leto_sdio_notxconfirm.h"
#define FW_LETO_SDIO_COMBO_FIRMWARE_NAME "firmware_leto_sdio_combo_notxconfirm.h"

#define FIRM_FILE_NAME_INF_TYPE(alias,inf,type) alias##_##inf##_##type##_FIRMWARE_NAME

#if CONFIG_WIFI_BT_COMB
#define FIRMTYPE COMBO
#define FIRM_HEADR_NAME(alias) firmware_headr##alias##BLE
#define FIRM_ICCM_NAME(alias) fw_code##alias##BLE
#define FIRM_DCCM_NAME(alias) fw_data##alias##BLE
#define FIRM_SRAM_NAME(alias) fw_sram##alias##BLE
#define FIRM_FILE_NAME_INF(alias,inf) FIRM_FILE_NAME_INF_TYPE(alias,inf,COMBO)
#else
#define FIRMTYPE WIFI
#define FIRM_HEADR_NAME(alias) firmware_headr##alias
#define FIRM_ICCM_NAME(alias) fw_code##alias
#define FIRM_DCCM_NAME(alias) fw_data##alias
#define FIRM_SRAM_NAME(alias) fw_sram##alias
#define FIRM_FILE_NAME_INF(alias,inf) FIRM_FILE_NAME_INF_TYPE(alias,inf,WIFI)
#endif

#if ATBM_SDIO_BUS
#define FIRM_FILE_NAME(alias) FIRM_FILE_NAME_INF(alias,SDIO)
#elif ATBM_USB_BUS
#define FIRM_FILE_NAME(alias) FIRM_FILE_NAME_INF(alias,USB)
#endif

#define IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN    0
#define IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP     1
#define IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP    3
#define IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP    5

#define IEEE80211_FRAME_PATTERN_VAL(_val,_mask,_shift) (((_val) & (_mask)) << (_shift))
#define IEEE80211_FRAME_PATTERN_MAC_LEN_SHIFT 0
#define IEEE80211_FRAME_PATTERN_MAC_LEN_MASK  0x3F
#define IEEE80211_FRAME_PATTERN_MAC_KEY_SHIFT 6
#define IEEE80211_FRAME_PATTERN_MAC_KEY_MASK  0xF
#define IEEE80211_FRAME_PATTERN_MAC_QOS_SHIFT 10
#define IEEE80211_FRAME_PATTERN_MAC_QOS_MASK  1
#define IEEE80211_FRAME_PATTERN_MAC_ADDR4_SHIFT 11
#define IEEE80211_FRAME_PATTERN_MAC_ADDR4_MASK  1
#define IEEE80211_FRAME_PATTERN_MAC_FORCE_PROTECT_SHIFT 12
#define IEEE80211_FRAME_PATTERN_MAC_FORCE_PROTECT_MASK 1
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_MGMT_SHIFT 13
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_MGMT_MASK  1
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_AUTH_SHIFT 14
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_AUTH_MASK  1
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_11W_SHIFT  15
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_11W_MASK   1
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_FC_SHIFT   16
#define IEEE80211_FRAME_PATTERN_MAC_PROTECT_FC_MASK    0xFFFF

#define IEEE80211_QDATA_P_FC_TODS    atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_STYPE_QOS_DATA|ATBM_IEEE80211_FCTL_TODS | ATBM_IEEE80211_FCTL_PROTECTED)
#define IEEE80211_QDATA_P_FC_FRDS    atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_STYPE_QOS_DATA|ATBM_IEEE80211_FCTL_FROMDS | ATBM_IEEE80211_FCTL_PROTECTED)
#define IEEE80211_DATA_P_FC_TODS     atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_FCTL_TODS | ATBM_IEEE80211_FCTL_PROTECTED)
#define IEEE80211_DATA_P_FC_FRDS     atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_FCTL_FROMDS | ATBM_IEEE80211_FCTL_PROTECTED)
#define IEEE80211_QDATA_FC_TODS      atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_STYPE_QOS_DATA|ATBM_IEEE80211_FCTL_TODS)
#define IEEE80211_QDATA_FC_FRDS      atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_STYPE_QOS_DATA|ATBM_IEEE80211_FCTL_FROMDS)
#define IEEE80211_DATA_FC_TODS       atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_FCTL_TODS)
#define IEEE80211_DATA_FC_FRDS       atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA|ATBM_IEEE80211_STYPE_DATA|ATBM_IEEE80211_FCTL_FROMDS)

#define IEEE80211_FRAME_PATTERN_MAC_FORMATE(_len,_key,_qos,_addr4,_force_protect,_mgmt,_auth,_11w,_fc) \
    (IEEE80211_FRAME_PATTERN_VAL(_len,IEEE80211_FRAME_PATTERN_MAC_LEN_MASK,IEEE80211_FRAME_PATTERN_MAC_LEN_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_key,IEEE80211_FRAME_PATTERN_MAC_KEY_MASK,IEEE80211_FRAME_PATTERN_MAC_KEY_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_qos,IEEE80211_FRAME_PATTERN_MAC_QOS_MASK,IEEE80211_FRAME_PATTERN_MAC_QOS_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_addr4,IEEE80211_FRAME_PATTERN_MAC_ADDR4_MASK,IEEE80211_FRAME_PATTERN_MAC_ADDR4_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_force_protect,IEEE80211_FRAME_PATTERN_MAC_FORCE_PROTECT_MASK,IEEE80211_FRAME_PATTERN_MAC_FORCE_PROTECT_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_mgmt,IEEE80211_FRAME_PATTERN_MAC_PROTECT_MGMT_MASK,IEEE80211_FRAME_PATTERN_MAC_PROTECT_MGMT_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_auth,IEEE80211_FRAME_PATTERN_MAC_PROTECT_AUTH_MASK,IEEE80211_FRAME_PATTERN_MAC_PROTECT_AUTH_SHIFT) | \
    IEEE80211_FRAME_PATTERN_VAL(_11w ,IEEE80211_FRAME_PATTERN_MAC_PROTECT_11W_MASK, IEEE80211_FRAME_PATTERN_MAC_PROTECT_11W_SHIFT)  | \
    IEEE80211_FRAME_PATTERN_VAL(_fc  ,IEEE80211_FRAME_PATTERN_MAC_PROTECT_FC_MASK,  IEEE80211_FRAME_PATTERN_MAC_PROTECT_FC_SHIFT))

#define IEEE80211_FRAME_PATTERN_ADDR_ADDR1_INDEX_SHIFT 0
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR1_INDEX_MASK  0xFF
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR2_INDEX_SHIFT 8
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR2_INDEX_MASK  0xFF
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR3_INDEX_SHIFT 16
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR3_INDEX_MASK  0xFF
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR4_INDEX_SHIFT 24
#define IEEE80211_FRAME_PATTERN_ADDR_ADDR4_INDEX_MASK  0xFF
#define IEEE80211_FRAME_PATTERN_ADDR_FORMATE(_addr1,_addr2,_addr3,_addr4) \
    (                                                                     \
     IEEE80211_FRAME_PATTERN_VAL(_addr1,IEEE80211_FRAME_PATTERN_ADDR_ADDR1_INDEX_MASK,IEEE80211_FRAME_PATTERN_ADDR_ADDR1_INDEX_SHIFT) | \
     IEEE80211_FRAME_PATTERN_VAL(_addr2,IEEE80211_FRAME_PATTERN_ADDR_ADDR2_INDEX_MASK,IEEE80211_FRAME_PATTERN_ADDR_ADDR2_INDEX_SHIFT) | \
     IEEE80211_FRAME_PATTERN_VAL(_addr3,IEEE80211_FRAME_PATTERN_ADDR_ADDR3_INDEX_MASK,IEEE80211_FRAME_PATTERN_ADDR_ADDR3_INDEX_SHIFT) | \
     IEEE80211_FRAME_PATTERN_VAL(_addr4,IEEE80211_FRAME_PATTERN_ADDR_ADDR4_INDEX_MASK,IEEE80211_FRAME_PATTERN_ADDR_ADDR4_INDEX_SHIFT) \
    )


static void atbm_process_decript_fifo(struct wsm_hdr_rx *hw_hdr, struct wsm_rx *rx)
{
	atbm_uint8 enc_type;

	if(atbm_unlikely(!(hw_hdr->enc_hdr.EncWriteBack & ENC_WB_PROC_SUCCESS))){
		if(hw_hdr->enc_hdr.EncWriteBack & (ENC_WB_MIC_VERIFY_ERR
						|ENC_WB_WEP_CRC_ERR|ENC_WB_BIP_MIC_FAIL)){
			rx->status = WSM_STATUS_MICFAILURE;
		}else{
			rx->status = WSM_STATUS_DECRYPTFAILURE;
		}
		wifi_printk(WIFI_DBG_ERROR, "addr:%p %p wb:%x\n", hw_hdr, rx, hw_hdr->enc_hdr.EncWriteBack);
	}
#ifdef CHKSUM_HW_SUPPORT
	else if(!(hw_hdr->enc_hdr.EncWriteBack & ENC_WB_CHECKSUM_SUCCESS)){
		rx->flags |= WSM_RX_STATUS_CHKSUM_ERROR;
	}
#endif
	enc_type = hw_hdr->enc_hdr.EncWriteBack >> ENC_WB_KEYTYPE_OFFSET;
	switch(enc_type){
		case WSM_KEY_TYPE_WEP_DEFAULT:
		case WSM_KEY_TYPE_WEP_PAIRWISE:
			rx->flags |= WSM_RX_STATUS_WEP;
			break;
		case WSM_KEY_TYPE_TKIP_GROUP:
		case WSM_KEY_TYPE_TKIP_PAIRWISE:
			rx->flags |= WSM_RX_STATUS_TKIP;
			break;
		case WSM_KEY_TYPE_AES_GROUP:
		case WSM_KEY_TYPE_AES_PAIRWISE:
			rx->flags |= WSM_RX_STATUS_AES;
			break;
		case WSM_KEY_TYPE_WAPI_GROUP:
		case WSM_KEY_TYPE_WAPI_PAIRWISE:
		case WSM_KEY_TYPE_IGTK_GROUP:
		case WSM_KEY_TYPE_NONE:
		case WSM_KEY_TYPE_UNKNOWN:
			break;
		default:
			wifi_printk(WIFI_DBG_ERROR, "1addr:%p %p wb:%x\n", hw_hdr, rx, hw_hdr->enc_hdr.EncWriteBack);
			(void)ATBM_WARN_ON(1);
			break;
	}
}

static int atbm_get_frame_type(struct atbmwifi_vif *priv, struct atbmwifi_txinfo *t)
{
	if (!atbm_is_multicast_ether_addr(t->hdr->addr1) &&
	    (atbmwifi_ieee80211_is_data_present(t->hdr->frame_control)
#if CONFIG_IEEE80211W
	     || (atbmwifi_ieee80211_is_mgmt(t->hdr->frame_control) &&
		 atbmwifi_ieee80211_is_robust_mgmt_frame(t->hdr) &&
		 atbm_get_crypto(priv, 2))
#endif
	    )) {
		return 0;
	}

	if (atbmwifi_ieee80211_is_data_present(t->hdr->frame_control))
		return 1;

#if CONFIG_IEEE80211W
	if (atbmwifi_ieee80211_is_mgmt(t->hdr->frame_control) &&
	    atbmwifi_ieee80211_is_robust_mgmt_frame(t->hdr) &&
	    atbm_get_crypto(priv, 2))
		return 2;
#endif
	return -1;
}


/**************************************************************************************************************
 * 函数名: atbm_process_rx_packet_v0
 *
 * 功能描述:
 *   V0 版本的 RX 数据包处理函数，支持多帧聚合解析。
 *   负责解析 WSM 头部，检测是否为多帧聚合，并将数据包分发到 atbm_rx_bh_cb() 处理。
 *
 * 在 RX 流程中的位置:
 *   阶段 3: WSM 解析与多帧聚合处理
 *   在 atbm_rx_task() 中通过 current_ops->process_rx() 调用
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，包含驱动的全局状态
 *   @skb:     接收到的数据包（Socket Buffer），可能包含单帧或多帧聚合
 *
 * 返回值:
 *   无
 *
 * 处理流程:
 *   1. 解析 WSM 头部：获取消息长度和 ID
 *   2. 检测多帧聚合：
 *      - WSM_MULTI_RECEIVE_INDICATION_ID (USB)
 *      - WSM_SINGLE_CHANNEL_MULTI_RECEIVE_INDICATION_ID (SDIO)
 *   3. 序列号检查：对于多帧聚合，在外层检查序列号
 *   4. 多帧解聚合：
 *      a. 解析 wsm_multi_rx 结构体，获取帧数量
 *      b. 循环提取每一帧
 *      c. 为每一帧分配新的 skb（或重用原 skb）
 *      d. 调用 atbm_rx_bh_cb() 处理每一帧
 *   5. 单帧处理：直接调用 atbm_rx_bh_cb() 处理
 *   6. 重新提交接收请求：调用 atbm_hmac_receive_data() 保持接收链
 *
 * 多帧聚合格式:
 *   ┌─────────────────────────────────────────┐
 *   │ WSM_MULTI_RECEIVE_INDICATION_ID         │
 *   │ + RxFrameNum (帧数量)                    │
 *   ├─────────────────────────────────────────┤
 *   │ Frame 1: WSM_RECEIVE_INDICATION_ID     │
 *   │ + 数据                                   │
 *   ├─────────────────────────────────────────┤
 *   │ Frame 2: ...                            │
 *   └─────────────────────────────────────────┘
 *
 * 注意事项:
 *   - 多帧聚合时，序列号在外层检查，内层不再检查
 *   - 支持零拷贝模式（ATBM_RX_REUSE_PACKET）重用原始 skb
 *   - 函数负责释放原始 skb（如果不重用）
 *   - 处理完成后需要重新提交接收请求
 *
 * 相关函数:
 *   - atbm_rx_task(): 调用此函数
 *   - atbm_rx_bh_cb(): 处理单个帧
 *   - atbm_hmac_receive_data(): 重新提交接收请求
 *
 **************************************************************************************************************/
atbm_void atbm_process_rx_packet_v0(struct atbmwifi_common *hw_priv, struct atbm_buff *skb){
#define RX_ALLOC_BUFF_OFFLOAD (  (56+16)/*RX_DESC_OVERHEAD*/+4/*FCS_LEN*/ -16 /*WSM_HI_RX_IND*/)
#if HI_RX_MUTIL_FRAME
	struct wsm_hdr *wsm;
	atbm_uint32 wsm_len, wsm_id, data_len;
	struct atbm_buff *skb_copy;
	ATBM_BOOL checkseq = ATBM_TRUE;
	ATBM_BOOL multirx = ATBM_FALSE;

	wsm = (struct wsm_hdr *)ATBM_OS_SKB_DATA(skb);
	wsm_len = __atbm_le32_to_cpu(wsm->len);
	wsm_id	= __atbm_le32_to_cpu(wsm->id) & 0xFFF;

	atbm_skb_trim(skb, wsm_len);
	//wifi_printk(WIFI_DBG_ERROR, "%s rxdata %x\n",__func__,wsm_id);
#if ATBM_USB_BUS
	if(wsm_id == WSM_MULTI_RECEIVE_INDICATION_ID){
		multirx = ATBM_TRUE; 
	}else if(wsm_id == WSM_SINGLE_CHANNEL_MULTI_RECEIVE_INDICATION_ID)
#endif
#if ATBM_SDIO_BUS
	if(wsm_id == WSM_MULTI_RECEIVE_INDICATION_ID || wsm_id == WSM_SINGLE_CHANNEL_MULTI_RECEIVE_INDICATION_ID)
#endif
	{
		atbm_uint8 wsm_seq;

		multirx = ATBM_TRUE;
		wsm_seq = (__atbm_le32_to_cpu(wsm->id) >> 13) & 7;		
		if (ATBM_WARN_ON(wsm_seq != hw_priv->wsm_rx_seq)) {		
			wifi_printk(WIFI_DBG_ERROR,"rx wsm_seq error %d %d \n",wsm_seq,hw_priv->wsm_rx_seq);
			if(wsm_recovery(hw_priv)== RECOVERY_ERR){
				ATBM_BUG_ON(1);
			}
			atbm_dev_kfree_skb(skb);
			/*atbm transmit packet to device*/
			atbm_hmac_receive_data(hw_priv->sbus_priv,0x2,ATBM_NULL,RX_BUFFER_SIZE);
			return;
		}
		hw_priv->wsm_rx_seq = (wsm_seq + 1) & 7;
		checkseq = ATBM_FALSE;
	}

	if(multirx){
		struct wsm_multi_rx *  multi_rx = (struct wsm_multi_rx *)ATBM_OS_SKB_DATA(skb);			
		int RxFrameNum = multi_rx->RxFrameNum;
		data_len = wsm_len ;
		data_len -= sizeof(struct wsm_multi_rx);
		wsm = (struct wsm_hdr *)(multi_rx+1);
		wsm_len = __atbm_le32_to_cpu(wsm->len);
		wsm_id	= __atbm_le32_to_cpu(wsm->id) & 0xFFF;
		do {
			//wifi_printk(WIFI_DBG_ERROR, "wsm_len:%02x wsm_id:%02x\n", wsm_len, wsm_id);
			if(data_len < wsm_len){
				wifi_printk(WIFI_DBG_ERROR,"skb->len %x,wsm_len %x\n",ATBM_OS_SKB_LEN(skb),wsm_len);
				break;
			}
			ATBM_BUG_ON((wsm_id  & ~WSM_TX_LINK_ID(WSM_TX_LINK_ID_MAX)) !=  WSM_RECEIVE_INDICATION_ID);
#if ATBM_RX_REUSE_PACKET
			skb_copy = atbm_dev_reuse_skb(skb, (atbm_uint8*)wsm, wsm_len);
#else
			skb_copy = atbm_dev_alloc_skb(wsm_len + 16);
			/* In AP mode RXed SKB can be looped back as a broadcast.
			 * Here we reserve enough space for headers. */
			atbm_skb_reserve(skb_copy,  (8 - (((unsigned long)ATBM_OS_SKB_DATA(skb_copy))&7))/*ATBM_ALIGN 8*/);
			
			atbm_memmove(ATBM_OS_SKB_DATA(skb_copy), wsm, wsm_len);
			atbm_skb_put(skb_copy,wsm_len);
#endif
			atbm_rx_bh_cb(hw_priv,skb_copy,checkseq);
			data_len -= ATBM_ALIGN(wsm_len + RX_ALLOC_BUFF_OFFLOAD,4);
			RxFrameNum--;

#if (ATBM_RX_REUSE_PACKET == 0)
			if(RxFrameNum == 0){
				atbm_dev_kfree_skb(skb);
				/*atbm transmit packet to device*/
				atbm_hmac_receive_data(hw_priv->sbus_priv,0x2,ATBM_NULL,RX_BUFFER_SIZE);
				return;
			}
#endif
			wsm = (struct wsm_hdr *)((atbm_uint8 *)wsm +ATBM_ALIGN(( wsm_len + RX_ALLOC_BUFF_OFFLOAD),4));
			wsm_len = __atbm_le32_to_cpu(wsm->len);
			wsm_id	= __atbm_le32_to_cpu(wsm->id) & 0xFFF;
#if ATBM_RX_REUSE_PACKET
			if(RxFrameNum == 1){
				atbm_skb_pull(skb, ATBM_OS_SKB_LEN(skb) - wsm_len);
				atbm_rx_bh_cb(hw_priv,skb,checkseq);
				/*atbm transmit packet to device*/
				atbm_hmac_receive_data(hw_priv->sbus_priv,0x2,ATBM_NULL,RX_BUFFER_SIZE);
				return;
			}
#endif
		}while(1);
	}
	else
#endif
	{
		atbm_rx_bh_cb(hw_priv,skb,checkseq);
		/*atbm transmit packet to device*/
		atbm_hmac_receive_data(hw_priv->sbus_priv,0x2,ATBM_NULL,RX_BUFFER_SIZE);
	}	
}

/**************************************************************************************************************
 * 函数名: atbm_process_rx_packet_v1
 *
 * 功能描述:
 *   V1 版本的 RX 数据包处理函数，使用新的 WSM 格式（wsm_hdr_rx）。
 *   负责解析 WSM 头部，处理聚合数据包，并将数据包分发到 atbm_rx_bh_cb() 处理。
 *
 * 在 RX 流程中的位置:
 *   阶段 3: WSM 解析与多帧聚合处理
 *   在 atbm_rx_task() 中通过 current_ops->process_rx() 调用
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，包含驱动的全局状态
 *   @skb:     接收到的数据包（Socket Buffer），可能包含单帧或多帧聚合
 *
 * 返回值:
 *   无
 *
 * 处理流程:
 *   1. 解析 wsm_hdr_rx 头部：获取总长度
 *   2. 循环处理聚合的数据包：
 *      a. 检查是否为最后一个包（通过长度或结束标记判断）
 *      b. 如果是最后一个包，重用原始 skb
 *      c. 如果不是最后一个包，分配新的 skb 并复制数据
 *      d. 处理解密 FIFO（如果 WSM ID 为 0x804）
 *      e. 调用 atbm_rx_bh_cb() 处理每一帧
 *      f. 移动到下一帧
 *   3. 重新提交接收请求：调用 atbm_hmac_receive_data() 保持接收链
 *
 * V1 格式特点:
 *   - 使用 wsm_hdr_rx 结构体，包含额外的 total_len 字段
 *   - 支持硬件解密 FIFO 处理
 *   - 聚合包通过 total_len 字段判断边界
 *
 * 注意事项:
 *   - V1 格式与 V0 格式不同，使用不同的头部结构
 *   - 支持零拷贝模式（ATBM_RX_REUSE_PACKET）重用原始 skb
 *   - 函数负责释放原始 skb（如果不重用）
 *   - 处理完成后需要重新提交接收请求
 *
 * 相关函数:
 *   - atbm_rx_task(): 调用此函数
 *   - atbm_rx_bh_cb(): 处理单个帧
 *   - atbm_process_decript_fifo(): 处理解密 FIFO
 *   - atbm_hmac_receive_data(): 重新提交接收请求
 *
 **************************************************************************************************************/
atbm_void atbm_process_rx_packet_v1(struct atbmwifi_common *hw_priv, struct atbm_buff *skb){
	struct wsm_hdr_rx *wsm;
	atbm_uint32 wsm_len;
	struct atbm_buff *skb_copy;

	wsm = (struct wsm_hdr_rx *)ATBM_OS_SKB_DATA(skb);
	wsm_len = __atbm_le32_to_cpu(wsm->total_len);
	do {
#if ATBM_RX_REUSE_PACKET
		if(WSM_GET_RX_ID(wsm->wsm.id) == 0x804){
			atbm_process_decript_fifo(wsm, (struct wsm_rx *)(wsm + 1));
		}
		/*If the last aggregated pkt, reuse the skb*/
		if((ATBM_OS_SKB_LEN(skb) <= (sizeof(struct wsm_hdr_rx) + wsm_len))
				|| (*((atbm_uint32*)(ATBM_OS_SKB_DATA(skb) + ATBM_ALIGN(wsm_len,4))) == 0)){
			atbm_skb_pull(skb, offsetof(struct wsm_hdr_rx, wsm));
			atbm_rx_bh_cb(hw_priv,skb,ATBM_TRUE);
			/*atbm transmit packet to device*/
			atbm_hmac_receive_data(hw_priv->sbus_priv,0x2,ATBM_NULL,RX_BUFFER_SIZE);
			break;
		}
		skb_copy = atbm_dev_reuse_skb(skb, (atbm_uint8*)&wsm->wsm, wsm->wsm.len);
#else
		if(ATBM_OS_SKB_LEN(skb) < sizeof(struct wsm_hdr_rx) || wsm_len == 0){
			atbm_dev_kfree_skb(skb);
			/*atbm transmit packet to device*/
			atbm_hmac_receive_data(hw_priv->sbus_priv,0x2,ATBM_NULL,RX_BUFFER_SIZE);
			break;
		}
		if(WSM_GET_RX_ID(wsm->wsm.id) == 0x804){
			atbm_process_decript_fifo(wsm, (struct wsm_rx *)(wsm + 1));
		}
		skb_copy = atbm_dev_alloc_skb(wsm->wsm.len + 16);
		/* In AP mode RXed SKB can be looped back as a broadcast.
		 * Here we reserve enough space for headers. */
		atbm_skb_reserve(skb_copy,  (8 - (((unsigned long)ATBM_OS_SKB_DATA(skb_copy))&7))/*ATBM_ALIGN 8*/);

		atbm_memmove(ATBM_OS_SKB_DATA(skb_copy), &wsm->wsm, wsm->wsm.len);
		atbm_skb_put(skb_copy, wsm->wsm.len);
#endif
		atbm_rx_bh_cb(hw_priv,skb_copy,ATBM_TRUE);
		atbm_skb_pull(skb, ATBM_ALIGN(wsm_len,4));
		wsm = (struct wsm_hdr_rx *)ATBM_OS_SKB_DATA(skb);
		wsm_len = __atbm_le32_to_cpu(wsm->total_len);
	}while(1);
}

/**************************************************************************************************************
 * 函数名: atbmwifi_tx_h_crypt
 *
 * 功能描述:
 *   TX 流程中的加密处理函数，负责为数据包添加加密相关的头部信息（IV/ICV）。
 *   根据加密类型（WEP/TKIP/CCMP/WAPI）添加相应的初始化向量（IV）和完整性校验值（ICV）空间。
 *
 * 在 TX 流程中的位置:
 *   阶段 3: HAL 层处理 - 加密处理步骤
 *   在 atbmwifi_tx() 中调用，位于链路 ID 计算之后，WSM 头部构建之前
 *
 * 参数说明:
 *   @priv:  虚拟接口指针，包含接口的配置和状态信息
 *   @t:     发送信息结构体指针，包含数据包和发送相关信息
 *   @flags: 输出参数，用于设置 WSM 标志位（如 2 字节偏移标志）
 *
 * 返回值:
 *   0:  成功
 *   -ATBM_ENOMEM: 缓冲区空间不足
 *
 * 处理流程:
 *   1. 获取密钥索引：根据帧类型和链路 ID 获取加密密钥
 *   2. 计算对齐偏移：检查数据是否需要 2 字节对齐
 *   3. 根据加密类型确定 IV/ICV 长度：
 *      - WEP40/WEP104: IV=4, ICV=4
 *      - TKIP: IV=8, ICV=12 (包含 MIC)
 *      - CCMP: IV=8, ICV=8
 *      - WAPI: IV=18, ICV=16
 *   4. 设置加密标志：设置 Protected 帧控制位
 *   5. 检查缓冲区空间：确保有足够的头部和尾部空间
 *   6. 添加 IV 空间：在 802.11 头部后添加 IV 空间
 *   7. 预留 ICV 空间：在数据尾部预留 ICV 空间
 *
 * 支持的加密类型:
 *   - ATBM_WLAN_CIPHER_SUITE_WEP40: WEP 40 位
 *   - ATBM_WLAN_CIPHER_SUITE_WEP104: WEP 104 位
 *   - ATBM_WLAN_CIPHER_SUITE_TKIP: TKIP (WPA)
 *   - ATBM_WLAN_CIPHER_SUITE_CCMP: CCMP (WPA2/AES)
 *   - ATBM_WLAN_CIPHER_SUITE_SMS4: WAPI
 *   - ATBM_WLAN_CIPHER_SUITE_AES_CMAC: 802.11w 管理帧保护
 *
 * 注意事项:
 *   - 实际的加密操作由硬件完成，此函数只预留空间
 *   - 函数会修改 skb 的内容和长度
 *   - 如果不需要加密，函数直接返回 0
 *   - 2 字节对齐偏移用于满足硬件要求
 *
 * 相关函数:
 *   - atbm_get_key(): 获取密钥索引
 *   - atbm_get_crypto(): 获取加密类型
 *   - atbmwifi_tx_h_enchdr(): 添加加密头部信息
 *
 **************************************************************************************************************/
static int
atbmwifi_tx_h_crypt(struct atbmwifi_vif *priv,struct atbmwifi_txinfo *t)
{
	atbm_size_t iv_len=0;
	atbm_size_t icv_len=0;
	atbm_uint8 *icv;
	atbm_uint8 *newhdr;
	int crypto;
	int entryIndex = ATBM_INVALID_KEY;
	int frame_type = atbm_get_frame_type(priv, t);

	if(!(t->tx_info->flags & ATBM_IEEE80211_TX_INTFL_DONT_ENCRYPT)){
		entryIndex = atbm_get_key(priv,frame_type,t->txpriv->link_id);
	}

	wifi_printk(WIFI_DBG_MSG, "link_id:%d entryIndex:%x frame_type:%d crypto:%x",
		t->txpriv->link_id, entryIndex, frame_type, atbm_get_crypto(priv, frame_type));

	t->enc_flags = (((priv->if_id) << ENC_INTERFACE_OFFSET) & ENC_INTERFACE_MASK);
	if(t->tx_info->flags & ATBM_IEEE80211_TX_CTL_INSERT_DUMMY){
		iv_len = 2;
	}

	if(entryIndex == ATBM_INVALID_KEY){
		if(iv_len){
			goto copy_header;
		}
		return 0;
	}

	crypto = atbm_get_crypto(priv, frame_type);
	switch(crypto){
	case ATBM_WLAN_CIPHER_SUITE_WEP40:
	case ATBM_WLAN_CIPHER_SUITE_WEP104:
		iv_len += WEP_IV_LEN;
		icv_len = WEP_ICV_LEN;
		break;
	case ATBM_WLAN_CIPHER_SUITE_TKIP:
		wifi_printk(WIFI_DBG_MSG, "tkip crypt\n");
		iv_len += TKIP_IV_LEN;
		icv_len = TKIP_ICV_LEN + 8;
		break;
	case ATBM_WLAN_CIPHER_SUITE_CCMP:
		iv_len += CCMP_HDR_LEN;
		icv_len = CCMP_MIC_LEN;
		break;
	case ATBM_WLAN_CIPHER_SUITE_SMS4:
		iv_len = WAPI_IV_LEN;
		icv_len = WAPI_ICV_LEN;
		break;
#if CONFIG_IEEE80211W
	case ATBM_WLAN_CIPHER_SUITE_AES_CMAC:
	{
		struct atbmwifi_ieee80211_mmie *mmie = (struct atbmwifi_ieee80211_mmie *)atbm_skb_put(t->skb, sizeof(struct atbmwifi_ieee80211_mmie));
		memset(mmie,0,sizeof(struct atbmwifi_ieee80211_mmie));
		mmie->element_id = ATBM_WLAN_EID_MMIE;
		mmie->length = sizeof(*mmie) - 2;
		mmie->key_id = atbm_cpu_to_le16(priv->connect.key_idx);
		t->hdr->duration_id = 0x00;
		t->enc_flags |= (ENC_CMD_ENCRYPT|ENC_FORCE_PROTECT_MGMT|ENC_ENABLE_11W);
		if(iv_len){
			goto copy_header;
		}
		return 0;
	}
#endif //#if CONFIG_IEEE80211W
	default:
		ATBM_WARN_ON_FUNC(1);
		break;
	}	

	t->hdr->frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_FCTL_PROTECTED);
	t->enc_flags |= (ENC_CMD_ENCRYPT|ENC_ENABLE_11W);
copy_header:
	if ((atbm_skb_headroom(t->skb) + atbm_skb_tailroom(t->skb) <
			 iv_len + icv_len ) ||
			(atbm_skb_headroom(t->skb) <
			 iv_len )) {
		wifi_printk(WIFI_DBG_ERROR, "<ERROR>ATBM_ENOMEM\n");
		return -ATBM_ENOMEM;
	} 
	/*
	else if (atbm_skb_tailroom(t->skb) < icv_len) {
		atbm_size_t offset = icv_len - atbm_skb_tailroom(t->skb);
		atbm_uint8 *p;
		p = atbm_skb_push(t->skb, offset);
		atbm_memmove(p, &p[offset], OS_SKB_LEN(t->skb) - offset);
		atbm_skb_trim(t->skb, OS_SKB_LEN(t->skb) - offset);
		wifi_printk(WIFI_DBG_ERROR, "<ERROR>ENOMEM2\n");
	}*/

	newhdr = atbm_skb_push(t->skb, iv_len);
	atbm_memmove(newhdr, newhdr + iv_len, t->hdrlen);
	t->hdr = (struct atbmwifi_ieee80211_hdr *) newhdr;
	t->hdrlen += iv_len;
#if ATBM_QUEUE_8023_FRAMES
	t->tx_info->ivlen = iv_len;
	t->tx_info->icvlen = icv_len;
#endif
#if ATBM_HW_SUPPORT_REBUILD
	if(crypto == ATBM_WLAN_CIPHER_SUITE_AES_CMAC){
		t->tx_info->mac_index = 2;
	}else{
		t->tx_info->mac_index = 1;
	}
#endif
	icv = atbm_skb_put(t->skb, icv_len);
	return 0;
}

/**************************************************************************************************************
 * 函数名: atbmwifi_tx_h_wsm_v0
 *
 * 功能描述:
 *   构建 v0/v1 芯片使用的 WSM 传输软件头。该头部描述固件可识别的 TX 请求信息，
 *   包括 WSM 消息 ID、队列 ID、packetID、加密控制、MAC 头偏移和数据长度等。
 *
 * 在 TX 流程中的位置:
 *   单包封装 -> WSM 软件头构建
 *   由 atbmwifi_tx_build_wsm_v0() 调用，完成后再由平台相关的 build_hw_hdr()
 *   补齐 USB/SDIO 总线头、校验、对齐和 WSM 序列号。
 *
 * 参数说明:
 *   @priv: 虚拟接口指针，用于写入 if_id 和接口相关标志
 *   @t:    发送信息结构体，包含 skb、txpriv、encap、802.11 头和速率控制输入
 *
 * 返回值:
 *   成功: 返回 skb 头部中新建的 struct wsm_tx_v0 指针
 *   失败: 返回 NULL（通常表示 skb headroom 不足）
 *
 * 处理流程:
 *   1. 在 skb 前端压入 struct wsm_tx_v0
 *   2. 设置 WSM len/id/queueId/packetID
 *   3. 将加密标志写入 enc_hdr.EncFlags
 *   4. 计算 802.11 MAC 头相对加密头的偏移，供固件/硬件加解密模块定位
 *   5. 根据 dummy、checksum、数据长度等信息更新 common flag
 *   6. 将 if_id 编码到 WSM id 中，区分多 VIF 发送
 *
 * 注意事项:
 *   - 这里构建的是“固件协议头”，不是最终总线传输头
 *   - USB 与 SDIO 对 total_len、mark、checksum、对齐的处理不同，后续由 atbm_if_hw.c 中的
 *     atbm_build_wsm_header_v0/v1() 完成
 *
 * 相关函数:
 *   - atbmwifi_tx_build_wsm_v0(): v0/v1 组包总入口
 *   - atbm_build_wsm_header_v0/v1(): 不同平台的最终硬件/总线头补齐
 *   - atbm_ops[]: 按芯片 HIF 版本选择该函数
 **************************************************************************************************************/
static struct wsm_tx_v0 *
atbmwifi_tx_h_wsm_v0(struct atbmwifi_vif *priv,
		struct atbmwifi_txinfo *t)
{
	struct wsm_tx_v0 *wsm;
	atbm_uint8 mac_offset;
	atbm_uint32 data_len;

	wsm = (struct wsm_tx_v0 *)atbm_skb_push(t->encap->skb, sizeof(struct wsm_tx_v0));
	atbm_memset(wsm, 0, sizeof(*wsm));
	wsm->hdr.len = __atbm_cpu_to_le16(ATBM_OS_SKB_LEN(t->encap->skb));
	wsm->hdr.id = __atbm_cpu_to_le16(WSM_TRANSMIT_REQ_MSG_ID);
	wsm->queueId =
		(t->txpriv->raw_link_id << 2) | wsm_queue_id_to_wsm(t->queue);
	wsm->packetID = t->encap->packetID;
	wsm->hdr.enc_hdr.EncFlags = t->enc_flags;
	mac_offset = ((atbm_uint8 *)t->hdr - (atbm_uint8*)&wsm->hdr.enc_hdr.EncFlags);

	data_len = wsm->hdr.len - sizeof(struct wsm_tx_v0);

	if(t->tx_info->flags & ATBM_IEEE80211_TX_CTL_INSERT_DUMMY){
		wsm->hdr.u.common.flag |= atbm_cpu_to_le16(HW_INSERT_DUMMY);
		wsm->flags |= WSM_TX_2BYTES_SHIFT;
		data_len -= 2;
	}

	wsm->hdr.enc_hdr.EncFlags |= atbm_cpu_to_le16((mac_offset << MAC_HEADER_OFFSET_OFFSET) & MAC_HEADER_OFFSET_MASK);
#ifdef ATBM_ENC_CHECKSUM_TEST
	wsm->hdr.enc_hdr.EncFlags |= atbm_cpu_to_le16(CHKSUM_ENABLE|CHKSUM_ENABLE_OPT);
#endif

	wsm->hdr.u.common.flag |= atbm_cpu_to_le16(data_len & ENC_DATA_LEN_MASK);

	wsm->hdr.id |= atbm_cpu_to_le16(WSM_TX_IF_ID(priv->if_id));

	return wsm;
}

static int
atbmwifi_tx_h_rate_build_v0(struct atbmwifi_vif *priv,
			struct atbmwifi_txinfo *t,
			struct wsm_tx_v0 *wsm)
{
	struct atbmwifi_sta_priv *sta_priv = t->sta_priv;

	if(!(ATBM_IEEE80211_TX_CTL_NOT_ASSIGN_SEQ & t->tx_info->flags)){
		wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_NEED_SEQ);
	}

	wsm->htTxParameters &= ~(atbm_cpu_to_le32(WSM_HT_TX_NEED_CONFIRM));

    if (t->tx_info->b_eapol || (t->tx_info->b_net == 0)){
		t->encap->flags |= ATBM_TX_ENCAP_FLAG_NEED_CONFIRM;
		wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_NEED_CONFIRM);
	}
	
	if (t->in_info.flags & ATBM_IEEE80211_TX_FIXED_RATE){
		wsm->maxTxRate	 = t->in_info.control.txrc_out.tx_max_rate;
		wsm->txRateSets  = atbm_cpu_to_le32(t->in_info.control.txrc_out.tx_rate_sets);
		wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_USE_FIXED_RATE);
		//return;
	}

	if(t->in_info.control.tx_update_rate == 1){
		t->encap->flags |= ATBM_TX_ENCAP_FLAG_NEED_CONFIRM;
		wsm->htTxParameters |=atbm_cpu_to_le32(WSM_HT_TX_NEED_CONFIRM);
		wsm->htTxParameters |=atbm_cpu_to_le32(WSM_NEED_TX_RATE_CONFIRM);
		atbm_printk_rc(">>>>hmac_max_rate:%x  wsm->txRateSets :%x  WSM_NEED_TX_RATE_CONFIRM\n", wsm->maxTxRate,  wsm->txRateSets );
	}

	if(((t->in_info.control.txrc_out.force_policyid) > 0)){
			   wsm->flags &= 0x8f;	//clear bit[4:6]
			   wsm->flags |= ((t->in_info.control.txrc_out.force_policyid)<<4);  //set bit[4:6]
		   //atbm_printk_rc("wsm->flags:%x \n", wsm->flags);
	}

	/*
	*try to set WSM_HT_AGGR_EN and WSM_HT_TX_WIDTH_40M
	*/
	if (RATE_HT <= (t->in_info.control.txrc_out.tx_rate_sets & RATE_MODE_MASK)){
#if ATBM_DRIVER_PROCESS_BA
		wifi_printk(WIFI_DBG_MSG, "rate:%d sta_priv:%p qos:%d\n",
			wsm->maxTxRate, (void *)sta_priv, atbmwifi_ieee80211_is_data_qos(t->hdr->frame_control));
		if(priv->hw_priv->driver_setup_ba){
			/*
			*ba has been installed,so we can try to send ampdu
			*/
			if(sta_priv && atbmwifi_ieee80211_is_data_qos(t->hdr->frame_control)){
				/*
				*try to setup ba
				*/
				if(t->in_info.flags & ATBM_IEEE80211_TX_CTL_AMPDU){
					wsm->htTxParameters |= WSM_HT_AGGR_EN;
				}else if(ieee80211_start_tx_ba_session(sta_priv,t->txpriv->tid,0)){
					wifi_printk(WIFI_DBG_MSG, "start tx ba session fail[%02x:%02x:%02x:%02x:%02x:%02x][%d]\n",
						sta_priv->mac[0], sta_priv->mac[1], sta_priv->mac[2],
						sta_priv->mac[3], sta_priv->mac[4], sta_priv->mac[5], t->txpriv->tid);
				}
			}
		}
#endif
		if(sta_priv->rate.channel_type >= ATBM_NL80211_CHAN_HT40MINUS ){
			wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_WIDTH_40M);
		}
	}

	if(!(ATBM_IEEE80211_TX_CTL_NOT_ASSIGN_SEQ & t->in_info.flags)){
		wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_NEED_SEQ);
	}

	if(RATE_HT ==  (t->in_info.control.txrc_out.tx_rate_sets & RATE_MODE_MASK)) {
		wsm->htTxParameters |=	atbm_cpu_to_le32(WSM_HT_TX_MIXED);
	}

	//HT short GI and bandwidth set, MCS7 use short GI, MCS0,1 force to 20M
	if(t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_SHORT_GI){ 

		if(wsm->htTxParameters &atbm_cpu_to_le32(WSM_HT_TX_WIDTH_40M)){
			if(t->in_info.control.txrc_out.tx_rc_flag&ATBM_IEEE80211_TX_RC_SHORT_GI_40M)
			{
				wsm->htTxParameters |=	atbm_cpu_to_le32(WSM_HT_TX_SGI);
			}
		}else{	//20M
			if(t->in_info.control.txrc_out.tx_rc_flag&ATBM_IEEE80211_TX_RC_SHORT_GI_20M)
			{
				wsm->htTxParameters |=	atbm_cpu_to_le32(WSM_HT_TX_SGI);
			}				
		}
	}

	if(t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_40M_TO_20M){		

		if(t->in_info.control.txrc_out.tx_rc_flag&ATBM_IEEE80211_TX_RC_SHORT_GI_20M)
		{
			wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_SGI);
		}
		else
		{
			  wsm->htTxParameters &=~(atbm_cpu_to_le32(WSM_HT_TX_SGI));
		}
		wsm->htTxParameters  &= ~(atbm_cpu_to_le32(WSM_HT_TX_WIDTH_40M));
	}			
	if(ht40_to_ht20){
		if(t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_40M_TO_20M){		

			if(t->in_info.control.txrc_out.tx_rc_flag&ATBM_IEEE80211_TX_RC_SHORT_GI_20M)
			{
				wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_SGI);
			}
			else
			{
				  wsm->htTxParameters &=~(atbm_cpu_to_le32(WSM_HT_TX_SGI));
			}
			wsm->htTxParameters  &= ~(atbm_cpu_to_le32(WSM_HT_TX_WIDTH_40M));
		}			
	}

	if(t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_HT_LDPC)
	{
		wsm->htTxParameters |=	atbm_cpu_to_le32(WSM_TX_HT_LDPC);
	}
	else
	{
		wsm->htTxParameters &=	~(atbm_cpu_to_le32(WSM_TX_HT_LDPC));
	}

	///difference

#if CONFIG_HE
	if(priv->hw_priv->chip_version != OCEANUS_NO_WIFI6){
		if(RATE_HE <=  (t->in_info.control.txrc_out.tx_rate_sets & RATE_MODE_MASK)){
			wsm->heTxParameters  = WSM_TX_HE_HTC;


			if(t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_SHORT_GI){
				// he_ltf_gi = ATBM_HE_2X08;
				wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_LTF_2X);		
			}	
			//	he_ldpc = 1;
			//wsm->heTxParameters  = WSM_TX_HE_HTC

			else {
				//if set we not support mode 1X, set LTF to default
				if((wsm->heTxParameters &(WSM_TX_HE_LTF_2X|WSM_TX_HE_LTF_4X))==0){
					wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_LTF_4X);		   
					wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_GI_32);
					//	wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_LDPC);
				}
			}

			if((t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_HE_SUPPORT_DCM)){
				wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_SUPPORT_DCM); 
			}

			//set 2x 0.8 mode

			if((t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_HE_DCM)){
				wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_DCM_USED);
			}		

			if((t->in_info.control.txrc_out.tx_rc_flag & ATBM_IEEE80211_TX_RC_HE_LDPC)){
				wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_LDPC);
			}		

			if((RATE_HE_ER == (wsm->txRateSets & RATE_MODE_MASK))){
				//atbm_printk_rc("heTxParameters not 40M set %x\n",wsm->heTxParameters);
				wsm->htTxParameters &= ~(atbm_cpu_to_le32(WSM_HT_TX_WIDTH_40M));
			}
			// if(he_pad8us)	  
			if(((t->in_info.control.txrc_out.force_policyid & HE_MODE_DOWN_TO_11B) > 0))
		   {
			 wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_DOWN_TO_11B);
			  atbm_printk_rc("set down to 11B heTxParameters:%x \n",  wsm->heTxParameters);
		   }

			{
				wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_NORM_PAD8);
			}
			//	else  {
			//wsm->heTxParameters |= atbm_cpu_to_le32(WSM_TX_HE_NORM_PAD16);
			// }
			if(t->in_info.control.tx_update_rate == 1){  //less print
				atbm_printk_rc("txRateSets:0x%x htTxParameters: 0x%x heTxParameters 0x%x\n",wsm->txRateSets, wsm->htTxParameters, wsm->heTxParameters);
			}
		}
		else {

		}
	}
#endif
    if (t->tx_info->b_eapol || (t->tx_info->b_net == 0)){
		t->encap->flags |= ATBM_TX_ENCAP_FLAG_NEED_CONFIRM;
		wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_NEED_CONFIRM);
	}

	if(t->tx_info->flags & ATBM_IEEE80211_TX_CTL_PS_POLL_RESP){
		wsm->htTxParameters |= atbm_cpu_to_le32(WSM_HT_TX_NEED_CONFIRM);
	}

	return 0;
}

/**************************************************************************************************************
 * 函数名: atbmwifi_tx_build_wsm_v0
 *
 * 功能描述:
 *   v0/v1 HIF 芯片的 TX 软件组包入口。该函数完成发送前的加密空间处理、WSM v0 头构建、
 *   速率参数填充，并把 encap->data/tx_len 指向后续可继续补硬件头的数据。
 *
 * 在 TX 流程中的位置:
 *   wsm_get_tx() -> atbmwifi_tx_encap() -> atbm_dev_build_sw_hdr() -> 本函数
 *   本函数结束后，atbm_hmac_xmit_data() 会调用 atbm_dev_build_hw_hdr() 进入 USB/SDIO 平台组包。
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针，用于访问芯片能力和 hal_ops
 *   @priv:    虚拟接口指针
 *   @t:       本包 TX 封装上下文
 *
 * 返回值:
 *   0:  组包成功
 *   <0: 加密处理或 WSM 头构建失败
 *
 * 处理流程:
 *   1. 检查 skb 数据地址 4 字节对齐，必要时设置 INSERT_DUMMY 标志
 *   2. 调用 atbmwifi_tx_h_crypt() 预留/标记硬件加密所需空间
 *   3. 调用 atbmwifi_tx_h_wsm_v0() 构建固件 WSM 头
 *   4. 调用 atbmwifi_tx_h_rate_build_v0() 填充速率、聚合、HT/HE 参数
 *   5. 设置 encap->data、encap->tx_len 和 tx_info->data_off，交给后续平台硬件头处理
 *
 * 注意事项:
 *   - 该函数不写 USB/SDIO mark、checksum 和 WSM seq；这些由 build_hw_hdr() 延后统一处理
 *   - v0 与 v1 共用该软件头格式，差异主要在平台硬件头函数和对齐策略
 *
 * 相关函数:
 *   - atbmwifi_tx_h_wsm_v0(): 构建 WSM v0 软件头
 *   - atbmwifi_tx_h_rate_build_v0(): 填充 TX rate/HT/HE 参数
 *   - atbm_dev_build_hw_hdr(): 平台相关最终组包
 **************************************************************************************************************/
static int atbmwifi_tx_build_wsm_v0(struct atbmwifi_common *hw_priv,
				struct atbmwifi_vif *priv,
				struct atbmwifi_txinfo *t){
	int ret = 0;
	struct wsm_tx_v0 *wsm;
	unsigned long offset;

	offset = (unsigned long)ATBM_OS_SKB_DATA(t->skb) & 0x3ul;
	if(offset){
		t->tx_info->flags |= ATBM_IEEE80211_TX_CTL_INSERT_DUMMY;
	}

	/* 步骤 7: 加密处理 */
	/* 如果需要加密，对数据包进行加密处理 */
	ret = atbmwifi_tx_h_crypt(priv, t);
	if (ret){
		wifi_printk(WIFI_DBG_MSG, "crypt err\n");
		goto drop;
	}

	/* 步骤 8: 构建 WSM 头部 */
	/* WSM（WiFi System Message）是驱动与硬件通信的协议头部 */
	wsm = atbmwifi_tx_h_wsm_v0(priv, t);
	if (!wsm) {
		return -1;
	}

	t->encap->tx_len = wsm->hdr.len;

	atbmwifi_tx_h_rate_build_v0(priv, t, wsm);

	t->encap->data = wsm;
	t->tx_info->data_off = sizeof(struct wsm_tx_v0);
drop:
	return ret;
}

/**************************************************************************************************************
 * 函数名: atbmwifi_tx_h_wsm_v2
 *
 * 功能描述:
 *   构建支持硬件重建能力芯片使用的 WSM v2 头。v2 头把部分 802.11 重建、校验、TID、
 *   AID/link id、队列 item id 等信息放入 hw_hdr，便于固件/硬件根据模板重建发送帧。
 *
 * 在 TX 流程中的位置:
 *   v2 软件组包 -> 硬件重建信息填充
 *   由 atbmwifi_tx_build_wsm_v2() 调用，主要用于 ATBM_HW_SUPPORT_REBUILD 开启且芯片支持
 *   ATBM_DEV_CAP__SUPPORT_REBUILD 的平台。
 *
 * 参数说明:
 *   @priv: 虚拟接口指针
 *   @t:    本包 TX 封装上下文
 *
 * 返回值:
 *   成功: 返回 skb 头部中新建的 struct wsm_tx_v2 指针
 *
 * 处理流程:
 *   1. 在 skb 前端压入 struct wsm_tx_v2
 *   2. 根据 tx_info->b_rebuild 判断本包是完整 802.11 帧还是 802.3 硬件重建帧
 *   3. 填写 hw_hdr mark、interface_index、mac_mask_index
 *   4. 编码加密、checksum、802.11 header 标志、TID、AID/link id、dummy 等 hw_word1 字段
 *   5. 从 802.11 头提取 seq，写入 hw_word2
 *   6. 写入 WSM id、WMM 队列、if_id flag 和 queue/item generation，供确认和队列回收使用
 *
 * 注意事项:
 *   - v2 的 hw_hdr 已经是发送数据的一部分，但命令标志、total_len、checksum、seq 仍会在
 *     平台 build_hw_hdr_v2() 中最终补齐
 *   - b_rebuild 为真时，硬件按 mac_mask_index 对 802.3 数据重建 802.11 头
 *
 * 相关函数:
 *   - atbmwifi_tx_build_wsm_v2(): v2 组包总入口
 *   - atbm_hw_load_rebuild_pattern(): 下发硬件重建模板
 *   - atbm_build_wsm_header_v2(): 平台相关最终头部补齐
 **************************************************************************************************************/
static struct wsm_tx_v2 *
atbmwifi_tx_h_wsm_v2(struct atbmwifi_vif *priv,
		struct atbmwifi_txinfo *t)
{
	struct wsm_tx_v2 *wsm;
	atbm_uint32 hw_word1 = 0;
	atbm_uint32 hw_word2 = 0;
	atbm_uint16 seq = 0;
	ATBM_BOOL is_80211 = ATBM_TRUE;
	atbm_uint8 queue_generation, queue_id, item_generation, item_id, if_id, link_id;

	wsm = (struct wsm_tx_v2 *)atbm_skb_push(t->skb, sizeof(struct wsm_tx_v2));

	if(t->tx_info->b_rebuild){
		is_80211 = ATBM_FALSE;
	}

	wsm->hw_hdr.mark = 0xA5;
	wsm->hw_hdr.interface_index = priv->if_id;
	wsm->hw_hdr.mac_mask_index = t->tx_info->mac_index;

	hw_word1 |= ATBM_HW_TX_WORD1_ENC(!!(t->enc_flags & ENC_CMD_ENCRYPT));
	hw_word1 |= ATBM_HW_TX_WORD1_CSUM(!is_80211);
	hw_word1 |= ATBM_HW_TX_WORD1_80211_HEADER(is_80211);
	hw_word1 |= ATBM_HW_TX_WORD1_TID(t->txpriv->tid);
	hw_word1 |= ATBM_HW_TX_WORD1_AID(t->txpriv->raw_link_id);
	if(t->tx_info->flags & ATBM_IEEE80211_TX_CTL_INSERT_DUMMY){
		hw_word1 |= ATBM_HW_TX_WORD1_TCP_SW_DUMMY;
	}
	wsm->hw_hdr.hw_word1 = atbm_cpu_to_le32(hw_word1);

	if(is_80211){
		seq = (atbm_le16_to_cpu(t->hdr->seq_ctrl) & ATBM_IEEE80211_SCTL_SEQ) >> 4;
	}
	hw_word2 |= ATBM_HW_TX_WORD2_SEQ(seq);
	wsm->hw_hdr.hw_word2 = atbm_cpu_to_le32(hw_word2);

	wsm->id = atbm_cpu_to_le16(WSM_TRANSMIT_REQ_MSG_ID|(priv->if_id << 6));
	wsm->wsm_queue = wsm_queue_id_to_wsm(t->queue);
	wsm->flags = atbm_cpu_to_le32(ATBM_6365X_HE_IF_ID(priv->if_id));

    atbmwifi_queue_parse_id(t->encap->packetID, &queue_generation, &queue_id,
            &item_generation, &item_id, &if_id, &link_id);

    wsm->queue_generation = queue_generation;
    wsm->item_generation  = item_generation;
    wsm->item_id          = item_id;
    wsm->queue_id         = queue_id;

	return wsm;
}

static int
atbmwifi_tx_h_rate_build_v2(struct atbmwifi_vif *priv,
			struct atbmwifi_txinfo *t,
			struct wsm_tx_v2 *wsm)
{
	wsm->rate = t->in_info.control.txrc_out.tx_max_rate;
	if (t->in_info.flags & ATBM_IEEE80211_TX_CTL_REQ_TX_STATUS) {
		wsm->flags |= atbm_cpu_to_le32(ATBM_6365X_TX_CONFIRM);
		t->encap->flags |= ATBM_TX_ENCAP_FLAG_NEED_CONFIRM;
	}

	if(t->tx_info->flags & ATBM_IEEE80211_TX_CTL_PS_POLL_RESP){
		wsm->flags |= atbm_cpu_to_le32(ATBM_6365X_TX_CONFIRM);
	}

    if (t->in_info.flags & ATBM_IEEE80211_TX_FIXED_RATE){
        wsm->flags |= atbm_cpu_to_le32(ATBM_6365X_TX_USE_FIXED_RATE);
    }

    if (!(ATBM_IEEE80211_TX_CTL_NOT_ASSIGN_SEQ & t->tx_info->flags)) {
		wsm->flags |= atbm_cpu_to_le32(ATBM_6365X_TX_NEED_SEQ);
	}

	/*
	*try to set WSM_HT_AGGR_EN and WSM_HT_TX_WIDTH_40M
	*/
	if (t->tx_info->qos && t->tx_info->sta_priv &&
		t->tx_info->sta_priv->rate.ht_cap.ht_supported){
#if ATBM_DRIVER_PROCESS_BA
		if(priv->hw_priv->driver_setup_ba){
			/*
			*ba has been installed,so we can try to send ampdu
			*/
			if((!t->hdr) || atbmwifi_ieee80211_is_data_qos(t->hdr->frame_control)){
				/*
				*try to setup ba
				*/
				if(t->in_info.flags & ATBM_IEEE80211_TX_CTL_AMPDU){
					wsm->flags |= atbm_cpu_to_le32(ATBM_6365X_TX_AGGR_EN);
				}else if(ieee80211_start_tx_ba_session(t->tx_info->sta_priv,t->txpriv->tid,0)){
					wifi_printk(WIFI_DBG_MSG, "start tx ba session fail[%02x:%02x:%02x:%02x:%02x:%02x][%d]\n",
						t->tx_info->sta_priv->mac[0], t->tx_info->sta_priv->mac[1], t->tx_info->sta_priv->mac[2],
						t->tx_info->sta_priv->mac[3], t->tx_info->sta_priv->mac[4], t->tx_info->sta_priv->mac[5],
						t->txpriv->tid);
				}
			}
		}
#endif
	}

	return 0;

}

/**************************************************************************************************************
 * 函数名: atbmwifi_tx_build_wsm_v2
 *
 * 功能描述:
 *   v2 HIF/硬件重建路径的 TX 软件组包入口。该函数根据是否硬件重建决定是否执行软件加密头
 *   处理，并构建 WSM v2 头和 v2 速率/确认标志。
 *
 * 在 TX 流程中的位置:
 *   wsm_get_tx() -> atbmwifi_tx_encap() -> atbm_dev_build_sw_hdr() -> 本函数
 *   当前主要由支持 ATBM_DEV_CAP__SUPPORT_REBUILD 的新平台选择。
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针
 *   @priv:    虚拟接口指针
 *   @t:       本包 TX 封装上下文
 *
 * 返回值:
 *   0:  组包成功
 *   <0: 加密处理或 WSM 头构建失败
 *
 * 处理流程:
 *   1. 非硬件重建帧先调用 atbmwifi_tx_h_crypt() 处理加密空间和标志
 *   2. 按 v2 硬件头要求处理 4 字节对齐和 dummy 字节
 *   3. 调用 atbmwifi_tx_h_wsm_v2() 构建 WSM v2/hw_hdr 基础字段
 *   4. 调用 atbmwifi_tx_h_rate_build_v2() 填充速率、确认、固定速率、聚合标志
 *   5. 设置 data_off、encap->data 和 encap->tx_len，等待平台 build_hw_hdr_v2() 最终补齐
 *
 * 注意事项:
 *   - v2 路径支持直接发送完整 802.11 帧，也支持 802.3 数据由硬件按模板重建
 *   - 命令帧的 512 字节对齐、CMD 标志和 checksum 在 atbm_build_wsm_header_v2() 中处理
 *
 * 相关函数:
 *   - atbmwifi_tx_h_wsm_v2(): 构建 v2 发送头
 *   - atbmwifi_tx_h_rate_build_v2(): 填充 v2 速率/确认标志
 *   - atbm_dev_rebuild_support(): 判断当前芯片是否支持硬件重建
 **************************************************************************************************************/
static int atbmwifi_tx_build_wsm_v2(struct atbmwifi_common *hw_priv,
				struct atbmwifi_vif *priv,
				struct atbmwifi_txinfo *t){
	int ret = 0;
	struct wsm_tx_v2 *wsm;
	unsigned long offset;

	/* 步骤 7: 加密处理 */
	/* 如果需要加密，对数据包进行加密处理 */
	t->enc_flags = 0;
	if(!t->tx_info->b_rebuild){
		ret = atbmwifi_tx_h_crypt(priv, t);
		if (ret){
			wifi_printk(WIFI_DBG_MSG, "crypt err\n");
			goto drop;
		}
	}else{
		//Only unicast frame come here
		if(priv->connect.crypto_pairwise!= 0){
			t->enc_flags |= (ENC_CMD_ENCRYPT|ENC_ENABLE_11W);
		}
	}
	offset = (unsigned long)ATBM_OS_SKB_DATA(t->skb) & 0x3ul;
	if(offset == 0){
		t->tx_info->flags |= ATBM_IEEE80211_TX_CTL_INSERT_DUMMY;
		atbm_skb_push(t->skb, 2);
	}

	/* 步骤 8: 构建 WSM 头部 */
	/* WSM（WiFi System Message）是驱动与硬件通信的协议头部 */
	wsm = atbmwifi_tx_h_wsm_v2(priv, t);
	if (!wsm) {
		return -1;
	}

	atbmwifi_tx_h_rate_build_v2(priv, t, wsm);
	t->tx_info->data_off = sizeof(struct wsm_tx_v2);
	t->encap->data = wsm;
	t->encap->tx_len = ATBM_OS_SKB_LEN(t->skb);
drop:
	return ret;
}


/**************************************************************************************************************
 * 结构名: atbm_ops
 *
 * 功能描述:
 *   不同 HIF/芯片版本的 TX/RX 操作表。atbm_init_chip_priv() 根据 chip_id 选择其中一组
 *   hal_ops，TX 组包时再通过 atbm_dev_build_sw_hdr()/atbm_dev_build_hw_hdr() 间接调用。
 *
 * 在 TX 流程中的位置:
 *   芯片初始化阶段选择 ops；发包阶段根据 ops 决定软件 WSM 头格式、平台硬件头格式和对齐方式。
 *
 * 成员说明:
 *   - build_sw_hdr: 构建固件可识别的 WSM 软件头，区分 v0/v1 与 v2 重建路径
 *   - build_hw_hdr: 构建 USB/SDIO 平台相关的最终传输头，实现在 hal/{usb,sdio}/atbm_if_hw.c
 *   - process_rx:   RX 多包/单包解析入口
 *   - align_size:   atbm_hmac_xmit_data() 聚合拷贝时使用的总线对齐粒度
 *   - hw_hdr_size:  WSM 命令缓冲区需要预留的平台硬件头长度
 *
 * 版本关系:
 *   - ops[0] / ATBM_TXRX_OPS_V0: 早期 v0 WSM 头，平台 build_hw_hdr_v0
 *   - ops[1] / ATBM_TXRX_OPS_V1: v1 平台头，仍复用 WSM v0 软件头
 *   - ops[2] / ATBM_TXRX_OPS_V2: 硬件重建/新 HIF，使用 WSM v2 头
 *
 * 注意事项:
 *   - 同一 build_sw_hdr 在 USB 和 SDIO 下会进入不同 atbm_if_hw.c，实现最终平台差异
 *   - 修改 ops 映射会影响所有 TX/RX 组包和解析路径，需要与固件 HIF 版本保持一致
 **************************************************************************************************************/
static struct atbm_dev_ops atbm_ops[ATBM_TXRX_OPS_MAX] = {
	{
		.hdr_rollback = ATBM_HDR_ROLLBACK,
		.build_sw_hdr = atbmwifi_tx_build_wsm_v0,
		.build_hw_hdr = atbm_build_wsm_header_v0,
		.process_rx = atbm_process_rx_packet_v0,
		.align_size = ATBM_PACKET_ALIGN_SIZE_V0,
		.hw_hdr_size = sizeof(struct wsm_hdr_tx_v0) - sizeof(struct wsm_hdr),
	},
	{
		.hdr_rollback = ATBM_FALSE,
		.build_sw_hdr = atbmwifi_tx_build_wsm_v0,
		.build_hw_hdr = atbm_build_wsm_header_v1,
		.process_rx = atbm_process_rx_packet_v1,
		.align_size = ATBM_PACKET_ALIGN_SIZE_V1,
		.hw_hdr_size = sizeof(struct wsm_hdr_tx_v0) - sizeof(struct wsm_hdr),
	},
#if ATBM_HW_SUPPORT_REBUILD
	{
		.hdr_rollback = ATBM_FALSE,
		.build_sw_hdr = atbmwifi_tx_build_wsm_v2,
		.build_hw_hdr = atbm_build_wsm_header_v2,
		.process_rx = atbm_process_rx_packet_v1,
		.align_size = ATBM_PACKET_ALIGN_SIZE_V1,
		.hw_hdr_size = sizeof(struct wsm_hdr_tx_v2),
	},
#else
	{
		.hdr_rollback = ATBM_FALSE,
		.build_sw_hdr = atbmwifi_tx_build_wsm_v0,
		.build_hw_hdr = atbm_build_wsm_header_v1,
		.process_rx = atbm_process_rx_packet_v1,
		.align_size = ATBM_PACKET_ALIGN_SIZE_V1,
		.hw_hdr_size = sizeof(struct wsm_hdr_tx_v0) - sizeof(struct wsm_hdr),
	},
#endif
};

#if ATBM_HW_SUPPORT_REBUILD
static const struct ieee80211_frame_pattern frame_patterns[]={
    //default
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(0,0,0,0,0,0,0,0,0)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,0,0,0)),
    },
    //11w
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(0,0,0,0,0,0,0,1,0)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,0,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(0,0,0,0,0,1,0,1,0)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,0,0,0)),
    },

    /******************************************Qos Fromate**************************************/
    //QOS+OPEN+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,1,0,0,0,0,0,IEEE80211_QDATA_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,1,0,0,0,0,0,IEEE80211_QDATA_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //QOS+OPEN+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,1,0,0,0,0,0,IEEE80211_QDATA_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,1,0,0,0,0,0,IEEE80211_QDATA_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
    //QOS+WEP+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //QOS+WEP+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
    //QOS+TKIP+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //QOS+TKIP+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
    //QOS+CCMP+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //QOS+CCMP+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(26,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,1,0,0,0,0,0,IEEE80211_QDATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },

    /******************************************None Qos Fromate**************************************/
    //OPEN+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,0,0,0,0,0,0,IEEE80211_DATA_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,0,0,0,0,0,0,IEEE80211_DATA_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //OPEN+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,0,0,0,0,0,0,IEEE80211_DATA_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN,0,0,0,0,0,0,IEEE80211_DATA_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
    //WEP+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,0,0,0,0,0,0,IEEE80211_QDATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //WEP+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
    //TKIP+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //TKIP+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
    //CCMP+TODS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(2,1,0,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_TODS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(3,1,0,0)),
    },
    //CCMP+FRMDS
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,2,1,0)),
    },
    {
        .mac = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(24,IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP,0,0,0,0,0,0,IEEE80211_DATA_P_FC_FRDS)),
        .addr= atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,3,1,0)),
    },
};

void atbmwifi_cal_rebuild_pattern_index(struct atbmwifi_vif *priv, struct atbmwifi_sta_priv *sta_priv){
	struct ieee80211_frame_pattern pattern = {.mac = 0,.addr = 0};
	atbm_uint8 key_type = IEEE80211_FRAME_PATTERN_KEY_TYPE_OPEN, hdr_len;
	atbm_uint16 frame_control;
	int index;

	frame_control = atbm_cpu_to_le16(ATBM_IEEE80211_FTYPE_DATA | ATBM_IEEE80211_STYPE_DATA);

	if(atbmwifi_is_sta_mode(priv->iftype)){
		frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_FCTL_TODS);
		pattern.addr = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(priv->if_id + 2,1,0,0));
	}else{
		frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_FCTL_FROMDS);
		pattern.addr = atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_ADDR_FORMATE(0,priv->if_id + 2,1,0));
	}

	switch(priv->config.pairwise_cipher){
	case ATBM_WPA_CIPHER_WEP40:
	case ATBM_WPA_CIPHER_WEP104:
		key_type = IEEE80211_FRAME_PATTERN_KEY_TYPE_WEP;
		frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_FCTL_PROTECTED);
		break;
	case ATBM_WPA_CIPHER_TKIP:
		key_type = IEEE80211_FRAME_PATTERN_KEY_TYPE_TKIP;
		frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_FCTL_PROTECTED);
		break;
	case ATBM_WPA_CIPHER_CCMP:
		key_type = IEEE80211_FRAME_PATTERN_KEY_TYPE_CCMP;
		frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_FCTL_PROTECTED);
		break;
	default:
		break;
	}	

	if(sta_priv->wmm_used){
		hdr_len = 26;
		frame_control |= atbm_cpu_to_le16(ATBM_IEEE80211_STYPE_QOS_DATA);
	}else{
		hdr_len = 24;
	}

	pattern.mac =  atbm_cpu_to_le32(IEEE80211_FRAME_PATTERN_MAC_FORMATE(hdr_len,key_type,sta_priv->wmm_used,0,0,0,0,0,frame_control));

	sta_priv->hw_index = ATBM_INVALID_REBUILD_PATTERN_INDEX;
    for(index = 0;index < ATBM_ARRAY_SIZE(frame_patterns);index++){
        if((frame_patterns[index].addr != pattern.addr) || 
           (frame_patterns[index].mac  != pattern.mac)){
            continue;
        }
        sta_priv->hw_index = index;
		wifi_printk(WIFI_ALWAYS, "Peer"MACSTR"select pattern %d addr:%x mac:%x\n", MAC2STR(sta_priv->mac), sta_priv->hw_index,
				pattern.addr, pattern.mac);
    }

	if(sta_priv->hw_index == ATBM_INVALID_REBUILD_PATTERN_INDEX){
		wifi_printk(WIFI_DBG_ERROR, "Invalid rebuild pattern index %x %x\n", pattern.addr, pattern.mac);
	}
}

void atbm_hw_load_rebuild_pattern(struct atbmwifi_common *hw_priv){
	if(hw_priv->chip_priv->caps & ATBM_DEV_CAP__SUPPORT_REBUILD){
		ATBM_WARN_ON(wsm_set_frame_pattern(hw_priv,frame_patterns,ATBM_ARRAY_SIZE(frame_patterns),0));
	}
}
#endif

#if SUPPORT_CRONUS
#include FIRM_FILE_NAME(FW_CRONUS)
struct atbm_chip_priv chip_priv_cronus = {
	.caps = ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M,
	.disable_tb = 1,
	.chip_cat = CRONUS_CATEGORY,
	.fw_altobeam = {
		.hdr = (struct firmware_headr *)FIRM_HEADR_NAME(),
		.fw_iccm = FIRM_ICCM_NAME(),
		.fw_dccm = FIRM_DCCM_NAME(),
		.fw_sram = FIRM_SRAM_NAME(),
	},
	.reset_reg = 0x16101000,
	.reset_bit = 0x100,
	.mem_access_bit = 0,
	.hif_version = ATBM_TXRX_OPS_V0,
	.download_bs = DOWNLOAD_BLOCK_SIZE_V0,
	.tx_channel_num = 64,
	.rx_channel_num = 4,
};
#endif

#if SUPPORT_CRONUS_LITE
#include FIRM_FILE_NAME(FW_CRONUS_LITE)
struct atbm_chip_priv chip_priv_cronus_lite = {
	.caps = ATBM_DEV_CAP__SUPPORT_VHT|ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M,
	.disable_tb = 0,
	.chip_cat = CLITE_CATEGORY,
	.fw_altobeam = {
		.hdr = (struct firmware_headr *)FIRM_HEADR_NAME(CRONUS_LITE),
		.fw_iccm = FIRM_ICCM_NAME(CRONUS_LITE),
		.fw_dccm = FIRM_DCCM_NAME(CRONUS_LITE),
		.fw_sram = FIRM_SRAM_NAME(CRONUS_LITE),
	},
	.reset_reg = 0x16101000,
	.reset_bit = 0x100,
	.mem_access_bit = 0,
	.hif_version = ATBM_TXRX_OPS_V0,
	.download_bs = DOWNLOAD_BLOCK_SIZE_V0,
	.tx_channel_num = 64,
	.rx_channel_num = 4,
};
#endif

#if SUPPORT_DEMETER
#include FIRM_FILE_NAME(FW_DEMETER)
struct atbm_chip_priv chip_priv_demeter = {
       .caps = ATBM_DEV_CAP__SUPPORT_VHT|ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M|ATBM_DEV_CAP__SUPPORT_HWRC,
       .disable_tb = 0,
       .chip_cat = DEMETER_CATEGORY,
       .fw_altobeam = {
               .hdr = (struct firmware_headr *)FIRM_HEADR_NAME(DEMETER),
               .fw_iccm = FIRM_ICCM_NAME(DEMETER),
               .fw_dccm = FIRM_DCCM_NAME(DEMETER),
               .fw_sram = FIRM_SRAM_NAME(DEMETER),
       },
       .reset_reg = 0x16101000,
       .reset_bit = 0x100,
       .mem_access_bit = 0,
       .hif_version = ATBM_TXRX_OPS_V0,
       .download_bs = DOWNLOAD_BLOCK_SIZE_V0,
       .tx_channel_num = 64,
       .rx_channel_num = 4,
};
#endif

#if SUPPORT_OCEANUS
#include FIRM_FILE_NAME(FW_OCEANUS)
struct atbm_chip_priv chip_priv_oceanus = {
	.caps = ATBM_DEV_CAP__SUPPORT_5G|ATBM_DEV_CAP__SUPPORT_VHT|ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M,
	.disable_tb = 0,
	.chip_cat = OCEANUS_CATEGORY,
	.fw_altobeam = {
		.hdr = (struct firmware_headr *)FIRM_HEADR_NAME(OCEANUS),
		.fw_iccm = FIRM_ICCM_NAME(OCEANUS),
		.fw_dccm = FIRM_DCCM_NAME(OCEANUS),
		.fw_sram = FIRM_SRAM_NAME(OCEANUS),
	},
	.reset_reg = 0x16101000,
	.reset_bit = 0x100,
	.mem_access_bit = 0,
	.hif_version = ATBM_TXRX_OPS_V0,
	.download_bs = DOWNLOAD_BLOCK_SIZE_V0,
	.tx_channel_num = 64,
	.rx_channel_num = 4,
};
#endif

#if SUPPORT_OCEANUS_LITE
#include FIRM_FILE_NAME(FW_OCEANUS_LITE)
struct atbm_chip_priv chip_priv_oceanus_lite = {
	.caps = ATBM_DEV_CAP__SUPPORT_5G|ATBM_DEV_CAP__SUPPORT_VHT|ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M,
   .disable_tb = 0,
   .chip_cat = OLITE_CATEGORY,
   .fw_altobeam = {
           .hdr = (struct firmware_headr *)FIRM_HEADR_NAME(OCEANUS_LITE),
           .fw_iccm = FIRM_ICCM_NAME(OCEANUS_LITE),
           .fw_dccm = FIRM_DCCM_NAME(OCEANUS_LITE),
           .fw_sram = FIRM_SRAM_NAME(OCEANUS_LITE),
   },
   .reset_reg = 0x16101000,
   .reset_bit = 0x100,
   .mem_access_bit = 0,
   .hif_version = ATBM_TXRX_OPS_V0,
   .download_bs = DOWNLOAD_BLOCK_SIZE_V0,
   .tx_channel_num = 64,
   .rx_channel_num = 4,
};
#endif

#if SUPPORT_COEUS
#include FIRM_FILE_NAME(FW_COEUS)
struct atbm_chip_priv chip_priv_coeus = {
	.caps = ATBM_DEV_CAP__SUPPORT_5G|ATBM_DEV_CAP__SUPPORT_VHT|ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M,
	.disable_tb = 0,
	.chip_cat = COEUS_CATEGORY,
	.fw_altobeam = {
		.hdr = (struct firmware_headr *)FIRM_HEADR_NAME(6165),
		.fw_iccm = FIRM_ICCM_NAME(6165),
		.fw_dccm = FIRM_DCCM_NAME(6165),
		.fw_sram = FIRM_SRAM_NAME(6165),
	},
	.reset_reg = 0x16100074,
	.reset_bit = 0x80000000,
	.mem_access_bit = 0x1000000,
	.hif_version = ATBM_TXRX_OPS_V1,
	.download_bs = DOWNLOAD_BLOCK_SIZE_V1,
	.tx_channel_num = 64,
	.rx_channel_num = 32,
};
#endif

#if SUPPORT_DEMETER
#include FIRM_FILE_NAME(FW_LETO)
struct atbm_chip_priv chip_priv_leto = {
	.caps = ATBM_DEV_CAP__SUPPORT_5G|ATBM_DEV_CAP__SUPPORT_VHT|ATBM_DEV_CAP__SUPPORT_HE|ATBM_DEV_CAP__SUPPORT_40M|
		ATBM_DEV_CAP__SUPPORT_80M|ATBM_DEV_CAP__SUPPORT_2SS|ATBM_DEV_CAP__SUPPORT_HWRC|ATBM_DEV_CAP__SUPPORT_REBUILD,
	.disable_tb = 0,
	.chip_cat = COEUS_CATEGORY,
	.fw_altobeam = {
		.hdr = (struct firmware_headr *)FIRM_HEADR_NAME(Leto),
		.fw_iccm = FIRM_ICCM_NAME(Leto),
		.fw_dccm = FIRM_DCCM_NAME(Leto),
		.fw_sram = FIRM_SRAM_NAME(Leto),
	},
	.reset_reg = 0x16100074,
	.reset_bit = 0x80000000,
	.mem_access_bit = 0x1000000,
	.hif_version = ATBM_TXRX_OPS_V1,
	.download_bs = DOWNLOAD_BLOCK_SIZE_V1,
	.tx_channel_num = 64,
	.rx_channel_num = 32,
};
#endif

void  atbm_efuse_read_byte(struct atbmwifi_common *priv,atbm_uint32 byteIndex, atbm_uint32 *value)
{
	//HW_WRITE_REG(0x16b00000, (byteIndex<<8));
	//*value = HW_READ_REG(0x16b00004);
	/* atbm_direct_*_reg_32() acquire and release the SDIO host lock. */
	atbm_direct_write_reg_32(priv,0x16b00000, (byteIndex<<8));
	atbm_direct_read_reg_32(priv,0x16b00004,value);
}

atbm_uint32 atbm_efuse_read_bit(struct atbmwifi_common *priv,atbm_uint32 bitIndex)
{
	atbm_uint32	efuseBitIndex = bitIndex;
	atbm_uint32 byteIndex;
	atbm_uint32 value = 0;

	{
		byteIndex = efuseBitIndex / 8;
		atbm_efuse_read_byte(priv,byteIndex, &value);
	}
	value = value >> (efuseBitIndex % 8);
	value &= 0x1;
	return value;
}

int atbm_check_chip_config(struct atbmwifi_common *hw_priv)
{

	switch(hw_priv->chip_id)
	{

		case 0x5a:
			if(atbm_efuse_read_bit(hw_priv,14) == 1){
	
				if(atbm_efuse_read_bit(hw_priv,15) == 1){
					wifi_printk(WIFI_ALWAYS,"not support ldpc & ht40!\n");
					hw_priv->chip_version = CRONUS_NO_HT40_LDPC;
				}else{
					wifi_printk(WIFI_ALWAYS,"not support ht40!\n");
					hw_priv->chip_version = CRONUS_NO_HT40;
				}
			}else if (atbm_efuse_read_bit(hw_priv,13) == 1){
				wifi_printk(WIFI_ALWAYS,"not support BLE!\n");
				hw_priv->chip_version = CRONUS_NO_BLE;
				hw_priv->loader_ble = 0;
			}
			break;

		case 0x30:
		case 0x34:
		case 0x37:
			if(atbm_efuse_read_bit(hw_priv,14) == 1){
			
				
				if(atbm_efuse_read_bit(hw_priv,15) == 1){
					wifi_printk(WIFI_ALWAYS,"not support ldpc & ht40!\n");
					hw_priv->chip_version = OCEANUS_NO_HT40_LDPC;
				}else{
					wifi_printk(WIFI_ALWAYS,"not support ht40!\n");
					hw_priv->chip_version = OCEANUS_NO_HT40;
				}
			}else if (atbm_efuse_read_bit(hw_priv,13) == 1){
				wifi_printk(WIFI_ALWAYS,"not support BLE!\n");
				hw_priv->chip_version = OCEANUS_NO_BLE;
				hw_priv->loader_ble = 0;
			}

			if(atbm_efuse_read_bit(hw_priv,16) == 1){
				hw_priv->chip_version = OCEANUS_NO_WIFI6;
				wifi_printk(WIFI_ALWAYS,"not support wifi6\n");
			}
			
			break;
		default:
			break;
	}

	return 0;
}

/**************************************************************************************************************
 * 函数名: atbm_init_chip_priv
 *
 * 功能描述:
 *   初始化芯片私有能力和 HIF 操作表。该函数读取 chip_id 后选择对应的 chip_priv 与 hal_ops，
 *   从而决定后续 TX/RX 使用哪套组包格式、固件文件、buffer 数量、下载块大小和硬件能力。
 *
 * 在 TX 流程中的位置:
 *   驱动初始化阶段
 *   该函数不直接发送数据，但它设置的 hw_priv->hal_ops 会被所有 TX 组包入口使用。
 *
 * 参数说明:
 *   @hw_priv: 硬件私有数据指针
 *
 * 返回值:
 *   无
 *
 * 处理流程:
 *   1. 初始化 SDIO function4 能力，识别新 HIF 时设置 chip_ver
 *   2. 读取芯片 ID 寄存器并保存到 hw_priv->chip_id
 *   3. 按 chip_id 选择 chip_priv，确定芯片能力和固件资源
 *   4. 按芯片/HIF 版本选择 atbm_ops[]，决定 TX 软件头和平台硬件头组包方式
 *   5. 对部分芯片读取 efuse，修正 HT40/LDPC/BLE/WiFi6 等能力裁剪
 *
 * 芯片到组包路径:
 *   - Cronus/Oceanus/Demeter 等: hal_ops = atbm_ops[0]，使用 WSM v0 + build_hw_hdr_v0
 *   - Coeus: hal_ops = atbm_ops[1]，使用 WSM v0 + build_hw_hdr_v1
 *   - Leto: hal_ops = atbm_ops[2]，使用 WSM v2 + build_hw_hdr_v2，并开启 chip_ver=2
 *
 * 注意事项:
 *   - hal_ops 选择必须与固件 HIF 版本一致，否则 TX 头格式、对齐或 checksum 会不匹配
 *   - USB/SDIO 平台差异由编译时引入的 atbm_if_hw.c 决定，hal_ops 只保存函数指针
 **************************************************************************************************************/
void atbm_init_chip_priv(struct atbmwifi_common *hw_priv){
	atbm_uint32 chipver = 0;
	hw_priv->sbus_priv->cmd_func = INIT_SDIO_FUNCTION_4(hw_priv->sbus_priv->func);
	if(hw_priv->sbus_priv->cmd_func != ATBM_NULL){
		hw_priv->chip_ver = 1;
	}
	atbm_direct_read_reg_32(hw_priv,0x0acc017c,&chipver);
    chipver&=0xff;
	hw_priv->chip_id = chipver;
	wifi_printk(WIFI_ALWAYS,"atbm_init_chip_priv : chip_id = %x \n",hw_priv->chip_id);
	switch(chipver){
#if SUPPORT_CRONUS
		case 0x5a:
			hw_priv->chip_priv =  &chip_priv_cronus;
			hw_priv->hal_ops = &atbm_ops[0];
			break;
#endif
#if SUPPORT_CRONUS_LITE
		case 0x5c:
			hw_priv->chip_priv =  &chip_priv_cronus_lite;
			hw_priv->hal_ops = &atbm_ops[0];
			break;
#endif
#if SUPPORT_OCEANUS
		case 0x30:
			hw_priv->chip_priv = &chip_priv_oceanus;
			atbm_check_chip_config(hw_priv);
			hw_priv->hal_ops = &atbm_ops[0];
			break;
#endif
#if SUPPORT_COEUS
		case 0x31:
			hw_priv->chip_priv = &chip_priv_coeus;
			hw_priv->hal_ops = &atbm_ops[1];
			break;
#endif
#if SUPPORT_OCEANUS_LITE
        case 0x34:
		case 0x37:
            hw_priv->chip_priv = &chip_priv_oceanus_lite;
			//atbm_check_chip_config(hw_priv);
			hw_priv->hal_ops = &atbm_ops[0];
            break;
#endif
#if SUPPORT_DEMETER
        case 0x5e:
		case 0x5f:
            hw_priv->chip_priv = &chip_priv_demeter;
			hw_priv->hal_ops = &atbm_ops[0];
            break;
#endif
#if SUPPORT_LETO
        case 0xC4:
            hw_priv->chip_priv = &chip_priv_leto;
			hw_priv->hal_ops = &atbm_ops[2];
			hw_priv->chip_ver = 2;
            break;
#endif
		default:
			ATBM_BUG_ON(1);
	}

	wifi_printk(WIFI_ALWAYS,"%s, chipver=0x%x, g_wifi_chip_type[%d]\n",__func__, chipver,hw_priv->chip_version );
}
