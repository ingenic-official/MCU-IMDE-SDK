#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "atbm_config.h"
#include "atbm_hal.h"
#include "atbm_wifi_driver_api.h"
#include <shell.h>
#include "shell_cmd.h"
extern struct atbmwifi_common g_hw_prv;
extern int g_wifi_init_done;
#define  ATBM_SDIO_WIFI_LIB_VERSION      "0.5.0"

int atbm6031_init(int mode)
{
    if(!g_wifi_init_done) {
        wifi_printk(WIFI_ATCMD,"ATBM WIFI DRIVER VER: %s\n",ATBM_SDIO_WIFI_LIB_VERSION);
        atbm_wifi_hw_init();
    }
    if(!g_wifi_init_done)
        return -1;
    if(mode <0 || mode > 1){
        wifi_printk(WIFI_DBG_ERROR,"set mode: %d err\r\n",mode);
        return -1;
    }
    atbm_wifi_on(mode);
    wifi_printk(WIFI_ATCMD,"atbm6031_set_mode %d \n", mode);
	return 0;
}

int atbm_wifi_report_scan_results()
{
    int i;
    struct atbmwifi_vif *priv = _atbmwifi_hwpriv_to_vifpriv(&g_hw_prv,0);
    int ap_count=priv->scan_ret.len;
    struct atbmwifi_scan_result_info *info = priv->scan_ret.info;

    wifi_printk(WIFI_SCAN,"ap count(%d)\r\n",ap_count);
    for( i = 0; i < ap_count; i++) {
        wifi_printk(WIFI_SCAN,"%-20s  "MACSTR"    %-8d    %-8d\r\n",
                    info->ssid,MAC2STR(info->BSSID),info->channel,info->rssi);
        info++;
    }

    if (priv->scan_ret.info)
    {
        atbm_kfree(priv->scan_ret.info);
        priv->scan_ret.info = NULL;
    }
    return 0;
}

int atbm6031_scan()
{
    struct atbmwifi_vif *priv = g_hw_prv.vif_list[0];

    atbm_wifi_on(ATBM_WIFI_STA_MODE);
    if (atbmwifi_scan_process(priv)){
          return -1;
    }
    //wait scan done,, wait scan complete
    return 0;
}

int atbm6031_join(char *ssid,char *pwd, int channel)
{
    if(!g_wifi_init_done)
        return -1;

    wifi_printk(WIFI_ALWAYS, "atbm603x_join...\r\n");
    atbm_wifi_on(ATBM_WIFI_STA_MODE);
    if(channel >=1 && channel <=14){
        wifi_printk(WIFI_ALWAYS, "set channel:%d\r\n",channel);
        //atbm_wifi_set_fast_connect_mode(1, channel, NULL);
    }

    return atbm_wifi_sta_join_ap(ssid, NULL, 0, 0,pwd);
}

int atbm6031_softap(char *ssid,char *pwd, int channel,int hidden )
{
    if(!g_wifi_init_done)
        return -1;

    int ssidlen=0;
    int pwd_len=0;
    ATBM_SECURITY_TYPE key_mgmt=ATBM_KEY_NONE;
    if(ssid){
       ssidlen = strlen(ssid);
    }
    if(pwd){
        pwd_len = strlen(pwd);
        key_mgmt = ATBM_KEY_WPA2;
    }
    atbm_wifi_on(ATBM_WIFI_AP_MODE);
    struct atbmwifi_vif *priv = g_hw_prv.vif_list[1];
    priv->ieee80211n_enable=1;
    wifi_StartAP_vif(1,ssid,ssidlen , pwd,pwd_len, channel, key_mgmt,hidden);
    wifi_printk(WIFI_ALWAYS, " %s softap start ...... \r\n", __FUNCTION__);
    return 0;
}

int atbm6031_disconnect()
{
    if(!g_wifi_init_done)
        return -1;
    atbm_wifi_sta_disjoin_ap();
    return 0;
}

int atbm6031_ap_stop()
{
    if(!g_wifi_init_done)
        return -1;
    atbm_wifi_off(ATBM_WIFI_AP_MODE);
	return 0;
}

extern atbm_int32 atbm_wifi_get_rssi_avg(atbm_void);
int atbm6031_get_rssi()
{
    if(!g_wifi_init_done)
        return -1;

    return atbm_wifi_get_rssi_avg();
}

extern void ble_test(int argc ,char **argv);
void atbm_wifi_app_cmd(struct cmd_arg *arg,int argc, char **args)
{
    if(argc < 2){
        iot_printf("atbmwifi  \n");
        iot_printf("\t  mode sta/ap/p2p \n");
        iot_printf("\t  scan  \n");
        iot_printf("\t  join ssid key  \n");
        iot_printf("\t  disc  \n");
        iot_printf("\t  ap ssid key  \n");
        iot_printf("\t  ap_stop  \n");
        iot_printf("\t  get_rssi  \n");
        wifi_test_help();
        return;
    }
    if (!strcmp(args[1], "mode"))
    {
        if (!strcmp(args[2], "sta"))
        {
            atbm6031_init(0);
        }
        else if (!strcmp(args[2], "ap"))
        {
            atbm6031_init(1);
        }
        else if (!strcmp(args[2], "p2p"))
        {
            atbm6031_init(0);
        }
        else
        {
            iot_printf("not support\n");
        }
    }
    else if (!strcmp(args[1], "scan"))
    {
        atbm6031_scan();
    }
    else if (!strcmp(args[1], "join"))
    {
        if (argc == 3)
        {
            atbm6031_join(args[2],NULL, 0);
        }
        if (argc == 4)
        {
            atbm6031_join(args[2],args[3], 0);
        }    
    }
    else if (!strcmp(args[1], "disc"))
    {
        atbm6031_disconnect();
    }
    else if (!strcmp(args[1], "ap"))
    {
        if (argc == 3)
        {
            atbm6031_softap(args[2],NULL, 36,0 );
        }
        if (argc == 4)
        {
            atbm6031_softap(args[2],args[3], 36,0);
        }  
        if (argc == 5)
        {
            atbm6031_softap(args[2],args[3], atoi(args[4]),0);
        }  
    }
    else if (!strcmp(args[1], "ap_stop"))
    {
        atbm6031_ap_stop();
    }
    else if (!strcmp(args[1], "get_rssi"))
    {
        iot_printf("get rssi:%d\n", atbm6031_get_rssi());
    }
    else if (!strcmp(args[1], "ble_test"))
    {
        ble_test(argc-1 ,&args[1]);
    } 
    else if (!strcmp(args[1], "func_test"))
    {
        atbm_func_test();
    } 
    else{
        atbm_wifi_test(arg, argc, args);
        //iot_printf("bad para\n");
    }
}
