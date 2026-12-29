# Hey Claude, on a 2016 Google Home

English | [中文](README.zh.md)

This guide turns a first-generation Google Home into a speaker that answers to "Hey Claude". You open it, solder four wires to points that are already on its board, and connect a small ESP32-S3 board. "Hey Google" still works afterwards.

Nothing in the speaker is replaced, and its locked software is not touched. Follow the pictures from step 1 to step 27.

<img src="pictures/speaker.jpg" width="380" alt="The finished speaker: an ESP32-S3 held on a Google Home by a rubber band">

[Watch it work (video, 112 seconds)](https://x.com/EMDCYY/status/2137790864726352369)

## Contents

- [How it works](#how-it-works)
- [What you need](#what-you-need)
- [Part 1. Open the speaker](#part-1-open-the-speaker) (steps 1 to 5)
- [Part 2. Find the microphone signals](#part-2-find-the-microphone-signals) (steps 6 to 9)
- [Part 3. Make a hole for the wires](#part-3-make-a-hole-for-the-wires) (steps 10 to 13)
- [Part 4. Solder the four wires](#part-4-solder-the-four-wires) (steps 14 to 19)
- [Part 5. Set up the ESP32-S3 and the Mac](#part-5-set-up-the-esp32-s3-and-the-mac) (steps 20 to 23)
- [Part 6. Close it and talk](#part-6-close-it-and-talk) (steps 24 to 27)
- [If something does not work](#if-something-does-not-work)

## How it works

<img src="pictures/en/00_how.jpg" width="460" alt="The path of a question: microphones, ESP32-S3, Mac, Google Home">

1. The Google Home runs its two microphones all the time, because it waits for "Hey Google". The ESP32-S3 reads the same clock and sound lines. It only reads them and never drives them.
2. A 64 KB model on the ESP32-S3 waits for "Hey Claude". Until it hears that, no sound leaves the board. Then the board sends the speech over the home Wi-Fi to a Mac.
3. The Mac turns the speech into text (Qwen3-ASR) and checks that "Hey Claude" was really said. If not, the sound is thrown away.
4. The words go to Claude through the Claude Code CLI. Claude may search the web and can do nothing else.
5. The Mac turns the answer into speech (Qwen3-TTS), and the Google Home plays it as a normal Google Cast speaker.

A follow-up within six seconds after an answer needs no "Hey Claude". Sound is never saved.

## What you need

**Parts**

- Google Home, first generation (2016), with its power supply
- ESP32-S3 development board with 4 MB flash or more and a built-in Wi-Fi antenna (ours is an ESP32-S3-N16R8 board)
- four male-to-female jumper wires in four colors
- rubber band
- Mac with Apple silicon, with [Claude Code](https://code.claude.com) installed and signed in (ours is an M4 Pro with 24 GB of memory)

**Tools**

- Torx screwdrivers T6, T7 and T8 with a long, thin shaft
- soldering iron and solder
- multimeter
- small drill, larger drill, and a grinding ball or some sandpaper
- hot glue gun
- vacuum cleaner

**Two safety rules**

1. Unplug the speaker before you solder, drill, or move a wire.
2. Never connect the red 5 V wire and a USB cable to the ESP32-S3 at the same time. Each of them is a power supply, and only one may feed the board.

## Part 1. Open the speaker

### Step 1. Pull off the cloth base

<img src="pictures/en/01_base.jpg" width="560" alt="The speaker upside down, next to its cloth base">

Unplug the power. Hold the white top with one hand and pull the cloth base straight off with the other. Only magnets hold it, so no tool is needed. Put the speaker upside down on a soft mat.

### Step 2. Take out the four long screws

<img src="pictures/en/02_screws.jpg" width="560" alt="A long screwdriver in the gap between the black body and the white shell">

The black body sits inside the white shell. Look into the gap between them. Four long black screws sit deep down there, near the edge of the shell. Several other screws are easier to see on the bottom. Leave those alone.

Use the largest Torx bit that fits the screw (T6, T7 or T8), and check that its shaft is long and thin enough to reach all the way down. A bit that is too small ruins the screw head. Keep these four screws in their own pile.

### Step 3. Lift the shell slowly and free the ribbon cable

<img src="pictures/en/03_ribbon.jpg" width="560" alt="The socket of the ribbon cable on the main board">

Lift the shell only a few centimeters and stop. A wide orange ribbon cable still connects the shell to the main board, and a quick pull tears it.

Find the socket on the main board where the cable ends. It has a small latch. Flip the latch up with a fingernail, and the cable slides out without force. Now the shell comes off.

### Step 4. Take out the main board

<img src="pictures/en/04_mainboard.jpg" width="420" alt="The main board with its five screws and three connections">

Take off the black rubber ring, then the black cover (four short black screws). The main board lies under it.

Unplug the white loudspeaker plug and the small flat cable at the lower end. Then take out the five screws marked in green and lift the board out.

All five are white screws. In our picture the top two are black because we mixed them up. That is why the next step matters.

### Step 5. Lay out the parts and sort the screws

<img src="pictures/en/05_parts.jpg" width="420" alt="All parts of the speaker on a cutting mat, with the screws in piles">

You now have the body with the loudspeaker, the main board, the white shell, the rubber ring, and the black cover. The round top board stays glued inside the shell. Leave it there.

Put the screws in three piles and take a photo of them:

| Screws | Where they belong |
|---|---|
| 4 long black | shell |
| 4 short black | black cover |
| 5 white | main board |

## Part 2. Find the microphone signals

### Step 6. Look at the top board

<img src="pictures/en/06_topboard.jpg" width="560" alt="The top board with its two microphones and the group of test points">

Look into the white shell. The top board carries the lights and the two microphones. Next to one microphone is a group of round copper dots. They are called test points. The factory uses them to check the board, and we use four of them.

### Step 7. Find the four test points

<img src="pictures/en/07_testpoints.jpg" width="560" alt="Test points TP4, TP5, TP6 and TP17">

The names are printed next to the dots.

| Test point | Printed name | What it carries | Our wire |
|---|---|---|---|
| TP6 | PDM_DO0 | sound of both microphones | white |
| TP5 | PDM_CLK1 | clock of the microphones, 2.05 MHz | brown |
| TP17 | PWR_5P0 | 5 V | red |
| TP4 | GND | ground | black |

The clock tells the microphones when to send the next bit. The ESP32-S3 needs both lines, because the clock also says when to read the sound.

### Step 8. Connect everything on the table

<img src="pictures/en/08_open_test.jpg" width="560" alt="The open speaker on the table, connected again for a test">

Before you change anything, check that the open speaker still works. Connect it again without screws:

1. Ribbon cable. The end marked TOP goes to the top board, and the end marked MLB goes to the main board. Close the latch.
2. White loudspeaker plug.
3. Power, last of all.

Ask "Hey Google" something. If it does not answer, unplug the power and push the ribbon cable in again, straight and all the way, before you go on. While the power is on, keep metal away from the boards.

### Step 9. Measure the 5 V

<img src="pictures/en/09_measure.jpg" width="560" alt="A multimeter shows 5.02 V between TP17 and TP4">

The speaker runs on 16.5 V, but the ESP32-S3 needs 5 V. The name of TP17 promises 5 V. Measure it before you trust it. Set the multimeter to DC volts, put the black probe on TP4 and the red probe on TP17. We read 5.02 V. Watch it for a while. It has to stay there when the speaker is silent and when it talks.

It does stay there, and there is a good reason. The speaker has to hear "Hey Google" at any moment, so its microphone board never switches off.

Then move the red probe to TP5 and to TP6. We read about 1.66 V on both. These lines jump between 0 and 3.3 V about half of the time each, and the meter shows the average. The ESP32-S3 can read 3.3 V signals directly.

The dots are close together. Do not let the probe touch two of them at once. If your numbers are different, stop here and do not connect the ESP32-S3.

## Part 3. Make a hole for the wires

### Step 10. Drill a small hole

<img src="pictures/en/10_small_hole.jpg" width="560" alt="A small drill at the side of the shell, next to the test points">

Unplug the power and take the main board off the ribbon cable. Fold the cable to the other side of the shell.

Choose a place on the side of the shell right next to the four test points, so that the wires stay short. Drill from the outside with the small drill. Go slowly, and hold the shell so that the drill cannot jump onto the top board when it comes through.

### Step 11. Make it wider

<img src="pictures/en/11_big_hole.jpg" width="560" alt="A larger drill makes the hole wider">

Use the larger drill in the same hole, with slow turns and little pressure. The hole is big enough when four wires fit through side by side.

### Step 12. Smooth the edge

<img src="pictures/en/12_smooth.jpg" width="560" alt="A pink grinding ball next to the hole in the white shell">

A sharp plastic edge can cut into the wires. Go around the hole with a grinding ball, or with a small roll of sandpaper.

### Step 13. Vacuum the dust

<img src="pictures/en/13_vacuum.jpg" width="560" alt="A vacuum cleaner nozzle inside the shell">

Vacuum the inside of the shell and brush the corners. Clean the four test points and the ribbon cable especially well. Solder does not stick to dusty copper, and dust in the socket gives a bad connection.

## Part 4. Solder the four wires

### Step 14. Choose the jumper wires

<img src="pictures/en/14_jumpers.jpg" width="560" alt="Four jumper wires, with pins at one end and sockets at the other">

Take four jumper wires with a pin (male) at one end and a socket (female) at the other. Use one color for each signal, and keep the colors the same on both boards. Short wires are better, because the clock runs at 2 MHz. Ours are under 15 cm.

### Step 15. Cut them in the middle

<img src="pictures/en/15_cut.jpg" width="560" alt="The eight halves: four with sockets, four with pins">

Cut each wire in the middle. The halves with pins go to the speaker, and the halves with sockets go to the ESP32-S3. The plugs then sit between the two, so you can take the board off at any time, to repair it or to use it for something else.

### Step 16. Strip and tin the ends

<img src="pictures/en/16_strip.jpg" width="560" alt="The cut ends with 2 to 3 mm of bare wire">

Strip 2 to 3 mm from every cut end and twist the strands. Heat the end with the iron and let a little solder flow into it. This is called tinning, and it makes the next step much easier.

### Step 17. Solder the wires to the test points

<img src="pictures/en/17_solder.jpg" width="560" alt="Four wires soldered to TP6, TP5, TP17 and TP4">

Take the four halves with pins. Push their bare ends through the hole from the outside, so that the pins stay outside.

Solder one wire at a time:

1. Put a small drop of solder on the test point.
2. Hold the tinned wire on the drop.
3. Touch it with the iron for a second or two, until both melt together.
4. Take the iron away and hold the wire still until the solder is hard.

White goes to TP6, brown to TP5, red to TP17, and black to TP4.

Now check your work without power. Set the multimeter to the beep test. Touch any two of the four pins outside. There must be no steady beep, above all between red and black. (One short chirp is fine.) Then touch a pin and its own test point. Now it must beep.

### Step 18. Put hot glue over the joints

<img src="pictures/en/18_glue.jpg" width="560" alt="Clear hot glue covers the four joints">

A small pull on a wire can tear the copper dot off the board. Cover the four joints and the first bit of wire with hot glue. Keep the glue away from the microphone and the ribbon cable socket.

### Step 19. Check the outside

<img src="pictures/en/19_pins_out.jpg" width="560" alt="Four wires with pins come out of the side of the shell">

Four pins now come out of the shell. From here on, the red pin carries 5 V whenever the speaker has power. Do not let it touch the black pin. If you leave the wires open for a while, put a piece of tape around each pin.

## Part 5. Set up the ESP32-S3 and the Mac

### Step 20. Solder the other halves to the ESP32-S3

<img src="pictures/en/20_esp32.jpg" width="560" alt="Four wires on the pins 13, 14, 5V and G of the ESP32-S3">

The names are printed on the board. On ours, all four pins are next to each other near the USB sockets.

| Wire | ESP32-S3 pin | Speaker |
|---|---|---|
| brown | 13 | TP5, clock |
| white | 14 | TP6, sound |
| red | 5V | TP17 |
| black | G | TP4, ground |

Do the beep test again between 5V and G. There must be no steady beep.

### Step 21. Set up the Mac

<img src="pictures/en/21_addresses.jpg" width="560" alt="Which address goes into which file">

Download the project and install the libraries:

```
git clone https://github.com/xinliulab/hey-claude-google-home.git
cd hey-claude-google-home/macbook
python3 -m venv venv
venv/bin/pip install -r requirements.txt
```

We use Python 3.12.

Three devices have to find each other on your Wi-Fi. Write their addresses into two files, as in the picture. The numbers there are examples.

- **Google Home:** in the Google Home app, open the speaker, then its settings and device information.
- **Mac:** open System Settings, then Wi-Fi, then the details of your network.

In your router, give both of them a fixed address, so that the numbers stay the same. In `settings.py`, also set your city, which Claude uses for questions about the weather.

The answers need a voice. Record a few seconds of your own voice as `voice.wav`, and write the words you said into `voice.txt`. Use another person's voice only with their permission.

Double-click `start.command`. The first start downloads the two speech models, about 5.6 GB. When the window says `waiting for the board`, the Mac is ready. `stop.command` ends the program.

You can test the Mac before the board is ready: `venv/bin/python hey_claude.py some_question.wav` (a recording that begins with "Hey Claude", 16 kHz, 16 bit).

### Step 22. Load the program into the ESP32-S3

<img src="pictures/en/22_usb.jpg" width="560" alt="The ESP32-S3 on a USB cable, with the red wire unplugged">

**Take the red wire off first.** Then plug the USB cable into the socket marked COM. If you want to connect the other three wires already, plug in USB first and give the speaker power second.

Install [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) 5.5 and open a terminal in which `idf.py` works. Check that the address of your Mac is in `esp32/main/config.h`. On a Mac, `ls /dev/cu.*` shows the port of the board.

```
cd esp32
idf.py build
idf.py -p YOUR_PORT flash
```

Now give the board your Wi-Fi. It has to be a 2.4 GHz network. The password goes straight to the board and is saved nowhere else.

```
cd ../macbook
venv/bin/python wifi_to_board.py
```

At the end it should say `The board is on the Wi-Fi and connected to the Mac.`

### Step 23. Run it on the speaker's own power

<img src="pictures/en/23_power.jpg" width="560" alt="All four plugs connected and the red power light on the ESP32-S3 is on">

Unplug the power of the speaker and take the USB cable off. Connect all four plugs, color to color, and the loudspeaker. Then give the speaker power.

A small red light on the ESP32-S3 shows that it gets its 5 V from the speaker. After it has joined the Wi-Fi, the color light turns blue. Say "Hey Claude" and a question. Do this test now, while everything is still open and easy to repair.

## Part 6. Close it and talk

### Step 24. Put the speaker back together

<img src="pictures/en/24_close.jpg" width="420" alt="The parts, numbered in the order in which they go back">

Unplug the power and the four plugs. Then go backwards through part 1:

1. Main board: five white screws, the loudspeaker plug, and the small flat cable.
2. Black cover: four short black screws.
3. Rubber ring.
4. Ribbon cable into the main board, latch closed. Then the shell, with the four long black screws.
5. Cloth base. The magnets pull it into place.

Before you close the black cover, press the loudspeaker wire into its groove. While you lower the shell, watch the four new wires. They must not get caught between the shell and the body.

### Step 25. Fix the ESP32-S3 with a rubber band

<img src="pictures/en/25_band.jpg" width="560" alt="The ESP32-S3 on the side of the speaker, held by a rubber band">

Connect the four plugs again, with the power off. Hold the board against the side of the speaker and put a rubber band around both. The board stays outside, so its Wi-Fi antenna is free, you can see its light, and you can take it off in a few seconds.

### Step 26. Check the power plug

<img src="pictures/en/26_stand.jpg" width="560" alt="A straight power plug sticks out of the bottom; a printed stand gives it room">

With the original power supply, skip this step. We lost ours and took another 16.5 V one out of a drawer. Its straight plug sticks out about 28 mm at the bottom, so the speaker could not stand. We printed a ring-shaped stand with a slot for the cable.

If you use another power supply, compare its voltage and polarity with the original before you plug it in.

### Step 27. Say "Hey Claude"

<img src="pictures/en/27_light.jpg" width="560" alt="Blue light while it waits, green light during a talk">

Give the speaker power and wait for the blue light. Then say "Hey Claude" and your question.

| Color light | Meaning |
|---|---|
| off | not connected to the Mac |
| blue | connected and waiting |
| green, breathing | in a talk, from "Hey Claude" to the end |

## If something does not work

| What you see | What to check |
|---|---|
| No red light on the ESP32-S3 | Red and black plugs, then 5 V between them |
| Red light, but no blue light | Is `start.command` running? Is the address of the Mac right in `config.h`? Is the Wi-Fi 2.4 GHz? |
| Blue light, but "Hey Claude" does nothing | The window on the Mac. `no microphone clock` means that the brown wire has no contact or the speaker has no power |
| Green light, but no answer from the speaker | The address of the Google Home in `settings.py` |
| "Hey Google" stopped working | The ribbon cable. Push it in straight and close the latch |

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

This is a hobby project. It is not made or supported by Google or Anthropic. Opening the speaker is at your own risk. MIT license.
