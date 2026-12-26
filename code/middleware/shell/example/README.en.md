# Shell Middleware Example

English | [中文](README.md)

This in-tree application demonstrates the public `im_shell_*` API and the
custom command hook. The SDK startup code (`main/core_v1/init.c`) initializes
and starts the shell before the application runs; this example only registers
two extra commands through the strong `im_shell_custom_commands_register()`
override of the weak hook in `im_shell_cmd.c`:

- `example_hello [name]` - print a greeting.
- `example_add <left> <right>` - add two integer values.

The commands appear together with the built-in commands (`help`, `history`,
`echo`, `devmem`) on the console shell.

## Build

Run from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/shell/example/shell_example_defconfig
# Confirm the target board and Console/UART routing for the connected hardware.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/shell/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` selects this example's `main/main.c`; platform startup remains in
`main/core_v1/init.c`. The example defconfig keeps the console on UART1 at
750000 bps on the FPGA `image10` board and sets `CONFIG_CPM_ENABLE_STUB=y`, so
the clock/power HAL never touches CPM/AON registers that are absent on the FPGA
images; without the stub the startup code hangs before the console is brought
up and no log is printed. Use `menuconfig` to change the board, the console
routing or baud rate, or to enable more shell commands.

## Use The Same Hook In Your Application

When the shell middleware is already enabled for your application, define your
own strong `im_shell_custom_commands_register()` and register the command
descriptors there. `code/examples/middleware/shell_custom_command_example.c`
shows the same pattern as a single drop-in file.

## Return To The Default Application

The build directory caches `SDK_APP_DIR`. Clear it before returning to the
normal application:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
