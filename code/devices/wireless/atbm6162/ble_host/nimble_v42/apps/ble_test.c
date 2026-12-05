#include "atbm_hal.h"


int ble_start(){
	return lib_ble_main();
}

int ble_stop(){
	return nimble_release();
}

int ble_cmd(char *cmd){
	return cli_set_event(cmd, strlen(cmd));
}


#include <rtthread.h>
#ifdef RT_USING_FINSH
#include <finsh.h>
FINSH_FUNCTION_EXPORT(ble_start, ble_start(void));
FINSH_FUNCTION_EXPORT(ble_stop, ble_stop(void));
FINSH_FUNCTION_EXPORT(ble_cmd, ble_cmd(char *cmd));
#endif



