# MicroPython 应用

[English](README.en.md) | 中文

G32S107 EVB 的 MicroPython 演示，运行在一个 96 KiB 栈的 FreeRTOS 任务中。启用 `CONFIG_APPLICATION_MICROPYTHON`；随附配置为 `components/imvf/examples/defconfigs/imvf_micropython_defconfig`。

启动时默认运行驻留脚本管理器。业务脚本通过下述 C API 或 `mp` 命令控制。启动时不会自动运行 Camera/GPIO 自检。

按上述配置准备后，在 SDK 根目录构建：

```sh
imde -D SDK_APP_DIR=app configure
imde build
```

等效 CMake 命令：

```sh
cmake -S . -B build -DSDK_APP_DIR=app
cmake --build build
```

默认 CMake 预设选择 `SDK_APP_DIR=app`，因此 VS Code 的 IMDE Build 和 FullClean & Build 在删除构建缓存后仍保留应用。启用 `CONFIG_APPLICATION_MICROPYTHON` 需要应用目录；缺少选择时配置会停止，而不是生成使用空 SDK main 入口的固件。不使用预设的直接 CMake 命令仍须按上面传入 `-DSDK_APP_DIR=app`。显式 `SDK_APP_DIR` 会覆盖预设。

共享 `app/main.c` 调用 `im_launcher()`；当启用 `CONFIG_APPLICATION_MICROPYTHON` 且关闭图形启动（`CONFIG_APPLICATION_LAUNCHER`）时，启动 `app_micropython()`。共享板级初始化先执行；MicroPython 专用平台设置在其任务中运行。启动后应看到 `micropython: script=` 及所选脚本路径。

## MicroPython 源码包

官方 MicroPython 1.28.0 源码与 SDK Git 仓库分开交付。交付包为：

```text
micropython-1.28.0.zip
```

使用前通过随附 SHA256 文件校验：

```sh
sha256sum -c micropython-1.28.0.zip.sha256
```

包中必须包含一个顶层 `micropython/` 目录。手动恢复源码到组件目录：

```sh
python3 components/micropython/get_micropython_lib.py \
  --package /path/to/micropython-1.28.0.zip
```

脚本会检查包校验和、解压到临时目录，并在安装源码树前验证 MicroPython 版本和所需构建文件。已有有效源码会复用且不访问网络；已有无效源码会报告且绝不覆盖。解压后的官方源码目录被 `components/micropython/.gitignore` 忽略，而 G32S10 移植和准备脚本仍由 Git 管理。

## 脚本选择

应用始终启动 `supervisor.py`。使用 `mp start/stop/replace/status` 管理业务脚本，无需重新编译固件。业务脚本必须定义 `async run(ctx)`，如 `res/dynamic/example.py` 所示。

`res/micropython` 下的 GPIO/I2C/Camera 演示保持为独立硬件参考，不会自动启动或作为托管任务。GPIO 脚本在请求 PB07 前会释放 BSP 的 BOOT_SEL1 占用。

## 部署

CMake 使用共享 `data_image` 目标注册脚本，将其复制到 `build/data_image/micropython`。脚本与固件 BIN 分离。动态启动会检查 `/fs/micropython/dynamic/supervisor.py`，然后检查 `/data` 下对应路径；启动日志会打印所选入口。请遵循板卡现有分区和挂载配置，不要从镜像文件名推断挂载点。

按照共享[应用构建指南](../README.md)进行配置和构建。应用构建会自动打包 `build/artifacts/data.yaffs2`。手动打包收集的脚本时，在 SDK 根目录运行：

```sh
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

使用现有烧录配置烧录固件和 `build/artifacts/data.yaffs2`。修改捆绑脚本后请重新构建镜像；应用构建在正常构建过程中会执行此操作。额外业务文件可通过板卡现有文件传输机制部署，并使用 `mp replace` 加载。

## 动态脚本

`CONFIG_APPLICATION_MICROPYTHON` 会自动选择 asyncio。一个驻留 VM 最多管理四个协作任务，请求队列深度为 8。管理器只运行一次，不自动重启 VM。

使用启动日志中打印的根路径。例如：

```text
mp status
mp start demo /fs/micropython/dynamic/example.py
mp replace demo /fs/micropython/dynamic/example_v2.py
mp stop demo
```

只能加载所选动态目录中的直接 `.py` 文件。文件必须非空，且不大于 `CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE`（默认 64 KiB）。应用 ID 包含 1-31 个字母、数字、下划线或连字符。加载前请写完并关闭每个文件；每个版本使用新文件名，以保持运行脚本源码稳定。

随附的 `res/dynamic/example.py` 演示 `async run(ctx)`。顶层代码只保留导入、常量和定义；在 `run` 中获取资源。初始化后调用 `ctx.ready()`，并用 `ctx.on_exit(callback)` 注册同步、有界的清理函数。清理按逆序运行，失败时必须抛出异常。异步清理使用 `try/finally`。任务必须定期 `await`、响应取消，并避免不受管理的后台任务。每个任务有自己的全局变量，但共享 VM、GC 堆和公共模块；不支持私有模块热更新和沙箱。

其他 RTOS 任务通过 `mpctl.h` 的 `micropython_app_submit("START", app_id, path, &request_id)` 提交；操作为 `START`、`STOP` 和 `REPLACE`，`STOP` 的路径为 NULL。返回 0 表示已排队。使用有效 `ready` 指针查询 `micropython_app_status(rows, capacity, &ready)`；`state` 为任务状态，`request_id/result` 描述最近一次请求。`SCHEDULED` 表示任务已创建；`RUNNING` 需要 `ctx.ready()`。

REPLACE 会先加载并检查候选脚本，再停止旧任务。加载错误保留旧任务；新任务初始化失败不会恢复旧任务。STOP 等待取消和清理。停止超时和清理失败会保留任务记录并阻止替换。启动和停止阈值为 1000 ms，由 10 ms 管理器循环检查；它们无法中断阻塞代码。停止不存在的任务会成功；替换不存在的任务会启动它。

## IMVF

适配器当前使用 G32S107 EVB + GC0308 相机 0/1，并将 MSC1（`mscblk1p0`）挂载到 `/mmcblk0p0`。随附 defconfig 启用 Camera、I2D 和 scaler。

使用 `import imvf` 和 `imvf.Camera(1)`。处理 API 为 `imvf.i2d(frame, angle)` 和 `imvf.scaler(frame, width, height)`。角度为顺时针 0/90/180/270 度。使用后对每个 Frame 调用 `release()`。处理接受 NV12；宽度必须是 8 的倍数，高度必须是 16 的倍数，旋转后也一样。Scaler 输出高度至少为 32。

`Camera.read_nowait()` 支持协作轮询：返回 `None` 表示 asyncio 等待后重试，返回 Frame 时必须释放。它避免同步等待帧循环，但锁和硬件生命周期调用仍可能暂停 VM。GPIO 引脚由业务和板级配置分配；驻留管理器不会自动释放 PB07 的启动占用。

`camera_pipeline_demo.py` 处理一帧并保存四个 NV12 文件：

| 文件 | 尺寸 | 字节数 |
| --- | --- | --- |
| `cam1_raw_640x480.raw` | 640 x 480 | 460800 |
| `cam1_scaled_320x240.raw` | 320 x 240 | 115200 |
| `cam1_i2d90_480x640.raw` | 480 x 640 | 460800 |
| `cam1_i2d90_scaled_240x320.raw` | 240 x 320 | 115200 |

按各自尺寸查看文件：

```sh
ffplay -f rawvideo -pixel_format nv12 -video_size WIDTHxHEIGHT -i FILE.raw
```

相机采集、90 度旋转、缩放和链式处理已在板端验证。
