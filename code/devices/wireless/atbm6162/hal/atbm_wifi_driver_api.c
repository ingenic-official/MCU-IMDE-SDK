/**************************************************************************************************************
 * altobeam RTOS API
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/


#include "atbm_hal.h"
#include "atbm_wifi_driver_api.h"
#include "atbm_etf.h"
#include "atbm_rc80211_hmac.h"

extern s8 phy_rate_index_to_descr(s8 phy_rate_index);
extern u16 get_ideal_rate(u8 wsm_rateid, u8 short_gi_supported,
                           struct RATE_CONTROL_RATE_S *rates_info);

extern struct atbmwifi_common g_hw_prv;
/*ATBM WIFI READY*/

extern int WiFiMode;
extern int OFDMMode;
extern int ChBW;
extern int RateIndex;

extern atbm_void* atbm_wifi_vif_get(int id);

extern int atbm_etf_set_powerTarget(int powerTar);
extern int atbm_etf_get_powerTarget(atbm_void);
extern atbm_int32 atbm_etf_start_tx_single_tone(int channel);
extern atbm_int32 atbm_etf_PT_Test_start(atbm_uint8 if_id,/*atbm_int32 targetFreq, atbm_int32 rssiFilter, atbm_int32 evmFilter, atbm_int32 cableLoss, */atbm_int32 isWriteEfuse);
extern atbm_int32 atbmwifi_get_rssi_avg(atbm_void);
extern atbm_int32 atbmwifi_set_tx_time(atbm_uint32 time_period, atbm_uint32 time_transmit);
extern atbm_int32 atbmwifi_set_retry(atbm_uint32 retry_num, atbm_uint32 retry_time_ms);
extern atbm_int32 atbmwifi_set_txpower(atbm_uint32 txpower_idx);
extern atbm_int32 atbmwifi_set_tx_rate(atbm_int32 rate);
extern atbm_int32 atbmwifi_set_sgi(atbm_uint32 sgi);
extern atbm_int32 atbmwifi_set_rate_txpower_mode(atbm_uint32 txpower_idx);
extern atbm_int32 atbmwifi_get_lmacLog_to_host(atbm_uint32 value);
extern atbm_int32 atbm_set_debug_to_host(atbm_uint32 value);
extern atbm_int32 atbmwifi_dev_set_adaptive(atbm_int32 val);
extern int atbmwifi_get_Tjroom(struct Tjroom_temperature_t *tjroom);

atbm_int32 atbm_wifi_get_current_mode_vif(atbm_uint8 if_id);   //0 : sta, 1: SW AP
int atbmwifi_scan(struct atbmwifi_vif *priv);
extern int atbm_wifi_get_init_flag(void);

/****************************************************************************
* Function:   	atbm_wifi_hw_init
*
* Purpose:   	This function is used to initialize and start atbm wifi  hardware.
may be GPO, BUS PROBE, firmware init etc.
*
* Parameters: none
*
* Returns:	Returns 0 if succeed, otherwise a negative error code.
****************************************************************************/
atbm_int32  atbm_wifi_hw_init(atbm_void)
{
	//int ret;
	//int i;
	#if ATBM_USB_BUS
	atbm_usb_module_init();
	#else		
	atbm_sdio_module_init();
	#endif
	return 0;
}

/****************************************************************************
* Function:   	atbm_wifi_hw_deinit
*
* Purpose:   	This function is used to release and clean up the driver
*
* Parameters: none
*
* Returns:	Returns 0 if succeed, otherwise a negative error code.
****************************************************************************/
atbm_int32  atbm_wifi_hw_deinit(atbm_void)
{
	//int ret;
	//int i;
	#if ATBM_USB_BUS
	atbm_usb_module_exit();
	#else		
	atbm_sdio_module_exit();
	#endif
	return 0;
}

/****************************************************************************
* Function:   	atbm_wifi_vif_get
*
* Purpose:   	This function is used to get atbm wifi  interface id priv.                     
*
* Parameters:   0:Station InterfaceId, 1 Ap InterfaceId
*
* Returns:	void
****************************************************************************/

atbm_void* atbm_wifi_vif_get(int if_id)
{
    atbm_int32 waitloop = 100;
	/*Wait for atbmwifi fw & hmac done*/
	struct atbmwifi_vif *priv;
	while(1) {
		priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
		if(priv == ATBM_NULL){
			atbm_SleepMs(50);
		}else{
			break;
		}

		if(waitloop-- < 0){
			wifi_printk(WIFI_ALWAYS,"wait atbm_wifi_vif_get +timeout drop\n");
			break;
		}
	}

	return (atbm_void *)priv;
}
/****************************************************************************
* Function:   	atbm_wifi_on
*
* Purpose:   	This function is used to initialize and start atbm wifi  module as AP mode or STA mode.                     
*
* Parameters: AP_sta_mode     0: Ap Mode, 1 STA mode
*
* Returns:	Returns 0 if succeed, otherwise a negative error code.
****************************************************************************/
atbm_void* atbm_wifi_on_vif(ATBM_WIFI_MODE AP_sta_mode,atbm_uint8 if_id)
{
	atbm_int32 CurrentMode;
	struct atbmwifi_vif *priv;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS,"priv==NULL, if_id:%d\n", if_id);
		return ATBM_NULL;
	}
	/*Get Curret Mode,If Conf Mode is not equal CurrentMode,Do Modify to conf Mode */
	CurrentMode =  atbm_wifi_get_current_mode_vif(if_id); 
	if(atbmwifi_is_ap_mode(CurrentMode) &&(AP_sta_mode == ATBM_WIFI_AP_MODE)){
		wifi_printk(WIFI_ALWAYS,"<WARNING>atbm_wifi_on_vif+_mode %d+\n",CurrentMode);
		return (atbm_void* )priv->ndev;
	}
	if(atbmwifi_is_sta_mode(CurrentMode) &&(AP_sta_mode == ATBM_WIFI_STA_MODE)){
		wifi_printk(WIFI_ALWAYS,"<WARNING>atbm_wifi_on_vif+_mode %d+\n",CurrentMode);
		return (atbm_void* )priv->ndev;
	}

	if(AP_sta_mode == ATBM_WIFI_AP_MODE)
	{
		atbmwifi_start_wifimode(priv,ATBM_NL80211_IFTYPE_AP);
	} 
	if(AP_sta_mode == ATBM_WIFI_STA_MODE)
	{
		atbmwifi_start_wifimode(priv,ATBM_NL80211_IFTYPE_STATION);
	}

	return (atbm_void* )priv->ndev;

}
/****************************************************************************
* Function:   	atbm_wifi_on
*
* Purpose:   	This function is used to start atbm wifi  module.
*
* Returns:	Returns none.
*****************************************************************************/
atbm_void* atbm_wifi_on( ATBM_WIFI_MODE AP_sta_mode)
{
	int if_id=0;
	switch (AP_sta_mode){
			case ATBM_NL80211_IFTYPE_STATION:
			case ATBM_NL80211_IFTYPE_P2P_CLIENT:
				if_id=0;
				break;
			case ATBM_NL80211_IFTYPE_AP:
			case ATBM_NL80211_IFTYPE_P2P_GO:
				if_id=1;
				break;
			default:
				wifi_printk(WIFI_ALWAYS,"Mode cant support,Pls check it !!!\n");
				return ATBM_NULL;
	}	
	
	return atbm_wifi_on_vif(AP_sta_mode,if_id);
}

/****************************************************************************
* Function:   	atbm_wifi_off
*
* Purpose:   	This function is used to stop atbm wifi  module.
*
* Returns:	Returns none.
*****************************************************************************/
atbm_void  atbm_wifi_off_vif(atbm_uint8 if_id)
{
	atbm_int32 i32current_mode;
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);

	if(priv == ATBM_NULL)
		return ;

	i32current_mode =	atbm_wifi_get_current_mode_vif(if_id);   // get current mode
	atbmwifi_stop_wifimode(priv,priv->iftype);
}

atbm_void  atbm_wifi_off(atbm_uint8 if_id)
{
	atbm_wifi_off_vif(if_id);
}

/****************************************************************************
* Function:   	atbm_wifi_scan_network
*
* Purpose:   	This function is used to ask driver to perform channel scan and return scan result.
*
* Parameters: scan_buf		Buffer to store the information of the found APs
*			buf_size		Size of the buffer
*
* Returns:	Returns 0 if succeed, 1 if some remained untaken, otherwise a negative error code.
******************************************************************************/
static unsigned char atbm_wifi_scan_flag  = 0;
int atbm_scan_get_flag_status(void)
{
	return atbm_wifi_scan_flag;
}
int atbm_scan_set_flag_status(int val)
{
	atbm_wifi_scan_flag = val;
	return 0;
}

int	atbm_wifi_scan_network_vif(atbm_uint8 if_id,char* scan_buf, atbm_uint32 buf_size)
{
	WLAN_BSS_INFO *bss_info;
	WLAN_SCAN_RESULT *pScanResult;
	struct atbmwifi_scan_result_info *info;
    atbm_int32 waitloop = 10;
	atbm_int32 i=0;
	int ret = 0 ;
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv=_atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	if(ATBM_NULL==priv){
		ret = -1;
		goto scan_err;
	}
	wifi_printk(WIFI_ALWAYS,"atbm_wifi_scan_network_vif(%d) \n",priv->iftype);
	//wifi_printk(WIFI_ALWAYS,"taken(%d) len(%d)\n",priv->scan_ret.taken, priv->scan_ret.len);
	if(priv->scan_ret.taken < priv->scan_ret.len){
		goto get_result;
	}
	priv->scan_ret.taken = 0;
    priv->scan_no_connect_back = priv->scan_no_connect;
	priv->scan_expire = 2;
	atbm_scan_set_flag_status(1);
	if(atbmwifi_scan(priv)){
		ret = -2;
		goto scan_err;
	}

	wifi_printk(WIFI_ALWAYS,"wait scan done++\n");
	//wait scan done,, wait scan complete
	while(1){
		atbm_mdelay(1000);
		if(priv->scan.in_progress==0)
			break;
		if(waitloop-- <=0){			
			wifi_printk(WIFI_ALWAYS,"wait scan done++timeout drop\n");
			ret = -3;
			goto scan_err;
		}
	}
	wifi_printk(WIFI_ALWAYS,"wait scan done--,scan_ret.len(%d)\n",priv->scan_ret.len);
get_result:
	//atbm_wifi_get_scaned_list(scan_buf, buf_size);
	if(scan_buf == NULL)
		scan_buf=(char *)atbm_kmalloc(priv->scan_ret.len*sizeof(WLAN_SCAN_RESULT),ATBM_GFP_KERNEL);

	if(scan_buf == NULL){
		wifi_printk(WIFI_ALWAYS,"scan cnt(%d) no memory!\n",priv->scan_ret.len);
			ret = -4;
		goto scan_err;
	}
	pScanResult = (WLAN_SCAN_RESULT*)scan_buf;
	pScanResult->count = 0;
	bss_info =  (WLAN_BSS_INFO *)(&pScanResult->bss_info[0]);
	if(buf_size<sizeof(WLAN_SCAN_RESULT))
	{
		wifi_printk(WIFI_ERROR,"scan_buf very little x1\n");
		ret = -5;
		goto scan_err;
	}

	//will copy to user API and delete AP list from driver's ap list. here porting for Mstar
	for(i=priv->scan_ret.taken;i<priv->scan_ret.len;i++){
		info = priv->scan_ret.info + i;
		if((char *)(bss_info + 1) > scan_buf+buf_size)
		{
			wifi_printk(WIFI_ERROR,"scan_buf very little x2\n");
			ret = -6;
			goto scan_err;
		}
		//Copy ATBM scanned bss list  to platform dependent BSS list
		bss_info->SSID_len = info->ssidlen;
		if( bss_info->SSID_len > 32 )
		{
			 wifi_printk(WIFI_ALWAYS,"atbm_wifi_scan_network_vif SSID_len(%d)\n",bss_info->SSID_len);
			 bss_info->SSID_len = 32;
		}
		atbm_memcpy(bss_info->SSID, info->ssid,  bss_info->SSID_len);
		atbm_memcpy(bss_info->BSSID, info->BSSID, ATBM_ETH_ALEN);

		bss_info->beacon_period = info->beacon_interval;
		bss_info->capability    = info->capability;
		bss_info->chanspec      = info->channel;
		bss_info->RSSI = (atbm_uint16)info->rssi;
		bss_info->dtim_period   =  info->dtim_period;
		bss_info->security		= info->security;
		bss_info->length = sizeof(WLAN_BSS_INFO); //no ies
		bss_info++;
		pScanResult->count++;
		priv->scan_ret.taken++;
	}
	priv->scan_ret.len = 0;
	priv->scan_no_connect = priv->scan_no_connect_back;

	wifi_printk(WIFI_ALWAYS,"wait scan done,pScanResult->count(%d)\n",pScanResult->count);
	ret = 0;
scan_err:
	atbm_scan_set_flag_status(0);
	return ret;
}

int atbm_wifi_scan_network(char* scan_buf, atbm_uint32 buf_size)
{ 
	return atbm_wifi_scan_network_vif(0,scan_buf,buf_size);
}





int atbm_wifi_scan_open(void)
{
#if ATBM_SDIO_BUS
	if(atbm_wifi_get_init_flag() == 0){
		atbm_wifi_hw_init();
	}
#endif
	if(atbm_scan_get_flag_status() == 1){
		return 0;
	}
	atbm_SleepMs(100);
	atbm_wifi_on(0);
	atbm_scan_set_flag_status(1);
	return 0;
}

int atbm_wifi_scan_close(void)
{
	if(atbm_scan_get_flag_status() == 0){
		return 0;
	}
	atbm_wifi_off(0);
	atbm_scan_set_flag_status(0);
	atbm_SleepMs(100);
#if ATBM_SDIO_BUS
	if(atbm_wifi_get_init_flag() == 1){
		atbm_wifi_hw_deinit();
	}
#endif
	return 0;
}

int atbm_wifi_scan_start(char* scan_buf, atbm_uint32 buf_size)
{
	int ret = 0;
	if((atbm_scan_get_flag_status() == 0) 
#if ATBM_SDIO_BUS
	&& (atbm_wifi_get_init_flag() == 0)
#endif
	){
		return -1;
	}
	
	ret = atbm_wifi_scan_network(scan_buf,buf_size);

	return ret;
}




/****************************************************************************
* Function:   	atbm_wifi_get_mode
*
* Purpose:   	This function is used to get  wifi mode 
*
* Parameters: None
*
* Returns:	Returns 0 if in STA mode, 1 in SW AP mode.
******************************************************************************/
atbm_int32 atbm_wifi_get_current_mode_vif(atbm_uint8 if_id)   //0 : sta, 1: SW AP
{
	struct atbmwifi_vif *priv=ATBM_NULL;

	if(if_id>=2){
		return -1;
	}

	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);

	if(priv == ATBM_NULL)
		return -1;
	  
	return priv->iftype ;
}

atbm_int32 atbm_wifi_get_current_mode(atbm_void)   //0 : sta, 1: SW AP
{
	return atbm_wifi_get_current_mode_vif(0);  //default mode.
}


/****************************************************************************
* Function:   	atbm_wifi_get_mac_address
*
* Purpose:   	This function is used to get wifi MAC address
*
* Parameters: point to buffer of MAC address
*
* Returns:	None.
******************************************************************************/
atbm_void atbm_wifi_get_mac_address_vif(atbm_uint8 if_id,unsigned char *addr)
{
	struct atbmwifi_vif *priv=ATBM_NULL;

	if(if_id>=2){
		return;
	}
	
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);

	if(priv == ATBM_NULL)
		return;
	if(addr == ATBM_NULL)
	{		   
		return;
	}

	atbm_memcpy(addr, priv->mac_addr, 6);  //AP or STA 
}

atbm_void atbm_wifi_get_mac_address(unsigned char *addr)
{
	atbm_wifi_get_mac_address_vif(0,addr);
}

/****************************************************************************
* Function:   	atbm_temp_modify_mac
*
* Purpose:   	This function is temp change mac addr
*
* Parameters: point to buffer of MAC address
*
* Returns:	0 is success,other is fail.
******************************************************************************/


/**
 * @brief 检测 6字节 MAC 地址是否合法（通用工业标准）
 * @param mac 6字节uint8_t数组，存储二进制MAC
 * @return 合法返回 true，非法返回 false
 */
int atbm_is_mac_valid( atbm_uint8 *mac)
{
    // 1. 检查是否为 全0 MAC (非法)
    if (mac[0] == 0 && mac[1] == 0 && mac[2] == 0 &&
        mac[3] == 0 && mac[4] == 0 && mac[5] == 0) {
        return -1;
    }

    // 2. 检查是否为 广播MAC (全FF，非法)
    if (mac[0] == 0xFF && mac[1] == 0xFF && mac[2] == 0xFF &&
        mac[3] == 0xFF && mac[4] == 0xFF && mac[5] == 0xFF) {
        return -2;
    }

    // 3. 检查是否为 组播MAC (第一个字节最低位为1，非法)
    // 组播MAC规则：第1字节 bit0 = 1
    if ((mac[0] & 0x01) != 0) {
        return -3;
    }

    // 4. 合法单播MAC
    return 0;
}

char * atbm_wifi_mode_to_str(enum atbm_nl80211_iftype 	iftype)
{
	switch(iftype){
		case ATBM_NL80211_IFTYPE_STATION:{
			return "sta";
		}
		case ATBM_NL80211_IFTYPE_AP:{ 
			return "ap";
		}
		case ATBM_NL80211_IFTYPE_ADHOC:{
			return "adhoc";
		}
		case ATBM_NL80211_IFTYPE_MONITOR:{
			return "monitor";
		}
		case ATBM_NL80211_IFTYPE_P2P_CLIENT:{
			return "p2p_gc";
		}
		case ATBM_NL80211_IFTYPE_P2P_GO:{
			return "p2p_go";
		}
		case ATBM_NUM_NL80211_IFTYPES:{
			return "not work";
		}



	}
	return "not work";
}

int atbm_temp_modify_mac(atbm_uint8 *mac)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct atbmwifi_vif		*priv;
	int ret = 0;
	int i = 0;
	for(i = 0;i < ATBM_WIFI_MAX_VIFS;i++){
		priv = hw_priv->vif_list[i];
		if(priv->iftype != ATBM_NUM_NL80211_IFTYPES){
			wifi_printk(WIFI_ALWAYS,"%s: wifi is work,work mode[%s],not change mac \n",__func__,atbm_wifi_mode_to_str(priv->iftype));
			return -1;
		}
	}

	if(mac == NULL){
		wifi_printk(WIFI_ALWAYS,"%s: mac is NULL \n",__func__);
		return -1;
	}

	
	ret = atbm_is_mac_valid(mac);

	if( ret != 0){
		switch(ret){
			case -1:{
				wifi_printk(WIFI_ALWAYS,"%s: mac is all 0 \n",__func__);
				}break;
			case -2:{
				wifi_printk(WIFI_ALWAYS,"%s: mac is all ff \n",__func__);
				}break;
			case -3:{
				wifi_printk(WIFI_ALWAYS,"%s: mac is braodcast addr,fist mac[%x] \n",__func__,mac[0]);
				}break;
		}
		
		return -1;
	}
	wifi_printk(WIFI_ALWAYS,"MAC Addr[0]:[%02x:%02x:%02x:%02x:%02x:%02x] , new mac[%02x:%02x:%02x:%02x:%02x:%02x]\n",hw_priv->addresses[0].addr[0],
								hw_priv->addresses[0].addr[1],
								hw_priv->addresses[0].addr[2],
								hw_priv->addresses[0].addr[3],
								hw_priv->addresses[0].addr[4],
								hw_priv->addresses[0].addr[5],
								mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
	atbm_memcpy(hw_priv->addresses[0].addr,mac,ATBM_ETH_ALEN);
	atbm_memcpy(hw_priv->addresses[1].addr,mac,ATBM_ETH_ALEN);
	hw_priv->addresses[1].addr[0] = hw_priv->addresses[0].addr[0] ^ 2;
	priv = hw_priv->vif_list[0];
	atbm_memcpy(priv->mac_addr,hw_priv->addresses[0].addr,ATBM_ETH_ALEN);
	priv = hw_priv->vif_list[1];
	atbm_memcpy(priv->mac_addr,hw_priv->addresses[1].addr,ATBM_ETH_ALEN);
	atbmwifi_setup_mac(hw_priv);
	return 0;

}




/****************************************************************************
* Function:     atbm_wifi_sta_join_ap
*
* Purpose:      This function is used to ask driver to join a network.
*
* Parameters: ssid          SSID of the AP used to join a network
*            authMode   authentication mode used to join a network
*            encryption encryption mode used to join a network
*            key            passphrase used to join a network
*
* Returns:  Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/

atbm_int32 atbm_wifi_sta_join_ap_vif(atbm_uint8 if_id,char *ssid, char *bssid, WLAN_AUTH_MODE authMode, WLAN_ENCRYPTION encryption,  char *key)
{
	ATBM_SECURITY_TYPE key_mgmt;
	atbm_int32 ret;
	switch(authMode){
		case WLAN_WPA_AUTH_DISABLED:
		case WLAN_WPA_AUTH_NONE:
			if(encryption == WLAN_ENCRYPT_WEP){
				key_mgmt = ATBM_KEY_WEP;
			}else if(encryption == WLAN_ENCRYPT_WEP_SHARED){
				key_mgmt = ATBM_KEY_WEP_SHARE;
			}else{
				key_mgmt = ATBM_KEY_NONE;
			}
			break;
		case WLAN_WPA_AUTH_PSK:
			key_mgmt = ATBM_KEY_WPA;
			break;
		case WLAN_WPA2_AUTH_PSK:
			key_mgmt = ATBM_KEY_WPA2;
			break;
		case WLAN_MIX_AUTH_PSK:
			key_mgmt = ATBM_KEY_MIX;
			break;
#if CONFIG_SAE
		case WLAN_WPA_AUTH_SAE:
			key_mgmt = ATBM_KEY_SAE;
			break;
#endif
		default:
			key_mgmt = ATBM_KEY_NONE;
	} 
	ret=wifi_ConnectAP_vif(if_id,(unsigned char *)ssid,strlen(ssid),(unsigned char *)key, key ? strlen(key) : 0, key_mgmt);
	return ret;
}

atbm_int32 atbm_wifi_sta_join_ap(char *ssid, char *bssid, WLAN_AUTH_MODE authMode, WLAN_ENCRYPTION encryption, char *key)
{
	atbm_int32 ret=0;
	/* Station/ P2p-Client Will use if_id 0*/
	ret=atbm_wifi_sta_join_ap_vif(0,/*if_id*/ssid, bssid, authMode, encryption,key);
	return ret;
}

#if FAST_CONNECT_MODE
atbm_int32 atbm_wifi_set_fast_connect_mode(atbm_uint8 enable, atbm_uint8 channel, atbm_uint8 *pmk)
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);

	struct atbmwifi_cfg *config = &priv->config;
	if(enable){
		priv->fast_connect = 1;
		priv->fast_channel = channel;
		if(pmk && pmk[0] != '\0'){
			config->psk_set = 1;
			atbm_memcpy(config->psk, pmk, 32);
		}else{
			config->psk_set = 0;
		}
	}else{
		priv->fast_connect = 0;
		config->psk_set = 0;
	}
	return 0;
}

atbm_int32 atbm_wifi_get_fast_connect_info(atbm_uint8 *channel, atbm_uint8 *pmk)
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
	struct atbmwifi_cfg *config = &priv->config;
	*channel = config->channel_index;
	if(config->psk_set){
		atbm_memcpy(pmk, config->psk, 32);
	}
	return 0;
}
#endif

#if FAST_CONNECT_NO_SCAN
static	struct atbmwifi_cfg hmac_cfg;
//First connect:config serve as ssid while bss as password
atbm_int32 atbm_wifi_fast_link_noscan(FAST_LINK_INFO * finfo)
{
	struct atbmwifi_vif *priv	= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, 0);
	struct atbmwifi_cfg80211_bss *bss;
	struct atbmwifi_cfg *config, *save_config;

	if(priv==ATBM_NULL){
		return 0;
	}
	bss = &priv->bss;
	config = atbmwifi_get_config(priv);
	save_config = (struct atbmwifi_cfg *)finfo->config;

	if(finfo->enable){
		priv->fast_conn_noscan = 1;
		config->ssid_len = save_config->ssid_len;
		config->password_len= save_config->password_len;
		atbm_memcpy(config->ssid, save_config->ssid, save_config->ssid_len);
		atbm_memcpy(priv->ssid, save_config->ssid, save_config->ssid_len);
		atbm_memcpy(config->password, save_config->password, save_config->password_len);
		config->auth_alg = save_config->auth_alg;
		config->privacy = save_config->privacy;
		config->key_mgmt = save_config->key_mgmt;
		config->key_id = save_config->key_id;
		config->psk_set = save_config->psk_set;
		config->channel_index = save_config->channel_index;
		priv->ssid_length = save_config->ssid_len;
#if CONFIG_IEEE80211W
		config->ieee80211w=save_config->ieee80211w;
#endif
		atbm_memcpy(config->psk, save_config->psk, sizeof(config->psk));
		if(bss->information_elements){
			atbm_kfree(bss->information_elements);
		}
		atbm_memcpy(bss, finfo->bss, sizeof(struct atbmwifi_cfg80211_bss));
		if(bss->len_information_elements){
			bss->information_elements = (atbm_uint8 *)atbm_kmalloc(bss->len_information_elements, ATBM_GFP_KERNEL);
			if(bss->information_elements){
				atbm_memcpy(bss->information_elements, finfo->ie, bss->len_information_elements);
			}
		}
		bss->channel_type = 0;
		bss->rc_priv = ATBM_NULL;
		atbm_memcpy(priv->daddr,bss->bssid,6);
		atbm_memcpy(priv->bssid,bss->bssid,6);
		priv->auth_retry = 1;
		return atbmwifi_wpa_event_queue((atbm_wpa_event_data)priv, (atbm_wpa_event_data)ATBM_NULL,
			 (atbm_wpa_event_data)ATBM_NULL,WPA_EVENT__SUPPLICANT_START_CONNECT,ATBM_WPA_EVENT_NOACK);
	}else{
		priv->fast_conn_noscan = 0;
		atbm_memset(config, 0, sizeof(struct atbmwifi_cfg));
		atbm_memset(bss, 0, sizeof(struct atbmwifi_cfg80211_bss));
		config->psk_set = 0;
		priv->auth_retry = 0;
		return atbm_wifi_sta_join_ap((char *)finfo->config,NULL,0,0,(char *)finfo->bss);
	}
}

atbm_void atbm_wifi_get_linkinfo_noscan(FAST_LINK_INFO * finfo)
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
	if(priv==ATBM_NULL){
		return;
	}
	struct atbmwifi_cfg80211_bss *bss = &priv->bss;
	struct atbmwifi_cfg *config = atbmwifi_get_config(priv);

	finfo->enable = 1;
	atbm_memcpy(finfo->config, config, sizeof(struct atbmwifi_cfg));
	finfo->ssid_offset = offsetof(struct atbmwifi_cfg, ssid);
	finfo->psk_offset = offsetof(struct atbmwifi_cfg, password);
	if(bss->len_information_elements){
		if(bss->len_information_elements <= sizeof(finfo->ie)){
			atbm_memcpy(finfo->ie, bss->information_elements, bss->len_information_elements);
		}else{
			if((bss->len_information_elements = atbm_wifi_reserve_key_ie(finfo->ie, sizeof(finfo->ie), bss->information_elements, bss->len_information_elements)) <= 0){
				wifi_printk(WIFI_ALWAYS, "error:cannot save ies for fastlink!!\n");				
			}
		}
	}
	atbm_memcpy(finfo->bss, bss, sizeof(struct atbmwifi_cfg80211_bss));
}
#endif

/**
 * @brief 断开与 AP 的连接（用户 API）
 * 
 * 该函数是提供给上层应用使用的 API，用于主动断开与当前 AP 的连接。
 * 函数通过调用 atbm_wifi_off() 来关闭 WiFi 接口，从而触发完整的断网流程。
 * 
 * @return 成功返回 0，失败返回 -1
 * 
 * @note 该函数会获取接口 0 的私有数据结构
 * @note 如果接口未初始化，函数会返回错误
 * @note 调用该函数后，WiFi 接口会被关闭，需要重新初始化才能使用
 * 
 * @see atbm_wifi_off()
 * @see atbmwifi_stop_sta()
 */
atbm_int32 atbm_wifi_sta_disjoin_ap()
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
	if(priv==ATBM_NULL){
		return 0;
	}
	if(!atbm_wifi_initialed(priv->if_id)){
		wifi_printk(WIFI_DBG_ERROR,"atbm_wifi_initialed err\n");	
		return -1;
	}
	atbm_wifi_off(0);
	return 0;
}

int atbm_wifi_isconnected(atbm_uint8 if_id)
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	if(priv == ATBM_NULL){
		wifi_printk(WIFI_DBG_ERROR,"not init\n");
		return 0;
	}
	return priv->connect_ok;
}

/****************************************************************************
* Function:   	atbm_wifi_get_driver_version
*
* Purpose:   	This function is used to return the driver's release version
*
* Parameters: None
*
* Returns:	Returns the driver release version
*****************************************************************************
*/
signed char* atbm_wifi_get_driver_version(atbm_void)
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
	if(priv==ATBM_NULL){
		return 0;
	}
	return (signed char*)0;

}
/****************************************************************************
* Function:     wlan_get_connection_info
*
* Purpose:      This function is used to get the current connection information at STA mode
*
* Parameters: wlan connection information
*
* Returns:  Returns 0 if succeed, otherwise a negative error code.

******************************************************************************/
static atbm_int32 atbm_wifi_get_phy_rate(struct atbmwifi_vif *priv)
{
    struct RATE_CONTROL_RATE_S *rates_info;
    atbm_uint8 phy_rate_index;
    atbm_uint8 short_gi_supported;

    if (priv == ATBM_NULL) {
        return 0;
    }

    rates_info = (struct RATE_CONTROL_RATE_S *)priv->bss.sta_priv.sta_rc_priv;
    if (rates_info == ATBM_NULL) {
        return 0;
    }

    phy_rate_index = rates_info->max_tp_rate_idx;
    if (phy_rate_index > RATE_INDEX_VHT_MCS9) {
        return 0;
    }

    short_gi_supported = (rates_info->tx_rc_flags &
                          (ATBM_IEEE80211_TX_RC_SHORT_GI_20M |
                           ATBM_IEEE80211_TX_RC_SHORT_GI_40M)) ? 1 : 0;

    return get_ideal_rate((u8)phy_rate_index_to_descr((s8)phy_rate_index),
                          short_gi_supported, rates_info);
}

int atbm_wifi_get_connected_info_vif(atbm_uint8 if_id,ATBM_WLAN_CONNECTION_INFO *wlan_connection_info )
{
	struct atbmwifi_vif *priv=ATBM_NULL;

	if(if_id>=2){
		return -1;
	}
	if(wlan_connection_info == ATBM_NULL){
		return -1;
	}

	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);

	if(priv == ATBM_NULL)
		return -1;

	if(wlan_connection_info->Ssid != ATBM_NULL)
	{

		wlan_connection_info->Ssid_len = priv->ssid_length;
		atbm_memcpy(wlan_connection_info->Ssid, priv->ssid, wlan_connection_info->Ssid_len);
		atbm_memcpy(wlan_connection_info->bssid, priv->bssid, 6);
	}
	wlan_connection_info->channel = priv->bss.channel_num;  
	wlan_connection_info->Rssi = priv->bss.rssi;
	/* Phy_rate uses the existing WLAN_RATE unit of 500 kbps. */
	wlan_connection_info->Phy_rate = atbm_wifi_get_phy_rate(priv);
			
	return 0;
}

int atbm_wifi_get_connected_info(ATBM_WLAN_CONNECTION_INFO *wlan_connection_info )
{
	return atbm_wifi_get_connected_info_vif(0,wlan_connection_info);
}

int atbm_wifi_get_work_channel(void)
{
	
	struct atbmwifi_vif *priv=ATBM_NULL;

	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
	if(priv == ATBM_NULL)
		return -1;

	return priv->bss.channel_num;

}
int atbm_wifi_set_ap_whitelist(atbm_uint8 if_id, atbm_uint8 *sta_addr)
{
	struct atbmwifi_vif *priv = ATBM_NULL;
	int i;

	if (if_id >= 2)
	{
		return -1;
	}
	priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, if_id);

	if (priv == ATBM_NULL)
		return -1;

	for (i = 0; i < ATBMWIFI__MAX_STA_IN_AP_MODE; i++){
		if((priv->whitelist_enable & (1<<i)) && atbm_memcmp(&priv->whitelist[i], sta_addr, 6) == 0){
			return 0;
		}
	}
	for (i = 0; i < ATBMWIFI__MAX_STA_IN_AP_MODE; i++){
		if(!(priv->whitelist_enable & (1<<i))) {
			atbm_memcpy(&priv->whitelist[i], sta_addr, 6);
			wifi_printk(WIFI_DBG_ERROR,"add whitelist %02x%02x%02x%02x%02x%02x\n",sta_addr[0],sta_addr[1],
				sta_addr[2],sta_addr[3],sta_addr[4],sta_addr[5]);
			priv->whitelist_enable |= (1<<i);
			break;
		}
	}

	return 0;
}

int atbm_wifi_clear_ap_whitelist(atbm_uint8 if_id, atbm_uint8 *sta_addr)
{
	struct atbmwifi_vif *priv = ATBM_NULL;
	int i;

	if (if_id >= 2)
	{
		return -1;
	}
	priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, if_id);
	if (priv == ATBM_NULL)
		return -1;

	for (i = 0; i < ATBMWIFI__MAX_STA_IN_AP_MODE; i++){
		if((priv->whitelist_enable & (1<<i)) && atbm_memcmp(&priv->whitelist[i], sta_addr, 6) == 0){
			priv->whitelist_enable &= ~(1<<i);
			atbm_memset(priv->whitelist, 0, 6);
			wifi_printk(WIFI_DBG_ERROR,"delete whitelist %02x%02x%02x%02x%02x%02x\n",sta_addr[0],sta_addr[1],
				sta_addr[2],sta_addr[3],sta_addr[4],sta_addr[5]);
			break;
		}
	}

	return 0;
}

int atbm_wifi_ap_get_sta_addr(atbm_uint8 if_id, atbm_uint8 *mac)
{
	struct atbmwifi_vif *priv=ATBM_NULL;
	struct hostapd_data *hapd = ATBM_NULL;
	int i;

	if(if_id>=2){
		return -1;
	}
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	

	if(priv == ATBM_NULL) {
		return -1;
	}

	if (!atbmwifi_is_ap_mode(priv->iftype)) {
		return -1;
	}

	hapd = (struct hostapd_data *)priv->appdata;
	if(!hapd || !hapd->num_sta) {
		return 0;
	}
	for(i = 0; i < hapd->num_sta; i++)
	memcpy(mac + i * 6, hapd->sta_list[i]->addr, 6);
	return hapd->num_sta;
}
int atbm_ap_mode_get_sta_rssi(unsigned char *mac)
{
	int i = 0,ret = 100;
	struct atbmwifi_vif	*priv;
	priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,1);

	for(i = 0; i < ATBMWIFI__MAX_STA_IN_AP_MODE;i++){
		if(memcmp(priv->link_id_db[i].mac,mac,6) == 0){
			ret = priv->link_id_db[i].sta_priv.rssi;
			break;
		}
	}
	
	return ret;
}


/*************************************************************************************

**************                SW AP functions                                                                        *********

**************************************************************************************/

/****************************************************************************
* Function:     atbm_wifi_ap_create
*
* Purpose:      This function is used to create a SW AP network
*
* Parameters: ssid          SSID of the SW AP to be created
*            authMode   Authentication mode used for the SW AP
*            encryption Encryption mode used for the SW AP
*            key            Passphrase used for the SW AP
*            channel        Channel used for the SW AP
*            ssidBcst       0: to broadcast SSID, 1: to hide SSID
*
* Returns:  Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_int32 atbm_wifi_ap_create_vif(atbm_uint8 if_id,char* ssid, int authMode, int encryption, 
	char *key, int channel, ATBM_BOOL ssidBcst, int band_width)

{

	if(key == NULL){
		wifi_StartAP_vif(if_id,(unsigned char *)ssid,strlen(ssid),NULL, 0,channel,ATBM_KEY_NONE,ssidBcst,band_width);
	}else{
		ATBM_SECURITY_TYPE key_mgmt;
		switch(authMode){
			case WLAN_WPA_AUTH_DISABLED:
			case WLAN_WPA_AUTH_NONE:
				if(encryption == WLAN_ENCRYPT_WEP){
					key_mgmt= ATBM_KEY_WEP; 
				}else if(encryption == WLAN_ENCRYPT_WEP_SHARED){
					key_mgmt= ATBM_KEY_WEP_SHARE; 
				}else{
					key_mgmt = ATBM_KEY_NONE;
				}
				break;
			case WLAN_WPA_AUTH_PSK:
	            //peterjiang@20200519, wpa need to be configed MIX, otherwis, some wireless card can not support tkip; 
				//key_mgmt = ATBM_KEY_WPA;
	            key_mgmt = ATBM_KEY_MIX;
				break;
			case WLAN_WPA2_AUTH_PSK:
				key_mgmt = ATBM_KEY_WPA2;
				break;
			case WLAN_MIX_AUTH_PSK:
				key_mgmt=ATBM_KEY_MIX;
				break;
			case WLAN_WPA_AUTH_SAE:
				key_mgmt=ATBM_KEY_SAE;
				break;
			case WLAN_WPA_AUTH_PSK_SAE:
				key_mgmt=ATBM_KEY_SAE_COMPIT;
				break;
			default:
				key_mgmt = ATBM_KEY_NONE;
		} 	
		//add Auth mode and channel 
		wifi_StartAP_vif(if_id,(unsigned char *)ssid,strlen(ssid), (unsigned char *)key, strlen(key),channel,key_mgmt,ssidBcst,band_width);
	}
	return 0;

}
atbm_int32 atbm_wifi_ap_create(char* ssid, int authMode, int encryption, 
	char *key, int channel, ATBM_BOOL ssidBcst, int bandwidth)

{
	return atbm_wifi_ap_create_vif(1,ssid,authMode,encryption,key,channel,ssidBcst, bandwidth);
}


/****************************************************************************
* Function:     wlan_get_assoc_list
*
* Purpose:      This function is used to the associated client list in SW AP mode
*
* Parameters: buf           The buffer to store the associated client list
*                    uiBufSize       size of the buffer
*
* Returns:  Returns 0 if succeed, otherwise a negative error code.

* For ioctls that take a list of MAC addresses *

******************************************************************************/

atbm_int32 atbm_wifi_get_associated_client_list_vif(atbm_uint8 if_id,atbm_void *pchBuf, unsigned int uiBufSize)
{
	WLAN_MACLIST *maclist = (WLAN_MACLIST*)pchBuf;
	struct atbmwifi_vif *priv=ATBM_NULL;

	if(if_id>=2){
		return -1;
	}

	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);

	if(priv == ATBM_NULL)
		return -1;

	atbm_memset(pchBuf, 0, uiBufSize);

	if(maclist->count >  ATBMWIFI__MAX_STA_IN_AP_MODE)
	{
		maclist->count = ATBMWIFI__MAX_STA_IN_AP_MODE;
	}	

	maclist->count = atbmwifi_get_hard_linked_macs(priv,  maclist->ea[0].mac, maclist->count);

	return 0;
}


atbm_int32 atbm_wifi_get_associated_client_list(atbm_uint8 *pchBuf, atbm_uint32 uiBufSize)
{
	return atbm_wifi_get_associated_client_list_vif(1,pchBuf, uiBufSize);
}


atbm_int32 atbmwifi_enable_lmaclog(atbm_uint32 value ){
	
	return atbmwifi_get_lmacLog_to_host(value);
}

atbm_int32 atbm_wifi_get_rssi_avg(atbm_void)
{
	return atbmwifi_get_rssi_avg();
}
atbm_int32 atbm_wifi_set_tx_time(atbm_uint32 time_period, atbm_uint32 time_transmit)
{
	return atbmwifi_set_tx_time(time_period, time_transmit);
}
atbm_int32 atbm_wifi_set_retry(atbm_uint32 retry_num, atbm_uint32 retry_time_ms)
{
	return atbmwifi_set_retry(retry_num, retry_time_ms);
}
atbm_uint32 atbm_hw_priv_chip_id(void)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;

	return hw_priv->chip_id;
}

atbm_int32 atbm_wifi_set_txpower(atbm_uint32 txpower_idx)
{
	return atbmwifi_set_txpower(txpower_idx);
}
atbm_int32 atbm_wifi_set_txpower_mode(atbm_uint32 txpower_idx)
{
	return atbmwifi_set_rate_txpower_mode(txpower_idx);
}
atbm_int32 atbm_wifi_set_tx_rate(atbm_int32 rate)
{
	return atbmwifi_set_tx_rate(rate);
}
atbm_int32 atbm_wifi_set_sgi(atbm_uint32 sgi)
{
	return atbmwifi_set_sgi(sgi);
}
atbm_int32 atbm_wifi_set_adptive(atbm_uint32 value)
{
	return atbmwifi_dev_set_adaptive(value);
}


int atbm_wifi_get_256BITSEFUSE(atbm_uint8 *data, atbm_uint32 length)
{
	int ret = 0;
	int i;
	struct atbmwifi_common *hw_priv = &g_hw_prv;;

	if((data == NULL) || (length != 32)){
		wifi_printk(WIFI_ERROR, "invalid parameter,please try again!\n");
		return -1;
	}
	
	if ((ret = wsm_get_SIGMSTAR_256BITSEFUSE(hw_priv, data, length)) == 0){
		
		wifi_printk(WIFI_ERROR, "Get efuse data:\n");
		for(i = 0; i < length; i++)
		{
			wifi_printk(WIFI_ALWAYS, "%x ", data[i]);
		}
		wifi_printk(WIFI_ALWAYS, "\n");
		return ret;
	}
	else{
		wifi_printk(WIFI_ERROR, "read efuse failed\n");
		return -1;
	}
}
int atbm_wifi_set_256BITSEFUSE(atbm_uint8 *data, atbm_uint32 length)
{
	atbm_int32 i;
	atbm_int32 ret = 0;
	struct atbmwifi_common *hw_priv = &g_hw_prv;;
	
	if((data == NULL) || (length != 32)){
		wifi_printk(WIFI_ERROR, "invalid parameter,please try again!\n");
		return -1;
	}

	if ((ret = wsm_set_SIGMSTAR_256BITSEFUSE(hw_priv, data, length)) == 0){
		
		wifi_printk(WIFI_ALWAYS, "Set efuse data:\n");
		for(i = 0; i < length; i++)
		{
			wifi_printk(WIFI_ALWAYS, "%x ", data[i]);
		}
		wifi_printk(WIFI_ALWAYS, "\n");
		return ret;
	}
	else{
		wifi_printk(WIFI_ERROR, "write efuse failed\n");
		return -1;
	}

}

void print_efuse_details(struct atbmwifi_common *hw_priv,struct efuse_headr *efuse_save)
{
	if((NULL == hw_priv) || (NULL == efuse_save))
	{
		wifi_printk(WIFI_DBG_ERROR, "Invalid ptr\n");
		return;
	}

	wifi_printk(WIFI_ALWAYS, "specific:%d\n", efuse_save->specific);
	wifi_printk(WIFI_ALWAYS, "version:%d\n", efuse_save->version);
	wifi_printk(WIFI_ALWAYS, "dcxo_trim:%d\n", efuse_save->dcxo_trim);
	wifi_printk(WIFI_ALWAYS, "delta_gain1:%d\n", efuse_save->delta_gain1);
	wifi_printk(WIFI_ALWAYS, "delta_gain2:%d\n", efuse_save->delta_gain2);
	wifi_printk(WIFI_ALWAYS, "delta_gain3:%d\n", efuse_save->delta_gain3);
	wifi_printk(WIFI_ALWAYS, "Tj_room:%d\n", efuse_save->Tj_room);
	wifi_printk(WIFI_ALWAYS, "topref_ctrl_bias_res_trim:%d\n", efuse_save->topref_ctrl_bias_res_trim);
	wifi_printk(WIFI_ALWAYS, "PowerSupplySel:%d\n", efuse_save->PowerSupplySel);
	wifi_printk(WIFI_ALWAYS, "mac:%02x:%02x:%02x:%02x:%02x:%02x\n", efuse_save->mac[0],efuse_save->mac[1],efuse_save->mac[2],
		efuse_save->mac[3],efuse_save->mac[4],efuse_save->mac[5]);
	if(hw_priv->chip_version == OCEANUS)
	{
		wifi_printk(WIFI_ALWAYS, "delta_gain1_5g :%d\n", efuse_save->delta_gain1_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain2_5g:%d\n", efuse_save->delta_gain2_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain3_5g:%d\n", efuse_save->delta_gain3_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain4_5g :%d\n", efuse_save->delta_gain4_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain5_5g:%d\n", efuse_save->delta_gain5_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain6_5g:%d\n", efuse_save->delta_gain6_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain7_5g :%d\n", efuse_save->delta_gain7_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain8_5g:%d\n", efuse_save->delta_gain8_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain9_5g:%d\n", efuse_save->delta_gain9_5g);
		wifi_printk(WIFI_ALWAYS, "delta_gain10_5g :%d\n", efuse_save->delta_gain10_5g);
	}
	wifi_printk(WIFI_ALWAYS, "pdetK1 :%d\n", efuse_save->pdetK1);
	wifi_printk(WIFI_ALWAYS, "pdetK2 :%d\n", efuse_save->pdetK2);
	wifi_printk(WIFI_ALWAYS, "pdetK3 :%d\n", efuse_save->pdetK3);
	wifi_printk(WIFI_ALWAYS, "pdetK4 :%d\n", efuse_save->pdetK4);
}


extern int wsm_efuse_change_data_cmd(struct atbmwifi_common *hw_priv, const struct efuse_headr *arg, int if_id);

int atbm_save_efuse(struct atbmwifi_common *hw_priv,struct efuse_headr *efuse_save)
{
	int ret = 0;
	int iResult=0;
	//struct atbm_vif *vif;
	struct efuse_headr efuse_bak;
	int efuseLen = 0;
	
	/*
	*LMC_STATUS_CODE__EFUSE_VERSION_CHANGE	failed because efuse version change  
	*LMC_STATUS_CODE__EFUSE_FIRST_WRITE, 		failed because efuse by first write   
	*LMC_STATUS_CODE__EFUSE_PARSE_FAILED,		failed because efuse data wrong, cannot be parase
	*LMC_STATUS_CODE__EFUSE_FULL,				failed because efuse have be writen full
	*/
	if(IS_OCEANUS_LITE(hw_priv->chip_id))
		efuseLen = sizeof(struct efuse_headr);//oceanuslite
	else if(IS_OCEANUS(hw_priv->chip_id))
		efuseLen = sizeof(struct efuse_headr_mid);//oceanus
	else
		efuseLen = sizeof(struct efuse_headr_old);//cronus/cronuslite/demeter

	ret = wsm_efuse_change_data_cmd(hw_priv, efuse_save,0);
	if (ret == LMC_STATUS_CODE__EFUSE_FIRST_WRITE)
	{
		wifi_printk(WIFI_DBG_ERROR, "first write\n");
		iResult = -3;
	}else if (ret == LMC_STATUS_CODE__EFUSE_PARSE_FAILED)
	{
		wifi_printk(WIFI_DBG_ERROR, "parse failed\n");
		iResult = -4;
	}else if (ret == LMC_STATUS_CODE__EFUSE_FULL)
	{
		wifi_printk(WIFI_DBG_ERROR, "efuse full\n");
		iResult = -5;
	}else if (ret == LMC_STATUS_CODE__EFUSE_VERSION_CHANGE)
	{
		wifi_printk(WIFI_DBG_ERROR, "efuse version change\n");
		iResult = -6;
	}else
	{
		iResult = 0;
	}
	if (iResult == 0)
	{
		//frame_hexdump("efuse_d", efuse_save, sizeof(struct efuse_headr));
		memset(&efuse_bak,0,sizeof(struct efuse_headr));
		wsm_get_efuse_data(hw_priv,(void *)&efuse_bak, sizeof(struct efuse_headr));
	
		if(efuse_bak.specific != 0)
		{
			//sigmastar oid
			efuse_save->specific = efuse_bak.specific;
		}
	
		if(memcmp((void *)&efuse_bak, efuse_save, efuseLen) !=0)
	{
			wifi_printk(WIFI_DBG_ERROR, "efuse_write:\n");
			print_efuse_details(hw_priv, efuse_save);
			wifi_printk(WIFI_DBG_ERROR, "efuse_read:\n");
			print_efuse_details(hw_priv, &efuse_bak);
		iResult = -2;
	}else
	{
		iResult = 0;
			memcpy(&hw_priv->efuse, &efuse_bak, sizeof(struct efuse_headr));
		}
	}

	return iResult;
}

/*
txpower_idx: [-16:16] -> [-8:0.5:8]dB -> [-80:5:80]/10 dB
*/
atbm_int32 atbm_wifi_set_rate_txpower_mode(atbm_int32 txpower_idx)
{
	return atbmwifi_set_rate_txpower_mode(txpower_idx);
}

int atbm_wifi_get_chip_temperature(int *temperature){
	struct Tjroom_temperature_t tjroom;

	if(atbmwifi_get_Tjroom(&tjroom))
		return -1;

	*temperature = (int)tjroom.tempC;

	return 0;
}
int atbmwifi_get_cca_threshold(int *cca)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int ret = 0;
	ret = wsm_get_cca_threshold(hw_priv,cca,sizeof(int));
	return ret;
}





/*************************************************************************************
fwcmd cmd

**************************************************************************************/

atbm_int32 atbm_wifi_ioctl_fwcmd(int cmd_len,char *cmd)
{
	int ret = 0;
	struct atbmwifi_common *hw_priv = &g_hw_prv;

	ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,
				cmd, cmd_len, 0);

	return ret;

}



/*************************************************************************************

**************                  Manufacturing test functions                                                     *********

**************************************************************************************/

atbm_void  atbm_wifi_mfg_start(atbm_void)
{
	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_start()\n");
	return;
}


/**************************************************************************************
* Function:     atbm_wifi_mfg_set_pktTxBG
*
* Purpose:      This function is used to perform manufacturing 11b/g continuous TX test
*
* Parameters:   channel       Channel used for TX
*               	  rate          11b/g rate used for TX
*               	  powerValue    Output power index, -1 means default power
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
****************************************************************************************/
atbm_int32 atbm_wifi_mfg_set_pktTxBG(WLAN_CHANNEL channel, WLAN_RATE rate, atbm_int32 powerValue)
{
	atbm_int32 rate_val = 0;

	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_set_pktTxBG()\n");
	
	if(channel < 1 || channel > 14){
		wifi_printk(WIFI_DBG_ERROR, "invalid channel! %d\n", channel);
		return -1;
	}

	switch(rate){
		//11b
		case WLAN_RATE_1M: rate_val = 10;
		break;
		case WLAN_RATE_2M: rate_val = 20;
		break;
		case WLAN_RATE_5M5: rate_val = 55;
		break;
		case WLAN_RATE_11M: rate_val = 110;
		break;
		//11g
		case WLAN_RATE_6M: rate_val = 60;
		break;
		case WLAN_RATE_9M: rate_val = 90;
		break;
		case WLAN_RATE_12M: rate_val = 120;
		break;
		case WLAN_RATE_18M: rate_val = 180;
		break;
		case WLAN_RATE_24M: rate_val = 240;
		break;
		case WLAN_RATE_36M: rate_val = 360;
		break;
		case WLAN_RATE_48M: rate_val = 480;
		break;
		case WLAN_RATE_54M: rate_val = 540;
		break;

		default:
			wifi_printk(WIFI_DBG_ERROR, "invalid rate! %d\n", rate);
			return -1;			
	}
	
	//txpower_idx: [-16:16] -> [-8:0.5:8]dB -> [-80:5:80]/10 dB
	if(powerValue > 16 || powerValue < -16){
		wifi_printk(WIFI_DBG_ERROR, "invalid txpower index! %d\n", powerValue);
		return -1;
	}
	
	if(atbm_wifi_set_rate_txpower_mode(powerValue) < 0){
		wifi_printk(WIFI_DBG_ERROR, "set rate txpower mode failed! %d\n", powerValue);
		return -1;
	}
/*
	if(atbm_etf_start_tx(channel, rate_val, 0, 0) < 0){
		wifi_printk(WIFI_DBG_ERROR, "start tx bg failed!\n");
		return -1;
	}
*/
	return 0;
}


/***********************************************************************************
* Function:     atbm_wifi_mfg_set_PktTxN
*
* Purpose:      This function is used to perform manufacturing 11n continuous TX test
*
* Parameters:   channel       Channel used for TX
*              	   rate          11n rate used for TX
*               	  powerValue    Output power index, -1 means default power
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
************************************************************************************/
atbm_int32 atbm_wifi_mfg_set_PktTxN(WLAN_CHANNEL channel, WLAN_RATE rate, atbm_int32 powerValue)
{
	atbm_int32 rate_val = 0;

	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_set_PktTxN()\n");
	
	if(channel < 1 || channel > 14){
		wifi_printk(WIFI_DBG_ERROR, "invalid channel! %d\n", channel);
		return -1;
	}
	
	switch(rate){
		case WLAN_MCS_RATE_0: rate_val = 65;
		break;
		case WLAN_MCS_RATE_1: rate_val = 130;
		break;
		case WLAN_MCS_RATE_2: rate_val = 195;
		break;
		case WLAN_MCS_RATE_3: rate_val = 260;
		break;
		case WLAN_MCS_RATE_4: rate_val = 390;
		break;
		case WLAN_MCS_RATE_5: rate_val = 520;
		break;
		case WLAN_MCS_RATE_6: rate_val = 585;
		break;
		case WLAN_MCS_RATE_7: rate_val = 650;
		break;
		
		default:
			wifi_printk(WIFI_DBG_ERROR, "invalid rate! %d\n", rate);
			return -1;			
	}

	//txpower_idx: [-16:16] -> [-8:0.5:8]dB -> [-80:5:80]/10 dB
	if(powerValue > 16 || powerValue < -16){
		wifi_printk(WIFI_DBG_ERROR, "invalid txpower index! %d\n", powerValue);
		return -1;
	}

	if(atbm_wifi_set_rate_txpower_mode(powerValue) < 0){
		wifi_printk(WIFI_DBG_ERROR, "set rate txpower mode failed! %d\n", powerValue);
		return -1;
	}
/*
	if(atbm_etf_start_tx(channel, rate_val, 1, 0) < 0){
		wifi_printk(WIFI_DBG_ERROR, "start tx bg failed!\n");
		return -1;
	}
*/
	return 0;
}

atbm_int32 atbm_wifi_mfg_PT_Test(atbm_uint8 if_id,/*atbm_int32 targetFreq, atbm_int32 rssiFilter, atbm_int32 evmFilter, atbm_int32 cableLoss, */atbm_int32 isWriteEfuse)
{

	atbm_etf_PT_Test_start(if_id,/*targetFreq, rssiFilter, evmFilter, cableLoss, */isWriteEfuse);
	
	
	return 0;
}


/****************************************************************************
* Function:     atbm_wifi_mfg_CarrierTone
*
* Purpose:      This function is used to perform manufacturing non-modulation TX test
*
* Parameters:   channel       Channel used for test
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_int32 atbm_wifi_mfg_CarrierTone(WLAN_CHANNEL channel)
{
	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_CarrierTone()\n");
	
	if(channel < 1 || channel > 165){
		wifi_printk(WIFI_DBG_ERROR, "invalid channel! %d\n", channel);
		return -1;
	}

	if(atbm_etf_start_tx_single_tone(channel) < 0){
		wifi_printk(WIFI_DBG_ERROR, "start tx CarrierTone failed!\n");
		return -1;
	}

	return 0;
}

int atbm_wifi_etf_start_tx(int channel,int mode, int rateIdx,int  bw, int chOff, int ldpc, int packetLen,int precom)
{
	return atbm_etf_start_tx(channel,mode,  rateIdx,  bw,  chOff,  ldpc,  packetLen, precom);
}
int atbm_wifi_etf_stop_tx()
{
	return atbm_etf_stop_tx();
}
int atbm_wifi_etf_start_rx(int channel ,int bw, int chOff, int mode)
{
	return atbm_etf_start_rx(channel , bw,  chOff, mode);
}
int atbm_wifi_etf_stop_rx(get_result_rx_data *rx_data)
{
	return atbm_etf_stop_rx(rx_data);
}




/****************************************************************************
* Function:     atbm_wifi_mfg_set_PktRxMode
*
* Purpose:      This function  is used to perform manufacturing RX test
*
* Parameters:   channel     Channel used for RX
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_int32 atbm_wifi_mfg_set_PktRxMode(WLAN_CHANNEL channel)
{
	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_set_PktRxMode()\n");

	if(channel < 1 || channel > 14){
		wifi_printk(WIFI_DBG_ERROR, "invalid channel! %d\n", channel);
		return -1;
	}

	if(atbm_etf_start_rx(channel, 0, 0, 0) < 0){
		wifi_printk(WIFI_DBG_ERROR, "start etf rx failed!\n");
		return -1;
	}
	
	return 0;
}


/****************************************************************************
* Function:     atbm_wifi_mfg_get_RxPkt
*
* Purpose:      This function is used to get received packet count
*
* Parameters:   uiCount     Received packet count
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_int32 atbm_wifi_mfg_get_RxPkt(atbm_uint32* uiCount)
{
	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_get_RxPkt()\n");
	return 0;
}



/****************************************************************************
* Function:     atbm_wifi_mfg_stop
*
* Purpose:      This function is used to stop manufacturing test
*
* Parameters:   None
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_int32 atbm_wifi_mfg_stop(atbm_void)
{
	wifi_printk(WIFI_ALWAYS, "atbm_wifi_mfg_stop()\n");

	atbm_etf_stop_rx(NULL);
	atbm_etf_stop_tx();
	return 0;
}
#if ATBM_SUPPORT_SMARTCONFIG
extern atbm_void atbm_ht_smt_setting(atbm_void);
atbm_uint8 atbm_smartconfig_start(void)
{
	/*Station if_id ==0*/
	int if_id=0;
	struct smartconfig_config st_cfg = 
	{
		.type = CONFIG_TP_ATBM_SMART,
		.magic_cnt = 1,
		.magic_time = 70,
		.payload_time = 12000,
	};

	atbm_ht_smt_setting();
    smartconfig_start(&st_cfg,if_id);

	return 0;
}

atbm_uint8 atbm_smartconfig_stop(void)
{
	/*Station if_id ==0*/
	int if_id=0;

    smartconfig_stop(if_id);

	return 0;
}
#endif
#if CONFIG_WPS
/****************************************************************************
* Function:     atbmwps_start_pbc
*
* Purpose:      This function is used to start wps->pbc mode
*
* Parameters:   None
*
* Returns:      Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_uint8 atbm_wpspbc_start(ATBM_WIFI_MODE AP_sta_mode)
{
	int ret;
	int if_id;
	struct atbmwifi_vif *priv=ATBM_NULL;
	switch (AP_sta_mode){
			case ATBM_NL80211_IFTYPE_STATION:
			case ATBM_NL80211_IFTYPE_P2P_CLIENT:
				if_id=0;
				break;
			case ATBM_NL80211_IFTYPE_AP:
			case ATBM_NL80211_IFTYPE_P2P_GO:
				if_id=1;
				break;
			default:
				wifi_printk(WIFI_ALWAYS,"Mode cant support,Pls check it !!!\n");
				return -1;
	}	
	atbm_wifi_on(AP_sta_mode);
	priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	ret=atbmwps_start_pbc(priv,ATBM_NULL);
	return ret;
}

/****************************************************************************
* Function: 	atbmwps_start_pin
*
* Purpose:		 This function is used to start wps->pin mode
*
* Parameters:	None
*
* Returns:		Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_uint8 atbm_wpspin_start(ATBM_WIFI_MODE AP_sta_mode,const char *pin)
{
	int ret;
	int if_id;
	struct atbmwifi_vif *priv=ATBM_NULL;
	switch (AP_sta_mode){
			case ATBM_NL80211_IFTYPE_STATION:
			case ATBM_NL80211_IFTYPE_P2P_CLIENT:
				if_id=0;
				break;
			case ATBM_NL80211_IFTYPE_AP:
			case ATBM_NL80211_IFTYPE_P2P_GO:
				if_id=1;
				break;
			default:
				wifi_printk(WIFI_ALWAYS,"Mode cant support,Pls check it !!!\n");
				return -1;
	}	
	atbm_wifi_on(AP_sta_mode);
	priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	ret = atbmwps_start_pin(priv, pin, NULL, 0);
	return ret;
}


/****************************************************************************
* Function: 	atbmwps_cancel
*
* Purpose:		This function is used to cancel wps func
*
* Parameters:	None
*
* Returns:		Returns 0 if succeed, otherwise a negative error code.
******************************************************************************/
atbm_uint8 atbm_wpsmode_cancel(ATBM_WIFI_MODE AP_sta_mode)
{
	int ret;
	int if_id;
	struct atbmwifi_vif *priv=ATBM_NULL;
	switch (AP_sta_mode){
			case ATBM_NL80211_IFTYPE_STATION:
			case ATBM_NL80211_IFTYPE_P2P_CLIENT:
				if_id=0;
				break;
			case ATBM_NL80211_IFTYPE_AP:
			case ATBM_NL80211_IFTYPE_P2P_GO:
				if_id=1;
				break;
			default:
				wifi_printk(WIFI_ALWAYS,"Mode cant support,Pls check it !!!\n");
				return -1;
	}	
	priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
	ret = atbmwps_cancel(priv);
	atbm_wifi_off(AP_sta_mode);
	return ret;
}
#endif

#if BENTU_OS
/****************************************************************************
* Function:   	atbm_wifi_get_if_status
*
* Purpose:   	This function is used to get interface setup status                   
*
* Parameters: if_id     0: Sta interface, 1 AP interface
*
* Returns:  1:interface on, 0:interface off.
****************************************************************************/
ATBM_WIFI_IFACE_STATE atbm_wifi_get_if_status(ATBM_WIFI_MODE mode)
{
    int if_id = -1;
    struct atbmwifi_vif *priv;
    
    if((mode == ATBM_WIFI_STA_MODE) || (mode == ATBM_WIFI_P2P_CLIENT)){
        if_id = 0;
    }else if((mode == ATBM_WIFI_AP_MODE) || (mode == ATBM_WIFI_P2P_GO)){
        if_id = 1;
    }else{
        wifi_printk(WIFI_ALWAYS,"%s not support mode %d\n", __func__, mode);
        return -1;//ATBM_WIFI_IFACE_ERR;
    }
    
    priv = atbm_wifi_vif_get(if_id);
    if(priv == ATBM_NULL){
        wifi_printk(WIFI_ALWAYS,"%s iface(%d) is not init\n", __func__, if_id);
        return -1;//ATBM_WIFI_IFACE_ERR;
    }

    if(priv->iftype == ATBM_NUM_NL80211_IFTYPES){
        return 0;//ATBM_WIFI_IFACE_OFF;
    }else{
        return 1;//ATBM_WIFI_IFACE_ON;
    }
}
#endif

#if CONFIG_P2P
/*  if all interface is occupied, then stop AP mode first */
struct atbmwifi_vif * p2p_get_available_ifpriv(){
	return _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_start
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_start()
{
	int ret = 0;
	struct atbmwifi_vif *priv = p2p_get_available_ifpriv();
	g_hw_prv.p2p_if_id = priv->if_id;

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}
	atbm_p2p_start(priv);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_find
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_find(int timeout)
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	ret = atbm_p2p_find_only(priv, timeout);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_find
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_find_accept(int go_intent)
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	ret = atbm_p2p_find_wait_connect(priv, go_intent);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_find_stop
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_find_stop(int timeout)
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	atbm_p2p_stop_find(priv);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_find_stop
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_listen_accept(int go_intent, int channel)
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	atbm_p2p_listen_wait_connect(priv, go_intent, channel);
_error:
	return ret;
}


/****************************************************************************
* Function: 	atbm_wifi_p2p_show_peers
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_show_peers()
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	atbm_p2p_get_peers(priv);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_go_start
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_go_start()
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	atbm_p2p_go_start(priv);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_go_start
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_go_stop()
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	atbm_p2p_go_stop(priv);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_connect
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_connect(atbm_uint8 *mac, int go_intent)
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	atbm_p2p_stop_find(priv);
	atbm_SleepMs(200);
	ret = atbm_p2p_auto_connect(priv, mac, go_intent);
_error:
	return ret;
}

/****************************************************************************
* Function: 	atbm_wifi_p2p_stop
*
* Purpose:		This function is used to create p2p main task
*
* Parameters:	None
*
* Returns: None
******************************************************************************/
int atbm_wifi_p2p_stop()
{
	int ret = 0;
	struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv, g_hw_prv.p2p_if_id);

	if(priv == ATBM_NULL){
		wifi_printk(WIFI_ALWAYS, "p2p:error, priv is NULL\n");
		ret = -1;
		goto _error;
	}

	ret = atbm_p2p_deinit(priv);
_error:
	return ret;
}
#endif

atbm_int8 atbm_wifi_get_bssid(atbm_uint8 *bssid, atbm_int32 if_id)
{
    struct atbmwifi_vif *priv;

    priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);
    if(priv == ATBM_NULL){
        wifi_printk(WIFI_ALWAYS,"%s priv is null\n", __func__);
        return -1;
    }

    //get station connection status
    if((bssid==ATBM_NULL) || (atbm_wifi_isconnected(if_id) == 0)){
        return -1;
    }

    atbm_memcpy(bssid, priv->bssid, ATBM_ETH_ALEN);
    
    return 0;    
}


char MCS_LUT_20UL_OFDM_5G[OFDM_20M_INDEX_MAX] = {	
0x50, //6M/MCS0 /MCS32
0x4C, //9M/
0x4C, //12M/MCS1/
0x48, //18M/MCS2/
0x48, //24M/MCS3/
0x44, //36M/MCS4/
0x44, //48M/MCS5/
0x42, //54M/MCS6/
0x40,  //MCS7/
0x50,//VHT MCS0
0x4C,//VHT MCS1
0x48,//VHT MCS2
0x48,//VHT MCS3
0x44,//VHT MCS4
0x44,//VHT MCS5
0x42,//VHT MCS6
0x40,//VHT MCS7
0x40,//VHT MCS8
0x3C,//VHT MCS9
0x50,//SU/ER_SU242 MCS0
0x4C,//SU/ER_SU242 MCS1
0x48,//SU/ER_SU242 MCS2
0x48,//SU MCS3
0x44,//SU MCS4
0x44,//SU MCS5
0x42,//SU MCS6
0x40,//SU MCS7
0x40,//SU MCS8
0x3C,//SU MCS9
0x38,//SU MCS10
0x34,//SU MCS11
};

char MCS_LUT_40M_OFDM_5G[OFDM_40M_INDEX_MAX] = {	
0x4C, //6M/MCS0 /MCS32
0x44, //9M/
0x44, //12M/MCS1/
0x40, //18M/MCS2/
0x40, //24M/MCS3/
0x3C, //36M/MCS4/
0x3C, //48M/MCS5/
0x38, //54M/MCS6/
0x36,  //MCS7/
0x4C,//VHT MCS0
0x44,//VHT MCS1
0x40,//VHT MCS2
0x40,//VHT MCS3
0x3C,//VHT MCS4
0x3C,//VHT MCS5
0x38,//VHT MCS6
0x36,//VHT MCS7
0x2C,//VHT MCS8
0x2C,//VHT MCS9
0x4C,//SU/ER_SU242 MCS0
0x44,//SU/ER_SU242 MCS1
0x40,//SU/ER_SU242 MCS2
0x40,//SU MCS3
0x3C,//SU MCS4
0x3C,//SU MCS5
0x38,//SU MCS6
0x36,//SU MCS7
0x2C,//SU MCS8
0x2C,//SU MCS9
0x20,//SU MCS10
0x20,//SU MCS11
};

char MCS_LUT_20M_Modify[OFDM_20M_INDEX_MAX] = {	
0x54,//1M/2M/
0x54,//5.5M/11M/
0x54, //6M/MCS0 /MCS32
0x50, //9M/
0x4C, //12M/MCS1/
0x4C, //18M/MCS2/
0x4C, //24M/MCS3/
0x4C, //36M/MCS4/
0x4C, //48M/MCS5/
0x48, //54M/MCS6/
0x48,  //MCS7/
0x54,//VHT MCS0
0x4C,//VHT MCS1
0x4C,//VHT MCS2
0x4C,//VHT MCS3
0x4C,//VHT MCS4
0x4C,//VHT MCS5
0x48,//VHT MCS6
0x48,//VHT MCS7
0x44,//VHT MCS8
0x44,//VHT MCS9
0x54,//SU/ER_SU242 MCS0
0x4C,//SU/ER_SU242 MCS1
0x4C,//SU/ER_SU242 MCS2
0x4C,//SU MCS3
0x4C,//SU MCS4
0x4C,//SU MCS5
0x48,//SU MCS6
0x48,//SU MCS7
0x44,//SU MCS8
0x44,//SU MCS9
0x40,//SU MCS10
0x40,//SU MCS11

						};

char MCS_LUT_20M_delta_mode[OFDM_20M_INDEX_MAX] = {
0x0,//1M/2M			
0x0,//5.5M/11M	
0x0,//6M	MCS0/MCS32	
0x0,//9M	?a?a			
0x0,//12M	MCS1		
0x0,//18M	MCS2		
0x0,//24M	MCS3		
0x0,//36M	MCS4		
0x0,//48M	MCS5		
0x0,//54M	MCS6		
0x0,//MCS7			
0x0,//VHT_MCS0		
0x0,//VHT_MCS1		
0x0,//VHT_MCS2		
0x0,//VHT_MCS3		
0x0,//VHT_MCS4		
0x0,//VHT_MCS5		
0x0,//VHT_MCS6		
0x0,//VHT_MCS7		
0x0,//VHT_MCS8		
0x0,//VHT_MCS9		
0x0,//HE-SU_MCS0	MCS0
0x0,//HE-SU_MCS1	MCS1
0x0,//HE-SU_MCS2	MCS2
0x0,//HE-SU_MCS3	
0x0,//HE-SU_MCS4	
0x0,//HE-SU_MCS5	
0x0,//HE-SU_MCS6	
0x0,//HE-SU_MCS7	
0x0,//HE-SU_MCS8	
0x0,//HE-SU_MCS9	
0x0,//HE-SU_MCS10	
0x0,//HE-SU_MCS11
};
						
char MCS_LUT_20M_delta_bw[OFDM_20M_INDEX_MAX] = {	
0x0,//1M/2M			
0x0,//5.5M/11M	
0x0,//6M	MCS0/MCS32	
0x0,//9M	?a?a			
0x0,//12M	MCS1		
0x0,//18M	MCS2		
0x0,//24M	MCS3		
0x0,//36M	MCS4		
0x0,//48M	MCS5		
0x0,//54M	MCS6		
0x0,//MCS7			
0x0,//VHT_MCS0		
0x0,//VHT_MCS1		
0x0,//VHT_MCS2		
0x0,//VHT_MCS3		
0x0,//VHT_MCS4		
0x0,//VHT_MCS5		
0x0,//VHT_MCS6		
0x0,//VHT_MCS7		
0x0,//VHT_MCS8		
0x0,//VHT_MCS9		
0x0,//HE-SU_MCS0	MCS0
0x0,//HE-SU_MCS1	MCS1
0x0,//HE-SU_MCS2	MCS2
0x0,//HE-SU_MCS3	
0x0,//HE-SU_MCS4	
0x0,//HE-SU_MCS5	
0x0,//HE-SU_MCS6	
0x0,//HE-SU_MCS7	
0x0,//HE-SU_MCS8	
0x0,//HE-SU_MCS9	
0x0,//HE-SU_MCS10	
0x0,//HE-SU_MCS11
};

char MCS_LUT_40M_Modify[OFDM_40M_INDEX_MAX] = {	

0x54, //6M/MCS0 /MCS32
0x50, //9M/
0x4C, //12M/MCS1/
0x4C, //18M/MCS2/
0x4C, //24M/MCS3/
0x4C, //36M/MCS4/
0x4C, //48M/MCS5/
0x48, //54M/MCS6/
0x48,  //MCS7/
0x54,//VHT MCS0
0x4C,//VHT MCS1
0x4C,//VHT MCS2
0x4C,//VHT MCS3
0x4C,//VHT MCS4
0x4C,//VHT MCS5
0x48,//VHT MCS6
0x48,//VHT MCS7
0x44,//VHT MCS8
0x44,//VHT MCS9
0x54,//SU/ER_SU242 MCS0
0x4C,//SU/ER_SU242 MCS1
0x4C,//SU/ER_SU242 MCS2
0x4C,//SU MCS3
0x4C,//SU MCS4
0x4C,//SU MCS5
0x48,//SU MCS6
0x48,//SU MCS7
0x44,//SU MCS8
0x44,//SU MCS9
0x40,//SU MCS10
0x40,//SU MCS11

						};

char MCS_LUT_40M_delta_mode[OFDM_40M_INDEX_MAX] = {	
0x0,//6M	MCS0/MCS32	
0x0,//9M	?a?a			
0x0,//12M	MCS1		
0x0,//18M	MCS2		
0x0,//24M	MCS3		
0x0,//36M	MCS4		
0x0,//48M	MCS5		
0x0,//54M	MCS6		
0x0,//MCS7			
0x0,//VHT_MCS0		
0x0,//VHT_MCS1		
0x0,//VHT_MCS2		
0x0,//VHT_MCS3		
0x0,//VHT_MCS4		
0x0,//VHT_MCS5		
0x0,//VHT_MCS6		
0x0,//VHT_MCS7		
0x0,//VHT_MCS8		
0x0,//VHT_MCS9		
0x0,//HE-SU_MCS0	MCS0
0x0,//HE-SU_MCS1	MCS1
0x0,//HE-SU_MCS2	MCS2
0x0,//HE-SU_MCS3	
0x0,//HE-SU_MCS4	
0x0,//HE-SU_MCS5	
0x0,//HE-SU_MCS6	
0x0,//HE-SU_MCS7	
0x0,//HE-SU_MCS8	
0x0,//HE-SU_MCS9	
0x0,//HE-SU_MCS10	
0x0,//HE-SU_MCS11
};
						
char MCS_LUT_40M_delta_bw[OFDM_40M_INDEX_MAX] = {	
0x0,//6M	MCS0/MCS32	
0x0,//9M	?a?a			
0x0,//12M	MCS1		
0x0,//18M	MCS2		
0x0,//24M	MCS3		
0x0,//36M	MCS4		
0x0,//48M	MCS5		
0x0,//54M	MCS6		
0x0,//MCS7			
0x0,//VHT_MCS0		
0x0,//VHT_MCS1		
0x0,//VHT_MCS2		
0x0,//VHT_MCS3		
0x0,//VHT_MCS4		
0x0,//VHT_MCS5		
0x0,//VHT_MCS6		
0x0,//VHT_MCS7		
0x0,//VHT_MCS8		
0x0,//VHT_MCS9		
0x0,//HE-SU_MCS0	MCS0
0x0,//HE-SU_MCS1	MCS1
0x0,//HE-SU_MCS2	MCS2
0x0,//HE-SU_MCS3	
0x0,//HE-SU_MCS4	
0x0,//HE-SU_MCS5	
0x0,//HE-SU_MCS6	
0x0,//HE-SU_MCS7	
0x0,//HE-SU_MCS8	
0x0,//HE-SU_MCS9	
0x0,//HE-SU_MCS10	
0x0,//HE-SU_MCS11
};
 char MCS_LUT_20M_Modify_Cronus[CRONUS_OFDM_INDEX_MAX] = {	
 
							0x48,//1M/2M/
							0x48,//5.5M/11M/
							0x44, //6M/MCS0 /
							0x44, //9M/
							0x40, //12M/MCS1/
							0x40, //18M/MCS2/
							0x3C, //24M/MCS3/
							0x3C, //36M/MCS4/
							0x3C, //48M/MCS5/
							0x3C, //54M/MCS6/
							0x38,  //MCS7/
							0x44,//SU/ER_SU242 MCS0
							0x44,//SU/ER_SU242 MCS1
							0x40,//SU/ER_SU242 MCS2
							0x40,//SU MCS3
							0x3C,//SU MCS4
							0x3C,//SU MCS5
							0x3C,//SU MCS6
							0x38,//SU MCS7
							0x38,//SU MCS8
							0x38,//SU MCS9
							0x34,//SU MCS10
							0x34,//SU MCS11
						};

char MCS_LUT_20M_delta_mode_Cronus[CRONUS_OFDM_INDEX_MAX] = {	
							0x0,//1M/2M/
							0x0,//5.5M/11M/
							0x0, //6M/MCS0 /
							0x0, //9M/
							0x0, //12M/MCS1/
							0x0, //18M/MCS2/
							0x0, //24M/MCS3/
							0x0, //36M/MCS4/
							0x0, //48M/MCS5/
							0x0, //54M/MCS6/
							0x0,  //MCS7/
							0x0,//SU/ER_SU242 MCS0
							0x0,//SU/ER_SU242 MCS1
							0x0,//SU/ER_SU242 MCS2
							0x0,//SU MCS3
							0x0,//SU MCS4
							0x0,//SU MCS5
							0x0,//SU MCS6
							0x0,//SU MCS7
							0x0,//SU MCS8
							0x0,//SU MCS9
							0x0,//SU MCS10
							0x0,//SU MCS11
						};
						
char MCS_LUT_20M_delta_bw_Cronus[CRONUS_OFDM_INDEX_MAX] = {	
							0x0,//1M/2M/
							0x0,//5.5M/11M/
							0x0, //6M/MCS0 /
							0x0, //9M/
							0x0, //12M/MCS1/
							0x0, //18M/MCS2/
							0x0, //24M/MCS3/
							0x0, //36M/MCS4/
							0x0, //48M/MCS5/
							0x0, //54M/MCS6/
							0x0,  //MCS7/
							0x0,//SU/ER_SU242 MCS0
							0x0,//SU/ER_SU242 MCS1
							0x0,//SU/ER_SU242 MCS2
							0x0,//SU MCS3
							0x0,//SU MCS4
							0x0,//SU MCS5
							0x0,//SU MCS6
							0x0,//SU MCS7
							0x0,//SU MCS8
							0x0,//SU MCS9
							0x0,//SU MCS10
							0x0,//SU MCS11
						};


const char MCS_LUT_40M_Cronus[CRONUS_OFDM_INDEX_MAX] = {	

							0x48, //1M/2M/
							0x48, //5.5M/11M/
							0x44, //6M/MCS0 /
							0x44, //9M/
							0x40, //12M/MCS1/
							0x40, //18M/MCS2/
							0x3C, //24M/MCS3/
							0x3C, //36M/MCS4/
							0x3C, //48M/MCS5/
							0x3C, //54M/MCS6/
							0x38,  //MCS7/
							0x44,//SU MCS0
							0x44,//SU MCS1
							0x40,//SU MCS2
							0x40,//SU MCS3
							0x3C,//SU MCS4
							0x3C,//SU MCS5
							0x3C,//SU MCS6
							0x38,//SU MCS7
							0x38,//SU MCS8
							0x38,//SU MCS9
							0x34,//SU MCS10
							0x34,//SU MCS11

						};	
char MCS_LUT_40M_Modify_Cronus[CRONUS_OFDM_INDEX_MAX] = {	

							0x48,//1M/2M/
							0x48,//5.5M/11M/
							0x44, //6M/MCS0 /
							0x44, //9M/
							0x40, //12M/MCS1/
							0x40, //18M/MCS2/
							0x3C, //24M/MCS3/
							0x3C, //36M/MCS4/
							0x3C, //48M/MCS5/
							0x3C, //54M/MCS6/
							0x38,  //MCS7/
							0x44,//SU/ER_SU242 MCS0
							0x44,//SU/ER_SU242 MCS1
							0x40,//SU/ER_SU242 MCS2
							0x40,//SU MCS3
							0x3C,//SU MCS4
							0x3C,//SU MCS5
							0x3C,//SU MCS6
							0x38,//SU MCS7
							0x38,//SU MCS8
							0x38,//SU MCS9
							0x34,//SU MCS10
							0x34,//SU MCS11

						};

char MCS_LUT_40M_delta_mode_Cronus[CRONUS_OFDM_INDEX_MAX] = {	
							0x0,//1M/2M/
							0x0,//5.5M/11M/
							0x0, //6M/MCS0 /
							0x0, //9M/
							0x0, //12M/MCS1/
							0x0, //18M/MCS2/
							0x0, //24M/MCS3/
							0x0, //36M/MCS4/
							0x0, //48M/MCS5/
							0x0, //54M/MCS6/
							0x0,  //MCS7/
							0x0,//SU/ER_SU242 MCS0
							0x0,//SU/ER_SU242 MCS1
							0x0,//SU/ER_SU242 MCS2
							0x0,//SU MCS3
							0x0,//SU MCS4
							0x0,//SU MCS5
							0x0,//SU MCS6
							0x0,//SU MCS7
							0x0,//SU MCS8
							0x0,//SU MCS9
							0x0,//SU MCS10
							0x0,//SU MCS11
						};
						
char MCS_LUT_40M_delta_bw_Cronus[CRONUS_OFDM_INDEX_MAX] = {	
							0x0,//1M/2M/
							0x0,//5.5M/11M/
							0x0, //6M/MCS0 /
							0x0, //9M/
							0x0, //12M/MCS1/
							0x0, //18M/MCS2/
							0x0, //24M/MCS3/
							0x0, //36M/MCS4/
							0x0, //48M/MCS5/
							0x0, //54M/MCS6/
							0x0,  //MCS7/
							0x0,//SU/ER_SU242 MCS0
							0x0,//SU/ER_SU242 MCS1
							0x0,//SU/ER_SU242 MCS2
							0x0,//SU MCS3
							0x0,//SU MCS4
							0x0,//SU MCS5
							0x0,//SU MCS6
							0x0,//SU MCS7
							0x0,//SU MCS8
							0x0,//SU MCS9
							0x0,//SU MCS10
							0x0,//SU MCS11
						};
							
					
//---------------Oceanus lite -------------
#if defined(MIFI_LOWPOWER) && MIFI_LOWPOWER
s8 MCS_LUT_20M_OFDM_NEW[OFDM_20M_INDEX_MAX_NEW] = {	
0x28,//1M/2M/
0x28,//5.5M/11M/
0x28, //6M
0x28, //9M/
0x28, //12M
0x28, //18M
0x28, //24M
0x28, //36M
0x28, //48M
0x28, //54M
0x28,  //MCS0/MCS32
0x28,  //MCS1/
0x28,  //MCS2/
0x28,  //MCS3/
0x28,  //MCS4/
0x28,  //MCS5/
0x28,  //MCS6/
0x28,  //MCS7/
0x28,//VHT MCS0
0x28,//VHT MCS1
0x28,//VHT MCS2
0x28,//VHT MCS3
0x28,//VHT MCS4
0x28,//VHT MCS5
0x28,//VHT MCS6
0x28,//VHT MCS7
0x28,//VHT MCS8
0x28,//VHT MCS9
0x28,//SU MCS0
0x28,//SU MCS1
0x28,//SU MCS2
0x28,//SU MCS3
0x28,//SU MCS4
0x28,//SU MCS5
0x28,//SU MCS6
0x28,//SU MCS7
0x28,//SU MCS8
0x28,//SU MCS9
0x28,//SU MCS10
0x28,//SU MCS11
0x28,//ER_SU242 MCS0
0x28,//ER_SU242 MCS1
0x28,//ER_SU242 MCS2
};

s8 MCS_LUT_40M_OFDM_NEW[OFDM_40M_INDEX_MAX_NEW] = {	
0x28, //6M
0x28, //9M/
0x28, //12M
0x28, //18M
0x28, //24M
0x28, //36M
0x28, //48M
0x28, //54M
0x28,  //MCS0/MCS32
0x28,  //MCS1/
0x28,  //MCS2/
0x28,  //MCS3/
0x28,  //MCS4/
0x28,  //MCS5/
0x28,  //MCS6/
0x28,  //MCS7/
0x28,//VHT MCS0
0x28,//VHT MCS1
0x28,//VHT MCS2
0x28,//VHT MCS3
0x28,//VHT MCS4
0x28,//VHT MCS5
0x28,//VHT MCS6
0x28,//VHT MCS7
0x28,//VHT MCS8
0x28,//VHT MCS9
0x28,//SU MCS0
0x28,//SU MCS1
0x28,//SU MCS2
0x28,//SU MCS3
0x28,//SU MCS4
0x28,//SU MCS5
0x28,//SU MCS6
0x28,//SU MCS7
0x28,//SU MCS8
0x28,//SU MCS9
0x28,//SU MCS10
0x28,//SU MCS11
0x28,//ER_SU242 MCS0
0x28,//ER_SU242 MCS1
0x28,//ER_SU242 MCS2
};

#else

s8 MCS_LUT_20M_OFDM_NEW[OFDM_20M_INDEX_MAX_NEW] = {	
0x54,//1M/2M/
0x54,//5.5M/11M/
0x54, //6M
0x50, //9M/
0x4C, //12M
0x4C, //18M
0x4C, //24M
0x4C, //36M
0x4C, //48M
0x48, //54M
0x54,  //MCS0/MCS32
0x4C,  //MCS1/
0x4C,  //MCS2/
0x4C,  //MCS3/
0x4C,  //MCS4/
0x4C,  //MCS5/
0x48,  //MCS6/
0x48,  //MCS7/
0x54,//VHT MCS0
0x4C,//VHT MCS1
0x4C,//VHT MCS2
0x4C,//VHT MCS3
0x4C,//VHT MCS4
0x4C,//VHT MCS5
0x48,//VHT MCS6
0x48,//VHT MCS7
0x44,//VHT MCS8
0x40,//VHT MCS9
0x54,//SU MCS0
0x4C,//SU MCS1
0x4C,//SU MCS2
0x4C,//SU MCS3
0x4C,//SU MCS4
0x4C,//SU MCS5
0x48,//SU MCS6
0x48,//SU MCS7
0x44,//SU MCS8
0x40,//SU MCS9
0x40,//SU MCS10
0x40,//SU MCS11
0x54,//ER_SU242 MCS0
0x4C,//ER_SU242 MCS1
0x4C,//ER_SU242 MCS2
};

#if defined(OCEANUS_DCDC_1V6) && OCEANUS_DCDC_1V6

s8 MCS_LUT_40M_OFDM_NEW[OFDM_40M_INDEX_MAX_NEW] = {	
0x50, //6M
0x50, //9M/
0x4C, //12M
0x4C, //18M
0x4C, //24M
0x4C, //36M
0x4C, //48M
0x48, //54M
0x50,  //MCS0/MCS32
0x4C,  //MCS1/
0x4C,  //MCS2/
0x4C,  //MCS3/
0x4C,  //MCS4/
0x4C,  //MCS5/
0x44,  //MCS6/
0x44,  //MCS7/
0x50,//VHT MCS0
0x4C,//VHT MCS1
0x4C,//VHT MCS2
0x4C,//VHT MCS3
0x4C,//VHT MCS4
0x4C,//VHT MCS5
0x48,//VHT MCS6
0x44,//VHT MCS7
0x40,//VHT MCS8
0x3C,//VHT MCS9
0x50,//SU MCS0
0x4C,//SU MCS1
0x4C,//SU MCS2
0x4C,//SU MCS3
0x4C,//SU MCS4
0x4C,//SU MCS5
0x48,//SU MCS6
0x44,//SU MCS7
0x40,//SU MCS8
0x3C,//SU MCS9
0x3C,//SU MCS10
0x3C,//SU MCS11
0x50,//ER_SU242 MCS0
0x4C,//ER_SU242 MCS1
0x4C,//ER_SU242 MCS2
};
							
#else

s8 MCS_LUT_40M_OFDM_NEW[OFDM_40M_INDEX_MAX_NEW] = {	
0x50, //6M
0x50, //9M/
0x4C, //12M
0x4C, //18M
0x4C, //24M
0x4C, //36M
0x4C, //48M
0x48, //54M
0x50,  //MCS0/MCS32
0x4C,  //MCS1/
0x4C,  //MCS2/
0x4C,  //MCS3/
0x4C,  //MCS4/
0x4C,  //MCS5/
0x44,  //MCS6/
0x44,  //MCS7/
0x50,//VHT MCS0
0x4C,//VHT MCS1
0x4C,//VHT MCS2
0x4C,//VHT MCS3
0x4C,//VHT MCS4
0x4C,//VHT MCS5
0x48,//VHT MCS6
0x44,//VHT MCS7
0x40,//VHT MCS8
0x3C,//VHT MCS9
0x50,//SU MCS0
0x4C,//SU MCS1
0x4C,//SU MCS2
0x4C,//SU MCS3
0x4C,//SU MCS4
0x4C,//SU MCS5
0x48,//SU MCS6
0x44,//SU MCS7
0x40,//SU MCS8
0x3C,//SU MCS9
0x3C,//SU MCS10
0x3C,//SU MCS11
0x50,//ER_SU242 MCS0
0x4C,//ER_SU242 MCS1
0x4C,//ER_SU242 MCS2
};

#endif //#if defined(OCEANUS_DCDC_1V6) && OCEANUS_DCDC_1V6

#endif //#if defined(MIFI_LOWPOWER) && MIFI_LOWPOWER


//20U/L for iwpriv
#if defined(OCEANUS_DCDC_1V6) && OCEANUS_DCDC_1V6

s8 MCS_LUT_20UL_OFDM_5G_NEW[OFDM_20M_INDEX_MAX_NEW] = {	
0x00,//reserve
0x00,//reserve
0x54, //6M
0x50, //9M/
0x50, //12M
0x4C, //18M
0x4C, //24M
0x48, //36M
0x48, //48M
0x44, //54M
0x54,  //MCS0/MCS32
0x50,  //MCS1/
0x4C,  //MCS2/
0x4C,  //MCS3/
0x48,  //MCS4/
0x48,  //MCS5/
0x44,  //MCS6/
0x44,  //MCS7/
0x54,//VHT MCS0
0x50,//VHT MCS1
0x4C,//VHT MCS2
0x4C,//VHT MCS3
0x48,//VHT MCS4
0x48,//VHT MCS5
0x44,//VHT MCS6
0x44,//VHT MCS7
0x3C,//VHT MCS8
0x3C,//VHT MCS9
0x54,//SU MCS0
0x50,//SU MCS1
0x4C,//SU MCS2
0x4C,//SU MCS3
0x48,//SU MCS4
0x48,//SU MCS5
0x44,//SU MCS6
0x44,//SU MCS7
0x3C,//SU MCS8
0x3C,//SU MCS9
0x38,//SU MCS10
0x38,//SU MCS11
0x54,//ER_SU242 MCS0
0x50,//ER_SU242 MCS1
0x4C,//ER_SU242 MCS2
};
							
#else

s8 MCS_LUT_20UL_OFDM_5G_NEW[OFDM_20M_INDEX_MAX_NEW] = {
0x00,//reserve
0x00,//reserve
0x50, //6M
0x4C, //9M/
0x48, //12M
0x48, //18M
0x48, //24M
0x48, //36M
0x48, //48M
0x44, //54M
0x50,  //MCS0/MCS32
0x48,  //MCS1/
0x48,  //MCS2/
0x48,  //MCS3/
0x48,  //MCS4/
0x48,  //MCS5/
0x44,  //MCS6/
0x40,  //MCS7/
0x50,//VHT MCS0
0x48,//VHT MCS1
0x48,//VHT MCS2
0x48,//VHT MCS3
0x48,//VHT MCS4
0x48,//VHT MCS5
0x44,//VHT MCS6
0x40,//VHT MCS7
0x38,//VHT MCS8
0x34,//VHT MCS9
0x50,//SU MCS0
0x48,//SU MCS1
0x48,//SU MCS2
0x48,//SU MCS3
0x48,//SU MCS4
0x48,//SU MCS5
0x44,//SU MCS6
0x40,//SU MCS7
0x38,//SU MCS8
0x34,//SU MCS9
0x34,//SU MCS10
0x34,//SU MCS11
0x50,//ER_SU242 MCS0
0x48,//ER_SU242 MCS1
0x48,//ER_SU242 MCS2
};

#endif //defined(OCEANUS_DCDC_1V6) && OCEANUS_DCDC_1V6

s8 MCS_LUT_40M_OFDM_5G_NEW[OFDM_40M_INDEX_MAX_NEW] = {	
0x4C, //6M
0x4C, //9M/
0x48, //12M
0x48, //18M
0x48, //24M
0x48, //36M
0x48, //48M
0x44, //54M
0x4C,  //MCS0/MCS32
0x48,  //MCS1/
0x48,  //MCS2/
0x48,  //MCS3/
0x48,  //MCS4/
0x48,  //MCS5/
0x44,  //MCS6/
0x3C,  //MCS7/
0x4C,//VHT MCS0
0x48,//VHT MCS1
0x48,//VHT MCS2
0x48,//VHT MCS3
0x48,//VHT MCS4
0x48,//VHT MCS5
0x44,//VHT MCS6
0x3C,//VHT MCS7
0x38,//VHT MCS8
0x34,//VHT MCS9
0x4C,//SU MCS0
0x48,//SU MCS1
0x48,//SU MCS2
0x48,//SU MCS3
0x48,//SU MCS4
0x48,//SU MCS5
0x44,//SU MCS6
0x3C,//SU MCS7
0x38,//SU MCS8
0x34,//SU MCS9
0x34,//SU MCS10
0x34,//SU MCS11
0x4C,//ER_SU242 MCS0
0x48,//ER_SU242 MCS1
0x48,//ER_SU242 MCS2
};


int atbm_cronus_Get_MCS_LUT_Offset_Index(int WiFiMode,int OFDMMode,int ChBW,int RateIndex)
{
	int offsetIndex = 0;
	atbm_uint8 DSSS_Index[] = {0, 1};
	
	atbm_uint8 OFDM_LM_MM_Index[] = {2, 3, 4, 5, 6, 7, 8, 9, 10};
	
	atbm_uint8 OFDM_SU_ER_SU_Index[] = {11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22};
	
	atbm_uint8 OFDM_TB_Index[] = {24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35};

	if(WiFiMode == ATBM_WIFI_MODE_DSSS)
	{
		if(RateIndex < 2)
			offsetIndex = DSSS_Index[0];//1M/2M
		else
			offsetIndex = DSSS_Index[1];//5.5M/11M
	}
	else
	{
		if(OFDMMode == ATBM_WIFI_OFDM_MD_LM)
			offsetIndex = OFDM_LM_MM_Index[RateIndex];//6M - 54M
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_MM)
		{
			if(RateIndex == 0)
				offsetIndex = OFDM_LM_MM_Index[RateIndex];//mcs0/mcs32
			else
				offsetIndex = OFDM_LM_MM_Index[RateIndex+1];//mcs1~mcs7
		}
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_SU)
			offsetIndex = OFDM_SU_ER_SU_Index[RateIndex];//mcs0 - mcs11
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_ER_SU)
		{
			if(RateIndex < 3)
				offsetIndex = OFDM_SU_ER_SU_Index[RateIndex];//mcs0/mcs1/mcs2
			else
				wifi_printk(WIFI_ERROR,"HE_ER_SU only support MCS0/MCS1/MCS2\n");
		}
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_TB)
			offsetIndex = OFDM_TB_Index[RateIndex];//mcs0 - mcs11
	}

	if(ChBW == ATBM_WIFI_BW_40M)
		offsetIndex += CRONUS_OFDM_40M_OFFSET;

	return offsetIndex;
}


int atbm_oceanus_Get_MCS_LUT_Offset_Index(int WiFiMode,int OFDMMode,int ChBW,int RateIndex)
{
    atbm_uint8 BLE_Index[] = {0, 1, 2, 3};
    atbm_uint8 DSSS_Index[] = {4, 5};
    atbm_uint8 OFDM_LM_MM_Index[] = {6, 7, 8, 9, 10, 11, 12, 13, 14};    
    atbm_uint8 OFDM_VHT_Index[] = {15, 16, 17, 18, 19, 20,21, 22, 23, 24};    
    atbm_uint8 OFDM_SU_ER_SU_Index[] = { 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36};    
    atbm_uint8 OFDM_TB_Index[] = {38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49};
    
	int offsetIndex = 0;

    if((WiFiMode != ATBM_WIFI_MODE_DSSS)&&(WiFiMode != ATBM_WIFI_MODE_OFDM))
    {
        offsetIndex = BLE_Index[RateIndex];
    }
	else if(WiFiMode == ATBM_WIFI_MODE_DSSS)
	{
		if(RateIndex < 2)
			offsetIndex = DSSS_Index[0];//1M/2M
		else
			offsetIndex = DSSS_Index[1];//5.5M/11M
	}
	else
	{
		if(OFDMMode == ATBM_WIFI_OFDM_MD_LM)
			offsetIndex = OFDM_LM_MM_Index[RateIndex];//6M - 54M
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_MM)
		{
			if(RateIndex == 0)
            {
                offsetIndex = OFDM_LM_MM_Index[RateIndex];//mcs0/mcs32/MCS8
            }         
			else
            {
                if(RateIndex > 9)
                {//mcs9~mcs15
                    RateIndex -= 9;
                }
                else
                {//mcs1~mcs7
                    
                }
                offsetIndex = OFDM_LM_MM_Index[RateIndex+1];//mcs9~mcs15
            }         
                }
                else if((OFDMMode == ATBM_WIFI_OFDM_MD_VHT)||(OFDMMode == ATBM_WIFI_OFDM_MD_VHT_SU)||(OFDMMode == ATBM_WIFI_OFDM_MD_VHT_MU))
        {
            offsetIndex = OFDM_VHT_Index[RateIndex];//mcs0 - mcs11
        }   
                else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_SU)
        {
            offsetIndex = OFDM_SU_ER_SU_Index[RateIndex];//mcs0 - mcs11
        }      
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_ER_SU)
		{
			if(RateIndex < 3)
				offsetIndex = OFDM_SU_ER_SU_Index[RateIndex];//mcs0/mcs1/mcs2
			else
				wifi_printk(WIFI_ERROR,"HE_ER_SU only support MCS0/MCS1/MCS2");
		}
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_TB)
			offsetIndex = OFDM_TB_Index[RateIndex];//mcs0 - mcs11
	}

	if(ChBW == ATBM_WIFI_BW_40M)
    {
        offsetIndex += OFDM_40M_MCS_LUT_OFFSET;
    }

	return offsetIndex;
    
}

int atbm_oceanus_lite_Get_MCS_LUT_Offset_Index(int WiFiMode,int OFDMMode,int ChBW,int RateIndex)
{
    atbm_uint8 BLE_Index[] = {0, 1, 2, 3};
    atbm_uint8 DSSS_Index[] = {4, 5};
    atbm_uint8 OFDM_LM_Index[] = {6, 7, 8, 9, 10, 11, 12, 13};  
	atbm_uint8 OFDM_MM_Index[] = {14, 15, 16, 17, 18, 19, 20, 21};
    atbm_uint8 OFDM_VHT_Index[] = {22, 23, 24, 25, 26, 27,28, 29, 30, 31};    
    atbm_uint8 OFDM_HE_SU_Index[] = { 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43};    
	atbm_uint8 OFDM_HE_ER_SU_Index[] = {44, 45, 46};
    atbm_uint8 OFDM_HE_TB_Index[] = {48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59};
    
	int offsetIndex = 0;

    if((WiFiMode != ATBM_WIFI_MODE_DSSS)&&(WiFiMode != ATBM_WIFI_MODE_OFDM))
    {
        offsetIndex = BLE_Index[RateIndex];
    }
	else if(WiFiMode == ATBM_WIFI_MODE_DSSS)
	{
		if(RateIndex < 2)
			offsetIndex = DSSS_Index[0];//1M/2M
		else
			offsetIndex = DSSS_Index[1];//5.5M/11M
	}
	else
	{
		if(OFDMMode == ATBM_WIFI_OFDM_MD_LM)
			offsetIndex = OFDM_LM_Index[RateIndex];//6M - 54M
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_MM)
		{
			offsetIndex = OFDM_MM_Index[RateIndex];//MCS0 - MCS7         
		}
		else if((OFDMMode == ATBM_WIFI_OFDM_MD_VHT)||(OFDMMode == ATBM_WIFI_OFDM_MD_VHT_SU)||(OFDMMode == ATBM_WIFI_OFDM_MD_VHT_MU))
        {
            offsetIndex = OFDM_VHT_Index[RateIndex];//mcs0 - mcs9
        }   
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_SU)
        {
            offsetIndex = OFDM_HE_SU_Index[RateIndex];//mcs0 - mcs11
        }      
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_ER_SU)
		{
			if(RateIndex < 3)
				offsetIndex = OFDM_HE_ER_SU_Index[RateIndex];//mcs0/mcs1/mcs2
			else
				wifi_printk(WIFI_ERROR,"HE_ER_SU only support MCS0/MCS1/MCS2");
		}
		else if(OFDMMode == ATBM_WIFI_OFDM_MD_HE_TB)
			offsetIndex = OFDM_HE_TB_Index[RateIndex];//mcs0 - mcs11
	}

	if(ChBW == ATBM_WIFI_BW_40M)
    {
        offsetIndex += OFDM_40M_MCS_LUT_OFFSET_NEW;
    }

	return offsetIndex;
    
}

int atbm_Get_MCS_LUT_Offset_Index(int WiFiMode,int OFDMMode,int ChBW,int RateIndex)
{
	int offsetIndex = 0;

	if(IS_CRONUS(atbm_hw_priv_chip_id()))
		offsetIndex = atbm_cronus_Get_MCS_LUT_Offset_Index(WiFiMode, OFDMMode, ChBW, RateIndex);
	else if(IS_OCEANUS_LITE((atbm_hw_priv_chip_id())))
		offsetIndex = atbm_oceanus_lite_Get_MCS_LUT_Offset_Index(WiFiMode, OFDMMode, ChBW, RateIndex);
	else
		offsetIndex = atbm_oceanus_Get_MCS_LUT_Offset_Index(WiFiMode, OFDMMode, ChBW, RateIndex);

	return offsetIndex;
}

unsigned int atbm_Get_MCS_LUT_Addr_ByTxUICtrlIndex(int WiFiModeCtrlIndex,int OfdmModeCtrlIndex,int ChBwCtrlIndex,int RateCtrlIndex)
{
	int offsetIndex = 0;
	atbm_uint32 mcsLUTAddr = 0x0ACBD510;//0xACBE010;//mcs LUT base addr

	if(IS_CRONUS(atbm_hw_priv_chip_id()))
		mcsLUTAddr = 0xACBE010;//cronus mcs LUT base addr

	if(IS_OCEANUS_LITE_FM((atbm_hw_priv_chip_id())))
		mcsLUTAddr = 0x0ACBD690;//oceanuslite mcs LUT base addr

	offsetIndex = atbm_Get_MCS_LUT_Offset_Index(WiFiModeCtrlIndex,OfdmModeCtrlIndex,ChBwCtrlIndex,RateCtrlIndex);
	mcsLUTAddr += (offsetIndex << 2);
	return mcsLUTAddr;
}

unsigned int atbm_Get_MCS_LUT_Addr(int wifi_mode,int ofdm_mode, int ch_bw, int rate_index)
{
    return atbm_Get_MCS_LUT_Addr_ByTxUICtrlIndex(wifi_mode,ofdm_mode,ch_bw,rate_index);
}
/*
* McsOffset: the return value of 'atbm_Get_MCS_LUT_Offset_Index'
*/
static char atbm_chip_work_on_5g(void)
{
	if((IS_OCEANUS(atbm_hw_priv_chip_id()))||
		(IS_OCEANUS_LITE(atbm_hw_priv_chip_id())))
	{
		atbm_uint32 txrf_rf_bandsel = 0;
		txrf_rf_bandsel = HW_READ_REG_BIT(0x0ACC0028, 22, 22); //txrf_rf_bandsel
        return ((1 == txrf_rf_bandsel)?(true):(false));
	}
	else
	{
        return false;
	}
}

static void __attribute__((unused)) atbm_oceanus_one_mcs_target_save(int bw,int McsOffset,int power_target)
{
    if(atbm_chip_work_on_5g())
    {
        if(bw == 0)
            MCS_LUT_20UL_OFDM_5G[McsOffset-BLE_MCS_LUT_NUM] = (char)power_target;
        else
            MCS_LUT_40M_OFDM_5G[McsOffset-OFDM_40M_OFFSET] = (char)power_target;
    }
    else
    {
        if(bw == 0)
            MCS_LUT_20M_Modify[McsOffset-BLE_MCS_LUT_NUM] = (char)power_target;
        else
           MCS_LUT_40M_Modify[McsOffset-OFDM_40M_OFFSET] = (char)power_target;
    }
}

int atbm_set_target_power(int mode,int rateIndex,int bw,int power)
{
	int power_target = 0;
	atbm_uint32 mcsLUTAddr = 0;
	int index = 0;
	int wifi_mode = 0;
	int ofdm_mode = 0;
	int rateMin = 0;
	int rateMax = 0;
	int neg = 0;
	
	power = (power * 4);
	
	if(neg)
		power = 0 - power;

	switch(mode){
		case 0://DSSS
			wifi_mode = ATBM_WIFI_MODE_DSSS;
			rateMin = 0;
			rateMax = 3;
			break;
		case 1://LM
			wifi_mode  = ATBM_WIFI_MODE_OFDM;
			ofdm_mode = ATBM_WIFI_OFDM_MD_LM;
			rateMin = 0;
			rateMax = 7;
			break;
		case 2://MM
			wifi_mode  = ATBM_WIFI_MODE_OFDM;
			ofdm_mode = ATBM_WIFI_OFDM_MD_MM;
			rateMin = 0;
			rateMax = 7;
			break;
		case 3://HE-SU
			wifi_mode  = ATBM_WIFI_MODE_OFDM;
			ofdm_mode = ATBM_WIFI_OFDM_MD_HE_SU;
			rateMin = 0;
			rateMax = 11;
			break;
#if CONFIG_VHT			
		case 4://VHT
			wifi_mode  = ATBM_WIFI_MODE_OFDM;
			ofdm_mode = ATBM_WIFI_OFDM_MD_VHT;
			rateMin = 0;
			rateMax = 9;//power��?��??-20M/40M��????��mcs9????��??-???��
			break;
#endif			
		default:
			wifi_mode  = ATBM_WIFI_MODE_OFDM;
			ofdm_mode = ATBM_WIFI_OFDM_MD_MM;
			rateMin = 0;
			rateMax = 7;
			wifi_printk(WIFI_ALWAYS,"Invalid mode ,%d\n",mode);
			return -1;
	}
	
	if((rateIndex < rateMin) || (rateIndex > rateMax)){
		wifi_printk(WIFI_ALWAYS,"Invalid rate index:rateIndex[%d],range[%d,%d]\n",rateIndex,rateMin,rateMax);
		return -1;
	}

	bw = bw?1:0;
	mcsLUTAddr = atbm_Get_MCS_LUT_Addr(wifi_mode, ofdm_mode, bw, rateIndex);
	index = atbm_Get_MCS_LUT_Offset_Index(wifi_mode, ofdm_mode, bw, rateIndex);

	power_target = power;
	if(IS_CRONUS(atbm_hw_priv_chip_id()) || IS_OCEANUS_LITE_FM(atbm_hw_priv_chip_id()))
	{
		if(power_target > WIFI_POWER_TARGET_MAX*4)
			power_target = WIFI_POWER_TARGET_MAX*4;
		
		HW_WRITE_REG_BIT(mcsLUTAddr, 7, 0, (atbm_uint32)power_target);//function register

	}
	else
	{
		if(power_target > WIFI_POWER_TARGET_MAX*4)
			power_target = WIFI_POWER_TARGET_MAX*4;
		
		HW_WRITE_REG_BIT(mcsLUTAddr, 15, 8, (atbm_uint32)power_target);//function register
	}
	
	//HW_WRITE_REG_BIT(0x0AC80CF8, 15, 8, (atbm_uint32)power_target);//force register

	return 0;
}

void atbm_internal_set_power_target(int power_target)
{
	int mcsLUTAddr = 0;

	mcsLUTAddr = atbm_Get_MCS_LUT_Addr(WiFiMode, OFDMMode, ChBW, RateIndex);

	if(IS_CRONUS(atbm_hw_priv_chip_id()) || IS_OCEANUS_LITE_FM(atbm_hw_priv_chip_id()))
		HW_WRITE_REG_BIT(mcsLUTAddr, 7, 0, (atbm_uint32)power_target);//function register
	else
		HW_WRITE_REG_BIT(mcsLUTAddr, 15, 8, (atbm_uint32)power_target);//function register
	
}

int atbm_internal_get_power_target(void)
{
	int mcsLUTAddr = 0;
	int power_target = 0;
	
	mcsLUTAddr = atbm_Get_MCS_LUT_Addr(WiFiMode, OFDMMode, ChBW, RateIndex);

	if(IS_CRONUS(atbm_hw_priv_chip_id()) || IS_OCEANUS_LITE_FM(atbm_hw_priv_chip_id()))
		power_target = (atbm_int8)HW_READ_REG_BIT(mcsLUTAddr, 7, 0);//function register
	else
		power_target = (atbm_int8)HW_READ_REG_BIT(mcsLUTAddr, 15, 8);//function register
	
	return power_target;
}

/*
	rate_txpower value = 10*dB
	power index offset:
	[4,5]:dsss
	[6,14]:gn
	[15,24]:VHT MCS0-MCS9
	[25,36]:HE-SU MCS0-MCS11
	[50,58]:gn 40M
	[59,68]:VHT 40M MCS0-MCS9
	[69,80]:HE-SU 40M MCS0-MCS11
*/
#define RATE_CFG_TXPOWER_ARRY_MAX 	(100)

int rate_txpower_cfg[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
int rate_txpower_cfg_5g[RATE_CFG_TXPOWER_ARRY_MAX] = {0};

/* ladder txpower: aligned with atbm_wifi6_lite internal_cmd.c / wsm.h */
#define LADDER_POWER_INIT   0   /* 初始档 */
#define LADDER_POWER_MID    2   /* 中档，+2 dB */
#define LADDER_POWER_HIGH   4   /* 高档，+4 dB */

#define WIFI_MODE_MAX           5   /* 11b/11g/n/11ac/11ax */
#define WIFI_RATE_MAX           12
#define WIFI_MODE_MAX_NEW       6   /* oceanus lite add he-er-su */
#define WIFI_RATE_MAX_NEW       12

/* cronuslite/demeter，无 11ac */
#define POW_20M_MAX_NO_AC       23  /* 23=11b(2)+11gn(9)+11ax(12) */
#define POW_40M_MAX_NO_AC       21  /* 21=11gn(9)+11ax(12) */

/* cronuslite support ac / oceanus 2.4G */
#define POW_20M_MAX             33  /* 33=11b(2)+11gn(9)+11ac(10)+11ax(12) */
#define POW_40M_MAX             31  /* 31=11gn(9)+11ac(10)+11ax(12) */

/* oceanus_fm 5G */
#define POW_20M_5G_MAX          31  /* 31=11gn(9)+11ac(10)+11ax(12) */
#define POW_40M_5G_MAX          31  /* 31=11gn(9)+11ac(10)+11ax(12) */

/* oceanus lite 2.4G/5G */
#define POW_20M_MAX_NEW         43  /* 43=11b(2)+11g(8)+11n(8)+11ac(10)+11ax(12)+11ax er su(3) */
#define POW_40M_MAX_NEW         33  /* 33=11n(8)+11ac(10)+11ax(12)+11ax er su(3) */
#define POW_20M_5G_MAX_NEW      41  /* 41=11g(8)+11n(8)+11ac(10)+11ax(12)+11ax er su(3) */
#define POW_40M_5G_MAX_NEW      33  /* 33=11n(8)+11ac(10)+11ax(12)+11ax er su(3) */

#define ATBM_LADDER_HAS_VHT_2G4(chip_id) \
	(IS_OCEANUS(chip_id) || \
	 ((IS_CRONUS_LITE(chip_id) || IS_DEMETER(chip_id)) && CONFIG_VHT))

#define ATBM_LADDER_40M_OFFSET_2G4(chip_id) \
	(ATBM_LADDER_HAS_VHT_2G4(chip_id) ? (POW_20M_MAX + 1) : (POW_20M_MAX_NO_AC + 1))

static int atbm_wifi_ladder_to_delta(int ladder);
int atbm_wifi_set_ladder_txpower_sub(struct atbmwifi_common *hw_priv, int delta_power);
int atbm_wifi_oceanus_lite_set_ladder_txpower_sub(struct atbmwifi_common *hw_priv, int delta_power);
int atbm_wifi_set_ladder_txpower_core(struct atbmwifi_common *hw_priv, int delta_power);

/*

target_or_delta=1
b_1M_2M=210
b_5_5M_11M=210
g_6M_n_6_5M=210
g_9M=200
g_12M_n_13M=190
g_18M_n_19_5M=190
g_24M_n_26M=190
g_36M_n_39M=190
g_48M_n_52M=190
g_54M_n_58_5M=180
n_65M=180
HE-SU_MCS0=210
HE-SU_MCS1=190
HE-SU_MCS2=190
HE-SU_MCS3=190
HE-SU_MCS4=190
HE-SU_MCS5=190
HE-SU_MCS6=180
HE-SU_MCS7=180
HE-SU_MCS8=170
HE-SU_MCS9=170
HE-SU_MCS10=160
HE-SU_MCS11=160
g_6M_n_6_5M_40M=200
g_9M_40M=190
g_12M_n_13M_40M=190
g_18M_n_19_5M_40M=190
g_24M_n_26M_40M=190
g_36M_n_39M_40M=190
g_48M_n_52M_40M=190
g_54M_n_58_5M_40M=180
n_65M_40M=170
HE-SU_MCS0_40M=200
HE-SU_MCS1_40M=190
HE-SU_MCS2_40M=190
HE-SU_MCS3_40M=190
HE-SU_MCS4_40M=190
HE-SU_MCS5_40M=190
HE-SU_MCS6_40M=180
HE-SU_MCS7_40M=170
HE-SU_MCS8_40M=170
HE-SU_MCS9_40M=170
HE-SU_MCS10_40M=160
HE-SU_MCS11_40M=160


*/
int wsm_set_rate_power(struct atbmwifi_common *hw_priv, int *rate_txpower, int b5G)
{
	unsigned char u8_rate_txpower[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	unsigned char target_power[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	int power_20M_max = 0;
	int power_40M_max = 0;
	int i, ret = -1;
	const char *band_str = b5G ? "5G" : "2G4";

	if (!rate_txpower) {
		wifi_printk(WIFI_ALWAYS, "%s: rate_txpower is null\n", __func__);
		return -1;
		}

	if (IS_CRONUS_LITE(hw_priv->chip_id) || IS_DEMETER(hw_priv->chip_id)) {
		if (b5G) {
			wifi_printk(WIFI_ALWAYS, "%s: CronusLite/Demeter no 5G\n", __func__);
			return -1;
		}
#if CONFIG_VHT
		power_20M_max = POW_20M_MAX;
		power_40M_max = POW_40M_MAX;
#else
		power_20M_max = POW_20M_MAX_NO_AC;
		power_40M_max = POW_40M_MAX_NO_AC;
#endif
	} else if (IS_OCEANUS(hw_priv->chip_id)) {
		if (b5G) {
			power_20M_max = POW_20M_5G_MAX;
			power_40M_max = POW_40M_5G_MAX;
		} else {
			power_20M_max = POW_20M_MAX;
			power_40M_max = POW_40M_MAX;
		}
	} else if (IS_OCEANUS_LITE(hw_priv->chip_id)) {
		if (b5G) {
			power_20M_max = POW_20M_5G_MAX_NEW;
			power_40M_max = POW_40M_5G_MAX_NEW;
		} else {
			power_20M_max = POW_20M_MAX_NEW;
			power_40M_max = POW_40M_MAX_NEW;
		}
	} else {
		if (b5G)
			return -1;
#if CONFIG_VHT
		power_20M_max = POW_20M_MAX;
		power_40M_max = POW_40M_MAX;
#else
		power_20M_max = POW_20M_MAX_NO_AC;
		power_40M_max = POW_40M_MAX_NO_AC;
#endif
	}

	for (i = 1; i <= power_20M_max; i++)
		u8_rate_txpower[i] = (unsigned char)(rate_txpower[i] * 4);
#if BW_40M_SUPPORT
	for (i = power_20M_max + 1; i <= power_20M_max + power_40M_max; i++)
		u8_rate_txpower[i] = (unsigned char)(rate_txpower[i] * 4);
#endif

	target_power[0] = b5G ? 1 : 0;

		//20M
		target_power[1] = 0;
	memcpy(&target_power[2], &u8_rate_txpower[1], power_20M_max);
	ret = wsm_write_mib(hw_priv, WSM_MIB_ID_TX_TARGET_POWER_CONFIG,
			    target_power, power_20M_max + 2, 0);
	if (ret)
		wifi_printk(WIFI_ALWAYS, "%s: set %s 20M fail(%d)\n", __func__, band_str, ret);

#if BW_40M_SUPPORT
		target_power[1] = 1;
	memcpy(&target_power[2], &u8_rate_txpower[power_20M_max + 1], power_40M_max);
	ret = wsm_write_mib(hw_priv, WSM_MIB_ID_TX_TARGET_POWER_CONFIG,
			    target_power, power_40M_max + 2, 0);
	if (ret)
		wifi_printk(WIFI_ALWAYS, "%s: set %s 40M fail(%d)\n", __func__, band_str, ret);
#endif

	if (!b5G)
		memcpy(rate_txpower_cfg, rate_txpower,
		       sizeof(int) * RATE_CFG_TXPOWER_ARRY_MAX);
#if CONFIG_5G_SUPPORT
	else
		memcpy(rate_txpower_cfg_5g, rate_txpower,
		       sizeof(int) * RATE_CFG_TXPOWER_ARRY_MAX);
#endif
	return ret;
}

/*
 * Set base TX power table for ETF start_tx/start_rx tests.
 *
 * This is a port from atbm_wifi6_lite's atbm_init_cfg_rate_power():
 *   - demeter/cronuslite: 2.4G only
 *   - oceanus: 2.4G + 5G
 *   - oceanuslite: 2.4G + 5G (NEW MCS LUT layout)
 *
 * Note: rtos's wsm_set_rate_power() expects rate_txpower[] in dBm (int),
 * while MCS LUT arrays are stored as qdbm (0.25dBm, e.g. 0x54 == 21dB*4).
 */
int atbm_init_cfg_rate_power(struct atbmwifi_common *hw_priv)
{
	int ret = 0;
	int i = 0;
	int rate_txpower[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	int rate_txpower_5g[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	s8 mcs_lut_40m_real[OFDM_40M_INDEX_MAX] = {0};

	if (!hw_priv)
		return -EINVAL;

	/* build 40M LUT for cronuslite/demeter */
	memcpy(&mcs_lut_40m_real[0], &MCS_LUT_40M_Modify[0], POW_40M_MAX);
	if (IS_CRONUS_LITE(hw_priv->chip_id)) {
		/* cronus lite: MCS9~MCS11 power=0x40 */
		mcs_lut_40m_real[18] = 0x40;
		mcs_lut_40m_real[28] = 0x40;
		mcs_lut_40m_real[29] = 0x40;
		mcs_lut_40m_real[30] = 0x40;
	}

	if (IS_CRONUS_LITE(hw_priv->chip_id) || IS_DEMETER(hw_priv->chip_id)) {
#if CONFIG_VHT
		for (i = 0; i < POW_20M_MAX; i++)
			rate_txpower[1 + i] = ((int)MCS_LUT_20M_Modify[i]) / 4;
		for (i = 0; i < POW_40M_MAX; i++)
			rate_txpower[POW_20M_MAX + 1 + i] = ((int)mcs_lut_40m_real[i]) / 4;

		ret = wsm_set_rate_power(hw_priv, rate_txpower, 0);
#else
		/* cronus lite not support 11ac (keep same layout as lite) */
		for (i = 0; i < 11; i++)
			rate_txpower[1 + i] = ((int)MCS_LUT_20M_Modify[i]) / 4;
		for (i = 0; i < 12; i++)
			rate_txpower[12 + i] = ((int)MCS_LUT_20M_Modify[21 + i]) / 4;
		for (i = 0; i < 9; i++)
			rate_txpower[POW_20M_MAX_NO_AC + 1 + i] = ((int)mcs_lut_40m_real[i]) / 4;
		for (i = 0; i < 12; i++)
			rate_txpower[POW_20M_MAX_NO_AC + 1 + 11 + i] = ((int)mcs_lut_40m_real[19 + i]) / 4;

		ret = wsm_set_rate_power(hw_priv, rate_txpower, 0);
#endif
		return ret;
	}

	if (IS_OCEANUS(hw_priv->chip_id)) {
		/* 2.4G */
		for (i = 0; i < POW_20M_MAX; i++)
			rate_txpower[1 + i] = ((int)MCS_LUT_20M_Modify[i]) / 4;
		for (i = 0; i < POW_40M_MAX; i++)
			rate_txpower[POW_20M_MAX + 1 + i] = ((int)MCS_LUT_40M_Modify[i]) / 4;
		ret = wsm_set_rate_power(hw_priv, rate_txpower, 0);
		if (ret)
			return ret;

		/* 5G */
		for (i = 0; i < POW_20M_5G_MAX; i++)
			rate_txpower_5g[1 + i] = ((int)MCS_LUT_20UL_OFDM_5G[2 + i]) / 4;
		for (i = 0; i < POW_40M_5G_MAX; i++)
			rate_txpower_5g[POW_20M_5G_MAX + 1 + i] = ((int)MCS_LUT_40M_OFDM_5G[i]) / 4;
		ret = wsm_set_rate_power(hw_priv, rate_txpower_5g, 1);
		return ret;
	}

	if (IS_OCEANUS_LITE(hw_priv->chip_id)) {
		/* 2.4G */
		for (i = 0; i < POW_20M_MAX_NEW; i++)
			rate_txpower[1 + i] = ((int)MCS_LUT_20M_OFDM_NEW[i]) / 4;
		for (i = 0; i < POW_40M_MAX_NEW; i++)
			rate_txpower[POW_20M_MAX_NEW + 1 + i] = ((int)MCS_LUT_40M_OFDM_NEW[8 + i]) / 4;
		ret = wsm_set_rate_power(hw_priv, rate_txpower, 0);
		if (ret)
			return ret;

		/* 5G */
		for (i = 0; i < POW_20M_5G_MAX_NEW; i++)
			rate_txpower_5g[1 + i] = ((int)MCS_LUT_20UL_OFDM_5G_NEW[2 + i]) / 4;
		for (i = 0; i < POW_40M_5G_MAX_NEW; i++)
			rate_txpower_5g[POW_20M_5G_MAX_NEW + 1 + i] = ((int)MCS_LUT_40M_OFDM_5G_NEW[8 + i]) / 4;
		ret = wsm_set_rate_power(hw_priv, rate_txpower_5g, 1);
		return ret;
	}

	return 0;
}

#define RATE_CFG_FILE_ITEM_MAX		65
#define RATE_CFG_FILE_ITEM_MAX_NEW	74

static int wifi_tx_pw;

/*
 * Load optional set_rate_power.txt and push via wsm_set_rate_power().
 * RTOS: returns -1 when no config file path (same as lite read failure).
 */
int atbm_rate_power_cfg_set_power(struct atbmwifi_common *hw_priv)
{
#if defined(CONFIG_RATE_TXPOWER) || defined(CONFIG_RATE_TXPOWER_5G)
	wifi_printk(WIFI_ALWAYS,
		    "%s: file-based rate power not ported on RTOS yet\n",
		    __func__);
	return -1;
#else
	(void)hw_priv;
	return -1;
#endif
}

void atbm_set_txpw_temp(struct atbmwifi_common *hw_priv)
{
	if (!hw_priv)
		return;

	wifi_printk(WIFI_ALWAYS, "atbm_set_txpw_temp = %d\n", wifi_tx_pw);
	switch (wifi_tx_pw) {
	case 0:
		atbm_wifi_set_ladder_txpower_core(hw_priv, LADDER_POWER_INIT);
		break;
	case 15:
		atbm_wifi_set_ladder_txpower_core(hw_priv, LADDER_POWER_MID);
		break;
	case 63:
		atbm_wifi_set_ladder_txpower_core(hw_priv, LADDER_POWER_HIGH);
		break;
	default:
		wifi_printk(WIFI_ALWAYS,
			    "atbm_set_txpw_temp:%d err, only support 0,15,63\n",
			    wifi_tx_pw);
		break;
	}
}

/*
 * Driver-load TX power init (port of lite atbm_default_driver_configuration
 * win_txpower / HMAC_INIT_POWER_LUT branch; Cronus excluded per product policy).
 */
int atbm_driver_init_tx_power(struct atbmwifi_common *hw_priv)
{
	int err = 0;
	atbm_uint16 win_txpower = 0;

	if (!hw_priv)
		return -EINVAL;

	if (!IS_CRONUS_LITE(hw_priv->chip_id) && !IS_DEMETER(hw_priv->chip_id) &&
	    !IS_OCEANUS(hw_priv->chip_id) && !IS_OCEANUS_LITE(hw_priv->chip_id))
		return 0;

	if (hw_priv->wsm_caps.firmwareCap & ATBM_BIT(30)) {
		wsm_read_mib(hw_priv, WSM_MIB_ID_GET_WIN_TXPOWER,
			     (void *)&win_txpower, sizeof(win_txpower), -1);
		wifi_printk(WIFI_ALWAYS, "win txpower:%d\n", win_txpower);
	}

	if (win_txpower == 0) {
#if HMAC_INIT_POWER_LUT
		atbm_init_cfg_rate_power(hw_priv);
#endif
		err = atbm_rate_power_cfg_set_power(hw_priv);
	}

#if HMAC_INIT_POWER_LUT
	if (err != 0)
		atbm_set_txpw_temp(hw_priv);
#endif
	return err;
}

int atbm_wifi_set_ladder_txpower_sub(struct atbmwifi_common *hw_priv, int delta_power)
{
	int RateMaxId[WIFI_MODE_MAX] = {2, 8, 1, 10, 12};
	int txrate_power[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	int txrate_power_5g[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	int power_target[WIFI_MODE_MAX][WIFI_RATE_MAX] = {
		{21, 21},  /* 11b: 1M/2M, 5.5M/11M */
		{21, 20, 19, 19, 19, 19, 19, 18},  /* 11g/n: 6M~54M */
		{18},  /* 11n MCS7 */
		{21, 19, 19, 19, 19, 19, 18, 18, 17, 16},  /* 11ac VHT MCS0~9 */
		{21, 19, 19, 19, 19, 19, 18, 18, 17, 16, 16, 16},  /* 11ax HE-SU MCS0~11 */
	};
	int power_target_5g[WIFI_MODE_MAX][WIFI_RATE_MAX] = {
		{21, 21},
		{19, 17, 17, 16, 16, 17, 17, 16},
		{15},
		{19, 17, 16, 16, 17, 17, 16, 15, 14, 13},
		{19, 17, 16, 16, 17, 17, 16, 15, 14, 13, 13, 13},
	};
	int power_target_5g_40M[WIFI_MODE_MAX][WIFI_RATE_MAX] = {
		{21, 21},
		{19, 17, 17, 16, 16, 15, 15, 13},
		{12},
		{19, 17, 16, 16, 15, 15, 13, 12, 10, 7},
		{19, 17, 16, 16, 15, 15, 13, 12, 10, 7, 8, 8},
	};
	int i, j, ret = 0, m = 1, n;

	txrate_power[0] = 1;
	n = ATBM_LADDER_40M_OFFSET_2G4(hw_priv->chip_id);

	for (i = 0; i < WIFI_MODE_MAX; i++) {
		if (i == 3 && !ATBM_LADDER_HAS_VHT_2G4(hw_priv->chip_id))
			continue;

		for (j = 0; j < RateMaxId[i]; j++) {
			txrate_power[m] = power_target[i][j] + delta_power;
			m++;
#if BW_40M_SUPPORT
			if (i > 0) {
				txrate_power[n] = power_target[i][j] + delta_power;
				n++;
		}
#endif		
	}
			}

	ret = wsm_set_rate_power(hw_priv, txrate_power, 0);
	if (ret)
		wifi_printk(WIFI_ALWAYS, "%s: 2.4G fail\n", __func__);
			//20M
#if CONFIG_5G_SUPPORT
	if (IS_OCEANUS(hw_priv->chip_id)) {
		m = 1;
		n = POW_20M_5G_MAX + 1;
		for (i = 1; i < WIFI_MODE_MAX; i++) {
			for (j = 0; j < RateMaxId[i]; j++) {
				txrate_power_5g[m] = power_target_5g[i][j] + delta_power;
				m++;
#if BW_40M_SUPPORT
				txrate_power_5g[n] = power_target_5g_40M[i][j] + delta_power;
				n++;
#endif
			}
		}
		ret = wsm_set_rate_power(hw_priv, txrate_power_5g, 1);
		if (ret)
			wifi_printk(WIFI_ALWAYS, "%s: 5G fail\n", __func__);
			}
#endif
	return ret;
}

int atbm_wifi_oceanus_lite_set_ladder_txpower_sub(struct atbmwifi_common *hw_priv, int delta_power)
{
	int RateMaxId[WIFI_MODE_MAX_NEW] = {2, 8, 8, 10, 12, 3};
	int txrate_power[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	int txrate_power_5g[RATE_CFG_TXPOWER_ARRY_MAX] = {0};
	int power_target[WIFI_MODE_MAX_NEW][WIFI_RATE_MAX_NEW] = {
		{21, 21},  /* 11b: 1M/2M, 5.5M/11M */
		{21, 20, 19, 19, 19, 19, 19, 18},  /* 11g: 6M~54M */
		{21, 19, 19, 19, 19, 19, 18, 18},  /* 11n: MCS0~7 */
		{21, 19, 19, 19, 19, 19, 18, 18, 17, 16},  /* 11ac VHT MCS0~9 */
		{21, 19, 19, 19, 19, 19, 18, 18, 17, 16, 16, 16},  /* 11ax HE-SU MCS0~11 */
		{21, 19, 19},  /* 11ax ER-SU MCS0~2 */
	};
	int power_target_40M[WIFI_MODE_MAX_NEW][WIFI_RATE_MAX_NEW] = {
		{21, 21},
		{20, 20, 19, 19, 19, 19, 19, 18},
		{20, 19, 19, 19, 19, 19, 17, 17},
		{20, 19, 19, 19, 19, 19, 17, 17, 16, 15},
		{20, 19, 19, 19, 19, 19, 17, 17, 16, 15, 15, 15},
		{21, 19, 19},
	};
	int power_target_5g[WIFI_MODE_MAX_NEW][WIFI_RATE_MAX_NEW] = {
		{21, 21},
		{20, 19, 18, 18, 18, 18, 18, 17},
		{20, 18, 18, 18, 18, 18, 17, 17},
		{20, 18, 18, 18, 18, 18, 17, 17, 15, 14},
		{20, 18, 18, 18, 18, 18, 17, 17, 15, 14, 14, 14},
		{20, 18, 18},
	};
	int power_target_5g_40M[WIFI_MODE_MAX_NEW][WIFI_RATE_MAX_NEW] = {
		{21, 21},
		{19, 19, 18, 18, 18, 18, 18, 17},
		{19, 18, 18, 18, 18, 18, 17, 16},
		{19, 18, 18, 18, 18, 18, 17, 16, 14, 13},
		{19, 18, 18, 18, 18, 18, 17, 16, 14, 13, 13, 13},
		{19, 18, 18},
	};
	int i, j, ret = 0, m = 1, n;

	txrate_power[0] = 1;
	n = POW_20M_MAX_NEW + 1;

	for (i = 0; i < WIFI_MODE_MAX_NEW; i++) {
		for (j = 0; j < RateMaxId[i]; j++) {
			txrate_power[m] = power_target[i][j] + delta_power;
			m++;
#if BW_40M_SUPPORT
			if (i > 1) {
				txrate_power[n] = power_target_40M[i][j] + delta_power;
				n++;
			}
#endif
			}
		}

	ret = wsm_set_rate_power(hw_priv, txrate_power, 0);
	if (ret)
		wifi_printk(WIFI_ALWAYS, "%s: 2.4G fail\n", __func__);
		
#if CONFIG_5G_SUPPORT
	if (IS_OCEANUS_LITE(hw_priv->chip_id)) {
		m = 1;
		n = POW_20M_5G_MAX_NEW + 1;
		for (i = 1; i < WIFI_MODE_MAX_NEW; i++) {
			for (j = 0; j < RateMaxId[i]; j++) {
				txrate_power_5g[m] = power_target_5g[i][j] + delta_power;
				m++;
#if BW_40M_SUPPORT
				if (i > 1) {
					txrate_power_5g[n] = power_target_5g_40M[i][j] + delta_power;
					n++;
			}
#endif
			}
		}
		ret = wsm_set_rate_power(hw_priv, txrate_power_5g, 1);
		if (ret)
			wifi_printk(WIFI_ALWAYS, "%s: 5G fail\n", __func__);
	}
#endif	
	return ret;
}

int atbm_wifi_set_ladder_txpower_core(struct atbmwifi_common *hw_priv, int delta_power)
{
	if (IS_OCEANUS_LITE(hw_priv->chip_id))
		return atbm_wifi_oceanus_lite_set_ladder_txpower_sub(hw_priv, delta_power);
	return atbm_wifi_set_ladder_txpower_sub(hw_priv, delta_power);
}

static int atbm_wifi_ladder_to_delta(int ladder)
{
	switch (ladder) {
	case 0:
		return LADDER_POWER_INIT;
	case 1:
	case 15:
		return LADDER_POWER_MID;
	case 2:
	case 3:
	case 63:
		return LADDER_POWER_HIGH;
	default:
		wifi_printk(WIFI_ALWAYS, "atbm_wifi_set_ladder_txpower: invalid ladder(%d)\n", ladder);
		return LADDER_POWER_INIT;
	}
}

int atbm_wifi_set_ladder_txpower(int argc, char *argv, char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int ladder, delta_power, ret;

	if (argc != 1) {
		wifi_printk(WIFI_ALWAYS, "atbm_wifi_set_ladder_txpower: param err!\n");
		return -2;
	}

	ladder = atoi(argv);
	delta_power = atbm_wifi_ladder_to_delta(ladder);
	wifi_printk(WIFI_ALWAYS, "atbm_wifi_set_ladder_txpower: ladder=%d delta=%d chip=0x%x\n",
		    ladder, delta_power, hw_priv->chip_id);

	ret = atbm_wifi_set_ladder_txpower_core(hw_priv, delta_power);

	if (rsp_info)
		sprintf(rsp_info, "+set_ladder_txpower ladder[%d] delta[%d] %s",
			ladder, delta_power, ret == 0 ? "success" : "fail");
	return ret;
}

int atbm_hweight32(atbm_uint32 data_mask)
{
	int bit = 0;
	int agg_cnt = 0;
	for(bit = 0;bit < 32;bit++){
		if(data_mask & ATBM_BIT(bit)){
			agg_cnt++;
		}
	}
	
	return agg_cnt;
}

int atbm_set_ap_channel(int if_id, int channel, int chantype)
{
	struct wsm_set_chantype wsm_chantype = {0};
	struct atbmwifi_vif *priv = NULL;
	struct atbmwifi_common *hw_priv = NULL;
#if CONFIG_ATBM_SUPPORT_CSA
	struct atbm_ieee80211_csa_request csa = {0};
	int wait_time = 20;
#endif
	(void)wsm_chantype;

	if (if_id >= 2 || if_id < 0) {
		wifi_printk(WIFI_ERROR, "%s: Invalid interface id %d\n", __func__, if_id);
		return -EINVAL;
	}

	priv = atbm_wifi_vif_get(if_id);
	hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);
	if (!priv || !hw_priv) {
		return -EINVAL;
	}

	if (!atbmwifi_is_ap_mode(priv->iftype)) {
		wifi_printk(WIFI_ERROR,"Only support in ap mode\n");
		return -EINVAL;
	}

	wifi_printk(WIFI_ALWAYS,"band(%d) set_channel: channel %d, chantype %d\n", priv->config.band, channel, chantype);
	if ((priv->config.band == ATBM_IEEE80211_BAND_2GHZ && (channel > 14 || channel < 1))
		|| (priv->config.band == ATBM_IEEE80211_BAND_5GHZ && (channel > 165 || channel < 36))) {
		wifi_printk(WIFI_ERROR,"set_channel: Invalid channel %d\n", channel);
		return -EINVAL;
	}

#if CONFIG_ATBM_SUPPORT_CSA
	csa.ie.new_ch_num = channel;
	csa.ie.mode = 1;
	csa.ie.count = 10;
	csa.chan = channel;
	csa.chantype = chantype;
	csa.mactime = atbm_GetOsTimeMs();
	wifi_printk(WIFI_CSA,"band %d start csa work\n", priv->config.band);
	atbm_ieee80211_start_csa_work(priv, &csa);
	while(1){
		atbm_SleepMs(100);
		wait_time--;
		if(priv->csa_state == ATBM_IEEE80211_CSA_MLME_STATE_FINISHED){
			wifi_printk(WIFI_ALWAYS,"CSA OK\n");
			break;
		}else if(priv->csa_state == ATBM_IEEE80211_CSA_MLME_STATE_FAIL){
			wifi_printk(WIFI_ALWAYS,"CSA fail\n");
			break;
		}else if(wait_time == 0){
			wifi_printk(WIFI_ALWAYS,"CSA time out 20*100ms\n");
			break;
		}
	}
#else
	wifi_printk(WIFI_ALWAYS,"change channel\n");
	wsm_chantype.band = priv->config.band;
	wsm_chantype.channelNumber = channel;
	wsm_chantype.channelType = chantype;
	wsm_chantype.flag = 0;
	priv->config.channel_index = channel;
	priv->bss.channel_type = chantype;
	wpa_comm_init_extra_ie(priv);
	wsm_set_chantype_func(hw_priv, &wsm_chantype, priv->if_id);
	atbmwifi_ap_start_beacon(priv);
	if (priv->extra_ie) {
		atbm_kfree(priv->extra_ie);
		priv->extra_ie = ATBM_NULL;
		priv->extra_ie_len = 0;
	}
#endif
	return 0;
}


#if ATBM_STA_WOL
int atbm_set_sta_wow(atbm_uint8 enable)
{
	struct atbmwifi_vif *priv = NULL;
	struct atbmwifi_common *hw_priv = NULL;

	priv = atbm_wifi_vif_get(0);
	hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);
	if (!priv || !hw_priv) {
		return -EINVAL;
	}
	
	if(wsm_set_wol_enable(hw_priv,enable,0) < 0){
		wifi_printk(WIFI_ALWAYS,"%s:%s wow fail \n",__func__,enable == 0?"stop":"start");
		return -1;
	}
	return 0;
}



#endif


#if CONFIG_ATBM_SUPPORT_REKEY
int atbm_set_rekey_data(struct atbmwifi_vif *priv,struct atbmwifi_wpa_ptk *ptk,  int enable)
{
	struct atbmwifi_common *hw_priv = priv->hw_priv;
	struct wsm_rekey_data data;
	

	memset(&data,0,sizeof(struct wsm_rekey_data));

	if(enable){
		data.flags = 1;
		memcpy(data.kck,ptk->kck,16);
		memcpy(data.kek,ptk->kek,16);
	}
	
	if(wsm_set_rekey_data(hw_priv,&data,priv->if_id) < 0){
		wifi_printk(WIFI_ALWAYS,"%s: set rekey fail\n",__func__);
		return -1;
	}
	return 0;
}
#endif
int atbm_ladder_txpower_63(void)
{
	return atbm_wifi_set_ladder_txpower_core(&g_hw_prv, LADDER_POWER_HIGH);
}

extern int atbm_set_frame_filter(struct atbmwifi_common *hw_priv,struct atbmwifi_vif *priv,unsigned int n_filters,
		  struct ieee80211_special_filter *filter_table,char enable);
extern int set_special_beacon(struct atbmwifi_vif *priv,char *special_ie,int special_ie_len);

extern int set_special_proberesp(struct atbmwifi_vif *priv,char *special_ie,int special_ie_len);
extern int send_special_proberesp(struct atbmwifi_vif *priv,char *special_ie,int special_ie_len,char *dst_mac);

extern int set_special_scan(struct atbmwifi_vif *priv,char *special_ie,int special_ie_len,char chan);


/*
	insert private data on beacon frame
	default :
		IE ID : 233
		IE LEN : max 255
		IE DATA : max  255 byte

paramters :
	ie : IE DATA

*/
int atbm_set_beacon(char *ie)
{
	int i =0,ap = 0,ie_len;
	struct atbmwifi_vif *priv;
	char buff[257] = {0};
	for(i = 0;i < ATBM_WIFI_MAX_VIFS;i++){
		priv = g_hw_prv.vif_list[i];
		if (atbmwifi_is_ap_mode(priv->iftype)){
			ap = 1;
			break;
		}
	}
	if (!ap){
		wifi_printk(WIFI_DBG_ERROR,"atbm_set_beacon : ap mode not running \n");
		return -1;
	}
	if(ie){
		ie_len = strlen(ie);
		buff[0] = 233;
		buff[1] = ie_len;
		memcpy(buff+2,ie,buff[1]);
	}else{
		wifi_printk(WIFI_DBG_ERROR,"atbm_priv_scan : ie is NULL\n");
		return -1;
	}


	return set_special_beacon(priv,buff,ie_len + 2);
}

int atbm_set_prbrsp(char *ie)
{
        int i =0,ap = 0,ie_len;
        struct atbmwifi_vif *priv;
        char buff[257] = {0};
        for(i = 0;i < ATBM_WIFI_MAX_VIFS;i++){
                priv = g_hw_prv.vif_list[i];
                if (atbmwifi_is_ap_mode(priv->iftype)){
                        ap = 1;
                        break;
                }
        }
        if (!ap){
                wifi_printk(WIFI_DBG_ERROR,"atbm_set_prbrsp : ap mode not running \n");
                return -1;
        }
        if(ie){
                ie_len = strlen(ie);
                buff[0] = 233;
                buff[1] = ie_len;
                memcpy(buff+2,ie,buff[1]);
        }else{
                wifi_printk(WIFI_DBG_ERROR,"atbm_set_prbrsp : ie is NULL\n");
                return -1;
        }

        return set_special_proberesp(priv,buff,ie_len + 2);
}


/*
	insert private data on probe response frame and send
	default :
		IE ID : 233
		IE LEN : max 255
		IE DATA : max  255 byte

paramters :

	ie 			: IE DATA
	dst_addr	：dest mac addr
					"dc:29:19:11:22:33"
*/
struct atbm_vendor_cfg_ie{
	char ie_id;
	char ie_len;
	char OUI[4];
	char ssid_len;
	char password_len;
	char ssid[32];
	char password[64];
};	
#define ATBM_6441_PRIVATE_OUI 0x4154424d

int atbm_send_prbrsp(char *ie_ssid,char *ie_psk,char *dst_addr)
{
	int i =0,ap = 0;
	struct atbmwifi_vif *priv;
	unsigned char dmac[6] = {0xff,0xff,0xff,0xff,0xff,0xff};
	struct atbm_vendor_cfg_ie private_ie;
	for(i = 0;i < ATBM_WIFI_MAX_VIFS;i++){
		priv = g_hw_prv.vif_list[i];
		if (atbmwifi_is_ap_mode(priv->iftype)){
			ap = 1;
			break;
		}
	}
	if (!ap){
		wifi_printk(WIFI_DBG_ERROR,"atbm_set_prbresp : ap mode not running \n");
		return -1;
	}
	if(dst_addr){
		//sscanf(dst_addr,"%02x:%02x:%02x:%02x:%02x:%02x",&dmac[0],&dmac[1],&dmac[2],&dmac[3],&dmac[4],&dmac[5]);
		//wifi_printk(WIFI_ALWAYS,"dest MAC Addr:[%02x:%02x:%02x:%02x:%02x:%02x]\n",
		//						dmac[0],dmac[1],dmac[2],dmac[3],dmac[4],dmac[5]);
	}else{
		wifi_printk(WIFI_ALWAYS,"atbm_send_prbrsp : dst_addr is NULL,send error \n");
		return -1;
	}
	if(ie_ssid){
		atbm_memset(&private_ie,0,sizeof(struct atbm_vendor_cfg_ie));
		private_ie.ie_id = 221;
		private_ie.OUI[0] = (ATBM_6441_PRIVATE_OUI >> 24) & 0xFF;
		private_ie.OUI[1] = (ATBM_6441_PRIVATE_OUI >> 16) & 0xFF;
		private_ie.OUI[2] = (ATBM_6441_PRIVATE_OUI >> 8) & 0xFF;
		private_ie.OUI[3] = ATBM_6441_PRIVATE_OUI & 0xFF;
		atbm_memcpy(private_ie.ssid,ie_ssid,strlen(ie_ssid));
		private_ie.ssid_len = strlen(ie_ssid);
		atbm_memcpy(private_ie.password,ie_psk,strlen(ie_psk));
		private_ie.password_len = strlen(ie_psk);
		private_ie.ie_len = sizeof(struct atbm_vendor_cfg_ie) - 2;
	}else{
		wifi_printk(WIFI_DBG_ERROR,"atbm_priv_scan : ie is NULL\n");
		return -1;
	}

	return send_special_proberesp(priv,(char *)&private_ie,sizeof(struct atbm_vendor_cfg_ie),dmac);
}



atbm_int32 atbmwifi_set_chan_to_freq(atbm_uint32 chan, atbm_uint32 freq)
{
	atbm_int32 ret = 0;
	char cmd[32];
	atbm_uint8 if_id;
	struct atbmwifi_vif *priv=ATBM_NULL;
	struct atbmwifi_common *hw_priv=ATBM_NULL;

	atbm_memset(cmd, 0, sizeof(cmd));
	atbm_for_each_vif(&g_hw_prv,priv,if_id){
		if(priv== NULL){
			continue;
		}
		hw_priv	= _atbmwifi_vifpriv_to_hwpriv(priv);
		sprintf(cmd,"set_freq %d %d ", chan,freq);
		ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,cmd, strlen(cmd), priv->if_id);
	}
	return ret;
}




/*#####################################################################################################
统一格式的AT命令


######################################################################################################*/
static int no_sigtest = 0;
extern int g_Channel;

/*
	sigtest:
		0: signle test , need connect ap
		1: no signle test , use start_tx/rx
*/

int atbm_wifi_start_rf_test(int argc,char *argv,char *rsp_info)
{
	int sig_val;
	if(argc != 1){
		wifi_printk(WIFI_ALWAYS,"%s: wifi argc(%d) not 1\n",__func__,argc);
		if(rsp_info)
			sprintf(rsp_info,"wifi argc(%d) not 1",argc);
		return -1;
	}
	if(atbm_wifi_get_init_flag() == 0){
		atbm_wifi_hw_init();
	}

	
	sig_val = atoi(argv);

	atbm_wifi_off(ATBM_NL80211_IFTYPE_STATION);//sta
	atbm_wifi_off(ATBM_NL80211_IFTYPE_AP);//ap
	atbm_SleepMs(100);
	atbm_wifi_on(ATBM_NL80211_IFTYPE_STATION);
	atbm_SleepMs(100);
	
	wifi_printk(WIFI_ALWAYS,"%s: %s\n",__func__,sig_val == 0?"signal test":"no signal test");
	no_sigtest = sig_val;
	if(rsp_info)
	sprintf(rsp_info,"%s",sig_val == 0?"signal test":"no signal test");
	return 0;
}

int atbm_wifi_start_tx(int argc,char *argv,char *rsp_info)
{
	int chan,mode,rate,bw,chOff,ldpc,pktlen,precom;
	if(argc != 8){
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 8\n",__func__,argc);
		if(rsp_info)
			sprintf(rsp_info," input param num(%d) err ,not 8",argc);
		return -1;
	}
	if(no_sigtest == 0){
		wifi_printk(WIFI_ALWAYS,"%s:  start signal test , not allow run this func\n",__func__);
		if(rsp_info)
			sprintf(rsp_info," start signal test , not allow run this func");
		return -1;
	}
	sscanf(argv,"%d %d %d %d %d %d %d %d",&chan,&mode,&rate,&bw,&chOff,&ldpc,&pktlen,&precom);
	wifi_printk(WIFI_ALWAYS,"%s: chan[%d] mode[%d] rate[%d] bw[%d] chOff[%d] ldpc[%d] pktlen[%d] precom[%d]\n",
						__func__,chan,mode,rate,bw,chOff,ldpc,pktlen,precom);
	if(rsp_info)
	 sprintf(rsp_info," chan[%d] mode[%d] rate[%d] bw[%d] chOff[%d] ldpc[%d] pktlen[%d] precom[%d]",
						chan,mode,rate,bw,chOff,ldpc,pktlen,precom);
	return atbm_wifi_etf_start_tx(chan,mode,rate,bw,chOff,ldpc,pktlen,precom);

}

int atbm_wifi_singletone_tx(int argc,char *argv,char *rsp_info)
{
	int chan;
	if(argc != 1){
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 1\n",__func__,argc);
		if(rsp_info)
			sprintf(rsp_info," input param num(%d) err ,not 1",argc);
		return -1;
	}
	if(no_sigtest == 0){
		wifi_printk(WIFI_ALWAYS,"%s:  start signal test , not allow run this func\n",__func__);
		if(rsp_info)
			sprintf(rsp_info," start signal test , not allow run this func");
		return -1;
	}

	chan=atoi(argv);
	atbm_wifi_mfg_CarrierTone(chan);
	if(rsp_info)
			sprintf(rsp_info,"singletone_tx(%d) ",chan);
	return 0;
}
int atbm_wifi_stop_tx(int argc,char *argv,char *rsp_info)
{
	if(no_sigtest == 0){
		wifi_printk(WIFI_ALWAYS,"%s:  start signal test , not allow run this func\n",__func__);
		if(rsp_info)
			sprintf(rsp_info,"start signal test , not allow run this func\n");
		return -1;
	}
	atbm_wifi_etf_stop_tx();
	if(rsp_info)
	 sprintf(rsp_info,"+stop_tx");
	return 0;
}

int atbm_wifi_start_rx(int argc,char *argv,char *rsp_info)
{
	int chan = 0,bw = 0,chOff = 0,mode = 0;
	int ret = 0;
	if(argc != 4){
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 4\n",__func__,argc);
		if(rsp_info)
			 sprintf(rsp_info," input param num(%d) err ,not 4",argc);
		ret =  -1;
		goto err;
	}
	if(no_sigtest == 0){
		wifi_printk(WIFI_ALWAYS,"%s:  start signal test , not allow run this func\n",__func__);
		if(rsp_info)
			 sprintf(rsp_info," start signal test , not allow run this func");
		ret =  -1;
		goto err;
	}
	sscanf(argv,"%d %d %d %d",&chan,&bw,&chOff,&mode);
	wifi_printk(WIFI_ALWAYS,"%s: chan[%d] bw[%d] chOff[%d] mode[%d]\n",__func__,chan,bw,chOff,mode);
	ret = atbm_wifi_etf_start_rx(chan,bw,chOff,mode);
	if(rsp_info)
	 sprintf(rsp_info," chan[%d] bw[%d] chOff[%d] mode[%d]",chan,bw,chOff,mode);
err:	
	
	return ret;
	
}

int atbm_wifi_stop_rx(int argc,char *argv,char *rsp_info)
{
	int ret = 0;
	get_result_rx_data rx_data;
	if(no_sigtest == 0){
		wifi_printk(WIFI_ALWAYS,"%s:  start signal test , not allow run this func\n",__func__);
		if(rsp_info)
			sprintf(rsp_info," start signal test , not allow run this func");
		ret =  -1;
		goto err;
	}
	ret = atbm_wifi_etf_stop_rx(&rx_data);
	wifi_printk(WIFI_ALWAYS,"%s:rxSuc[%d] rxErr[%d] rssi[%d]\n",__func__,
			rx_data.rxSuccess,rx_data.rxError,rx_data.rssi);
	if(rsp_info)
	 sprintf(rsp_info,"rxSuc[%d] rxErr[%d] rssi[%d]",rx_data.rxSuccess,rx_data.rxError,rx_data.rssi);
err:	
	return ret;
}

int atbm_wifi_conn_ap(int argc,char *argv,char *rsp_info)
{
	char ssid[33] = {0},psk[65] = {0};
	char *key = NULL;
	int status = 0;
	int wait_count = 0,ret = 0;
	if(atbm_wifi_get_init_flag() == 0){
		if(rsp_info)
			sprintf(rsp_info ,"wifi not init \r\n");
		else
			wifi_printk(WIFI_ALWAYS,"wifi not init \n");

		return -1;
	}

	
	if(argc == 2){
		sscanf(argv,"%s %s",ssid,psk);
		key = psk;
	}else if (argc == 1){
		sscanf(argv,"%s",ssid);
	}else{
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 1 or 2\n",__func__,argc);
		if(rsp_info)
	 		sprintf(rsp_info,"input param num(%d) err ,not 1 or 2\n",argc);
		return -1;
	}
	wifi_printk(WIFI_ALWAYS,"%s: ssid[%s] psk[%s]\n",__func__,ssid,psk);

	atbm_wifi_on(ATBM_NL80211_IFTYPE_STATION);
	atbm_SleepMs(100);
	atbm_wifi_sta_join_ap(ssid,NULL,0,0,key);
	
	while(1){
			atbm_SleepMs(1000);
			status = atbm_wifi_isconnected(ATBM_NL80211_IFTYPE_STATION);
			if(status == 1){
				wifi_printk(WIFI_ALWAYS,"connected suc! \n");
				break;
			}else{
				wifi_printk(WIFI_ALWAYS,"wait connect... \n");
				wait_count++;
			}
			if(wait_count >= 30){
				wifi_printk(WIFI_ALWAYS,"wait connect timeout(3s)... \n");
				ret = -1;
				goto conn_err;
			}
	}
	
conn_err:
	if(rsp_info)
	 sprintf(rsp_info," ssid[%s] psk[%s] , conn %s",ssid,psk,ret == 0?"success":"fail");
	return ret;
}
int atbm_wifi_start_ap(int argc,char *argv,char *rsp_info)
{
	char ssid[33] = {0},psk[65] = {0};
	int channel = 0,hiddssid = 0;

	if(atbm_wifi_get_init_flag() == 0){
		if(rsp_info)
			sprintf(rsp_info ,"wifi not init \r\n");
		else
			wifi_printk(WIFI_ALWAYS,"wifi not init \n");

		return -1;
	}
	
	if(argc == 4){
		sscanf(argv,"%d %d %s %s",&channel,&hiddssid,ssid,psk);
	}else if (argc == 3){
		sscanf(argv,"%d %d %s",&channel,&hiddssid,ssid);
		psk[0] = 0;
	}else{
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 3 or 4\n",__func__,argc);
		if(rsp_info)
	 		sprintf(rsp_info,"input param num(%d) err ,not 3 or 4\n",argc);
		return -1;
	}
	wifi_printk(WIFI_ALWAYS,"%s: ssid[%s] psk[%s] channel[%d] hiddessid[%d]\n",__func__,ssid,psk,channel,hiddssid);
	
	atbm_wifi_on(ATBM_NL80211_IFTYPE_AP);
	atbm_SleepMs(100);
	if(argc == 4)
		atbm_wifi_ap_create(ssid,WLAN_WPA2_AUTH_PSK,0,psk,channel,hiddssid,2);
	else
		atbm_wifi_ap_create(ssid,0,0,NULL,channel,hiddssid,2);

	
	return 0;
}



char * atbm_rate_id_to_string(int rate_id)
{
	switch(rate_id){
		case 0: return "RATE_INDEX_B_1M";
		case 1: return "RATE_INDEX_B_2M";
		case 2: return "RATE_INDEX_B_5_5M";
		case 3: return "RATE_INDEX_B_11M";
		case 6: return "RATE_INDEX_A_6M";
		case 7: return "RATE_INDEX_A_9M";
		case 8: return "RATE_INDEX_A_12M";
		case 9: return "RATE_INDEX_A_18M";
		case 10: return "RATE_INDEX_A_24M";
		case 11: return "RATE_INDEX_A_36M";
		case 12: return "RATE_INDEX_A_48M";
		case 13: return "RATE_INDEX_A_54M";
		case 14: return "RATE_INDEX_N_6_5M";
		case 15: return "RATE_INDEX_N_13M";
		case 16: return "RATE_INDEX_N_19_5M";
		case 17: return "RATE_INDEX_N_26M";
		case 18: return "RATE_INDEX_N_39M";
		case 19: return "RATE_INDEX_N_52M";
		case 20: return "RATE_INDEX_N_58_5M";
		case 21: return "RATE_INDEX_N_65M";
		case 22: return "RATE_INDEX_N_MCS32_6M";
		case 23: return "RATE_INDEX_HE_MCSER0";
		case 24: return "RATE_INDEX_HE_MCSER1";
		case 25: return "RATE_INDEX_HE_MCSER2";
		case 26: return "RATE_INDEX_HE_MC0";
		case 27: return "RATE_INDEX_HE_MC1";
		case 28: return "RATE_INDEX_HE_MC2";
		case 29: return "RATE_INDEX_HE_MC3";
		case 30: return "RATE_INDEX_HE_MC4";
		case 31: return "RATE_INDEX_HE_MC5";
		case 32: return "RATE_INDEX_HE_MC6";
		case 33: return "RATE_INDEX_HE_MC7";
		case 34: return "RATE_INDEX_HE_MC8";
		case 35: return "RATE_INDEX_HE_MC9";
		case 36: return "RATE_INDEX_HE_MC10";
		case 37: return "RATE_INDEX_HE_MC11";
		case 38: return "RATE_INDEX_VHT_MCS0";
		case 39: return "RATE_INDEX_VHT_MCS1";
		case 40: return "RATE_INDEX_VHT_MCS2";
		case 41: return "RATE_INDEX_VHT_MCS3";
		case 42: return "RATE_INDEX_VHT_MCS4";
		case 43: return "RATE_INDEX_VHT_MCS5";
		case 44: return "RATE_INDEX_VHT_MCS6";
		case 45: return "RATE_INDEX_VHT_MCS7";
		case 46: return "RATE_INDEX_VHT_MCS8";
		case 47: return "RATE_INDEX_VHT_MCS9";
		default:
			wifi_printk(WIFI_ALWAYS, "NOT FOUND RATE ID");
	}


	return "NOT FOUND RATE ID";

}




int atbm_wifi_fix_tx_rate(int argc,char *argv,char *rsp_info)
{
	int rate_id = -1;
	if(argc != 1){
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 1\n",__func__,argc);
		if(rsp_info)
	 		sprintf(rsp_info,"input param num(%d) err ,not 1\n",argc);
		return -1;
	}
	rate_id = atoi(argv);
	wifi_printk(WIFI_ALWAYS,"%s:  rate id(%d)(%s)\n",__func__,rate_id,atbm_rate_id_to_string(rate_id));
	atbm_wifi_set_tx_rate(rate_id);
	if(rsp_info)
	 	sprintf(rsp_info,"rate id(%d)(%s)\n",rate_id,atbm_rate_id_to_string(rate_id));
	
	return 0;
}


extern atbm_int32 atbmwifi_get_lmacLog_to_host(atbm_uint32 value);
int atbm_wifi_lmac_log(int argc,char *argv,char *rsp_info)
{
	int open = 0;
	if(argc != 1){
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 1\n",__func__,argc);
		if(rsp_info)
	 		sprintf(rsp_info,"input param num(%d) err ,not 1\n",argc);
		return -1;
	}
	open = atoi(argv);
	wifi_printk(WIFI_ALWAYS,"lmac log is %s \n",open?"open":"close");
	atbmwifi_get_lmacLog_to_host(open);
	if(rsp_info)
	 sprintf(rsp_info,"+lmac_log %s",open?"on":"off");
	return 0;
}

int atbm_wifi_fwcmd(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	char *extra = NULL;
	int extra_len = 0,ret = 0;
	if(argc != 1){
		wifi_printk(WIFI_ALWAYS,"%s:  input param num(%d) err ,not 1\n",__func__,argc);
		if(rsp_info)
	 		sprintf(rsp_info,"input param num(%d) err ,not 1\n",argc);
		return -1;
	}
	extra_len = strlen(argv);
	if(extra_len <= 1){
		wifi_printk(WIFI_ALWAYS,"%s:invalid parameter!\n",__func__);
		wifi_printk(WIFI_ALWAYS,"e.g:fwcmd intr\n");
		if(rsp_info)
	 		sprintf(rsp_info,"input param extra_len(%d) <= 1\n",extra_len);
		return -1;
	}
	extra = argv;
/*	
	for(i=0;i<extra_len;i++){
		if(extra[i] == ',')
			extra[i] =' ';
	}
	if(extra[0] == ' '){
		wifi_printk(WIFI_ALWAYS,"%s:invalid parameter!\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"input param is invalid parameter!\n",extra_len);
		return -2;
	}
*/
	wifi_printk(WIFI_ALWAYS,"%s:cmd[%s] extra_len[%d]\n",__func__,extra,extra_len);
	ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD,extra,extra_len+1, 0);
	return ret;
}

int atbm_wifi_get_efuse(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct efuse_headr efuse_data;
	int ret = 0;

	memset(&efuse_data,0,sizeof(struct efuse_headr));

	if ((ret = wsm_get_efuse_data(hw_priv, &efuse_data, sizeof(efuse_data))) == 0){ 
			wifi_printk(WIFI_ALWAYS,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x],pdetK [%d,%d,%d,%d]\n",
					efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
					efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
					efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5],efuse_data.pdetK1,efuse_data.pdetK2,efuse_data.pdetK3,efuse_data.pdetK4);
			if(rsp_info)
	 			sprintf(rsp_info,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x],pdetK [%d,%d,%d,%d]",
					efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
					efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
					efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5],efuse_data.pdetK1,efuse_data.pdetK2,efuse_data.pdetK3,efuse_data.pdetK4);
	}
	
	return ret;
}

int atbm_wifi_get_first_efuse(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct efuse_headr efuse_data;
	int ret = 0;
	
	memset(&efuse_data,0,sizeof(struct efuse_headr));

	if ((ret = wsm_get_efuse_first_data(hw_priv, &efuse_data, sizeof(efuse_data))) == 0){ 
			wifi_printk(WIFI_ALWAYS,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x],pdetK [%d,%d,%d,%d]\n",
					efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
					efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
					efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5],efuse_data.pdetK1,efuse_data.pdetK2,efuse_data.pdetK3,efuse_data.pdetK4);
			if(rsp_info)
	 			sprintf(rsp_info,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x],pdetK [%d,%d,%d,%d]",
					efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
					efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
					efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5],efuse_data.pdetK1,efuse_data.pdetK2,efuse_data.pdetK3,efuse_data.pdetK4);
	}
	
	return ret;
}

int atbm_wifi_get_efuse_free(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int remainBit = 0;
	int ret = 0;
	if ((ret = wsm_get_efuse_remain_bit(hw_priv, &remainBit, sizeof(int))) == 0){ 
			wifi_printk(WIFI_ALWAYS,"remainBit[%d]\n",remainBit);
		if(rsp_info)
	 			sprintf(rsp_info,"remainBit[%d]",remainBit);
	}
	
	return ret;
}
int atbm_wifi_get_reg_dcxo(int argc,char *argv,char *rsp_info)
{
	int dcxo;
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	dcxo = DCXOCodeRead(hw_priv);
	if(rsp_info)
	 	sprintf(rsp_info,"reg_dcxo[%d]\n",dcxo);

	return 0;
}

int atbm_wifi_set_reg_dcxo(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int dcxo_old = 0,dcxo = 0, ret = 0;
	if(argc == 1){
		dcxo = atoi(argv);
	}else{
		wifi_printk(WIFI_ALWAYS,"%s:invalid parameter!\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
	}
	wifi_printk(WIFI_ALWAYS,"dcxo[%d]\n",dcxo);

	dcxo_old = DCXOCodeRead(hw_priv);	
	DCXOCodeWrite(hw_priv, dcxo);	

	if(rsp_info)
	  sprintf(rsp_info,"+set_efuse_dcxo  [%d]->[%d] %s",dcxo_old,dcxo,ret == 0?"success":"fail");
	return ret;
}

int atbm_wifi_set_efuse_deltagain(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int gain_old, gain1 = 0, gain2 = 0, gain3 = 0, write_rom = 0, ret = 0;
	int efuseLen = 0;
	struct efuse_headr efuse_data, reg_efuse;
	if(argc == 3){
		sscanf(argv,"%d %d %d",&gain1,&gain2,&gain3);
	}else if(argc == 4){
		sscanf(argv,"%d %d %d %d",&gain1,&gain2,&gain3,&write_rom);
	}else{
		wifi_printk(WIFI_DBG_ERROR,"%s:invalid parameter!\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
	}

	if(IS_OCEANUS_LITE(atbm_hw_priv_chip_id()))
	{
		/* Oceanus Lite uses MIB delta gain, not register path. */
		wifi_printk(WIFI_DBG_ERROR,
			    "oceanus lite: use MIB delta gain config\n");
		return -1;
	}

	if(IS_DEMETER(atbm_hw_priv_chip_id()))
	{
		wifi_printk(WIFI_DBG_ERROR,
			    "demeter: register delta gain not supported\n");
		return -1;
	}

	wifi_printk(WIFI_ALWAYS,"gain[%d %d %d] write[%d]\n",gain1,gain2,gain3,write_rom);
	/*  get efuse data*/
	if (IS_OCEANUS_LITE(hw_priv->chip_id))
		efuseLen = sizeof(struct efuse_headr);
	else if (IS_OCEANUS(hw_priv->chip_id))
		efuseLen = sizeof(struct efuse_headr_mid);
	else
		efuseLen = sizeof(struct efuse_headr_old);

	if ((ret = wsm_get_efuse_data(hw_priv, &efuse_data, efuseLen)) == 0){	
		wifi_printk(WIFI_ALWAYS,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x]\n",
				efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
				efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
				efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5]);

	}else{
		wifi_printk(WIFI_ALWAYS,"wsm_get_efuse_data failed\n");
		if(rsp_info)
	 		sprintf(rsp_info,"wsm_get_efuse_data failed");
		return -1;
	}
	get_reg_deltagain(&reg_efuse);
	gain_old = reg_efuse.delta_gain1;
	wifi_printk(WIFI_ALWAYS,"chan[%d] reg deltagain [%d]\n",g_Channel,reg_efuse.delta_gain1);
	
	reg_efuse.delta_gain1 = gain1;
	reg_efuse.delta_gain2 = gain2;
	reg_efuse.delta_gain3 = gain3;

	
	if(write_rom){
		if(atbm_save_efuse(hw_priv,&efuse_data) != 0){
			
			ret = -1;
		}else{
			atbm_set_reg_deltagain(&reg_efuse);
			ret = 0;
		}
	}
	if(rsp_info)
	  sprintf(rsp_info,"+set_efuse_deltagain g_Channel[%d] [%d]->[%d][%d][%d]",g_Channel,gain_old,
	  reg_efuse.delta_gain1,reg_efuse.delta_gain2,reg_efuse.delta_gain3);
	return ret;
}


int atbm_wifi_set_efuse_dcxo(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int dcxo_old,dcxo = 0,write_rom = 0 , ret = 0;
	struct efuse_headr efuse_data;
	if(argc == 1){
		dcxo = atoi(argv);
	}else if(argc == 2){
		sscanf(argv,"%d %d",&dcxo,&write_rom);
	}else{
		wifi_printk(WIFI_ALWAYS,"%s:invalid parameter!\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
	}
	wifi_printk(WIFI_ALWAYS,"dcxo[%d] write_rom[%d] \n",dcxo,write_rom);
	atbm_memcpy(&efuse_data,&hw_priv->efuse,sizeof(struct efuse_headr));
	efuse_data.dcxo_trim = dcxo;
	dcxo_old = DCXOCodeRead(hw_priv);	
	DCXOCodeWrite(hw_priv,efuse_data.dcxo_trim);
	
	if(write_rom){
		if(atbm_save_efuse(hw_priv,&efuse_data) != 0){
			
			ret = -1;
		}else{
			hw_priv->efuse.dcxo_trim = efuse_data.dcxo_trim;
			ret = 0;
		}
	}
	if(rsp_info)
	  sprintf(rsp_info,"+set_efuse_dcxo  [%d]->[%d] %s",dcxo_old,dcxo,ret == 0?"success":"fail");
	return ret;
}

int atbm_wifi_set_efuse_tjroom(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int tj_room_old = 0,tj_room = 0 , ret = 0;
	struct efuse_headr efuse_data;
	if(argc == 1){
		tj_room = atoi(argv);
	}else{
		wifi_printk(WIFI_ALWAYS,"%s:invalid parameter!\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
	}

	if(tj_room < 0 || tj_room > 127){
		wifi_printk(WIFI_ALWAYS,"%s:invalid parameter! tj_room should be in range of 0~127\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter! tj_room should be in range of 0~127\n");
		return -2;
	}

	wifi_printk(WIFI_ALWAYS,"tj_room[%d]\n",tj_room);
	atbm_memcpy(&efuse_data,&hw_priv->efuse,sizeof(struct efuse_headr));
	tj_room_old = efuse_data.Tj_room;
	efuse_data.Tj_room = tj_room;
	
	
	if(atbm_save_efuse(hw_priv,&efuse_data) != 0){
		wifi_printk(WIFI_ERROR,"  save efuse tj_room failed\n");
		ret = -1;
	}else{
		hw_priv->efuse.Tj_room = efuse_data.Tj_room;
		ret = 0;
	}
	
	if(rsp_info)
	  sprintf(rsp_info,"+set_efuse_tjroom  [%d]->[%d] %s",tj_room_old,tj_room,ret == 0?"success":"fail");
	return ret;
}

int atbm_wifi_set_efuse_pdetk(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	int pdetk1 = 0,pdetk2 = 0,pdetk3 = 0, pdetk4 = 0, ret = 0;
	struct efuse_headr efuse_data;
	
	if(argc == 4){
		sscanf(argv,"%d %d %d %d",&pdetk1,&pdetk2,&pdetk3,&pdetk4);
	}else{
		wifi_printk(WIFI_DBG_ERROR,"%s:invalid parameter!\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
	}

	if((pdetk1 < 0 || pdetk1 > 127) || (pdetk2 < 0 || pdetk2 > 127) || (pdetk3 < 0 || pdetk3 > 127) || (pdetk4 < 0 || pdetk4 > 127)){
		wifi_printk(WIFI_DBG_ERROR,"%s:invalid parameter! pdetk should be in range of 0~127\n",__func__);
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter! pdetk should be in range of 0~127\n");
		return -2;
	}

	if(IS_CRONUS_LITE(atbm_hw_priv_chip_id()) || IS_DEMETER(atbm_hw_priv_chip_id()))
	{
		wifi_printk(WIFI_DBG_ERROR,"cronus lite/demeter not support set pdetk\n");
		return -1;
	}

	wifi_printk(WIFI_ALWAYS,"pdetk[%d %d %d %d]\n",pdetk1,pdetk2,pdetk3,pdetk4);
	/*  get efuse data*/
	if ((ret = wsm_get_efuse_data(hw_priv, &efuse_data, sizeof(efuse_data))) == 0){	
		wifi_printk(WIFI_ALWAYS,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x],pdetK [%d,%d,%d,%d]\n",
				efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
				efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
				efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5],efuse_data.pdetK1,efuse_data.pdetK2,efuse_data.pdetK3,efuse_data.pdetK4);

	}else{
		wifi_printk(WIFI_ALWAYS,"wsm_get_efuse_data failed\n");
		if(rsp_info)
	 		sprintf(rsp_info,"wsm_get_efuse_data failed");
		return -1;
	}

	efuse_data.pdetK1 = pdetk1;
	efuse_data.pdetK2 = pdetk2;
	efuse_data.pdetK3 = pdetk3;
	efuse_data.pdetK4 = pdetk4;

	if(atbm_save_efuse(hw_priv,&efuse_data) != 0){
		
		ret = -1;
	}else{
		ret = 0;
	}
	
	if(rsp_info)
	  sprintf(rsp_info,"+set_efuse_pdetk ->[%d][%d][%d][%d]",
	  efuse_data.pdetK1,efuse_data.pdetK2,efuse_data.pdetK3,efuse_data.pdetK4);
	return ret;
}

static int atbm_parse_positive_coeff_x1000(const char *str, atbm_uint32 *out)
{
	atbm_uint32 int_part = 0;
	atbm_uint32 frac_part = 0;
	int frac_digits = 0;
	int has_dot = 0;
	const char *p;

	if (!str || !*str || !out)
		return -1;

	for (p = str; *p; p++) {
		if (*p >= '0' && *p <= '9') {
			if (!has_dot) {
				int_part = int_part * 10 + (*p - '0');
			} else {
				if (frac_digits >= 3)
					return -1;
				frac_part = frac_part * 10 + (*p - '0');
				frac_digits++;
			}
		} else if (*p == '.' && !has_dot) {
			has_dot = 1;
		} else {
			return -1;
		}
	}

	while (frac_digits < 3) {
		frac_part *= 10;
		frac_digits++;
	}

	*out = int_part * 1000 + frac_part;
	return 0;
}

static int atbm_wsm_get_pdet_meas_data(struct atbmwifi_common *hw_priv,
				       struct meas_power_t *meas_power)
{
	if (IS_COEUS_MIB_CHIP(hw_priv->chip_id))
		return wsm_coeus_get_pdet_measuer_data(hw_priv, meas_power, -1);
	return wsm_get_pdet_measuer_data(hw_priv, meas_power, -1);
}

static int atbm_wsm_set_efuse_temp_data(struct atbmwifi_common *hw_priv,
					struct efuse_headr *efuse_data)
{
	if (IS_COEUS_MIB_CHIP(hw_priv->chip_id))
		return wsm_coeus_set_efuse_data_temporary(hw_priv, efuse_data, -1);
	return wsm_set_efuse_data_temporary(hw_priv, efuse_data, -1);
}

static int atbm_wsm_apply_pdetk(struct atbmwifi_common *hw_priv,
				atbm_uint32 *data)
{
	if (IS_COEUS_MIB_CHIP(hw_priv->chip_id))
		return wsm_coeus_calc_delta_gain_by_pdet_k(hw_priv, data, -1);
	return wsm_calc_delta_gain_by_pdet_k(hw_priv, data, -1);
}

static int atbm_wsm_set_temp_coeff(struct atbmwifi_common *hw_priv,
				   struct atbm_temp_coeff_config *cfg)
{
	if (IS_COEUS_MIB_CHIP(hw_priv->chip_id))
		return wsm_coeus_set_temp_coeff_config(hw_priv, cfg, -1);
	return wsm_set_temp_coeff_config(hw_priv, cfg, -1);
}

static int atbm_wsm_set_temp_dcxo_table(struct atbmwifi_common *hw_priv,
					struct atbm_temp_dcxo_table *table)
{
	return wsm_set_temp_dcxo_table(hw_priv, table, -1);
}

int atbm_wifi_get_pdet_data(int argc, char *argv, char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct meas_power_t meas_power = {0};
	int ret = 0;
	int flag = 0;
	atbm_uint32 measuer_power_mean = 0;
	atbm_uint32 measuer_power = 0;
	atbm_uint32 measure_num = 0;
	atbm_uint32 succ_cnt = 0;
	atbm_uint32 vdc0 = 0;
	atbm_uint32 vdet0 = 0;
	int n, count = 0;

	if (argc != 1) {
		wifi_printk(WIFI_DBG_ERROR, "%s: invalid parameter argc(%d)\n",
			    __func__, argc);
		if (rsp_info)
			sprintf(rsp_info, "usage: get_pdet_data <1:Vdc0|2:Vdet0>");
		return -2;
	}

	flag = atoi(argv);
	if (flag != 1 && flag != 2) {
		if (rsp_info)
			sprintf(rsp_info, "valid flag: 1=Vdc0, 2=Vdet0");
		return -2;
	}

	measuer_power_mean = 0;
	succ_cnt = 0;
	count = 0;
	for (n = 0; n < 64; n++) {
		measuer_power = 0;
		measure_num = 0;
		ret = atbm_wsm_get_pdet_meas_data(hw_priv, &meas_power);
		if (ret == 0) {
			measuer_power = meas_power.measuer_power;
			measure_num = meas_power.measuer_num;
		} else {
			count++;
			if (count > 10)
				break;
			continue;
		}
		if (measure_num > 100) {
			measuer_power_mean += measuer_power;
			succ_cnt++;
			if (succ_cnt >= 10)
				break;
		}
	}

	if (flag == 1) {
		vdc0 = succ_cnt > 0 ? measuer_power_mean / succ_cnt : 750;
		wifi_printk(WIFI_ALWAYS, "Vdc0=%d\n", vdc0);
		if (rsp_info)
			sprintf(rsp_info, "Vdc0:%d", vdc0);
	} else {
		vdet0 = succ_cnt > 0 ? measuer_power_mean / succ_cnt : 750;
		wifi_printk(WIFI_ALWAYS, "Vdet0=%d\n", vdet0);
		if (rsp_info)
			sprintf(rsp_info, "Vdet0:%d", vdet0);
	}

	if (ret)
		wifi_printk(WIFI_DBG_ERROR, "get pdet meas power failed, ret:%d\n", ret);

	return ret;
}

int atbm_wifi_set_efuse_temp(int argc, char *argv, char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct efuse_headr efuse_data = {0};
	int ret = 0;
	int flag = 0;
	int expected_argc = 1;

	if (argc < 1) {
		wifi_printk(WIFI_DBG_ERROR, "%s: invalid parameter argc(%d)\n",
			    __func__, argc);
		if (rsp_info)
			sprintf(rsp_info, "usage: set_efuse_temp <flag> [params...]");
		return -2;
	}

	sscanf(argv, "%d", &flag);
	if (flag) {
		if (IS_COEUS_MIB_CHIP(hw_priv->chip_id))
			expected_argc = 8;
		else if (IS_OCEANUS(hw_priv->chip_id))
			expected_argc = 8;
		else if (IS_OCEANUS_LITE(hw_priv->chip_id))
			expected_argc = 6;
		else
			expected_argc = 5;
	}

	if (argc != expected_argc) {
		wifi_printk(WIFI_DBG_ERROR, "%s: invalid parameter argc(%d), expect %d\n",
			    __func__, argc, expected_argc);
		if (rsp_info)
			sprintf(rsp_info, "invalid parameter argc(%d), expect %d",
				argc, expected_argc);
		return -2;
	}

	memset(&efuse_data, 0, sizeof(efuse_data));
	if (wsm_get_efuse_data(hw_priv, &efuse_data, sizeof(efuse_data)) == 0) {
		atbm_memcpy(&hw_priv->efuse, &efuse_data, sizeof(struct efuse_headr));
	} else {
		wifi_printk(WIFI_DBG_ERROR, "read efuse failed\n");
		if (rsp_info)
			sprintf(rsp_info, "read efuse failed");
		return -1;
	}

	if (flag) {
		char *p = argv;
		int consumed = 0;
		int delta_gain1 = 0, delta_gain2 = 0, delta_gain3 = 0;
		int tj_room = 0, pdetk1 = 0, pdetk2 = 0, pdetk3 = 0, pdetk4 = 0;

		sscanf(p, "%d%n", &flag, &consumed);
		p += consumed;
		while (*p == ' ')
			p++;

		if (IS_COEUS_MIB_CHIP(hw_priv->chip_id) || IS_OCEANUS(hw_priv->chip_id)) {
			sscanf(p, "%d %d %d %d %d %d %d",
			       &delta_gain1, &delta_gain2, &delta_gain3, &tj_room,
			       &pdetk1, &pdetk2, &pdetk3);
			efuse_data.delta_gain1 = delta_gain1;
			efuse_data.delta_gain2 = delta_gain2;
			efuse_data.delta_gain3 = delta_gain3;
			efuse_data.Tj_room = tj_room;
			efuse_data.pdetK1 = pdetk1;
			efuse_data.pdetK2 = pdetk2;
			efuse_data.pdetK3 = pdetk3;
		} else if (IS_OCEANUS_LITE(hw_priv->chip_id)) {
			sscanf(p, "%d %d %d %d %d",
			       &tj_room, &pdetk1, &pdetk2, &pdetk3, &pdetk4);
			efuse_data.Tj_room = tj_room;
			efuse_data.pdetK1 = pdetk1;
			efuse_data.pdetK2 = pdetk2;
			efuse_data.pdetK3 = pdetk3;
			efuse_data.pdetK4 = pdetk4;
		} else {
			sscanf(p, "%d %d %d %d",
			       &tj_room, &pdetk1, &pdetk2, &pdetk3);
			efuse_data.Tj_room = tj_room;
			efuse_data.pdetK1 = pdetk1;
			efuse_data.pdetK2 = pdetk2;
			efuse_data.pdetK3 = pdetk3;
		}
	}

	ret = atbm_wsm_set_efuse_temp_data(hw_priv, &efuse_data);
	if (ret)
		wifi_printk(WIFI_DBG_ERROR, "set efuse temporary failed, ret:%d\n", ret);
	else if (rsp_info)
		sprintf(rsp_info, "set_efuse_temp %s", ret == 0 ? "success" : "fail");

	return ret;
}

int atbm_wifi_set_pdetk_apply(int argc, char *argv, char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	atbm_uint32 data = 0;
	int ret;

	ret = atbm_wsm_apply_pdetk(hw_priv, &data);
	if (ret)
		wifi_printk(WIFI_DBG_ERROR, "set pdet k apply failed, ret:%d\n", ret);
	else if (rsp_info)
		sprintf(rsp_info, "set_pdetk_apply success");

	return ret;
}

int atbm_wifi_set_temp_dcxo_table(int argc, char *argv, char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct atbm_temp_dcxo_table temp_dcxo_table;
	int ret;
	int i;

	(void)argc;
	(void)argv;

	atbm_memset(&temp_dcxo_table, 0, sizeof(temp_dcxo_table));
	atbm_get_builtin_temp_dcxo_table(hw_priv, &temp_dcxo_table);

	ret = atbm_wsm_set_temp_dcxo_table(hw_priv, &temp_dcxo_table);
	if (ret) {
		wifi_printk(WIFI_DBG_ERROR,
			    "set temp and dcxo table failed, ret:%d\n", ret);
		if (rsp_info)
			sprintf(rsp_info, "set_temp_dcxo_table failed, ret:%d", ret);
		return ret;
	}

	wifi_printk(WIFI_ALWAYS, "set_temp_dcxo_table chip_id=0x%x\n",
		    hw_priv->chip_id);
	for (i = 0; i < 5; i++) {
		wifi_printk(WIFI_ALWAYS, "  [%d] temp=%d dcxo=%d\n", i,
			    temp_dcxo_table.temp_table[i],
			    temp_dcxo_table.delta_dcxo_table[i]);
	}

	if (rsp_info)
		sprintf(rsp_info, "set_temp_dcxo_table success");

	return 0;
}

int atbm_wifi_set_temp_coeff(int argc, char *argv, char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct atbm_temp_coeff_config cfg;
	char buf[128];
	char *p1, *p2;
	int enable = 0;
	int ret = 0;

	memset(&cfg, 0, sizeof(cfg));

	if (argc != 3) {
		wifi_printk(WIFI_DBG_ERROR, "%s: invalid parameter argc(%d)\n",
			    __func__, argc);
		if (rsp_info)
			sprintf(rsp_info,
				"usage: set_temp_coeff <2g_coef> <5g_coef> <enable>");
		return -2;
	}

	atbm_memcpy(buf, argv, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = 0;

	p1 = buf;
	p2 = strchr(p1, ' ');
	if (!p2) {
		if (rsp_info)
			sprintf(rsp_info, "invalid 2.4G temp coeff");
		return -2;
	}
	*p2 = '\0';
	if (atbm_parse_positive_coeff_x1000(p1, &cfg.coef_2g_x1000)) {
		wifi_printk(WIFI_DBG_ERROR, "invalid 2.4G temp coeff\n");
		if (rsp_info)
			sprintf(rsp_info, "invalid 2.4G temp coeff");
		return -2;
	}

	p1 = p2 + 1;
	p2 = strchr(p1, ' ');
	if (!p2) {
		if (rsp_info)
			sprintf(rsp_info, "invalid 5G temp coeff");
		return -2;
	}
	*p2 = '\0';
	if (atbm_parse_positive_coeff_x1000(p1, &cfg.coef_5g_x1000)) {
		wifi_printk(WIFI_DBG_ERROR, "invalid 5G temp coeff\n");
		if (rsp_info)
			sprintf(rsp_info, "invalid 5G temp coeff");
		return -2;
	}

	enable = atoi(p2 + 1);
	if (enable < 0 || enable > 1) {
		wifi_printk(WIFI_DBG_ERROR, "invalid enable, must be 0 or 1\n");
		if (rsp_info)
			sprintf(rsp_info, "invalid enable, must be 0 or 1");
		return -2;
	}
	cfg.enable = (atbm_uint8)enable;

	ret = atbm_wsm_set_temp_coeff(hw_priv, &cfg);
	if (ret) {
		wifi_printk(WIFI_DBG_ERROR, "set temp coeff failed, ret:%d\n", ret);
		if (rsp_info)
			sprintf(rsp_info, "set temp coeff failed, ret:%d", ret);
	} else {
		wifi_printk(WIFI_ALWAYS, "set temp coeff: 2g=%u 5g=%u enable=%u\n",
			    cfg.coef_2g_x1000, cfg.coef_5g_x1000, cfg.enable);
		if (rsp_info)
			sprintf(rsp_info, "2g:%u 5g:%u enable:%u",
				cfg.coef_2g_x1000, cfg.coef_5g_x1000, cfg.enable);
	}

	return ret;
}

int atbm_wifi_set_efuse_mac(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct efuse_headr efuse_data;
	int ret;
	unsigned int mac[6] = {0};
	atbm_uint8 new_mac[6] = {0};
	int i;

	if(argc != 1){
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
	}
	
	wifi_printk(WIFI_ALWAYS,"%s \n",argv);
	if (sscanf(argv, "%02x:%02x:%02x:%02x:%02x:%02x",
		   &mac[0], &mac[1], &mac[2], &mac[3], &mac[4], &mac[5]) != 6) {
		if (rsp_info)
			sprintf(rsp_info, "invalid mac format");
		return -1;
	}

	for (i = 0; i < 6; i++) {
		if (mac[i] > 0xff) {
			if (rsp_info)
				sprintf(rsp_info, "invalid mac");
			return -1;
		}
		new_mac[i] = (atbm_uint8)mac[i];
	}
	
	wifi_printk(WIFI_ALWAYS,"new_mac:%02x:%02x:%02x:%02x:%02x:%02x \n",
		new_mac[0],new_mac[1],new_mac[2],new_mac[3],new_mac[4],new_mac[5]);

	/* 校验 MAC 合法性后再写 efuse */
	if (atbm_is_mac_valid((atbm_uint8 *)new_mac) != 0) {
		if (rsp_info)
			sprintf(rsp_info, "invalid mac");
		return -1;
	}

	if ((ret = wsm_get_efuse_data(hw_priv, &efuse_data, sizeof(efuse_data))) == 0){ 
			wifi_printk(WIFI_ALWAYS,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x]\n",
					efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
					efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
					efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5]);
	}
	else{
		wifi_printk(WIFI_ALWAYS,"ATBM_DEV_IO_SET_EFUSE_MAC : read efuse failed\n");
		if(rsp_info)
	 		sprintf(rsp_info,"read efuse failed");
		return -1;
	}
		
		
	memcpy(efuse_data.mac,new_mac,6);

	{
		for(i=0;i<6;i++){
			wifi_printk(WIFI_ALWAYS,"after set mac efuse_data.mac[%d]:%02x\n",i,efuse_data.mac[i]);
		}
	}

	if(atbm_save_efuse(hw_priv,&efuse_data) != 0){
		wifi_printk(WIFI_ALWAYS,"  save efuse mac failed\n");
		ret = -1;
	}else{
		memcpy(hw_priv->efuse.mac,efuse_data.mac,6);
		wifi_printk(WIFI_ALWAYS,"  save efuse mac success , Restart takes effect \n");
		ret = 0;
	}	
	if(rsp_info)
	 		sprintf(rsp_info,"+set_efuse_mac  mac[%02x:%02x:%02x:%02x:%02x:%02x] %s ",efuse_data.mac[0],efuse_data.mac[1],
					efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5],ret == 0?"success":"fail");
	return ret;	
}

int atbm_wifi_set_efuse_gain_compensation_value(int argc,char *argv,char *rsp_info)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct efuse_headr efuse_data,reg_efuse;
	int compensation_val = 0,ret = 0,write_rom;

//	struct cfg_txpower_t configured_txpower,configured_txpower_temp;
	int prv_deltagain;
	int delta_gain[3],deal_gain[3];
	int i =0;
//	static int read_flag = 0;
	int priv_data,after_data,change_value = 0;

	if(argc == 1){
		compensation_val = atoi(argv);
	}else if (argc == 2){
		sscanf(argv,"%d %d",&compensation_val,&write_rom);
	}else{
		wifi_printk(WIFI_ALWAYS,"input param err\n");
		if(rsp_info)
	 		sprintf(rsp_info,"invalid parameter argc(%d)(%s)\n",argc,argv);
		return -2;
		
	}
	wifi_printk(WIFI_ALWAYS,"compensation_val:%d write_efuse[%d]\n",compensation_val,write_rom);
	if(compensation_val == 0 && write_rom == 0){
		wifi_printk(WIFI_ALWAYS,"compensation_val == 0, not change! \n");
		if(rsp_info)
	 		sprintf(rsp_info,"compensation_val == 0, not change!");
		return 0;
	}
	/*
		Get efuse deltAgain of the register
	*/
	memset(&efuse_data,0,sizeof(struct efuse_headr));

	//compensation_val = msg->externData[0];

	if ((g_Channel > 0) && (g_Channel <= 4))
	{
		i = 0;
	}else if ((g_Channel >= 5) && (g_Channel <= 9))
	{
		i = 1;
	}else if ((g_Channel >= 10) && (g_Channel <= 14))
	{
		i = 2;
	}else{
		wifi_printk(WIFI_ALWAYS,"No non-signaling tests were performed to allow for fine-tuning  , please start_tx \n");
		return -1;
	}
	
	/*
		get reg efuse deltagain data foever save in reg_efuse.delta_gain1
	*/
	get_reg_deltagain(&reg_efuse);
	


	/*  get efuse data*/
	if ((ret = wsm_get_efuse_data(hw_priv, &efuse_data, sizeof(efuse_data))) == 0){	
		wifi_printk(WIFI_ALWAYS,"ver[%d],dcxo[%d],del_gain[%d,%d,%d],tj_room[%d],topref[%d],PowerSupp[%d],mac[%02x:%02x:%02x:%02x:%02x:%02x]\n",
				efuse_data.version,efuse_data.dcxo_trim,efuse_data.delta_gain1,efuse_data.delta_gain2,efuse_data.delta_gain3,
				efuse_data.Tj_room,efuse_data.topref_ctrl_bias_res_trim,efuse_data.PowerSupplySel,efuse_data.mac[0],efuse_data.mac[1],
				efuse_data.mac[2],efuse_data.mac[3],efuse_data.mac[4],efuse_data.mac[5]);

	}else{
		wifi_printk(WIFI_ALWAYS,"wsm_get_efuse_data failed\n");
		if(rsp_info)
	 		sprintf(rsp_info,"wsm_get_efuse_data failed");
		return -1;
	}
	/* save efuse data to delta_gain arry*/
	deal_gain[0] = delta_gain[0] = efuse_data.delta_gain1;
	deal_gain[1] = delta_gain[1] = efuse_data.delta_gain2;
	deal_gain[2] = delta_gain[2] = efuse_data.delta_gain3;

	
	
	/*
		Modify the delta_gain array data of the response according to the channel
	*/
	delta_gain[i] = reg_efuse.delta_gain1;
	



	if(compensation_val > 128)
		compensation_val -= 256;
	wifi_printk(WIFI_ALWAYS,"compensation_val = %d\n",compensation_val);
	
	

//	for(i = 0;i<3;i++)	
	{
		prv_deltagain = delta_gain[i];
		if(prv_deltagain < 16){// 
			
			if(compensation_val >= 0){// gain add
				prv_deltagain = prv_deltagain + compensation_val;
				if(prv_deltagain > 128)
					prv_deltagain -= 256;
			
				if(prv_deltagain > 15){
					prv_deltagain = 15;
				}
				
			}else{//gain sub
				prv_deltagain = prv_deltagain + compensation_val;
				
				if(prv_deltagain > 128)
					prv_deltagain -= 256;
				
				if(prv_deltagain < 0){
					prv_deltagain += 32;
					if(prv_deltagain < 17)
						prv_deltagain = 17;
				}
				
			}

		}else if(prv_deltagain >= 16){//?o??y
		
			if(compensation_val >= 0){// gain add
				prv_deltagain += compensation_val;
				if(prv_deltagain > 128)
					prv_deltagain -= 256;
		
				if(prv_deltagain >= 32){
					prv_deltagain = (prv_deltagain - 32);
					prv_deltagain > 15?prv_deltagain=15:prv_deltagain;
				}
				
			}else{//gain sub
				prv_deltagain += compensation_val;
				if(prv_deltagain > 128)
					prv_deltagain -= 256;
				if(prv_deltagain < 17){
					prv_deltagain = 17;
					
				}
				
			}

		}
		
		if(prv_deltagain > 128)
				prv_deltagain -= 256;
		deal_gain[i] = prv_deltagain;

		wifi_printk(WIFI_ALWAYS," prv_deltagain[%d] = %d ,gain[%d] = %d compensation_val = %d\n",
								i,delta_gain[i],i,deal_gain[i],compensation_val);
	}

	//write_rom = msg->value;

	reg_efuse.delta_gain1 = deal_gain[0];
	reg_efuse.delta_gain2 = deal_gain[1];
	reg_efuse.delta_gain3 = deal_gain[2];
	
	//wifi_printk(WIFI_ALWAYS,"cmd: %s\n", writebuf);
	atbm_set_reg_deltagain(&reg_efuse);
	
	//ret = wsm_write_mib(hw_priv, WSM_MIB_ID_FW_CMD, writebuf, strlen(writebuf), 0);
	//if(ret < 0){
	//	atbm_printk_err("%s: write mib failed(%d). \n",__func__, ret);
	//	return -EINVAL;
	//}
	
	if(write_rom == 1){
		delta_gain[0] = hw_priv->efuse.delta_gain1;
		delta_gain[1] = hw_priv->efuse.delta_gain2;
		delta_gain[2] = hw_priv->efuse.delta_gain3;
		hw_priv->efuse.delta_gain1 = deal_gain[0];
		hw_priv->efuse.delta_gain2 = deal_gain[1];
		hw_priv->efuse.delta_gain3 = deal_gain[2];	
		if((ret = atbm_save_efuse(hw_priv,&hw_priv->efuse)) != 0){
			wifi_printk(WIFI_ALWAYS,"%s: atbm_save_efuse failed(%d). \n",__func__, ret);
			hw_priv->efuse.delta_gain1 = delta_gain[0];
			hw_priv->efuse.delta_gain2 = delta_gain[1];
			hw_priv->efuse.delta_gain3 = delta_gain[2];
			ret = -1;
		}

		wifi_printk(WIFI_ALWAYS,"dcxo:%d,gain1:%d,gain2:%d,gain3:%d,[%02x:%02x:%02x:%02x:%02x:%02x]\n",
					hw_priv->efuse.dcxo_trim,hw_priv->efuse.delta_gain1,hw_priv->efuse.delta_gain2,hw_priv->efuse.delta_gain3,
					hw_priv->efuse.mac[0],hw_priv->efuse.mac[1],hw_priv->efuse.mac[2],hw_priv->efuse.mac[3],
					hw_priv->efuse.mac[4],hw_priv->efuse.mac[5]);
	}

	priv_data = delta_gain[i];
	after_data = deal_gain[i];
	if((priv_data < 16 && after_data < 16) || (priv_data > 16 && after_data > 16)){
		change_value = after_data - priv_data;
	}else if(priv_data < 16 && after_data > 16){
		change_value = after_data - (priv_data + 32);
	}else if (priv_data > 16 && after_data < 16){
		change_value = after_data + 32 - priv_data;
	}else{
		if(rsp_info){
			sprintf(rsp_info,"+set_efuse_gain  channel[%d] delt_gain[%d]->[%d] change[%d/4 dB] ERR!!!! ",g_Channel,delta_gain[i],deal_gain[i],deal_gain[i]-delta_gain[i]);
		}
		ret = -1;
	}
	
	
	if(rsp_info)
	 	sprintf(rsp_info,"+set_efuse_gain  channel[%d] delt_gain[%d]->[%d] change[%d/4 dB] %s ",g_Channel,delta_gain[i],deal_gain[i],change_value,ret == 0?"success":"fail");

	atbm_SleepMs(3000);
	HW_WRITE_REG_BIT(0x0ACD0008, 0, 0, 0x0);
	atbm_SleepMs(100);
	HW_WRITE_REG_BIT(0x0ACD0008, 0, 0, 0x1);
	return ret;


}


int atbm_wifi_read_reg_bit(int argc,char *argv,char *rsp_info)
{
	unsigned int regAddr = 0;
	int endbit = 0;
	int startbit = 0;
	int ret = 0;
	int regvalue = 0;
	if(argc != 3){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: plwase :rmem_bit regAddr end_bit start_bit \n");
		ret = -1;
		goto exit;
	}

	sscanf(argv,"%x %d %d",&regAddr,&endbit,&startbit);
	
	wifi_printk(WIFI_ALWAYS,"reg[%x] endbit[%d] startbit[%d]  \n",regAddr,endbit,startbit);
	if((endbit > 31) || (startbit < 0) || (startbit > endbit)){
		wifi_printk(WIFI_ALWAYS,"Invalid endbit or startbit [%d:%d]\n", endbit, startbit);
		 if(rsp_info)
			 sprintf(rsp_info,"Invalid endbit or startbit [%d:%d]\n", endbit, startbit);
		ret = -1;
		goto exit;
	}
	
	regvalue = HW_READ_REG_BIT(regAddr, endbit, startbit);

	if(rsp_info)
		sprintf(rsp_info,"reg:%08x[%d:%d] %08x",regAddr,endbit,startbit,regvalue);
exit:
	return ret;
}
int atbm_wifi_write_reg_bit(int argc,char *argv,char *rsp_info)
{
	unsigned int regAddr = 0;
	int endbit = 0;
	int startbit = 0;
	int ret = 0;
	int regvalue = 0;
	if(argc != 4){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: plwase :wmem_bit regAddr end_bit start_bit regVal\n");
		ret = -1;
		goto exit;
	}

	sscanf(argv,"%x %d %d %x",&regAddr,&endbit,&startbit,&regvalue);
	wifi_printk(WIFI_ALWAYS,"reg[%x] endbit[%d] startbit[%d] regVal[%x] \n",regAddr,endbit,startbit,regvalue);
	if((endbit > 31) || (startbit < 0) || (startbit > endbit)){
		wifi_printk(WIFI_ALWAYS,"Invalid endbit or startbit [%d:%d]\n", endbit, startbit);
		 if(rsp_info)
			 sprintf(rsp_info,"Invalid endbit or startbit [%d:%d]\n", endbit, startbit);
		ret = -1;
		goto exit;
	}

	HW_WRITE_REG_BIT(regAddr, endbit, startbit, regvalue);
	if(rsp_info)
		sprintf(rsp_info,"reg:%08x[%d:%d] %08x",regAddr,endbit,startbit,regvalue);
	
exit:
	return ret;
}
//extern char *build_time;

int atbm_get_version(char *rsp_info,int len)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;

	wifi_printk(WIFI_ALWAYS,
		"   Input buffers: %d x %d bytes\n"
		"   Hardware: %d.%d\n"
		"   firmware [%s], ver: %x, build: %d,"
		    " api: %d, cap: 0x%.4X NumOfStations[0x%x] NumOfInterfaces[%x]\n",
		hw_priv->wsm_caps.numInpChBufs,
		hw_priv->wsm_caps.sizeInpChBuf,
		hw_priv->wsm_caps.hardwareId,
		hw_priv->wsm_caps.hardwareSubId,
		hw_priv->fw_lable,
		hw_priv->wsm_caps.firmwareVersion,
		hw_priv->wsm_caps.firmwareBuildNumber,
		hw_priv->wsm_caps.firmwareApiVer,
		hw_priv->wsm_caps.firmwareCap,hw_priv->wsm_caps.NumOfStations,hw_priv->wsm_caps.NumOfInterfaces);
	if(rsp_info)
		snprintf(rsp_info,len,"fw[%x] fw_build[%s]",hw_priv->wsm_caps.firmwareVersion,hw_priv->fw_lable);
	return 0;
}

int atbm_wifi_get_version(int argc,char *argv,char *rsp_info)
{

	atbm_get_version(rsp_info,1024);

	return 0;
}

int atbm_wifi_get_status_info(int argc,char *argv,char *rsp_info)
{
	
	struct atbmwifi_vif *priv=ATBM_NULL;
	int if_id = 0,i = 0;
	int res = 0;
	

	atbm_for_each_vif(&g_hw_prv,priv,if_id){
		if(priv== NULL){
			continue;
		}
		priv= _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,if_id);

		if(priv->iftype == ATBM_NL80211_IFTYPE_STATION){
			
			if(rsp_info)
				res = sprintf(rsp_info + res,"[STA] \r\n"
										"mac[%02x:%02x:%02x:%02x:%02x:%02x]\r\n"
										"ap mac[%02x:%02x:%02x:%02x:%02x:%02x] channel[%d] rssi[%d]\r\n",
										priv->mac_addr[0],priv->mac_addr[1],priv->mac_addr[2],
										priv->mac_addr[3],priv->mac_addr[4],priv->mac_addr[5],
										priv->bss.bssid[0],priv->bss.bssid[1],priv->bss.bssid[2],
										priv->bss.bssid[3],priv->bss.bssid[4],priv->bss.bssid[5],
										priv->bss.channel_num,priv->bss.rssi);
			else
				wifi_printk(WIFI_ALWAYS,"[STA] \r\n mac[%02x:%02x:%02x:%02x:%02x:%02x]\r\n"
										"ap mac[%02x:%02x:%02x:%02x:%02x:%02x] channel[%d] rssi[%d]\r\n",
										priv->mac_addr[0],priv->mac_addr[1],priv->mac_addr[2],
										priv->mac_addr[3],priv->mac_addr[4],priv->mac_addr[5],
										priv->bss.bssid[0],priv->bss.bssid[1],priv->bss.bssid[2],
										priv->bss.bssid[3],priv->bss.bssid[4],priv->bss.bssid[5],
										priv->bss.channel_num,priv->bss.rssi);
			
		}else if(priv->iftype == ATBM_NL80211_IFTYPE_AP){
			res = sprintf(rsp_info + res,"\r\n[AP] bssid[%02x:%02x:%02x:%02x:%02x:%02x] ssid[%s] channel[%d] bw[%s]\r\n",
											priv->config.bssid[0],priv->config.bssid[1],priv->config.bssid[2],
											priv->config.bssid[3],priv->config.bssid[4],priv->config.bssid[5],
											priv->config.ssid,priv->config.channel_index,priv->config.channel_type >= 2?"HT40":"HT20");
			for(i = 1 ; i < ATBMWIFI__MAX_STA_IN_AP_MODE + 1;i++){
				if(priv->link_id_db[i].status == ATBMWIFI__LINK_HARD){
					if(rsp_info)
						res = sprintf(rsp_info + res,"[%d] mac[%02x:%02x:%02x:%02x:%02x:%02x] rssi[%d]\r\n", i,
												priv->link_id_db[i].mac[0],priv->link_id_db[i].mac[1],priv->link_id_db[i].mac[2],
												priv->link_id_db[i].mac[3],priv->link_id_db[i].mac[4],priv->link_id_db[i].mac[5],
												priv->link_id_db[i].sta_priv.rssi);	
					else{
						wifi_printk(WIFI_ALWAYS,"[%d] mac[%02x:%02x:%02x:%02x:%02x:%02x] rssi[%d]\r\n", i,
												priv->link_id_db[i].mac[0],priv->link_id_db[i].mac[1],priv->link_id_db[i].mac[2],
												priv->link_id_db[i].mac[3],priv->link_id_db[i].mac[4],priv->link_id_db[i].mac[5],
												priv->link_id_db[i].sta_priv.rssi);
					}
				}
			}
		}
		
	}

	

	return 0;
}
char *scan_buf_test = NULL;

int atbm_wifi_scan_result(int argc,char *argv,char *rsp_info)
{
	WLAN_BSS_INFO *bss_info;
	WLAN_SCAN_RESULT *pScanResult;
	int res = 0;
	int i = 0;
	if(atbm_wifi_get_init_flag() == 0){
		if(rsp_info)
			sprintf(rsp_info ,"wifi not init \r\n");
		else
			wifi_printk(WIFI_ALWAYS,"wifi not init \n");

		return -1;
	}
	
	if(atbm_scan_get_flag_status() == 1){
		if(rsp_info)
			sprintf(rsp_info ,"sdio_wifi_scan_result wifi scan done \r\n");
		return 0;
	}

	pScanResult = (WLAN_SCAN_RESULT *)scan_buf_test;
	bss_info =  (WLAN_BSS_INFO *)(&pScanResult->bss_info[0]);
	for(i = 0;i < pScanResult->count;i++){
		if(rsp_info){
			res = sprintf(rsp_info+res,"[%d] bssid[%02x:%02x:%02x:%02x:%02x:%02x] channel[%d] ssid[%s]\r\n",i+1,bss_info->BSSID[0],bss_info->BSSID[1],bss_info->BSSID[2],
																		bss_info->BSSID[3],bss_info->BSSID[4],bss_info->BSSID[5],bss_info->chanspec,bss_info->SSID);
		}else{
			wifi_printk(WIFI_ALWAYS,"[%d] bssid[%02x:%02x:%02x:%02x:%02x:%02x] channel[%d] ssid[%s]\r\n",i+1,bss_info->BSSID[0],bss_info->BSSID[1],bss_info->BSSID[2],
																		bss_info->BSSID[3],bss_info->BSSID[4],bss_info->BSSID[5],bss_info->chanspec,bss_info->SSID);
		}

	}
	if(scan_buf_test)
		atbm_kfree(scan_buf_test);

	return 0;
}

static int atbm_wifi_start_scan(atbm_void *arg)
{
	
	(void)arg;
	wifi_printk(WIFI_ALWAYS, "atbm wifi driver scan\n");
	atbm_wifi_scan_network(scan_buf_test,5000);
	atbm_ThreadStopEvent(0);

	return 0;
}

int atbm_wifi_scan(int argc,char *argv,char *rsp_info)
{
	if(atbm_wifi_get_init_flag() == 0){
		if(rsp_info)
			sprintf(rsp_info ,"wifi not init \r\n");
		else
			wifi_printk(WIFI_ALWAYS,"wifi not init \n");

		return -1;
	}
	atbm_wifi_on(0);
	atbm_SleepMs(100);

	atbm_createThread("Atbm_TEST", atbm_wifi_start_scan, NULL, TEST_TASK_PRIO);
	
	return 0;
	
}



extern unsigned int atbm_set_debug_level_mask(unsigned int val);
atbm_uint32 atbm_set_debug_level(atbm_uint32 val)
{
	return atbm_set_debug_level_mask(val);	
}
char * atbm_debug_level_to_string(unsigned int level_mask)
{
	switch(level_mask){
		case ATBM_BIT(0):return "WIFI_TX";
		case ATBM_BIT(1):return "WIFI_RX";
		case ATBM_BIT(2):return "WIFI_WSM";
		case ATBM_BIT(3):return "WIFI_PS";
		case ATBM_BIT(4):return "WIFI_QUEUE";
		case ATBM_BIT(5):return "WIFI_IF";
		case ATBM_BIT(6):return "WIFI_DBG_MSG";
		case ATBM_BIT(7):return "WIFI_DBG_ANY";
		case ATBM_BIT(8):return "WIFI_DBG_INIT";
		case ATBM_BIT(9):return "WIFI_DBG_ERROR";
		case ATBM_BIT(10):return "WIFI_WARN_CODE";
		case ATBM_BIT(11):return "WIFI_OS";
		case ATBM_BIT(12):return "WIFI_CONNECT";
		case ATBM_BIT(13):return "WIFI_SCAN";
		case ATBM_BIT(14):return "WIFI_RATE";
		case ATBM_BIT(15):return "WIFI_ATCMD";
		case ATBM_BIT(16):return "WIFI_WPA";
		case ATBM_BIT(17):return "WIFI_BH";
		case ATBM_BIT(18):return "WIFI_TASK";
		case ATBM_BIT(19):return "WIFI_DPLL";
		case ATBM_BIT(20):return "WIFI_ALWAYS";
		case ATBM_BIT(21):return "WIFI_SDIO";
		case ATBM_BIT(22):return "WIFI_WPS";
		case ATBM_BIT(23):return "WIFI_SAE";
		case ATBM_BIT(24):return "WIFI_BASETUP";
		case ATBM_BIT(25):return "WIFI_BLE";
		case ATBM_BIT(26):return "WIFI_QUEUE_LOCK";
		default:
			return "UNKNOW";
	}
}


int atbm_wifi_set_debug_mask(int argc,char *argv,char *rsp_info)
{
	int ret = 0,pos = 0,res = 0,i = 0;
	unsigned int level_mask = 0;
	char *level_str = NULL;
	if(argc != 1){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: plwase :wmem_bit regAddr end_bit start_bit regVal\n");
		ret = -1;
		goto exit;
	}
	sscanf(argv,"%x",&level_mask);
	wifi_printk(WIFI_ALWAYS,"argv[%s] level_mask[%x] \n",argv,level_mask);
	atbm_set_debug_level(level_mask);
	if(rsp_info)
		res = sprintf(rsp_info,"open debug level:level_mask[%x]\r\n",level_mask);
	pos += res;
	for(i = 0;i < (sizeof(unsigned int)*8);i++){
		if(level_mask & ATBM_BIT(i)){
			level_str = atbm_debug_level_to_string(ATBM_BIT(i));
			if(rsp_info)
				res = sprintf(rsp_info+pos,"===>>> %s \r\n",level_str);
			pos += res;
		}
	}
exit:

	return ret;
}
extern unsigned int atbm_get_debug_level_mask(void);
int atbm_wifi_get_debug_mask(int argc,char *argv,char *rsp_info)
{
	int pos = 0,res = 0,i = 0;
	unsigned int level_mask = atbm_get_debug_level_mask();
	char *level_str = NULL;

	wifi_printk(WIFI_ALWAYS,"level_mask = %x \n",level_mask);
	if(rsp_info)
		res = sprintf(rsp_info,"open debug level:level_mask[%x]\r\n",level_mask);
	pos += res;
	for(i = 0;i < (sizeof(unsigned int)*8);i++){
		//wifi_printk(WIFI_ALWAYS,"bit(%d) %s  \n",i,(level_mask & ATBM_BIT(i)) == 1?"mattch":"no match");
		if(level_mask & ATBM_BIT(i)){			
			level_str = atbm_debug_level_to_string(ATBM_BIT(i));
			if(rsp_info)
				res = sprintf(rsp_info+pos,"===>>> %s \r\n",level_str);
			pos += res;
		}
	}
	return 0;
}
int atbmwifi_power_consumption_regulation(int val,int mode,unsigned char *resp)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct atbmwifi_vif	*priv;
	int beacon_int = 0,ret = 0;
	struct wsm_p2p_ps_modeinfo mi={0};
	if(mode == 0){
		mi.oppPsCTWindow = val;
	}else{
		priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,1);
		beacon_int = priv->config.beaconInterval;
		if(val < 0){
			wifi_printk(WIFI_ALWAYS,"val=%d ,not allow\n",val);
			if(resp)
				sprintf(resp,"beacon int[%d] , val[%d] not allow\n",beacon_int,val);
			return -1;
		}
		
		
		if(val > (beacon_int-10)){
			val = beacon_int-10;
		}
		if(val)
			mi.oppPsCTWindow = val | 0x80;
		else
			mi.oppPsCTWindow = val;
	}
	mi.count 		= 0;
	mi.duration 	= 5000;
	mi.interval		= 5000;
	mi.startTime	= 0x004C4B40;
	ret = wsm_set_p2p_ps_modeinfo(hw_priv,&mi,1);
	wifi_printk(WIFI_ALWAYS,"beacon int[%d] ,PS val[%d]\n",beacon_int,val);
	if(resp)
		sprintf(resp,"beacon int[%d] , val[%d]\n",beacon_int,val);
	return ret;
}

int atbm_wifi_power_consumption_regulation(int argc,char *argv,char *rsp_info)
{
	int val = 0;
	int mode = 0;
	if(argc != 2){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: plwase :pc_set value mode\n");
		return -1;
	}
	sscanf(argv,"%d %d",&val,&mode);

	wifi_printk(WIFI_ALWAYS,"val = %d mode [%s]\n",val,mode == 0?"sta":"ap");
	return atbmwifi_power_consumption_regulation(val,mode,rsp_info);
}
extern int ht40_to_ht20;
int atbm_wifi_set_bw(int argc,char *argv,char *rsp_info)
{
	int val = 0;

	val = atoi(argv);
	ht40_to_ht20 = val;
	
	if(rsp_info)
			 sprintf(rsp_info,"no_ht20 = %d\n",ht40_to_ht20);
	return 0;
}

int atbm_wifi_set_target_txpower(int argc,char *argv,char *rsp_info)
{
	int mode,rateIndex,bw,power,ret = 0;
	if(argc != 1){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: argv(%s)\n",argv);
		return -1;
	}
	sscanf(argv,"%d,%d,%d,%d",&mode,&rateIndex,&bw,&power);
	wifi_printk(WIFI_ALWAYS,"mode(%d),rateIndex(%d),bw(%d),power(%d) \n",mode,rateIndex,bw,power);

	ret = atbm_set_target_power(mode,rateIndex,bw,power);
	if(ret < 0){
		if(rsp_info)
			 sprintf(rsp_info,"mode(%d),rateIndex(%d),bw(%d),power(%d) \n",mode,rateIndex,bw,power);
	}
	return ret;
}

/*
 * atbm_str_to_x10_int - 将十进制字符串转为放大 10 倍的整数
 * 例如 "14.5" -> 145, "14" -> 140, "-12.5" -> -125
 * 仅支持一位小数
 */
static int atbm_str_to_x10_int(const char *str, int *out)
{
	int int_part = 0;
	int frac_part = 0;
	int sign = 1;
	const char *p = str;

	if (!str || !out)
		return -1;

	while (*p == ' ' || *p == '\t')
		p++;

	if (*p == '-') {
		sign = -1;
		p++;
	} else if (*p == '+') {
		p++;
	}

	if (*p == '\0')
		return -1;

	while (*p >= '0' && *p <= '9') {
		int_part = int_part * 10 + (*p - '0');
		p++;
	}

	if (*p == '.') {
		p++;
		if (*p < '0' || *p > '9')
			return -1;
		frac_part = *p - '0';
		p++;
		while (*p >= '0' && *p <= '9')
			p++;
	}

	while (*p == ' ' || *p == '\t')
		p++;

	if (*p != '\0')
		return -1;

	*out = sign * (int_part * 10 + frac_part);
	return 0;
}

int atbm_wifi_set_power_target(int argc,char *argv,char *rsp_info)
{
	int power_x10 = 0;
	int power_x4 = 0;
	int ret = 0;

	if(argc != 1){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: argv(%s)\n",argv);
		return -1;
	}

	if (atbm_str_to_x10_int(argv, &power_x10) != 0) {
		if (rsp_info)
			sprintf(rsp_info, "Invalid param: power(%s), use e.g. 14 or 14.5\n", argv);
		wifi_printk(WIFI_ALWAYS, "power target invalid(%s)\n", argv);
		return -1;
	}

	power_x4 = (power_x10 * 4) / 10;
	wifi_printk(WIFI_ALWAYS, "power target(%d/10) x4=%d\n", power_x10, power_x4);

	atbm_internal_set_power_target(power_x4);

	if (rsp_info) {
		int frac = power_x10 % 10;

		if (frac < 0)
			frac = -frac;
		if (frac)
			sprintf(rsp_info, "power target(%d.%d)\n",
				power_x10 / 10, frac);
		else
			sprintf(rsp_info, "power target(%d)\n", power_x10 / 10);
	}

	return ret;
}

int atbm_wifi_get_power_target(int argc,char *argv,char *rsp_info)
{
	int power_x4,ret = 0;
	int power_dB = 0;

	power_x4 = atbm_internal_get_power_target();
	power_dB = (power_x4*10)/4;
	wifi_printk(WIFI_ALWAYS,"power target(%d/10) \n", power_dB);
	
	if(rsp_info)
		sprintf(rsp_info,"power target(%d/10) \n", power_dB);

	return ret;
}

//[10,100] step 10,--> duty cycle percentage
int atbm_wifi_set_duty_cycle(int argc,char *argv,char *rsp_info)
{
	int duty_cycle = 1,ret = 0;

	if(argc != 1){
		if(rsp_info)
			 sprintf(rsp_info,"Invalid param: argv(%s)\n",argv);
		return -1;
	}
	sscanf(argv,"%d",&duty_cycle);
	wifi_printk(WIFI_ALWAYS,"duty cycle(%d) \n",duty_cycle);

	// Apply duty cycle setting (implementation-specific)
	atbm_etf_set_duty_cycle(duty_cycle/10);

	if(rsp_info)
		sprintf(rsp_info,"duty cycle(%d) \n",duty_cycle);

	return ret;
}

int atbm_wifi_get_cca_threshold(int argc,char *argv,char *rsp_info)
{
	int cca = 0,ret = 0;
	ret = atbmwifi_get_cca_threshold(&cca);
	
	if(rsp_info)
			 sprintf(rsp_info,"cca_threshold(%d) \n",cca);
	
	return ret;
}

static int sdio_wifi_init(atbm_void *arg)
{
	(void)arg;
	wifi_printk(WIFI_ALWAYS, "atbm wifi driver init\n");
	atbm_wifi_hw_init();
	atbm_ThreadStopEvent(0);

	return 0;
}

int atAtbmApiTest(int argc,char *argv,char *rsp_info)
{
	//atbm_func_test();
	return 0;
}

int atAtbmWifiStart(int argc,char *argv,char *rsp_info)
{
	wifi_printk(WIFI_ALWAYS, "atbm wifi init cmd start\n");
	atbm_createThread("Atbm_TEST", sdio_wifi_init, NULL, TEST_TASK_PRIO);
	return 0;
}



atbm_at_cmd_t atbm_cmd_cli[]={
	{"functest",8,atAtbmApiTest,"functest"},
	{"wifistart",9,atAtbmWifiStart,"wifistart"},
	{"rf_start",8,atbm_wifi_start_rf_test,"rf_start noSigTest"},
	{"start_tx",8,atbm_wifi_start_tx,"start_tx chan mode rate bw chOff ldpc pktlen precom"},
	{"singletone_tx",13,atbm_wifi_singletone_tx,"singletone_tx channal"},
	{"stop_tx",7,atbm_wifi_stop_tx,"stop_tx"},
	{"start_rx",8,atbm_wifi_start_rx,"start_rx chan bw chOff mode"},
	{"stop_rx",7,atbm_wifi_stop_rx,"stop_rx"},
	{"get_efuse",9,atbm_wifi_get_efuse,"get_efuse"},
	{"get_first_efuse",15,atbm_wifi_get_first_efuse,"get_first_efuse"},
	{"get_efuse_free",14,atbm_wifi_get_efuse_free,"get_efuse_free"},
	{"get_reg_dcxo",12,atbm_wifi_get_reg_dcxo,"get_reg_dcxo"},
	{"set_reg_dcxo",12,atbm_wifi_set_reg_dcxo,"set_reg_dcxo dcxo"},
	{"set_efuse_dcxo",14,atbm_wifi_set_efuse_dcxo,"set_efuse_dcxo dcxo write_rom"},
	{"set_efuse_tjroom",16,atbm_wifi_set_efuse_tjroom,"set_efuse_tjroom tjroom"},
	{"set_efuse_pdetk",15,atbm_wifi_set_efuse_pdetk,"set_efuse_pdetk pdetk1 pdetk2 pdetk3 pdetk4"},
	{"get_pdet_data",13,atbm_wifi_get_pdet_data,"get_pdet_data <1:Vdc0|2:Vdet0>"},
	{"set_efuse_temp",14,atbm_wifi_set_efuse_temp,"set_efuse_temp flag [gain1 gain2 gain3 tjroom k1 k2 k3] (coeus/oceanus) or [tjroom k1 k2 k3 k4] (oceanus lite)"},
	{"set_pdetk_apply",15,atbm_wifi_set_pdetk_apply,"set_pdetk_apply"},
	{"set_temp_dcxo_table",19,atbm_wifi_set_temp_dcxo_table,"set_temp_dcxo_table (builtin temp/dcxo table)"},
	{"set_temp_coeff",14,atbm_wifi_set_temp_coeff,"set_temp_coeff 2g_coef 5g_coef enable(0:fw default,1:driver coef)"},
	{"set_efuse_gain",14,atbm_wifi_set_efuse_deltagain,"set_efuse_gain gain1 gain2 gain3 write_rom"},
	{"set_efuse_mac",13,atbm_wifi_set_efuse_mac,"set_efuse_mac xx:xx:xx:xx:xx:xx"},
	{"set_efuse_gain_adj",18,atbm_wifi_set_efuse_gain_compensation_value,"set_efuse_gain gain write_rom"},
	{"set_ladder_txpower",18,atbm_wifi_set_ladder_txpower,"set_ladder_txpower ladder"},
	{"conn_ap",7,atbm_wifi_conn_ap,"conn_ap ssid psk"},
	{"start_ap",8,atbm_wifi_start_ap,"start_ap channel hiddssid ssid psk"},
	{"tx_rate",7,atbm_wifi_fix_tx_rate,"tx_rate rate_id"},
	{"lmac_log",8,atbm_wifi_lmac_log,"lmac_log open"},
	{"fwcmd",5,atbm_wifi_fwcmd,"fwcmd cmdline"},
	{"rmem_bit",8,atbm_wifi_read_reg_bit,"rmem_bit regAddr end_bit start_bit"},
	{"wmem_bit",8,atbm_wifi_write_reg_bit,"wmem_bit regAddr end_bit start_bit regVal"},
#if 0
	{"scan_open",9,atbm_wifi_network_scan_open,"scan_open"},
	{"scan_close",10,atbm_wifi_network_scan_close,"scan_close"},
	{"scan_start",10,atbm_wifi_network_scan_start,"scan_start"},
	{"get_scan_res",12,atbm_wifi_get_network_scan_results,"get_scan_res"},
#endif
	{"scan",4,atbm_wifi_scan,"scan"},
	{"scan_r",6,atbm_wifi_scan_result,"scan_r"},
	{"version",7,atbm_wifi_get_version,"version"},
	{"get_status_info",15,atbm_wifi_get_status_info,"get_status_info"},
	{"debug_mask",10,atbm_wifi_set_debug_mask,"debug_mask hex_value"},
	{"get_debug_mask",14,atbm_wifi_get_debug_mask,"get_debug_mask"},
	//{"wifi_conn_open",14,atbm_wifi_conn_open,"wifi_conn_open conn_ssid"},
	//{"wifi_conn_close",15,atbm_wifi_conn_close,"scan_close"},
	//{"wifi_conn_greresult",19,atbm_wifi_conn_greresult,"wifi_conn_greresult"},
	{"pc_set",6,atbm_wifi_power_consumption_regulation,"pc_set val mode"},
	{"bw",2,atbm_wifi_set_bw,"bw val,bw 1 ,force HT40"},
//	{"param_change",12,atbm_wifi_change_param,"param_change id value"},
	{"set_txpower",11,atbm_wifi_set_target_txpower,"set_txpower mode,rateIndex,bw,power"},
	{"set_power_target",16,atbm_wifi_set_power_target,"set_power_target power"},
	{"get_power_target",16,atbm_wifi_get_power_target,"get_power_target"},
	{"set_duty_cycle",14,atbm_wifi_set_duty_cycle,"set_duty_cycle duty_cycle"},
	{"get_cca_stat",12,atbm_wifi_get_cca_threshold,"get_cca_stat"},	
#ifdef PERFORMINFO_CPU
	{"cpu_load",8,atbm_wifi_get_cpu_load,"cpu_load"},	
#endif
	{"NULL",-1,NULL,NULL},
};

/*****************************************************
参数说明：
	CmdBuffer ：命令字符串
	rsp_info  ：返回结果，用于某些平台回显


******************************************************/


/****************************************************************************
* AT+SPWIFITEST NPI 薄封装 — 供 ATS 层直接调用
****************************************************************************/

extern int wsm_get_efuse_data(struct atbmwifi_common *hw_priv, void *buf, int len);

int atbm_wifi_eut_read_reg32(atbm_uint32 addr, atbm_uint32 *val)
{
	if (val == NULL)
		return -1;
	return atbm_direct_read_reg_32(&g_hw_prv, addr, val);
}

int atbm_wifi_eut_write_reg32(atbm_uint32 addr, atbm_uint32 val)
{
	return atbm_direct_write_reg_32(&g_hw_prv, addr, val);
}

int atbm_wifi_eut_get_dcxo(int *dcxo)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	struct efuse_headr efuse_data;
	memset(&efuse_data, 0, sizeof(efuse_data));

	if (dcxo == NULL)
		return -1;
	if (wsm_get_efuse_data(hw_priv, &efuse_data, sizeof(efuse_data)) != 0)
		return -1;
	*dcxo = efuse_data.dcxo_trim;	
	return 0;
}

int atbm_wifi_eut_set_dcxo(int dcxo)
{
	char buf[8];

	if (dcxo < 0 || dcxo > 63)
		return -1;
	snprintf(buf, sizeof(buf), "%d", dcxo);
	return atbm_wifi_set_reg_dcxo(1, buf, NULL);
}

int atbm_wifi_eut_stop_rx_stats(int *good, int *err, int *rssi)
{
	char rsp[64] = {0};
	int g = 0, e = 0, r = 0;
	int ret;

	ret = atbm_wifi_stop_rx(0, NULL, rsp);
	if (ret != 0)
		return ret;
	if (sscanf(rsp, "rxSuc[%d] rxErr[%d] rssi[%d]", &g, &e, &r) == 3) {
		if (good)
			*good = g;
		if (err)
			*err = e;
		if (rssi)
			*rssi = r;
		return 0;
	}
	return -1;
}

int atbm_wifi_eut_get_rx_packet_count(atbm_uint32 *success_count, atbm_uint32 *error_count)
{
	atbm_uint32 rxTotal = 0, rxError = 0;
	if (success_count == NULL || error_count == NULL)
		return -1;
	rxTotal = HW_READ_REG_BIT(0x0ACD002C, 31, 0) + HW_READ_REG_BIT(0x0ACD012C, 31, 0);
	rxError = HW_READ_REG_BIT(0x0ACD0024, 31, 0) + HW_READ_REG_BIT(0x0ACD0130, 31, 0);
	*success_count = rxTotal - rxError;
	*error_count = rxError;
	return 0;
}

int atbm_wifi_eut_get_rssi(int *rssi_dbm)
{
	atbm_int8 rssi = 0;
	rssi = HW_READ_REG_BIT(0x0AC80C30, 18, 11);
	*rssi_dbm = rssi;
	return 0;
}

int atbm_wifi_eut_get_chip_id(char *buf, int len)
{
	if (buf == NULL || len <= 0)
		return -1;
	snprintf(buf, len, "%x", (unsigned)atbm_hw_priv_chip_id());
	return 0;
}

/** @brief 从 fw_lable 中解析 "Mon D YYYY HH:MM:SS"，输出 "HH:MM YYYY-MM-DD" */
static int atbm_eut_parse_fw_build_time(const char *fw_lable, char *out, int out_len)
{
	static const char *months[] = {
		"Jan", "Feb", "Mar", "Apr", "May", "Jun",
		"Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
	};
	const char *p;
	int i, day, year, hour, min, sec;

	if (fw_lable == NULL || out == NULL || out_len < 18)
		return -1;

	for (i = 0; i < 12; i++) {
		p = strstr(fw_lable, months[i]);
		if (p == NULL)
			continue;
		if (sscanf(p, "%*3s %d %d %d:%d:%d",
			   &day, &year, &hour, &min, &sec) >= 5) {
			snprintf(out, out_len, "%02d:%02d %04d-%02d-%02d",
				 hour, min, year, i + 1, day);
			return 0;
		}
	}
	return -1;
}

int atbm_wifi_eut_get_fw_version(char *buf, int len)
{
	struct atbmwifi_common *hw_priv = &g_hw_prv;
	char build_time[24];

	if (buf == NULL || len <= 0)
		return -1;

	if (atbm_eut_parse_fw_build_time((const char *)hw_priv->fw_lable,
					 build_time, sizeof(build_time)) != 0)
		snprintf(buf, len,
			 "Platform Version:UNISOC8910-C6~Project Version:UW5132~unknown~");
	else
		snprintf(buf, len,
			 "Platform Version:UNISOC8910-C6~Project Version:UW5132~%s~",
			 build_time);
	return 0;
}

int atbm_wifi_eut_read_efuse_block(int block_id, atbm_uint32 *val)
{
	*val = 0;
	return 0;
}

int atbm_cli_run_cmd(char *CmdBuffer,char *rsp_info)
{
	char cmd_buf[32] = {0};
	int cmd_len = 0;
	char *cmd_ptr_end = NULL;
	char *arg_ptr_start = NULL,*arg_ptr = NULL;
	int arg_num = 0;
	atbm_at_cmd_t *cmd_t = atbm_cmd_cli;
	int found = 0,i = 0,ret = 0 , len = 0,ret_val = 0;
	
	/*
		Count the number of parameters
	*/
	if(CmdBuffer == NULL)
		goto cmd_null;
	
	wifi_printk(WIFI_ALWAYS,"%s: CmdBuffer[%s] \n",__func__,CmdBuffer);
	arg_ptr = CmdBuffer;
	do{
		arg_ptr = strchr(arg_ptr + 1,' ');
		if(arg_ptr)
			arg_num++;
	}while(arg_ptr);
		
	if(arg_num > 0){
		/*
			get cmd & cmd len
		*/
		
		cmd_ptr_end = strchr(CmdBuffer,' ');
		cmd_len = cmd_ptr_end - CmdBuffer;
		atbm_memcpy(cmd_buf,CmdBuffer,cmd_len);
		/*
			get param head point
		*/
		arg_ptr_start = cmd_ptr_end + 1;
	}else{/*no param*/
		cmd_len = strlen(CmdBuffer);
		atbm_memcpy(cmd_buf,CmdBuffer,cmd_len);
	}
	wifi_printk(WIFI_ALWAYS,"%s: Cmd[%s][%d] param[%s] param num[%d]\n",__func__,cmd_buf,cmd_len,arg_ptr_start?arg_ptr_start:"NULL",arg_num);
	
	for(i = 0;cmd_t[i].cmd_len != -1;i++){
		if((cmd_len == cmd_t[i].cmd_len)  && (atbm_memcmp(cmd_buf,cmd_t[i].cmd,cmd_len) == 0)){
			found = 1;
			break;
		}
	}

	
	if(found){
		ret = cmd_t[i].func(arg_num, arg_ptr_start,rsp_info);
		if(ret < 0){
			wifi_printk(WIFI_ALWAYS,"cmd:%s ? \n",cmd_t[i].uage);
		}
	}else{
cmd_null:	
		wifi_printk(WIFI_ALWAYS,"cmd not found!\n");
		for(i = 0;cmd_t[i].cmd_len != -1;i++){
			wifi_printk(WIFI_ALWAYS,"supporrt cmd[%s] [%s] \n",cmd_t[i].cmd,cmd_t[i].uage);
			if(rsp_info){
				ret_val = snprintf(rsp_info + len,0x800,"supporrt cmd[%s] [%s]\r\n",cmd_t[i].cmd,cmd_t[i].uage);
				len = len + ret_val;
			}
		}
		
	}
	

	return ret;
}





