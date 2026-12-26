# SWT Bluetooth SDK and Demo Complete Guide

English | [中文](README.md)
This delivery package provides the Bluetooth SDK, application examples, and test procedures. The SDK and application are deployed as follows:

```text
bt_demo/                                     Complete delivery root
├── swtbt_sdk/                             SDK: static library, public headers, CMake config, interface docs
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
├── bt_demo/                                 Application: Host task, shell, and business demos
│   ├── app/
│   ├── cmake/
│   ├── docs/
│   ├── tools/
│   ├── CMakeLists.txt
│   └── build.sh
└── bin/                                     Prebuilt demo firmware
    └── rtos-with-spl_xxxx_xx_xx_xx_xx_xx.bin
```

The application uses the sibling directory `../swtbt_sdk` by default and gets the static library and headers through `BTstack::SDK`; it does not depend on the original stack or driver source directory.

`bin/` holds prebuilt demo firmware and is included in the complete delivery package; the application-only package does not contain these firmware files.

## Build and integration

#### Complete g32s10m_wifi demo build

If the current directory is the FreeRTOS root, the application path is `vendor/bt_demo/bt_demo`, and the SDK path is `vendor/bt_demo/swtbt_sdk`, use the commands below directly.

In `vendor/vendor.c`:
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
    swtbt_stack_app_start();          /* create and start Host task */
#endif
}

```

Run from the FreeRTOS root:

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

#### Build issue

If this is an SDK metadata build issue, restore the complete companion files:
```
sdk_export_parent="$(mktemp -d "$PWD/objs/swtbt_sdk_export.XXXXXX")"

python3 vendor/bt/scripts/pack_btstack_sdk.py \
  --sdk-root "$PWD/objs/swtbt_sdk_install" \
  --output "$sdk_export_parent/swtbt_sdk"

cp -a "$sdk_export_parent/swtbt_sdk/." vendor/bt_demo/swtbt_sdk/
```

### Build the application

Run from the extracted outer `bt_demo/` directory. The `/path/to/...` placeholders must be replaced with actual toolchain, FreeRTOS, and BSP paths; `-S bt_demo` points to the inner application directory:

```sh
cmake -S bt_demo -B /path/to/demo_build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/customer-toolchain.cmake \
  -DRTOS_TOPDIR=/path/to/customer-freertos \
  -DBTSTACK_PLATFORM_INCLUDE_DIRS="/path/to/rtos/include;/path/to/bsp/include"
cmake --build /path/to/demo_build --target btstack_skw_app --parallel 8
```

The generated application library `libbtstack_skw_app.a` must be linked into firmware together with `swtbt_sdk/lib/libbtstack_swt.a` and platform libraries. The platform provides FreeRTOS/OS, SDIO BSP, libc, and shell; file logging also requires the corresponding storage interface. After shell is available, call `swtbt_stack_shell_register_all()` to register commands, and start the Host through the `swtbt_stack_app_start` command or `swtbt_stack_app_start()`.

Pass `-DBTSTACK_SDK_ROOT=/path/to/swtbt_sdk` when the SDK is moved. Use a fresh build directory for the first standalone build.

- [Original project integration and maintenance](bt_demo/docs/07_原工程接入与维护说明.md)
- [Shell commands and complete test flow](bt_demo/docs/06_Shell命令使用说明.md)
- [SDK deployment and build](swtbt_sdk/docs/01_部署与构建.md)
- [Stack interface and application development](swtbt_sdk/docs/02_协议栈接口与应用开发.md)
- [SDK API list](swtbt_sdk/docs/04_API清单.md)
- [Application build and test steps](bt_demo/README.md)
- [Demo interface reference](bt_demo/docs/05_Demo接口参考.md)

## Test and packaging

The application includes scan, Classic pairing/connection, A2DP Source, AVRCP, and GATT examples. Speaker testing uses `swtbt_stack_audio connect <addr>`; after ready, manually run `swtbt_stack_a2dp play`; disconnect with `swtbt_stack_audio disconnect`.

Run the following from any working directory to generate a complete delivery archive containing the SDK and application plus a SHA256 file:

```sh
python /path/to/bt_demo/bt_demo/tools/pack_bundle.py \
  --archive /path/to/output/bt_demo.tar.gz
```

When only application source is needed, run `tools/pack_demo.py` inside the application. Files in the SDK are checked against `SHA256SUMS`; when redelivering the SDK, update its library, headers, metadata, and checksum list together.
