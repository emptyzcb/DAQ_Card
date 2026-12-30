# 小蓝鲸 C3 纯语音客户端

适用板型为 ESP32-C3-WROOM-02-H4，使用 ZTS6672 麦克风和 MAX98357A 功放。工程以 ESP-IDF 5.5.4 为基线。Wi-Fi 和小蓝鲸设备凭据沿用本机纯对话工程的配置，分别保存在忽略版本控制的 `main/wifi_config.local.h` 和 `main/cloud_device_config.local.h` 中。单独复制源码时需要一并配置这两个文件。

## 板上操作

1. 上电播放开机语音，后台连接固定 Wi-Fi。听到联网提示音后，设备继续待机。
2. 长按 WKP 约 1.5 秒。服务器就绪后响起叮咚，串口出现 `LISTENING_READY` 后可以说话。
3. 一轮最长 15 秒。设备保留开头 200 毫秒预录，检测到约 400 毫秒静音后提交语音识别。识别结果只有空白或标点时直接回到收音。
4. 串口按顺序显示 `VOICE_UPLOAD_COMPLETE`、`USER_TEXT`、`AI_REPLY`、`TTS_FIRST_PCM`、`TTS_AUDIO_READY`、`TTS_PLAY_START` 和 `TTS_PLAYED`。最后一项表示播放器已排空。播放完自动开始下一轮。
5. 收音时短按 WKP 丢弃本次录音。长按 WKP 回到待机，播放长尾提示音，Wi-Fi 保持连接。中断的聊天请求按原 ID 恢复，主动待机会抑制旧回复的语音。

## 硬件和模块

| 板上网络 | C3 引脚 | 用途 |
| --- | --- | --- |
| BCLK、LRC/WS | GPIO4、GPIO5 | I2S0 共用位时钟和帧时钟 |
| SPK_DIN | GPIO6 | MAX98357A 数据输入 |
| MIC_SD | GPIO7 | ZTS6672 数据输出，SELECT 接地选左声道 |
| WKP_KEY | GPIO10 | 内部上拉，按下接地 |
| BOOT、EN | GPIO9、GPIO8 | 下载启动、板上供电使能，由硬件控制 |

LED2 接电源，只能指示供电。录音状态由串口的 `SPEECH_START` 和 `VOICE_SUBMIT` 指示。功放 SD_MODE 使用板上的 R10 上拉。

| 源文件 | 职责 |
| --- | --- |
| `board_pins.h`、`board_audio.cc`、`mic_pcm.h` | 引脚映射、全双工 I2S 和麦克风解码 |
| `network_service.cc`、`wifi_manager.cc` | 固定 Wi-Fi 连接、掉线恢复和联网事件 |
| `keyWeakUp.cc`、`feedback_audio.cc` | 按键消抖、长短按识别、开机语音和提示音 |
| `turn_recorder.h`、`voice_clip.cc` | 预录、语音起止检测、15 秒录音存取 |
| `whale_voice.cc`、`wav_stream.h`、`reply_player.cc` | HTTPS、语音识别、对话、会话恢复、WAV 校验和本地播放 |
| `voice_ports.h`、`main.cc` | 定义录音、播放、取消接口，由应用装配并管理待机和对话状态 |

录音格式为 16 kHz 单声道 PCM16。首秒保存在 RAM，超出部分按页暂存在专用 `voice_tmp` 分区。每轮在 RAM 中生成临时密钥，已写页轮转复用，扇区擦除安排在开启收音前。服务器始终收到原始 PCM。断电后可恢复已经保存的聊天请求，正在采集的原始录音会丢弃。

## 编译和上板

在已激活的 ESP-IDF PowerShell 中执行下面的命令，将 COMx 换成 C3 板的实际端口。本版为回复音频增加了 reply_tmp 分区，从旧版升级也要用完整 flash 命令写入新分区表。

```powershell
cd V2.0/06_WiFi/WIFI_code_源码快照
idf.py build
idf.py -p COMx flash monitor
```

主机音频测试需要 Python、可执行的原生 GCC/G++ 和已指向 ESP-IDF 5.5.4 的 `IDF_PATH`。运行 `python tests/run_capture.py` 可验证录音跨页回读、VAD、麦克风解码、标点过滤和分片 WAV 播放。板上对话可从 `ASR_SERVER_WAIT`、`CHAT_RESULT` 和 `TTS_FIRST_PCM` 区分等待发生在哪一步。

对比响应速度时，看 `VOICE_UPLOAD_COMPLETE.send_ms` 和 `TTS_PLAY_START.turn_to_i2s_ms`。后者从提交录音计时到开始送入 I2S。整段 WAV 下载并校验完成后才播放。前 16 KiB 可存于 RAM，超出部分按页暂存在 reply_tmp，写入闪存的内容使用每轮独立的临时密钥加密。约 47.6 秒以内的回复保存原始 PCM16，更长的回复使用 IMA ADPCM 暂存，支持最长 180 秒。串口 TTS_AUDIO_READY 的 audio_ms 是音频本身时长；TTS_LOCAL_PLAY 的 elapsed_ms 是本地播放耗时，max_feed_gap_ms 是两次向音频驱动送数之间最长的软件间隔。

排查文字到声音的等待时，`TTS_WAV_HEADERS.tts_to_headers_ms` 记录从发起合成流程到收到 WAV 响应头的耗时，包含服务端处理和网络。`TTS_PLAY_START.reply_to_i2s_ms` 记录从取得回复文字到首次送入 I2S 的总耗时，`pcm_to_i2s_ms` 记录其中首段可播放 PCM 到开始送入 I2S 的耗时。
