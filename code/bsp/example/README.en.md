# BSP template

English | [中文](README.md)

This directory is a complete board BSP template. Copy it to
`code/bsp/<soc>/<board>`, then rename `BOARD_EXAMPLE`, `bsp_example`, and the
board source files for the concrete board. Add the copied board Kconfig to the
SoC board choice and its CMake component list. Shared interfaces remain in
`code/bsp/common`.
