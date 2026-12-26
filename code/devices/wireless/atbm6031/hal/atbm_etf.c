/**************************************************************************************************************
 * altobeam RTOS wifi hmac source code 
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/

#include "atbm_hal.h"
#include "atbm_etf.h"
#include "atbm_os_timer.h"

struct rxstatus{
	atbm_uint32 GainImb;
	atbm_uint32 PhaseImb;
	atbm_uint32 Cfo;
	atbm_uint32 evm;
	atbm_uint32  RSSI;
	atbm_uint32 probcnt;
};

struct rxstatus_signed{
	atbm_uint8 valid;
	atbm_int32 GainImb;
	atbm_int32 PhaseImb;
	atbm_int32 Cfo;
	atbm_int32 txevm;
	atbm_int32 evm;
	atbm_int32  RxRSSI;
	atbm_int32  TxRSSI;
	atbm_uint16 dcxo;
	atbm_int32 result;
};
static struct rxstatus_signed gRxs_s;
struct test_threshold gthreshold_param;


static atbm_uint8 CodeStart = 0;
static atbm_uint8 CodeEnd = 0;

static atbm_uint8 ucWriteEfuseFlag = 0;

int Atbm_Test_Success = 0;

int atbm_test_rx_cnt = 0;
int txevm_total = 0;
int g_ProductTestGlobal = 0;


#define DCXO_CODE_MINI		0//24//0
#define DCXO_CODE_MAX		127//38//63
#define TARGET_FREQOFFSET_HZ  (7000)
struct efuse_headr efuse_data_etf;


static atbm_uint8 ETF_bStartTx = 0;
static atbm_uint8 ETF_bStartRx = 0;
extern struct atbmwifi_common g_hw_prv;
extern atbm_int32 atbm_wifi_set_rate_txpower_mode(atbm_int32 txpower_idx);
extern int wsm_efuse_change_data_cmd(struct atbmwifi_common *hw_priv, const struct efuse_headr *arg,int if_id);
extern int wsm_start_tx_v2(struct atbmwifi_common *hw_priv, struct atbmwifi_vif *priv );
extern void frame_hexdump(char *prefix, atbm_uint8 *data, atbm_uint8 len);
extern int atbmwifi_channel_is_valid(int channel);

int atbm_etf_test_is_start(void)
{
	return (ETF_bStartTx+ETF_bStartRx);
}
int atbm_etf_start_rx(int channel ,int is_40M)
{
	int ret = -1;
	char cmd[32];
	atbm_uint8 ucDbgPrintOpenFlag = 1;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	atbm_uint8 if_id;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}

		if(ETF_bStartTx || ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "Error! already ETF_bStartRx/ETF_bStartTx, please stop first!\n");
			return 0;
		}

		//./iwpriv wlan0 fwdbg 1
	    wsm_write_mib(hw_priv, WSM_MIB_ID_DBG_PRINT_TO_HOST,
							&ucDbgPrintOpenFlag, sizeof(ucDbgPrintOpenFlag), priv->if_id);

		wifi_printk(WIFI_ALWAYS, "is_40M:%d\n", is_40M);
		if((is_40M != 0) && (is_40M != 1)){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M or 20M\n");
			return -ATBM_EINVAL;
		}
		
		if(!atbmwifi_channel_is_valid(channel)){
			wifi_printk(WIFI_DBG_ERROR, "invalid channel :%d!\n",channel);
			return -ATBM_EINVAL;
		}

		if((is_40M == 1 )&& ((channel == 1)||(channel > 11))){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate\n");
			return -ATBM_EINVAL;
		}
		if((is_40M == 1 )&&
			(hw_priv->chip_version == ARES_6012B ||
				(hw_priv->chip_version == ASMLITE && 
				(hw_priv->chip_flag == 1 || hw_priv->chip_flag == 2))) ){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,current chip is not support HT40!!\n");
		
			return -ATBM_EINVAL;
		}

		
		if (priv != ATBM_NULL)
		{
			ETF_bStartRx = 1;
			atbm_memset(cmd, 0, sizeof(32));
			sprintf(cmd,"monitor 1 %d %d ",channel ,is_40M);
			wifi_printk(WIFI_ALWAYS, "CMD:%s\n", cmd);
			ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,cmd, strlen(cmd), priv->if_id);
		}
		break;
	}
	return ret;
}

#define RX_STATUS_ADDR	(0x161001d8)
int atbm_etf_stop_rx(void)
{

	int ret = -1;
	char cmd[20] = "monitor 0 1 1 ";
	atbm_uint8 ucDbgPrintOpenFlag = 0;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	atbm_uint32 rx_status[3] = {0,0,0};
	atbm_uint8 if_id;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}

		if(0 == ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "please start start_rx first,then stop_rx\n");
			return -ATBM_EINVAL;
		}
		ret = wsm_read_shmem(hw_priv,(atbm_uint32)RX_STATUS_ADDR,rx_status,sizeof(rx_status));
		if(ret != 0){
			wifi_printk(WIFI_DBG_ERROR, "read shmem err! \n");
			return -1;
		}
		wifi_printk(WIFI_ALWAYS,"\nrxSuccess:%d, FcsErr:%d, PlcpErr:%d\n",rx_status[0]-rx_status[1],rx_status[1],rx_status[2]);
		ETF_bStartRx = 0;
		
		wifi_printk(WIFI_ALWAYS, "CMD:%s\n", cmd);
		ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,cmd, strlen(cmd), priv->if_id);

		
		//./iwpriv wlan0 fwdbg 0
	    wsm_write_mib(hw_priv, WSM_MIB_ID_DBG_PRINT_TO_HOST,
							&ucDbgPrintOpenFlag, sizeof(ucDbgPrintOpenFlag), priv->if_id);
		break;
	}
	return ret;
}

int atbm_etf_stop_rx_cert(void)
{

	int ret = -1;
	char cmd[20] = "monitor 0 1 1 ";
	atbm_uint8 ucDbgPrintOpenFlag = 0;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	int low_power = 0;
	atbm_uint8 if_id;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){

		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}

		if(0 == ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "please start start_rx first,then stop_rx\n");
			return -ATBM_EINVAL;
		}

		ETF_bStartRx = 0;


		
	
		wifi_printk(WIFI_ALWAYS, "CMD:%s\n", cmd);
		ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,cmd, strlen(cmd), priv->if_id);
		
		wsm_set_rf_low_power(hw_priv, (atbm_uint8 *)&low_power, sizeof(low_power));//
		memset(cmd, 0, sizeof(cmd));
		sprintf(cmd, "digital_vol,%d ", low_power);
		
		if (priv != NULL)
		{
			wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,cmd, 13, priv->if_id);
			
		}
		
		//./iwpriv wlan0 fwdbg 0
	    wsm_write_mib(hw_priv, WSM_MIB_ID_DBG_PRINT_TO_HOST,
							&ucDbgPrintOpenFlag, sizeof(ucDbgPrintOpenFlag), priv->if_id);
		break;
	}
	return ret;
}

//#define RX_STATUS_ADDR	(0x161001d8)
#define CHIP_VERSION_REG 0x0acc017c //chip version reg address
atbm_uint32 GetChipVersion(struct atbmwifi_common *hw_priv)
{	

	atbm_uint32 uiRegData;
	atbm_direct_read_reg_32(hw_priv, CHIP_VERSION_REG, &uiRegData);
	//hw_priv->sbus_ops->sbus_read_sync(hw_priv->sbus_priv,CHIP_VERSION_REG,&uiRegData,4);	
	
	return (uiRegData & 0xff);

}
/*
func name: atbm_etf_get_rx_statistic
func:
	再进行start rx的时候调用该函数获取收包的正确数和收包的错误数
param:
	rxSuc : atbm_uint32 类型数据地址
	rxErr : atbm_uint32 类型数据地址

*/

int atbm_etf_get_rx_statistic(atbm_uint32 *rxSuc,atbm_uint32 *rxErr)
{
	int ret = 0;
	atbm_uint32 rx_status[3] = {0,0,0};
	atbm_uint32 rxSuccess = 0,rxError = 0;
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	
	if(ETF_bStartRx == 0){
		wifi_printk(WIFI_DBG_ERROR,"%s:start rx not running\n",__func__);
		ret = -EOPNOTSUPP;
		goto exit;
	}
	
	ret = wsm_read_shmem(hw_priv,(atbm_uint32)RX_STATUS_ADDR,rx_status,sizeof(rx_status));

	if(ret != 0){
		ret = -EINVAL;
		goto exit;
	}

	rxSuccess = rx_status[0]-rx_status[1];
	rxError = rx_status[1]+rx_status[2];
	*rxSuc = rxSuccess;
	*rxErr = rxError;
	//wifi_printk(WIFI_DBG_ERROR,"%s:rxSuccess[%d] rxError[%d] \n",__func__,rxSuccess,rxError);
	
exit:
	return ret;
}
/*
func name: atbm_etf_start_rx_cert
func:
	添加过认证功能需要的low_power模式
param:
	rx_param->channel 信道2.4G: 1~14 5G:36~165
	rx_param->channel_type 信道类型HT20(0)or HT40(1)
	rx_param->precomp_sel low_power mode , 0 or 1

*/


int atbm_etf_start_rx_cert(etf_req_t *rx_param)
{
	int ret = -1;
	char cmd[32];
	char low_power_cmd[20] = {0};
	atbm_uint8 ucDbgPrintOpenFlag = 1;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	atbm_uint8 if_id = 0;
	int channel ,is_40M,low_power = 0;
	atbm_uint32 chipversion = 0;
	atbm_uint32 chanMin = 0;
	atbm_uint32 chanMax = 14;


	channel = rx_param->channel;
	is_40M = rx_param->channel_type;
	low_power = rx_param->precomp_sel;
	chipversion	= GetChipVersion(hw_priv);
	chipversion &= 0xffff;

	if((chipversion >= 0xA1) && (chipversion <= 0xA3))
		chanMax = 165;//5G max channel num
		
	if((channel <= chanMin) || (channel > chanMax)){
		wifi_printk(WIFI_DBG_ERROR,"invalid channel!channel(%d)\n",channel);
		return -EINVAL;
	}
	
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}

		if(ETF_bStartTx || ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "Error! already ETF_bStartRx/ETF_bStartTx, please stop first!\n");
			return 0;
		}

		//./iwpriv wlan0 fwdbg 1
	//    wsm_write_mib(hw_priv, WSM_MIB_ID_DBG_PRINT_TO_HOST,
	//						&ucDbgPrintOpenFlag, sizeof(ucDbgPrintOpenFlag), priv->if_id);

		wifi_printk(WIFI_ALWAYS, "is_40M:%d\n", is_40M);
		if((is_40M != 0) && (is_40M != 1)){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M or 20M\n");
			return -ATBM_EINVAL;
		}
		
		if(channel <= 0 || channel > 165){
			wifi_printk(WIFI_DBG_ERROR, "invalid channel!\n");
			return -ATBM_EINVAL;
		}

		if((is_40M == 1 )&& ((channel == 1)||(channel > 11))){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate\n");
			return -ATBM_EINVAL;
		}
		if((is_40M == 1 )&&
			(hw_priv->chip_version == ARES_6012B ||
				(hw_priv->chip_version == ASMLITE && 
				(hw_priv->chip_flag == 1 || hw_priv->chip_flag == 2))) ){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,current chip is not support HT40!!\n");
		
			return -ATBM_EINVAL;
		}

		wsm_set_rf_low_power(hw_priv, (atbm_uint8 *)&low_power, sizeof(low_power));
		sprintf(low_power_cmd, "digital_vol %d", low_power);
	
	
		if (priv != NULL)
		{
			wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,low_power_cmd, 13, priv->if_id);
			
		}
		
		if (priv != ATBM_NULL)
		{
			ETF_bStartRx = 1;
			atbm_memset(cmd, 0, sizeof(32));
			sprintf(cmd,"monitor 1 %d %d ",channel ,is_40M);
			wifi_printk(WIFI_ALWAYS, "CMD:%s\n", cmd);
			ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,cmd, strlen(cmd), priv->if_id);
		}
		break;
	}
	return ret;
}

/*
func name: atbm_etf_start_tx_cert
func:
	添加过认证功能需要的low_power模式
param:
	rx_param->channel 信道2.4G: 1~14 5G:36~165
	tx_param->rate  发包速率,再原本的速率上乘10，比如发11b 11M的包该参数为110
	tx_param->len  发包长度
	rx_param->channel_type 信道类型HT20(0)or HT40(1)
	tx_param->greedfiled 不同的前导码，一般都是0
	rx_param->precomp_sel 过认证需要的一些参数
			FCC  : 4
			SRRC : 1
			CE   : 3
			other: 0

*/

int atbm_etf_start_tx_cert(etf_req_t *tx_param)
{
	int ret = -1;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int if_id = 0;
	int rate,len;
	int channel,rate_value,is_40M,greedfiled;
	unsigned char precomp_sel = 0;
	char certification_cmd[20] = "set_cert ";
	atbm_uint32 chipversion = 0;
	atbm_uint32 chanMin = 0;
	atbm_uint32 chanMax = 14;
	channel = tx_param->channel;
	rate_value = tx_param->rate;
	len = tx_param->len;
	is_40M = tx_param->channel_type;
	greedfiled = tx_param->greedfiled;
	precomp_sel = tx_param->precomp_sel;

	
	chipversion	= GetChipVersion(hw_priv);
	chipversion &= 0xffff;


	if((chipversion >= 0xA1) && (chipversion <= 0xA3))
		chanMax = 165;//5G max channel num
		
	if((channel <= chanMin) || (channel > chanMax)){
		wifi_printk(WIFI_DBG_ERROR,"invalid channel!channel(%d)\n",channel);
		return -EINVAL;
	}
	atbm_for_each_vif(&g_hw_prv,priv,if_id){		
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}

		if(ETF_bStartTx || ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "Error! already ETF_bStartRx/ETF_bStartTx, please stop first!\n");
			return 0;
		}

		//printk("is_40M = %d\n", is_40M);
		if((is_40M < 0) || (is_40M > 2)){
				wifi_printk(WIFI_DBG_ERROR, "invalid 40M or 20M %d\n",is_40M);
				return -ATBM_EINVAL;
		}

		if((greedfiled != 0) && (greedfiled != 1)){
				wifi_printk(WIFI_DBG_ERROR, "invalid greedfiled %d\n",greedfiled);
				return -ATBM_EINVAL;
		}
		
		//check channel
		if(channel <= 0 || channel > 165){
			wifi_printk(WIFI_DBG_ERROR, "invalid channel!\n");
			return -ATBM_EINVAL;
		}

		//check rate 
		switch(rate_value){
			case 10: rate = WSM_TRANSMIT_RATE_1;
			break;
			case 20: rate = WSM_TRANSMIT_RATE_2;
			break;
			case 55: rate = WSM_TRANSMIT_RATE_5;
			break;
			case 110: rate = WSM_TRANSMIT_RATE_11;
			break;
			case 60: rate = WSM_TRANSMIT_RATE_6;
			break;
			case 90: rate = WSM_TRANSMIT_RATE_9;
			break;
			case 120: rate = WSM_TRANSMIT_RATE_12;
			break;
			case 180: rate = WSM_TRANSMIT_RATE_18;
			break;
			case 240: rate = WSM_TRANSMIT_RATE_24;
			break;
			case 360: rate = WSM_TRANSMIT_RATE_36;
			break;
			case 480: rate = WSM_TRANSMIT_RATE_48;
			break;
			case 540: rate = WSM_TRANSMIT_RATE_54;
			break;
			case 65: rate = WSM_TRANSMIT_RATE_HT_6;
			break;
			case 130: rate = WSM_TRANSMIT_RATE_HT_13;
			break;
			case 195: rate = WSM_TRANSMIT_RATE_HT_19;
			break;
			case 260: rate = WSM_TRANSMIT_RATE_HT_26;
			break;
			case 390: rate = WSM_TRANSMIT_RATE_HT_39;
			break;
			case 520: rate = WSM_TRANSMIT_RATE_HT_52;
			break;
			case 585: rate = WSM_TRANSMIT_RATE_HT_58;
			break;
			case 650: rate = WSM_TRANSMIT_RATE_HT_65;
			break;
			default:
				wifi_printk(WIFI_DBG_ERROR, "invalid rate!\n");
				return -ATBM_EINVAL;			
		}

		if((is_40M == 1 )&& (rate < WSM_TRANSMIT_RATE_HT_6)){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate\n");
			return -ATBM_EINVAL;
		}	


		if((is_40M == 1 ) && (channel < 36) && ((channel < 3)||(channel > 11))){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,channel value range:3~14\n");
			return -EINVAL;
		}
		else if((is_40M == 2 ) && (channel < 36) && ((channel < 1)||(channel > 11))){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,channel value range:1~11\n");
			return -EINVAL;
		}
		else if((is_40M >= 1 ) && (channel >= 36) && ((channel < 38)||(channel > 161))){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,channel value range:40~161\n");
			return -EINVAL;
		}

		

		if((is_40M >= 1 )&&
			(hw_priv->chip_version == ARES_6012B || 
				(hw_priv->chip_version == ASMLITE && 
				(hw_priv->chip_flag == 1 || hw_priv->chip_flag == 2))) ){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,current chip is not support HT40!!\n");
			return -ATBM_EINVAL;

		}
/*	
		if(is_40M == 1){
			is_40M = ATBM_NL80211_CHAN_HT40PLUS;//
			channel -= 2;
		}
*/
#if 0
		if((rate <= WSM_TRANSMIT_RATE_11)&&(len == 0)){


			len = 1000;
			is_40M = 0;//only 20M

			hw_priv->etf_channel = channel;
			hw_priv->etf_channel_type = is_40M;
			hw_priv->etf_rate = rate;
			hw_priv->etf_len = len; 
			hw_priv->etf_greedfiled = greedfiled;
			
			ETF_bStartTx = 1;

			if((chipversion == 0x49) || (chipversion == 0x4A) ||
				((chipversion >= 0xA0) && (chipversion <= 0xA3)))
			{
				if(((tx_param->precomp_sel == 1) ||  (tx_param->precomp_sel == 2))/* && (channel == 13)*/){
					wifi_printk(WIFI_ALWAYS,"----SRRC--DSSS--\n");
					hw_priv->etf_rate = WSM_TRANSMIT_RATE_1;//fixed 1M rate
					hw_priv->etf_len = 65535; //fixed packet length
					if(chipversion == 0x49){
						sprintf(certification_cmd,"set_cert,%d ",tx_param->precomp_sel);
						(wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,
							certification_cmd, sizeof(certification_cmd), priv->if_id));
					}
					else{
						(wsm_write_mib(hw_priv, WSM_MIB_ID_SET_PRE_COMPENSATION,
						&precomp_sel, sizeof(precomp_sel), priv->if_id));
					}
				}
			}
			hw_priv->etf_rate = 5;
			wsm_start_tx(hw_priv, priv);
			ret = 0;
			break;
		}else
#endif
		{
			//check len
			if(len < 200 || len > 1024){
				wifi_printk(WIFI_ALWAYS,"len:%d\n", len);
				wifi_printk(WIFI_ALWAYS,"invalid len!\n");
				
				return -EINVAL;
			}
			if(is_40M == 1)
			{
				if((is_40M == 1 ) && (((channel >= 3) && (channel <= 11))  || ((channel >= 38) && (channel <= 159)))){
					channel += 2;
				}
				is_40M = ATBM_NL80211_CHAN_HT40MINUS;//center freq=prim chan freq - 10M
			}
			else if(is_40M == 2)
				is_40M = ATBM_NL80211_CHAN_HT40PLUS;//center freq=prim chan freq + 10M
			//wifi_printk(WIFI_ALWAYS, "ATBM_NL80211_CHAN_HT40PLUS:%d\n", ATBM_NL80211_CHAN_HT40PLUS);

			//printk("%d, %d, %d, %d\n", channel, rate, len, is_40M);
			hw_priv->etf_channel = channel;
			hw_priv->etf_channel_type = is_40M;
			hw_priv->etf_rate = rate;
			hw_priv->etf_len = len; 
			hw_priv->etf_greedfiled = greedfiled;
			
			ETF_bStartTx = 1;
			if((chipversion == 0x49) || (chipversion == 0x4A) ||
			((chipversion >= 0xA0) && (chipversion <= 0xA3)))
			{
				if(((tx_param->precomp_sel == 1) ||  (tx_param->precomp_sel == 2)) && (rate <= WSM_TRANSMIT_RATE_11)){
					wifi_printk(WIFI_ALWAYS, "----SRRC--DSSS--\n");							
					
				}
				else if(((tx_param->precomp_sel == 1) || (tx_param->precomp_sel == 2)) && (rate >= WSM_TRANSMIT_RATE_6)){
					wifi_printk(WIFI_ALWAYS, "----SRRC----\n");
									
				}
				else if(tx_param->precomp_sel == 3){//CE
					if(rate > WSM_TRANSMIT_RATE_11){//ofdm
						if((is_40M == 0)/* && ((channel == 1) || (channel == 13))*/){
							if((channel < 7) || ((channel >= 36) && (channel < 116)))
								precomp_sel = 3;
							else 
								precomp_sel = 4;
						}
						else if((is_40M >= 1)/* && ((channel == 5) || (channel == 13))*/){
							if((channel < 9) || ((channel >= 36) && (channel < 118)))
								precomp_sel = 3;
							else 
								precomp_sel = 4;
						}
						//else
							//precomp_sel = 0;
					}
					else{//dsss
						//if((channel == 1) || (channel == 13))
							precomp_sel = 5;
						//else
							//precomp_sel = 0;
					}
				}
				else if(tx_param->precomp_sel == 4){//FCC
					if(rate > WSM_TRANSMIT_RATE_11){//ofdm
						if((is_40M == 0)/* && ((channel == 1) || (channel == 11))*/){
							if((channel < 7) || ((channel >= 36) && (channel < 116)))
								precomp_sel = 3;
							else 
								precomp_sel = 4;
						}
						else if((is_40M >= 1)/* && ((channel == 5) || (channel == 11))*/){
							if((channel < 9) || ((channel >= 36) && (channel < 118)))
								precomp_sel = 3;
							else 
								precomp_sel = 4;
						}
						//else
							//precomp_sel = 0;
					}
					else{//dsss
						//if((channel == 1) || (channel == 11))
							precomp_sel = 5;
						//else
							//precomp_sel = 0;
					}
				}
				if(chipversion == 0x49){
					sprintf(certification_cmd,"set_cert,%d ",precomp_sel);
					(wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,
						certification_cmd, sizeof(certification_cmd), priv->if_id));
				}
				else{
					(wsm_write_mib(hw_priv, WSM_MIB_ID_SET_PRE_COMPENSATION,
					&precomp_sel, sizeof(precomp_sel), priv->if_id));
				}
				
			}

			
			wsm_start_tx(hw_priv, priv);
			ret = 0;
			break;
		}
	}
exit:	
	return ret;
}

/*
printk("need to input parameters\n");
printk("e.g: ./iwpriv wlan0 start_tx channel,rate,len,is_40M,greedfiled\n");
printk("e.g: ./iwpriv wlan0 start_tx 1,1,300,1\n");

case 10: rate = WSM_TRANSMIT_RATE_1;
break;
case 20: rate = WSM_TRANSMIT_RATE_2;
break;
case 55: rate = WSM_TRANSMIT_RATE_5;
break;
case 110: rate = WSM_TRANSMIT_RATE_11;
break;
case 60: rate = WSM_TRANSMIT_RATE_6;
break;
case 90: rate = WSM_TRANSMIT_RATE_9;
break;
case 120: rate = WSM_TRANSMIT_RATE_12;
break;
case 180: rate = WSM_TRANSMIT_RATE_18;
break;
case 240: rate = WSM_TRANSMIT_RATE_24;
break;
case 360: rate = WSM_TRANSMIT_RATE_36;
break;
case 480: rate = WSM_TRANSMIT_RATE_48;
break;
case 540: rate = WSM_TRANSMIT_RATE_54;
break;
case 65: rate = WSM_TRANSMIT_RATE_HT_6;
break;
case 130: rate = WSM_TRANSMIT_RATE_HT_13;
break;
case 195: rate = WSM_TRANSMIT_RATE_HT_19;
break;
case 260: rate = WSM_TRANSMIT_RATE_HT_26;
break;
case 390: rate = WSM_TRANSMIT_RATE_HT_39;
break;
case 520: rate = WSM_TRANSMIT_RATE_HT_52;
break;
case 585: rate = WSM_TRANSMIT_RATE_HT_58;
break;
case 650: rate = WSM_TRANSMIT_RATE_HT_65;
*/
int atbm_etf_start_tx(int channel,int rate_value,int is_40M, int greedfiled)
{
	int ret = -1;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	int if_id;
	int rate;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){		
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}

		if(ETF_bStartTx || ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "Error! already ETF_bStartRx/ETF_bStartTx, please stop first!\n");
			return 0;
		}

		//printk("is_40M = %d\n", is_40M);
		if((is_40M != 0) && (is_40M != 1)){
				wifi_printk(WIFI_DBG_ERROR, "invalid 40M or 20M %d\n",is_40M);
				return -ATBM_EINVAL;
		}

		if((greedfiled != 0) && (greedfiled != 1)){
				wifi_printk(WIFI_DBG_ERROR, "invalid greedfiled %d\n",greedfiled);
				return -ATBM_EINVAL;
		}
		
		if(!atbmwifi_channel_is_valid(channel)){
			wifi_printk(WIFI_DBG_ERROR, "invalid channel :%d!\n",channel);
			return -ATBM_EINVAL;
		}

		//check rate 
		switch(rate_value){
			case 10: rate = WSM_TRANSMIT_RATE_1;
			break;
			case 20: rate = WSM_TRANSMIT_RATE_2;
			break;
			case 55: rate = WSM_TRANSMIT_RATE_5;
			break;
			case 110: rate = WSM_TRANSMIT_RATE_11;
			break;
			case 60: rate = WSM_TRANSMIT_RATE_6;
			break;
			case 90: rate = WSM_TRANSMIT_RATE_9;
			break;
			case 120: rate = WSM_TRANSMIT_RATE_12;
			break;
			case 180: rate = WSM_TRANSMIT_RATE_18;
			break;
			case 240: rate = WSM_TRANSMIT_RATE_24;
			break;
			case 360: rate = WSM_TRANSMIT_RATE_36;
			break;
			case 480: rate = WSM_TRANSMIT_RATE_48;
			break;
			case 540: rate = WSM_TRANSMIT_RATE_54;
			break;
			case 65: rate = WSM_TRANSMIT_RATE_HT_6;
			break;
			case 130: rate = WSM_TRANSMIT_RATE_HT_13;
			break;
			case 195: rate = WSM_TRANSMIT_RATE_HT_19;
			break;
			case 260: rate = WSM_TRANSMIT_RATE_HT_26;
			break;
			case 390: rate = WSM_TRANSMIT_RATE_HT_39;
			break;
			case 520: rate = WSM_TRANSMIT_RATE_HT_52;
			break;
			case 585: rate = WSM_TRANSMIT_RATE_HT_58;
			break;
			case 650: rate = WSM_TRANSMIT_RATE_HT_65;
			break;
			default:
				wifi_printk(WIFI_DBG_ERROR, "invalid rate!\n");
				return -ATBM_EINVAL;			
		}

		if((is_40M == 1 )&& (rate < WSM_TRANSMIT_RATE_HT_6)){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate\n");
			return -ATBM_EINVAL;
		}	
		if((is_40M == 1 )&& ((channel < 3)||(channel > 11))){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate,channel value range:3~11\n");
			return -ATBM_EINVAL;
		}
		if((is_40M >= 1 )&&
			(hw_priv->chip_version == ARES_6012B || 
				(hw_priv->chip_version == ASMLITE && 
				(hw_priv->chip_flag == 1 || hw_priv->chip_flag == 2))) ){
			wifi_printk(WIFI_DBG_ERROR,"invalid 40M rate,current chip is not support HT40!!\n");
			return -ATBM_EINVAL;

		}
	
		if(is_40M == 1){
			is_40M = ATBM_NL80211_CHAN_HT40PLUS;//
			channel -= 2;
		}

		wifi_printk(WIFI_ALWAYS, "ATBM_NL80211_CHAN_HT40PLUS:%d\n", ATBM_NL80211_CHAN_HT40PLUS);

		//printk("%d, %d, %d, %d\n", channel, rate, len, is_40M);
		hw_priv->etf_channel = channel;
		hw_priv->etf_channel_type = is_40M;
		hw_priv->etf_rate = rate;
		hw_priv->etf_len = 1000; 
		hw_priv->etf_greedfiled = greedfiled;
		
		ETF_bStartTx = 1;
		wsm_start_tx(hw_priv, priv);
		ret = 0;
		break;
	}
	return ret;
}

int atbm_etf_stop_tx(void)
{
	int ret = -1;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	atbm_uint8 if_id;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}
		if(0 == ETF_bStartTx){
			wifi_printk(WIFI_DBG_ERROR, "please start start_tx first,then stop_tx\n");
			return -ATBM_EINVAL;
		}
		wsm_stop_tx(hw_priv,priv);
		ETF_bStartTx = 0;
		ret = 0;
		break;
	}
	return ret;
}

int atbm_etf_start_tx_single_tone(int channel,int rate_value,int is_40M, int greedfiled)
{
	int ret = 0;
	int rate;
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	atbm_uint8 if_id;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
	//		continue;
	//	}
		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		if(priv->iftype != ATBM_NL80211_IFTYPE_STATION){
			wifi_printk(WIFI_DBG_ERROR, "(tx)iftype is not station mode, try next!\n");
			continue;
		}
		if(ETF_bStartTx || ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "Error! already ETF_bStartRx/ETF_bStartTx, please stop first!\n");
			return 0;
		}

		//printk("is_40M = %d\n", is_40M);
		if((is_40M != 0) && (is_40M != 1)){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M or 20M %d\n",is_40M);
			return -ATBM_EINVAL;
		}

		if((greedfiled != 0) && (greedfiled != 1)){
			wifi_printk(WIFI_DBG_ERROR, "invalid greedfiled %d\n",greedfiled);
			return -ATBM_EINVAL;
		}
		
		if(!atbmwifi_channel_is_valid(channel)){
			wifi_printk(WIFI_DBG_ERROR, "invalid channel :%d!\n",channel);
			return -ATBM_EINVAL;
		}

		//check rate 
		switch(rate_value){
			case 65: rate = 4;
				break;
			default:
				wifi_printk(WIFI_DBG_ERROR, "invalid rate! %d\n", rate_value);
				return -ATBM_EINVAL;			
		}

		if((is_40M == 1 )&& (rate < WSM_TRANSMIT_RATE_HT_6) && rate != 4){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate\n");
			return -ATBM_EINVAL;
		}	
		if((is_40M == 1 )&& ((channel < 3)||(channel > 11))){
			wifi_printk(WIFI_DBG_ERROR, "invalid 40M rate,channel value range:3~11\n");
			return -ATBM_EINVAL;
		}

		if(is_40M == 1){
			is_40M = ATBM_NL80211_CHAN_HT40PLUS;//
			channel -= 2;
		}

		wifi_printk(WIFI_ALWAYS, "ATBM_NL80211_CHAN_HT40PLUS:%d\n", ATBM_NL80211_CHAN_HT40PLUS);

		//printk("%d, %d, %d, %d\n", channel, rate, len, is_40M);
		hw_priv->etf_channel = channel;
		hw_priv->etf_channel_type = is_40M;
		hw_priv->etf_rate = rate;
		hw_priv->etf_len = 300; //the length must be < 300
		hw_priv->etf_greedfiled = greedfiled;
		
		ETF_bStartTx = 1;
		wsm_start_tx(hw_priv, priv);
	}
	return ret;
}
#if 0

extern atbm_int32 atbm_wifi_set_adptive(atbm_uint32 value);

void wifi_test_prepare()
{
	atbm_wifi_off(ATBM_WIFI_AP_MODE);
    //waiting for ap off
    while(atbm_wifi_get_if_status(ATBM_WIFI_AP_MODE) != 0){ //ATBM_WIFI_IFACE_OFF
        tx_thread_sleep(10);
    }
    
    
	atbm_wifi_off(ATBM_WIFI_STA_MODE);
    //waiting for station off
    while(atbm_wifi_get_if_status(ATBM_WIFI_STA_MODE) != 0){ //ATBM_WIFI_IFACE_OFF
        tx_thread_sleep(10);
    }

    
	atbm_wifi_on(ATBM_WIFI_STA_MODE);
    //waiting for station on
    while(atbm_wifi_get_if_status(ATBM_WIFI_STA_MODE) != 1){ //ATBM_WIFI_IFACE_ON
        tx_thread_sleep(10);
    }
}

int wifi_constfreqtest(int argc, char **argv)
{
	wifi_printk(WIFI_DBG_ERROR, "enter %s, set wifi interface off!\n", __func__);

#if 0
	if ( argc != 1 )
    {
        return CMD_USAGE_ERROR;
    }
#endif

	int i, num = argc-2, offset = 0, flag_ch = 0, flag_rt = 0, flag_bw = 0, ch = 0, rt = 0, bw = 0, ret = 0;
	unsigned int adap_enable;
    int pwr = 0;
	char **param = argv+1;
	//wifi_printk(WIFI_DBG_ERROR, "***************argc:%d**************\n", argc);
	if(strncmp("startTX", param[0], strlen("startTX")) == 0)
	{
		wifi_test_prepare();
		param = argv+2;
		for(i = 0;i < num;i++)
		{
			//wifi_printk(WIFI_DBG_ERROR, "*argv: %s, strlen(*argv): %d\n", *(param+i), strlen(*(param+i)));
			if(strncmp("ch", param[i], strlen("ch")) == 0)
			{
				flag_ch = (flag_ch == 0)? 1 : 0;
				if(flag_ch == 0)
				{
					flag_ch = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 channel parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("ch");
				ch = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "%s channel:%d\n", __func__, ch);
			}
			else if(strncmp("rt", param[i], strlen("rt")) == 0)
			{
				flag_rt = (flag_rt == 0)? 1 : 0;
				if(flag_rt == 0)
				{
					flag_rt = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 rate parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("rt");
				rt = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "%s rate:%d\n",__func__, rt);
			}
			else if(strncmp("bw", param[i], strlen("bw")) == 0)
			{
				flag_bw = (flag_bw == 0)? 1 : 0;
				if(flag_bw == 0)
				{
					flag_bw = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 bandwidth parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("bw");
				bw = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "%s bandwidth:%d\n", __func__, bw);
			}
		}

		
		ret = atbm_etf_start_tx(ch, rt, bw, 0);
		
	}
	else if(strncmp("stopTX", param[0], strlen("stopTX")) == 0)
	{
		atbm_etf_stop_tx();
	}
	else if(strncmp("startRX", param[0], strlen("startRX")) == 0)
	{
		wifi_test_prepare();
		param = argv+2;
		for(i = 0;i < num;i++)
		{
			//wifi_printk(WIFI_DBG_ERROR, "*argv: %s, strlen(*argv): %d\n", *(param+i), strlen(*(param+i)));
			if(strncmp("ch", param[i], strlen("ch")) == 0)
			{
				flag_ch = (flag_ch == 0)? 1 : 0;
				if(flag_ch == 0)
				{
					flag_ch = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 channel parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("ch");
				ch = atoi(&param[i][offset]);
			    wifi_printk(WIFI_DBG_ERROR, "%s channel:%d\n", __func__, ch);
			}
			else if(strncmp("bw", param[i], strlen("bw")) == 0)
			{
				flag_bw = (flag_bw == 0)? 1 : 0;
				if(flag_bw == 0)
				{
					flag_bw = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 bandwidth parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("bw");
				bw = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "%s bandwidth:%d\n", __func__, bw);
			}
		}
		atbm_etf_start_rx(ch, bw);
	}
	else if(strncmp("stopRX", param[0], strlen("stopRX")) == 0)
	{
		atbm_etf_stop_rx();
	}
	else if(strncmp("sgt", param[0], strlen("sgt")) == 0)
	{
		wifi_test_prepare();
		param = argv+2;
		for(i = 0;i < num;i++)
		{
			//wifi_printk(WIFI_DBG_ERROR, "*argv: %s, strlen(*argv): %d\n", *(param+i), strlen(*(param+i)));
			if(strncmp("ch", param[i], strlen("ch")) == 0)
			{
				flag_ch = (flag_ch == 0)? 1 : 0;
				if(flag_ch == 0)
				{
					flag_ch = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 channel parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("ch");
				ch = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "%s channel:%d\n", __func__, ch);
			}
			else if(strncmp("rt", param[i], strlen("rt")) == 0)
			{
				flag_rt = (flag_rt == 0)? 1 : 0;
				if(flag_rt == 0)
				{
					flag_rt = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 rate parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("rt");
				rt = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "s rate:%d\n", __func__, rt);
			}
			else if(strncmp("bw", param[i], strlen("bw")) == 0)
			{
				flag_bw = (flag_bw == 0)? 1 : 0;
				if(flag_bw == 0)
				{
					flag_bw = 1;
					wifi_printk(WIFI_DBG_ERROR, "command line have more than 1 bandwidth parameter!Please only set once! \n");
					continue;
				}
				offset = strlen("bw");
				bw = atoi(&param[i][offset]);
				wifi_printk(WIFI_DBG_ERROR, "s bandwidth:%d\n", __func__, bw);
			}
		}
		atbm_etf_start_tx_single_tone(ch, rt, bw, 0);
	}
	else if(strncmp("power", param[0], strlen("power")) == 0)
	{
		wifi_test_prepare();
		if(strncmp("pwr", param[1], strlen("pwr")) == 0)
		{
			offset = strlen("pwr");
			pwr = atoi(&param[1][offset]);
			wifi_printk(WIFI_DBG_ERROR, "%s pwr:%d\n", __func__, pwr);
			if(pwr < -16 || pwr > 16)
			{
				wifi_printk(WIFI_DBG_ERROR, "\n \
					********************************************************\n \
					power level is not supported!\n \
					only support -16~16(integer, interval:1)!\n \
					********************************************************\n");
				return -1;
			}
			//atbm_wifi_set_txpower(pwr);
            atbm_wifi_set_rate_txpower_mode(pwr);
		}

	}
	else if(strncmp("adaptive", param[0], strlen("adaptive")) == 0)
	{
		wifi_test_prepare();
		if(strncmp("adap", param[1], strlen("adap")) == 0)
		{
			offset = strlen("adap");
			adap_enable = atoi(&param[1][offset]);
			wifi_printk(WIFI_DBG_ERROR, "%s adap_enable:%d\n", __func__, adap_enable);
			atbm_wifi_set_adptive(adap_enable);
		}

	}

	
	return 0;
}
#endif  //0
atbm_uint32 MyRand(void)
{
	atbm_uint32 random_num = 0;
	atbm_uint32 randseed = 0;

	randseed = atbm_GetOsTimeMs();
	random_num = randseed * 1103515245 + 12345;
	return ((random_num/65536)%32768);
}


int atbm_etf_PT_Test_start(atbm_uint8 if_id,/*atbm_int32 targetFreq, atbm_int32 rssiFilter, atbm_int32 evmFilter, atbm_int32 cableLoss, */atbm_int32 isWriteEfuse)
{
	struct atbmwifi_vif *priv;
	struct atbmwifi_common *hw_priv;
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
	//	if(priv == ATBM_NULL){
			//wifi_printk(WIFI_ALWAYS,"priv==NULL\n");
		//	continue;
	//	}
		hw_priv=_atbmwifi_vifpriv_to_hwpriv(priv);
		atbm_memset(&gRxs_s, 0, sizeof(struct rxstatus_signed));
		atbm_memset(&gthreshold_param, 0, sizeof(struct test_threshold));

		hw_priv->etf_channel = 7;
		hw_priv->etf_channel_type = 0;
		hw_priv->etf_rate = WSM_TRANSMIT_RATE_HT_65;
		hw_priv->etf_len = 1000; 
		hw_priv->etf_greedfiled = 0;
		priv->scan.in_progress = 0;
#if 0
		if(targetFreq <= 0)
		{
			wifi_printk(WIFI_DBG_ERROR, "[ERROR]:Invalid Target Freq,targetFreq:%d\n", targetFreq);
			return -1;
		}

		if(rssiFilter <= 0)
		{
			wifi_printk(WIFI_DBG_ERROR, "[ERROR]:Invalid Rssi Filter,rssiFilter:%d\n", rssiFilter);
			return -1;
		}

		if(evmFilter <= 0)
		{
			wifi_printk(WIFI_DBG_ERROR, "[ERROR]:Invalid EVM Filter,evmFilter:%d\n", evmFilter);
			return -1;
		}

		if(cableLoss <= 0)
		{
			wifi_printk(WIFI_DBG_ERROR, "[ERROR]:Invalid CableLoss,cableLoss:%d\n", cableLoss);
			return -1;
		}

		if((isWriteEfuse < 0) || (isWriteEfuse > 1))
		{
			wifi_printk(WIFI_DBG_ERROR, "[ERROR]:Invalid Efuse Flag,isWriteEfuse:%d\n", isWriteEfuse);
			return -1;
		}
#endif
		ucWriteEfuseFlag = isWriteEfuse;

		gthreshold_param.featureid = MyRand();
		gthreshold_param.freq_ppm = TARGET_FREQOFFSET_HZ;
		gthreshold_param.rssifilter = -100;
		gthreshold_param.rxevm = 400;
		gthreshold_param.txevm = 400;
		gthreshold_param.txevmthreshold = 400;
		gthreshold_param.rxevmthreshold = 400;
		gthreshold_param.cableloss = 30*4;

		wifi_printk(WIFI_DBG_ERROR, "featureid:%d\n", gthreshold_param.featureid);
		wifi_printk(WIFI_DBG_ERROR, "Freq:%d,txEvm:%d,rxEvm:%d,txevmthreshold:%d,rxevmthreshold:%d,Txpwrmax:%d,Txpwrmin:%d,Rxpwrmax:%d,Rxpwrmin:%d,rssifilter:%d,cableloss:%d\n",
			gthreshold_param.freq_ppm,gthreshold_param.txevm,gthreshold_param.rxevm,gthreshold_param.txevmthreshold,gthreshold_param.rxevmthreshold,
			gthreshold_param.txpwrmax,gthreshold_param.txpwrmin,gthreshold_param.rxpwrmax,
			gthreshold_param.rxpwrmin,gthreshold_param.rssifilter,gthreshold_param.cableloss);

		if(ETF_bStartTx || ETF_bStartRx){
			wifi_printk(WIFI_DBG_ERROR, "Error! already ETF_bStartRx/ETF_bStartTx, please stop first!\n");
			return 0;
		}
		
		g_ProductTestGlobal = 1; //product test flag

		CodeStart = DCXO_CODE_MINI;
		CodeEnd = DCXO_CODE_MAX;
		atbm_test_rx_cnt = 0;
		
		ETF_bStartTx = 1;
		wsm_start_tx_v2(hw_priv,priv);
	}
	return 0;
}

int DCXOCodeWrite(struct atbmwifi_common *hw_priv,atbm_uint8 data)
{
	atbm_uint32 uiRegData;

	hw_priv->sbus_ops->sbus_read_sync(hw_priv->sbus_priv,DCXO_TRIM_REG,&uiRegData,4);
	uiRegData &= ~0x40003F;

	uiRegData |= (((data&0x40)<<16)|(data&0x3f));
	
	hw_priv->sbus_ops->sbus_write_sync(hw_priv->sbus_priv,DCXO_TRIM_REG,&uiRegData,4);

	return 0;
}

atbm_uint8 DCXOCodeRead(struct atbmwifi_common *hw_priv)
{	
	atbm_uint32 uiRegData;
	atbm_uint8 dcxo;
	atbm_uint8 dcxo_hi,dcxo_low;


	hw_priv->sbus_ops->sbus_read_sync(hw_priv->sbus_priv,DCXO_TRIM_REG,&uiRegData,4);	
	dcxo_hi = (uiRegData>>22)&0x01;
	dcxo_low = uiRegData&0x3f;
	dcxo = (dcxo_hi << 6) + (dcxo_low&0x3f);
	
	return dcxo;
}

#define N_BIT_TO_SIGNED_32BIT(v,n)	(atbm_int32)(((v) & BIT(n-1))?((v)|0xffffffff<<n):(v))



void etf_rx_status_get(struct atbmwifi_common *hw_priv)
{
	int i = 0;
	struct rxstatus rxs; 
	char *extra = NULL;
	struct atbmwifi_vif *vif;
	
	if(!(extra = (char *)atbm_kmalloc(sizeof(struct rxstatus), GFP_KERNEL)))
		return;

	atbm_for_each_vif(hw_priv,vif,i){
		if (vif != NULL)
		{
			/*ATBM_WARN_ON*/(wsm_read_mib(hw_priv, WSM_MIB_ID_GET_ETF_RX_STATS,
				extra, sizeof(struct rxstatus), vif->if_id));
			break;
		}
	}
	atbm_memcpy(&rxs, extra, sizeof(struct rxstatus));
	
	atbm_kfree(extra);

	if(rxs.probcnt == 0)
		return;
	
	gRxs_s.evm				= rxs.evm/rxs.probcnt;
	gRxs_s.RxRSSI			= (atbm_int16)N_BIT_TO_SIGNED_32BIT(rxs.RSSI, 8)*4;
	gRxs_s.RxRSSI += gthreshold_param.cableloss;

	return;

}

int Test_FreqOffset_v2(struct atbmwifi_common *hw_priv, atbm_uint32 *dcxo, int *pfreqErrorHz)
{
	atbm_uint8 CodeValue,CodeValuebak;
	int b_fail =1;
	int freqErrorHz = 0;
	int targetFreqOffset = TARGET_FREQOFFSET_HZ;

	//if(gthreshold_param.freq_ppm != 0)
		//targetFreqOffset = gthreshold_param.freq_ppm;
		
	CodeValue = DCXOCodeRead(hw_priv);	
	DCXOCodeWrite(hw_priv,CodeValue);	


	wifi_printk(WIFI_DBG_ERROR,"CodeValue default:%d\n",CodeValue);

	
	CodeValuebak = CodeValue;

	freqErrorHz = gRxs_s.Cfo;

	if (freqErrorHz > targetFreqOffset)
	{
		CodeStart = CodeValue;
		CodeValue += (CodeEnd - CodeStart)/2;
		CodeStart = CodeValuebak;

		wifi_printk(WIFI_DBG_ERROR, "freqErrorHz[%d] > targetFreqOffset[%d],CodeValue[%d] ,CodeStart[%d], CodeEnd[%d] . \n",
			freqErrorHz,targetFreqOffset,	CodeValue, CodeStart ,CodeEnd );
		
		DCXOCodeWrite(hw_priv,CodeValue);

		b_fail = 1;
		if (CodeValue >= 126)
		{
			b_fail = 2;
		}
		if (CodeValue >= 0xff)
		{
			b_fail = 2;
		}
	}
	else if ((int)freqErrorHz < -targetFreqOffset)
	{
		CodeEnd = CodeValue;
		CodeValue -= (CodeEnd - CodeStart)/2;
		CodeEnd = CodeValuebak;

		wifi_printk(WIFI_DBG_ERROR, "freqErrorHz[%d] < targetFreqOffset[%d],CodeValue[%d] ,CodeStart[%d], CodeEnd[%d] . \n",
			freqErrorHz,targetFreqOffset,	CodeValue, CodeStart ,CodeEnd );
		DCXOCodeWrite(hw_priv,CodeValue);

		b_fail = 1;
		
		if (CodeValue <= 2)
		{
			b_fail = 3;
		}
		if (0x01 == CodeEnd)
		{
			b_fail = 3;
		}
	}
	else
	{
		wifi_printk(WIFI_DBG_ERROR, "[dcxo PASS]freqErrorKHz[%d] CodeValue[%d]!\n",freqErrorHz/1000,CodeValue);
		b_fail = 0;
		*dcxo = CodeValue;
		*pfreqErrorHz = freqErrorHz;
	}

	
	return b_fail;

}

static int atbm_freqoffset_save_efuse(struct atbmwifi_common *hw_priv,struct rxstatus_signed rxs_s,atbm_uint32 dcxo)
{
	int ret = 0;
	int iResult=0;
	//struct atbm_vif *vif;
	struct efuse_headr efuse_d,efuse_bak;

	atbm_memset(&efuse_d,0,sizeof(struct efuse_headr));
	atbm_memset(&efuse_bak,0,sizeof(struct efuse_headr));

	

	//tmp = DCXOCodeRead(hw_priv);printk("tmp %d\n"tmp);	
	if(ucWriteEfuseFlag)
	{
		wifi_printk(WIFI_DBG_ERROR, "ucWriteEfuseFlag :%d\n",ucWriteEfuseFlag);
		wsm_get_efuse_data(hw_priv,(void *)&efuse_d,sizeof(struct efuse_headr));
		
		if(efuse_d.version == 0)
		{
			//The first time efuse is written,all the data should be written, 
			//The production test only modifies part of the value, so efuse cannot be written.
			iResult = -3;
			goto FEEQ_ERR;
		}

		if(efuse_d.dcxo_trim == dcxo) // old dcxo equal new dcxo, no need to write efuse.
		{
			wifi_printk(WIFI_DBG_ERROR, " old dcxo equal new dcxo, no need to write efuse.\n");
			iResult = 0;
			goto FEEQ_ERR;
		}
		efuse_d.dcxo_trim = dcxo;
		/*
		*LMC_STATUS_CODE__EFUSE_VERSION_CHANGE	failed because efuse version change  
		*LMC_STATUS_CODE__EFUSE_FIRST_WRITE, 		failed because efuse by first write   
		*LMC_STATUS_CODE__EFUSE_PARSE_FAILED,		failed because efuse data wrong, cannot be parase
		*LMC_STATUS_CODE__EFUSE_FULL,				failed because efuse have be writen full
		*/
		ret = wsm_efuse_change_data_cmd(hw_priv, &efuse_d,0);
		if (ret == LMC_STATUS_CODE__EFUSE_FIRST_WRITE)
		{
			iResult = -3;
		}else if (ret == LMC_STATUS_CODE__EFUSE_PARSE_FAILED)
		{
			iResult = -4;
		}else if (ret == LMC_STATUS_CODE__EFUSE_FULL)
		{
			iResult = -5;
		}else if (ret == LMC_STATUS_CODE__EFUSE_VERSION_CHANGE)
		{
			iResult = -6;
		}else
		{
			iResult = 0;
		}
		
		//frame_hexdump("efuse_d", (atbm_uint8 *)&efuse_d, sizeof(struct efuse_headr));
		wsm_get_efuse_data(hw_priv,(void *)&efuse_bak, sizeof(struct efuse_headr));
		//frame_hexdump("efuse_bak", (atbm_uint8 *)&efuse_bak, sizeof(struct efuse_headr));
		
		if(atbm_memcmp((void *)&efuse_bak,(void *)&efuse_d, sizeof(struct efuse_headr)) !=0)
		{
			iResult = -2;
		}else
		{
			iResult = 0;
		}
		
	}

	
FEEQ_ERR:	
	
	/*sprintf(buff, "cfo:%d,evm:%d,gainImb:%d, phaseImb:%d,dcxo:%d,result:%d (0:OK; -1:FreqOffset Error; -2:efuse hard error;"
		" -3:efuse no written; -4:efuse anaysis failed; -5:efuse full; -6:efuse version change)",
	rxs_s.Cfo,
	rxs_s.evm,
	rxs_s.GainImb,
	rxs_s.PhaseImb,
	dcxo,
	iResult
	);*/

	//if((ret = copy_to_user(wrqu->data.pointer, buff, strlen(buff))) != 0){
	//	return -EINVAL;
	//}

	return iResult;
}

/**************************************************************************
**
** NAME         LMC_FM_GetATBMIe
**
** PARAMETERS:  pElements  -> Pointer to the Ie list
**              Length     -> Size of the Ie List
**              
** RETURNS:     Pointer to element if found or 0 otherwise.
**
** DESCRIPTION  Searches for ATBM test element  from a given IE list.
** 
**************************************************************************/
atbm_uint8* LMC_FM_GetATBMIe(atbm_uint8 *pElements,atbm_uint16 Length)
{
  atbm_uint8     ATBMIeOui[3]   = ATBM_OUI	;
  
  struct ATBM_TEST_IE  *Atbm_Ie;
	//dump_mem(pElements,Length);

   if(Length > sizeof(struct ATBM_TEST_IE)){
		pElements += Length-sizeof(struct ATBM_TEST_IE);
		Atbm_Ie =(struct ATBM_TEST_IE  *) pElements;
		
		/*wifi_printk(WIFI_DBG_ERROR, "Atbm_Ie->oui_type %x,Atbm_Ie->oui %x %x,size %x\n",
			Atbm_Ie->oui_type,
			Atbm_Ie->oui[2],
			ATBMIeOui[2],
			sizeof(struct ATBM_TEST_IE));
		
		dump_mem(pElements,16);*/

		 if(pElements[0]== D11_WIFI_ELT_ID){
			 if((memcmp(Atbm_Ie->oui,ATBMIeOui,3)==0)&&
			 	(Atbm_Ie->oui_type== WIFI_ATBM_IE_OUI_TYPE) ){
				return pElements;
			}
		 }
   }

  return (atbm_uint8 *)NULL  ;
}//end LMC_FM_GetP2PIe()


void etf_v2_scan_end(struct atbmwifi_common *hw_priv, struct atbmwifi_vif *vif )
{
	int result = 0;//(0:OK; -1:FreqOffset Error; -2:Write efuse Failed;-3:efuse not write;-4:rx fail)
	atbm_uint32 dcxo = 0;
	int freqErrorHz;
	int ErrCode = -1;

	etf_rx_status_get(hw_priv);
	atbm_SleepMs(10);

	if(atbm_test_rx_cnt <= 5){
		atbm_memset(&gRxs_s, 0, sizeof(struct rxstatus_signed));
#if CONFIG_ATBM_PRODUCT_TEST_USE_GOLDEN_LED
		if((Atbm_Test_Success == 1) || (Atbm_Test_Success == -1)){
			gRxs_s.valid = 1;	
			Atbm_Test_Success = 0;
			atbm_test_rx_cnt = 0;
			txevm_total = 0;
			ETF_bStartTx = 0;
			return;
		}
#endif
		wifi_printk(WIFI_DBG_ERROR, "etf rx data[%d] less than 5 packet\n",atbm_test_rx_cnt);
		gRxs_s.result = -7;		

		gRxs_s.dcxo = dcxo;
		gRxs_s.valid = 1;	
		atbm_test_rx_cnt = 0;
		txevm_total = 0;
		ETF_bStartTx = 0;
		goto end;
	}
	
	gRxs_s.TxRSSI += gthreshold_param.cableloss;
	gRxs_s.txevm = txevm_total/atbm_test_rx_cnt;
	
	wifi_printk(WIFI_DBG_ERROR, "Average: Cfo:%d,TxRSSI:%d,RxRSSI:%d,txevm:%d,rxevm:%d\n",	
	gRxs_s.Cfo,
	gRxs_s.TxRSSI,
	gRxs_s.RxRSSI,
	gRxs_s.txevm,
	gRxs_s.evm
	);
	
#if 0//CONFIG_ATBM_PRODUCT_TEST_NO_UART
	int efuse_remainbit = 0;

	efuse_remainbit = wsm_get_efuse_status(hw_priv, vif);
	printk("efuse remain bit:%d\n", efuse_remainbit);

	if(efuse_remainbit < 8)
	{		
		printk("##efuse is full,do not calibrte FreqOffset\n##");
		dcxo = efuse_data_etf.dcxo_trim;
		if(gthreshold_param.freq_ppm != 0)
		{
			if((gRxs_s.Cfo > -gthreshold_param.freq_ppm) &&
				(gRxs_s.Cfo < gthreshold_param.freq_ppm))
			{
				printk("#1#cur cfo:%d, targetFreqOffset:%d\n",
					gRxs_s.Cfo, gthreshold_param.freq_ppm);
				goto success;
			}
			else
			{
				printk("#1#cur cfo:%d, targetFreqOffset:%d\n",
					gRxs_s.Cfo, gthreshold_param.freq_ppm);
				goto Error;
			}
		}
		else
		{
			if((gRxs_s.Cfo > -TARGET_FREQOFFSET_HZ) &&
				(gRxs_s.Cfo < TARGET_FREQOFFSET_HZ))
			{
				printk("#2#cur cfo:%d, targetFreqOffset:%d\n",
					gRxs_s.Cfo, TARGET_FREQOFFSET_HZ);
				goto success;
			}
			else
			{
				printk("#2#cur cfo:%d, targetFreqOffset:%d\n",
					gRxs_s.Cfo, TARGET_FREQOFFSET_HZ);
				goto Error;
			}
		}
	}
#endif
	if(gthreshold_param.freq_ppm != 0)
		result = Test_FreqOffset_v2(hw_priv,&dcxo,&freqErrorHz);
	else
	{
		dcxo = efuse_data_etf.dcxo_trim;
		wifi_printk(WIFI_DBG_ERROR, "Not need to Calibrate FreqOffset\n");
		result = 0;
		goto success;
	}
	
	if(result == 1)
	{
		//start next scan
		wifi_printk(WIFI_DBG_ERROR, "start next scan\n");

		//mutex_lock(&hw_priv->conf_mutex);
		//wsm_stop_tx(hw_priv);
		//mutex_unlock(&hw_priv->conf_mutex);

		atbm_SleepMs(100);
		txevm_total = 0;
		atbm_test_rx_cnt = 0;
		wsm_start_tx_v2(hw_priv,vif);
	}
	else  if(result == 0)  //etf dcxo success
	{
success:
		//if((ErrCode = etf_v2_compare_test_result()) != 0)
			//goto Error;
		wifi_printk(WIFI_DBG_ERROR, "etf test success \n");
		gRxs_s.result = atbm_freqoffset_save_efuse(hw_priv,gRxs_s,dcxo);

		gRxs_s.dcxo = dcxo;
		gRxs_s.valid = 1;
		//del_timer_sync(&hw_priv->etf_expire_timer);
#if CONFIG_ATBM_PRODUCT_TEST_USE_GOLDEN_LED
		Atbm_Test_Success = 1;
		//wsm_send_result(hw_priv,vif);
		wsm_start_tx_v2(hw_priv,vif);
#endif
		
	}else
	{
	//	gRxs_s.result = -1;

		gRxs_s.result = ErrCode;
		gRxs_s.dcxo = dcxo;
		gRxs_s.valid = 1;
		wifi_printk(WIFI_DBG_ERROR, "etf test Fail \n");
		//del_timer_sync(&hw_priv->etf_expire_timer);
#if CONFIG_ATBM_PRODUCT_TEST_USE_GOLDEN_LED
		Atbm_Test_Success = -1;
		//wsm_send_result(hw_priv,vif);
		wsm_start_tx_v2(hw_priv,vif);
#endif

	}
end:
	g_ProductTestGlobal = 0;
	atbm_test_rx_cnt = 0;
	ETF_bStartTx = 0;
}

void etf_v2_scan_rx(struct atbmwifi_common *hw_priv,struct atbm_buff *skb,atbm_uint8 rssi )
{

	atbm_int32 Cfo;
	atbm_int32  RSSI;
	atbm_int32 tmp;
	atbm_int16 txevm;
	struct ATBM_TEST_IE  *Atbm_Ie = NULL;
	atbm_uint8 *data = (atbm_uint8 *)skb->abuf + offsetof(struct atbmwifi_ieee80211_mgmt, u.probe_resp.variable);
	int len = skb->dlen - offsetof(struct atbmwifi_ieee80211_mgmt, u.probe_resp.variable);
	Atbm_Ie = (struct ATBM_TEST_IE  *)LMC_FM_GetATBMIe(data,len);
	
	if((Atbm_Ie) && (Atbm_Ie->featureid == gthreshold_param.featureid))
	{
		tmp				= Atbm_Ie->result[1];
		tmp				= (atbm_int32)N_BIT_TO_SIGNED_32BIT(tmp, 16);
		Cfo = (atbm_int32)(((tmp*12207)/10));
		 
		txevm				= (atbm_int16)N_BIT_TO_SIGNED_32BIT(Atbm_Ie->result[2], 16);
		RSSI			= (atbm_int16)N_BIT_TO_SIGNED_32BIT(Atbm_Ie->result[3], 10);
		
		if( RSSI < gthreshold_param.rssifilter)
		{
			wifi_printk(WIFI_DBG_ERROR, "[%d]: Cfo:%d,TxRSSI:%d, rx dump packet,throw......\n",
			atbm_test_rx_cnt,	
			Cfo,
			RSSI
			);
			return;
		}

		if(txevm < gthreshold_param.txevm)
		{
			if(atbm_test_rx_cnt == 0)
			{		
				gRxs_s.Cfo = Cfo;
				//gRxs_s.evm = evm;
				gRxs_s.TxRSSI = RSSI;
			}else
			{

				gRxs_s.Cfo = (gRxs_s.Cfo*3 + Cfo )/4;
				//gRxs_s.evm = evm;
				gRxs_s.TxRSSI = RSSI;
				//gRxs_s.TxRSSI = (gRxs_s.TxRSSI*3*10 + RSSI*10 +5)/40;

			}

			wifi_printk(WIFI_DBG_ERROR, "[%d]: Cfo1:%d, Cfo:%d,TxRSSI:%d,txevm:%d\n",
			atbm_test_rx_cnt,
			tmp,
			Cfo,
			RSSI,txevm
			);

			//printk("etf_v2_scan_rx %d,cnt %d,[0x%x,0x%x,0x%x,0x%x,0x%x]\n",Atbm_Ie->test_type,atbm_test_rx_cnt,
			//	Atbm_Ie->result[0],Atbm_Ie->result[1],Atbm_Ie->result[2],Atbm_Ie->result[3],Atbm_Ie->result[3]);
			txevm_total += txevm;
			atbm_test_rx_cnt++;
		}
		
	}
	else
	{
		wifi_printk(WIFI_DBG_ERROR,"<<< Not Found atbm_ie >>>\n");
	}

}


