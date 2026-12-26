[English](README.en.md) | 中文
解压压缩包后执行以下命令
```bash
chmod +x ./build.sh
./build.sh
```
执行完后会在当前目录下生成`macos`可执行文件
__注意__：push交互模式为**左 option/alt**建触发交互；全双工模式无按键交互，本工程暂未添加AEC，请使用耳机进行测试

## 参数说明
env_online:             设置为true时使用线上环境，否则使用预发环境
work_mode:              设置工作模式，选项包括push2talk、tap2talk、duplex
text_mode:              设置文本内容，选项包括none、asr、llm、both
voice_id:               设置音色id，选项参考web页面音色id
story_voice_id:         设置故事agent音色id，选项参考web页面音色id

upstream_mode:          上行音频数据格式，选项包括pcm、opus_ogg、opus_raw
downstream_mode:        下行音频数据格式，选项包括pcm、opus_ogg、opus_raw、mp3

transmit_rate_limit:    下行音频发送速率限制，单位：字节每秒，可以为0
enable_cbr:             合成音频是否固定比特率，只在合成音频格式为opus时生效
frame_size:             合成音频的帧大小，取值范围：10,20,40,60,100,120，默认值为60，单位ms，只在合成音频格式为opus时生效，可以为0
bit_rate:               合成音频的比特率，取值范围：6~510kbps，默认值32，单位kbps，只在合成音频格式为opus时生效，可以为0

wy_music_enable:        设置网易音乐是否使能

ws_id:                  设置应用workspace id，可以为空
api_key:                设置应用api key，可以为空

app_id:                 设置app_id
device_name:            设置设备名称
device_secret:          设置设备密钥

reset_dialog_id:        设置在开机时是否继续对话，true为开启新对话
sample_rate:            设置TTS音频采样率，建议16000；全双工模式无按键交互，本工程暂未添加AEC，请使用耳机进行测试
