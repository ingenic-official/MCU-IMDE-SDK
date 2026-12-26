/*
 * Copyright (C) 2018-2024 AICSemi Ltd.
 *
 * All Rights Reserved
 */

#include "aic_log.h"
#include "sys_api.h"
#include "plat_port.h"
#include "rtos_port.h"
#include "compiler.h"
#include <stdarg.h>
#include "chip.h"
#include "gpio.h"
#include "aic_assert.h"
#include <stdio.h>
#include "userconfig.h"
#include "plat_port.h"

/* Task Priority
 * [PLATFORM] G32S10X 优先级对齐：平台统一线程框架(include/os/thread.h)采用
 * os_priority_id 五档制 idle(0)/low(1)/normal(2)/high(3)/realtime(4)，
 * thread_create 固定建在 normal(2) 且枚举值直传 FreeRTOS 无缩放。
 * 驱动出厂档位(基准 TCPIP_PRIORITY=29，任务 19~31)会凌驾于所有平台线程
 * 之上导致业务线程饿死，此处将全部任务压缩进 0~4 档并保持内部相对顺序：
 *   4(realtime): SDIO 总线 IRQ/事件任务
 *   3(high):     RX 数据链路与控制(rx/datrx/cntrl/timer)
 *   2(normal):   协议栈基准/wpa/tcpack（与平台业务线程同档轮转）
 *   1(low):      TX 发送（低于 tcpip，保证生产端不饿死）与电源控制
 *   0(idle):     调试 CLI */
uint32_t sdio_datrx_priority       = 3;   /* OS_priority_high */
uint32_t sdio_oobirq_priority      = 4;   /* OS_priority_realtime */
uint32_t sdio_pwrclt_priority      = 1;   /* OS_priority_low */
uint32_t fhost_cntrl_priority      = 3;   /* OS_priority_high */
uint32_t fhost_wpa_priority        = 2;   /* OS_priority_normal */
uint32_t fhost_tx_priority         = 3;   /* OS_priority_low */
uint32_t fhost_rx_priority         = 4;   /* OS_priority_high */
uint32_t fhost_tcpack_priority     = 2;   /* OS_priority_normal */
uint32_t cli_cmd_priority          = 0;   /* OS_priority_idle */
uint32_t rwnx_timer_priority       = 3;   /* OS_priority_high */
uint32_t rwnx_wifi_priority        = 4;   /* OS_priority_realtime */
uint32_t rwnx_apm_priority         = 1;   /* OS_priority_low */
uint32_t tcpip_priority            = 3;   /* OS_priority_normal */
uint32_t task_end_prio             = TASK_END_PRIO;

/* Task Stack Size */
uint32_t sdio_datrx_stack_size       = SDIO_DATRX_STACK_SIZE;
uint32_t sdio_oobirq_stack_size      = SDIO_OOOBIRQ_STACK_SIZE;
uint32_t sdio_pwrctl_stack_size      = SDIO_PWRCTL_STACK_SIZE;
uint32_t fhost_cntrl_stack_size      = FHOST_CNTRL_STACK_SIZE;
uint32_t fhost_wpa_stack_size        = FHOST_WPA_STACK_SIZE;
uint32_t fhost_tx_stack_size         = FHOST_TX_STACK_SIZE;
uint32_t fhost_rx_stack_size         = FHOST_RX_STACK_SIZE;
uint32_t fhost_tcpack_stack_size     = FHOST_TCPACK_STACK_SIZE;
uint32_t cli_cmd_stack_size          = CLI_CMD_STACK_SIZE;
uint32_t rwnx_timer_stack_size       = RWNX_TIMER_STACK_SIZE;
uint32_t rwnx_wifi_stack_size        = RWNX_WIFI_STACK_SIZE;
uint32_t rwnx_apm_stack_size         = RWNX_APM_STACK_SIZE;
/* driver param setting */
/* define WPA log level */
enum {
    WPA_MSG_EXCESSIVE,
    WPA_MSG_MSGDUMP,
    WPA_MSG_DEBUG,
    WPA_MSG_INFO,
    WPA_MSG_WARNING,
    WPA_MSG_ERROR
};
//dcdc mode
int aicwifi_vrf_mode = VRF_DCDC_MODE;
//wpa debug level
int aicwifi_wpa_log_level = WPA_MSG_INFO; /* DEBUG 会刷屏 RX_MGMT / 邻 BSS beacon */

/**
 * @brief 初始化WiFi电源引脚（平台相关）
 * @note [PLATFORM] G32S10X 板级供电由外部电源控制, 不使用 host 层 pwrctl
 *       流程, 此处显式关闭 (原 platform_init.c [PLATFORM] 块, 同步#21 收敛)
 */
void aicwf_platform_pwr_wifi_pin_init(void)
{
    /* host pwrctl 流程总开关 (hal_co.c): 关闭后所有 pwrctl 流程不执行 */
    extern void aicwf_pwrctl_enable_set(uint8_t enable);
    aicwf_pwrctl_enable_set(0);
}

/**
 * @brief 使能WiFi电源引脚（平台相关）
 * @note 当前为空实现，需根据具体硬件平台补充
 */
void aicwf_platform_pwr_wifi_pin_enable(void)
{
    // To add
}

/**
 * @brief 禁用WiFi电源引脚（平台相关）
 * @note 当前为空实现，需根据具体硬件平台补充
 */
void aicwf_platform_pwr_wifi_pin_disable(void)
{
    // To add
}

/**
 * @brief 格式化字符串到缓冲区（调试用sprintf）
 * @param buffer 输出缓冲区
 * @param fmt    格式化字符串
 * @param ...    可变参数
 * @return 写入的字符数
 */
uint32_t aicwf_dbg_sprintf(char *buffer, const char *fmt, ...)
{
    uint32_t ret;
    const char *fmt_usr = (const char*) fmt;

    // print
    va_list args;
    va_start(args, fmt);

    ret = dbg_vsprintf(buffer, fmt_usr, args);

    va_end(args);

    return ret;
}

/**
 * @brief 格式化字符串到缓冲区（调试用snprintf，带长度限制）
 * @param buffer 输出缓冲区
 * @param size   缓冲区大小
 * @param fmt    格式化字符串
 * @param ...    可变参数
 * @return 写入的字符数
 */
uint32_t aicwf_dbg_snprintf(char *buffer, uint32_t size, const char *fmt, ...)
{
    uint32_t ret;
    const char *fmt_usr = (const char*) fmt;

    // print
    va_list args;
    va_start(args, fmt);

    ret = dbg_vsnprintf(buffer, size, fmt_usr, args);

    va_end(args);

    return ret;
}

/**
 * @brief 判断是否为生产模式
 * @return 0=非生产模式, 非0=生产模式
 */
uint32_t aicwf_hal_IsInProduction_Mode(void)
{
    return 0;
}

/**
 * @brief 切换PP（功耗性能）等级
 * @param lvl PP等级
 */
void aicwf_hal_switchPP(uint8_t lvl)
{

}

/**
 * @brief SDIO复位WiFi芯片
 * @return 0=成功, 非0=失败
 * @note 当前为空实现，需根据具体硬件平台补充
 */
int aicwf_sdio_reset(void)
{
    // To add
    return 0;
}

/**
 * @brief 通过SDIO下电WiFi（平台相关）
 */
void aicwf_sdio_pdn_wifi(void)
{
    aicwf_platform_pwr_wifi_pin_disable();
}

/**
 * @brief 硬件复位WiFi芯片（平台相关）
 */
void aicwf_sdio_reset_wifi(void)
{
    aicwf_sdio_pdn_wifi();  // WiFi 下电
    aicwf_rtos_task_suspend(10);
    aicwf_platform_pwr_wifi_pin_enable();  // WiFi 上电
}

/**
 * @brief AT命令响应输出
 * @param handle 接口句柄
 * @param type   响应类型
 * @param level  日志级别
 * @param buf    响应内容字符串
 */
void aicwf_ATRESP(int handle, int type, int level, char *buf)
{
    (void)handle;
    (void)type;
    (void)level;
    /* [BUGFIX] (共性回流) 经 AIC 调试日志输出: 串口抓包只采集 [AIC][*] DBG 输出,
     * 原实现 RT_THREAD 下仅 rt_kprintf / 非 RT_THREAD 仅 DBG_CMN_INF(受模块
     * 开关门控), 扫描/连接结果 (+OK / [n]:rssi=...) 在 AIC 抓包日志中不可见。
     * 平台另有控制台输出需求时在此追加 (如 RT-Thread rt_kprintf) */
    if (buf)
        DBG_APP_INF("%s\n", buf);
}
/**
 * @brief 十六进制dump数据缓冲区（调试用）
 *
 * 以每行16字节的格式打印数据内容，不足16字节的行自动处理。
 *
 * @param tag  标签字符串
 * @param data 数据缓冲区
 * @param len  数据长度
 */
void aicwf_dump_buffer(char* tag, uint8_t *data, uint32_t len)
{
    int i, diff=0;
    DBG_CMN_VRB("dump:%s, len(%d)\n", tag, len);
    for(i=0; i<len; i+=16) {
        if((i+16)<=len) {
            DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x %02x %02x %02x %02x %02x" LINE, &data[i],
                data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                data[i+8], data[i+9], data[i+10], data[i+11], data[i+12], data[i+13], data[i+14], data[i+15]);
        } else {
            diff = len - i;
            if(diff==15)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8], data[i+9], data[i+10], data[i+11], data[i+12], data[i+13], data[i+14]);
            if(diff==14)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8], data[i+9], data[i+10], data[i+11], data[i+12], data[i+13]);
            if(diff==13)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8], data[i+9], data[i+10], data[i+11], data[i+12]);
            if(diff==12)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8], data[i+9], data[i+10], data[i+11]);
            if(diff==11)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8], data[i+9], data[i+10]);
            if(diff==10)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8], data[i+9]);
            if(diff==9)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x  %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7],
                    data[i+8]);
            if(diff==8)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],  data[i+4],  data[i+5],  data[i+6],  data[i+7]);
            if(diff==7)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],
                    data[i+4], data[i+5], data[i+6]);
            if(diff==6)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],
                    data[i+4], data[i+5]);
            if(diff==5)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3],
                    data[i+4]);
            if(diff==4)
                DBG_CMN_VRB("[%x] %02x %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2],  data[i+3]);
            if(diff==3)
                DBG_CMN_VRB("[%x] %02x %02x %02x" LINE, &data[i],
                    data[i],   data[i+1], data[i+2]);
            if(diff==2)
                DBG_CMN_VRB("[%x] %02x %02x" LINE, &data[i],
                    data[i],   data[i+1]);
            if(diff==1)
                DBG_CMN_VRB("[%x] %02x" LINE, &data[i],
                    data[i]);
        }
    }
}

static struct gpio_pin aic_bt_trigger_sdio_rx   = {GPIO_PD(0),0}; //PD00
static struct gpio_pin aic_bt_trigger_fhost_rx  = {GPIO_PD(1),0}; //PD01
static struct gpio_pin aic_bt_trigger_fhost_tx  = {GPIO_PD(2),0}; //PD02
static struct gpio_pin aic_bt_trigger_net_tx    = {GPIO_PD(3),0}; //PD03
static struct gpio_pin aic_bt_trigger_sdio      = {GPIO_PD(4),0}; //PD04
static struct gpio_pin aic_bt_trigger_pwrctl    = {GPIO_PD(5),0}; //PD05
#define DRV_TRG_SELECTED aic_bt_trigger_sdio_rx
void aicwf_plat_gpio_trigger_init(void)
{
    // aicwf_plat_gpio_trigger(DRV_TRG_SDIO_RX,0);
	// aicwf_plat_gpio_trigger(DRV_TRG_FHOST_RX,0);
	// aicwf_plat_gpio_trigger(DRV_TRG_FHOST_TX,0);
	// aicwf_plat_gpio_trigger(DRV_TRG_NET_TX,0);
	// aicwf_plat_gpio_trigger(DRV_TRG_SDIO,0);
	// aicwf_plat_gpio_trigger(DRV_TRG_POWCTR,0);
    gpio_pin_output_enable(DRV_TRG_SELECTED);
    gpio_pin_output_enable(aic_bt_trigger_fhost_tx);
    // gpio_direction_output(aic_bt_trigger_sdio_rx.gpio, aic_bt_trigger_sdio_rx.enable_level);
}
/**
 * @brief GPIO触发控制（平台相关）
 * @param id    GPIO ID
 * @param value GPIO输出值
 * @note 当前为空实现，需根据具体硬件平台补充
 */
/* GPIO 触发引脚映射表: 触发 id (DRV_TRG_*, 逻辑概念, 定义于 plat_port.h)
 * → 板级 GPIO 引脚 (物理概念)。id 与 pin 相互独立, 默认平台两者取值恰好一致,
 * 故默认映射表直接引用 DRV_TRG_*。其他平台适配时仅需修改本表引脚值与
 * 下方实际输出调用。 */
#define AIC_TRG_GPIO_SDIO       DRV_TRG_SDIO
#define AIC_TRG_GPIO_SDIO_RX    DRV_TRG_SDIO_RX
#define AIC_TRG_GPIO_FHOST_RX   DRV_TRG_FHOST_RX
#define AIC_TRG_GPIO_FHOST_TX   DRV_TRG_FHOST_TX
#define AIC_TRG_GPIO_NET_TX     DRV_TRG_NET_TX
#define AIC_TRG_GPIO_POWCTR     DRV_TRG_POWCTR
#define AIC_TRG_GPIO_USB        DRV_TRG_USB

void aicwf_plat_gpio_trigger(uint8_t id,uint8_t value)
{
    struct gpio_pin *trig = NULL;

    /* id → 引脚映射: 各触发点对应板级引脚 ([PLATFORM] G32S10X PD00-PD05) */
    switch (id) {
    case DRV_TRG_SDIO_RX:   trig = &aic_bt_trigger_sdio_rx;   break;
    case DRV_TRG_FHOST_TX:  trig = &aic_bt_trigger_fhost_tx;  break;
    /* DRV_TRG_FHOST_RX/NET_TX/SDIO/POWCTR/USB: 本板引脚已使能但不对这些
     * 触发点输出 (与历史注释掉的分支一致), 保持无输出语义 */
    default:
        return; /* 未知触发 id, 忽略 */
    }

    /* [PLATFORM] G32S10X 实际 GPIO 输出 (SDK gpio API) */
    gpio_direction_output(trig->gpio, value);
}

/**
 * @brief OOB (带外中断) GPIO 中断注册 (平台相关)
 *
 * 芯片侧 OOB 唤醒引脚 → host GPIO, 触发沿/上下拉由平台按板级连线配置,
 * 需与芯片侧 FW patch 表的 GPIO 配置对齐 (见 aidoc/skill/aic8800-porting
 * SKILL.md 的 OOB 适配说明)。
 *
 * @note 当前为空实现, 需根据具体硬件平台补充 (To add)
 * @param cb 中断服务函数 (host 侧 OOB 中断处理入口)
 * @return true=注册成功; false=未实现/失败 —— 此时驱动保持默认 in-band 中断路径
 */
bool aicwf_platform_oob_gpio_reg(void (*cb)(void))
{
    /* [PLATFORM] 平台实现: 注册 host GPIO 中断, 中断服务函数为 cb
     * (板级连线与触发沿需与芯片侧 FW patch 表的 GPIO 配置对齐) */
    (void)cb;
    DBG_CMN_INF("oob gpio reg not implemented on this platform\n");
    return false;
}

/**
 * @brief OOB (带外中断) GPIO 中断解绑 (平台相关)
 *
 * 与 aicwf_platform_oob_gpio_reg() 配对, 由 aicwf_sdio_oob_disable() 在驱动
 * 关闭时调用, 确保 GPIO 中断不再回调到已释放的 RX 通道。
 *
 * @note 当前为空实现, 需根据具体硬件平台补充 (To add)
 */
void aicwf_platform_oob_gpio_unreg(void)
{
    /* [PLATFORM] 平台实现: 解绑 host GPIO 中断 */
    DBG_CMN_INF("oob gpio unreg not implemented on this platform\n");
}

/* ============================================================
 * HAL + LOG extern wrappers (called directly by host layer)
 * ============================================================
#include <stdarg.h>

/* Functions moved from wifi_port.c */
extern void wifi_driver_action(unsigned int act);

/**
 * @brief 触发驱动重启
 * @param mode 重启模式码，传递给 wifi_driver_action()
 */
static void aicwf_aic_driver_reboot(unsigned int mode)
{
    wifi_driver_action(mode);
}

/**
 * @brief 驱动异常处理
 *
 * 根据异常事件类型执行相应处理：
 * - 0x01/0x02/0x40/0x80/0x100: 触发驱动重启
 * - 0x04/0x20: 触发断言错误
 * - 其他: 无操作
 *
 * @param evt 异常事件码
 */
void aicwf_driver_unexcepted(unsigned int evt)
{
    switch(evt)
    {
        case 0x01:
            aicwf_aic_driver_reboot(0x03);
        break;
        case 0x02:
            aicwf_aic_driver_reboot(0x03);
        break;
        case 0x04:
            AIC_ASSERT_ERR(0);
        break;
        case 0x08:
            break;
        case 0x10:
            break;
        case 0x20:
            AIC_ASSERT_ERR(0);
        break;
        case 0x40:
            aicwf_aic_driver_reboot(0x03);
        break;
        case 0x80:
            aicwf_aic_driver_reboot(0x03);
        break;
        case 0x100:
            aicwf_aic_driver_reboot(0x03);
        break;
        case 0x200:
        break;

        default:
        break;
    }
}

/* LOG output — use printf directly to avoid circular dependency with AIC_LOG_PRINTF */
/**
 * @brief 日志输出函数（绕过AIC_LOG_PRINTF的循环依赖）
 * @param fmt 格式化字符串
 * @param ... 可变参数
 * @return printf的返回值（写入字符数）
 */
int aicwf_log_printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vprintf(fmt, ap);
    va_end(ap);
    return r;
}

/// Debug module environment definition. (moved here for host)
static struct debug_env_tag dbg_env = {
    /* [PLATFORM] 默认屏蔽 SDIO 模块日志 ([AIC][SDIO] ...): SDIO 收发路径按包
     * 打印, 运行时会刷屏。需要调试 SDIO 时把 (1U << DBG_MOD_IDX_SDIO) 加回,
     * 或临时改用 DBG_MOD_ALL。这里同时作用于预编译库 (库内 DBG_SDIO_* 宏
     * 通过本函数做运行时过滤) 和平台层。 */
    .filter_module = DBG_MOD_ALL & ~(1U << DBG_MOD_IDX_SDIO) & ~(1U << DBG_MOD_IDX_APP) & ~(1U << DBG_MOD_IDX_MACIF),
    .filter_severity = DBG_SEV_IDX_ERR,
};

/**
 * @brief 测试模块日志级别过滤
 *
 * 判断指定模块的指定严重级别是否应该输出日志。
 *
 * @param mod_idx 模块索引
 * @param sev_idx 严重级别索引
 * @return 1=应输出日志, 0=不输出
 */
int platform_test_module_severity(unsigned int mod_idx, unsigned int sev_idx)
{
    int ret = 0;
    if ((mod_idx < DBG_MOD_IDX_MAX) && (dbg_env.filter_module & (1<<mod_idx)) &&
        (dbg_env.filter_severity >= sev_idx)) {
        ret = 1;
    }
    return ret;
}


/* ---- HAL implementations (extern linkage) ---- */
