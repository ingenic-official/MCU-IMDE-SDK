# 独立蓝牙测试 Demo

本目录是完整交付包中的纯应用部分，包含统一音频建链、扫描、Classic 配对、A2DP/AVRCP、GATT 示例和 shell/日志存储应用代码。默认使用旁边 `../swtbt_sdk` 中的配套SDK，也可通过 `BTSTACK_SDK_ROOT` 指定其他位置；SDK 的 `lib/libbtstack_swt.a` 和头文件保持配套使用。

## 运行流程与接口文档

- [原工程接入与维护说明](docs/07_原工程接入与维护说明.md)：g32 平台接入、完整编译及配套 SDK 更新步骤。

- [Shell 命令使用说明](docs/06_Shell命令使用说明.md)：命令总览、参数、扫描、连接、手动播放和完整断开步骤，以及各阶段的完成判断。
- [架构与运行流程](docs/01_架构与运行流程.md)：Host 任务、初始化、请求队列和模块职责。
- [扫描与 Classic 配对](docs/02_扫描与Classic配对.md)：BLE/Classic/交替双模、ACL、安全和故障收尾。
- [A2DP 与 AVRCP](docs/03_A2DP与AVRCP.md)：`swtbt_stack_audio` 统一建链、手动播放、SBC/RTP、按键/音量，以及失败回收。
- [GATT 示例](docs/04_GATT示例.md)：服务/特征、浏览过程和当前线程与资源仲裁限制。
- [Demo 接口参考](docs/05_Demo接口参考.md)：统一音频 C 接口、命令对照、调用线程与返回值契约。

`swtbt_stack_audio_*` 统一建链接口由 Demo 应用库提供，不属于 SDK 的 `libbtstack_swt.a`；接入固件时按接口参考选择调用方式。

## 1. 部署目录

```text
bt_demo/                                     完整交付根
├── swtbt_sdk/                             配套SDK，与纯应用并列
│   ├── lib/
│   │   └── libbtstack_swt.a
│   ├── include/
│   │   ├── btstack/
│   │   │   └── src/                          协议栈头文件，含ble/与classic/
│   │   ├── port/                            启动入口与配套配置
│   │   └── driver/
│   │       └── swtbt_hci.h                  驱动加载 / 日志接口
│   ├── cmake/
│   └── docs/
├── bt_demo/                                 纯应用，即本README所在目录
│   ├── app/
│   ├── cmake/
│   ├── docs/
│   ├── tools/
│   ├── CMakeLists.txt
│   ├── build.sh
│   └── README.md
└── bin/                                     可选：已编译的Demo固件
    └── rtos-with-spl_2026_10_30_19_02_56.bin
```

完整包保留这两个兄弟目录即可使用默认SDK路径。两者也可以分开放置，此时显式设置 `BTSTACK_SDK_ROOT`。纯应用目录不包含SDK、driver或port实现源码，不要将另一份同名底层实现加入应用。

## 2. 编译 Demo

使用 g32 平台时，完整编译步骤见交付根目录的 [g32 Demo 编译说明](../README.md)。

构建目标为 `btstack_skw_app`，生成应用归档 `libbtstack_skw_app.a`。使用与SDK匹配的目标工具链和FreeRTOS/BSP配置。

### 2.1 配置和编译

选择交付根下的内层应用目录。以下 `/path/to/...` 均为占位符，须替换为实际路径：

```sh
cmake -S /path/to/bt_demo/bt_demo -B /path/to/demo_build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/customer-toolchain.cmake \
  -DRTOS_TOPDIR=/path/to/customer-freertos \
  -DBTSTACK_PLATFORM_INCLUDE_DIRS="/path/to/additional/rtos/include;/path/to/additional/bsp/include"
cmake --build /path/to/demo_build --target btstack_skw_app --parallel 8
```

应用默认使用兄弟目录 `../swtbt_sdk`。SDK放在其他位置时，增加 `-DBTSTACK_SDK_ROOT=/path/to/swtbt_sdk`。`RTOS_TOPDIR` 指向目标固件的FreeRTOS根目录，额外平台头路径通过分号分隔的 `BTSTACK_PLATFORM_INCLUDE_DIRS` 补充。

SDK库和头文件路径由 `find_package(BTstackSdk)` 与 `BTstack::SDK` 提供。非CMake工程的头文件搜索目录和链接要求见SDK的 `docs/01_部署与构建.md`。

### 2.2 复用已配置的构建目录

构建目录已经配置好目标工具链后，可使用脚本编译：

```sh
bash /path/to/bt_demo/bt_demo/build.sh \
  --build-dir /path/to/configured-build \
  --sdk-root /path/to/swtbt_sdk
```

脚本沿用构建目录中的目标工具链。SDK选择顺序为显式 `--sdk-root`、构建缓存中的 `BTSTACK_SDK_ROOT`、应用兄弟目录 `../swtbt_sdk`。更换工具链或移动应用源码目录时，请使用新的构建目录重新配置。

### 2.3 接入目标固件

最终固件需要链接应用归档、SDK的 `libbtstack_swt.a` 和平台库。平台提供FreeRTOS/OS、SDIO BSP、libc、shell；启用文件日志时还需提供存储接口。应用编译成功后，按目标平台的固件构建和烧录流程完成测试。

库和头文件应使用配套版本。详细部署要求见SDK的 `docs/01_部署与构建.md`。

### 2.4 打包

从任意工作目录执行，并显式指定输出文件：

```sh
python /path/to/bt_demo/bt_demo/tools/pack_bundle.py --archive /path/to/output/bt_demo.tar.gz
```

完整包包含外层 `bt_demo/` 下的SDK、应用和可选 `bin/` 固件。只需要应用源码时执行：

```sh
python /path/to/bt_demo/bt_demo/tools/pack_demo.py --archive /path/to/output/bt_demo_app.tar.gz
```

纯应用包需另行配套SDK，可通过兄弟目录布局或 `BTSTACK_SDK_ROOT` 指定SDK位置。

## 3. 启动入口

固件在 shell 可用后显式调用 `swtbt_stack_shell_register_all()` 登记命令；仅调用 `swtbt_stack_app_start()` 启动Host不会代替动态shell注册。完成注册后执行：

```text
swtbt_stack_app_start
```

该命令创建 Host task。看到以下启动日志后，仍需等待 Controller 达到 `HCI_STATE_WORKING`：

```text
[swtbt_stack_lib_demo] start: application over prebuilt stack SDK
```

固件也可以按应用入口调用 `swtbt_stack_app_start()`。该入口有已启动保护；重复调用不会创建第二个 Host task，也不是 Host 重启命令。

## 4. 按顺序测试

推荐用 `swtbt_stack_audio` 一次建立音箱所需的 Classic ACL/安全、A2DP 和 AVRCP。用实际音箱的 BR/EDR 地址替换 `<addr>`；先等扫描结束，再发建链命令。

| 步骤 | 命令 | 等待条件 |
| --- | --- | --- |
| 扫描 | `swtbt_stack_scan start classic 10` | 等 finished，再用 `swtbt_stack_scan list` 查看地址 |
| 双模扫描 | `swtbt_stack_scan start dual 15` | 等结束，核对BLE和Classic阶段；配对前确认扫描已停止 |
| 统一建链 | `swtbt_stack_audio connect <addr>` 或 `swtbt_stack_audio pair <addr>` | 两者是别名；等ACL/安全、A2DP open和AVRCP connected全部满足，最终ready |
| 查看进度 | `swtbt_stack_audio status` | 查看会话及Classic/A2DP/AVRCP各层状态和last_status |
| 播放 | `swtbt_stack_a2dp play` | 等 streaming，查 `swtbt_stack_a2dp status` 并确认音箱实际声音 |
| 音量 | `swtbt_stack_avrcp status`，连接后 `swtbt_stack_avrcp volume 40` | 等远端实际音量响应 |
| 暂停/恢复 | `swtbt_stack_a2dp pause`，完成后 `swtbt_stack_a2dp play` | 等 suspended，再恢复streaming |
| 从头播放 | `swtbt_stack_a2dp stop`，完成后 `swtbt_stack_a2dp play` | 等暂停收尾后再播放 |
| 统一收尾 | `swtbt_stack_audio disconnect` | 等会话回到idle；请求已受理不等于各层已释放 |

**统一建链不会自动播放。** 必须等ready后手动输入 `swtbt_stack_a2dp play`，不要把connect和play一同粘贴。pause、stop、音量控制仍用现有A2DP/AVRCP命令。

`connect` 与 `pair` 都会确保所选ACL达到安全等级2，复用已有bond而不删除密钥；不承诺免去音箱配对模式、PIN或passkey交互。需要时仍使用 `swtbt_stack_classic pin <数字>`、`swtbt_stack_classic passkey <6位数字>` 回复，`swtbt_stack_classic bonds` 查看本地缓存。

同peer已完成的ACL或已建立profile可复用；其他peer、扫描占用GAP或单模块手动建链仍在途时会拒绝统一请求。会话期间以 `swtbt_stack_audio` 管理连接生命周期，保留单模块status用于排查；`swtbt_stack_classic connect/pair`、`swtbt_stack_a2dp connect` 等分层入口仍可单独调试，但不要交叉发起两套建链/断开流程。

统一disconnect或任一步失败会收回AVRCP、A2DP和Classic。关闭profile后再断ACL；profile超过2秒仍未释放时会先断ACL协助回收。45秒仍未确认清理完成则进入fault，不会假报已断开；此时可再次执行 `swtbt_stack_audio disconnect` 重试回收，仍无完成事件时需恢复Host/Controller至OFF。只有各层均idle且SDP查询已就绪才允许新会话。完整流程见音频文档。

`hci_log status` 查看可选捕获状态；需要文件日志时按平台文档准备存储。

GATT Server/Client 示例尚未统一到共享 Host 请求队列和 GAP owner，不能与扫描、Classic 或音频同时测试。其实际能力和限制见 GATT 文档，不把特征发现等同于已实现读写/订阅业务。

## 5. 常见问题

| 现象 | 检查 |
| --- | --- |
| 找不到 SDK package 或库 | `BTSTACK_SDK_ROOT` 是否指向完整SDK根目录 |
| RTOS/BSP头文件找不到 | 工具链、`RTOS_TOPDIR` 和额外平台include路径是否正确 |
| 最终链接缺 FreeRTOS/OS/BSP符号 | 客户固件是否链接了真实平台实现 |
| SDK符号未定义或文件格式不兼容 | SDK库是否正确参与最终链接，工具链/目标ABI是否匹配 |
| shell有启动打印却无法扫描 | 先确认WORKING，检查队列和业务状态日志 |
| A2DP要求安全ACL | 查Classic当前状态；历史配对成功不代表ACL现在仍存在 |
| 统一会话未ready | 查 `swtbt_stack_audio status` 中尚未完成的层；ready还要求AVRCP connected，不提前play |
| GAP busy / stopping / fault | 等真实操作收尾；按流程文档处理，不强行覆盖状态 |

详细协议接口和平台要求查 SDK 的 `docs/02_协议栈接口与应用开发.md` 与 `docs/03_驱动日志与平台适配.md`。
