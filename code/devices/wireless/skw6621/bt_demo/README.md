# SWT 蓝牙 SDK 与 Demo 完整说明

本交付包提供蓝牙SDK、应用示例和测试流程。SDK与应用按以下目录部署：

```text
bt_demo/                                     完整交付根目录
├── swtbt_sdk/                             SDK：静态库、公开头文件、CMake配置、接口文档
│   ├── lib/
│   │   └── libbtstack_swt.a
│   ├── include/
│   │   ├── btstack/
│   │   │   └── src/
│   │   ├── port/
│   │   └── driver/
│   │       └── swtbt_hci.h
│   ├── cmake/
│   └── docs/
├── bt_demo/                                 应用：Host任务、shell和各业务Demo
│   ├── app/
│   ├── cmake/
│   ├── docs/
│   ├── tools/
│   ├── CMakeLists.txt
│   └── build.sh
└── bin/                                     已编译的Demo固件
    └── rtos-with-spl_xxxx_xx_xx_xx_xx_xx.bin
```

应用默认使用兄弟目录 `../swtbt_sdk`，通过 `BTstack::SDK` 获取静态库和头文件，不依赖原协议栈或驱动源码目录。

`bin/` 用于放置已编译的Demo固件，完整交付打包时一并包含；纯应用包不包含这些固件。

## 编译和接入

#### g32s10m_wifi demo 完整编译

如果当前目录是 FreeRTOS 根目录，应用路径为 `vendor/bt_demo/bt_demo`，SDK 路径为 `vendor/bt_demo/swtbt_sdk`，可以直接使用下方指令进行编译。

其中 vendor/vendor.c 
```
#include <stdio.h>

void cmd_iperf_init(void);
void wifi_core_ctrl_test_init(void);

#if defined(CONFIG_BT_BTSTACK) && defined(CONFIG_BT_BTSTACK_DEMO)
void swtbt_stack_app_start(void);
#endif

void vendor_init(void *arg)
{
    (void)arg;

    printf("vendor init...\n");
    cmd_iperf_init();
    wifi_core_ctrl_test_init();

#if defined(CONFIG_BT_BTSTACK) && defined(CONFIG_BT_BTSTACK_DEMO)
    printf("[SWTBT] ENABLE swtbt_stack!\n");
    swtbt_stack_app_start();          /* 创建并启动 Host 任务 */
#endif
}

```


` FreeRTOS根目录下执行: ` 

```sh
export PATH="$(pwd)/../../tools/toolchains/riscv32-ingenic-g32s10-elf-tools-r1.0.5/bin:$PATH"

make g32s10x_nand_ld_lock_swt_wifi_from_allen_defconfig

cmake -U BTSTACK_DEMO_LIBRARY -S vendor/bt -B objs/vendor/bt \
  -DBTSTACK_USE_LIB_DEMO=ON \
  -DBTSTACK_DEMO_ROOT="$PWD/vendor/bt_demo/bt_demo" \
  -DBTSTACK_SDK_ROOT="$PWD/vendor/bt_demo/swtbt_sdk" \
  -DRTOS_TOPDIR="$PWD"

cmake --build objs/vendor/bt --target btstack_skw_app --parallel 8

make

```

#### 编译问题
若是SDK 元数据编译问题
可恢复完整配套文件
```
sdk_export_parent="$(mktemp -d "$PWD/objs/swtbt_sdk_export.XXXXXX")"

python3 vendor/bt/scripts/pack_btstack_sdk.py \
  --sdk-root "$PWD/objs/swtbt_sdk_install" \
  --output "$sdk_export_parent/swtbt_sdk"

cp -a "$sdk_export_parent/swtbt_sdk/." vendor/bt_demo/swtbt_sdk/
```


### 编译应用

在解包后的外层 `bt_demo/` 目录执行。以下 `/path/to/...` 为占位符，须替换为实际工具链、FreeRTOS 和 BSP 路径；`-S bt_demo` 指向内层应用目录：

```sh
cmake -S bt_demo -B /path/to/demo_build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/customer-toolchain.cmake \
  -DRTOS_TOPDIR=/path/to/customer-freertos \
  -DBTSTACK_PLATFORM_INCLUDE_DIRS="/path/to/rtos/include;/path/to/bsp/include"
cmake --build /path/to/demo_build --target btstack_skw_app --parallel 8
```

生成的应用库 `libbtstack_skw_app.a` 需与 `swtbt_sdk/lib/libbtstack_swt.a` 及平台库一起链接到固件。平台提供FreeRTOS/OS、SDIO BSP、libc和shell；文件日志还需要相应存储接口。在shell可用后调用 `swtbt_stack_shell_register_all()` 注册命令，通过 `swtbt_stack_app_start` 命令或 `swtbt_stack_app_start()` 启动Host。

SDK移到其他位置时传入 `-DBTSTACK_SDK_ROOT=/path/to/swtbt_sdk`。首次独立构建请使用新的构建目录。

- [原工程接入与维护说明](bt_demo/docs/07_原工程接入与维护说明.md)
- [Shell命令与完整测试流程](bt_demo/docs/06_Shell命令使用说明.md)
- [SDK部署与构建](swtbt_sdk/docs/01_部署与构建.md)
- [协议栈接口与应用开发](swtbt_sdk/docs/02_协议栈接口与应用开发.md)
- [SDK API清单](swtbt_sdk/docs/04_API清单.md)
- [应用编译与测试步骤](bt_demo/README.md)
- [Demo接口参考](bt_demo/docs/05_Demo接口参考.md)

## 测试与打包

应用包括扫描、Classic配对连接、A2DP Source、AVRCP和GATT示例。音箱测试使用 `swtbt_stack_audio connect <addr>`，等待ready后手动执行 `swtbt_stack_a2dp play`；断开使用 `swtbt_stack_audio disconnect`。

从任意工作目录执行以下命令，生成包含SDK和应用的完整交付压缩包及SHA256校验文件：

```sh
python /path/to/bt_demo/bt_demo/tools/pack_bundle.py \
  --archive /path/to/output/bt_demo.tar.gz
```

只需应用源码时可运行应用内的 `tools/pack_demo.py`。SDK内文件与 `SHA256SUMS` 配套校验，重新交付SDK时须同时更新其库、头文件、元数据和校验清单。
