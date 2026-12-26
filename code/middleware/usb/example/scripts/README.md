# USB Accessory AOA 测试

[English](README.en.md) | 中文
[返回 USB 示例](../README.md)

`host_accessory_test.py` 用于验证 Android Open Accessory（AOA）gadget 的
控制协议、字符串边界、非法请求处理、bulk 数据通道和重连能力。

## 测试范围

| 项目 | 验证内容 |
| --- | --- |
| AOA 协议 | `GET_PROTOCOL` 返回协议版本 1 |
| 字符串 | 6 条 `SEND_STRING`，包括 256 字节 Serial 边界 |
| 启动 | `START` 和固件 START 回调 |
| 非法请求 | `wValue != 0`、`wIndex >= 6`、长度大于 256 时返回 STALL |
| Bulk 回环 | OUT/IN 逐字节比较 |
| 压测 | 默认 4 轮，每轮 16 MiB |
| 重新协商 | 再次执行完整 AOA 协商和 bulk 回环 |
| 物理重连 | 提示拔插后重新枚举、协商和回环 |

## 固件配置

先按 [USB Examples](../README.md) 的通用方式，将
[main/main.c](../main/main.c) 中的 `IM_USB_EXAMPLE_SELECTION` 设为：

```c
#define IM_USB_EXAMPLE_SELECTION    IM_USB_EXAMPLE_GADGET_ACCESSORY
```

从 SDK 根目录构建：

```sh
tools/imde/bin/imde use-defconfig \
  code/middleware/usb/example/defconfigs/usb_gadget_accessory_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/usb/example configure
tools/imde/bin/imde build
```

烧录产物：

```text
build/artifacts/spl_with_zero.bin
```

固件会将接收到的 bulk 数据原样回传，并在每次 `START` 后打印主机下发的
6 个字符串。

## Windows 环境

安装 PyUSB 和 libusb：

```powershell
py -3 -m pip install pyusb libusb-package
```

设备首次连接时，用 Zadig 将 accessory 的 vendor interface
（class/subclass `0xff/0xff`）绑定到 WinUSB。

## 运行测试

基础测试：

```powershell
cd <SDK根目录>
python .\code\middleware\usb\example\scripts\host_accessory_test.py
```

默认参数已经包含非法请求、256 字节边界和 4 轮、每轮 16 MiB 压测。

长时间压测与物理拔插：

```powershell
python .\code\middleware\usb\example\scripts\host_accessory_test.py `
  --stress-bytes 67108864 `
  --stress-rounds 4 `
  --io-timeout 10000 `
  --reconnect
```

该命令执行 4 轮、每轮 64 MiB，共 256 MiB 压测。`--reconnect` 会在压测结束
后提示拔下并重新插入 USB 设备。

## 参数

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `--vid` | `0x18d1` | USB Vendor ID |
| `--pid` | `0x2d00` | USB Product ID |
| `--bytes` | `65536` | 初始回环字节数 |
| `--stress-bytes` | `16777216` | 每轮压测字节数，0 表示跳过 |
| `--stress-rounds` | `4` | 压测轮数，0 表示跳过 |
| `--io-timeout` | `5000` | USB 传输超时，单位毫秒 |
| `--no-renegotiate` | 未启用 | 跳过二次 AOA 协商 |
| `--skip-invalid` | 未启用 | 跳过非法控制请求检查 |
| `--reconnect` | 未启用 | 启用物理拔插重连测试 |

## 日志判定

非法请求应返回 `Pipe error`，该错误表示控制端点正确执行了 STALL：

```text
SEND_STRING wValue != 0: rejected as expected ([Errno 32] Pipe error)
SEND_STRING wIndex >= 6: rejected as expected ([Errno 32] Pipe error)
SEND_STRING length > 256: rejected as expected ([Errno 32] Pipe error)
```

正常协商应包含：

```text
GET_PROTOCOL -> 01 00
SEND_STRING index=0 ... sent=...
...
SEND_STRING index=5 length=256 sent=256
START sent=0
```

最终应输出：

```text
PASS: AOA GET_PROTOCOL, six SEND_STRING requests, 256-byte string boundary,
START, bulk echo, invalid-request rejection, bulk stress, re-negotiation,
physical reconnect verified
```

物理拔插时还应检查固件串口是否出现断开、重新枚举和重新连接日志：

```text
accessory: bulk link disconnected
USB new device is high-speed
accessory: bulk link connected
```

## 性能说明

测试采用 `4095` 字节同步回环，每个分块执行一次 OUT 写入和一次 IN 读取。
统计值不是 USB High-Speed 最大吞吐，还会受到 Python、PyUSB、主机调度和
往返延迟影响。长时间压测主要判定稳定性、数据完整性和重连能力。
