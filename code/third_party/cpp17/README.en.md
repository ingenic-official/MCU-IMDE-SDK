# C++17 Support in the SDK

English | [中文](README.md)

Add the following setting to the board's defconfig or the SDK's `.config`:

```text
CONFIG_THIRD_PARTY_CPP17=y
```

You can also enable it in `menuconfig` under **Third Party → Enable C++17 support**. The option is off by default. After enabling it, add your `.cpp` files to the appropriate target in your application or component's CMake configuration, then run `imde configure` and `imde build`. Existing `.c` files still compile as C. In headers shared by C and C++, guard shared function declarations with `extern "C"` when compiling as C++.

## Prepare the C++ standard library

When C++17 is enabled, `imde configure` copies the `libstdc++.a` that matches the firmware's instruction set and ABI from the selected G32S10 toolchain. The firmware links against this copy in `code/third_party/cpp17/runtime/`. The SDK caches archives by toolchain library variant and file content so later builds can reuse them. These files are not tracked in Git. The same toolchain provides the C++ headers.

You can also prepare the libraries manually from the SDK root. This requires CMake 3.20 or later and the G32S10 cross toolchain. If either is missing, run `imde doctor` as part of SDK setup. To install just the toolchain, run `imde setup-toolchain`.

Linux:

```bash
bash code/third_party/cpp17/get_cpp17_lib.sh
```

Windows PowerShell 5.1 or 7:

```powershell
& .\code\third_party\cpp17\get_cpp17_lib.ps1
```

Both scripts use the same CMake logic. They look for the CMake installed by the SDK first, then fall back to `PATH`. The manual scripts prepare all three variants (V0, V1 with a soft-float ABI, and V1 with a hard-float ABI). Automatic configuration prepares only the variants the current firmware needs. If you use an external toolchain, set `RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT` to its root directory before running either script.

## Runtime limitations

The SDK uses its bundled newlib as the C standard library. Disable `CONFIG_OS_FREERTOS_USE_HEAP4` so that `new` and standard library containers can use the newlib heap. The default startup code runs global constructors before entering the application. The scheduler has yet to start, so constructors should avoid waiting for other tasks or relying on application services. If you replace the SDK startup code through `SDK_V1_INIT_SOURCE`, include `im_cpp17_runtime.h` and call `imde_cpp17_init()` once, after basic hardware and heap initialization and before entering the application.

C++ exceptions are disabled. If the standard library encounters an error that would normally throw an exception, the firmware calls `abort()`. The toolchain's C++ library has no threading backend, and the SDK does not provide thread-local storage for C++. Use the SDK's OS APIs for threads and synchronization, and avoid having multiple tasks concurrently initialize the same function-local static object for the first time. The firmware does not run a process exit sequence, so do not rely on global destructors to release resources. V0 uses nano newlib. Prefer SDK logging to `iostream` and watch the SRAM image size.

## Test on the G32S103 EVB

The board example and its defconfig are in the separate `test` repository, which is not included in the public SDK release. After syncing that repository, set `SDK_APP_DIR` to `test/g32s10/third_party/cpp17/example` and follow the [English example guide](../../../test/g32s10/third_party/cpp17/example/README_EN.md) to build and flash the firmware.
