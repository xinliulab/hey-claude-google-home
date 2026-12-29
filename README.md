# Hey Claude, on a 2016 Google Home

English | [中文](README.zh.md)

A first-generation Google Home, reused with a small ESP32-S3 board. Say "Hey Claude" and Claude answers through the speaker. "Hey Google" still works.

Nothing in the speaker is replaced, and its locked software is not touched. The ESP32-S3 only listens to the speaker's own two microphones, through four wires on test points that the board already has.

<img src="pictures/speaker.jpg" width="380" alt="The finished speaker: an ESP32-S3 held on a Google Home by a rubber band">

## How it works

1. The Google Home runs its two microphones all the time. The ESP32-S3 reads the same clock and sound lines and never drives them.
2. A 64 KB model on the ESP32-S3 waits for "Hey Claude". Until it hears that, no sound leaves the board. Then the board sends the speech over the home Wi-Fi to a Mac.
3. The Mac turns the speech into text (Qwen3-ASR) and checks that "Hey Claude" was really said. If not, the sound is thrown away.
4. The words go to Claude through the Claude Code CLI. Claude may search the web and can do nothing else.
5. The Mac turns the answer into speech (Qwen3-TTS), and the Google Home plays it as a normal Google Cast speaker.

A follow-up within six seconds after an answer needs no "Hey Claude". Sound is never saved.

## Parts

- Google Home, first generation (2016)
- ESP32-S3 development board with 4 MB flash or more
- four thin wires, ideally with plugs that let the board come off again
- Mac with Apple silicon, with [Claude Code](https://code.claude.com) installed and signed in

## Wiring

The four points are printed on the round board at the top, the one with the lights and microphones.

<img src="pictures/test_points.jpg" width="560" alt="Test points TP4, TP5, TP6 and TP17 on the top board">

| Test point | Signal | ESP32-S3 pin |
|---|---|---|
| TP5, PDM_CLK1 | microphone clock, 2.05 MHz | 13 |
| TP6, PDM_DO0 | sound of both microphones | 14 |
| TP17, PWR_5P0 | 5 V | 5V |
| TP4, GND | ground | G |

The ESP32-S3 can read these 3.3 V signals directly.

**Keep the 5 V wire off while the ESP32-S3 is plugged into USB**, so two supplies never feed the board at the same time. Unplug the speaker before you touch any wire, and measure the voltages of your own speaker before you connect anything.

## Set up the ESP32-S3

You need [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) 5.5.

1. Put the address of your Mac into `esp32/main/config.h`.
2. Build and load the program:

   ```
   cd esp32
   idf.py build
   idf.py -p YOUR_PORT flash
   ```

3. After the Mac side is set up, give the board your Wi-Fi. The password goes straight to the board and is saved nowhere else:

   ```
   cd macbook
   venv/bin/python wifi_to_board.py
   ```

## Set up the Mac

1. Install the libraries:

   ```
   cd macbook
   python3 -m venv venv
   venv/bin/pip install -r requirements.txt
   ```

2. Edit `settings.py`: the address of your Google Home, your network, your city.
3. Record a few seconds of a voice you may use as `voice.wav`, and write the words spoken in it into `voice.txt`. The answers use this voice.
4. Double-click `start.command`. The first start downloads the two speech models. `stop.command` ends the program.

To test without the board and the speaker: `venv/bin/python hey_claude.py some_question.wav` (16 kHz, 16 bit).

## The light on the ESP32-S3

| Light | Meaning |
|---|---|
| off | not connected to the Mac |
| blue | connected and waiting |
| green, breathing | in a talk, from "Hey Claude" to the end |

## What we learned

- The ESP32-S3's built-in microphone converter gives only noise when another chip makes the clock. Reading the raw bits and converting them in our own program gives clean sound.
- After each start, one of the two microphones may carry hiss, and not always the same one. The program uses the quieter one.
- The board runs on the speaker's clock. It hears nothing while the speaker has no power.

## Files

| Where | What |
|---|---|
| `esp32/main/main.c` | reads the microphones, finds speech, sends it |
| `esp32/main/wake.cc` | runs the "Hey Claude" model |
| `esp32/main/net.c`, `light.c` | Wi-Fi and the light |
| `macbook/hey_server.py` | takes the speech from the board |
| `macbook/hey_claude.py` | the talk: name, question, answer, speaker |
| `macbook/parts.py`, `voice.py` | Claude, and speech to text and back |

## Thanks

The "Hey Claude" model in `esp32/model/` is by TaterTotterson, from [Tater-Wake-Words](https://github.com/TaterTotterson/Tater-Wake-Words), under the MIT license in that folder.

This is a hobby project. It is not made or supported by Google or Anthropic. MIT license.
