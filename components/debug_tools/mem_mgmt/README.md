# 内存统计（mem_mgmt）

[English](README.en.md) | 中文

`mem_mgmt` 按注册模块记录每一次分配和释放，可在运行时查看单个业务模块的当前占用和峰值。它与 `time_stats` 相互独立，可以单独启用。

## 目录结构

```text
mem_mgmt/
├── include/mem_mgmt.h   公共 API
├── src/mem_mgmt.c       实现
└── examples/            独立演示应用
```

## API

| 函数 | 说明 |
| --- | --- |
| `im_mem_mgmt_init()` | 清空模块列表。启动时调用一次。 |
| `im_mem_module_register(name)` | 注册模块，返回模块 ID（失败返回 0）。相同名称返回相同 ID。 |
| `im_mem_mgmt_malloc(id, stage, size)` | 分配按缓存行对齐的缓冲区并计入统计。 |
| `im_mem_mgmt_free(id, ptr)` | 释放已计入统计的缓冲区。 |
| `im_get_mem_module_list()` | 返回模块列表头，用于生成报告。 |
| `im_mem_module_exists(name)` | 模块存在时返回 0，不存在时返回 1。 |
| `im_mem_mgmt_print_all()` | 打印所有已注册模块的标准报告。 |
| `im_mem_mgmt_print_module(name)` | 打印单个模块；成功返回 0，未知模块返回 -1。 |

打印函数使用 `printf`，遍历列表时不加锁，因此请在受统计模块不会释放最后一个块时请求报告（例如在调试控制台命令中调用）。报告字段包括 `current_used`、`total_allocations`、`total_frees`、`total_allocated`，以及存活块的 `first_block` 列表；如需自定义格式，可通过 `im_get_mem_module_list()` 获取原始值。

## 行为说明

- `module_name` 和 `stage` **按指针保存**，不会复制。请传入字符串字面量或静态缓冲区，不要传栈上缓冲区。
- 模块记录会在其**最后一个块**释放时一起释放。如果模块需要在整个运行期间保持可见，请始终保留一个小块（示例中称为 `keepalive`），否则之后使用旧 ID 调用 `im_mem_mgmt_malloc()` 会返回 `module id invalid`。
- 使用不匹配的模块 ID 调用 `im_mem_mgmt_free()` 仍会释放指针，但不会更新模块计数，看起来会像内存泄漏。
- `im_get_mem_module_list()` 在返回前释放锁，因此不要在其他任务可能释放最后一个块时遍历该列表。
- 当前不会累加 `total_freed`；释放字节数可用 `total_allocated - current_used` 计算。

## 示例

```text
tools/imde/bin/imde use-defconfig components/debug_tools/mem_mgmt/examples/defconfigs/mem_mgmt_sample_defconfig

tools/imde/bin/imde -D SDK_APP_DIR=components/debug_tools/mem_mgmt/examples configure

tools/imde/bin/imde build
```

示例依次分配五个逐渐增大的缓冲区，调用 `im_mem_mgmt_print_all()`，然后释放。报告先给出全局汇总，再为每个模块输出一个块（使用普通 `printf`，大小单位为 KB）：

```text
==================Global Memory Statistics===================
Total modules: 1
Total system used: 15 KB | Total system allocated: 15 KB
Total allocations: 5 | Total frees: 0

==============Module Memory Statistics Summary===============
module: mem_mgmt
Total allocated: 15 KB | Current used: 15 KB
Allocation count: 5 | Free count: 0
-------------------------------------------------------------
Name         Addr          Size(KB)     Status
-------------------------------------------------------------
sample-buffer 0x80032680     5           Allocated
sample-buffer 0x800315C0     4           Allocated
sample-buffer 0x80030900     3           Allocated
sample-buffer 0x80030040     2           Allocated
sample-buffer 0x8002FB80     1           Allocated
-------------------------------------------------------------
```

报告在释放缓冲区之前打印，因为模块记录会随最后一个块一起消失。

## Shell 命令（可选）

`mem_mgmt` 命令随模块一起构建：`CONFIG_DEBUG_TOOLS_MEM_MGMT` 会在 Kconfig 中选择 `CONFIG_MIDDLEWARE_SHELL`。SDK 在 shell 初始化期间调用 `im_shell_cmd_mem_mgmt_register()`，应用不需要再次注册。

| 命令 | 操作 |
| --- | --- |
| `mem_mgmt` | 打印所有已注册模块 |
| `mem_mgmt <module>` | 打印单个模块 |
| `mem_mgmt help` | 打印用法 |

不要在 `im_shell_custom_commands_register()` 中再次注册该命令：shell 会以 `IM_ERR_BUSY` 拒绝重复名称，导致整个 shell 初始化失败。
