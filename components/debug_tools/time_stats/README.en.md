# Timing statistics (time_stats)

English | [中文](README.md)

`time_stats` records the duration of named stages per module: sample count,
total/min/max time, and how many samples fall below, between or above a pair of
thresholds. It is independent of `mem_mgmt`; either can be enabled alone.

## Layout

```text
time_stats/
├── include/time_statistics.h   public API, structures and limits
├── src/time_statistics.c       implementation
└── examples/                   standalone demo application
```

## Module and stage

A stage is addressed by a composite id returned from `im_time_stats_add_stage()`:

```text
composite_id = (module_index + 1) * 1000 + (stage_index + 1)
```

The first stage of the first module is therefore `1001`.

## API

| Function | Description |
| --- | --- |
| `im_time_stats_init()` | Clear all statistics, including registered modules. Call once at startup. |
| `im_time_stats_register_module(name)` | Register a module, returns its index (-1 on failure). Name is copied. |
| `im_time_stats_add_stage(index, name)` | Add a stage, returns its composite id (0 on failure). |
| `im_time_stats_set_stage_thresholds(id, low, high)` | Set the thresholds of a stage, in milliseconds. |
| `im_time_stats_start(id)` / `im_time_stats_end(id)` | Bracket a stage. |
| `im_time_stats_clean_module_count(name)` | Clear the counters of a module, keep the registration. |
| `im_time_stats_unregister_module(index)` | Release the module slot. |
| `im_time_stats_module_exists(name)` | Returns 1 when registered, 0 otherwise. |
| `im_time_stats_print_all()` | Print every registered module in the standard report layout. |
| `im_time_stats_print_module(name)` | Print one module by name; 0 on success, -1 when unknown. |

The print functions use `printf` and produce the standard report layout
(ms, fps, threshold percentages). They take no lock, so a
concurrent `end()` may change a value between two printed lines. Raw values are
also available in `g_im_time_stats.modules[index]` if you want your own format.

## Thresholds

`low` and `high` are in **milliseconds**. `low` must be greater than 0 and
`high` must be greater than `low`; otherwise the call is rejected with a log
line and the three bucket counters stay zero.

In `im_time_stats_end()` every sample is classified as:

```text
duration < low      -> count_below_low
duration < high     -> count_between
otherwise           -> count_above_high
```

The counters are fixed-size, so the cost does not grow with the sample count.

## Threading

- A stage has its own start-time slot, so different stages can be timed
  concurrently from different tasks.
- Do not time the **same** stage from two tasks at once: the start time is
  overwritten and the resulting durations are meaningless. Give each task its
  own stage when measuring concurrent work.
- `im_time_stats_start()` does not take the internal lock; the case above is the
  only unsafe one.

## Example

```text
tools/imde/bin/imde use-defconfig components/debug_tools/time_stats/examples/defconfigs/time_stats_sample_defconfig

tools/imde/bin/imde -D SDK_APP_DIR=components/debug_tools/time_stats/examples configure

tools/imde/bin/imde build
```

The example times three stages (init / work / clean) for five rounds, sets the
thresholds of the work stage to 1 ms and 4 ms, and prints the report in the same
layout of the standard report (durations in ms,
threshold buckets as percentages, plus fps):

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

(Values depend on the run.) The example calls `im_time_stats_print_module()`;
the report is written with `printf`, like the old shell command, so it has no
log prefix and the columns stay aligned. Only the work stage sets thresholds,
so the other two report no bucket columns.

## Shell command (optional)

The `time_stats` command is built together with the module: `CONFIG_DEBUG_TOOLS_TIME_STATS`
selects `CONFIG_MIDDLEWARE_SHELL` in Kconfig. The SDK calls `im_shell_cmd_time_stats_register()` during shell
initialisation, so nothing has to be registered from the application.

Commands:

| Command | Action |
| --- | --- |
| `time_stats` | print every registered module |
| `time_stats <module>` | print one module |
| `time_stats clean <module>` | clear the counters of one module |
| `time_stats help` | print usage |

Do not register the command a second time from
`im_shell_custom_commands_register()`: the shell rejects a duplicate name with
`IM_ERR_BUSY` and the whole shell initialisation fails.

## Limits

- 12 modules, 8 stages per module.
- Module and stage names are 16 bytes including the terminator.
- `total_count` is a 32-bit counter; clear the module periodically when a stage
  may exceed 4.29 billion samples.
