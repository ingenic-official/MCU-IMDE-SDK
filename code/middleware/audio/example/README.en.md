# Audio Core Example

English | [中文](README.md)

This application demonstrates a complete record-and-playback sequence using
AIC, ES8311, and PWMA:

1. Capture mono audio through AIC + ES8311 using the compile-time format and
   duration configured at the top of `main.c` (currently 192 kHz, 24-bit,
   10 seconds).
2. Wait for 2 seconds.
3. Play the captured PCM through AIC + ES8311.
4. Wait for another 2 seconds.
5. Play the same PCM through PWMA when the configured sample rate is within
   the PWMA adapter's supported range.

The example owns its board-specific setup in `main/board_audio.c`. That file
contains the pin mux, ES8311 GPIO-I2C bus, speaker-enable GPIOs, AIC/PWMA
adapters, DMA transports, and static Audio Core device table. It does not
include or link the selected BSP's `board_audio` implementation.

```text
audio_init
ES8311 capture open -> start -> read configured duration -> stop -> close
wait 2 s
ES8311 playback open -> write -> drain -> stop -> close
wait 2 s
PWMA playback open -> write -> drain -> stop -> close (up to 48 kHz)
audio_deinit
```

The format and duration macros are
`AUDIO_EXAMPLE_SAMPLE_RATE_HZ`, `AUDIO_EXAMPLE_SAMPLE_WIDTH_BITS`, and
`AUDIO_EXAMPLE_CAPTURE_MS`. The current defaults are 192000 Hz, 24-bit, and
10 seconds. The example supports 16-, 20-, and 24-bit samples; 20/24-bit
samples use the Audio Core convention of one sample
per 32-bit little-endian container. The recording buffer is 7,680,000 bytes for
the default settings; AIC and PWMA playback reuse that recording instead of
allocating separate full-length playback buffers.

PWMA supports 8-bit and 16-bit samples at 8 kHz, 16 kHz, 32 kHz, 44.1 kHz, and
48 kHz in the current adapter. For rates above 48 kHz or widths other than
8/16-bit, the example completes AIC + ES8311 capture and playback, logs that
PWMA playback is skipped, and returns success rather than reporting a PWMA
format error.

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

The defconfig enables AIC + ES8311 + PWMA, uses `main/board_audio.c` for the
audio board setup, and enables SPL image packing. The example pin table is also
applied when a BSP has already reserved some of the same pins.

## APE Playback Example (G32S107 EVB)

`ape_decoder/` is a separate application. It reads `/mscblk1p0/music.ape`
from microSD, decodes it with the MediaTek C library, and sends PCM to the
G32S107 EVB BSP's `pwma-playback` device through Audio Core. It uses bounded
input and PCM buffers rather than loading the whole file. It does not use IMAF.

Put `music.ape` at the root of the card's first FAT partition and insert the
card before boot. The BSP uses MSC1 and DFS mounts that partition at
`/mscblk1p0`. The example supports APE 3.99 Fast/Normal compression at
16 kHz, 16-bit, mono; it does not resample or downmix.

```sh
tools/imde/bin/imde use-defconfig code/middleware/audio/example/ape_decoder/ape_decoder_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/audio/example/ape_decoder configure
tools/imde/bin/imde build
```

It plays once on boot. UART0 (115200 baud) reports start, completion, or an
error. The MediaTek port suppresses the decoder's normal silence messages.

### Convert the supplied raw PCM to APE

From the SDK root on the PC, use FFmpeg to wrap the raw PCM in WAV, then use
the Monkey's Audio console encoder (`mac`) to create APE. FFmpeg decodes APE
but does not provide an APE encoder.

```sh
ffmpeg -f s16le -ar 16000 -ac 1 -i app/app_audio/res/pcm/mono_s16le_16000.pcm \
  -c:a pcm_s16le music.wav
mac music.wav music.ape -c2000
```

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
