# 硬件不死：让 2016 年的 Google Home 听懂 Hey Claude

[English](README.md) | 中文

一台第一代 Google Home，旁边加一块 ESP32-S3 小板。喊“Hey Claude”，Claude 用这台音箱回答；喊“Hey Google”，Google 照样回答。

音箱里的东西一样没换，锁住的系统也没动。ESP32-S3 用四根线接在圆板本来就有的测试点上，只听音箱自己的两个麦克风。

<img src="pictures/speaker.jpg" width="380" alt="成品：ESP32-S3 用橡皮筋绷在 Google Home 上">

## 工作流程

1. Google Home 的两个麦克风一直开着。ESP32-S3 读同样的时钟线和声音线，只读，不往上面发信号。
2. ESP32-S3 上跑一个 64 KB 的小模型，只认“Hey Claude”。没听到，声音就不离开小板；听到了，才通过家里的 Wi-Fi 把这句话发给 Mac。
3. Mac 把声音变成文字（Qwen3-ASR），再核对一次是不是真的喊了“Hey Claude”。不是就丢掉。
4. 文字通过 Claude Code CLI 交给 Claude。它只能上网搜索，别的什么都不能做。
5. Mac 把答案变成声音（Qwen3-TTS），Google Home 当作普通的 Google Cast 音箱播出来。

答完以后 6 秒内接着问，不用再喊“Hey Claude”。声音从不保存。

## 需要什么

- 第一代 Google Home（2016 年）
- ESP32-S3 开发板，闪存 4 MB 或更大
- 四根细线，最好带插头，小板随时能拔下来
- 苹果芯片的 Mac，装好并登录 [Claude Code](https://code.claude.com)

## 接线

四个点都印在最上面的圆板上，就是有灯和麦克风的那块。

<img src="pictures/test_points.jpg" width="560" alt="圆板上的测试点 TP4、TP5、TP6、TP17">

| 测试点 | 信号 | ESP32-S3 的脚 |
|---|---|---|
| TP5，PDM_CLK1 | 麦克风时钟，2.05 MHz | 13 |
| TP6，PDM_DO0 | 两个麦克风的声音 | 14 |
| TP17，PWR_5P0 | 5 V | 5V |
| TP4，GND | 地 | G |

信号是 3.3 V，ESP32-S3 能直接读。

**ESP32-S3 插着 USB 的时候，5 V 那根线一定要拔掉**，不要让两个电源同时供电。碰线之前先拔音箱的电源；接之前先量一量你自己这台的电压。

## 设置 ESP32-S3

需要 [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) 5.5。

1. 把 Mac 的地址写进 `esp32/main/config.h`。
2. 编译并写进小板：

   ```
   cd esp32
   idf.py build
   idf.py -p 你的串口 flash
   ```

3. Mac 那边设置好以后，把 Wi-Fi 告诉小板。密码直接进小板，别处都不存：

   ```
   cd macbook
   venv/bin/python wifi_to_board.py
   ```

## 设置 Mac

1. 安装需要的库：

   ```
   cd macbook
   python3 -m venv venv
   venv/bin/pip install -r requirements.txt
   ```

2. 改 `settings.py`：Google Home 的地址、你家的网络、你的城市。
3. 录几秒你有权使用的声音，存成 `voice.wav`，把里面说的话写进 `voice.txt`。回答就用这个声音。
4. 双击 `start.command`。第一次启动会下载两个语音模型。要停就双击 `stop.command`。

没有小板和音箱也能试：`venv/bin/python hey_claude.py 问题.wav`（16 kHz，16 位）。

## 小板上的灯

| 灯 | 意思 |
|---|---|
| 不亮 | 没连上 Mac |
| 蓝 | 连上了，在等 |
| 绿，一明一暗 | 对话中，从“Hey Claude”到结束 |

## 我们学到的

- 时钟由别的芯片给的时候，ESP32-S3 自带的麦克风转换只出噪声。改成直接读原始的 0 和 1，用自己的程序转换，声音就干净了。
- 每次开机，两个麦克风里可能有一个带杂音，而且不一定是同一个。程序自动用杂音小的那个。
- 小板跟着音箱的时钟工作，音箱没电，它就听不见。

## 文件

| 位置 | 内容 |
|---|---|
| `esp32/main/main.c` | 读麦克风，找出说话的部分，发出去 |
| `esp32/main/wake.cc` | 运行“Hey Claude”小模型 |
| `esp32/main/net.c`、`light.c` | Wi-Fi 和灯 |
| `macbook/hey_server.py` | 接收小板发来的声音 |
| `macbook/hey_claude.py` | 对话：认名字、问、答、播放 |
| `macbook/parts.py`、`voice.py` | Claude，以及声音和文字互相转换 |

## 致谢

`esp32/model/` 里的“Hey Claude”小模型是 TaterTotterson 做的，来自 [Tater-Wake-Words](https://github.com/TaterTotterson/Tater-Wake-Words)，用的是那个文件夹里的 MIT 许可证。

这是一个业余项目，不是 Google 或 Anthropic 的产品，也没有得到它们的支持。本项目用 MIT 许可证。
