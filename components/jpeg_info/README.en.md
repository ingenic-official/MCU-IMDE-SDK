# JPEG info and pic_store components

English | [中文](README.md)

This directory provides two optional JPEG targets:

- `jpeg_info`: writes IMJI metadata into the JPEG APP15 segment.
- `pic_store`: asynchronously stores JPEG, synchronously stores JPEG/NV12, and
  provides query, delete, and count APIs by date and hour.

## Date and time convention

`pic_store` relies on the caller for timekeeping. The application fills in the
capture time in each `im_pic_store_task_t`: `datetime.date` is `YYYYMMDD` and
`datetime.hour` is `0..23`. For asynchronous saves the field is copied with the
task, so it must be the time the frame was actually captured, not the time it is
written to disk. `im_pic_store_rebuild_count()` likewise takes the date and time
supplied by the caller.

## Build

The component group is enabled through the `CONFIG_JPEG_INFO` master switch;
`CONFIG_JPEG_INFO_PROTO` (default on) and `CONFIG_PIC_STORE` select the
individual libraries. `pic_store` requires FreeRTOS and DFS; both targets are
registered for the current V1 SDK. Example sources and the test JPG are under
`examples/`; the test file is `examples/jpeg_info_test.jpg`.

## Running the examples

Enabling `CONFIG_JPEG_INFO_BUILD_EXAMPLES` makes the component aggregator use
`components/jpeg_info/examples` as the application entry point. Both example
sources are compiled; `main.c` calls one of them:

- `jpeg_info_proto_example()` in `examples/jpeg_info_proto_example.c`: reads
  `jpeg_info_test.jpg` from the SD card, inserts the JPEG info as an APP15
  segment, and writes the annotated JPEG back to the card as
  `<mount>/jpeg_info_out.jpg`.
- `pic_store_example()` in `examples/pic_store_example.c`: reads
  `jpeg_info_test.jpg` and stores it through `im_pic_store`, so the file lands
  under `<mount>/im_pic_store/example/<YYYYMMDD>/<HH>/jpeg/<bucket>/pic_NNN.jpg`.

`main.c` calls `jpeg_info_proto_example()` by default; change that call to
`pic_store_example()` to run the store example.

```text
imde use-defconfig components/jpeg_info/examples/defconfigs/jpeg_info_defconfig
imde configure
imde build
```

`jpeg_info_defconfig` is based on `BOARD_G32S107_EVB` (S107 EVB, microSD on
MSC1), and `CONFIG_SPL_BIN_FILE` points to the EVB SPL
`code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin`. When moving to
another board, replace both the board type and the SPL; otherwise the image will
not boot. The microSD on `BOARD_G32S107_SK_FULL_8910` is also on MSC1 and can be
used the same way. The application entry `examples/main.c` registers the MSC1
microSD card and waits for DFS to mount it. Copy `examples/jpeg_info_test.jpg`
(640x480) to the root directory of the card as `jpeg_info_test.jpg`.

The examples use the microSD mount point `/mscblk1p0` and MSC controller 1;
both are hardcoded in the example sources and must be changed there for boards
with a different wiring. `CONFIG_IMVF_BUILD_EXAMPLES` and
`CONFIG_JPEG_INFO_BUILD_EXAMPLES` are mutually exclusive.

Public headers are in `include/` and the implementation in `src/`.
