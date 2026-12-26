# BSP 模板

[English](README.en.md) | 中文

本目录是完整的板级 BSP 模板。将其复制到 `code/bsp/<soc>/<board>`，然后将 `BOARD_EXAMPLE`、`bsp_example` 以及板级源文件重命名为具体板卡名称。把复制后的板级 Kconfig 添加到 SoC 板型选择项和 CMake 组件列表中。共享接口保留在 `code/bsp/common`。
