#include "os/os.h"
#include "ble_smart_cfg.h"

#define MAX_SYNC_EVENT_BUFFER_LEN 	512
#define ATBM_SMT_STATUS_STOP		1
#define ATBM_SMT_STATUS_MSG			2


int cfg_done_connected;
static struct wsm_ble_smt_ind ble_smt;

int smt_check_wpa_status()
{
	int wpa_success = 0;

	if(atbm_wifi_isconnected(0)){
		wpa_success=1;
		iot_printf("wpa_success %d\n", wpa_success);
	}
	return wpa_success;
}

void connect_wifi_ap(u8* ssid, u8 ssidLen, u8* pwd, u8 pwdLen)
{
	if (ssidLen > 32 || pwdLen > 64) {
		iot_printf("ssidLen(%d) pwdLen(%d) error!\n", ssidLen, pwdLen);
		return;
	}
	atbm_wifi_on(0);
	atbm_wifi_sta_join_ap(ssid, NULL, 0, 0, pwd);
}

int smt_demo_end_indicate(u8* event_buffer)
{
	int ret = -1;
	int result = 0;
	int i = 0;
	time_t broadcast_suc = 0;
	time_t broadcast_suc_end = 0;
	char buff[32];


	iot_printf("ble smart config end...\n");
	//atbm_smt_status = 0;
	cfg_done_connected = 0;

	do
	{
		memcpy(&ble_smt, event_buffer, sizeof(struct wsm_ble_smt_ind));

		if (ble_smt.status == BLE_SMART_CFG_SSID_PWD_TRANS_END)
		{
			broadcast_suc = atbm_GetOsTimeMs();
			iot_printf( "ble smart config ssid pwd trans Done(0x%X) ssid %s pwd %s\n", ble_smt.status, ble_smt.ssid, ble_smt.pwd);
			connect_wifi_ap(ble_smt.ssid, ble_smt.ssid_len, ble_smt.pwd, ble_smt.pwd_len);
		}
		else if (ble_smt.status == BLE_SMART_CFG_STATUS_END)
		{
		}
		else if (ble_smt.status == BLE_SMART_CFG_STATUS_SUCESS)
		{
			// connect_wifi_ap(ble_smt.ssid, ble_smt.ssid_len, ble_smt.pwd, ble_smt.pwd_len);
			iot_printf( "ble smart config Done(0x%X)\n", ble_smt.status);
		}
		else
		{
			iot_printf( "ble smart config err(0x%X)\n", ble_smt.status);
		}
	} while (0);

	return 0;
}

void ble_test(int argc ,char **argv)
{
	int ret=0;
	int cnt=0;
	char *cmd[256]={0};

	lib_ble_main_init();
	if(argc < 2){
		iot_printf("need nore args!\n");
		return;
	}
	if(strcmp(argv[1],"exit")==0){
		ble_smart_cfg_stop();
		lib_ble_exit();
		return ;
	}

	for (int i = 1; i < argc; i++){
		strcat(cmd, argv[i]);
		strcat(cmd, " ");
	}
	cli_set_event(cmd, strlen(cmd));
}

//DRV_CMD_EXPORT(ble_test, altobeam ble test);