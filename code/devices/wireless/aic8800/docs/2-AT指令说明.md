#### 指令说明

**aicwifi** 驱动添加了基础的功能指令，指令格式为 **iwpriv[cmd] [argv1] [argv2] ...** 参数都是空格作为间隔
iwpriv是前缀可以根据平台自行修改适配。 

#### 指令列表

*AT 指令后加 [] 为必填参数，加 <> 为可选参数*

1. **iwpriv aicrftest** [argv1] <argv2> ...

   定频测试，参考文档 **3-定频测试说明**

2. **iwpriv stainfo**

   AP 模式下，返回已经连接上的 STA 设备信息

3. **iwpriv mac [argv1] <argv2>**

   通常是主控启动后从flash中读取mac，再传递给 aicwifi 驱动，aicwifi 不涉及mac地址 存储，如果平台没有写入mac，aicwifi 驱动则会使用软件上的默认mac地址

   | 参数                           | 描述                                       |
   | ------------------------------ | ------------------------------------------ |
   | iwpriv mac 0 88 00 33 55 69 aa | 临时修改mac，重新启动ap生效，不会写入flash |
   | iwpriv mac 1                   | 读取当前使用的mac                          |

4. **iwpriv stanum**

   AP 模式下，获取当前连接的 STA 设备数量

5. **iwpriv info**

   查看当前驱动版本

6. **iwpriv fw**

   查看当前固件版本

7. **iwpriv ps [argv1]**

   AP 模式下，设置无连接状态下的休眠等级，一共5个等级，电流功耗详情参考文档 **附录A**

   | 参数        | 描述                   |
   | ----------- | ---------------------- |
   | iwpriv ps 1 | 休眠等级最高，功耗最低 |
   | iwpriv ps 5 | 休眠等级最低，功耗最高 |

8. **iwpriv pp [argv1]**

   设置主控的主频等级

   | 参数                | 描述       |
   | ------------------- | ---------- |
   | iwpriv pp 2/4/6/7/8 | 可配置等级 |

9. **iwpriv temp**

   查看当前芯片温度，DW支持

10. **iwpriv dpd**

    芯片启动会进行一次调制校准，查询校准结果，DW支持

11. **iwpriv sta [argv1] <argv2>**

    | 参数                              | 描述                                                         |
    | --------------------------------- | ------------------------------------------------------------ |
    | iwpriv sta scan                   | 扫描周围ap列表                                               |
    | iwpriv sta conn ssid pass timeout | 连接ap，ssid=连接ap-ssid，pass=连接ap密码，timeout=连接超时时间 |
    | iwpriv sta stop                   | 断开连接的ap                                                 |

12. **iwpriv rssi**

    STA 模式下，获取当前连接的AP信号强度
    
13. **iwpriv shut [argv1]**

    芯片上下电，卸载加载驱动

    | 参数          | 描述                                                       |
    | ------------- | ---------------------------------------------------------- |
    | iwpriv shut 6 | wifi芯片掉电+上电+加载驱动                                 |
    | iwpriv shut 1 | wifi芯片上电+加载驱动                                      |
    | iwpriv shut 5 | wifi芯片掉电+卸载驱动                                      |
    | iwpriv shut 2 | 卸载驱动                                                   |
    | iwpriv shut 4 | 配置自适应模式+wifi芯片掉电+卸载驱动+wifi芯片上电+加载驱动 |
    | iwpriv shut 3 | wifi芯片掉电+卸载驱动+wifi芯片上电+加载驱动                |

14. **iwpriv ap [argv1] [argv2>]**
	ap配置参照 wifi_port.c wifi_ap_cfg
	iwpriv ap band(0:2.4g 1:5g) type(0:20M 1 40M) he(1:ax mode) acs(1:auto channel) channel(manu channel) wpa(0:none 1:wep 2 wpa 3 wpa-wpa2 4 wpa2 5 wpa2-wpa3 6 wpa3) 打开ap
	iwpriv ap stop  关闭ap
	
	sample:iwpriv ap start 1 1 0 1 36 0

15.**iwpriv p2pstart [argv1]...**
	iwpriv p2pstart devname ssid  pw  ：打开p2p
	iwpriv p2pstart   关闭 p2p

16.**iwpriv sta [argv1]...**
	连接ap:iwpriv sta conn ssid pw timout   
	断开ap:iwpriv sta stop
	扫描ap:iwpriv sta scan.

17:**iwpriv iperf start [argv1]...**
	example:iwpriv iperf start -c 192.168.13.20 -i 2   //iperf clieatmode

18:**iwpriv iperf stop**
	
	停止iperf。

	

