English | [中文](README.md)
After extracting the archive, run the following commands:
```bash
chmod +x ./build.sh
./build.sh
```
After completion, a `macos` executable is generated in the current directory.
__Note__: In push interaction mode, **left option/alt** triggers interaction; full-duplex mode has no button interaction. AEC has not yet been added to this project; test with headphones.

## Parameter descriptions
env_online:             When true, use the production environment; otherwise use the staging environment
work_mode:              Working mode; options include push2talk, tap2talk, duplex
text_mode:              Text content mode; options include none, asr, llm, both
voice_id:               Set voice ID; refer to voice IDs on the web page
story_voice_id:         Set story agent voice ID; refer to voice IDs on the web page

upstream_mode:          Uplink audio data format; options include pcm, opus_ogg, opus_raw
downstream_mode:        Downlink audio data format; options include pcm, opus_ogg, opus_raw, mp3

transmit_rate_limit:    Downlink audio transmit rate limit, in bytes per second; may be 0
enable_cbr:             Whether synthesized audio uses constant bitrate; effective only when synthesized audio format is opus
frame_size:             Synthesized audio frame size; values 10,20,40,60,100,120, default 60, unit ms; effective only for opus, may be 0
bit_rate:               Synthesized audio bitrate; range 6~510 kbps, default 32, unit kbps; effective only for opus, may be 0

wy_music_enable:        Enable or disable NetEase music

ws_id:                  Set application workspace ID; may be empty
api_key:                Set application API key; may be empty

app_id:                 Set app_id
device_name:            Set device name
device_secret:          Set device secret

reset_dialog_id:        Whether to continue dialogue at startup; true starts a new dialogue
sample_rate:            Set TTS audio sample rate; 16000 recommended; full-duplex mode has no button interaction, AEC is not yet added, and headphones should be used for testing
