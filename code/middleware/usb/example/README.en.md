# USB Examples

English | [中文](README.md)
This directory provides USB Host and Device example programs. The entry point is [main/main.c](main/main.c), which starts the selected example through an enum value; implementations live in `main/device` or `main/host`.

## Select an example

Change `IM_USB_EXAMPLE_SELECTION` in [main/main.c](main/main.c). Values are defined in [main/im_usb_example.h](main/im_usb_example.h), for example:

```c
#define IM_USB_EXAMPLE_SELECTION    IM_USB_EXAMPLE_GADGET_CDC_SERIAL
```

Only one example can be selected at a time, and it must match the enabled USB submodule configuration.

## Build

Each example has a matching defconfig under [defconfigs](defconfigs). Run from the SDK root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/usb/example/defconfigs/<example>_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/usb/example configure
tools/imde/bin/imde build
```

For example, build the UVC SERIAL Device example:

```sh
tools/imde/bin/imde use-defconfig code/middleware/usb/example/defconfigs/usb_gadget_serial_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/usb/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` is cached in the build directory. Re-run `configure` after switching examples or application directories; to restore the default application directory:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## Directory files

| Path | Description |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | Checks USB driver configuration and includes example sources. |
| [main/CMakeLists.txt](main/CMakeLists.txt) | Includes Host/Device sources and adds the entry file. |
| [main/main.c](main/main.c) | Selects and starts one example. |
| [main/im_usb_example.h](main/im_usb_example.h) | Example enum and common entry declarations. |
| [main/device](main/device) | USB Device (Gadget) implementations. |
| [main/host](main/host) | USB Host implementations. |
| [defconfigs](defconfigs) | SDK configurations for each example. |
| [scripts](scripts) | Host-side validation scripts and dependencies; see [scripts/README.md](scripts/README.md) for AOA tests. |

## Configuration requirements

The root `CMakeLists.txt` checks `CONFIG_USB_DRIVER`; the build fails when the USB driver is disabled. Device, Host, camera, sensor, and other extended functions also require the corresponding options in their defconfigs.

## Example: eMMC as a USB flash drive

Uses MSC1 eMMC from the G32S107_FULL BSP. If the BSP has not yet been merged, apply `g32s107_full_bsp.patch` first. Set `IM_USB_EXAMPLE_SELECTION` in `main/main.c`, select the corresponding defconfig, and build and flash as above.

### Case 1: direct eMMC read/write as a USB flash drive

- Example: `IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC`
- Config: `usb_gadget_mass_storage_emmc_example_defconfig`

1. Connect the host and boot; confirm that the eMMC USB disk is enumerated.
2. Write a file from the host, read it back, and compare content or checksum.
3. Close the file, safely eject, and reconnect; confirm the data is retained and consistent.

The board side does not depend on DFS and does not support `emmc_mode` switching. An empty disk must first be partitioned and formatted on the host; this erases existing data.

### Case 2: switch eMMC between USB and DFS

- Example: `IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC_DFS`
- Config: `usb_gadget_mass_storage_emmc_dfs_example_defconfig`

Use a filesystem supported by both host and DFS (for example FAT32); the example does not format automatically and starts in USB mode.

1. After modifying files from the host, close them and safely eject while keeping the USB cable connected. On the serial console run:

   ```text
   emmc_mode dfs
   ls /mscblk1p0
   ```

   Confirm that DFS is mounted and the host modifications are visible. The partition path follows the `eMMC DFS:` log.

2. After modifying files from the serial console, close local files and stop other tasks accessing the partition, then run:

   ```text
   cd /
   emmc_mode usb
   ```

   Confirm that the host re-enumerates the disk and can see the board-side modifications.

3. Repeat switching and compare file content or checksums to confirm consistency.

USB and DFS have exclusive access to eMMC. After host ejection, `emmc_mode dfs` is still required; in USB mode, the eMMC partition is not accessible from the serial console. The cable does not need to be unplugged during switching.
