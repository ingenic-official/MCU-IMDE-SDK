# JPEG_INFO 与 pic_store 组件

[English](README.en.md) | 中文

本目录提供两个可选的 JPEG 目标组件：

- `jpeg_info`：将 IMJI 元数据写入 JPEG 的 APP15 段。
- `pic_store`：支持异步保存 JPEG、同步保存 JPEG/NV12，并提供按日期和小时查询、删除和计数 API。

## 日期和时间约定

`pic_store` 依赖调用方提供时间。应用需要在每个 `im_pic_store_task_t` 中填写拍摄时间：`datetime.date` 使用 `YYYYMMDD` 格式，`datetime.hour` 范围为 `0..23`。异步保存时，该字段会随任务一起复制，因此必须填写帧实际拍摄的时间，而不是写入磁盘的时间。`im_pic_store_rebuild_count()` 同样使用调用方提供的日期和时间。

## 构建

组件组由 `CONFIG_JPEG_INFO` 总开关启用；`CONFIG_JPEG_INFO_PROTO`（默认开启）和 `CONFIG_PIC_STORE` 分别选择对应库。`pic_store` 依赖 FreeRTOS 和 DFS；两个目标均已为当前 V1 SDK 注册。示例源码和测试 JPG 位于 `examples/`，测试文件为 `examples/jpeg_info_test.jpg`。

## 运行示例

启用 `CONFIG_JPEG_INFO_BUILD_EXAMPLES` 后，组件聚合器会把 `components/jpeg_info/examples` 作为应用入口。两个示例源文件都会参与编译，由 `main.c` 调用其中一个：

- `examples/jpeg_info_proto_example.c` 中的 `jpeg_info_proto_example()`：从 SD 卡读取 `jpeg_info_test.jpg`，将 JPEG 信息作为 APP15 段插入，并把带标注的 JPEG 写回卡中 `<mount>/jpeg_info_out.jpg`。
- `examples/pic_store_example.c` 中的 `pic_store_example()`：读取 `jpeg_info_test.jpg`，通过 `im_pic_store` 保存，文件最终位于 `<mount>/im_pic_store/example/<YYYYMMDD>/<HH>/jpeg/<bucket>/pic_NNN.jpg`。

`main.c` 默认调用 `jpeg_info_proto_example()`；如果要运行存储示例，将其改为调用 `pic_store_example()`。

```text
imde use-defconfig components/jpeg_info/examples/defconfigs/jpeg_info_defconfig
imde configure
imde build
```

`jpeg_info_defconfig` 基于 `BOARD_G32S107_EVB`（S107 EVB，microSD 位于 MSC1），`CONFIG_SPL_BIN_FILE` 指向 EVB 的 SPL `code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin`。移植到其他板卡时，需要同时替换板型和 SPL，否则镜像无法启动。`BOARD_G32S107_SK_FULL_8910` 上的 microSD 也连接在 MSC1，可按同样方式使用。应用入口 `examples/main.c` 会注册 MSC1 microSD 卡并等待 DFS 挂载。将 `examples/jpeg_info_test.jpg`（640x480）复制到卡根目录并命名为 `jpeg_info_test.jpg`。

示例使用 microSD 挂载点 `/mscblk1p0` 和 MSC 控制器 1；两者在示例源码中写死，如果板卡连线不同，需要修改源码。`CONFIG_IMVF_BUILD_EXAMPLES` 与 `CONFIG_JPEG_INFO_BUILD_EXAMPLES` 互斥。

公共头文件位于 `include/`，实现位于 `src/`。
