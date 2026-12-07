/**************************************************************************************************************
 * altobeam RTOS WSM host interface (HI) implementation
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/

#ifndef ATBMWIFI__HW_H_INCLUDED
#define ATBMWIFI__HW_H_INCLUDED

#include "atbm_hal.h"

#define ATBM_6365X_TX_HDR_FLAGS_SHIFT   0
#define ATBM_6365X_TX_MIXED			    (BIT(1))
#define ATBM_6365X_TX_MODE				(BIT(0)|ATBM_6365X_TX_MIXED)//mix,notht,greenfile
#define ATBM_6365X_TX_EOSP				(BIT(2))
#define ATBM_6365X_TX_WIDTH_40M			(BIT(3))
#define ATBM_6365X_TX_USE_FIXED_RATE	(BIT(4))
#define ATBM_6365X_TX_LONG_PREAMBLE		(BIT(5))
#define ATBM_6365X_TX_MORE			    (BIT(7))
#define ATBM_6365X_TX_CONFIRM		    (BIT(8))
#define ATBM_6365X_TX_AGGR_EN			(BIT(9))
#define ATBM_6365X_TX_NEED_SEQ			(BIT(10))
#define ATBM_6365X_TX_HT_LDPC			(BIT(11))
#define ATBM_6365X_TX_RATE_CONFIRM	    (BIT(12))
#define ATBM_6365X_TX_QOS	            (BIT(13))
/*he param*/
#define ATBM_6365X_HE_HTC					(BIT(14))
#define ATBM_6365X_HE_LTF_2X				(BIT(15))
#define ATBM_6365X_HE_LTF_4X				(BIT(16))
#define ATBM_6365X_HE_GI_16				    (BIT(17))
#define ATBM_6365X_HE_GI_32				    (BIT(18))
#define ATBM_6365X_HE_DCM_USED			    (BIT(19))
#define ATBM_6365X_HE_NORM_PAD8			    (BIT(20))
#define ATBM_6365X_HE_NORM_PAD16		    (BIT(21))
#define ATBM_6365X_HE_LDPC				    (BIT(22))
#define ATBM_6365X_HE_ER_106			    (BIT(23))
#define ATBM_6365X_HE_SMPDU				    (BIT(24))
#define ATBM_6365X_HE_SUPPORT_DCM	        (BIT(25))   //support DCM, LMAC can set DCM flag.
#define ATBM_6365X_HE_DOWN_TO_11B           (BIT(26))
#define ATBM_6365X_HE_80M      		        (BIT(27))
#define ATBM_6365X_HE_IF_ID(_ifid)          ((_ifid) << 30)

#define ATBM_HW_TX_WORD_VAL(_val, _mask, _shift) (((_val) & (_mask)) << (_shift))

#define ATBM_HW_TX_WORD1_ENC_SHIFT                 0
#define ATBM_HW_TX_WORD1_ENC_MASK                  0x1
#define ATBM_HW_TX_WORD1_CSUM_SHIFT                1
#define ATBM_HW_TX_WORD1_CSUM_MASK                 0x1
#define ATBM_HW_TX_WORD1_ICMP_SHIFT                2
#define ATBM_HW_TX_WORD1_ICMP_MASK                 0x1
#define ATBM_HW_TX_WORD1_UDP_CHK_INV_SHIFT         3
#define ATBM_HW_TX_WORD1_UDP_CHK_INV_MASK          0x1
#define ATBM_HW_TX_WORD1_CSUM_TXOFFSET_SHIFT       4
#define ATBM_HW_TX_WORD1_CSUM_TXOFFSET_MASK        0x1
#define ATBM_HW_TX_WORD1_TCP_CSUM_WR_OFFSET_SHIF   5
#define ATBM_HW_TX_WORD1_TCP_CSUM_WR_OFFSET_MASK   0x1F
#define ATBM_HW_TX_WORD1_TOE_SEG_ENABLE_SHIFT      10
#define ATBM_HW_TX_WORD1_TOE_SEG_ENABLE_MASK       0x01
#define ATBM_HW_TX_WORD1_TOE_CSUM_ENABLE_SHIFT     11
#define ATBM_HW_TX_WORD1_TOE_CSUM_ENABLE_MAKS      0x01
#define ATBM_HW_TX_WORD1_AID_SHIFT                 12
#define ATBM_HW_TX_WORD1_AID_MASK                  0x7F
#define ATBM_HW_TX_WORD1_TID_SHIFT                 19
#define ATBM_HW_TX_WORD1_TID_MASK                  0xF
#define ATBM_HW_TX_WORD1_TCP_HEAD_OFFSET_SHIF      23
#define ATBM_HW_TX_WORD1_TCP_HEAD_OFFSET_MASK      0x7F
#define ATBM_HW_TX_WORD1_TCP_SW_DUMMY              (BIT(30))
#define ATBM_HW_TX_WORD1_80211_H_SHIF              31
#define ATBM_HW_TX_WORD1_80211_H_MASK              0x01


#define ATBM_HW_TX_WORD1_TID(_tid) ATBM_HW_TX_WORD_VAL(_tid,ATBM_HW_TX_WORD1_TID_MASK,ATBM_HW_TX_WORD1_TID_SHIFT)
#define ATBM_HW_TX_WORD1_AID(_aid) ATBM_HW_TX_WORD_VAL(_aid,ATBM_HW_TX_WORD1_AID_MASK,ATBM_HW_TX_WORD1_AID_SHIFT)
#define ATBM_HW_TX_WORD1_ENC(_enc) ATBM_HW_TX_WORD_VAL(_enc,ATBM_HW_TX_WORD1_ENC_MASK,ATBM_HW_TX_WORD1_ENC_SHIFT)
#define ATBM_HW_TX_WORD1_CSUM(_csum) ATBM_HW_TX_WORD_VAL(_csum,ATBM_HW_TX_WORD1_CSUM_MASK,ATBM_HW_TX_WORD1_CSUM_SHIFT)
#define ATBM_HW_TX_WORD1_ICMP(_icmp) ATBM_HW_TX_WORD_VAL(_icmp,ATBM_HW_TX_WORD1_ICMP_MASK,ATBM_HW_TX_WORD1_ICMP_SHIFT)
#define ATBM_HW_TX_WORD1_UDP_CHK_INV(_udp_chk_inv) ATBM_HW_TX_WORD_VAL(_udp_chk_inv,ATBM_HW_TX_WORD1_UDP_CHK_INV_MASK,ATBM_HW_TX_WORD1_UDP_CHK_INV_SHIFT)
#define ATBM_HW_TX_WORD1_CSUM_TXOFFSET(_cumoff) ATBM_HW_TX_WORD_VAL(_csumoff,ATBM_HW_TX_WORD1_CSUM_TXOFFSET_MASK,ATBM_HW_TX_WORD1_CSUM_TXOFFSET_SHIFT)
#define ATBM_HW_TX_WORD1_80211_HEADER(_en) ATBM_HW_TX_WORD_VAL(_en,ATBM_HW_TX_WORD1_80211_H_MASK,ATBM_HW_TX_WORD1_80211_H_SHIF)
#define ATBM_HW_TX_WORD1_TSO_ENABLE(_en)   ATBM_HW_TX_WORD_VAL(_en,ATBM_HW_TX_WORD1_TOE_SEG_ENABLE_MASK,ATBM_HW_TX_WORD1_TOE_SEG_ENABLE_SHIFT)
#define ATBM_HW_TX_WORD1_TSO_CSUM(_en)     ATBM_HW_TX_WORD_VAL(_en,ATBM_HW_TX_WORD1_TOE_CSUM_ENABLE_MAKS,ATBM_HW_TX_WORD1_TOE_CSUM_ENABLE_SHIFT)
#define ATBM_HW_TX_WORD1_TCP_HEAD(_off)    ATBM_HW_TX_WORD_VAL(_off,ATBM_HW_TX_WORD1_TCP_HEAD_OFFSET_MASK,ATBM_HW_TX_WORD1_TCP_HEAD_OFFSET_SHIF)

#define ATBM_HW_TX_WORD2_CSUM_SHIF          0
#define ATBM_HW_TX_WORD2_CSUM_MASK          0xFF
#define ATBM_HW_TX_WORD2_MSS_SHIFT           8
#define ATBM_HW_TX_WORD2_MSS_MASK           0x7FF
#define ATBM_HW_TX_WORD2_SEQ_SHIFT           19
#define ATBM_HW_TX_WORD2_SEQ_MASK           0xFFF
#define ATBM_HW_TX_WORD2_CMD_SHIFT          31
#define ATBM_HW_TX_WORD2_CMD_MASK           0x01
	
#define ATBM_HW_TX_WORD2_CSUM(_csum) (((_csum) & ATBM_HW_TX_WORD2_CSUM_MASK) << ATBM_HW_TX_WORD2_CSUM_SHIF)
#define ATBM_HW_TX_WORD2_MSS(_mss)   (((_mss)  & ATBM_HW_TX_WORD2_MSS_MASK ) << ATBM_HW_TX_WORD2_MSS_SHIFT)
#define ATBM_HW_TX_WORD2_SEQ(_seq)   (((_seq)  & ATBM_HW_TX_WORD2_SEQ_MASK ) << ATBM_HW_TX_WORD2_SEQ_SHIFT)
#define ATBM_HW_TX_WORD2_CMD(_cmd)   (((_cmd)  & ATBM_HW_TX_WORD2_CMD_MASK ) << ATBM_HW_TX_WORD2_CMD_SHIFT)


struct wsm_hdr_tx_v0 {
	union{
		struct {
			atbm_uint16 total_len;
			atbm_uint16 mark;
			atbm_uint16 flag;
			atbm_uint8 reserved;
			atbm_uint8 checksum; 		
		}atbm_align common;//sdio used this ,when wsm usb also used this, in hwusb change to  usb_hdr
		 struct{
			atbm_uint32 flag;//hw flag
			atbm_uint16 usb_len;
			atbm_uint16 usb_id;
		}atbm_align usb_hdr;//usb used this
	}atbm_align u;
	struct hw_enc_hdr enc_hdr;
	atbm_uint16 len;
	atbm_uint16 id;
}atbm_align;//atbm_packed;

/* Note that ideology of wsm_tx struct is different against the rest of
 * WSM API. wsm_hdr is /not/ a caller-adapted struct to be used as an input
 * argument for WSM call, but a prepared bytestream to be sent to firmware.
 * It is filled partly in atbmwifi_tx, partly in low-level WSM code.
 * Please pay attention once again: ideology is different.
 *
 * Legend:
 * - [in]: atbmwifi_tx must fill this field.
 * - [wsm]: the field is filled by low-level WSM.
 */
struct wsm_tx_v0 {
	/* common WSM header */
	/* [in/wsm] */ struct wsm_hdr_tx_v0 hdr;

	/* Packet identifier that meant to be used in completion. */
	/* [in] */ atbm_uint32 packetID;

    /* [in] */ atbm_uint32 txRateSets;
	/* WSM_TRANSMIT_RATE_... */
	/* [in] */ atbm_uint8 maxTxRate;

	/* WSM_QUEUE_... */
	/* [in] */ atbm_uint8 queueId;

	/* True: another packet is pending on the host for transmission. */
	/* [wsm] */ atbm_uint8 more;

	/* Bit 0 = 0 - Start expiry time from first Tx attempt (default) */
	/* Bit 0 = 1 - Start expiry time from receipt of Tx Request */
	/* Bits 3:1  - PTA Priority */
	/* Bits 6:4  - Tx Rate Retry Policy */
	/* Bit 7 - Reserved */
	/* [in] */ atbm_uint8 flags;

	/* Should be 0. */
	/* [in] */ atbm_uint32 heTxParameters;

	/* The elapsed time in TUs, after the initial transmission */
	/* of an MSDU, after which further attempts to transmit */
	/* the MSDU shall be terminated. Overrides the global */
	/* dot11MaxTransmitMsduLifeTime setting [optional] */
	/* Device will set the default value if this is 0. */
	/* [wsm] */ atbm_uint32 expireTime;

	/* WSM_HT_TX_... */
	/* [in] */ atbm_uint32 htTxParameters;
}atbm_align;

struct wsm_hdr_tx_v2{
    /*word 0*/
    atbm_uint16 total_len; 
    atbm_uint8 mark;
	atbm_uint8 mac_mask_index  :7,
       interface_index :1;
    /*word 1*/
    atbm_uint32 hw_word1;
    /*word 2*/
    atbm_uint32 hw_word2;
}atbm_packed;

struct wsm_tx_v2 {
	struct wsm_hdr_tx_v2 hw_hdr;
	atbm_uint8 rate      :6,
       nss               :1,
       res0              :1;
	atbm_uint8 queue_id  :2,
       wsm_queue         :2,
       queue_generation  :4;
	atbm_uint16 id;
    atbm_uint32 flags;
    atbm_uint8 item_id;
    atbm_uint8 item_generation;
}atbm_packed;


#define ATBM_TX_ENCAP_FLAG_NEED_CONFIRM ATBM_BIT(0)
#define ATBM_TX_ENCAP_FLAG_PS_POLL_RESP ATBM_BIT(1)
#define ATBM_TX_ENCAP_FLAG_MORE_DATA ATBM_BIT(2)
//ATBM_IEEE80211_TX_CTL_PS_POLL_RESP

#define ATBM_INVALID_REBUILD_PATTERN_INDEX 0xff

struct atbm_dev_ops{
	int align_size;
	int hw_hdr_size;
	ATBM_BOOL hdr_rollback;
	void (*process_rx)(struct atbmwifi_common *hw_priv, struct atbm_buff *skb);
	int (*build_sw_hdr)(struct atbmwifi_common *hw_priv, struct atbmwifi_vif *priv, struct atbmwifi_txinfo *t);
	void (*build_hw_hdr)(struct atbmwifi_common *hw_priv, struct tx_encap *encap);
	void (*update_packetID)(struct atbmwifi_common *hw_priv, void *wsm, atbm_uint32 packetID);
	atbm_uint32 (*get_packetID)(struct atbmwifi_common *hw_priv, void *wsm);
};

static __INLINE void atbm_dev_process_rx(struct atbmwifi_common *hw_priv, struct atbm_buff *skb){
	if(hw_priv->hal_ops && hw_priv->hal_ops->process_rx){
		hw_priv->hal_ops->process_rx(hw_priv, skb);
	}
}

static __INLINE int atbm_dev_build_sw_hdr(struct atbmwifi_common *hw_priv, struct atbmwifi_vif *priv, struct atbmwifi_txinfo *t){
	if(hw_priv->hal_ops && hw_priv->hal_ops->build_sw_hdr){
		return hw_priv->hal_ops->build_sw_hdr(hw_priv, priv, t);
	}
	return -1;
}

static __INLINE void atbm_dev_build_hw_hdr(struct atbmwifi_common *hw_priv, struct tx_encap *encap){
	if(hw_priv->hal_ops && hw_priv->hal_ops->build_hw_hdr){
		hw_priv->hal_ops->build_hw_hdr(hw_priv, encap);
	}
}

static __INLINE ATBM_BOOL atbm_dev_rebuild_support(struct atbmwifi_common *hw_priv){
#if ATBM_HW_SUPPORT_REBUILD
	if(hw_priv->chip_priv && (hw_priv->chip_priv->caps & ATBM_DEV_CAP__SUPPORT_REBUILD)){
		return ATBM_TRUE;
	}
#endif
	return ATBM_FALSE;
}

static __INLINE atbm_uint32 atbm_dev_update_packetID(struct atbmwifi_common *hw_priv, void *wsm, atbm_uint32 packetID){
	if(hw_priv->hal_ops && hw_priv->hal_ops->update_packetID){
		hw_priv->hal_ops->update_packetID(hw_priv, wsm, packetID);
	}
	return packetID;
}

static __INLINE atbm_uint32 atbm_dev_get_packetID(struct atbmwifi_common *hw_priv, void *wsm){
	if(hw_priv->hal_ops && hw_priv->hal_ops->get_packetID){
		return hw_priv->hal_ops->get_packetID(hw_priv, wsm);
	}
	return 0;
}

static __INLINE atbm_uint32 atbm_dev_get_alignsize(struct atbmwifi_common *hw_priv){
	return hw_priv->hal_ops ? hw_priv->hal_ops->align_size : 0;
}


static __INLINE atbm_uint32 atbm_dev_get_hwhdr_len(struct atbmwifi_common *hw_priv){
	return hw_priv->hal_ops ? hw_priv->hal_ops->hw_hdr_size : 0;
}

void atbmwifi_cal_rebuild_pattern_index(struct atbmwifi_vif *priv, struct atbmwifi_sta_priv *sta_priv);

void atbm_init_chip_priv(struct atbmwifi_common *hw_priv);
void atbm_hw_load_rebuild_pattern(struct atbmwifi_common *hw_priv);

#endif /* ATBMWIFI__WSM_H_INCLUDED */
