# IM_AF audio component

English | [中文](README.md)

This is the IMAF audio component for the IMDE SDK Audio Middleware API.

The public Player/Cap APIs use PCM frames and `im_af_frame_info_t`. Cap
owns stream reads, cap/loop timestamp pairing, recovery, and optional
3A processing. Applications receive the resulting frames through the cap
callback and do not access `im_af_device_read()` directly.

Cap output routes are selected with
`im_af_cap_cfg_t::cap_output_mask`.
`IM_AF_CAP_OUTPUT_CAP`, `IM_AF_CAP_OUTPUT_LOOP`, and
`IM_AF_CAP_OUTPUT_PROCESSED` may be combined. Use
`im_af_cap_subscribe_outputs()` for a combined mask; its callback identifies
the route for each borrowed frame. The legacy `im_af_cap_subscribe()` API is
reserved for a single selected route. A zero mask keeps the stage-0 default:
raw cap without 3A, or processed output when 3A is enabled.

The Audio Device Controller owns device selection, format arbitration, and the
reference-counted SDK lifecycle. Backends own stream I/O and period handling.
Cap-side 3A processing is provided by the component's built-in 3A
implementation. Applications only enable it through
`im_af_cap_cfg_t::audio_3a`; the underlying algorithm library remains an
internal build dependency.

Player PCM inputs are normalized by the shared `format_convert` pipeline.
It keeps sample-width conversion, channel conversion, and sample-rate
conversion as independent stages; the latter is backed by the Player
sample-rate converter wrapper over `af_resample`. WAV/raw PCM, decoded MP3, and mixable
inputs therefore share the same output-format path.

The `volume/`, `decoder/`, `encoder/`, and `format_convert/` directories are public
capability layers at the same level as `player/` and `cap/`. Their public
headers can be used without initializing Player or Cap. Decoders return native
S16LE PCM and report its format after the stream header is available; callers
that need another PCM format use `format_convert`. The Opus encoder returns
one independent packet per complete PCM frame and does not write files or add
an Ogg container. The public `im_af_ogg_demuxer` and `im_af_ogg_muxer`
capabilities convert between Ogg pages and packets without doing file I/O.
The volume capability applies software gain to caller-owned PCM buffers;
Player and Cap retain the route-specific APIs that select hardware volume when
available and use this software fallback otherwise.
Cap therefore continues to expose only its PCM routes; applications may feed
those frames to the encoder and choose whether to transport packets directly
or pass them through the Ogg muxer.

`CONFIG_IMAF_DECODER` enables the decoder facade and Player decoder runtime;
`CONFIG_IMAF_MP3_DECODER` and `CONFIG_IMAF_OPUS_DECODER` select the individual
codec implementations. Similarly, `CONFIG_IMAF_ENCODER` enables the encoder
facade and `CONFIG_IMAF_OPUS_ENCODER` selects the Opus encoder implementation.

When `CONFIG_IMAF_OPUS_DECODER` is enabled, Player also accepts standard Ogg
Opus files and Ogg Opus streams. The decoder creates every Opus instance at
48 kHz S16LE; the existing format-conversion pipeline adapts that PCM to the
configured Player output (16 kHz mono S16LE by default). For a transport that
already carries packet boundaries, set `im_af_player_stream_cfg_t::opus_framing`
to `IM_AF_OPUS_FRAMING_CUSTOM`. The custom stream starts with the versioned
`IMOP` header and then uses repeated little-endian `[u16 packet_bytes][packet]`
records. This framing is an IMAF transport format and is not a standard Ogg
Opus file; use `IM_AF_OPUS_FRAMING_OGG` for files intended for common players.
The application must also enable `im_af_player_cfg_t::enable_decoder` and
`enable_fmt_conv` when initializing the Player; the feature is compiled in but
these runtime capabilities remain opt-in.

`common/src/im_af_stream.c` and `common/src/legacy/im_af_legacy_adapter.c` are
kept only for source compatibility with the legacy SDK. The IMDE CMake build
does not compile them; the active adapter is `common/src/im_af_device.c`, which
maps IMAF formats and roles explicitly to `audio_stream_*` and the board audio
device table.

`IM_AF_STOP_MODE_DROP` normally stops immediately and discards pending data.
Player EOS and file EOF use the Player backend's software drain path before
reporting `IM_AF_PLAYER_COMPLETED`.

Start CAP/LOOP before starting playback when using the AIC reference path.
Starting LOOP keeps AIC TX and PWMA running from the initial silence, even
before a Player opens a file. One worker submits the same number of silence
frames to both rings; Player sends the same PCM to both. EOF waits for the
last PCM position, not an empty ring. Stop/pause preserves queued frames.
Stopping LOOP ends idle keepalive. Without a running LOOP, playback uses
normal start/stop. Equal submission does not lock the hardware sample clocks.

The legacy `audio` service and IM_AF are mutually exclusive Kconfig choices;
enable only one in a firmware image.

## Live stream buffering

Use `im_af_player_open_stream()` to select policies for each network stream.
For 16 kHz mono S16LE, a 3200-byte recovery threshold corresponds to 100 ms:

```c
im_af_player_stream_cfg_t stream;
im_af_player_task_cfg_t task_cfg;
ret = im_af_player_task_cfg_set_default(&task_cfg);
if (ret != IM_AF_OK) {
    return ret;
}
task_cfg.name = "im_af_live_stream";
ret = im_af_player_stream_cfg_set_default(&stream);
if (ret != IM_AF_OK) {
    return ret;
}
stream.stream_type = IM_AF_PLAYER_STREAM_TYPE_PCM;
stream.pcm_input_format = cfg.output_format;
stream.resume_threshold_ms = 100u;
stream.overflow_policy = IM_AF_PLAYER_OVERFLOW_DROP_NEW;
stream.underflow_policy = IM_AF_PLAYER_UNDERFLOW_SILENCE;
ret = im_af_player_open_stream(&stream, &task_cfg, &handle);
if (ret != IM_AF_OK) {
    return ret;
}
```

`im_af_player_task_cfg_set_default()` enables `auto_start` and `auto_close`.
For a finite stream, call `im_af_player_set_eos()` after the final write and
wait for completion; the task then releases itself automatically.

Recovery thresholds are rounded up to whole PCM frames in the queue's format.
Startup still uses `im_af_player_cfg_t.stream_start_threshold_ms`. A zero
recovery threshold uses the startup threshold, and it must fit the PCM queue.
After starvation, playback
waits for both the recovery threshold and enough data for one consumer block
(or a full queue when the queue is smaller than that block).

For a zero-initialized structure, policies are `OVERFLOW_BLOCK` and
`UNDERFLOW_WAIT`; `im_af_player_stream_cfg_set_default()` intentionally uses
`UNDERFLOW_SILENCE`.
Overflow applies to the queue written by `im_af_player_write()`:

- `BLOCK` uses the write timeout; zero returns `IM_AF_ERR_NOT_READY` immediately.
- `DROP_NEW` rejects the entire new block with `IM_AF_ERR_OVERFLOW`, ignoring
  the timeout. The application may discard that block and continue feeding.
- `DROP_OLD` evicts enough oldest whole PCM frames to accept the new block.
  MP3 byte input does not support this policy; opening it returns
  `IM_AF_ERR_UNSUPPORTED` because arbitrary eviction can corrupt encoded frames.

Writes remain all-or-nothing and cannot exceed queue capacity. When using
buffering thresholds, leave room above the threshold for incoming write blocks
so a blocked producer can refill the queue.

Underflow applies to the PCM queue consumed by playback, including decoded MP3
and each live mixer input:

- `WAIT` preserves partial queued PCM until recovery, then continues playback.
- `SILENCE` pads the first short block, then emits zero blocks while preserving
  incoming PCM until recovery. Other mixer inputs continue normally.
- `STOP` stops that task and delivers `IM_AF_PLAYER_EVENT_STOPPED`. Pending
  or subsequent input writes return `IM_AF_ERR_BAD_STATE`.

EOS bypasses recovery buffering, plays the remaining samples and completes;
it never produces endless silence. File playback keeps its existing behavior.

## Examples

Enable `CONFIG_IMAF_BUILD_EXAMPLES` and pick one entry in the "IMAF example
selection" choice. The example application directory is selected
automatically when no `SDK_APP_DIR` is supplied. The layout under `example/`
is:

- `main.c`: the only entry point. It starts the SD card when
  `CONFIG_MIDDLEWARE_MSC=y` and calls `IMAF_EXAMPLE_ENTRY()`, a compile
  definition that `example/CMakeLists.txt` fills in from the selected
  `CONFIG_IMAF_EXAMPLE_*` symbol.
- `player/`, `cap/`, `duplex/`, `uac/`: the examples themselves, grouped by kind.
- `common/`: the SD-card hook (`im_af_example_board.c`) and the shared header
  `im_af_examples.h` that declares every entry point.
- `defconfigs/`: one `imaf_<example>_defconfig` per selectable example. Each
  enables only the features that example uses.
- `resource/`: the PCM, WAV, MP3, Opus and APE files the card examples read, plus
  `voxa.ini`, which is packaged into the resource fs for the 3A examples.

Only the selected example source is compiled, so switching examples never
pulls in decoders, the mixer, 3A or the filesystem they do not need. Build a
card example with, for instance:

```sh
tools/imde/bin/imde use-defconfig components/imaf/example/defconfigs/imaf_play_mp3_file_defconfig --reconfigure
tools/imde/bin/imde build
```

For the APE file example, use `components/imaf/example/defconfigs/imaf_play_ape_file_defconfig` instead.

The firmware image is `build/artifacts/g32s10_v1.bin`, with the SPL already
prepended.

`imde menuconfig` can change the selection interactively (`Components` →
`IMAF` → `Build IMAF examples` → `IMAF example selection`); run `imde
configure` (or `use-defconfig --reconfigure`) before building afterwards.
When switching between examples, also clear the `SDK_APP_DIR` cache entry that
an earlier application may have left in `build/CMakeCache.txt`, or run `imde
fullclean`; otherwise the stale application directory takes precedence over
the example directory.

Adding an example means adding its source, its `im_af_examples.h`
declaration, a Kconfig entry, a branch in `example/CMakeLists.txt` and a
defconfig.

The card examples start the SD controller themselves in `main.c`, so there is
no manual mount step; the card only has to contain the files an example
reads. At runtime the card root is `/mscblk1p0`; copy the files there from
`example/resource/`. Outputs are written to the card root unless the table
says otherwise.

| Example | Reads | Writes |
| --- | --- | --- |
| `im_af_example_play_ape_file` | `music.ape` (Monkey's Audio) | – |
| `im_af_example_play_file` | `mono_s16le_16000.pcm` | – |
| `im_af_example_play_file_rate` | one of `mono_s16le_8000.pcm`, `mono_s16le_16000.pcm`, `mono_s16le_48000.pcm` | – |
| `im_af_example_play_stream` | – (generated in memory) | – |
| `im_af_example_play_interrupt_resume` | `mono_s16le_16000.pcm`, `wozai.wav` | – |
| `im_af_example_play_mix` | `mono_s16le_16000.pcm`, `wozai.wav` | – |
| `im_af_example_play_mp3_file` | `music.mp3` | – |
| `im_af_example_play_mp3_stream` | `music.mp3` | – |
| `im_af_example_play_mp3_mix` | `story.mp3`, `wozai.wav` | – |
| `im_af_example_play_opus_file` | `music.opus` (Ogg Opus) | – |
| `im_af_example_play_opus_stream` | `music.opus` (Ogg Opus) | – |
| `im_af_example_play_opus_mp3_interrupt` | `music.opus`, `wozai.mp3` | – |
| `im_af_example_cap_without_3a` | – | – |
| `im_af_example_cap_with_3a` | `voxa.ini` from the resource fs | – |
| `im_af_example_cap_record` | – | `im_af_cap_s16le_16k.pcm` |
| `im_af_example_cap_encode_opus_file` | – | `im_af_cap_opus_16k.opus` |
| `im_af_example_play_and_cap` | – (generated in memory) | – |
| `im_af_example_uac` | – | – |
| `im_af_example_uac_with_3a` | `voxa.ini` from the resource fs | – |
| `im_af_example_play_cap_3a_record` | `mono_s16le_16000.pcm`, `voxa.ini` from the resource fs | `3a/im_af_cap_raw_s16le_16k.pcm`, `3a/im_af_loopback_s16le_16k.pcm`, `3a/im_af_cap_3a_s16le_16k.pcm` |

The APE file example enables IMAF format conversion and outputs 16 kHz mono
S16LE. It converts supported APE sample rates, mono/stereo input, and 8/16/24-bit
integer PCM to the Player output. The example defconfig enables the MediaTek
APE decoder and IMAF format conversion. Current Monkey's Audio releases still
write file version 3990 (3.99), separate from the encoder application's 13.x
version. The IMAF parser also accepts the official SDK's recognized 4110 variant.
The bundled music.ape is a 48 kHz stereo 24-bit sample, so the example exercises
sample-rate, channel-count, and sample-width conversion during playback.

Unless stated otherwise the examples use 16 kHz, mono, signed 16-bit PCM.
`im_af_example_play_file_rate` selects its rate with one of the
`IM_AF_EXAMPLE_PLAY_FILE_8K/16K/48K` defines at the top of
`example/player/im_af_example_play_file_rate.c` (48 kHz by default). It sets
the Player output to the file's rate instead of converting, so only the
matching file is needed on the card.

`im_af_example_play_interrupt_resume` plays the background file and interrupts
it with `wozai.wav` every five seconds. Without mixing the prompt takes
exclusive playback and the background resumes where it stopped.
`im_af_example_play_mix` mixes the background PCM file with independent
prompt tasks instead; prompts duck the background through the shared mixer.

`im_af_example_play_mp3_stream` reads the file in chunks, feeds the encoded
bytes through `im_af_player_open_stream`, decodes each stream with its own
libmad context, and drains the decoded PCM before exit.
`im_af_example_play_mp3_file` opens the file directly with
`im_af_player_open_file` and `IM_AF_PLAYER_FILE_TYPE_MP3`; the Player selects
the MP3 decoder internally.

`im_af_example_play_opus_file` opens a standard Ogg Opus file with
`IM_AF_PLAYER_FILE_TYPE_OPUS`; the Opus decoder runs at 48 kHz and the Player
converter adapts it to the configured 16 kHz output, which is why the Opus
defconfigs enable `IMAF_FORMAT_CONVERT`. `im_af_example_play_opus_stream`
reads the same file in 2048-byte chunks and feeds it with
`IM_AF_PLAYER_STREAM_TYPE_OPUS` and Ogg framing.
`im_af_example_play_opus_mp3_interrupt` plays `music.opus` as background
music, then lets `wozai.mp3` interrupt it; neither task enables mixing, so the
prompt outranks the background by task priority and the background restarts
and resumes when the prompt completes.

`im_af_example_cap_without_3a` and `im_af_example_cap_with_3a` capture for ten
seconds and only report statistics. `im_af_example_play_and_cap` runs realtime
playback and capture together from generated PCM.
`im_af_example_uac` bridges a USB Audio Class 1.0 speaker and microphone to
the Player and raw Cap. `im_af_example_uac_with_3a` sends processed capture
to the host and uses the AIC playback path as the loopback reference. Both
run until reset and use 16 kHz mono S16LE; select `imaf_uac_defconfig` or
`imaf_uac_with_3a_defconfig` to build them.
`im_af_example_cap_record` records ten seconds to the card.
`im_af_example_cap_encode_opus_file` captures ten seconds, encodes the frames
with the Opus encoder, wraps them in Ogg and writes the result.
`im_af_example_play_cap_3a_record` plays the background PCM file while
capturing microphone audio, applies HPF/HDR/AEC/ANR/AGC using the real
`aic-loopback` loop, and records raw cap, loopback and processed PCM to the
`3a/` directory, which must already exist on the card.

The 3A examples pass `/fs/audio/config/voxa.ini`, which the resource fs
supplies, so tuning does not need an SD card. `example/resource/voxa.ini` is
the source copy to package into that directory. There is no built-in default
path: `im_af_cap_start()` checks the path before opening the file and fails
with an error log if the path is empty, too long or the file cannot be opened.
Make sure `/fs/audio/config/voxa.ini` is in the flashed image.
`audio_3a.ini_path` is a null-terminated array, not a borrowed pointer. Set it
in the caller after `im_af_cap_cfg_default()`; the buffer capacity is
`IM_AF_CAP_3A_INI_PATH_LEN_MAX` bytes (96 by default), including the terminator.
`im_af_cap_init()` copies the path as part of the configuration structure;
there is no separate path allocation. Empty or unterminated paths are rejected
when 3A is enabled.

The parser starts from the VOXA SDK defaults and then applies whatever the file
sets, so only the entries present in the file deviate from the defaults.

`im_af_example_cap_without_3a()` is the smallest smoke test and does not need
a filesystem. For the end-to-end SD-card path,
`im_af_example_cap_encode_opus_file()` exercises capture, the Opus encoder,
the Ogg muxer and the card writer, while `im_af_example_play_opus_file()`
exercises Ogg demuxing, Opus decoding, format conversion and PWMA playback.
Both need a BSP that registers the SD-card device.
