# Memory accounting (mem_mgmt)

English | [中文](README.md)

`mem_mgmt` records every allocation and free per registered module, so the
current and peak usage of one business module can be inspected at runtime. It
is independent of `time_stats`; either can be enabled alone.

## Layout

```text
mem_mgmt/
├── include/mem_mgmt.h   public API
├── src/mem_mgmt.c       implementation
└── examples/            standalone demo application
```

## API

| Function | Description |
| --- | --- |
| `im_mem_mgmt_init()` | Clear the module list. Call once at startup. |
| `im_mem_module_register(name)` | Register a module, returns its id (0 on failure). Same name returns the same id. |
| `im_mem_mgmt_malloc(id, stage, size)` | Allocate a cache-line aligned buffer and account it. |
| `im_mem_mgmt_free(id, ptr)` | Free an accounted buffer. |
| `im_get_mem_module_list()` | Head of the module list, for reports. |
| `im_mem_module_exists(name)` | Returns 0 when the module exists, 1 when it does not. |
| `im_mem_mgmt_print_all()` | Print the standard report of every registered module. |
| `im_mem_mgmt_print_module(name)` | Print one module; 0 on success, -1 when unknown. |

The print functions use `printf` and walk the lists without taking the lock,
so request a report while the tracked modules are not releasing their last
block (a debug console command is fine). The report fields are `current_used`,
`total_allocations`, `total_frees`, `total_allocated`, and the `first_block`
list of live blocks; raw values stay available through
`im_get_mem_module_list()` if you want your own format.

## Behaviour to know

- `module_name` and `stage` are stored **by pointer**, not copied. Pass a string
  literal or a static buffer, never a stack buffer.
- A module record is released together with its **last block**. If a module must
  stay visible for the whole run, keep one small block allocated (the examples
  call it `keepalive`), otherwise later `im_mem_mgmt_malloc()` calls with the
  old id fail with `module id invalid`.
- `im_mem_mgmt_free()` with a mismatched module id still frees the pointer but
  does not update the module counters, which looks like a leak.
- `im_get_mem_module_list()` releases the lock before returning, so do not walk
  the list while other tasks may free their last block.
- `total_freed` is currently not accumulated; derive freed bytes from
  `total_allocated - current_used`.

## Example

```text
tools/imde/bin/imde use-defconfig components/debug_tools/mem_mgmt/examples/defconfigs/mem_mgmt_sample_defconfig

tools/imde/bin/imde -D SDK_APP_DIR=components/debug_tools/mem_mgmt/examples configure

tools/imde/bin/imde build
```

The example allocates five buffers of increasing size, calls
`im_mem_mgmt_print_all()` and then frees them. The report is a global summary
followed by one block per module (plain `printf`, sizes in KB):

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

The report is printed before the buffers are freed, because the module record
disappears with the last block.

## Shell command (optional)

The `mem_mgmt` command is built together with the module: `CONFIG_DEBUG_TOOLS_MEM_MGMT`
selects `CONFIG_MIDDLEWARE_SHELL` in Kconfig. The SDK calls
`im_shell_cmd_mem_mgmt_register()` during shell initialisation, so nothing has
to be registered from the application.

| Command | Action |
| --- | --- |
| `mem_mgmt` | print every registered module |
| `mem_mgmt <module>` | print one module |
| `mem_mgmt help` | print usage |

Do not register the command a second time from
`im_shell_custom_commands_register()`: the shell rejects a duplicate name with
`IM_ERR_BUSY` and the whole shell initialisation fails.
