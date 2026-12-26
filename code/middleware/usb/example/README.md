# USB Examples

[English](README.en.md) | 中文
本目录提供 USB Host 和 Device 示例程序。程序入口为 [main/main.c](main/main.c)，通过选择一个枚举值启动对应的示例；实现位于 `main/device` 或 `main/host`。

## 选择示例

在 [main/main.c](main/main.c) 中修改 `IM_USB_EXAMPLE_SELECTION`。可选值定义在 [main/im_usb_example.h](main/im_usb_example.h)，例如：

```c
#define IM_USB_EXAMPLE_SELECTION    IM_USB_EXAMPLE_GADGET_CDC_SERIAL
```

一次只能选择一个示例，且必须与启用的 USB 子模块配置匹配。

## 构建

每个示例都有对应的 defconfig，配置文件位于 [defconfigs](defconfigs)。在 SDK 根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/usb/example/defconfigs/<example>_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/usb/example configure
tools/imde/bin/imde build
```

例如构建 UVC SERIAL Device 示例：

```sh
tools/imde/bin/imde use-defconfig code/middleware/usb/example/defconfigs/usb_gadget_serial_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/usb/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 会缓存在构建目录中。切换示例或应用目录后请重新执行 `configure`；恢复默认应用目录时执行：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## 目录文件

| 路径 | 说明 |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | 检查 USB 驱动配置并引入示例源码。 |
| [main/CMakeLists.txt](main/CMakeLists.txt) | 引入 Host/Device 源文件并添加入口文件。 |
| [main/main.c](main/main.c) | 选择并启动一个示例。 |
| [main/im_usb_example.h](main/im_usb_example.h) | 示例枚举及公共入口函数声明。 |
| [main/device](main/device) | USB Device（Gadget）实现。 |
| [main/host](main/host) | USB Host 实现。 |
| [defconfigs](defconfigs) | 各示例对应的 SDK 配置。 |
| [scripts](scripts) | 上位机验证脚本及依赖；AOA 测试见 [scripts/README.md](scripts/README.md)。 |

## 配置要求

根目录 CMakeLists 会检查 `CONFIG_USB_DRIVER`；未启用 USB 驱动时构建会失败。Device、Host 及摄像头、传感器等扩展功能还需要启用对应 defconfig 中的配置项。

## example: eMMC 模拟 U 盘测试

使用 G32S107_FULL BSP 的 MSC1 eMMC。若 BSP 尚未合入，先应用 `g32s107_full_bsp.patch`。在 `main/main.c` 设置 `IM_USB_EXAMPLE_SELECTION`，选择对应 defconfig，按上文构建并烧录。

### 用例一：eMMC 直接读写模拟 U 盘

- 示例：`IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC`
- 配置：`usb_gadget_mass_storage_emmc_example_defconfig`

1. 连接主机并启动，确认识别到 eMMC USB 磁盘。
2. 主机写入文件，再读回比较内容或校验值。
3. 关闭文件、安全弹出并重新连接，确认数据保留且一致。

板端不依赖 DFS，不支持 `emmc_mode` 切换。空盘需先在主机侧分区、格式化，此操作会清除原有数据。

### 用例二：eMMC 在 USB 与 DFS 之间切换

- 示例：`IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC_DFS`
- 配置：`usb_gadget_mass_storage_emmc_dfs_example_defconfig`

使用主机与 DFS 均支持的文件系统（如 FAT32）；样例不自动格式化，启动后默认进入 USB 模式。

1. 主机修改文件后，关闭文件并安全弹出，保持 USB 线连接。串口执行：

   ```text
   emmc_mode dfs
   ls /mscblk1p0
   ```

   确认 DFS 已挂载并能查看主机修改的内容。分区路径以 `eMMC DFS:` 日志为准。

2. 串口修改文件后，关闭本地文件并停止其他任务访问该分区，再执行：

   ```text
   cd /
   emmc_mode usb
   ```

   确认主机重新识别磁盘，并能查看板端修改的内容。

3. 重复切换，比较文件内容或校验值，确认数据一致。

USB 与 DFS 独占访问 eMMC。主机弹出后仍需执行 `emmc_mode dfs`；USB 模式下无法通过串口访问 eMMC 分区。整个切换过程无需拔线。
