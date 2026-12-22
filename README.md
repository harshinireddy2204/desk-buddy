<div align="center">

# Desk Buddy

**Meet Zoro: a 3D printed desk robot that talks, plays games and hates being shaken.**

<img src="docs/demo.gif" width="320" alt="Zoro being petted, shaken, and winning at Rock Paper Scissors">

[![License: GPL v3](https://img.shields.io/badge/license-GPLv3-3C97FF.svg)](LICENSE)
![Board](https://img.shields.io/badge/board-ESP32--S3-07080F.svg)
![Language](https://img.shields.io/badge/firmware-C%2B%2B-07080F.svg)

</div>

Zoro is a little astronaut with a round AMOLED face. Say "Hey Zoro" and he answers out loud, looks things up on the web, sets timers and plays music. Pet him and he melts. Shake him and he gets dizzy.

| Says hello | Checks the weather | Searches the web | Beats you at games |
|:---:|:---:|:---:|:---:|
| <img src="docs/hello.jpg" width="190" alt="Zoro introducing himself"> | <img src="docs/weather.jpg" width="190" alt="Zoro giving the weather"> | <img src="docs/search.jpg" width="190" alt="Zoro searching the web"> | <img src="docs/games.jpg" width="190" alt="Rock Paper Scissors score"> |

## What he can do

- **Talk:** live voice conversation through the OpenAI Realtime API. You can keep chatting for a few seconds without saying his name again.
- **Know things:** weather, time, and live web search for news, scores and facts
- **Help out:** timers, a daily alarm, volume and more, all by voice
- **Play music:** YouTube songs through your PC, plus built-in tunes and internet radio
- **Feel things:** touch, tilt, shakes and sound all change his expression
- **Play games:** Rock Paper Scissors, Tic Tac Toe, dice and a reflex test
- **Speak through your PC:** no working speaker needed. Any browser on your Wi-Fi can be his voice.
- **Update over Wi-Fi:** no cable after the first flash

## What you need

| Part | Notes |
|---|---|
| Waveshare ESP32-S3-Touch-AMOLED-1.75 | Standard version. Has the screen, touch, microphones and motion sensor built in. |
| USB-C data cable | Slim plug, 12 mm wide or less |
| White and black PLA | About 120 g white and 60 g black |
| Super glue | For the black parts |
| OpenAI API key | Pay as you go. Set a monthly limit. |
| YouTube Data API key | Optional. Makes song search faster and more reliable. |

No soldering.

## Build one

### 1. Print

Print everything in [`hardware/print`](hardware/print), 0.20 mm layers, no supports.

| File | Color |
|---|---|
| `1_helmet.3mf` | White, with black ear caps |
| `2_visor_ring.3mf` | Black |
| `3_body_white.3mf` | White |
| `4_black_parts.3mf` | Black (boots, backpack, chest plate) |
| `5_charging_dock_optional.3mf` | Black |

### 2. Assemble

![Assembly steps](docs/assembly.png)

Be gentle with the tiny speaker wire. Ask me how I know.

### 3. Flash

1. Install [VS Code](https://code.visualstudio.com/) with the PlatformIO extension.
2. Open the `firmware` folder in it.
3. Plug in the board and click **Upload**.

Not in Massachusetts? First change the three "Home" lines in [`firmware/src/config.h`](firmware/src/config.h).

### 4. Set up

1. On your phone, join the Wi-Fi network `Zoro-Setup` (password `zoro1234`).
2. The setup page opens by itself. If not, go to `http://192.168.4.1`.
3. Enter your Wi-Fi (2.4 GHz), OpenAI key and name. **Change the page password too**, since the default one is public.
4. Zoro restarts. Say "Hey Zoro"!

To use your PC as his speaker, open `http://<Zoro's IP>/speaker` and press Start. His IP address is on his Wi-Fi screen.

## Controls

| Do this | Zoro does |
|---|---|
| Say "Hey Zoro" | Listens and answers |
| Hold his face, or press BOOT | Listens without the wake word |
| Pat | Smiles. Keep patting for heart eyes. |
| Shake | Gets dizzy |
| Swipe left or right | Opens the apps |
| Swipe up | Opens the clock |
| Swipe down | Changes brightness |

## Privacy

Please read this before you put one on your desk.

- **While "Hey Zoro" is on, the microphones stream to OpenAI all the time.** The wake word is recognized in OpenAI's transcript, not on the chip. That also uses API credit.
- Turn "Hey Zoro" off in his Talk app to stream only after you hold his face or press BOOT.
- Your keys and Wi-Fi password are saved on the robot, unencrypted. They are never in this repo.
- The settings page uses plain HTTP. Keep Zoro on a home network you trust.
- Zoro's voice is AI generated.

## How it works

```mermaid
flowchart LR
  Mic[Microphones] --> ESP[ESP32-S3]
  ESP <-->|24 kHz voice over WebSocket| AI[OpenAI Realtime]
  AI -->|tool calls| Tools[Timers, weather, web search, music]
  ESP --> Eyes[AMOLED eyes]
  ESP -->|Wi-Fi| PC[PC speaker page]
  PC --> YT[YouTube player]
```

| Folder in `firmware/src` | What it does |
|---|---|
| `ai` | Voice conversation, tools, wake word and echo filters |
| `audio` | Speaker, microphones, robot sounds, tunes, radio |
| `face` | Eyes and personality |
| `apps` | Launcher, clock, timer, games, settings |
| `net` | Wi-Fi, weather, settings page, PC speaker |
| `hal` | Screen, touch, motion, battery |
| `core` | Logs, saved settings, clock helpers |

### The bug that taught me the most

Zoro's speaker wire broke, so I streamed his voice to a browser instead. It hissed, clicked and talked over itself. The causes:

- **Hiss:** audio was converted from 24 kHz to 16 kHz and back. Now everything runs at 24 kHz.
- **Clicks:** the browser played hundreds of tiny clips. Now it is one continuous player with a small buffer.
- **Bursts:** the ESP32's Wi-Fi was napping between packets. Now it stays awake.
- **Overlap:** interrupting him cleared the robot's queue but not the browser's. Now it clears both.

## Changing the 3D model

The shapes are Python code in [`hardware/cad`](hardware/cad):

```bash
pip install -r requirements.txt
python build_zoro_v2.py output
```

This makes the body and the black parts. The helmet and visor ring in `hardware/print` have a later neck fit fix that is not in the scripts, so use those files as they are.

## Credits

- Early versions of the firmware were built on [Lumo](https://github.com/Aymo/Lumo) by Aymo (GPL-3.0). It has since been restructured and extended, and it stays GPL-3.0.
- Inspired by Creative Chance's Deskimon. Zoro's body is an original design, and this project is not affiliated with Deskimon.
- Built with AI (Claude) as a pair programmer.
- Libraries are listed in [THIRD_PARTY.md](THIRD_PARTY.md).

## License

[GPL-3.0](LICENSE). Build one, change it, share it, and keep it open. Bundled libraries keep their own licenses.

Made by [Harshini Reddy](https://www.linkedin.com/in/harshini-reddy22) in Massachusetts. What should Zoro learn next? Open an issue!
