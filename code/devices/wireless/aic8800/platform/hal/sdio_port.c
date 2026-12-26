/*
 * Copyright (C) 2018-2024 AICSemi Ltd.
 *
 * All Rights Reserved
 */

//-------------------------------------------------------------------
// Driver Header Files
//-------------------------------------------------------------------
// ==========================================================================
// [PLATFORM] 以下头文件依赖具体 RTOS/SDK 平台，移植时需替换为平台对应头文件
// TODO: [AIC8800-PORT] 根据目标平台的 SDIO/MMC 子系统，替换以下 include
// ==========================================================================
// G32S10X: 该 SDK 的 SDIO/MMC 头文件位于 riscv1/soc_g32s10x/mmc/
#include "sdio.h"          // 平台 SDIO 子系统
#include "mmcsd_core.h"    // 平台 MMC/SD 核心
#include "mmcsd_card.h"    // 平台 MMC/SD 卡抽象
#include "sdio_api.h"      // 平台 SDIO API
#include "sys_api.h"       // 平台系统 API
// ==========================================================================
// [PLATFORM] 以下为 AIC 项目内部头文件，通常不需要修改
// ==========================================================================
#include "sdio_port.h"
#include "plat_port.h"
#include "rtos_port.h"
#include <errno.h>
#include "aic_log.h"
#include "co_math.h"
/* hal_co.h 依赖 host 内部头文件，仅声明所需函数 */
extern void aicwf_hal_func_release_set(int value);
#ifdef CONFIG_OOB
#include "aic_chip_desc.h" /* aic_chip_desc_chipid_get / AIC_CHIP_ID_xxx (OOB 表选择) */
/* ==========================================================================
 * OOB (Out-Of-Band) 中断 — platform 层全自持, host 层零 OOB 概念
 * (对齐 Linux aic8800_bsp 分层: FW patch 表 + 任务/信号量均在 platform)
 * 状态定义于此 (供 aic_sdio_rx_recheck / aicwf_sdio_irq_hdl gate 使用),
 * 表/下发/任务实现见文件尾部 OOB 段。
 * ========================================================================== */
static uint8_t sdio_oob_enabled;
/* OOB FW patch 是否已成功下发 (阶段 A 结果标志, 供阶段 B 判据) */
static uint8_t sdio_oob_fw_configured;
/* OOB 不持有独立的信号量/任务: GPIO 中断复用 in-band 的 RX 消费端
 * (config_rxtask_insdio=0 时 signal sdio_dev.sdio_rx_sema), 避免两套
 * 消费者争抢同一 SDIO FIFO。 */
#endif /* CONFIG_OOB */

/* 运行时 chipmatch 全局变量 + getter — 在 CONFIG_SDIO_SUPPORT 之外,
 * 确保非 SDIO 模式 (如 USB) 也能链接到此符号 (返回 0 表示未匹配).
 * wifi_if.c 的 aicwf_get_chipid() 通过此接口优先使用运行时匹配结果. */
uint16_t g_runtime_chipid = AICWF_CHIPID_UNMATCHED;   /* 0xFFFF = 未匹配 (对齐基准 backflow_3 哨兵) */
uint16_t g_runtime_vid = 0;
uint16_t g_runtime_pid = 0;

uint16_t aicwf_get_runtime_chipid(void)
{
    return g_runtime_chipid;
}

#ifdef CONFIG_SDIO_SUPPORT

uint32_t  SDIO_DEVICEID = 0xc18d;   // 8800DC/DW/DL  // wait for using.

//-------------------------------------------------------------------
// Driver Variables define
//-------------------------------------------------------------------
int msgcfm_poll_en = 1;
uint8_t sdio_unexcept_test = 0;
struct aic_sdio_dev sdio_dev = {0,};
/* [PLATFORM] SDIO 运行时可配置行为标志 (同步基准 cf66705 sdio_port.c)
 * 见 port/inc/sdio_port.h: config_rxtask_insdio / config_irq_sus，
 * 默认值与平台原 #if !CONFIG_RXTASK_INSDIO 独立 RX 任务行为一致 */
uint8_t config_rxtask_insdio = CONFIG_RXTASK_INSDIO_DEFAULT;
uint8_t config_irq_sus = CONFIG_IRQ_SUS_DEFAULT;

// sdio rx recheck (中断丢失软件兜底): 1 = 每个 CMD53 读写完成后探测 RX
// pending 计数, 非零补 signal sdio_rx_sema (详见 aic_sdio_rx_recheck)
#ifndef CONFIG_SDIO_RX_RECHECK_DEFAULT
#define CONFIG_SDIO_RX_RECHECK_DEFAULT 0
#endif
unsigned char aicwifi_sdio_rx_recheck = CONFIG_SDIO_RX_RECHECK_DEFAULT;
// [PLATFORM] sdio_func / SDIOM_MAX_FUNCS 由平台 SDIO 头文件定义
// TODO: [AIC8800-PORT] 确认平台 struct sdio_func 成员命名一致
struct sdio_func *sdio_function_local[SDIOM_MAX_FUNCS];
struct sdio_func custom_sdio_function = {0,};
/* Platform ADMA Variables Import */
static void (*host_sdio_irq_cb)(void);


//sdio rxdata mode — 运行时 RX 模式标志 (同步基准: host 库 sdio_co.c 引用,
// 0=中断驱动 1=轮询; 定义在 platform 侧, 契约见 port/inc/sdio_port.h)
unsigned char aicwifi_sdio_rxdata_mode = CONFIG_RX_POLLING_DEFAULT;
//-------------------------------------------------------------------
// Driver Import functions
//-------------------------------------------------------------------
/* Platform functions */
#define DRV_NAME "AIC8800D"
#define	DEVICE_FUNC_CODE	0x07
// [PLATFORM] sdio_device_id / SDIO_VENDOR_ID_* / SDIO_DEVICE_ID_* 由平台 SDIO 头文件定义
// TODO: [AIC8800-PORT] 替换为平台对应的设备 ID 宏和 sdio_device_id 结构
// 注: 基准 eb2d7e9 在此表增加 D80N 系列表项, G32S10X 平台 SDIO 头未定义
// SDIO_VENDOR_ID_AIC8800D80N 等宏且硬件仅 D80, 故不同步
static  struct sdio_device_id aic_sdio_ids[] = 
{
	{DEVICE_FUNC_CODE,SDIO_VENDOR_ID_AIC8800D80, SDIO_DEVICE_ID_AIC8800D80},
};

// [PLATFORM] sdio_driver_t 由平台 SDIO 子系统定义
// TODO: [AIC8800-PORT] 确认平台 struct sdio_driver_t 成员 (.probe/.remove/.name/.id) 命名一致
struct sdio_drv_priv
{
    struct sdio_driver_t wifi_drv;
    int drv_registered;
};
// [PLATFORM] mmcsd_card 由平台 MMC/SD 子系统定义
// TODO: [AIC8800-PORT] 替换为平台对应的 MMC/SD 卡抽象类型
static int __aicwf_aic_drv_init(struct mmcsd_card * card);
static int __aicwf_aic_dev_remove(struct mmcsd_card * card);

/* 运行时 chipmatch 前置声明 — 定义在文件末尾, 需在 __aicwf_aic_drv_init 之前可见.
 * 与源项目 (ESP-IDF) 通过 FBR 读取 VID/PID 不同, 当前平台 (TI mmcsd_core)
 * 已在 probe 时解析 CIS 并填入 card->cis.manufacturer/product, 直接使用即可. */
static int aicwf_sdio_chipmatch(uint16_t vid, uint16_t pid);

/* SDIO RX 中断丢失兜底探测前置声明 — 定义在文件后部 (Platform SDIO I/O Wrappers 区),
 * 而 aicwf_sdio_readsb / writesb / writesb_msg 三个 CMD53 入口在前部调用, 需先行声明.
 * 缺此声明时前部调用会先产生隐式非 static 原型, 与后部 static 定义冲突; GCC14 默认将
 * "static declaration follows non-static declaration" 视为 error (clang 亦报错),
 * 仅旧版 arm-none-eabi gcc 默认告警级别下不阻断. */
static void aic_sdio_rx_recheck(void);

/* [PLATFORM] G32S10X 平台 SDIO 包装体 (对齐基准 aic_ 前缀 porting seam).
 * 必须先于调用点定义: GCC 对先隐式声明后 static 定义直接报
 * "static declaration follows non-static declaration" 硬错误 (基准将包装体
 * 放在文件中部调用点之后, 属基准侧潜藏缺陷, 待回流).
 * 中断 API 命名差异 sdio_attach_irq/detach_irq → sdio_claim_irq/release_irq */
static inline int aic_sdio_register_driver(struct sdio_driver_t *drv)
{
    return sdio_register_driver(drv);
}

static inline int aic_sdio_enable_func(struct sdio_func *func)
{
    return sdio_enable_func(func);
}

static inline int aic_sdio_attach_irq(struct sdio_func *func,
    sdio_irq_handler_t handler)
{
    return sdio_claim_irq(func, handler);
}

static inline int aic_sdio_detach_irq(struct sdio_func *func)
{
    return sdio_release_irq(func);
}

static struct sdio_drv_priv sdio_drvpriv =
{
    .wifi_drv.probe = __aicwf_aic_drv_init,
    .wifi_drv.remove = __aicwf_aic_dev_remove,
    .wifi_drv.name = (char*)DRV_NAME,
    .wifi_drv.id = aic_sdio_ids,
};

/**
 * @brief SDIO驱动probe回调：SDIO卡插入时初始化
 *
 * 记录各SDIO Function信息，并根据配置决定是否启用SDIO中断模式。
 *
 * @param card MMC/SDIO卡结构
 * @return 0=成功
 */
// [PLATFORM] mmcsd_card 及其成员 (cccr/cis/sdio_function/host/flags) 由平台 MMC 子系统定义
// TODO: [AIC8800-PORT] 替换为平台 MMC/SDIO 热插拔回调，适配平台 struct 成员命名
//   - card->cccr.sdio_version  → 平台 SDIO 版本号
//   - card->cis.manufacturer   → 平台 CIS 厂商 ID
//   - card->sdio_function[i]   → 平台 SDIO Function 数组
//   - card->host->capacity |= MMC_CAP_SDIO_IRQ → 平台 SDIO 中断使能标志 (G32S10X)
static int __aicwf_aic_drv_init(struct mmcsd_card * card)
{
	uint8_t i,num;

	DBG_SDIO_VRB("====>__aicwf_aic_drv_init():sdio_version:%d,manufacturer:0x%04x,product:0x%04x\r\n",card->cccr.sdio_version,card->cis.manufacturer,card->cis.product);
    // printf("====>__aicwf_aic_drv_init():sdio_version:%d,manufacturer:0x%04x,product:0x%04x\r\n",card->cccr.sdio_version,card->cis.manufacturer,card->cis.product);

	num = co_min(card->sdio_function_num, SDIOM_MAX_FUNCS);
    DBG_SDIO_INF("card sdio_function_num:%d\n",num); 
    sdio_function_local[FUNC_0] = &custom_sdio_function;  
    custom_sdio_function.num = FUNC_0;
    custom_sdio_function.vendor = 0xffff;
    custom_sdio_function.device = 0xffff;
    custom_sdio_function.card = card->sdio_function[0]->card;
	for(i=0;i<num;i++)
	{
		sdio_function_local[card->sdio_function[i]->num] = card->sdio_function[i];
        DBG_SDIO_INF("[%d]:%x %x\n",sdio_function_local[card->sdio_function[i]->num]->num,sdio_function_local[card->sdio_function[i]->num]->manufacturer,sdio_function_local[card->sdio_function[i]->num]->product);
        DBG_SDIO_INF("__aicwf_aic_drv_init():func:%d %d,maxblksize:%d,curbkzsie:%d\r\n",card->sdio_function[i]->num,i,sdio_function_local[card->sdio_function[i]->num]->max_blk_size,sdio_function_local[card->sdio_function[i]->num]->cur_blk_size);
	}
    for(i=0;i<SDIOM_MAX_FUNCS;i++)
	{
        DBG_SDIO_INF("sdio_function_local[%d] %x %x\n",sdio_function_local[i]->num,sdio_function_local[i]->manufacturer,sdio_function_local[i]->product);
        DBG_SDIO_INF("__aicwf_aic_drv_init():func:%d,maxblksize:%d,curbkzsie:%d\r\n",i,sdio_function_local[i]->max_blk_size,sdio_function_local[i]->cur_blk_size);
	}

    if(aicwifi_sdio_rxdata_mode&0x01)
        card->host->capacity |= MMC_CAP_SDIO_IRQ;

    /* 运行时 chipmatch — 平台已在 probe 时解析 CIS, 直接取 card->cis.manufacturer/product.
     * 源项目 (ESP-IDF) 用 aicwf_sdio_read_fbr_vid_pid() 读原始 CIS; 当前平台 (TI mmcsd_core)
     * 已解析好, 无需重复读 FBR. 匹配结果存 g_runtime_chipid 供 wifi_if.c 优先使用. */
    {
        uint16_t vid = (uint16_t)card->cis.manufacturer;
        uint16_t pid = (uint16_t)card->cis.product;
        int chipid = aicwf_sdio_chipmatch(vid, pid);
        g_runtime_vid = vid;
        g_runtime_pid = pid;
        /* chipmatch 匹配失败返回 -1; AIC8801 合法匹配值为 0, 不可用 0 判未匹配 */
        g_runtime_chipid = (chipid < 0) ? AICWF_CHIPID_UNMATCHED : (uint16_t)chipid;
        DBG_SDIO_INF("[chipmatch] VID=0x%04X, PID=0x%04X -> chipid=%d\n", vid, pid, g_runtime_chipid);
    }

    return 0;
}

/**
 * @brief SDIO驱动remove回调：SDIO卡拔出时清理
 * @param card MMC/SDIO卡结构
 * @return 0=成功
 */
static int __aicwf_aic_dev_remove(struct mmcsd_card * card)
{
    DBG_SDIO_INF("====>__aicwf_aic_dev_remove()\n");
    return 0;
}

/**
 * @brief 注册AIC SDIO驱动到SDIO子系统
 * @return 注册结果, 0=成功
 */
int aicwf_sdio_drv_register(void)
{
    int err;

    /* [PLATFORM] SDIO 一次性配置窗口 —— 必须在注册驱动 / host init 之前完成。
     * 先清空 sdio_dev, 保证缓冲参数回落到驱动默认值
     * (rx_buf_count = SDIO_RX_BUF_COUNT_DEFAULT,
     *  max_aggr_txpkt_cnt = MAX_AGGR_TXPKT_CNT)。
     *
     * 这是 sdio_dev 唯一的清零点: host 侧 aic_wifi_open() 不再 memset(会清掉
     * 本处写入的平台配置); 重开 (不重新注册) 场景由各 deinit 置空信号量/
     * 缓冲指针, chipid/sdio_reg 等由 host init 重新赋值, probe 回调清空
     * sdio_function_local[]。因此平台配置只在本次注册时写一次即可。
     *
     * 平台如需自定义, 在本段之后直接赋值 (或调用 aic_sdio_rx_buf_config /
     * aic_sdio_tx_aggr_config, 二者等价); 数据缓冲的静态提供也在此处挂接
     * (node 等管理结构无需配置, 驱动内部申请)。
     * 这些参数只在 aicwf_sdio_buf_init / aicwf_sdio_tx_init 中一次性生效,
     * host init 之后再改无效。 */
    aicwf_rtos_memset(&sdio_dev, 0, sizeof(sdio_dev));
    /* 平台自定义示例 (基准保持默认, 无需配置):
     *   sdio_dev.rx_buf_count       = 48;
     *   sdio_dev.max_aggr_txpkt_cnt = 32;
     * 静态缓冲示例 (容量公式见 struct aic_sdio_dev 字段注释):
     *   static uint8_t rx_pool[48 * 2048 + 64] __attribute__((aligned(64)));
     *   sdio_dev.rx_buf_pool_mem  = rx_pool;
     *   sdio_dev.rx_buf_pool_size = sizeof(rx_pool); */

    err = aic_sdio_register_driver(&sdio_drvpriv.wifi_drv);

    DBG_SDIO_INF("====>aicwf_sdio_drv_register():ret:%d\n",err);

    return err;
}

void aicwf_sdio_claim_host(uint32_t func_num);
void aicwf_sdio_release_host(uint32_t func_num);

/**
 * @brief 使能指定SDIO Function（内部实现）
 * @param index SDIO Function索引
 * @return 0=成功, -1=失败
 */
static int __aicwf_sdio_enable_function(uint8_t index)
{
    int ret = 0;

    aicwf_sdio_claim_host(index);
    ret = aic_sdio_enable_func(sdio_function_local[index]);
    aicwf_sdio_release_host(index);
    if(ret != 0)
    {
        DBG_SDIO_ERR("aic_sdio_enable_func fail:%d!!\n",ret);
        return -1;
    }

    return 0;
}

/**
 * @brief 使能/禁用MMC SDIO中断
 * @param enable 1=使能, 0=禁用
 */
// [PLATFORM] G32S10X: enable_sdio_irq 直接在 host 上调用，无需通过 ops 指针间接访问
// TODO: [AIC8800-PORT] 若平台通过 ops 间接访问 SDIO IRQ，改为 func->card->host->ops->enable_sdio_irq
static void aicwf_mmc_enable_isr(int32_t enable)
{
    struct sdio_func *func = NULL;
    uint8_t i;

    // 找到第一个有效的 function 用于访问 card->host
    for (i = 0; i < SDIOM_MAX_FUNCS; i++) {
        if (sdio_function_local[i] != NULL) {
            func = sdio_function_local[i];
            break;
        }
    }

    if (!func)
        return;

    /* [PLATFORM] G32S10X: enable_sdio_irq 为 struct mmc_host 直接成员 (非 ops 子结构) */
    func->card->host->enable_sdio_irq(func->card->host, enable);
}


//-------------------------------------------------------------------
// Driver Macros Functions
//-------------------------------------------------------------------
#define SDIO_PRE_OP() {\
    if(!(wifi_chip_status_get()))\
        return -1;\
}

#define SDIO_PRE_OP_B() {\
    if(!(wifi_chip_status_get()))\
        return false;\
}

#define SDIO_PRE_OPV(v) {\
    if(!(wifi_chip_status_get()))\
    {\
        *v=-1;\
        return;\
    }\
}

#define SDIO_PRE_OPVR(v) {\
    if(!(wifi_chip_status_get()))\
    {\
        *v=-1;\
        return 1;\
    }\
}

#define SDIO_WR_FAIL(ret){\
    if(ret) {\
        sdio_dev.wr_fail++;\
    }\
    else\
        sdio_dev.wr_fail = 0;\
    if(sdio_dev.wr_fail > 15)\
    {\
        aicwf_driver_unexcepted(0x04);\
    }\
}


#define SDIO_ANY_ID (~0)


//-------------------------------------------------------------------
// Driver functions define
//-------------------------------------------------------------------
/* ==========================================================================
 * Platform SDIO I/O Wrappers — 由平台方实现
 *
 * G32S10X: SDK 已提供 sdio_* API，以下直接调用平台原生接口，无需封装。
 * 移植到新的 RTOS/SDK 平台时，若 API 命名不同，可在此添加 aic_ 前缀包装函数。
 * ========================================================================== */

/* [PLATFORM] 若新平台 API 命名不一致，可在此定义 aic_ 前缀 wrapper
 * 当前 G32S10X 直接使用 sdio_io_rw_extended_block / sdio_io_readb / sdio_io_writeb
 * / sdio_register_driver / sdio_enable_func / sdio_claim_irq / sdio_release_irq
 */

/* [PLATFORM] G32S10X 适配: 中断 API 命名差异见文件头部包装体区
 * (aic_sdio_register_driver/enable_func/attach_irq/detach_irq) */

/* AIC driver sdio base functions */
// [PLATFORM] sdio_irq_handler_t 类型由平台 SDIO 子系统定义
// TODO: [AIC8800-PORT] 若平台头文件已提供该 typedef，可删除此行
// 当前作为 fallback 定义，依赖平台 struct sdio_function
typedef void (sdio_irq_handler_t)(struct sdio_function *);
/**
 * @brief SDIO主机上锁（总线互斥）
 * @param func_num SDIO功能号（当前未使用）
 */
void aicwf_sdio_claim_host(uint32_t func_num)
{
    (void)func_num;
    //aic sdio wr use onwer thread lock .
    //mmcsd_host_lock(func->card->host);
}

/**
 * @brief SDIO主机解锁（总线互斥）
 * @param func_num SDIO功能号（当前未使用）
 */
void aicwf_sdio_release_host(uint32_t func_num)
{
    (void)func_num;
    //mmcsd_host_unlock(func->card->host);
}

/**
 * @brief 注册SDIO中断处理函数
 * @param func    SDIO Function
 * @param handler 中断处理函数
 * @return sdio_claim_irq()的返回值
 */
static int32_t aicwf_sdio_claim_irq(struct sdio_func *func,
                           sdio_irq_handler_t handler)
{
    return aic_sdio_attach_irq(func, handler);
}

/**
 * @brief 释放SDIO中断
 * @param func SDIO Function
 * @return sdio_release_irq()的返回值
 */
static int32_t aicwf_sdio_release_irq(struct sdio_func *func)
{
    return aic_sdio_detach_irq(func);
}

/**
 * @brief SDIO批量读数据（CMD53扩展块读）
 * @param func_num SDIO功能号
 * @param dst      目标缓冲区
 * @param addr     寄存器地址
 * @param count    读取字节数
 * @return 0=成功, 非0=失败
 */
int aicwf_sdio_readsb(uint32_t func_num, void *dst, unsigned int addr, int count)
{
    int ret;
    struct sdio_func *func = sdio_function_local[func_num];

    SDIO_PRE_OP();

#ifdef CONFIG_SDIO_ADMA
    /* [PLATFORM] ADMA 读分支需平台实现: 单缓冲 DMA 读 + 读后 CacheInvalidate
     * (DMA 写入的 cache line 必须先失效再被 CPU 读取)。见 port/inc/sdio_port.h
     * 的 ADMA 契约与 aidoc/memory/adma平台移植参考.md。
     * 本参考平台未实现 —— 显式拦截, 避免把 ADMA 语义下的 count 当作字节数
     * 走普通块读, 造成静默数据错误。 */
#error "CONFIG_SDIO_ADMA: implement aicwf_sdio_readsb() ADMA branch for this platform (see port/inc/sdio_port.h ADMA contract)"
#endif

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    ret = sdio_io_rw_extended_block(func, 0, addr, 0, (uint8_t *)dst, count);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    if (ret) {
        DBG_SDIO_INF("%s: %d\n", __func__, ret);
    }
    SDIO_WR_FAIL(ret);
    if (ret == 0)
        aic_sdio_rx_recheck();
    return ret;
}

/**
 * @brief SDIO批量写数据（CMD53扩展块写）
 * @param func_num SDIO功能号
 * @param addr     寄存器地址
 * @param src      源数据缓冲区
 * @param count    写入字节数
 * @return 0=成功, 非0=失败
 */
int aicwf_sdio_writesb(uint32_t func_num, unsigned int addr, void *src, int count)
{
    int ret;
    struct sdio_func *func = sdio_function_local[func_num];
    SDIO_PRE_OP();

#ifdef CONFIG_SDIO_ADMA
    /* [PLATFORM] ADMA 写分支需平台实现: src = const sdio_sg_list *,
     * count = 段数 → 交给平台 DMA/描述符机制 (如 ASR/064:
     * NU_SDIODrv_Write_Memory_sg(addr, sg_list, segcnt)), 每段 CacheClean +
     * 同步屏障, 并以 PROTECT_TX_ADMA 等价手段保证发送完成前缓冲不被复用。
     * 见 port/inc/sdio_port.h 的 ADMA 契约与 aidoc/memory/adma平台移植参考.md。 */
#error "CONFIG_SDIO_ADMA: implement aicwf_sdio_writesb() ADMA branch for this platform (see port/inc/sdio_port.h ADMA contract)"
#endif

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    ret = sdio_io_rw_extended_block(func, 1, addr, 0, (uint8_t *)src, count);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    if (ret) {
        DBG_SDIO_INF("%s: %d\n", __func__, ret);
    }
    SDIO_WR_FAIL(ret);
    if (ret == 0)
        aic_sdio_rx_recheck();
    return ret;
}

/**
 * @brief SDIO批量写消息（CMD53扩展块写，消息模式）
 *
 * 与 aicwf_sdio_writesb() 功能相同，用于消息帧传输。
 *
 * @param func_num SDIO功能号
 * @param addr     寄存器地址
 * @param src      源数据缓冲区
 * @param count    写入字节数
 * @return 0=成功, 非0=失败
 */
int aicwf_sdio_writesb_msg(uint32_t func_num, unsigned int addr, void *src, int count)
{
    int ret;
    struct sdio_func *func = sdio_function_local[func_num];
    SDIO_PRE_OP();

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    ret = sdio_io_rw_extended_block(func, 1, addr, 0, (uint8_t *)src, count);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    if (ret) {
        DBG_SDIO_INF("%s: %d\n", __func__, ret);
    }
    SDIO_WR_FAIL(ret);
    if (ret == 0)
        aic_sdio_rx_recheck();
    return ret;
}

/**
 * @brief 获取可用于 FUNC0 操作的 SDIO func 句柄
 *
 * 大多数平台 SDIO function 列表不含 FUNC0，因此 sdio_function_local[FUNC_0]
 * 通常为 NULL。但 FUNC0 (CCCR) 的 CMD52 读写只需要访问 card->host 总线，
 * 任意一个有效 func 的 ->card->host 均可用于 FUNC0 地址空间的读写。
 *
 * @return 首个可用的 struct sdio_func *, NULL=无可用 func
 */
static struct sdio_func *__aicwf_sdio_get_func0(void)
{
    uint8_t i;

    // 优先 FUNC0
    if (sdio_function_local[FUNC_0] != NULL)
        return sdio_function_local[FUNC_0];

    // fallback: 用任意有效 func 访问 card->host
    for (i = 1; i < SDIOM_MAX_FUNCS; i++) {
        if (sdio_function_local[i] != NULL)
            return sdio_function_local[i];
    }

    return NULL;
}

/**
 * @brief SDIO Function 0 单字节读
 * @param addr    寄存器地址
 * @param err_ret 输出的错误码（可为NULL）
 * @return 读取的字节值
 */
static uint8_t __aicwf_sdio_f0_readb(unsigned int addr,int *err_ret)
{
    int ret;
    uint8_t b = 0;
    // FUNC0 地址空间的 CMD52 可由任意 func 的 card->host 完成
    struct sdio_func *func = __aicwf_sdio_get_func0();

    if (!func) {
        if (err_ret)
            *err_ret = -1;
        return 0;
    }

    SDIO_PRE_OPVR(err_ret);

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    b = sdio_io_readb(func, addr,&ret);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    if (err_ret)
        *err_ret = ret;

    if (ret) {
        DBG_SDIO_INF("%s: %d\n", __func__, ret);
    }
    SDIO_WR_FAIL(ret);
    return b;
}

/**
 * @brief SDIO Function 0 单字节写
 * @param b       写入的字节值
 * @param addr    寄存器地址
 * @param err_ret 输出的错误码（可为NULL）
 */
static void aicwf_sdio_f0_writeb(unsigned char b, unsigned int addr,
    int *err_ret)
{
    int ret;
    // FUNC0 地址空间的 CMD52 可由任意 func 的 card->host 完成
    struct sdio_func *func = __aicwf_sdio_get_func0();

    if (!func) {
        if (err_ret)
            *err_ret = -1;
        return;
    }

    SDIO_PRE_OPV(err_ret);

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    ret = sdio_io_writeb(func, addr, b);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    if (err_ret)
        *err_ret = ret;

    if (ret) {
        DBG_SDIO_INF("%s: %d\n", __func__, ret);
    }
    SDIO_WR_FAIL(ret);
}

/**
 * @brief 根据厂商ID和设备ID查找SDIO Function
 * @param class  SDIO功能类码
 * @param vendor 厂商ID（SDIO_ANY_ID表示匹配任意）
 * @param device 设备ID（SDIO_ANY_ID表示匹配任意）
 * @return 匹配的SDIO Function指针, NULL=未找到
 */
// [PLATFORM] func->func_code/manufacturer/product/num 由平台 struct sdio_func 定义
// TODO: [AIC8800-PORT] 确认平台 struct sdio_func 成员命名，必要时适配
static struct sdio_func *__aicwf_sdio_find_func(uint8_t class, uint16_t vendor, uint16_t device)
{
    struct sdio_func *func;
    uint8_t j;


    for (j = 0; j < SDIOM_MAX_FUNCS; j++) {
        func = sdio_function_local[j];
        if (func == NULL)
            continue;
        DBG_SDIO_VRB("sdio_func[%d]: class:0x%x, vendor:0x%x, device:0x%x\r\n",
                            j, func->func_code, func->manufacturer, func->product);
        //if (class != (uint8_t)SDIO_ANY_ID && class != func->class)
        //    continue;
        if ((vendor != (uint16_t)SDIO_ANY_ID )&& (vendor != func->manufacturer))
            continue;
        if ((device != (uint16_t)SDIO_ANY_ID) && (device != func->product))
            continue;

        DBG_SDIO_INF("sdio find func num:%d\r\n",func->num);
        return func;
    }

    return NULL;
}

/**
 * @brief SDIO CMD52单字节读（通用，按功能号）
 *
 * 统一封装 Function 1/2 的 CMD52 读操作，func_num 不为 0。
 *
 * @param func_num SDIO功能号（FUNC_1 或 FUNC_2）
 * @param addr     寄存器地址
 * @param data     输出的数据字节
 * @return true=成功, false=失败
 */
bool aicwf_sdio_readb_cmd52_by_num(uint32_t func_num, uint32_t addr, uint8_t *data)
{
    int err;
    uint8_t b;
    struct sdio_func *func = sdio_function_local[func_num];
    SDIO_PRE_OP_B();

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    b = sdio_io_readb(func, addr, &err);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    SDIO_WR_FAIL(err);
    if (err) {
        DBG_SDIO_ERR("__aicwf_sdio_readb_cmd52 fail %d!\n", err);
        return false;
    }
    *data = b;
    return true;
}

/**
 * @brief SDIO CMD52单字节写（通用，按功能号）
 *
 * 统一封装 Function 1/2 的 CMD52 写操作，func_num 不为 0。
 *
 * @param func_num SDIO功能号（FUNC_1 或 FUNC_2）
 * @param addr     寄存器地址
 * @param data     写入的数据字节
 * @return true=成功, false=失败
 */
bool aicwf_sdio_writeb_cmd52_by_num(uint32_t func_num, uint32_t addr, uint8_t data)
{
    int err;
    struct sdio_func *func = sdio_function_local[func_num];
    SDIO_PRE_OP_B();

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    err = sdio_io_writeb(func, addr, data);
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    SDIO_WR_FAIL(err);
    if (err) {
        DBG_SDIO_ERR("__aicwf_sdio_writeb_cmd52 fail %d!\n", err);
        return false;
    }
    return true;
}

/**
 * @brief SDIO CMD52单字节读（Function 1）
 * @param addr 寄存器地址
 * @param data 输出的数据字节
 * @return true=成功, false=失败
 */
bool aicwf_sdio_readb_cmd52(uint32_t addr, uint8_t *data)
{
    return aicwf_sdio_readb_cmd52_by_num(FUNC_1, addr, data);
}

/**
 * @brief SDIO CMD52单字节读（Function 2）
 * @param addr 寄存器地址
 * @param data 输出的数据字节
 * @return true=成功, false=失败
 */
bool aicwf_sdio_readb_cmd52_func2(uint32_t addr, uint8_t *data)
{
    return aicwf_sdio_readb_cmd52_by_num(FUNC_2, addr, data);
}

/* ==========================================================================
 * [PLATFORM] SDIO RX 中断丢失软件兜底 (可选, aicwifi_sdio_rx_recheck 开关)
 *
 * 背景: WiFi 芯片侧新包恰好到达于 host CMD 传输期间时, 可能发生 DAT1 中断
 * 断言丢失 (数据 pending 计数已置位但中断未送达 host), RX 任务永久沉睡于
 * 信号量, 接收通道静默 (此时 cnt 寄存器仍可读到非零计数值)。
 *
 * 动作: 每个 CMD53 读写完成后探测 RX pending 计数 (非破坏读, 计数在数据
 * 被 CMD53 读走后由芯片自动清零, 读取本身不清除), 非零则补 signal 一次
 * sdio_rx_sema。RX 任务醒来走与正常中断唤醒完全相同的路径读计数并收包;
 * 计数为 0 (误唤醒) 时走既有 "Interrupt but no data" 路径自然退出, 无副作用。
 *
 * 生效条件: fw boot 完成后使能 (aicwf_sdio_enable_irq_after_fw_boot 置位);
 * insdio/OOB 模式无信号量消费者, 自动跳过。
 * ========================================================================== */
static uint8_t sdio_rx_recheck_ready;

static void aic_sdio_rx_recheck(void)
{
    uint8_t cnt = 0;

    if (!aicwifi_sdio_rx_recheck || !sdio_rx_recheck_ready)
        return;
    if (config_rxtask_insdio)
        return;
#ifdef CONFIG_OOB
    if (sdio_oob_enabled)
        return;
#endif
    if (aicwf_sdio_rx_cnt_read(&cnt) && cnt)
        aicwf_rtos_semaphore_signal(sdio_dev.sdio_rx_sema, false);
}

/**
 * @brief SDIO CMD52单字节写（Function 1）
 * @param addr 寄存器地址
 * @param data 写入的数据字节
 * @return true=成功, false=失败
 */
bool aicwf_sdio_writeb_cmd52(uint32_t addr, uint8_t data)
{
    return aicwf_sdio_writeb_cmd52_by_num(FUNC_1, addr, data);
}

/**
 * @brief SDIO CMD52单字节写（Function 2）
 * @param addr 寄存器地址
 * @param data 写入的数据字节
 * @return true=成功, false=失败
 */
bool aicwf_sdio_writeb_cmd52_func2(uint32_t addr, uint8_t data)
{
    return aicwf_sdio_writeb_cmd52_by_num(FUNC_2, addr, data);
}

#ifdef CONFIG_OOB
// This interface is from ASR1803-SDK.
void aicwf_sdio_set_irq_handler(void (*cb)(void));
/* in-band 中断服务 (本文件后部定义), OOB 拆除/回滚时用于恢复回调 */
static void aicwf_sdio_irq_hdl(void);

/* platform → host: 复用通用 debug mem write 通道下发 OOB FW patch
 * (仅传 g_rwnx_hw 指针, 不引入 host 内部头文件; 局部 extern 风格
 * 对齐本文件头部 aicwf_hal_* 先例) */
struct rwnx_hw;
extern struct rwnx_hw *g_rwnx_hw;
extern int rwnx_send_dbg_mem_write_req(struct rwnx_hw *rwnx_hw,
                                       uint32_t mem_addr, uint32_t mem_data);
/* host 侧"处理一次 SDIO RX"入口 (drv_api/sdio_api) */
extern void aic_sdio_rx_task(void *argv);

/* ---- OOB FW 寄存器 patch 表 (对齐 Linux aic8800_bsp, platform 持有) ---- */

/* 8800DC/DW U02/U03 (对齐 Linux aic8800_bsp/aic8800dc_compat.c oobcfg_tbl) */
static const uint32_t oobcfg_tbl_8800dc_sdio_u02[][2] = {
    {0x40504044, 0x2},//oob_enable
    {0x40500060, 0x03020700},
    {0x40500040, 0},
    {0x40100030, 1},
    {0x40241020, 1},
    {0x402400f0, 0x340022},
};

/* 8800D80/D80N: map data1 isr to gpiob1
 * (对齐 Linux aic8800_bsp/aic8800d80_compat.c gpio_cfg_tbl_8800d40d80;
 *  RTOS 基准原缺失该表, 此处补齐) */
static const uint32_t gpio_cfg_tbl_8800d40d80[][2] = {
    {0x40504084, 0x00000006},
    {0x40500040, 0x00000000},
    {0x40100030, 0x00000001},
    {0x40241020, 0x00000001},
    {0x40240030, 0x00000004},
    {0x40240020, 0x03020700},
};

/* 按运行时芯片型号/版本选择 OOB patch 表并逐项下发 */
static int aic_sdio_oob_fw_config_apply(void)
{
    const uint32_t (*tbl)[2];
    int num = 0, ret, cnt;
    uint16_t chipid = aic_chip_desc_chipid_get();
    uint8_t sub_id = aic_get_chip_sub_id();

    if (chipid == AIC_CHIP_ID_8801) {
        /* 对齐 Linux: 8801 显式不支持 OOB */
        DBG_SDIO_ERR("8801 not support OOB\n");
        return -1;
    } else if ((chipid == AIC_CHIP_ID_8800DC || chipid == AIC_CHIP_ID_8800DW) &&
               (sub_id == 1 || sub_id == 2)) {
        tbl = oobcfg_tbl_8800dc_sdio_u02;
        num = sizeof(oobcfg_tbl_8800dc_sdio_u02) / sizeof(uint32_t) / 2;
    } else if (chipid == AIC_CHIP_ID_8800D80 || chipid == AIC_CHIP_ID_8800D80N) {
        tbl = gpio_cfg_tbl_8800d40d80;
        num = sizeof(gpio_cfg_tbl_8800d40d80) / sizeof(uint32_t) / 2;
    } else {
        DBG_SDIO_ERR("chip %d sub %d: no OOB cfg table\n", chipid, sub_id);
        return -1;
    }

    if (g_rwnx_hw == NULL) {
        DBG_SDIO_ERR("g_rwnx_hw not ready, call after drv init\n");
        return -1;
    }
    for (cnt = 0; cnt < num; cnt++) {
        ret = rwnx_send_dbg_mem_write_req(g_rwnx_hw, tbl[cnt][0], tbl[cnt][1]);
        if (ret) {
            DBG_SDIO_ERR("%x write fail: %d\n", tbl[cnt][0], ret);
            return ret;
        }
        DBG_SDIO_INF("oob fw patch %x = %x\n", tbl[cnt][0], tbl[cnt][1]);
    }
    return 0;
}

/* ==========================================================================
 * OOB 拆除: 驱动关闭时回收 OOB 状态 (由 host aicwf_sdio_host_deinit 调用)
 *
 * 顺序与使能相反: 先解绑 GPIO 中断, 再恢复 in-band 中断源与回调。
 * 否则拆除窗口内 GPIO 仍可能触发, signal 已释放的 RX 通道。
 * 可重复调用 (幂等)。
 * ========================================================================== */
void aicwf_sdio_oob_disable(void)
{
    if (!sdio_oob_enabled && !sdio_oob_fw_configured) {
        return;
    }

    /* 1. 解绑平台 GPIO 中断 (未实现 OOB 的平台为空实现) */
    aicwf_platform_oob_gpio_unreg();

    /* 2. 恢复 in-band 中断 (FUNC_1 主通道; DC/DW 按其存在性一并恢复) */
    aicwf_sdio_writeb_cmd52(sdio_dev.sdio_reg.intr_config_reg, 0x7);
#if defined(CONFIG_AIC8800DC) || defined(CONFIG_AIC8800DW)
    if (sdio_function_local[FUNC_2] != NULL)
        aicwf_sdio_writeb_cmd52_func2(sdio_dev.sdio_reg.intr_config_reg, 0x7);
#endif

    /* 3. 恢复 in-band 回调 */
    aicwf_sdio_set_irq_handler(aicwf_sdio_irq_hdl);

    sdio_oob_enabled = 0;
    sdio_oob_fw_configured = 0;
    DBG_SDIO_INF("oob disabled, in-band irq restored\n");
}

/* ==========================================================================
 * OOB 阶段 A: 下发 FW 寄存器 patch (oob_enable + GPIO 中断映射)
 *
 * 时点约束: 必须在 start_app (rwnx_send_dbg_start_app_req) 之前调用 ——
 * 固件 app 启动后不再受理该配置, 写入会阻塞至 DBG_MEM_WRITE_CFM 超时
 * (RWNX_CMD_WAIT_TIMEOUT=8000ms) 并失败。
 * 由 host 在 rwnx_fdrv_init 的 patch_config 之后、start_from_bootrom 之前调用。
 * ========================================================================== */
void aicwf_sdio_oob_fw_config(void)
{
    int ret;

    /* 新一次 init 的兜底: 上一会话若未走 disable (异常/平台未实现拆除),
     * 残留标志会让本次阶段 B 直接跳过, OOB 静默退化为 in-band */
    if (sdio_oob_enabled) {
        aicwf_sdio_oob_disable();
    }

    if (sdio_oob_fw_configured) {
        DBG_SDIO_WRN("oob fw config already done\n");
        return;
    }
    ret = aic_sdio_oob_fw_config_apply();
    if (ret) {
        DBG_SDIO_ERR("oob fw config apply fail: %d\n", ret);
        return;
    }
    sdio_oob_fw_configured = 1;
    DBG_SDIO_INF("oob fw config applied\n");
}

/* OOB GPIO 中断服务: 与 in-band 中断复用同一条 RX 通道, 不单独建任务/信号量,
 * 避免两套消费者争抢同一 SDIO FIFO。
 *   config_rxtask_insdio=0: signal 既有 sdio_rx_sema, 由既有 RX 任务收包;
 *   config_rxtask_insdio=1: 与 in-band 一致, 在中断上下文直接处理。 */
static void aicwf_sdio_oob_irq_hdl(void)
{
    if (!sdio_oob_enabled)
        return;

    if (!config_rxtask_insdio) {
        /* 驱动已关闭 (host_deinit 把 sema 置空) 时不再投递,
         * 防止关闭后 GPIO 残留中断访问空句柄 */
        if (sdio_dev.sdio_rx_sema == NULL)
            return;
        aicwf_plat_gpio_trigger(DRV_TRG_SDIO, 1);
        aicwf_rtos_semaphore_signal(sdio_dev.sdio_rx_sema, true);
        aicwf_plat_gpio_trigger(DRV_TRG_SDIO, 0);
    } else {
        aic_sdio_rx_task(0);
    }
}

void aicwf_sdio_oob_enable(void)
{
    if (sdio_oob_enabled) {
        DBG_SDIO_WRN("oob already enabled\n");
        return;
    }

    /* 阶段 A 未完成 => 芯片侧 OOB 映射未生效, 此时关 in-band 中断会直接打断 RX。
     * 保持默认 in-band 通路可用, 仅告警。 */
    if (!sdio_oob_fw_configured) {
        DBG_SDIO_ERR("oob fw config not applied, keep in-band irq\n");
        return;
    }

    /* 1. 先关 in-band 中断源, 再解绑回调 —— 顺序保证失败时链路未被改动。
     *    FUNC_1 是所有型号 (含 SDIOv3 的 D80/D80N) 的 in-band 主通道。 */
    DBG_SDIO_INF("%s: SDIOWIFI_INTR_CONFIG_REG Disable\n", __func__);
    if (!aicwf_sdio_writeb_cmd52(sdio_dev.sdio_reg.intr_config_reg, 0x0)) {
        DBG_SDIO_ERR("ERR: reg:%d write failed, keep in-band irq\n",
                     sdio_dev.sdio_reg.intr_config_reg);
        return;
    }
    /* DC/DW 额外在 FUNC_2 上使能了中断, 一并关闭 (功能已释放/不存在时跳过) */
#if defined(CONFIG_AIC8800DC) || defined(CONFIG_AIC8800DW)
    if (sdio_function_local[FUNC_2] != NULL)
        aicwf_sdio_writeb_cmd52_func2(sdio_dev.sdio_reg.intr_config_reg, 0x0);
#endif

    /* 2. 解绑 in-band 回调, 避免 OOB 与 in-band 双路消费 */
    aicwf_sdio_set_irq_handler(NULL);

    /* 3. 注册平台 OOB GPIO 中断 (平台实现, 见 port/inc/plat_port.h 契约)。
     *    中断极性: 芯片侧输出极性由 FW patch 表内寄存器控制;
     *    host GPIO 触发沿在平台 GPIO 中断注册处对齐 (对应 Linux aicbsp irqf)。
     *    失败 => 回滚 in-band (恢复回调 + 重开中断), 不留下无中断的 RX 通道。 */
    if (!aicwf_platform_oob_gpio_reg(aicwf_sdio_oob_irq_hdl)) {
        DBG_SDIO_ERR("oob gpio reg failed, rollback to in-band irq\n");
        aicwf_sdio_set_irq_handler(aicwf_sdio_irq_hdl);
        aicwf_sdio_writeb_cmd52(sdio_dev.sdio_reg.intr_config_reg, 0x7);
#if defined(CONFIG_AIC8800DC) || defined(CONFIG_AIC8800DW)
        /* 与使能侧对称: 上面关掉的 FUNC_2 中断一并恢复 */
        if (sdio_function_local[FUNC_2] != NULL)
            aicwf_sdio_writeb_cmd52_func2(sdio_dev.sdio_reg.intr_config_reg, 0x7);
#endif
        return;
    }

    sdio_oob_enabled = 1;
    DBG_SDIO_INF("oob enabled, in-band irq disabled\n");
}
#endif /* CONFIG_OOB */

#ifndef CONFIG_OOB
void aicwf_sdio_oob_fw_config(void) { }
void aicwf_sdio_oob_enable(void) { }
void aicwf_sdio_oob_disable(void) { }
#endif

/**
 * @brief SDIO中断底层回调（来自MMC/SDIO层）
 *
 * 将中断转发到已注册的 host_sdio_irq_cb 处理函数。
 *
 * @param func 触发中断的SDIO Function
 */
// [PLATFORM] struct sdio_function 由平台 SDIO 子系统定义
// TODO: [AIC8800-PORT] 替换为平台 SDIO 中断回调签名
static void aicwf_host_sdio_interrupt(struct sdio_function * func)
{
    if (host_sdio_irq_cb)
        host_sdio_irq_cb();
}

/**
 * @brief 设置SDIO中断处理回调
 * @param cb 中断回调函数指针
 */
void aicwf_sdio_set_irq_handler(void (*cb)(void))
{
    host_sdio_irq_cb = cb;
}

/**
 * @brief 使能/禁用SDIO中断
 * @param en 1=使能, 0=禁用
 */
void aicwf_sdio_isr(uint8_t en)
{
    aicwf_mmc_enable_isr(en);
}

/**
 * @brief SDIO主机中断使能控制
 *
 * 使能时仅控制MMC中断开关；禁用时会释放所有已注册的SDIO中断。
 *
 * @param enable true=使能, false=禁用
 * @return true
 */
static bool s_sdio_irq_enabled = false;

bool aicwf_sdio_host_enable_isr(bool enable)
{
    if (enable && !s_sdio_irq_enabled) {
        aicwf_mmc_enable_isr(enable);
        s_sdio_irq_enabled = true;
    } else if (!enable && s_sdio_irq_enabled) {
        aicwf_mmc_enable_isr(enable);
        aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
        if (sdio_function_local[FUNC_1]) {
            aicwf_sdio_claim_host(FUNC_1);
            aicwf_sdio_release_irq(sdio_function_local[FUNC_1]);
            aicwf_sdio_release_host(FUNC_1);
        }

        #if (defined(CONFIG_AIC8800DC) || defined(CONFIG_AIC8800DW))
        if (sdio_function_local[FUNC_2]) {
            aicwf_sdio_claim_host(FUNC_2);
            aicwf_sdio_release_irq(sdio_function_local[FUNC_2]);
            aicwf_sdio_release_host(FUNC_2);
        }
        #endif
        aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);
        s_sdio_irq_enabled = false;
    }
    return true;
}

/**
 * @brief SDIO中断处理（内部实现）
 *
 * 在非OOB模式下通过信号量唤醒RX任务处理接收数据。
 * 在OOB模式下由OOB任务独立处理。
 */
static void aicwf_sdio_irq_hdl(void)
{
    #ifdef CONFIG_OOB
    if (sdio_oob_enabled == false)
    #endif
    {
        //sdio_host_enable_isr(false);
        /* 同步基准 669ca38: 运行时变量判定 + config_irq_sus 支持关闭 isr，
         * 清理 #if 0 死代码; config_rxtask_insdio=1 时保持 ISR 内 RX */
        if (!config_rxtask_insdio) {
            aicwf_plat_gpio_trigger(DRV_TRG_SDIO,1);
            if(config_irq_sus)
                aicwf_sdio_isr(false);
            //aicwf_rtos_semaphore_signal(sdio_dev.sdio_rx_sema, false);
            aicwf_rtos_semaphore_signal(sdio_dev.sdio_rx_sema, true);
            aicwf_plat_gpio_trigger(DRV_TRG_SDIO,0);
        } else {
            //aicwf_sdio_isr(false);
            aic_sdio_rx_task(0);
            //aicwf_sdio_isr(true);
        }
    }
}

/**
 * @brief 初始化SDIO中断
 *
 * 为Function 1（和DC/DW的Function 2）注册中断处理函数，
 * 并关闭消息确认轮询模式。
 *
 * @return 0=成功
 */
int aicwf_sdio_interrupt_init(void)
{
    aicwf_sdio_set_irq_handler(aicwf_sdio_irq_hdl);

    aicwf_rtos_mutex_lock(sdio_dev.bus_txrx, -1);
    aicwf_sdio_claim_host(FUNC_1);
    aicwf_sdio_claim_irq(sdio_function_local[FUNC_1],aicwf_host_sdio_interrupt);
    aicwf_sdio_release_host(FUNC_1);

    #if (defined(CONFIG_AIC8800DC) || defined(CONFIG_AIC8800DW))
    aicwf_sdio_claim_host(FUNC_2);
    aicwf_sdio_claim_irq(sdio_function_local[FUNC_2],aicwf_host_sdio_interrupt);
    aicwf_sdio_release_host(FUNC_2);
    #endif
    aicwf_rtos_mutex_unlock(sdio_dev.bus_txrx);

    msgcfm_poll_en = 0;
    return 0;
}

/**
 * @brief 设置SDIO Function块大小（内部实现）
 *
 * 通过目标 Function 的 FBR 寄存器设置块大小，并回读验证。
 *
 * @param index   目标 Function 在 sdio_function_local[] 中的索引（FUNC_1 或 FUNC_2）
 * @param addr    FBR 块大小寄存器地址
 * @param blksize 目标块大小（0或>512时默认为SDIOWIFI_FUNC_BLOCKSIZE）
 * @return true=成功, false=失败
 */
static bool __aicwf_sdio_set_block_size(uint8_t index, unsigned int addr, unsigned int blksize)
{
    unsigned char blk[2];

    // [PLATFORM] sdio_function_local[] 存储平台 struct sdio_func 指针
    // TODO: [AIC8800-PORT] 确认平台 struct sdio_func 的 cur_blk_size 成员命名
    struct sdio_func *func = sdio_function_local[index];
    if (!func) {
        DBG_SDIO_ERR("%s: sdio_function_local[%d] is NULL\n", __func__, index);
        return false;
    }

    DBG_SDIO_INF("%s: fn=%d, addr=%d, blksize=%d index=%d\n", __func__, func->num, addr, blksize,index);

    if ((blksize == 0) || (blksize > 512))
    {
        blksize = SDIOWIFI_FUNC_BLOCKSIZE;
    }


    blk[0] = blksize & 0x0ff;
    blk[1] = (blksize >> 8)&0x0ff;
    index = FUNC_0;
    
    if (!aicwf_sdio_writeb_cmd52_by_num(index, addr, blk[0])) {
        DBG_SDIO_ERR("aic_sdio_set_block_size fail 0!\n");
        return false;
    }

    if (!aicwf_sdio_writeb_cmd52_by_num(index, addr + 1, blk[1])) {
        DBG_SDIO_ERR("aic_sdio_set_block_size fail 1!\n");
        return false;
    }

    if (!aicwf_sdio_readb_cmd52_by_num(index, addr, &blk[0])) {
        DBG_SDIO_ERR("sdio_readb 0x%d fail 0!\n", addr);
        return false;
    }

    if (!aicwf_sdio_readb_cmd52_by_num(index, addr + 1, &blk[1])) {
        DBG_SDIO_ERR("sdio_readb 0x%x fail 1!\n", addr + 1);
        return false;
    }

    if (((unsigned int)(blk[1] << 8) | blk[0]) != blksize) {
        DBG_SDIO_ERR("%s: fail, target=%d, readback=%d!\n", __func__, blksize, ((unsigned int)(blk[1] << 8) | blk[0]));
        return false;
    }

    func->cur_blk_size = blksize;

    return true;
}

/**
 * @brief 释放SDIO Function 2（关闭中断并释放IRQ）
 */
void aicwf_sdio_release_func2(void)
{
    int ret = 0;
    DBG_SDIO_INF("%s\n", __func__);
    aicwf_sdio_claim_host(FUNC_2);
    ret = aicwf_sdio_writeb_cmd52_func2(sdio_dev.sdio_reg.intr_config_reg, 0x0);
    if (ret < 0) {
        DBG_SDIO_ERR("reg:%d write failed!\n", sdio_dev.sdio_reg.intr_config_reg);
    }

    aicwf_sdio_release_irq(sdio_function_local[FUNC_2]);
    aicwf_sdio_release_host(FUNC_2);
}

/**
 * @brief SDIO Function初始化（标准模式）
 *
 * 初始化Function 1和Function 2：使能功能、设置块大小、
 * 禁用字节模式、使能SDIO中断。
 *
 * @param chipid  芯片产品ID
 * @param sdiodev SDIO设备结构
 * @return 0=成功, 负值=失败
 */
int aicwf_sdio_func_init(uint16_t chipid, struct aic_sdio_dev *sdiodev)
{
    int32_t ret = 0;
    uint8_t block_bit0 = 0x1;
    uint8_t byte_mode_disable = 0x1;//1: no byte mode

    /* SDIO Function 1 */
    //aicwf_sdio_claim_host(sdio_function[1]);
    if (chipid == PRODUCT_ID_AIC8801) {
        /* Enable Function 0 */
        sdio_function_local[FUNC_0] = __aicwf_sdio_find_func(0x7, SDIO_VENDOR_ID_AIC8801, SDIO_DEVICE_ID_AIC8801);
        if(!sdio_function_local[FUNC_0]){
            ret = -ENODEV;
            DBG_SDIO_ERR("%s: __aicwf_sdio_find_func func1 failed!!(%d)\n", __func__, ret);
            return ret;
        }

    } else if (chipid == PRODUCT_ID_AIC8800DC || chipid == PRODUCT_ID_AIC8800DW) {
        /* Enable Function 0 */
        sdio_function_local[FUNC_0] = __aicwf_sdio_find_func(0x7, SDIO_VENDOR_ID_AIC8800DC, SDIO_DEVICE_ID_AIC8800DC);
        if(!sdio_function_local[FUNC_0]){
            ret = -ENODEV;
            DBG_SDIO_ERR("%s: __aicwf_sdio_find_func func1 failed!!(%d)\n", __func__, ret);
            return ret;
        }
        /* Enable Function 1 */
        sdio_function_local[FUNC_1] = __aicwf_sdio_find_func(0x7, 0x0, 0x0);
    }
    ret = __aicwf_sdio_enable_function(sdio_function_local[FUNC_1]->num);
    //aicwf_sdio_release_host(sdio_function_local[1]);

    ret = __aicwf_sdio_set_block_size(FUNC_1, sdiodev->sdio_reg.fun1_blk_size_reg, SDIOWIFI_FUNC_BLOCKSIZE);
    if (ret == false) {
        ret = -EREMOTEIO;
        DBG_SDIO_ERR("%s: blksize set failed\n", __func__);
        return ret;
    }

    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.register_block, block_bit0);
    if (ret == false) {
        ret = -EREMOTEIO;
        DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.register_block);
        return ret;
    }

    //1: no byte mode
    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.bytemode_enable_reg, byte_mode_disable);
    if (ret == false) {
        ret = -EREMOTEIO;
        DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.bytemode_enable_reg);
        return ret;
    }

    //enable sdio interrupt
    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.intr_config_reg, 0x7);
    if (ret == false) {
        ret = -EREMOTEIO;
        DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.intr_config_reg);
        return ret;
    }
    DBG_SDIO_INF("aicwf_sdio_host_init:enable fun1 ok!\n");

    /* SDIO Function 2 */
    //aicwf_sdio_claim_host(sdio_function[2]);
    if (chipid == PRODUCT_ID_AIC8800DC || chipid == PRODUCT_ID_AIC8800DW) {
        /* Enable Function 2 */
        sdio_function_local[FUNC_2] = __aicwf_sdio_find_func(0x7, SDIO_VENDOR_ID_AIC8800DC, 0xc18d);
        if(!sdio_function_local[FUNC_2]){
            ret = -ENODEV;
            DBG_SDIO_ERR("%s: __aicwf_sdio_find_func func2 failed!!(%d)\n", __func__, ret);
            return ret;
        }
    }
    ret = __aicwf_sdio_enable_function(sdio_function_local[FUNC_2]->num);
    //aicwf_sdio_release_host(sdio_function[2]);

    if (chipid == PRODUCT_ID_AIC8800DC || chipid == PRODUCT_ID_AIC8800DW) {
        ret = __aicwf_sdio_set_block_size(FUNC_2, sdiodev->sdio_reg.fun2_blk_size_reg, SDIOWIFI_FUNC_BLOCKSIZE);
        if (ret == false) {
            ret = -EREMOTEIO;
            DBG_SDIO_ERR("aicwf_sdio_host_init:func2: blksize set failed\n");
            return ret;
        }

        ret = aicwf_sdio_writeb_cmd52_func2(sdiodev->sdio_reg.register_block, block_bit0);
        if (ret < 0) {
            DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.register_block);
            return ret;
        }

        //1: no byte mode
        ret = aicwf_sdio_writeb_cmd52_func2(sdiodev->sdio_reg.bytemode_enable_reg, byte_mode_disable);
        if (ret < 0) {
            DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.bytemode_enable_reg);
            return ret;
        }

        //enable sdio interrupt
        ret = aicwf_sdio_writeb_cmd52_func2(sdiodev->sdio_reg.intr_config_reg, 0x7);
        if (ret < 0) {
            DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.intr_config_reg);
            return ret;
        }
        DBG_SDIO_INF("%s:enable fun2 ok!\n", __func__);
    }

    #if 0
    DBG_SDIO_INF("write func0 clk phase %d\n", ret);
    aicwf_sdio_f0_writeb(0x02, 0x13, &ret);
    if (ret)
    {
        DBG_SDIO_ERR("write func0 fhase fail %d\n", ret);
        return ret;
    }
    #endif

    /* DL 型号禁用 release sdio function2（运行时控制，host 库与 DC 共用） */
#ifdef CONFIG_NO_SDIO_FUNC_RELEASE
    aicwf_hal_func_release_set(0);
#endif

    return 0;
}

/**
 * @brief SDIO Function初始化（SDIOv3模式，D80系列）
 *
 * 针对D80系列芯片的SDIOv3初始化流程：
 * 使能Function 1、设置块大小、配置IO pad、禁用字节模式、使能中断。
 *
 * @param chipid  芯片产品ID
 * @param sdiodev SDIO设备结构
 * @return 0=成功, 负值=失败
 */
int aicwf_sdiov3_func_init(uint16_t chipid, struct aic_sdio_dev *sdiodev)
{
    int32_t ret = 0;
    uint8_t byte_mode_disable = 0x1;//1: no byte mode

    /* SDIO Function 1 */
    //aicwf_sdio_claim_host(sdio_function[1]);
    /* [PLATFORM] 基准 eb2d7e9 此处兼容 PRODUCT_ID_AIC8800D80N, 因平台 SDIO 头
     * 未定义 SDIO_DEVICE_ID_AIC8800D80N 宏, G32S10X 仅保留 D80 分支 */
    if (chipid == PRODUCT_ID_AIC8800D80) {
        struct sdio_func *func;
        /* Enable Function 0 */
        func = __aicwf_sdio_find_func(0x7, SDIO_VENDOR_ID_AIC8800D80, SDIO_DEVICE_ID_AIC8800D80);
        if(!func){
            ret = -ENODEV;
            DBG_SDIO_ERR("%s: __aicwf_sdio_find_func func0 failed!!(%d)\n", __func__, ret);
            return ret;
        }
        /* Enable Function 1 */
        //__aicwf_sdio_find_func(0x7, 0x0, 0x0);
    }
    ret = __aicwf_sdio_enable_function(sdio_function_local[FUNC_1]->num);
    if (ret) {
        DBG_SDIO_ERR("__aicwf_sdio_enable_function failed\n");
    }
    //aicwf_sdio_release_host(sdio_function[1]);

    ret = __aicwf_sdio_set_block_size(FUNC_1, sdiodev->sdio_reg.fun1_blk_size_reg, SDIOWIFI_FUNC_BLOCKSIZE);
    if (ret == false) {
        ret = -EREMOTEIO;
        DBG_SDIO_ERR("%s: blksize set failed\n", __func__);
        return ret;
    }
    DBG_SDIO_INF("sdio_host_init:sdio_set_block_size %d\n", SDIOWIFI_FUNC_BLOCKSIZE);

    aicwf_sdio_f0_writeb(0x7F, 0xF2, &ret);
    if (ret) {
        DBG_SDIO_ERR("set fn0 0xF2 fail %d\n", ret);
        return ret;
    }

    #if 0 //set phase and sample
    {
        val |= SDIOCLK_FREE_RUNNING_BIT;
        aicwf_sdio_f0_writeb(val, 0xF0, &ret);
        if (ret) {
            DBG_SDIO_ERR("set iopad ctrl fail %d\n", ret);
            return ret;
        }
        aicwf_sdio_f0_writeb(0x0, 0xF8, &ret);
        if (ret) {
            DBG_SDIO_ERR("set iopad delay2 fail %d\n", ret);
            return ret;
        }
        aicwf_sdio_f0_writeb(0x20, 0xF1, &ret);
        if (ret) {
            DBG_SDIO_ERR("set iopad delay1 fail %d\n", ret);
            return ret;
        }
        aicwf_rtos_udelay(100);
    }
    #endif

    //1: no byte mode
    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.bytemode_enable_reg, byte_mode_disable);
    if (ret < 0) {
        DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.bytemode_enable_reg);
        return ret;
    }

    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.intr_config_reg, 0x7);
    if (ret == false) {
        ret = -EREMOTEIO;
        DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.intr_config_reg);
        return ret;
    }


    #if 0
    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.wakeup_reg, 0x11);
    if (ret < 0) {
        DBG_SDIO_ERR("reg:%d write failed!\n", sdiodev->sdio_reg.wakeup_reg);
        return ret;
    }

    #if 1
    aicwf_rtos_udelay(5);
    ret = aicwf_sdio_readb_cmd52(sdiodev->sdio_reg.sleep_reg, &val1);
    if (ret < 0) {
        DBG_SDIO_ERR("reg:%d read failed!\n", sdiodev->sdio_reg.sleep_reg);
        return ret;
    }

    if(!(val1 & 0x10)){
        DBG_SDIO_ERR("wakeup fail\n");
    }else{
        DBG_SDIO_INF("sdio ready\n");
    }
    #endif
    #endif

    return 0;
}

//-------------------------------------------------------------------
// 运行时 chipmatch + 固件加载后中断使能 (参考 Linux aicsdio.c / 源项目 sdio_port.c)
//-------------------------------------------------------------------

/**
 * @brief 根据硬件实际 VID/PID 匹配 chipid (参考 Linux aicsdio.c aicwf_sdio_chipmatch)
 *
 * 匹配顺序与 Linux 驱动一致:
 *   - AIC8801:     VID=0x5449, PID=0x0145
 *   - AIC8800DC:   VID=0xc8a1, PID=0xc08d
 *   - AIC8800D80:  VID=0xc8a1, PID=0x0082
 *   - AIC8800D80N/DN: VID=0xc8a1, PID=0x9081/0x9082/0x9084/0x9085
 *   - AIC8800D80WN:   VID=0xc8a1, PID=0x9083/0x9086
 *   - AIC8800D80X2:   VID=0xc8a1, PID=0x2082
 *
 * @param vid 硬件厂商 ID (来自 card->cis.manufacturer)
 * @param pid 硬件产品 ID (来自 card->cis.product)
 * @return PRODUCT_ID_* 枚举值, 或 0 表示未匹配 (fallback 到编译时宏)
 */
static int aicwf_sdio_chipmatch(uint16_t vid, uint16_t pid)
{
    if (vid == SDIO_VENDOR_ID_AIC8801 && pid == SDIO_DEVICE_ID_AIC8801) {
        DBG_SDIO_INF("%s: USE AIC8801\n", __func__);
        return PRODUCT_ID_AIC8801;
    } else if (vid == SDIO_VENDOR_ID_AIC8800DC && pid == SDIO_DEVICE_ID_AIC8800DC) {
        DBG_SDIO_INF("%s: USE AIC8800DC\n", __func__);
        return PRODUCT_ID_AIC8800DC;
    } else if (vid == SDIO_VENDOR_ID_AIC8800D80 && pid == SDIO_DEVICE_ID_AIC8800D80) {
        DBG_SDIO_INF("%s: USE AIC8800D80\n", __func__);
        return PRODUCT_ID_AIC8800D80;
    } else if (vid == SDIO_VENDOR_ID_AIC8800D80N &&
               (pid == SDIO_DEVICE_ID_AIC8800D80N ||
                pid == SDIO_DEVICE_ID_AIC8800D80LN ||
                pid == SDIO_DEVICE_ID_AIC8800D40N ||
                pid == SDIO_DEVICE_ID_AIC8800D40LN)) {
        DBG_SDIO_INF("%s: USE AIC8800D80N (pid=0x%04X)\n", __func__, pid);
        return PRODUCT_ID_AIC8800D80N;
    } else if (vid == SDIO_VENDOR_ID_AIC8800D80N &&
               (pid == SDIO_DEVICE_ID_AIC8800D80WN ||
                pid == SDIO_DEVICE_ID_AIC8800D40WN)) {
        DBG_SDIO_INF("%s: USE AIC8800D80WN (pid=0x%04X)\n", __func__, pid);
        return PRODUCT_ID_AIC8800D80N; /* 与 D80N 共用初始化路径 */
    } else if (vid == SDIO_VENDOR_ID_AIC8800D80X2 && pid == SDIO_DEVICE_ID_AIC8800D80X2) {
        DBG_SDIO_INF("%s: USE AIC8800D80X2\n", __func__);
        return PRODUCT_ID_AIC8800D80N; /* X2 也走 v3 init 路径 */
    } else {
        DBG_SDIO_ERR("%s: unknown VID=0x%04X, PID=0x%04X, fallback to compile-time\n",
                     __func__, vid, pid);
        return 0;
    }
}

/**
 * @brief 固件加载完成后补写 intr_config_reg=0x07 使能 WiFi 芯片侧 SDIO 中断
 *
 * bootrom 阶段该寄存器可能未 ready (写失败), start_from_bootrom 成功后调用
 * 此函数补写. 对齐源项目 aicwf_sdio_enable_irq_after_fw_boot().
 *
 * @return 0=成功, -1=失败
 */
int aicwf_sdio_enable_irq_after_fw_boot(void)
{
    int ret;
    struct aic_sdio_dev *sdiodev = &sdio_dev;

    DBG_SDIO_INF("aicwf_sdio_enable_irq_after_fw_boot: retry write intr_config_reg=0x07\n");

    ret = aicwf_sdio_writeb_cmd52(sdiodev->sdio_reg.intr_config_reg, 0x07);
    if (!ret) {
        DBG_SDIO_ERR("%s: post-fw-boot write intr_config_reg still failed!\n", __func__);
        return -1;
    }

    DBG_SDIO_INF("aicwf_sdio_enable_irq_after_fw_boot: intr_config_reg=0x07 OK (WiFi IRQ enabled)\n");

    /* RX 中断丢失软件兜底自此生效 (中断路径与 RX 任务均已就绪) */
    sdio_rx_recheck_ready = 1;
    return 0;
}

#endif /* CONFIG_SDIO_SUPPORT */
