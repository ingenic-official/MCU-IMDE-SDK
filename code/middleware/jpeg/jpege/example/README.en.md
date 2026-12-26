# JPEGE MID Example

English | [中文](README.md)

This example runs two focused JPEGE MID cases with one embedded NV12 image:

1. `reuse`: encode two frames with the same job. The first
   `im_jpege_encode()` configures the sequence; the second reuses it.
2. `shadow_qp`: keep the job unchanged and update QP from 30 to 60 through
   `frame.shadow` before the second encode.

The input image is embedded in the firmware. Source and destination buffers are
allocated in RAM, and the encoded JPEG data remains in RAM. The example does not
access SD cards, DFS, FatFs, or any other storage device.

## Data Flow

```text
embedded input_640x480_nv12.bin
        |
        v
256-byte aligned RAM source buffer
        |
        v
im_jpege_encode()
        |
        v
JPEG bitstream in RAM
```

## Case 1: Configuration Reuse

```c
frame.shadow.type = IM_JPEGE_SHADOW_NONE;

im_jpege_encode(&job, &frame);  /* configures JPEGE */
im_jpege_encode(&job, &frame);  /* reuses the same configuration */
```

The job parameters and destination address remain unchanged.

## Case 2: Per-frame Shadow QP Update

```c
im_jpege_encode(&job, &frame);  /* QP 30 */

frame.shadow.type = IM_JPEGE_SHADOW_QP;
frame.shadow.timing = HAL_JPEGE_SHADOW_NEXT_START;
frame.shadow.value = 60;

im_jpege_encode(&job, &frame);  /* QP 60, same job */
```

The shadow update changes hardware quantization for the next frame without
reprogramming the whole sequence.

Changing `job.param.qp` or `job.config.codec.qt_table` also works, but those
fields are part of the job comparison, so the next encode performs a full
sequence reconfiguration.

## Other Useful Cases

- Change `job.config.codec.qt_table` from `HAL_JPEGE_QT_TABLE_1` to
  `HAL_JPEGE_QT_TABLE_2` to compare hardware quantization presets.
- Use `HAL_JPEGE_QT_MODE_SOFT` with `job.param.qk_table`, then update the
  software table with `IM_JPEGE_SHADOW_QK_TABLE`.
- Enable `restart_markers_en` to exercise restart-marker output.
- Use `im_jpege_set_configure()`, `im_jpege_start_frame()`, and
  `im_jpege_wait_frame()` for the split MSCALER-to-JPEGE linkage flow.

## Board And Boot Configuration

The example uses `g32s107_sk_full_8910`, UART0 at 115200 baud, and the SoC CPM
path with `CONFIG_CPM_ENABLE_STUB` disabled.

The complete boot image is:

```text
build/artifacts/spl_with_zero.bin
```

It contains `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` followed by the
application.

## Build And Run

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/jpeg/jpege/example/jpege_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/jpeg/jpege/example configure
tools/imde/bin/imde build
```

Successful output reports the encoded size for every frame and ends with:

```text
JPEGE example: reuse and shadow QP cases done
```

## Return To The Default Application

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
