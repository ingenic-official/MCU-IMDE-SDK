#include "atbm_special.h"
#include "atbm_hal.h"
//#include "atbm_os_app_api.h"

#define WLAN_SPECIAL_IE 233



#define STR2MAC1		"%02x:%02x:%02x:%02x:%02x:%02x"
#define MAC2STR1(a)  a[0],a[1],a[2],a[3],a[4],a[5]

extern int  atbmwifi_ap_start_beacon(struct atbmwifi_vif *priv);
extern int atbmwifi_ap_start_proberesp(struct atbmwifi_vif *priv);
extern 	int atbm_internal_cmd_scan_triger(struct atbmwifi_vif *priv,scan_param_t * scan_param,atbm_uint8 *chan_list,atbm_uint8 chan_num);
unsigned char *atbm_ieee80211_find_ie(unsigned char eid,  unsigned char *ies, int len);

void ieee80211_special_filter_rx_package_handle(struct atbmwifi_vif *priv,struct atbm_buff *skb);
int atbm_set_frame_filter(struct atbmwifi_common *hw_priv,struct atbmwifi_vif *priv,unsigned int n_filters,
		  struct ieee80211_special_filter *filter_table,char enable);

int set_special_beacon(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len);

int set_special_proberesp(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len);
int set_special_scan(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len,char chan);




unsigned char *atbm_ieee80211_find_ie(unsigned char eid,  unsigned char *ies, int len)
{
	while (len > 2 && ies[0] != eid) {
		len -= ies[1] + 2;
		ies += ies[1] + 2;
	}
	if (len < 2)
		return NULL;
	if (len < 2 + ies[1])
		return NULL;
	return ies;
}
extern struct atbmwifi_ieee80211_supported_band atbmwifi_band_2ghz;
int atbmwifi_scan_triger(struct atbmwifi_vif *priv,scan_param_t * scan_param,atbm_uint8 *chan_list,atbm_uint8 chan_num)
{
	int ret;
	int i;
	struct atbmwifi_common *hw_priv = NULL;//_atbmwifi_vifpriv_to_hwpriv(priv);
	struct wsm_ssid ssids;
    struct wsm_scan scan;

	atbm_memset(&ssids, 0, sizeof(struct wsm_ssid));
	atbm_memset(&scan, 0, sizeof(struct wsm_scan));

	atbm_uint8 all_channel[14] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14};


	if (!priv)
	{
		wifi_printk(WIFI_SCAN,"atbmwifi_scan_triger : priv is NULL \n");
		return -1;
	}
	hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);
	scan.scanType = WSM_SCAN_TYPE_FOREGROUND;
	scan.scanFlags =0;
	scan.numOfProbeRequests = 2;
	scan.probeDelay = 100;
	if(scan_param)
		scan.numOfChannels = scan_param->end_chan - scan_param->start_chan + 1/*atbmwifi_band_2ghz.n_channels*/;
	else if(chan_list)
		scan.numOfChannels = chan_num;
	else
		scan.numOfChannels = 14;
	
	priv->scan.status = 0;
	priv->scan.if_id = priv->if_id;
	priv->scan.in_progress = 1;
	wifi_printk(WIFI_ALWAYS,"%s:scan.in_progress set! \n",__FUNCTION__);
	scan.maxTransmitRate = WSM_TRANSMIT_RATE_1;

	
	if (priv->scan.direct_probe){
		scan.maxTransmitRate = WSM_TRANSMIT_RATE_6;
	}



	scan.band =  WSM_PHY_BAND_2_4G;
	if (priv->join_status == ATBMWIFI__JOIN_STATUS_STA) {
		scan.scanType = WSM_SCAN_TYPE_BACKGROUND;
		scan.scanFlags = WSM_SCAN_FLAG_FORCE_BACKGROUND;
		
	}
	if (priv->if_id)
		scan.scanFlags |= WSM_FLAG_MAC_INSTANCE_1;
	else
		scan.scanFlags &= ~WSM_FLAG_MAC_INSTANCE_1;
	/*It's no need set ScanThrohold*/
	scan.autoScanInterval = (0<< 24)|(120 * 1024); /* 30 seconds, -70 rssi */
	scan.numOfSSIDs = 1;
	scan.ssids = &ssids;

#if (CONFIG_P2P == 0)
	if(priv->scan_no_connect){
		scan.ssids->length = 0;
		scan.numOfSSIDs = 0;
		scan.ssids = NULL;
	}
	else 
#endif
	{
		
		if(scan_param && scan_param->ssid_len != 0){
			atbm_memset(&priv->ssid[0],0,ATBM_IEEE80211_MAX_SSID_LEN);
			atbm_memcpy(&priv->ssid[0],scan_param->ssid,scan_param->ssid_len);
			priv->ssid_length = scan_param->ssid_len;	
		}

		if(priv->ssid_length > 0){
			atbm_memset(scan.ssids->ssid,0,32);
			if(priv->ssid_length < 31){
				atbm_memcpy(scan.ssids->ssid ,&priv->ssid[0], priv->ssid_length);
				scan.ssids->length = priv->ssid_length;
			}else{
				atbm_memcpy(scan.ssids->ssid ,&priv->ssid[0], 31);
				scan.ssids->length = 31;
			}
			scan.numOfSSIDs = 1;
			wifi_printk(WIFI_ALWAYS,"%s :scan.ssids.ssid[%s]\n",__FUNCTION__,scan.ssids->ssid);
		}
		if(priv->special_scan == 2){
			scan.numOfSSIDs = 0;
		}
	}
	scan.ch = (struct wsm_scan_ch *)atbm_kmalloc(sizeof(struct wsm_scan_ch)*scan.numOfChannels,GFP_KERNEL);
	if (!scan.ch) {
		priv->scan.status = -ATBM_ENOMEM;
		wifi_printk(WIFI_ALWAYS,"%s zalloc fail %d\n",__FUNCTION__,sizeof(struct wsm_scan_ch)*scan.numOfChannels);
		return 0;
	}

	/*
		set scan channel 
	*/
	for (i = 0; i < scan.numOfChannels; i++) {		
			scan.ch[i].minChannelTime = 55;//45;
			scan.ch[i].maxChannelTime = 105;//75;
			/*
				记录要扫描的信道号
			*/
			if(scan_param){
				scan.ch[i].number = atbmwifi_band_2ghz.channels[all_channel[i + scan_param->start_chan - 1] - 1].hw_value;
				scan.ch[i].txPowerLevel = atbmwifi_band_2ghz.channels[all_channel[i + scan_param->start_chan - 1] - 1].max_power;
			}else if(chan_list){
				scan.ch[i].number = atbmwifi_band_2ghz.channels[chan_list[i - 1] - 1].hw_value;
				scan.ch[i].txPowerLevel = atbmwifi_band_2ghz.channels[chan_list[i - 1] - 1].max_power;
			}else{
				scan.ch[i].number = atbmwifi_band_2ghz.channels[all_channel[i] - 1].hw_value;
				scan.ch[i].txPowerLevel = atbmwifi_band_2ghz.channels[all_channel[i] - 1].max_power;
			}
			wifi_printk(WIFI_ALWAYS,"scan channel [%d] [%d][%d]\n",scan.ch[i].number,
				scan.ch[i].minChannelTime,scan.ch[i].maxChannelTime);
	}
	wifi_printk(WIFI_ALWAYS,"atbm_scan_work if_id(%d),numOfChannels(%d),numOfSSIDs(%d)(%d)\n",priv->if_id,
		scan.numOfChannels,scan.numOfSSIDs,scan.probeDelay);
	ret = wsm_scan(hw_priv, &scan, priv->if_id);
	atbm_kfree(scan.ch);

	if(ret){
		wifi_printk(WIFI_ALWAYS,"%s fail \n",__FUNCTION__);
		//add by wp ,scan fail
		priv->scan.in_progress = 0;
		priv->scan.ApScan_in_process = 0;
		wifi_printk(WIFI_ALWAYS,"%s:scan.in_progress clear! \n",__FUNCTION__);
	}
	atbmwifi_event_uplayer(priv,ATBM_WIFI_SCANSTART_EVENT,0);
	return ret;

}




int ieee80211_internal_scan_triger(struct atbmwifi_vif *priv,scan_param_t * scan_param,atbm_uint8 *chan_list,atbm_uint8 chan_num)
{	
	int ret;
	struct atbmwifi_common *hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);	
	struct wsm_template_frame frame;
	frame.frame_type = WSM_FRAME_TYPE_PROBE_REQUEST;	
	frame.disable =0; 
	frame.rate=0;
	
	if (priv->join_status == ATBMWIFI__JOIN_STATUS_AP)
		return -ATBM_EOPNOTSUPP;
	
	frame.skb = atbmwifi_ieee80211_send_probe_req(priv,ATBM_NULL,priv->extra_ie,priv->extra_ie_len,0);

	if (!frame.skb)
		return -ATBM_ENOMEM;

	ret = wsm_set_template_frame(hw_priv, &frame,
			priv->if_id);
	priv->scan.if_id = priv->if_id;
	

	atbmwifi_scan_triger(priv,scan_param,chan_list,chan_num);
	
	atbm_dev_kfree_skb(frame.skb);
	
	return ret;
}



/****************************************************
Function Name: atbmwifi_scan_process
Return: scan status,0 success,other fail
******************************************************/
 int atbm_internal_cmd_scan_triger(struct atbmwifi_vif *priv,scan_param_t * scan_param,atbm_uint8 *chan_list,atbm_uint8 chan_num)
{

	struct atbmwifi_common *hw_priv = NULL;
	int i = 0,j = 0;
	atbm_uint8  buff[14] = {0},buff_len;
	if(!atbmwifi_is_sta_mode(priv->iftype)) {	
		wifi_printk(WIFI_ALWAYS,"not support scan in AP mode!\n");
		return -1;		
	}
	if(!priv->enabled){
		wifi_printk(WIFI_ALWAYS,"not support not enabled!\n");
		return -2;
	}

	if(priv->scan.scan_smartconfig){
		wifi_printk(WIFI_ALWAYS,"scan_smartconfig now!please try later!\n");
		return -3;
   }
	
	if((priv->assoc_ok==0) && ( priv->join_status == ATBMWIFI__JOIN_STATUS_STA)){
		 wifi_printk(WIFI_ALWAYS,"join now!please try later!\n");
		 return -6;
	}

	if(!priv->scan.in_progress){
		if(priv->scan_ret.info == ATBM_NULL){
			priv->scan_ret.info = (struct atbmwifi_scan_result_info *)atbm_kmalloc(sizeof(struct atbmwifi_scan_result_info) * MAX_SCAN_INFO_NUM,GFP_KERNEL);
			if(priv->scan_ret.info == ATBM_NULL){
				wifi_printk(WIFI_ALWAYS,"scan malloc fail!");
				return -4;
			}
		}
		priv->scan_ret.len = 0;
		priv->scan.if_id = priv->if_id;
		priv->scan_expire = 2;
		priv->scan_no_connect_back = priv->scan_no_connect;
		
		if(priv->special_scan == 1)
			priv->scan_no_connect = 1;
		else
			priv->scan_no_connect = 0;

		/*
			channel limit with country 
		*/
		hw_priv = priv->hw_priv;
		if(scan_param){
			if(scan_param->start_chan > hw_priv->country_channel){
				wifi_printk(WIFI_ALWAYS,"ERROR!!! country [%s] scan chan not allow !!!  scan start chan %d\n",hw_priv->country_code,scan_param->start_chan);
				return -1;
			}
			if(scan_param->end_chan > hw_priv->country_channel){
				wifi_printk(WIFI_ALWAYS,"WARING!! country [%s]  scan channel limit %d , original channel %d\n",hw_priv->country_code,hw_priv->country_channel,scan_param->end_chan);
				scan_param->end_chan = hw_priv->country_channel;
			}
		}else if(chan_list && (chan_num != 0)){
			buff_len = chan_num;
			for(i=0;i<chan_num;i++){
				if(chan_list[i] <= hw_priv->country_channel){
					buff[j++] = chan_list[i];
				}else{
					buff_len--;	
				}
			}
			if(buff_len == 0){
				wifi_printk(WIFI_ALWAYS,"ERROR!!! country [%s] ,scan chan not allow !!! \n",hw_priv->country_code);
				return -1;
			}
			if(buff_len != chan_num){
				memcpy(chan_list,buff,buff_len);
				chan_num = buff_len;
			}
		}
		
		return ieee80211_internal_scan_triger(priv,scan_param,chan_list,chan_num);
	}
	else {
		wifi_printk(WIFI_ALWAYS,"scan busy!please try later!");
		return -5;
	}
}




/*
Handles administrative frames returned by private filters

contains : beacon / probe req / probe respones

*/
void ieee80211_special_filter_rx_package_handle(struct atbmwifi_vif *priv,struct atbm_buff *skb)
{
	struct atbmwifi_ieee80211_mgmt *mgmt = (struct atbmwifi_ieee80211_mgmt *)ATBM_OS_SKB_DATA(skb);
	unsigned char *elements;
	int baselen;
	struct atbmwifi_ieee802_11_elems elems;
	struct atbmwifi_ieee80211_rx_status *rx_status = ATBM_IEEE80211_SKB_RXCB(skb);
	int freq;
	char ssid[32]={0};
	const unsigned char *ie = NULL;

	int len = 0;
//	atbm_uint8 * data = ATBM_NULL;


	if(atbmwifi_ieee80211_is_beacon(mgmt->frame_control)){
		
		baselen = offsetof(struct atbmwifi_ieee80211_mgmt, u.beacon.variable);
		if (baselen > ATBM_OS_SKB_LEN(skb)){
			wifi_printk(WIFI_DBG_ERROR,"[beacon] error ! \n");
		}
		elements = mgmt->u.beacon.variable;
		atbm_ieee802_11_parse_elems(elements, skb->dlen - baselen, &elems);
		if (elems.ds_params && elems.ds_params_len == 1)
			freq = atbmwifi_ieee80211_channel_to_frequency(elems.ds_params[0],
						      rx_status->band);
		else
			freq = rx_status->freq;

		memcpy(ssid,elems.ssid,elems.ssid_len);
		freq = (freq-2407)/5;

		ie = atbm_ieee80211_find_ie(WLAN_SPECIAL_IE,mgmt->u.beacon.variable,
				                   ATBM_OS_SKB_LEN(skb)-offsetof(struct atbmwifi_ieee80211_mgmt, u.beacon.variable));
			
		if(ie){
			char special_data[255]={0};
			memcpy(special_data,ie+2,ie[1]);
			wifi_printk(WIFI_DBG_ERROR,"[beacon] from ["STR2MAC1"] channel[%d] ssid[%s] ie[%d][%d][%s]\n",MAC2STR1(mgmt->bssid),freq,ssid,ie[0],ie[1],special_data);
		}else{
			wifi_printk(WIFI_DBG_ERROR,"[beacon] from ["STR2MAC1"] channel[%d] ssid[%s] \n",MAC2STR1(mgmt->bssid),freq,ssid);
		}
		
	}
	else if(atbmwifi_ieee80211_is_probe_req(mgmt->frame_control)){
		baselen = offsetof(struct atbmwifi_ieee80211_mgmt, u.probe_req.variable);
		if (baselen > ATBM_OS_SKB_LEN(skb)){
			wifi_printk(WIFI_DBG_ERROR,"[probereq] error ! \n");
		}
		elements = mgmt->u.probe_req.variable;
		atbm_ieee802_11_parse_elems((atbm_uint8 *)elements, len, &elems);	
		if (elems.ds_params && elems.ds_params_len == 1)
			freq = atbmwifi_ieee80211_channel_to_frequency(elems.ds_params[0],
						      rx_status->band);
		else
			freq = rx_status->freq;
		
		freq = (freq-2407)/5;	
		ie = atbm_ieee80211_find_ie(WLAN_SPECIAL_IE,mgmt->u.probe_req.variable,
				                   ATBM_OS_SKB_LEN(skb)-offsetof(struct atbmwifi_ieee80211_mgmt, u.probe_req.variable));		
		if(ie){
			char special_data[255]={0};
			memcpy(special_data,ie+2,ie[1]);
			wifi_printk(WIFI_DBG_ERROR,"[probereq] from ["STR2MAC1"] channel[%d] special ie[%d][%d][%s]\n",MAC2STR1(mgmt->sa),freq,ie[0],ie[1],special_data);

		}else
			wifi_printk(WIFI_DBG_ERROR,"[probereq] from ["STR2MAC1"] channel[%d] \n",MAC2STR1(mgmt->sa),freq);
		
	}
	else if(atbmwifi_ieee80211_is_probe_resp(mgmt->frame_control)){

		baselen = offsetof(struct atbmwifi_ieee80211_mgmt, u.probe_resp.variable);
		if (baselen > ATBM_OS_SKB_LEN(skb)){
			wifi_printk(WIFI_DBG_ERROR,"[beacon] error ! \n");
		}
		elements = mgmt->u.probe_resp.variable;
		atbm_ieee802_11_parse_elems(elements, skb->dlen - baselen, &elems);
		if (elems.ds_params && elems.ds_params_len == 1)
			freq = atbmwifi_ieee80211_channel_to_frequency(elems.ds_params[0],rx_status->band);
		else
			freq = rx_status->freq;

		memcpy(ssid,elems.ssid,elems.ssid_len);
		freq = (freq-2407)/5;

		ie = atbm_ieee80211_find_ie(WLAN_SPECIAL_IE,mgmt->u.probe_resp.variable,
				                   ATBM_OS_SKB_LEN(skb)-offsetof(struct atbmwifi_ieee80211_mgmt, u.probe_resp.variable));	
		if(ie){
			char special_data[255]={0};
			memcpy(special_data,ie+2,ie[1]);
			wifi_printk(WIFI_DBG_ERROR,"[probe resp] from ["STR2MAC1"] channel[%d] ssid[%s] ie[%d][%d][%s]\n",MAC2STR1(mgmt->bssid),freq,ssid,ie[0],ie[1],special_data);
		}else{
			wifi_printk(WIFI_DBG_ERROR,"[probe resp] from ["STR2MAC1"] channel[%d] ssid[%s] \n",MAC2STR1(mgmt->bssid),freq,ssid);
		}
		
	
	}
	else {
		wifi_printk(WIFI_DBG_ERROR,"[others][%x] from ["STR2MAC1"]\n",mgmt->frame_control,MAC2STR1(mgmt->sa));
	}

		atbm_dev_kfree_skb(skb);
}


int atbm_set_frame_filter(struct atbmwifi_common *hw_priv,struct atbmwifi_vif *priv,unsigned int n_filters,
		  struct ieee80211_special_filter *filter_table,char enable)
{
	int ret;
	struct wsm_beacon_filter_table table;
	int index = 0;
	struct wsm_beacon_filter_control enabled = {
		.enabled = 0,
		.bcn_count = 1,
	};
	if(n_filters && (enable == 1)){
		memset(&table,0,sizeof(struct wsm_beacon_filter_table));

		for(index = 0;index < n_filters;index ++){
			table.entry[index].ieId = filter_table[index].filter_action;
			memcpy(table.entry[index].oui,filter_table[index].oui,3);

			if(filter_table[index].flags & SPECIAL_F_FLAGS_FRAME_TYPE){
				table.entry[index].actionFlags = WSM_BEACON_FILTER_FRAME_TYPE;
				wifi_printk(WIFI_DBG_ERROR,"%s:frame [%d]\n",__func__,table.entry[index].ieId);
			}
			else if(filter_table[index].flags & SPECIAL_F_FLAGS_FRAME_OUI){
				table.entry[index].actionFlags = WSM_BEACON_FILTER_ACTION_ENABLE | WSM_BEACON_FILTER_OUI;
				wifi_printk(WIFI_DBG_ERROR,"%s:ie_oui ie[%d],oui[%d:%d:%d]\n",__func__,
				table.entry[index].ieId,table.entry[index].oui[0],table.entry[index].oui[1],table.entry[index].oui[2]);
			}
			else if(filter_table[index].flags & SPECIAL_F_FLAGS_FRAME_IE){
				table.entry[index].actionFlags = WSM_BEACON_FILTER_ACTION_ENABLE;
				wifi_printk(WIFI_DBG_ERROR,"%s:ie [%d]\n",__func__,table.entry[index].ieId);
			}
			else
				wifi_printk(WIFI_DBG_ERROR,"%s:set error\n",__func__);
		}

		table.numOfIEs = atbm_cpu_to_le32(n_filters);
		
		ret = wsm_set_beacon_filter_table(hw_priv,&table,priv->if_id);

		if(ret != 0)
			return ret;
	}
	enabled.enabled = enable == 1;
	ret = wsm_beacon_filter_control(hw_priv,
					&enabled, priv->if_id);

	return ret;
	
}

 
/*
	insert special ie to beacon to lmac

special_ie:
	IE ID + IE_LEN + IE DATA
special_ie_len:
	IE_LEN + 2



*/
int set_special_beacon(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len)
{
	atbm_uint8 *ie_buf;
//	int ie_len = 0;
	
	if(special_ie && (special_ie_len > 0)){

		//ie_len = strlen(ie);

		if(special_ie_len > 257){
			wifi_printk(WIFI_DBG_ERROR,"%s:ie_len lager 255 , ie_len = %d\n",__func__,special_ie_len);
			return -1;
		}
		
		ie_buf = (atbm_uint8 *)atbm_kmalloc(special_ie_len,GFP_KERNEL);
		if(!ie_buf){
			wifi_printk(WIFI_DBG_ERROR,"%s:ie_buf is NULL\n",__func__);
			return -1;
		}
		atbm_memset(ie_buf,0,special_ie_len);
		
		if(priv->special_extra_ie){
			atbm_kfree(priv->special_extra_ie);
		}
		priv->special_extra_ie = ie_buf;
	//	priv->special_extra_ie[0] = WLAN_SPECIAL_IE; // ie id
	//	priv->special_extra_ie[1] = ie_len;
		atbm_memcpy(priv->special_extra_ie,special_ie,special_ie_len);
		priv->special_extra_ie_len =  special_ie_len;
	}else{
		wifi_printk(WIFI_DBG_ERROR,"%s:ie is NULL,clear private IE \n",__func__);
		if(priv->special_extra_ie){
			atbm_kfree(priv->special_extra_ie);
		}
		priv->special_extra_ie = NULL;
		priv->special_extra_ie_len = 0;
	//	return -1;
	}
	hostapd_init_extra_ie(priv);
	priv->special_beacon_set = 1;
	atbmwifi_ap_start_beacon(priv);
	priv->special_beacon_set = 0;


	return 0;
}


/*
	insert special ie to PROBE RESP to lmac

special_ie:
	IE ID + IE_LEN + IE DATA
special_ie_len:
	IE_LEN + 2



*/
int set_special_proberesp(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len)
{
	atbm_uint8 *ie_buf;
	//int ie_len = 0;
	
	if(special_ie && (special_ie_len > 0)){

		//ie_len = strlen(ie);

		if(special_ie_len > 257){
			wifi_printk(WIFI_DBG_ERROR,"%s:ie_len lager 255 , ie_len = %d\n",__func__,special_ie_len);
			return -1;
		}
		
		ie_buf = (atbm_uint8 *)atbm_kmalloc(special_ie_len,GFP_KERNEL);
		if(!ie_buf){
			wifi_printk(WIFI_DBG_ERROR,"%s:ie_buf is NULL\n",__func__);
			return -1;
		}
		atbm_memset(ie_buf,0,special_ie_len);
		
		if(priv->special_extra_ie){
			atbm_kfree(priv->special_extra_ie);
		}
		priv->special_extra_ie = ie_buf;
	//	priv->special_extra_ie[0] = WLAN_SPECIAL_IE; // ie id
	//	priv->special_extra_ie[1] = ie_len;
		atbm_memcpy(priv->special_extra_ie,special_ie,special_ie_len);
		priv->special_extra_ie_len = special_ie_len;
	}else{
		wifi_printk(WIFI_DBG_ERROR,"%s:ie is NULL,clear private IE \n",__func__);
		if(priv->special_extra_ie){
			atbm_kfree(priv->special_extra_ie);
		}
		priv->special_extra_ie = NULL;
		priv->special_extra_ie_len = 0;
	}
	hostapd_init_extra_ie(priv);
	priv->special_beacon_set = 0;
	atbmwifi_ap_start_proberesp(priv);


	return 0;
}
/*
special_ie:
	IE ID + IE_LEN + IE DATA
special_ie_len:
	IE_LEN + 2

*/
int send_special_proberesp(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len,char *dst_mac)
{

	atbm_uint8 *ie_buf;
	//int ie_len = 0;
	//int ret;
	struct atbmwifi_common *hw_priv = _atbmwifi_vifpriv_to_hwpriv(priv);
	struct wsm_template_frame frame={0};
	
	if(!special_ie){
		wifi_printk(WIFI_DBG_ERROR,"%s:ie is NULL \n",__func__);
		return -1;
	}
	
	//ie_len = strlen(ie);

	if(special_ie_len > 257){
		wifi_printk(WIFI_DBG_ERROR,"%s:ie_len lager 255 , ie_len = %d\n",__func__,special_ie_len);
		return -1;
	}

	if(!dst_mac){
		wifi_printk(WIFI_DBG_ERROR,"%s:dst_mac is NULL\n",__func__);
		return -1;
	}
	
	ie_buf = (atbm_uint8 *)atbm_kmalloc(special_ie_len,GFP_KERNEL);
	if(!ie_buf){
		wifi_printk(WIFI_DBG_ERROR,"%s:ie_buf is NULL\n",__func__);
		return -1;
	}
	atbm_memset(ie_buf,0,special_ie_len);
	
	if(priv->special_extra_ie){
		atbm_kfree(priv->special_extra_ie);
	}
	priv->special_extra_ie = ie_buf;
	//priv->extra_ie[0] = WLAN_SPECIAL_IE; // ie id
	//priv->extra_ie[1] = ie_len;
	atbm_memcpy(priv->special_extra_ie,special_ie,special_ie_len);
	priv->special_extra_ie_len =  special_ie_len;

	
	/*set dst mac addr*/
	atbm_memcpy(priv->daddr,dst_mac,6);

	hostapd_init_extra_ie(priv);
	frame.frame_type = WSM_FRAME_TYPE_PROBE_RESPONSE;
	frame.disable =0; 
	//frame.rate = test_config_txrx.Rate;
	frame.rate = 0;//test_config_txrx.Rate;
	frame.skb = atbmwifi_ieee80211_send_proberesp(priv,priv->extra_ie,priv->extra_ie_len);
	if (ATBM_WARN_ON(!frame.skb))
		return 0;

	
	atbmwifi_tx(hw_priv,frame.skb,priv);
	
//	atbm_dev_kfree_skb(frame.skb);
	return 0;
}



/*
	insert special ie to PROBE REQ and send probe req

special_ie:
	IE ID + IE_LEN + IE DATA
special_ie_len:
	IE_LEN + 2

	
*/

#define SCAN_CHANNEL_COUNT 5
int set_special_scan(struct atbmwifi_vif *priv,unsigned char *special_ie,int special_ie_len,char chan)
{
	
	atbm_uint8 *ie_buf;
	int chan_Num = 0;
	atbm_uint8 chan_list[14] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14};

	if(chan <= 0 || chan > 14){
		wifi_printk(WIFI_DBG_ERROR,"%s:chan(%d) not allow , SCAN all channel \n",__func__,chan);
		//scan_all = 1;
		chan_Num = 14;
	}else{
		memset(chan_list,chan,SCAN_CHANNEL_COUNT);
		chan_Num = SCAN_CHANNEL_COUNT;
	}
	if(special_ie && (special_ie_len > 0)){

		//ie_len = strlen(ie);

		if(special_ie_len > 257){
			wifi_printk(WIFI_DBG_ERROR,"%s:ie_len lager 255 , ie_len = %d\n",__func__,special_ie_len);
			return -1;
		}
		
		ie_buf = (atbm_uint8 *)atbm_kmalloc(special_ie_len,GFP_KERNEL);
		if(!ie_buf){
			wifi_printk(WIFI_DBG_ERROR,"%s:ie_buf is NULL\n",__func__);
			return -1;
		}
		atbm_memset(ie_buf,0,special_ie_len);
		
		if(priv->special_extra_ie){
			atbm_kfree(priv->special_extra_ie);
		}
		priv->special_extra_ie = ie_buf;
		//priv->special_extra_ie[0] = WLAN_SPECIAL_IE; // ie id
		//priv->special_extra_ie[1] = ie_len;
		atbm_memcpy(priv->special_extra_ie,special_ie,special_ie_len);
		priv->special_extra_ie_len =  special_ie_len; 
	}else{
		wifi_printk(WIFI_DBG_ERROR,"%s:ie is NULL,clear private IE \n",__func__);
		if(priv->special_extra_ie){
			atbm_kfree(priv->special_extra_ie);
		}
		priv->special_extra_ie = NULL;
		priv->special_extra_ie_len = 0;
	}

	priv->special_scan = 1;
	
	return atbm_internal_cmd_scan_triger(priv,NULL,chan_list,chan_Num);
	
}




