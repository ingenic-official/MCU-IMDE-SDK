# H.264 Decode Tests

Decode Annex B Baseline/CAVLC files from SD to I420/YUV420P.

## Run

Run from the SDK root:

```sh
imde use-defconfig components/imvf/examples/defconfigs/imvf_h264_defconfig
imde -D SDK_APP_DIR=components/imvf/examples configure
imde build
```

For performance testing, select [imvf_h264_performance_defconfig](../defconfigs/imvf_h264_performance_defconfig)
instead. Adjust platform and storage settings as needed.

Copy the input to the SD root, flash, and boot. Output files are overwritten;
wait for `DONE` before removing the card.

## Files and Results

All files are under `/mscblk1p0/`; paths are defined in each example.

| Test source | Input | Output | Expected output |
| --- | --- | --- | --- |
| [File decode](../im_vf_h264_decode.c) | [vga.h264](vga.h264), 640x480, 10 fps | `vga_out.yuv` | 40 frames, 18,432,000 bytes |
| [Performance](../im_vf_h264_decode_performance.c) | `800x480.h264`, 800x480, 30 fps | `800x480_out.yuv` | 25 frames, 14,400,000 bytes |

File decode accepts files up to 256 KiB. On failure, check paths and logged `ret`/`errno`.

## Check Output

Copy the YUV files to a PC:

```sh
ffplay -f rawvideo -pixel_format yuv420p -video_size 640x480 -framerate 10 vga_out.yuv
ffplay -f rawvideo -pixel_format yuv420p -video_size 800x480 -framerate 30 800x480_out.yuv
sha256sum vga_out.yuv
```

Expected SHA-256 (FFmpeg reference):

```text
babcb7caafe8b24cfbef4b96a00f5950a88b037884fc56895a849da7fe22824a  vga_out.yuv
```

## Performance

Match `FRAME_WIDTH`, `FRAME_HEIGHT`, paths, and `config.max_reference_frames`
to the clip (currently one reference frame). Start with SPS/PPS/IDR; each NAL
must be at most 256 KiB.

The clip is loaded once and replayed to `FRAME_COUNT` outputs (default: 300).
Average ms/frame and FPS cover decode calls and copies, excluding SD I/O,
NAL scanning, and logs. The clip is then exported once outside timing;
expect `DONE, frames=300, saved frames=25` for the current input.

Codec memory is included in heap usage; after cleanup, `remaining` and `blocks`
must be zero. Playback rate is independent of measured decode FPS.

Source video: [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Video_Codec_Test_pedestrian_area_1080p25.y4m.webm),
Taurus Media Technik, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
VGA sample: first four seconds, cropped to 4:3 and scaled to 640x480.
