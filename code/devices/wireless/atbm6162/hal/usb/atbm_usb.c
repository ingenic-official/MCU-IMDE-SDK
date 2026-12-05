/**************************************************************************************************************
 * altobeam RTOS
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/
#include "atbm_hal.h"
#include "../../include/svn_version.h"
#define DPLL_CLOCK 40

//extern atbm_int32 atbm_usb_submit_urb(atbm_urb_s *purb, int param);
extern atbm_void atbm_usb_kill_urb(atbm_urb_s *purb);
extern atbm_void atbm_usb_free_urb(atbm_urb_s *purb);
//extern atbm_urb_s *atbm_usb_alloc_urb(atbm_int32 iso_packets, atbm_int32 mem_flags);
extern atbm_void atbm_core_release(struct atbmwifi_common *hw_priv);
extern int atbm_usb_register_init(atbm_void);
extern int atbm_usb_register_deinit(atbm_void);


extern void frame_hexdump(char *prefix, atbm_uint8 *data, atbm_uint8 len);
extern int atbm_hmac_xmit_data(struct sbus_priv *self);
extern int atbm_hmac_receive_data(struct sbus_priv *self,unsigned int addr,atbm_void  *dst, int count);

struct build_info{
	char * ver;
	int dpll;
	char driver_info[64];
};
const char DRIVER_INFO[]={"[===USB-ATHENAB=="};
static int driver_build_info(atbm_void)
{
	struct build_info build;
	build.ver=SVN_VERSION;
	build.dpll=DPLL_CLOCK;
	atbm_memcpy(build.driver_info,(atbm_void*)DRIVER_INFO,sizeof(DRIVER_INFO));
	wifi_printk(WIFI_DBG_ANY,"SVN_VER=%s,DPLL_CLOCK=%d,BUILD_TIME=%s\n",build.ver,build.dpll,build.driver_info);
	return 0;
}
/**************************************************************************************************************
 * 函数名: atbm_usbctrl_vendorreq_sync
 *
 * 功能描述:
 *   USB Vendor 请求同步传输函数。通过 USB 控制传输与 WiFi 芯片通信，
 *   用于寄存器读写、固件下载等操作。这是 USB 接口最核心的控制传输函数。
 *
 * 使用场景:
 *   - 硬件寄存器读写（VENDOR_HW_READ/VENDOR_HW_WRITE）
 *   - 软件/固件内存读写（VENDOR_SW_READ/VENDOR_SW_WRITE）
 *   - CPU 跳转启动固件（VENDOR_SW_CPU_JUMP）
 *   - EP0 命令（VENDOR_EP0_CMD）
 *   - 由 atbm_usb_hw_read_port()、atbm_usb_hw_write_port() 等函数调用
 *
 * 参数说明:
 *   @self:    sbus_priv 结构体指针
 *   @request: Vendor 请求类型（0:HW_READ, 1:HW_WRITE, 4:SW_READ, 5:SW_WRITE, 3:CPU_JUMP, 7:EP0_CMD）
 *   @b_write: 写入标志（1: 主机到设备, 0: 设备到主机）
 *   @value:   地址低 16 位
 *   @index:   地址高 16 位
 *   @pdata:   数据缓冲区指针
 *   @len:     数据长度（字节）
 *
 * 返回值:
 *   >0: 成功，返回传输的字节数
 *   <0: 失败
 *
 * 实现机制:
 *   1. 根据读写方向设置管道和请求类型
 *   2. 调用 atbm_usb_control_msg() 进行控制传输
 *   3. 失败时自动重试（最多 3 次）
 *   4. 读取操作完成后将数据复制到输出缓冲区
 *
 * 注意事项:
 *   - 这是同步阻塞函数，超时时间为 500ms
 *   - 数据缓冲区需要 4 字节对齐（使用 usb_req_data）
 *   - 失败时会自动重试 3 次
 *
 **************************************************************************************************************/
/* sbus_ops implemetation */
int atbm_usbctrl_vendorreq_sync(struct sbus_priv *self, atbm_uint8 request,atbm_uint8 b_write,
					atbm_uint16 value, atbm_uint16 index, atbm_void *pdata,atbm_uint16 len)
{
	unsigned int pipe;
	int status;
	atbm_uint8 reqtype;
	int vendorreq_times = 0;
	struct atbm_usb_device *udev = self->drvobj->pusbdev;
	
	static int count;
	/* 使用 4 字节对齐的缓冲区进行 USB 控制传输 */
	atbm_uint8 * reqdata=self->usb_req_data;
	if (!reqdata){
		wifi_printk(WIFI_DBG_ERROR,"regdata is Null\n");
	}

	/* 步骤 1: 根据读写方向设置管道和请求类型 */
	if(b_write){
		pipe = atbm_usb_sndctrlpipe(udev, /*0*/atbm_usb_sndctrlpipe(udev, 0)); /* write_out */
		reqtype =  ATBM_USB_VENQT_WRITE;  /* 主机到设备 (0x40) */
		/* 写入操作：复制数据到 DMA 缓冲区 */
		// reqdata must used dma data
		atbm_memcpy(reqdata,pdata,len);
	}
	else {
		pipe = atbm_usb_rcvctrlpipe(udev, /*0*/atbm_usb_rcvctrlpipe(udev, 0)); /* read_in */
		reqtype =  ATBM_USB_VENQT_READ;   /* 设备到主机 (0xc0) */
	}
	
	/* 步骤 2: 带重试的控制传输（最多 3 次） */
	do {
		status = atbm_usb_control_msg(udev, pipe, request, reqtype, value,
						 index, reqdata, len, 500); /* 超时 500ms */
		if (status < 0) {
			wifi_printk(WIFI_DBG_ERROR, "%s:err(%d)addr[%x] len[%d],b_write %d request %d\n",__FUNCTION__,status,value|(index<<16),len,b_write, request);
		} else if(status != len) {
			wifi_printk(WIFI_DBG_ERROR,"%s:len err(%d)\n",__FUNCTION__,status);
		}
		else{
			break;  /* 成功，退出重试循环 */
		}
	} while (++vendorreq_times < 3);

	/* 步骤 3: 读取操作完成后，复制数据到输出缓冲区 */
	if((b_write==0) && (status>0)){
		atbm_memcpy(pdata,reqdata,len);
	}
	if (status < 0 && count++ < 4)
		wifi_printk(WIFI_DBG_ERROR,"reg 0x%x, usbctrl_vendorreq TimeOut! status:0x%x value=0x%x\n",
		       value, status, *(atbm_uint32 *)pdata);
	return status;
}
#define HW_DOWN_FW

#ifdef HW_DOWN_FW
/**************************************************************************************************************
 * 函数名: atbm_usb_hw_read_port
 *
 * 功能描述:
 *   从 WiFi 芯片读取硬件寄存器。这是 sbus_ops.sbus_read_sync 的实现。
 *   通过 USB 控制传输读取 WiFi 芯片的硬件寄存器值。
 *
 * 使用场景:
 *   - 读取 WiFi 芯片的配置寄存器
 *   - 读取 WiFi 芯片的状态寄存器
 *   - 由 sbus_ops 结构体中的 sbus_read_sync 指针引用
 *
 * 参数说明:
 *   @self:  sbus_priv 结构体指针
 *   @addr:  32 位寄存器地址
 *   @pdata: 数据缓冲区指针
 *   @len:   数据长度（必须为 4 字节）
 *
 * 返回值:
 *   >0: 成功，返回读取的字节数
 *   <0: 失败
 *
 * 注意事项:
 *   - 硬件寄存器读取只支持 4 字节
 *   - 地址被拆分为 value（低 16 位）和 index（高 16 位）
 *
 **************************************************************************************************************/
static int atbm_usb_hw_read_port(struct sbus_priv *self, atbm_uint32 addr, atbm_void *pdata,int len)
{
	int ret = 0;
	atbm_uint8 request = VENDOR_HW_READ; /* 硬件寄存器读取请求 */
	atbm_uint16 wvalue = (atbm_uint16)(addr & 0x0000ffff);  /* 地址低 16 位 */
	atbm_uint16 index = addr >> 16;                         /* 地址高 16 位 */

	wifi_printk(WIFI_ALWAYS,"atbm_usb_hw_read_port addr %x,len %x\n",addr,len);

	/* 硬件寄存器读取只支持 4 字节 */
	//hardware just support len=4
	ATBM_WARN_ON_FUNC((len != 4) && (request== VENDOR_HW_READ));
	ret = atbm_usbctrl_vendorreq_sync(self,request,0,wvalue, index, pdata,len);
	if (ret < 0)
	{
		wifi_printk(WIFI_DBG_ERROR, "ERR read addr %x,len %x\n",addr,len);
	}
	return ret;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_hw_write_port
 *
 * 功能描述:
 *   向 WiFi 芯片写入硬件寄存器。这是 sbus_ops.sbus_write_sync 的实现。
 *   通过 USB 控制传输写入 WiFi 芯片的硬件寄存器值。
 *
 * 使用场景:
 *   - 配置 WiFi 芯片的寄存器
 *   - 固件下载过程中的寄存器配置
 *   - 由 sbus_ops 结构体中的 sbus_write_sync 指针引用
 *
 * 参数说明:
 *   @self:  sbus_priv 结构体指针
 *   @addr:  32 位寄存器地址
 *   @pdata: 数据缓冲区指针
 *   @len:   数据长度
 *
 * 返回值:
 *   >0: 成功，返回写入的字节数
 *   <0: 失败
 *
 * 注意事项:
 *   - 写入前会禁用自动挂起，写入后恢复
 *   - 地址被拆分为 value（低 16 位）和 index（高 16 位）
 *
 **************************************************************************************************************/
static int atbm_usb_hw_write_port(struct sbus_priv *self, atbm_uint32 addr, const atbm_void *pdata,int len)
{

	atbm_uint8 request = VENDOR_HW_WRITE; /* 硬件寄存器写入请求 */
	atbm_uint16 wvalue = (atbm_uint16)(addr & 0x0000ffff);  /* 地址低 16 位 */
	atbm_uint16 index = addr >> 16;                         /* 地址高 16 位 */
	int ret =0;

	/* 写入前禁用自动挂起 */
	atbm_usb_pm(self,0);

	//printk(KERN_ERR "%s:addr(%x)\n",__func__,addr);
	//hardware just support len=4
	//WARN_ON((len != 4) && (request== VENDOR_HW_WRITE));
	ret =  atbm_usbctrl_vendorreq_sync(self,request,1,wvalue, index, (atbm_void *)pdata,len);
	if (ret < 0)
	{
		wifi_printk(WIFI_DBG_ERROR, "ERR write addr %x,len %x\n",addr,len);
	}
	/* 写入后恢复自动挂起 */
	atbm_usb_pm(self,1);
	return ret;
}


#else
static int atbm_usb_sw_read_port(struct sbus_priv *self, atbm_uint32 addr, atbm_void *pdata,int len)
{
	atbm_uint8 request = VENDOR_SW_READ; //SW
	atbm_uint16 wvalue = (atbm_uint16)(addr & 0x0000ffff);
	atbm_uint16 index = addr >> 16;

	ATBM_WARN_ON_FUNC(len > ATBM_USB_EP0_MAX_SIZE);
	return atbm_usbctrl_vendorreq_sync(self,request,0,wvalue, index, pdata,len);
}
//#ifndef HW_DOWN_FW
static int atbm_usb_sw_write_port(struct sbus_priv *self, atbm_uint32 addr,const atbm_void *pdata,int len)
{
	atbm_uint8 request = VENDOR_SW_WRITE; //SW
	atbm_uint16 wvalue = (atbm_uint16)(addr & 0x0000ffff);
	atbm_uint16 index = addr >> 16;

	ATBM_WARN_ON_FUNC(len > ATBM_USB_EP0_MAX_SIZE);
	return atbm_usbctrl_vendorreq_sync(self,request,1,wvalue, index, (atbm_void *)pdata,len);
}
#endif

/**************************************************************************************************************
 * 函数名: atbm_lmac_start
 *
 * 功能描述:
 *   启动 LMAC（Lower MAC）。这是 sbus_ops.lmac_start 的实现。
 *   在固件下载完成后调用，启动 WiFi 芯片的 LMAC 固件。
 *
 * 使用场景:
 *   - 在 atbm_after_load_firmware() 中调用
 *   - 固件下载完成后启动 LMAC
 *   - 由 sbus_ops 结构体中的 lmac_start 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 * 返回值:
 *   1: 成功
 *
 * 注意事项:
 *   - 某些平台可能需要发送 VENDOR_SW_CPU_JUMP 命令
 *   - 当前实现直接返回 1，具体实现取决于平台
 *
 **************************************************************************************************************/
int atbm_lmac_start(struct sbus_priv *self)
{
	//pTargetUsb->loadFirmwareSuccess;
	//atbm_uint8 request = VENDOR_SW_CPU_JUMP;
	//static int tmpdata =0;
	//return atbm_usbctrl_vendorreq_sync(self,request,1,0, 0, &tmpdata,0);
	//TargetUsb_lmac_start();
	return 1;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_ep0_cmd
 *
 * 功能描述:
 *   发送 EP0 命令。这是 sbus_ops.ep0_cmd 的实现。
 *   通过 USB 控制端点 0 发送命令到 WiFi 芯片。
 *
 * 使用场景:
 *   - 发送特殊控制命令
 *   - 由 sbus_ops 结构体中的 ep0_cmd 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 * 返回值:
 *   >0: 成功
 *   <0: 失败
 *
 **************************************************************************************************************/
int atbm_usb_ep0_cmd(struct sbus_priv *self)
{
	atbm_uint8 request = VENDOR_EP0_CMD; /* EP0 命令请求 */
	
	static int tmpdata =0;
	return atbm_usbctrl_vendorreq_sync(self,request,1,0, 0, &tmpdata,0);
}

/**************************************************************************************************************
 * 函数名: atbm_usb_debug_config
 *
 * 功能描述:
 *   配置 Bootloader 调试模式。这是 sbus_ops.bootloader_debug_config 的实现。
 *   用于开启或关闭 WiFi 芯片的 UART 调试输出。
 *
 * 使用场景:
 *   - 调试固件下载问题
 *   - 由 sbus_ops 结构体中的 bootloader_debug_config 指针引用
 *
 * 参数说明:
 *   @self:   sbus_priv 结构体指针
 *   @wvalue: 调试开关（1: 开启 UART 调试, 0: 关闭 UART 调试）
 *
 * 返回值:
 *   >0: 成功
 *   <0: 失败
 *
 **************************************************************************************************************/
/*
wvalue=1 : open uart debug;
 wvalue=0 : close uart debug;
 */
int atbm_usb_debug_config(struct sbus_priv *self,atbm_uint16 wvalue)
{
	atbm_uint8 request = 0x6;  /* 调试配置请求 */
	atbm_uint16 index = 0;

	wifi_printk(WIFI_DBG_ERROR, "atbm_usb_debug_config\n");

	return atbm_usbctrl_vendorreq_sync(self,request,1,wvalue, index, &wvalue,0);
}

/**************************************************************************************************************
 * 函数名: atbm_usb_kill_all_txurb
 *
 * 功能描述:
 *   取消所有正在进行的 TX URB。在设备断开或驱动卸载时调用，
 *   确保所有 TX 传输被正确取消。
 *
 * 使用场景:
 *   - 设备断开时调用
 *   - 驱动卸载时调用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 **************************************************************************************************************/
void atbm_usb_kill_all_txurb(struct sbus_priv *self)
{
	int i=0;
	/* 循环取消所有 TX URB */
	for(i=0;i<TX_DESC_NUM;i++){
		atbm_usb_kill_urb(self->tx_desc[i].test_desc);
	}

}

/**************************************************************************************************************
 * 函数名: atbm_usb_kill_all_rxurb
 *
 * 功能描述:
 *   取消所有正在进行的 RX URB。在设备断开或驱动卸载时调用，
 *   确保所有 RX 传输被正确取消。
 *
 * 使用场景:
 *   - 设备断开时调用
 *   - 驱动卸载时调用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 **************************************************************************************************************/
void atbm_usb_kill_all_rxurb(struct sbus_priv *self)
{
	int i=0;
	/* 循环取消所有 RX URB */
	for(i=0;i<RX_DESC_NUM;i++){
		atbm_usb_kill_urb(self->tx_desc[i].test_desc);
	}

}

/**************************************************************************************************************
 * 函数名: atbm_usb_urb_free
 *
 * 功能描述:
 *   释放 USB URB 资源。释放 TX/RX 描述符数组中的所有 URB 资源，
 *   包括 URB 结构体和关联的 SKB 缓冲区。
 *
 * 使用场景:
 *   - 在设备断开时调用，释放 RX/TX URB
 *   - 在初始化失败时调用，清理已分配的资源
 *
 * 参数说明:
 *   @self:    sbus_priv 结构体指针
 *   @pUrb:    URB 描述符数组指针
 *   @max_num: URB 数量
 *
 * 实现机制:
 *   1. 如果 URB 正在使用（link == 1），先取消
 *   2. 释放 URB 结构体
 *   3. 释放关联的 SKB 缓冲区
 *
 **************************************************************************************************************/
atbm_void atbm_usb_urb_free(struct sbus_priv *self,struct sbus_desc *pUrb,int max_num)
{
	int i=0;

	/* 循环释放每个 URB 的资源 */
	for(i=0;i<max_num;i++){
		/* 如果 URB 正在使用，先取消 */
		if(pUrb[i].link ==1){
			atbm_usb_kill_urb(pUrb[i].test_desc);
		}
		/* 释放 URB 结构体 */
		atbm_usb_free_urb(pUrb[i].test_desc);
		/* 释放关联的 SKB 缓冲区 */
		atbm_dev_kfree_skb(pUrb[i].test_skb);
		pUrb[i].test_skb =ATBM_NULL;
		pUrb[i].test_desc =ATBM_NULL;
	}
}

/**************************************************************************************************************
 * 函数名: atbm_usb_urb_malloc
 *
 * 功能描述:
 *   分配 USB URB 资源。为 TX/RX 描述符数组分配 URB 结构体，
 *   初始化每个描述符的基本信息。
 *
 * 使用场景:
 *   - 在 atbm_usb_probe() 中调用，分配 RX/TX URB
 *
 * 参数说明:
 *   @self:    sbus_priv 结构体指针
 *   @pUrb:    URB 描述符数组指针
 *   @max_num: URB 数量
 *   @len:     缓冲区长度（当前未使用）
 *
 * 返回值:
 *   0:         成功
 *   -ATBM_ENOMEM: 内存分配失败
 *
 * 实现机制:
 *   1. 循环分配每个 URB 结构体
 *   2. 初始化描述符的基本信息（ID、对象指针等）
 *   3. 如果分配失败，释放已分配的资源
 *
 **************************************************************************************************************/
int atbm_usb_urb_malloc(struct sbus_priv *self,struct sbus_desc *pUrb,int max_num,int len)
{
	int i=0;
	/* 循环分配每个 URB */
	for(i=0;i<max_num;i++){
		/* 分配 URB 结构体 */
		pUrb[i].test_desc=atbm_usb_alloc_urb(0,ATBM_GFP_DMA);
		if (!pUrb[i].test_desc){
			wifi_printk(WIFI_DBG_ERROR, "Can't allocate test_urb.");
			goto __free_urb;
		}
		/* 初始化描述符基本信息 */
		pUrb[i].test_skb = ATBM_NULL;
		pUrb[i].desc_id = i;
		pUrb[i].obj =self;
		
		pUrb[i].link =0;  /* 标记 URB 未使用 */
	}
	return 0;
__free_urb:
	/* 分配失败，释放已分配的资源 */
	for( ;i>=0;--i){
		atbm_usb_free_urb(pUrb[i].test_desc);
	}

	return -ATBM_ENOMEM;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_urb_get
 *
 * 功能描述:
 *   从 URB 池中获取一个空闲的 URB（中断禁用版本）。使用位图管理 URB 的使用状态，
 *   找到第一个空闲的 URB 并标记为使用中。
 *
 * 使用场景:
 *   - 在需要发送或接收数据时获取 URB
 *   - 在中断上下文中调用
 *
 * 参数说明:
 *   @self:    sbus_priv 结构体指针
 *   @bitmap:  URB 使用状态位图指针
 *   @max_urb: URB 最大数量
 *
 * 返回值:
 *   >=0: 成功，返回 URB ID
 *   -1:  失败，没有空闲的 URB
 *
 * 注意事项:
 *   - 使用自旋锁保护，禁用中断
 *   - 必须与 atbm_usb_urb_put() 配对使用
 *
 **************************************************************************************************************/
int atbm_usb_urb_get(struct sbus_priv *self,atbm_uint32 *bitmap,int max_urb)
{
	int id = 0;
	unsigned long flags=0;
	
	/* 获取自旋锁，禁用中断 */
	atbm_spin_lock_irqsave(&self->lock, &flags);
	/* 查找第一个空闲的 URB */
	id= atbm_find_first_zero_bit(bitmap,max_urb);
	if((id>=max_urb)||(id<0)){
		atbm_spin_unlock_irqrestore(&self->lock, flags);
		return -1;  /* 没有空闲的 URB */
	}
	/* 标记 URB 为使用中 */
	atbm_set_bit(id,bitmap);   
	atbm_spin_unlock_irqrestore(&self->lock, flags);
	return id;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_urb_get_irqen
 *
 * 功能描述:
 *   从 URB 池中获取一个空闲的 URB（中断使能版本）。与 atbm_usb_urb_get() 类似，
 *   但不禁用中断，适用于非中断上下文。
 *
 * 使用场景:
 *   - 在非中断上下文中获取 URB
 *   - 在任务上下文中调用
 *
 * 参数说明:
 *   @self:    sbus_priv 结构体指针
 *   @bitmap:  URB 使用状态位图指针
 *   @max_urb: URB 最大数量
 *
 * 返回值:
 *   >=0: 成功，返回 URB ID
 *   -1:  失败，没有空闲的 URB
 *
 * 注意事项:
 *   - 使用自旋锁保护，不禁用中断
 *   - 必须与 atbm_usb_urb_put_irqen() 配对使用
 *
 **************************************************************************************************************/
int atbm_usb_urb_get_irqen(struct sbus_priv *self,atbm_uint32 *bitmap,int max_urb)
{
	int id = 0;

	/* 获取自旋锁，不禁用中断 */
	atbm_spin_lock(&self->lock);
	/* 查找第一个空闲的 URB */
	id= atbm_find_first_zero_bit(bitmap,max_urb);
	if((id>=max_urb)||(id<0)){
		atbm_spin_unlock(&self->lock);
		return -1;  /* 没有空闲的 URB */
	}
	/* 标记 URB 为使用中 */
	atbm_set_bit(id,bitmap);
	atbm_spin_unlock(&self->lock);
	return id;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_urb_put_irqen
 *
 * 功能描述:
 *   将 URB 归还到 URB 池（中断使能版本）。清除位图中对应的位，
 *   标记 URB 为空闲状态。
 *
 * 使用场景:
 *   - URB 传输完成后归还
 *   - 在非中断上下文中调用
 *
 * 参数说明:
 *   @self:   sbus_priv 结构体指针
 *   @bitmap: URB 使用状态位图指针
 *   @id:     要归还的 URB ID
 *
 **************************************************************************************************************/
atbm_void  atbm_usb_urb_put_irqen(struct sbus_priv *self,atbm_uint32 *bitmap,int id)
{
	atbm_spin_lock(&self->lock);
	/* 清除位图中对应的位，标记 URB 为空闲 */
	*bitmap &= ~ATBM_BIT(id);
	atbm_spin_unlock(&self->lock);
}

/**************************************************************************************************************
 * 函数名: atbm_usb_urb_put
 *
 * 功能描述:
 *   将 URB 归还到 URB 池（中断禁用版本）。清除位图中对应的位，
 *   标记 URB 为空闲状态。
 *
 * 使用场景:
 *   - URB 传输完成后归还
 *   - 在中断上下文中调用
 *
 * 参数说明:
 *   @self:   sbus_priv 结构体指针
 *   @bitmap: URB 使用状态位图指针
 *   @id:     要归还的 URB ID
 *
 **************************************************************************************************************/
atbm_void  atbm_usb_urb_put(struct sbus_priv *self,atbm_uint32 *bitmap,int id)
{
	unsigned long flags=0;
	/* 获取自旋锁，禁用中断 */
	atbm_spin_lock_irqsave(&self->lock, &flags);
	/* 清除位图中对应的位，标记 URB 为空闲 */
	*bitmap &= ~ATBM_BIT(id);
	atbm_spin_unlock_irqrestore(&self->lock, flags);
}

/**************************************************************************************************************
 * 函数名: atbm_usb_memcpy_fromio
 *
 * 功能描述:
 *   从 USB 设备读取数据（队列模式）。这是 sbus_ops.sbus_memcpy_fromio 的实现。
 *   启动多个 RX URB 接收数据。
 *
 * 使用场景:
 *   - RX 数据接收
 *   - 由 sbus_ops 结构体中的 sbus_memcpy_fromio 指针引用
 *
 * 参数说明:
 *   @self:  sbus_priv 结构体指针
 *   @addr:  地址（当前未使用）
 *   @dst:   目标缓冲区指针（当前未使用）
 *   @count: 数据长度
 *
 * 返回值:
 *   0:  成功
 *   -1: 失败（RX 被锁定）
 *
 **************************************************************************************************************/
static int atbm_usb_memcpy_fromio(struct sbus_priv *self,
				     unsigned int addr,
				     atbm_void *dst, int count)
{
	int i=0;
	/* 检查 RX 是否被锁定 */
	if(atbm_atomic_add_return(0, &self->rx_lock)){
		return -1;
	}
	/* 启动多个 RX URB 接收数据 */
	for(i=0;i<RX_DESC_NUM;i++){
	 	atbm_hmac_receive_data(self,addr,dst,count);
	}
	return 0;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_memcpy_toio
 *
 * 功能描述:
 *   向 USB 设备写入数据（队列模式）。这是 sbus_ops.sbus_memcpy_toio 的实现。
 *   启动 TX URB 发送数据。
 *
 * 使用场景:
 *   - TX 数据发送
 *   - 由 sbus_ops 结构体中的 sbus_memcpy_toio 指针引用
 *
 * 参数说明:
 *   @self:  sbus_priv 结构体指针
 *   @addr:  地址（当前未使用）
 *   @src:   源数据缓冲区指针（当前未使用）
 *   @count: 数据长度（当前未使用）
 *
 * 返回值:
 *   返回 atbm_hmac_xmit_data() 的结果
 *
 **************************************************************************************************************/
static int atbm_usb_memcpy_toio(struct sbus_priv *self,
				   unsigned int addr,
				   const atbm_void  *src, int count)
{
	return atbm_hmac_xmit_data(self);
}

/**************************************************************************************************************
 * 函数名: atbm_usb_memcpy_toio_async
 *
 * 功能描述:
 *   向 USB 设备异步写入数据。这是 sbus_ops.sbus_write_async 的实现。
 *
 * 使用场景:
 *   - 异步 TX 数据发送
 *   - 由 sbus_ops 结构体中的 sbus_write_async 指针引用
 *
 * 参数说明:
 *   @self:  sbus_priv 结构体指针
 *   @addr:  地址（当前未使用）
 *   @src:   源数据缓冲区指针（当前未使用）
 *   @count: 数据长度（当前未使用）
 *
 * 返回值:
 *   0: 成功
 *
 **************************************************************************************************************/
static int atbm_usb_memcpy_toio_async(struct sbus_priv *self,
				   unsigned int addr,
				   const atbm_void *src, int count)
{
	 atbm_hmac_xmit_data(self);
	 return 0;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_lock
 *
 * 功能描述:
 *   锁定 USB 总线。这是 sbus_ops.lock 的实现。
 *   用于防止并发访问 USB 总线。
 *
 * 使用场景:
 *   - 在进行 USB 数据传输前调用
 *   - 由 sbus_ops 结构体中的 lock 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 * 注意事项:
 *   - 当前实现为空，USB 传输通常是异步的，不需要锁定
 *
 **************************************************************************************************************/
static atbm_void atbm_usb_lock(struct sbus_priv *self)
{
	//atbm_os_mutexLock(&self->sbus_mutex,0);

}

/**************************************************************************************************************
 * 函数名: atbm_usb_unlock
 *
 * 功能描述:
 *   释放 USB 总线锁。这是 sbus_ops.unlock 的实现。
 *
 * 使用场景:
 *   - 在完成 USB 数据传输后调用
 *   - 由 sbus_ops 结构体中的 unlock 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 * 注意事项:
 *   - 当前实现为空，与 atbm_usb_lock() 配对
 *
 **************************************************************************************************************/
static atbm_void atbm_usb_unlock(struct sbus_priv *self)
{
	//atbm_os_mutexUnLock(&self->sbus_mutex);
}


/**************************************************************************************************************
 * 函数名: atbm_usb_reset
 *
 * 功能描述:
 *   复位 USB 设备。这是 sbus_ops.reset 的实现。
 *   通过写入特定寄存器复位 WiFi 芯片。
 *
 * 使用场景:
 *   - 当 USB 通信出现严重错误时调用
 *   - 需要重新初始化 WiFi 芯片时调用
 *   - 由 sbus_ops 结构体中的 reset 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *
 * 返回值:
 *   0: 成功
 *
 **************************************************************************************************************/
static int atbm_usb_reset(struct sbus_priv *self)
{
	atbm_uint32 regdata = 1;
	wifi_printk(WIFI_IF," %s\n",__FUNCTION__);
	/* 写入复位寄存器 */
	atbm_usb_hw_write_port(self,0x16100074,&regdata,4);
	return 0;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_align_size
 *
 * 功能描述:
 *   计算对齐后的数据大小。这是 sbus_ops.align_size 的实现。
 *   USB 传输通常不需要特殊对齐，直接返回原始大小。
 *
 * 使用场景:
 *   - 在进行 USB 数据传输前，计算对齐后的传输大小
 *   - 由 sbus_ops 结构体中的 align_size 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *   @size: 原始数据大小（字节）
 *
 * 返回值:
 *   对齐后的数据大小（USB 不需要特殊对齐，返回原始大小）
 *
 **************************************************************************************************************/
static atbm_uint32 atbm_usb_align_size(struct sbus_priv *self, atbm_uint32 size)
{
	atbm_size_t aligned = size;
	return aligned;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_set_block_size
 *
 * 功能描述:
 *   设置块大小。这是 sbus_ops.set_block_size 的实现。
 *   USB 传输不需要设置块大小，直接返回 0。
 *
 * 使用场景:
 *   - 由 sbus_ops 结构体中的 set_block_size 指针引用
 *
 * 参数说明:
 *   @self: sbus_priv 结构体指针
 *   @type: 类型（未使用）
 *   @size: 块大小（未使用）
 *
 * 返回值:
 *   0: 成功
 *
 **************************************************************************************************************/
int atbm_usb_set_block_size(struct sbus_priv *self, int type, atbm_uint32 size)
{
	return 0;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_pm
 *
 * 功能描述:
 *   USB 电源管理函数。这是 sbus_ops.power_mgmt 的实现。
 *   用于控制 USB 设备的自动挂起功能。
 *
 * 使用场景:
 *   - 在进行 USB 传输前禁用自动挂起
 *   - 在完成 USB 传输后恢复自动挂起
 *   - 由 sbus_ops 结构体中的 power_mgmt 指针引用
 *
 * 参数说明:
 *   @self:         sbus_priv 结构体指针
 *   @auto_suspend: 自动挂起标志（ATBM_TRUE: 启用, ATBM_FALSE: 禁用）
 *
 * 返回值:
 *   0: 成功
 *
 **************************************************************************************************************/
int atbm_usb_pm(struct sbus_priv *self, ATBM_BOOL  auto_suspend)
{
	int ret = 0;
	self->auto_suspend  = auto_suspend;

	if(auto_suspend){
	///TODO suspend
	}
	return ret;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_pm_async
 *
 * 功能描述:
 *   USB 异步电源管理函数。与 atbm_usb_pm() 类似，但用于异步操作。
 *
 * 使用场景:
 *   - 异步电源管理操作
 *
 * 参数说明:
 *   @self:         sbus_priv 结构体指针
 *   @auto_suspend: 自动挂起标志
 *
 * 返回值:
 *   0: 成功
 *
 **************************************************************************************************************/
int atbm_usb_pm_async(struct sbus_priv *self, ATBM_BOOL  auto_suspend)
{
	int ret = 0;

	self->auto_suspend  = auto_suspend;

	if(auto_suspend){
		///TODO suspend
	}
	else {
		///TODO suspend
	}
	return ret;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_irq_subscribe
 *
 * 功能描述:
 *   注册中断处理函数。这是 sbus_ops.irq_subscribe 的实现。
 *   USB 接口不使用硬件中断，此函数为空实现。
 *
 * 使用场景:
 *   - 由 sbus_ops 结构体中的 irq_subscribe 指针引用
 *
 * 参数说明:
 *   @self:    sbus_priv 结构体指针
 *   @handler: 中断处理回调函数指针（未使用）
 *   @priv:    私有数据指针（未使用）
 *
 * 返回值:
 *   0: 成功
 *
 * 注意事项:
 *   - USB 使用 URB 完成回调代替硬件中断
 *
 **************************************************************************************************************/
static int atbm_usb_irq_subscribe(struct sbus_priv *self, sbus_irq_handler handler,atbm_void *priv)
{
	int ret = 0;
	return ret;
}
static int atbm_usb_irq_unsubscribe(struct sbus_priv *self)
{
	int ret = 0;
	return ret;
}
static struct dvobj_priv *usb_dvobj_init(struct atbm_usb_interface *usb_intf)
{
	//int	i;
	struct dvobj_priv *pdvobjpriv=ATBM_NULL;
	//struct atbm_usb_device_descriptor 	*pdev_desc;
	//struct atbm_usb_host_config			*phost_conf;
	//struct atbm_usb_config_descriptor		*pconf_desc;
	//struct atbm_usb_host_interface		*phost_iface;
	//struct atbm_usb_interface_descriptor	*piface_desc;
	//struct atbm_usb_host_endpoint		*phost_endp;
	//struct atbm_usb_endpoint_descriptor	*pendp_desc;
//	struct atbm_usb_device				*pusbd;
	
	pdvobjpriv = atbm_kzalloc(sizeof(*pdvobjpriv),ATBM_GFP_KERNEL);
	if (!pdvobjpriv){
		wifi_printk(WIFI_IF, "Can't allocate USB dvobj.");
		goto exit;
	}
	pdvobjpriv->pusbintf = usb_intf ;
	pdvobjpriv->pusbdev = atbm_interface_to_usbdev(usb_intf);
	atbm_usb_set_intfdata(usb_intf, pdvobjpriv);
	
#if 0

	//pdvobjpriv->RtNumInPipes = 0;
	//pdvobjpriv->RtNumOutPipes = 0;
	phost_iface = &usb_intf->altsetting[0];
	piface_desc = &phost_iface->desc;
	pdev_desc = &pusbd->descriptor;
	wifi_printk(WIFI_IF,"\natbm_usb_device_descriptor:\n");
	wifi_printk(WIFI_IF,"bLength=%x\n", pdev_desc->bLength);
	wifi_printk(WIFI_IF,"bDescriptorType=%x\n", pdev_desc->bDescriptorType);
	wifi_printk(WIFI_IF,"bcdUSB=%x\n", pdev_desc->bcdUSB);
	wifi_printk(WIFI_IF,"bDeviceClass=%x\n", pdev_desc->bDeviceClass);
	wifi_printk(WIFI_IF,"bDeviceSubClass=%x\n", pdev_desc->bDeviceSubClass);
	wifi_printk(WIFI_IF,"bDeviceProtocol=%x\n", pdev_desc->bDeviceProtocol);
	wifi_printk(WIFI_IF,"bMaxPacketSize0=%x\n", pdev_desc->bMaxPacketSize0);
	wifi_printk(WIFI_IF,"idVendor=%x\n", pdev_desc->idVendor);
	wifi_printk(WIFI_IF,"idProduct=%x\n", pdev_desc->idProduct);
	wifi_printk(WIFI_IF,"bcdDevice=%x\n", pdev_desc->bcdDevice);
	wifi_printk(WIFI_IF,"iManufacturer=%x\n", pdev_desc->iManufacturer);
	wifi_printk(WIFI_IF,"iProduct=%x\n", pdev_desc->iProduct);
	wifi_printk(WIFI_IF,"iSerialNumber=%x\n", pdev_desc->iSerialNumber);
	wifi_printk(WIFI_IF,"bNumConfigurations=%x\n", pdev_desc->bNumConfigurations);

	phost_conf = pusbd->actconfig;
	pconf_desc = &phost_conf->desc;
	wifi_printk(WIFI_IF,"\natbm_usb_configuration_descriptor:\n");
	wifi_printk(WIFI_IF,"bLength=%x\n", pconf_desc->bLength);
	wifi_printk(WIFI_IF,"bDescriptorType=%x\n", pconf_desc->bDescriptorType);
	wifi_printk(WIFI_IF,"wTotalLength=%x\n", pconf_desc->wTotalLength);
	wifi_printk(WIFI_IF,"bNumInterfaces=%x\n", pconf_desc->bNumInterfaces);
	wifi_printk(WIFI_IF,"bConfigurationValue=%x\n", pconf_desc->bConfigurationValue);
	wifi_printk(WIFI_IF,"iConfiguration=%x\n", pconf_desc->iConfiguration);
	wifi_printk(WIFI_IF,"bmAttributes=%x\n", pconf_desc->bmAttributes);
	wifi_printk(WIFI_IF,"bMaxPower=%x\n", pconf_desc->bMaxPower);

	phost_iface = &usb_intf->altsetting[0];
	wifi_printk(WIFI_IF,"\natbm_usb_interface_descriptor:\n");
	wifi_printk(WIFI_IF,"bLength=%x\n", piface_desc->bLength);
	wifi_printk(WIFI_IF,"bDescriptorType=%x\n", piface_desc->bDescriptorType);
	wifi_printk(WIFI_IF,"bInterfaceNumber=%x\n", piface_desc->bInterfaceNumber);
	wifi_printk(WIFI_IF,"bAlternateSetting=%x\n", piface_desc->bAlternateSetting);
	wifi_printk(WIFI_IF,"bNumEndpoints=%x\n", piface_desc->bNumEndpoints);
	wifi_printk(WIFI_IF,"bInterfaceClass=%x\n", piface_desc->bInterfaceClass);
	wifi_printk(WIFI_IF,"bInterfaceSubClass=%x\n", piface_desc->bInterfaceSubClass);
	wifi_printk(WIFI_IF,"bInterfaceProtocol=%x\n", piface_desc->bInterfaceProtocol);
	wifi_printk(WIFI_IF,"iInterface=%x\n", piface_desc->iInterface);

	//pdvobjpriv->NumInterfaces = pconf_desc->bNumInterfaces;
	//pdvobjpriv->InterfaceNumber = piface_desc->bInterfaceNumber;
	pdvobjpriv->nr_endpoint = piface_desc->bNumEndpoints;


	for (i = 0; i < pdvobjpriv->nr_endpoint; i++)
	{
		phost_endp = phost_iface->endpoint + i;
		if (phost_endp)
		{
			pendp_desc = &phost_endp->desc;

			wifi_printk(WIFI_IF,"\nusb_endpoint_descriptor(%d):\n", i);
			wifi_printk(WIFI_IF,"bLength=%x\n",pendp_desc->bLength);
			wifi_printk(WIFI_IF,"bDescriptorType=%x\n",pendp_desc->bDescriptorType);
			wifi_printk(WIFI_IF,"bEndpointAddress=%x\n",pendp_desc->bEndpointAddress);
			wifi_printk(WIFI_IF,"wMaxPacketSize=%d\n",atbm_le16_to_cpu(pendp_desc->wMaxPacketSize));
			wifi_printk(WIFI_IF,"bInterval=%x\n",pendp_desc->bInterval);

			if (atbm_usb_endpoint_is_bulk_in(pendp_desc))
			{
				wifi_printk(WIFI_IF,"usb_endpoint_is_bulk_in = %x\n",atbm_usb_endpoint_num(pendp_desc));
				pdvobjpriv->ep_in_size=atbm_le16_to_cpu(pendp_desc->wMaxPacketSize);
				pdvobjpriv->ep_in=atbm_usb_endpoint_num(pendp_desc);
			}
			else if (atbm_usb_endpoint_is_bulk_out(pendp_desc))
			{
				wifi_printk(WIFI_IF,"usb_endpoint_is_bulk_out = %x\n",atbm_usb_endpoint_num(pendp_desc));
				pdvobjpriv->ep_out_size=atbm_le16_to_cpu(pendp_desc->wMaxPacketSize);
				pdvobjpriv->ep_out=atbm_usb_endpoint_num(pendp_desc);
			}
			pdvobjpriv->ep_num[i] =atbm_usb_endpoint_num(pendp_desc);
		}
	}
	atbm_usb_get_dev(pusbd);
#endif
	//pdvobjpriv->ep_in = 1;
	//pdvobjpriv->ep_out = 2;
	wifi_printk(WIFI_IF,"nr_endpoint=%d, in_num=%d, out_num=%d\n\n", pdvobjpriv->nr_endpoint, pdvobjpriv->ep_in, pdvobjpriv->ep_out);
exit:
	return pdvobjpriv;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_probe
 *
 * 功能描述:
 *   USB 设备探测函数。当 USB 设备被系统检测到时，由底层 USB 驱动调用此函数。
 *   此函数完成 USB 设备的初始化，包括分配资源、初始化 URB、初始化 HAL 层等。
 *
 * 使用场景:
 *   - 当 WiFi 模块插入或系统启动时，USB 子系统检测到设备后自动调用
 *   - 由 atbm_usb_driver 结构体中的 probe_func 指针引用
 *
 * 参数说明:
 *   @intf: USB 接口结构体指针，包含 USB 设备信息
 *   @id:   USB 设备 ID 结构体指针，用于设备匹配
 *
 * 返回值:
 *   0:  成功
 *   <0: 失败
 *
 * 实现机制:
 *   1. 分配 sbus_priv 结构体
 *   2. 初始化互斥锁和自旋锁
 *   3. 初始化 USB 设备对象（dvobj_priv）
 *   4. 分配 RX/TX URB
 *   5. 分配 USB 控制传输缓冲区（4 字节对齐）
 *   6. 初始化序列号和锁
 *   7. 调用 Atbmwifi_halEntry() 初始化 HAL 层
 *
 * 注意事项:
 *   - 如果初始化失败，需要释放所有已分配的资源
 *   - USB 控制传输缓冲区需要 4 字节对齐
 *
 **************************************************************************************************************/
int atbm_usb_probe(struct atbm_usb_interface *intf,
				   const struct atbm_usb_device_id *id)
{
	struct sbus_priv *self;
	struct dvobj_priv *dvobj;
    struct atbm_usb_device *udev = atbm_interface_to_usbdev(intf);
	int status;

	wifi_printk(WIFI_IF, "Probe called\n");

	/* 步骤 1: 分配 sbus_priv 结构体 */
	self = atbm_kzalloc(sizeof(*self),ATBM_GFP_KERNEL);
	if (!self) {
		wifi_printk(WIFI_DBG_ERROR, "Can't allocate USB sbus_priv.");
		status = -ATBM_ENOMEM;
		goto out;
	}
	
	/* 步骤 2: 初始化互斥锁和自旋锁 */
	////TODO RTOS/////////////
	atbm_os_mutexLockInit(&self->sbus_mutex);
	atbm_spin_lock_init(&self->lock);
	
	/* 步骤 3: 初始化 USB 设备对象 */
	/* 1--- Initialize dvobj_priv */
	dvobj = usb_dvobj_init(intf);
	if (!dvobj){
		wifi_printk(WIFI_DBG_ERROR, "Can't allocate USB dvobj.");
		status = -ATBM_ENOMEM;
		goto free_self;
	}
    dvobj->pusbdev = atbm_usb_get_dev(udev);
	wifi_printk(WIFI_ALWAYS,"pusbdev =%p",(void *)dvobj->pusbdev);
    dvobj->pusbintf = atbm_usb_get_intf(intf);
	dvobj->self =self;
	self->drvobj=dvobj;
	
	/* 步骤 4: 分配 RX URB */
	/*2---alloc rx_urb*/
	dvobj->suspend_skb = atbm_dev_alloc_skb(RX_BUFFER_SIZE);
	ATBM_BUG_ON(dvobj->suspend_skb == ATBM_NULL);
	//atbm_skb_reserve(self->drvobj->suspend_skb, 64);
	dvobj->suspend_skb_len = 0;
	status = atbm_usb_urb_malloc(self,self->rx_desc,RX_DESC_NUM,RX_BUFFER_SIZE);
	if (status != 0){
		wifi_printk(WIFI_DBG_ERROR, "Can't allocate rx_urb.");
		status = -ATBM_ENOMEM;
		goto free_obj;
	}
	atbm_memset(dvobj->rx_urb_map,0,sizeof(dvobj->rx_urb_map));
	
	/* 步骤 5: 分配 TX URB */
	/*3---alloc tx_urb*/
	status = atbm_usb_urb_malloc(self,self->tx_desc,TX_DESC_NUM,TX_BUFFER_SIZE);
	if (status){
		wifi_printk(WIFI_DBG_ERROR, "Can't allocate tx_urb.");
		status = -ATBM_ENOMEM;
		goto free_rx_urb;
	}

	atbm_memset(dvobj->tx_urb_map,0,sizeof(dvobj->tx_urb_map));
	
	/* 步骤 6: 分配 USB 控制传输缓冲区（4 字节对齐） */
	/*5---alloc rx data buffer*/
	self->usb_data = atbm_kzalloc(ATBM_USB_EP0_MAX_SIZE+16,ATBM_GFP_KERNEL);
	if (!self->usb_data){
		status = -ATBM_ENOMEM;
		goto free_tx_urb;
	}
	//self->rx_skb = NULL;
	/* 确保缓冲区 4 字节对齐 */
	self->usb_req_data = (atbm_uint8 *)ATBM_ALIGN((unsigned long)self->usb_data,4);

	/* 步骤 7: 初始化序列号和锁 */
	self->tx_seqnum = 0;
	self->rx_seqnum = 0;
	self->drvobj->tx_test_seq_need =0;
	self->drvobj->tx_test_hwseq_need =0;
	//self->tx_callback_handler = NULL;
	//self->rx_callback_handler = NULL;
	atbm_atomic_xchg(&self->tx_lock, 0);
	atbm_atomic_xchg(&self->rx_lock, 0);

	/* 步骤 8: 初始化挂起状态 */
	//usb auto-suspend init
	self->suspend=0;	
	self->auto_suspend=0;	
/////////////////////////////////////////////////////////////////////////////How to do Rtos
	//self->drvobj->pusbdev->autosuspend_disabled = 0;//autosuspend disabled by the user
	//dvobj->pusbdev->do_remote_wakeup=1;
	//dvobj->pusbintf->needs_remote_wakeup = 1;
	////////USB Device suspend interface////////////
	//device_init_wakeup(&dvobj->pusbintf->dev,1);
	//pm_runtime_set_autosuspend_delay(&dvobj->pusbdev->dev,15000);
	//atbm_INIT_WORK(&dvobj->usbSuspendWork,putUsbSuspend);
	////////////////////////////////////////////////////
	
	/* 步骤 9: 调用 HAL 层入口函数 */
	//Entry atbmwifi common wifi
	status = Atbmwifi_halEntry(self);
	if (status !=0 ){
		/* 初始化失败，释放所有已分配的资源 */
		wifi_printk(WIFI_DBG_ERROR,"<ERROR> %s %d\n",__FUNCTION__,__LINE__);
		atbm_kfree(self->usb_data);
		goto free_tx_urb;
	}
	goto out;
free_tx_urb:
	atbm_usb_urb_free(self,self->tx_desc,TX_DESC_NUM);
free_rx_urb:
	atbm_usb_urb_free(self,self->rx_desc,RX_DESC_NUM);
	if(self->drvobj->suspend_skb)
	{
		atbm_dev_kfree_skb(self->drvobj->suspend_skb);
		self->drvobj->suspend_skb_len = 0;
		self->drvobj->suspend_skb = ATBM_NULL;
	}
	if(dvobj->pusbdev)
		atbm_usb_put_dev(dvobj->pusbdev);
free_obj:
	atbm_usb_set_intfdata(intf, ATBM_NULL);
	atbm_kfree(dvobj);
free_self:
	atbm_kfree(self);
out:
	return status;
}
extern struct atbmwifi_common g_hw_prv;
extern atbm_void atbm_unregister_wpa_event(atbm_void);
//extern atbm_void  atbmwifi_netstack_deinit(atbm_void);

//extern atbm_void atbm_unregister_eloop(atbm_void);

/**************************************************************************************************************
 * 函数名: atbm_usb_disconnect
 *
 * 功能描述:
 *   USB 设备断开函数。当 USB 设备被移除或系统关闭时，由底层 USB 驱动调用此函数。
 *   此函数完成 USB 设备的清理工作，包括释放资源、取消 URB 等。
 *
 * 使用场景:
 *   - 当 WiFi 模块被移除时自动调用
 *   - 系统关闭时调用
 *   - 由 atbm_usb_driver 结构体中的 discon_func 指针引用
 *
 * 参数说明:
 *   @intf: USB 接口结构体指针
 *
 * 实现机制:
 *   1. 获取设备对象
 *   2. 释放 WiFi 核心资源
 *   3. 设置挂起状态，停止数据传输
 *   4. 释放 RX/TX URB
 *   5. 释放挂起 SKB
 *   6. 释放互斥锁
 *   7. 释放 USB 设备引用
 *   8. 清除接口数据
 *   9. 释放内存
 *
 **************************************************************************************************************/
atbm_void atbm_usb_disconnect(struct atbm_usb_interface *intf)
{
	struct dvobj_priv *dvobj = atbm_usb_get_intfdata(intf);
	struct sbus_priv *self  = ATBM_NULL;
	struct atbm_usb_device *pdev=ATBM_NULL;

	wifi_printk(WIFI_ALWAYS,"atbm_usb_disconnect \n");
	
	/* 步骤 1: 获取设备对象 */
	if (dvobj) {
		self  = dvobj->self;
		pdev = dvobj->pusbdev;
		
		/* 步骤 2: 释放 WiFi 核心资源 */
		if (self->core) {
			atbm_core_release(self->core);
			self->core = ATBM_NULL;
		}
		
		/* 步骤 3: 设置挂起状态，停止数据传输 */
		self->suspend=1;
		
		/* 步骤 4: 释放 RX/TX URB */
		atbm_usb_urb_free(self,self->rx_desc,RX_DESC_NUM);
		atbm_usb_urb_free(self,self->tx_desc,TX_DESC_NUM);
		
		/* 步骤 5: 释放挂起 SKB */
		if(self->drvobj->suspend_skb)
		{
			atbm_dev_kfree_skb(self->drvobj->suspend_skb);
			self->drvobj->suspend_skb = ATBM_NULL;
			self->drvobj->suspend_skb_len = 0;
		}
		
		/* 步骤 6: 释放互斥锁 */
		atbm_os_DeleteMutex(&self->sbus_mutex);
		
		/* 步骤 7: 释放 USB 设备引用 */
		if(pdev)
		{   
		    ATBM_BUG_ON((pdev!=atbm_interface_to_usbdev(intf)));
			wifi_printk(WIFI_DBG_ERROR,"we have get dev,so put it in the end\n");
			atbm_usb_put_dev(pdev);
		}
		
		/* 步骤 8: 清除接口数据 */
		atbm_usb_set_intfdata(intf, ATBM_NULL);
		
		/* 步骤 9: 释放内存 */
		atbm_kfree(self->usb_data);
		atbm_kfree(self);
		atbm_kfree(dvobj);	
		wifi_printk(WIFI_IF,"atbm_usb_disconnect---->oK\n");
	}
}
	
int __atbm_usb_suspend(struct sbus_priv *self)
{
	wifi_printk(WIFI_ALWAYS,"***********func=%s,line=%d\n",__func__,__LINE__);
	self->suspend=1;
	return 0;
}

int __atbm_usb_resume(struct sbus_priv *self)
{
	wifi_printk(WIFI_ALWAYS, "===----===start resume state\n");
	self->suspend=0;
	atbm_usb_memcpy_fromio(self,0,NULL,RX_BUFFER_SIZE);
	return 0;
}

/**************************************************************************************************************
 * 全局变量: atbm_usb_sbus_ops
 *
 * 功能描述:
 *   USB 总线操作结构体实例。包含所有 USB 总线操作函数的指针，
 *   由 HAL 层通过 hw_priv->sbus_ops 访问。
 *
 **************************************************************************************************************/
struct sbus_ops atbm_usb_sbus_ops;

/**************************************************************************************************************
 * 函数名: atbm_usb_init
 *
 * 功能描述:
 *   USB 驱动初始化函数。初始化 sbus_ops 结构体，设置所有 USB 操作函数指针，
 *   然后注册 USB 驱动到系统。
 *
 * 使用场景:
 *   - 由 atbm_usb_module_init() 调用
 *   - 在驱动加载时执行
 *
 * 返回值:
 *   0:  成功
 *   <0: 失败
 *
 * 实现机制:
 *   1. 初始化 sbus_ops 结构体的所有函数指针
 *   2. 打印驱动版本信息
 *   3. 注册 USB 驱动到系统
 *
 **************************************************************************************************************/
static int  atbm_usb_init(atbm_void)
{
	{
	/* 初始化数据读写接口 */
	atbm_usb_sbus_ops.sbus_memcpy_fromio	= atbm_usb_memcpy_fromio;
	atbm_usb_sbus_ops.sbus_memcpy_toio	= atbm_usb_memcpy_toio;
	atbm_usb_sbus_ops.sbus_read_sync		= atbm_usb_hw_read_port;
	atbm_usb_sbus_ops.sbus_write_sync	= atbm_usb_hw_write_port;
	atbm_usb_sbus_ops.sbus_write_async	= atbm_usb_memcpy_toio_async;
	
	/* 初始化锁定接口 */
	atbm_usb_sbus_ops.lock				= atbm_usb_lock;
	atbm_usb_sbus_ops.unlock				= atbm_usb_unlock;
	
	/* 初始化其他接口 */
	atbm_usb_sbus_ops.reset				= atbm_usb_reset;
	atbm_usb_sbus_ops.align_size			= atbm_usb_align_size;
	atbm_usb_sbus_ops.power_mgmt			= atbm_usb_pm;
	atbm_usb_sbus_ops.set_block_size		= atbm_usb_set_block_size;
	//atbm_usb_sbus_ops.wtd_wakeup			= atbm_wtd_wakeup;
	#ifdef ATBM_USB_RESET
	atbm_usb_sbus_ops.usb_reset			= atbm_usb_reset;
	#else	
	//atbm_usb_sbus_ops.usb_reset			= NULL;
	#endif
	atbm_usb_sbus_ops.bootloader_debug_config = atbm_usb_debug_config;
	atbm_usb_sbus_ops.lmac_start			=atbm_lmac_start;
	
	/* 初始化中断管理接口 */
	atbm_usb_sbus_ops.irq_unsubscribe	= atbm_usb_irq_unsubscribe;
	atbm_usb_sbus_ops.irq_subscribe	= atbm_usb_irq_subscribe;
	};

	/* 打印驱动版本信息 */
	driver_build_info();
	wifi_printk(WIFI_IF, "atbm_usb_register\n");

	/* 注册 USB 驱动到系统 */
	return atbm_usb_register_init();
}

/**************************************************************************************************************
 * 函数名: atbm_usb_exit
 *
 * 功能描述:
 *   USB 驱动退出函数。从系统注销 USB 驱动。
 *
 * 使用场景:
 *   - 由 atbm_usb_module_exit() 调用
 *   - 在驱动卸载时执行
 *
 **************************************************************************************************************/
static atbm_void  atbm_usb_exit(atbm_void)
{
	/* 从系统注销 USB 驱动 */
	atbm_usb_register_deinit();
	wifi_printk(WIFI_IF,"atbm_usb_exit:usb_deregister\n");
}

/**************************************************************************************************************
 * 函数名: atbm_usb_module_init
 *
 * 功能描述:
 *   USB 模块初始化入口函数。这是 USB 驱动的主入口点，
 *   完成固件初始化和 USB 驱动初始化。
 *
 * 使用场景:
 *   - 在系统启动时由应用层调用
 *   - 作为 WiFi 驱动的入口函数
 *
 * 实现机制:
 *   1. 初始化固件数据（将固件加载到内存）
 *   2. 调用 atbm_usb_init() 初始化 USB 驱动
 *
 * 调用流程:
 *   atbm_usb_module_init()
 *       ├── atbm_init_firmware()       // 初始化固件数据
 *       └── atbm_usb_init()            // USB 驱动初始化
 *           ├── 初始化 sbus_ops        // 设置操作函数指针
 *           └── atbm_usb_register_init() // 注册驱动
 *               └── atbm_usb_probe()   // 设备探测（自动调用）
 *                   └── Atbmwifi_halEntry() // HAL 层入口
 *
 **************************************************************************************************************/
atbm_void atbm_usb_module_init(atbm_void)
{
	wifi_printk(WIFI_IF, "atbm_usb_module_init\n");
	/* 步骤 1: 初始化固件数据 */
	atbm_init_firmware();
	wifi_printk(WIFI_ALWAYS,"[Wifi] Enter %s \n", __func__);
	/* 步骤 2: USB 驱动初始化 */
	atbm_usb_init();
	return ;
}

/**************************************************************************************************************
 * 函数名: atbm_usb_module_exit
 *
 * 功能描述:
 *   USB 模块退出函数。完成 USB 驱动的清理工作，
 *   包括注销驱动和释放固件资源。
 *
 * 使用场景:
 *   - 在系统关闭时调用
 *   - 在需要卸载 WiFi 驱动时调用
 *
 * 实现机制:
 *   1. 调用 atbm_usb_exit() 注销 USB 驱动
 *   2. 释放固件资源
 *
 **************************************************************************************************************/
atbm_void atbm_usb_module_exit(atbm_void)
{
	wifi_printk(WIFI_IF,"atbm_usb_module_exit\n");
	/* 步骤 1: 注销 USB 驱动 */
	atbm_usb_exit();
	/* 步骤 2: 释放固件资源 */
	atbm_release_firmware();
	return ;
}


