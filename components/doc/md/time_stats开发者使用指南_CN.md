# time_stats 开发者使用指南（中文）

统计每个模块每个阶段的执行次数、最小/最大/平均耗时、fps 和阈值占比

| 文档信息 | time_stats 开发者使用指南 |
| --- | --- |
| 文档作者 | xfu |
| 编写日期 | 2026-11 |

## 1. 组件说明

time_stats 按"模块 + 阶段"两级统计耗时。业务在要测量的代码前后调用 im_time_stats_start() / im_time_stats_end()，组件累计：

| 统计项 | 含义 |
| --- | --- |
| 次数 Counts | 这个阶段被计时的次数 |
| 最小/最大/平均耗时 | 单次耗时（内部按纳秒累计，打印时换算成毫秒） |
| fps | 模块开始统计至今，该阶段平均每秒执行多少次 |
| 阈值占比 | 设了阈值才统计：低于低阈值、介于两个阈值之间、高于高阈值的样本各占多少 |
| 总耗时 | 该阶段累计耗时（纳秒） |

统计区是一张静态定长表（12 个模块 × 每模块 8 个阶段），没有动态分配，不会失败也不会产生碎片。与 mem_mgmt 相互独立，可以只开这一个。

## 2. 快速接入

```c
im_time_stats_init()                                  启动时一次
        |
        v
idx = im_time_stats_register_module("biz")            模块下标，-1 = 失败
        |
        v
id = im_time_stats_add_stage(idx, "work")             阶段句柄(composite id)，0 = 失败
        |
        v
im_time_stats_set_stage_thresholds(id, 1.0f, 4.0f)    可选：单位毫秒
        |
        v
im_time_stats_start(id) -> 业务代码 -> im_time_stats_end(id)
```

最小可运行代码：

```c
#include "time_statistics.h"

static int      s_idx;
static uint32_t s_id_work;

void biz_time_init(void)
{
    im_time_stats_init();                          /* 启动时一次 */

    s_idx = im_time_stats_register_module("biz");
    if (s_idx < 0) {
        return;                                    /* 模块槽位已满 */
    }

    s_id_work = im_time_stats_add_stage((uint16_t)s_idx, "work");
    /* s_id_work = (模块下标+1)*1000 + 1，第一个模块的第一个阶段是 1001 */

    im_time_stats_set_stage_thresholds(s_id_work, 1.0f, 4.0f);   /* 毫秒 */
}

void biz_on_frame(void)
{
    im_time_stats_start(s_id_work);
    do_work();
    im_time_stats_end(s_id_work);                  /* end 时累加统计 */
}
```

## 3. 公共 API

| API | 作用 | 返回值 |
| --- | --- | --- |
| im_time_stats_init() | 清空整表，启动时调用一次 | void |
| im_time_stats_register_module(name) | 注册模块，名字被拷贝 | 模块下标，-1 = 失败 |
| im_time_stats_add_stage(idx, name) | 添加阶段，名字被拷贝 | 阶段句柄，0 = 失败 |
| im_time_stats_set_stage_thresholds(id, low, high) | 设置阈值（毫秒） | void |
| im_time_stats_start(id) / end(id) | 开始 / 结束一次计时 | void |
| im_time_stats_clean_module_count(name) | 清计数，保留注册和阈值 | void |
| im_time_stats_unregister_module(idx) | 注销模块 | 0 = 成功，-1 = 失败 |
| im_time_stats_module_exists(name) | 模块是否已注册 | 1 = 是，0 = 否 |
| im_time_stats_print_all() | 打印全部模块，标准报告格式 | void |
| im_time_stats_print_module(name) | 按名字打印单个模块 | 0 = 成功，-1 = 未注册 |

### 3.1 阈值

```c
void im_time_stats_set_stage_thresholds(uint32_t composite_id,
                                        float low, float high);   /* 单位：毫秒 */
```

| 条件 | 行为 |
| --- | --- |
| low > 0 且 high > low | 生效，之后每次 end() 都会累计三个占比计数 |
| low <= 0 或 high <= low | 拒绝并打印日志，占比计数保持 0 |
| 不设置 | 只统计次数和最值/平均值，打印时不显示占比列 |

> 阈值只是"分类统计"的基准，不影响计时本身；设成业务预期即可，例如单帧 1~4 ms 就把阈值设成 1 和 4。

## 4. 打印统计

组件提供两个打印接口，输出格式（printf 直出，无日志前缀）：

```c
void im_time_stats_print_all(void);                       /* 所有已注册模块 */
int  im_time_stats_print_module(const char *module_name); /* 指定模块，0=成功 -1=未注册 */
```

用法：

```c
im_time_stats_print_all();                 /* 全部模块 */
im_time_stats_print_module("face_rec");    /* 单个模块 */
```

示例里就是这么调用的。输出如下：

```c
======================================== Time Statistics Summary ========================================
Module: time_stats
            Counts     Min(ms)      Max(ms)      Avg(ms)      fps
init        --------------------------------------------------------------------------------------------
            5          0.01         0.01         0.01         925.00
            Counts     Min(ms)      Max(ms)      Avg(ms)      fps     <1ms(%)    1-4ms(%)    >4ms(%)
work        --------------------------------------------------------------------------------------------
            5          0.52         1.61         1.07         925.00  40.0        60.0          0.0
            Counts     Min(ms)      Max(ms)      Avg(ms)      fps
clean       --------------------------------------------------------------------------------------------
            5          0.01         0.01         0.01         925.00
=========================================================================================================
```

怎么读：

| 列 | 含义 |
| --- | --- |
| Counts | 这段时间里该阶段被计时的次数 |
| Min / Max / Avg(ms) | 单次耗时，单位毫秒 |
| fps | 模块开始统计至今，该阶段平均每秒执行多少次；样本太少时这个值意义不大 |
| <1ms(%) | 耗时低于低阈值的样本占比 |
| 1-4ms(%) | 耗时介于两个阈值之间的样本占比 |
| >4ms(%) | 耗时高于高阈值的样本占比 |

> 只有设过阈值的阶段才打印后三列；示例里只有 work 设了 1 ms / 4 ms，所以 init 和 clean 没有占比。数值随运行环境变化，上表为典型值。

## 5. 编译与运行

```c
tools/imde/bin/imde use-defconfig components/debug_tools/time_stats/examples/defconfigs/time_stats_sample_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=components/debug_tools/time_stats/examples configure --fresh
tools/imde/bin/imde build
```

示例注册一个模块、三个阶段（init / work / clean），各跑 5 轮；work 阶段人为延时 500 + 250×轮次 微秒，阈值设为 1 ms / 4 ms，运行完打印上面那张表。

## 6. Shell 命令（可选）

开启 `CONFIG_DEBUG_TOOLS_TIME_STATS` 时会自动选中 shell 中间件（`CONFIG_MIDDLEWARE_SHELL`），命令随组件一起编译；SDK 在 shell 初始化时自动注册，应用不需要写注册代码：

| 命令 | 动作 |
| --- | --- |
| `time_stats` | 打印所有模块 |
| `time_stats <module>` | 打印指定模块 |
| `time_stats clean <module>` | 清空该模块的计数 |
| `time_stats help` | 打印用法 |

未开启 `CONFIG_DEBUG_TOOLS_TIME_STATS` 时，命令代码不参与编译，固件零开销。

> 不要在应用里重复调用 `im_shell_cmd_time_stats_register()`：同名命令会被拒绝（`IM_ERR_BUSY`），导致整个 shell 初始化失败。

## 7. 注意事项

| 事项 | 说明 |
| --- | --- |
| 同一阶段不能并发计时 | start 会覆盖起始时间；多线程各自用独立阶段 |
| 名字长度 | 模块名、阶段名各 16 字节（含结尾 0），注册时被拷贝 |
| 容量 | 12 个模块 × 每模块 8 个阶段，超出返回失败 |
| 计数溢出 | total_count 是 32 位；长期运行时定期 clean_module_count() |
| start/end 必须成对 | 漏调 end 则该次计时被静默丢弃 |
| clean 与 unregister | clean 只清计数保留注册；unregister 释放整个槽位 |
