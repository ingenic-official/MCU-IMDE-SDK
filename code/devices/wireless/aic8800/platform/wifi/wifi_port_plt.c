/*
 * Copyright (C) 2018-2024 AICSemi Ltd.
 *
 * All Rights Reserved
 */

#include "wifi_api.h"
#include "sys_api.h"
#include "netif_api.h"
#include "fmac_port.h"
#include "sdio_port.h"
#include "wifi_if.h"
#include "wifi_port_priv.h"
#include "netif_port.h"
#include "aic_assert.h"
#include "aic_log.h"
#include "plat_port.h"
#include "aic_chip_desc.h"
#include "aic_bt_host.h" /* BT host 统一入口 (反向同步 2026-10-21) */
#include "FreeRTOS.h"
#include "mmcsd_core.h"

/* Forward declarations for functions defined in other translation units */
extern void aic_platform_init(void);
extern void wifi_driver_init(void);
// extern void aic_wifi_cmd(char *atcmd, unsigned int athandle, unsigned char chan_num);
extern void aic_wifi_cmd(struct cmd_arg *arg, int argc, char **argv);

/*
 * G32S10X SDK does not provide mmcsd_wait_sdio_ready().
 * In this platform the SDIO card is always present (on-board module),
 * so we stub the wait as an immediate success.
 */
#ifndef MMCSD_HOST_PLUGED
#define MMCSD_HOST_PLUGED  1
#endif


#define lwipx_ipv4_addr(addr) ((addr[0]) | (addr[1] << 8) | (addr[2] << 16) | (addr[3] << 24))

/**
 * @brief 等待SDIO设备就绪
 *
 * 阻塞等待SDIO设备插入并完成驱动注册。
 */
static void aicwf_aic_wifi_sdio_waitready(void)
{
	unsigned int status;

	for (;;) {
		/* G32S10X: SDIO module is always ready (on-board), skip wait */
		status = MMCSD_HOST_PLUGED;
		if (status == MMCSD_HOST_PLUGED) {
			DBG_SDIO_INF("detect sdio device\r\n");
			break;
		}
	}
    aicwf_sdio_drv_register();
}

/**
 * @brief 等待WiFi驱动初始化完成
 *
 * 轮询GetWiFiInitStat()直到驱动初始化完成。
 */
static void aicwf_aic_wifi_wait_driver_init(void)
{
    while (!GetWiFiInitStat()) {
        aicwf_rtos_msleep(200);
    }
}

void cmd_aic_init(void);
/**
 * @brief AIC WiFi驱动演示测试入口
 *
 * 完整的WiFi驱动启动流程：
 * 1. 平台初始化
 * 2. 等待SDIO设备就绪
 * 3. 初始化WiFi驱动
 * 4. 等待驱动初始化完成
 * 5. 初始化MAC和网络接口
 * 6. 配置默认IP/子网掩码
 * 7. 配置GPIO触发
 */
//start aic wifi driver
void aic_wifi_demo_test(void)
{
    uint8_t      addr_server[4] = {192, 168, 13, 1};
    uint8_t      addr_netmask[4] = {255, 255, 255, 0};
    uint32_t     server,mask;
    server = lwipx_ipv4_addr(addr_server);
    mask = lwipx_ipv4_addr(addr_netmask);

	
	aic_platform_init();

    /* [DEMO] SDIO 总线 pwrctl 运行时开关 — 时序: 必须在 wifi_driver_init() 之前。
     * pwrctl 任务/定时器在驱动初始化 (rwnx_main) 内按 g_aic_pwrctl_enable 初值
     * 决定是否创建, 后改不生效。
     *   aic_pwrctl_enable_set(0) = 调试: 总线恒 ACTIVE, 排除休眠时序干扰;
     *   aic_pwrctl_enable_set(1) = 量产默认 (不调用即为 1)。
     * DL 系列 (USB) 不强制关闭, 走量产默认 pwrctl 开启。 */
#if defined(CONFIG_SDIO_BUS_PWRCTRL)
    aic_pwrctl_enable_set(0);
#endif

    aicwf_aic_wifi_sdio_waitready();
    wifi_driver_init();
    aicwf_aic_wifi_wait_driver_init();
	aic_wifi_init_mac();
	
	// aicwf_net_if_plat_init();

    /* [DEMO] FW 日志级别配置 — 时序: 必须在驱动初始化完成后 (aic_wifi_init_mac
     * 之后) 调用, 依赖 g_rwnx_hw 与消息通道就绪。一站式打开: ① 0x13 回传通道
     * 总开关 ② lp_level 总闸门 ③ 模块过滤 ④ 级别阈值。此处配置全模块 + >=INF。
     * DC/DW family 不支持 FW 日志回传 (CFG_PRINT 0x13 通道), 跳过。 */
    if (aic_chip_desc_chipid_get() != AIC_CHIP_ID_8800DC &&
        aic_chip_desc_chipid_get() != AIC_CHIP_ID_8800DW) {
        aic_wifi_fw_log_enable(AIC_FW_MOD_DEFAULT, AIC_FW_SEV_INF);
    }
    /* BT patch 已由驱动初始化加载 (host 无条件 aicbt_init);
     * 统一入口 aic_bt_host_start() 拉起 Bluedroid host (AIC_BT_HOST_BLUEDROID),
     * 未启用时为空实现。内部自检 aic_bt_fw_ready(), fw 未加载则拒绝启动。 */
    (void)aic_bt_host_start();


	aicwf_net_if_set_tousedip(server);
	aicwf_net_if_set_netmask(mask);
	
    aicwf_plat_gpio_trigger_init();	
	cmd_aic_init();
	DBG_FHOST_INF("[%s]%d\n", __func__, __LINE__);
}


void cmd_aic_test(struct cmd_arg *arg, int argc, char **argv)
{

    // aic_wifi_cmd((char*)temp_uart_buf,0,0);
}
/**
 * @brief AT命令测试接口
 *
 * 将串口接收的AT命令转发给WiFi命令处理函数。
 *
 * @param temp_uart_buf 串口接收的AT命令字符串
 */
//test aic wifi command
void cmd_aic_init(void)
{    
	shell_cmd_register(aic_wifi_cmd, "aic_cmd", NULL, "aic test cmd ");
}
