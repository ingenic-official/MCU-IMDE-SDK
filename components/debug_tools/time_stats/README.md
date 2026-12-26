# 时间统计（time_stats）

[English](README.en.md) | 中文

`time_stats` 按模块记录命名阶段的耗时：采样数、总耗时/最小/最大耗时，以及低于、介于或高于两个阈值的样本数量。它与 `mem_mgmt` 相互独立，可以单独启用。

## 目录结构

```text
time_stats/
├── include/time_statistics.h   公共 API、结构和限制
├── src/time_statistics.c       实现
└── examples/                   独立演示应用
```

## 模块与阶段

阶段通过 `im_time_stats_add_stage()` 返回的复合 ID 访问：

```text
composite_id = (module_index + 1) * 1000 + (stage_index + 1)
```

因此第一个模块的第一个阶段 ID 为 `1001`。

## API

| 函数 | 说明 |
| --- | --- |
| `im_time_stats_init()` | 清空所有统计，包括已注册模块。启动时调用一次。 |
| `im_time_stats_register_module(name)` | 注册模块，返回模块索引（失败返回 -1）。名称会被复制。 |
| `im_time_stats_add_stage(index, name)` | 添加阶段，返回复合 ID（失败返回 0）。 |
| `im_time_stats_set_stage_thresholds(id, low, high)` | 设置阶段阈值，单位为毫秒。 |
| `im_time_stats_start(id)` / `im_time_stats_end(id)` | 标记阶段的开始和结束。 |
| `im_time_stats_clean_module_count(name)` | 清空模块计数，保留注册信息。 |
| `im_time_stats_unregister_module(index)` | 释放模块槽位。 |
| `im_time_stats_module_exists(name)` | 已注册时返回 1，否则返回 0。 |
| `im_time_stats_print_all()` | 按标准报告布局打印所有已注册模块。 |
| `im_time_stats_print_module(name)` | 按名称打印单个模块；成功返回 0，未知模块返回 -1。 |

打印函数使用 `printf`，输出标准报告布局（ms、fps、阈值百分比）。它们不加锁，因此并发的 `end()` 可能在两行打印之间改变数值。如需自定义格式，也可直接读取 `g_im_time_stats.modules[index]` 中的原始值。

## 阈值

`low` 和 `high` 的单位为**毫秒**。`low` 必须大于 0，且 `high` 必须大于 `low`；否则调用会被拒绝并打印日志，三个分桶计数保持为 0。

在 `im_time_stats_end()` 中，每个样本按以下规则分类：

```text
duration < low      -> count_below_low
duration < high     -> count_between
otherwise           -> count_above_high
```

计数器大小固定，因此开销不会随采样数量增长。

## 线程注意事项

- 每个阶段都有自己的开始时间槽位，因此不同阶段可以从不同任务并发计时。
- 不要从两个任务同时计时**同一个**阶段：开始时间会被覆盖，得到的耗时没有意义。并发测量时应为每个任务分配独立阶段。
- `im_time_stats_start()` 不获取内部锁；上述情况是唯一不安全的用法。

## 示例

```text
tools/imde/bin/imde use-defconfig components/debug_tools/time_stats/examples/defconfigs/time_stats_sample_defconfig

tools/imde/bin/imde -D SDK_APP_DIR=components/debug_tools/time_stats/examples configure

tools/imde/bin/imde build
```

示例对三个阶段（init / work / clean）计时五轮，将 work 阶段的阈值设为 1 ms 和 4 ms，并按标准报告布局打印结果（耗时单位 ms，阈值分桶为百分比，另含 fps）：

```text
======================================== Time Statistics Summary ========================================
Module: time_stats
           Counts     Min(ms)     Max(ms)     Avg(ms)     fps
init       ----------------------------------------------------------------------------------------------
           5          0.01        0.01        0.01        925.00
           Counts     Min(ms)      Max(ms)      Avg(ms)      fps     <1ms(%)    1-4ms(%)    >4ms(%)
work       ----------------------------------------------------------------------------------------------
           5          0.52        1.61        1.07        925.00     40.0        60.0        0.0
           Counts     Min(ms)     Max(ms)     Avg(ms)     fps
clean      ----------------------------------------------------------------------------------------------
           5          0.01        0.01        0.01        925.00
=========================================================================================================
```

（数值取决于实际运行结果。）示例调用 `im_time_stats_print_module()`；报告通过 `printf` 输出，与旧 shell 命令一样不带日志前缀，以保持列对齐。只有 work 阶段设置阈值，因此另外两个阶段不显示分桶列。

## Shell 命令（可选）

`time_stats` 命令随模块一起构建：`CONFIG_DEBUG_TOOLS_TIME_STATS` 会在 Kconfig 中选择 `CONFIG_MIDDLEWARE_SHELL`。SDK 在 shell 初始化期间调用 `im_shell_cmd_time_stats_register()`，应用不需要再次注册。

命令如下：

| 命令 | 操作 |
| --- | --- |
| `time_stats` | 打印所有已注册模块 |
| `time_stats <module>` | 打印单个模块 |
| `time_stats clean <module>` | 清空单个模块的计数 |
| `time_stats help` | 打印用法 |

不要在 `im_shell_custom_commands_register()` 中再次注册该命令：shell 会以 `IM_ERR_BUSY` 拒绝重复名称，导致整个 shell 初始化失败。

## 限制

- 最多 12 个模块，每个模块 8 个阶段。
- 模块名和阶段名各 16 字节，包含结束符。
- `total_count` 是 32 位计数器；当某阶段的采样数可能超过 42.9 亿时，应定期清空模块计数。
