# SDK C++17 支持

[English](README.en.md) | 中文

在板卡的 defconfig 或 SDK 的 `.config` 中加入：

```text
CONFIG_THIRD_PARTY_CPP17=y
```

也可以在 `menuconfig` 的 **Third Party → Enable C++17 support** 中开启。选项默认关闭。开启后重新运行 `imde configure` 和 `imde build`，并在应用或组件的 CMake 中把 `.cpp` 文件加入对应的目标。原有 `.c` 文件继续按 C 编译。C 和 C++ 共用的函数声明请加 `extern "C"` 保护。

## 准备第三方库

开启 C++17 后，`imde configure` 会按当前固件的指令集和 ABI，从所用的 G32S10 工具链准备对应的 `libstdc++.a`，并从 `code/third_party/cpp17/runtime/` 链接。库文件按 ABI 和文件内容存放，后续配置会复用相同的文件。这些文件不提交到 Git。C++ 头文件仍由同一个工具链提供。

也可以在 SDK 根目录手动准备。需要 CMake 3.20 或更新版本，以及 G32S10 交叉工具链。缺少这些工具时，先按 SDK 的环境搭建流程运行 `imde doctor`；也可以用 `imde setup-toolchain` 单独安装工具链。

Linux：

```bash
bash code/third_party/cpp17/get_cpp17_lib.sh
```

Windows PowerShell 5.1 或 PowerShell 7：

```powershell
& .\code\third_party\cpp17\get_cpp17_lib.ps1
```

两个脚本使用同一份 CMake 逻辑，优先使用 SDK 安装的 CMake，也可以使用 `PATH` 中的 CMake。手动准备会处理 V0、V1 软浮点和 V1 硬浮点三个版本；自动配置只准备当前固件需要的版本。使用外部工具链时，运行脚本前将环境变量 `RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT` 指向该工具链的根目录。

## 运行限制

C 标准库沿用 SDK 自带的 newlib。请关闭 `CONFIG_OS_FREERTOS_USE_HEAP4`，以便 `new` 和标准库容器使用 newlib 的堆。正常固件启动会在调用应用之前执行全局构造函数；此时调度器尚未启动，构造函数不应等待其他任务或依赖应用服务。如果应用通过 `SDK_V1_INIT_SOURCE` 替换了 SDK 启动流程，请包含 `im_cpp17_runtime.h`，并在基础硬件和堆初始化完成后、执行应用代码前调用一次 `imde_cpp17_init()`。

固件禁用 C++ 异常；如果标准库遇到本应抛出异常的错误，固件会调用 `abort()`。现有工具链的 C++ 库没有线程后端，SDK 也不为 C++ 提供线程局部存储。请使用 SDK 的 OS 接口创建线程和同步，并避免多个任务并发首次初始化同一个函数内静态对象。固件不执行进程退出流程，不能依赖全局对象的析构函数来释放资源。V0 使用 nano newlib；建议使用 SDK 日志替代 `iostream`，并留意 SRAM 镜像大小。

## G32S103 EVB 上板测试

上板示例和它的 defconfig 放在独立的 `test` 仓库，构建时把 `SDK_APP_DIR` 指向 `test/g32s10/third_party/cpp17/example`。同步 `test` 仓库后，参照[示例说明](../../../test/g32s10/third_party/cpp17/example/README.md)构建和烧录。
