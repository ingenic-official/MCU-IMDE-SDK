# minih264e 在新 SDK 中的用法

此移植来自 `minih264_unroll_all_final` 交付包。`minih264e` 将 8 位 I420 画面编码为 H.264 Annex B 裸码流。它和 `x264` 是两套独立的编码器；解码使用 `tinyh264` 等解码器。

在 G32S10 V1 的 Kconfig 中启用 `CONFIG_THIRD_PARTY_MINIH264E=y`，应用依赖组件 `tp_minih264e`，包含 `minih264e.h`。用 `H264E_sizeof()` 查询持久区、临时区大小，按示例分配对齐的缓冲区，再调用 `H264E_init()` 和 `H264E_encode()`。输出指针借用临时区，应在下一次编码前消费。AIE128 自检和能力标志由库共享，请串行调用编码器接口。

精简配置集中在 `minih264e.h` 开头，默认关闭 SVC、多线程和时域降噪。CMake 将该头文件作为 C 源文件独立编译一次，仅为这次编译定义 `MINIH264_IMPLEMENTATION`；应用包含头文件时不要定义此宏。若覆盖功能宏，编码库和调用方须使用相同配置。库内断言由组件私有的 `MINIH264_DISABLE_ASSERT=1` 关闭。

`CONFIG_THIRD_PARTY_MINIH264E_AIE128` 默认关闭；当 `CONFIG_ENABLE_AIE=y`、`CONFIG_AIE_VECTOR_BITS=128` 且 `CONFIG_SAVE_AIE_CONTEXT=y` 时，可显式开启 AIE128 加速。它直接使用 SDK 工具链的 `riscv_aie.h` 和 V1 的 `arch_enable_ingenic_aie_vector()`；不启用时只编译纯 C 内核。随附示例配置已显式开启该选项。移植保留交付源码里的 AIE 自检和运行时能力判断，没有打开旧版诊断计时或 CPU 提频。

## SD 卡编码示例

示例配置与源码一起存放在 `code/third_party/minih264e/example/` 下。以下命令会把工程 `.config` 切换到该独立示例配置：

```sh
python3 tools/imde/imde.py use-defconfig code/third_party/minih264e/example/minih264e_example_defconfig
python3 tools/imde/imde.py --no-preset -B build/minih264e-example \
  -D SDK_APP_DIR=code/third_party/minih264e/example configure
python3 tools/imde/imde.py --no-preset -B build/minih264e-example build
```

`--no-preset` 让配置和编译都使用 `-B` 指定的目录。固件产物位于 `build/minih264e-example/artifacts/spl_with_zero.bin`。

库本身不依赖具体开发板。示例配置中的 BSP、内存大小和 SPL 是硬件相关设置，使用其他硬件时应按实际情况选择。SD 卡示例要求所选 BSP 提供 `board_msc_register_devices()`，并在示例源码中将 `SD_MOUNT` 设置为对应设备的分区挂载点；默认值为 `/mscblk1p0`。

将 `ui_vga_90f.yuv`（640×480、90 帧、紧密排列 I420）放到 FAT SD 卡第一分区根目录，插卡后再启动板子。示例启动 SD 控制器后自动运行，检查挂载点并尝试打开输入文件一次；失败时打印错误并退出。示例逐帧读取，使用 GOP 30、固定 QP 30，写入 `/mscblk1p0/minih264_ui_vga_90f_ip.h264`，并在 UART0 控制台（115200）打印总耗时与纯编码帧率。再次启动会覆盖该输出文件。

交付包的原始 VGA 输入对应参考码流 `validation/90f.h264`，大小 651544 字节，SHA-256 为 `fb305e94c728b5d4cb04e5727c3647aad8cf3e99c6d74bb1ad0aa5069ddd29ae`。用同一份输入上板时可以比较这个哈希，并在串口确认自检结果。不同的输入素材不会得到相同哈希。
