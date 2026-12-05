# Audio Core Example

This application demonstrates a complete record-and-playback sequence using
AIC, ES8311, and PWMA:

1. Capture 20 seconds of 16 kHz, 16-bit, mono audio through AIC + ES8311.
2. Wait for 2 seconds.
3. Play the captured PCM through AIC + ES8311.
4. Wait for another 2 seconds.
5. Play the same PCM through PWMA.

The example owns its board-specific setup in `main/board_audio.c`. That file
contains the pin mux, ES8311 GPIO-I2C bus, speaker-enable GPIOs, AIC/PWMA
adapters, DMA transports, and static Audio Core device table. It does not
include or link the selected BSP's `board_audio` implementation.

```text
audio_init
ES8311 capture open -> start -> read 20 s -> stop -> close
wait 2 s
ES8311 playback open -> write -> drain -> stop -> close
wait 2 s
PWMA playback open -> write -> drain -> stop -> close
audio_deinit
```

The example uses the basic `audio_stream_read()` and `audio_stream_write()`
APIs. Captured data is copied from the capture DMA ring into the recording
buffer, and playback data is written into the playback DMA ring one period at a
time. These two data movements are required for the record-and-playback storage
use case. The example does not include the infinite lifecycle loops, ring
guards, PCM peak/rail statistics, DMA descriptor snapshots, warm-up phases, or
conditional diagnostic code used by the test projects.

## Build

Run the following commands from the SDK root directory:

```sh
tools/imde/bin/imde use-defconfig code/middleware/audio/example/audio_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/audio/example configure
tools/imde/bin/imde build
```

The defconfig enables AIC + ES8311 + PWMA and marks the board provider as
application-owned. Select the board hardware only through the pin and GPIO
definitions in `main/board_audio.c`; no BSP board symbol is required.

## Restore the Default Application

`SDK_APP_DIR` is retained in the build cache. To restore the default
`main/core_v1/main.c` application, run:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde menuconfig
tools/imde/bin/imde build
```

In `menuconfig`, select the required BSP board and disable
`Application-provided audio board assembly`. The example's app-owned provider
cannot be used by the default application because its `board_audio.c` and
`board_audio.h` live under this example directory.
