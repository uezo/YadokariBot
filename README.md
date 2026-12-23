# YadokariBot

**English** | [日本語](README_ja.md)

![YadokariBot](docs/hero.jpg)

A palm-sized hermit crab robot that walks on four legs and wears a paper cup as its shell. All 3D files and firmware are open source.

## ✨ Features

- 🐾 **Walks on four legs** — Moves forward, backward and turns left or right. Each leg has its own servo, so it can also wave, sit and strike poses.
- 🐚 **Swappable paper cup shells** — Draw on a paper cup and slip it on. Swap the mounting ring (the crown) to fit different cup sizes.
- 😊 **Expressive eyes and gestures** — Its eyes glance around and blink. Cradle it in your palm and it wiggles its front legs.
- 🛠️ **No-solder assembly** — The base build uses off-the-shelf modules, 3D-printed parts, screws and plug-in cables.
- 🧩 **Easy to expand** — Add shell lighting or voice interaction later. You can also wire up a touch sensor and program it to smile when petted.

https://github.com/user-attachments/assets/58d83a43-7c91-4c27-a944-04e549a3bf8a

## 🚀 Quick Start

Let’s get the base build walking. Your computer supplies power over USB and steers the robot over Bluetooth—no Wi-Fi setup or code edits required.

### What you’ll need

| Role | Part | Qty |
| --- | --- | ---: |
| Brain | Choose one M5Stack controller<br>[AtomS3R](https://shop.m5stack.com/products/atoms3r-dev-kit) (C126 or [C126-V1B](https://shop.m5stack.com/products/atoms3r-dev-kit-with-0-85-inch-screen-8mb-psram-v1b))<br>[AtomS3R Ext](https://shop.m5stack.com/products/atoms3r-proto-kit-without-screen) (C126-EXT)<br>[AtomS3R Cam](https://shop.m5stack.com/products/atoms3r-camera-kit) (C126-CAM) **tested on YadokariBot** | 1 |
| Eyes | [Unit Glass2](https://shop.m5stack.com/products/glass-2-unit-w-1-51inch-transparent-oled) (U158-B) | 1 |
| Servo driver | [Unit 8Servos2-I2C](https://shop.m5stack.com/products/8-channel-servo2-i2c-unit-stm32g031) (U222) | 1 |
| Legs | [FEETECH FS0307](https://www.pololu.com/product/3420) servo | 4 |

- Two Grove cables and one USB-C data cable
- Four single-arm horns supplied with the FS0307 servos
- Screws supplied with the FS0307 servos (outside diameter × length under the head)
  - Four short screws for the horns (likely 1.6 × 3 mm)
  - Eight long screws for the servo covers (likely 1.6 × 5 mm)
- Two crown screws, **purchased separately** (**M2.5 × 6 mm** recommended)
- One 7 oz paper cup (about 68 mm across the inside of the rim and 80 mm tall)

### 1. Upload the firmware

Choose **Code → Download ZIP** to download and unzip the repository, then connect the Atom to your computer with a USB-C data cable.

Follow the steps below—or if you’re unfamiliar with PlatformIO, just ask your AI agent to flash the firmware in `examples/firmware` for you.

1. Install the [PlatformIO IDE extension](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide) in [VS Code](https://code.visualstudio.com/).
2. Choose **File → Open Folder**, select `examples/firmware` and wait for PlatformIO to finish setting up.
3. Click **→ (PlatformIO: Upload)** in the bottom bar. Once you see **SUCCESS**, unplug USB.

### 2. Assemble the robot

Load the [STL files](hardware/stl/) into your 3D printer’s slicer. Arrange and print **one body, four legs, one crown and two servo covers**.

If you use Bambu Studio, you can open [yadokari-bot.3mf](hardware/yadokari-bot.3mf) instead. It includes the part layout and print settings. Print both plates.

Clear filament works well for the crown if you plan to add LEDs.

Follow the [assembly video (1:28)](hardware/renders/yadokari-bot-assembly-en.mp4) and the wiring diagram below. Pass each 3-pin plug through the window behind the post before seating the servo. On each side, place one cover over the front and rear servos, then secure the cover and both servos together with four screws. After wiring, center the servos via USB-C and unplug the cable before fitting the horns and legs.

See the [assembly guide](hardware/README.md) for print settings, cable routing and connector orientation.

https://github.com/user-attachments/assets/654ee5ed-4ee1-45df-b60d-2bda238f3fe1

![Wiring diagram](hardware/renders/yadokari-bot-wiring-en.png)

### 3. Get walking

Use **YadokariDeck**, the included browser remote, to steer your robot.

1. Place the robot in the middle of your desk and reconnect USB, leaving some slack in the cable.
2. Turn on Bluetooth on your computer and open `tools/yadokari_deck/index.html` from the unzipped folder in **Chrome** (just double-click if Chrome is your default browser).
3. Click **Connect**, select **YadokariBot** and wait for **BLE online**.
4. **Hold the joystick halfway up for a few seconds.** It starts walking on all four legs. Release to stop.

Wait a few seconds after it stops, then gently cradle it in your palm. When it feels your hand sway, it wiggles its front legs.

### 4. Calibrate the legs

If the robot rocks on a flat surface, fine-tune its leg angles in YadokariDeck.

1. Open **Settings → Leg trim**, press **Stop & center** and wait for the legs to settle.
2. Use **Out +** and **− In** to adjust one leg at a time in 1° steps (up to ±15°). Moving out brings a front leg forward or a rear leg back.
3. Press opposite corners gently in turn to check for rocking. Try a short walk, press **Stop & center** again and choose **Save to robot**.

## 🧩 Expansion guide

The base build is fun on its own, and you can add parts to make the shell glow or respond to your voice. Combine LED lighting with voice interaction, and saying “switch to candlelight” lights up the shell.

### Build budgets and parts prices

| Feature | Parts and prices | Estimate |
| --- | --- | ---: |
| Base build | AtomS3R Cam \$19.95, Glass2 \$21.50, U222 \$12.95 and four servos for \$39.80 | \$94 |
| [Battery power](#-battery-power) | [DTP673450-2P(PHR)](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6APF) (2400 mAh) \$21.81 and [PowerBoost 1000C](https://www.adafruit.com/product/2465) \$19.95 | +\$42 |
| [Voice interaction](#-voice-interaction) | [Atomic Echo Base](https://shop.m5stack.com/products/atomic-echo-base-with-microphone-and-speaker) (A149) \$5.95, Wi-Fi and an AIAvatarKit server | +\$6 |
| [LED lighting](#-led-lighting) | [Unit RGB LED](https://shop.m5stack.com/products/sk6812-rgb-led-flex-strip) (A035, 10 cm, 15 LEDs) \$4.95 and an adapter cable | +\$5 |
| [YadokariStick](#-yadokaristick) | M5StickC Plus \$19.95 and a joystick HAT \$8.50 | +\$28 |

| Build | Robot | With YadokariStick |
| --- | ---: | ---: |
| Base | \$94 | \$123 |
| Base + LEDs | \$99 | \$128 |
| Base + voice | \$100 | \$129 |
| Base + voice + LEDs | \$105 | \$134 |
| Base + battery | \$136 | \$164 |
| Base + voice + LEDs + battery | \$147 | \$175 |

Estimates use December 2026 prices and ¥160 per USD for the battery. Totals are rounded after adding the parts. Cables, adapters, printed parts, fasteners, the cup, shipping and service fees are extra.

### 🔋 Battery power

Go cordless with an onboard battery. See the installation video (1:16) and wiring diagram in the [assembly guide](hardware/README.md#add-the-led-strip-and-battery).

Check the [power guide](docs/power.md) before buying a battery.

### 🎤 Voice interaction

Try the Japanese voice commands “こっちおいで” (come here) to make it walk forward and “おすわり” (sit) to make it crouch. It replies with short Morse beeps, expressive eyes and gestures. You can also give it a speaking voice. (It walks in the direction it’s facing and doesn’t track where your voice comes from.)

1. Power down and stack the Atom on the Echo Base. Start the [AIAvatarKit](https://github.com/uezo/aiavatarkit) server using the [setup instructions below](#server-example-and-connection-settings).
2. In YadokariDeck settings, save the **Wi-Fi** credentials (2.4 GHz) and **WebSocket** URL separately. For a local server, enter `ws://<server-ip>:8000/ws`, replacing `<server-ip>` with your computer’s LAN address.
3. **Restart the robot after first setting the server.** Reconnect YadokariDeck, open settings and check for **Connected** under both Wi-Fi and WebSocket.
4. Press and hold **Hold to talk** to request recording immediately. When you see **Speak now**, speak into the robot and release to send. For continuous input, tap **Mic OFF** to switch to **Mic ON**.

> Use a trusted network. BLE allows control, microphone access and settings changes without authenticated pairing. `ws://` is unencrypted, and the sample does not verify the server certificate over WSS. Keep `secrets.h` and `.env` private.

#### Server example and connection settings

**First run** — Install Python 3.11 and Git, then run these commands from the repository root. This installs AIAvatarKit from the latest commit on `main`. The default Morse beeps work without VOICEVOX or Piper.

```sh
cd examples/server
python3.11 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
```

On Windows PowerShell, use `py -3.11 -m venv .venv` and `.\.venv\Scripts\Activate.ps1` for the two virtual environment commands.

Copy `.env.example` to `.env` and set `OPENAI_API_KEY`. Both modes use the OpenAI API to recognize speech and generate replies. Check that your account can use the `OPENAI_MODEL` in `run.py`.

**Start the server** — In `examples/server`, activate the virtual environment and run the following command.

```sh
python -m uvicorn run:app --host 0.0.0.0
```

The admin panel at `http://<server-ip>:8000/admin` exposes conversation logs and settings without a password by default. Use a trusted network. To enable Basic authentication, set `ADMIN_USERNAME` and `ADMIN_PASSWORD` in `.env`, uncomment the `authenticator` block at the end of `run.py` and restart the server.

**Optional spoken replies** — Stop the server and run these commands in the same virtual environment. Speech mode loads all three Piper voices (about 190 MB) at startup, even for Japanese-only conversations.

```sh
python -m pip install -r requirements-speech.txt
python -m piper_tts.download_voices --download-dir piper_voices en_GB-cori-medium zh_CN-huayan-medium ko_KR-kss-medium
```

Set `VOICE_MODE=speech` in `examples/server/.env`. Install [VOICEVOX](https://voicevox.hiroshiba.jp/), start it on port 50021, then restart the server with the Uvicorn command above. Japanese and untagged replies use VOICEVOX. English, Chinese and Korean use Piper. Other language codes fall back to the English voice.

To switch back, set `VOICE_MODE=morse` and restart the server. Morse is also the default if you leave the setting out. For optional Muse integration, see `examples/server/MUSE.md`.

To configure the firmware at build time, copy [secrets.h.example](examples/firmware/src/secrets.h.example) to `secrets.h` in the same directory. Set `WIFI_SSID`, `WIFI_PASS` and `WS_HOST` (hostname or IP only), and adjust `WS_PORT` (default 8000), `WS_USE_SSL` (default `false`) and `WS_PATH` (default `/ws`). **Settings saved on the robot take precedence.** The firmware initializes audio if a server host is configured at startup.

**Saved to robot** confirms storage—check for **Connected** on both the Wi-Fi and WebSocket headings to verify the connection. If you see **SSID not found**, check the network name and frequency band (2.4 GHz). If only Wi-Fi is connected, check the server URL.

The fields stay filled across reconnects to the same robot, so you can resend Wi-Fi settings to retry. Leaving the page or connecting to a different robot clears them; credentials are never stored in browser storage.

#### Push-to-talk, continuous input and troubleshooting

- **Push-to-talk** — YadokariDeck stops manual driving before recording (a motion started by voice can continue). Releasing sends a single audio `invoke` that skips server voice activity detection. Recordings under 0.2 seconds or interrupted by disconnection are discarded. Recording submits automatically at 30 seconds, on a tab change or when opening settings.
- **Continuous input** — The mic streams `data` frames and pauses during playback. Holding B leaves this mode active. Muting can send up to four seconds of silence to finish the last turn.
- **No response** — Enable `debugLog` and check USB serial. `[PTT] busy` means another request is pending, `offline` means the server is disconnected and `invoke=sent` confirms transmission. If YadokariStick shows **Release** before **Speak now**, let go and try again.
- **Diagnostics** — `[AudioIn]` shows input levels (`peak`, `rms`) and frame counts (`sent`, `failed`, `silence`). `[WS] pong` reports the ping interval and round-trip time on the first reply, when the interval changes or when a round trip takes at least one ping interval.

### 💡 LED lighting

Light up the shell from the inside. See the installation video (1:16) and wiring diagram in the [assembly guide](hardware/README.md#add-the-led-strip-and-battery).

Choose **LED → Candle** in YadokariDeck and each of the 15 LEDs flickers to its own rhythm. Try **Gaming** for a moving rainbow, **Comet** for a shooting star or **Breathe** for a slow glow. Pick a color and tap a number to toggle an individual LED.

### 🎮 YadokariStick

**YadokariStick** is a handheld BLE remote. Click the joystick to open the menu, and press **A** on the home screen to stop. Hold the side button **B** to talk to the robot when voice is set up.

#### Choosing a Stick and adjusting leg trim

Pair an [M5StickC Plus](https://shop.m5stack.com/products/m5stickc-plus-esp32-pico-mini-iot-development-kit) with a [Mini JoyC HAT](https://shop.m5stack.com/products/m5stickc-mini-joyc-hat-stm32f030) or [Joystick HAT](https://shop.m5stack.com/products/m5stickc-joystick-hat). The original [M5StickC](https://shop.m5stack.com/products/stick-c) also works. The Plus is discontinued and the [Plus SE](https://shop.m5stack.com/products/m5stickc-plus-se-mini-iot-dev-kit-esp32-pico) is untested. [StickS3](https://docs.m5stack.com/en/core/StickS3) needs different firmware, and the Mini JoyC HAT doesn’t fit.

To upload the remote firmware, open `tools/yadokari_stick` in VS Code and click **→ (PlatformIO: Upload)**. Push-to-talk requires version 1.12 or later. In 1.14, press A to center, select a leg in **Leg trim**, move up or down in 1° steps and click to apply. Move left to cancel a pending change, and finish with **Save to bot**.

<a id="architecture"></a>

## 🏗️ Architecture

The [example firmware](examples/firmware/src/main.cpp) chooses which devices to use and how the robot reacts, while [YadokariBot](src/YadokariBot.h) coordinates four groups of components. You can add behaviors such as lighting the shell or falling asleep in your hand without modifying the library.

```mermaid
flowchart TB
    Defaults("Defaults + secrets.h<br/>Initial settings") --> Main
    Store("ConfigStore<br/>Saved settings") --> Main
    Main("main.cpp<br/>Settings and devices<br/>Custom behavior")
    Main -->|"bot.begin(config)<br/>bot.update()"| Bot
    Bot("YadokariBot<br/>Setup and updates<br/>Coordination and hooks")

    Bot --- Input("🎮 Input and posture<br/>──────────<br/>InputManager<br/>BleController<br/>PostureMonitor")
    Bot --- Walk("🐾 Walking<br/>──────────<br/>MotionController<br/>CrawlGait<br/>BodyAdapter")
    Bot --- Display("🤖 Face and display<br/>──────────<br/>FaceController<br/>DisplayController<br/>DisplayAdapter")
    Bot --- Voice("🎙️ Conversation and audio<br/>──────────<br/>WebSocketClient<br/>MicrophoneInput<br/>SpeakerOutput")

    style Bot fill:#1e3a5f,stroke:#3b82f6,stroke-width:2px,color:#fff
```

### Startup and the main loop

| Component | Role and implementation notes |
| --- | --- |
| [main.cpp](examples/firmware/src/main.cpp) | In `setup()`, prepares `Config`, registers devices and handlers, then calls `bot.begin(config)` once. Each `loop()` reads USB input, calls `bot.update()` and runs the example’s own behaviors. |
| [Config](src/Config.h) | Holds startup settings for hardware, motion, audio and networking. The application and the bot pass each component just the values it needs. |
| [Defaults](src/Defaults.h) | Defines defaults shared by the bot and standalone adapters. |
| [ConfigStore](src/ConfigStore.h) | Stores Wi-Fi, WebSocket and leg trim in separate ESP32 nonvolatile storage (NVS) records. The bot applies connection changes only after a successful save. |
| [YadokariBot](src/YadokariBot.h) | `begin()` copies the configuration, starts the shared I²C bus and initializes registered devices. `update()` processes input and coordinates motion, display, networking and audio. Blocking the loop delays movement and drawing. |

The example starts with defaults, applies `secrets.h` or its [template](examples/firmware/src/secrets.h.example), then calls `ConfigStore::load(config)`. Saved values take precedence. Load them before configuring the devices so the first servo command already includes leg trim.

**Only one `YadokariBot` instance can be active at a time.** Keep objects registered through `useBody()`, `useDisplay()`, `addInput()` and related methods alive until the bot is destroyed. Individual devices can fail to initialize even when `begin()` succeeds; check `isBodyReady()`, `isDisplayReady()` and the other readiness methods.

### Input and posture

Hold the joystick halfway up and YadokariDeck repeatedly sends `M 0.50 0.00` (half forward input and zero turn). Release the stick and it sends `N` to bring all four legs back to neutral.

| Component | Role and implementation notes |
| --- | --- |
| [BleController](src/BleController.h) | Hosts the BLE GATT service. RX accepts commands, TX reports LED state and calibration results, and separate characteristics expose volume, mic and network status. A dropped BLE link does not issue a stop. |
| [InputAdapter](src/InputAdapter.h) | Defines the input interface. Each nonblocking `pollCommand()` call returns at most one command. |
| [InputManager](src/InputManager.h) | Polls up to four adapters in registration order, taking at most eight commands per adapter per update. Skips adapters that failed to initialize. |
| [PostureMonitor](src/PostureMonitor.h) | Uses the IMU to detect flips and recovery and estimate whether the robot is being held. Hand-motion detection pauses until the legs return to neutral and for about 500 ms afterwards (flip detection stays active). |
| [ControlCommand](src/ControlCommand.h) | Represents movement, pose, expression and settings commands in a common format. |
| [ControlCommandParser](src/ControlCommandParser.h) | Parses named `POSE` and `FACE` requests shared by BLE and USB. Single-letter shortcuts differ between inputs. |
| [BleVolume](src/BleVolume.h) | Converts between remote volume percentages and device levels. A remote setting of 100% maps to 200 on the robot. |

`main.cpp` passes USB motion and expression commands directly to `bot.handleControlCommand()`.

### Walking and servos

| Component | Role and implementation notes |
| --- | --- |
| [MotionController](src/MotionController.h) | Selects the highest-priority request and updates joint targets every 20 ms by default. It generates poses and dances and delegates walking and turning to `CrawlGait`. |
| [CrawlGait](src/CrawlGait.h) | Computes support and return angles from forward and turn inputs. Three legs support the body while one moves. Forward order is rear left → front left → rear right → front right. Default minimum four-leg cycles are 1,680 ms for walking and 1,720 ms for turns. |
| [BodyAdapter](src/BodyAdapter.h) | Defines the joint interface. `getJointAngle()` returns the last successfully commanded angle before trim. |
| [Unit8Servos4LegAdapter](src/Unit8Servos4LegAdapter.h) | Trims, clamps, inverts and rounds angles for U222 channels 0–3. The robot has no angle or foot-contact feedback. |
| [LegTrim](src/LegTrim.h) | Holds four trim angles in front-left, front-right, rear-left and rear-right order. Each ranges from −15° to +15°. Positive values open the legs. |

**When motion requests overlap**, the highest active priority wins.

| Priority | Interruption and completion |
| --- | --- |
| 1. `Reflex` | A flip triggers a struggle and discards manual motion. Recovery needs fresh input to start driving again. |
| 2. `ManualControl` | Covers remote and USB control. By default, drive and stop requests hold priority for three seconds after the last command. Poses and dances hold it for ten seconds. |
| 3. `Conversation` | Voice-driven travel and turns last at most ten seconds by default. Untimed crouch and prone poses hold until replaced or stopped. Manual motion, a reflex or WebSocket loss cancels the action permanently. |
| 4. `Autonomous` | Defaults to resting at neutral. In-hand gestures run once at this priority. Enabling `autonomousEnabled` selects a continuous wiggle. |

### Face and display

| Component | Role and implementation notes |
| --- | --- |
| [FaceController](src/FaceController.h) | Manages seven expressions, gaze, blinking and eye movement driven by playback amplitude. An idle expression can only take over the default neutral face. |
| [DisplayAdapter](src/DisplayAdapter.h) | Defines the drawing interface for shapes, text and bitmaps. |
| [Glass2DisplayAdapter](src/Glass2DisplayAdapter.h) | Drives the transparent Unit Glass2 OLED. The face and temporary content share the screen. |
| [DisplayContentRouter](src/DisplayContentRouter.h) | Tries a bitmap, then the renderer registered for `semantic.kind`, then fallback text. |
| [DisplayCanvas](src/DisplayCanvas.h) | Provides a temporary 1-bit canvas in the display’s logical coordinates. |
| [WeatherRenderer](src/renderers/WeatherRenderer.h) | The example registers `renderWeather` with `bot.onDisplayContent("weather", ...)` to draw weather icons and temperatures on `DisplayCanvas`. |
| [DisplayController](src/DisplayController.h) | Copies content and prioritizes warnings over normal information, then the face. Time keeps running while content is covered. |
| [DisplayPresentation](src/DisplayPresentation.h) | Describes image dimensions, frames, timing and priority. A presentation holds up to eight frames totaling 8 KiB. |

### Conversation and audio

The example calls `bot.mapMotion("sit", "crouch")` so the robot crouches when the server sends `sit` in `metadata.motion.name`, and stays seated even after playback ends. `YadokariBot` selects only the first valid motion per response and requests it on the next update (manual control takes priority).

| Component | Role and implementation notes |
| --- | --- |
| [MicrophoneInput](src/MicrophoneInput.h) | Captures 16 kHz, 16-bit mono audio by default. Continuous input queues frames of 512 samples. Push-to-talk buffers up to 30 seconds in PSRAM, then hands the recording to the bot for transmission. |
| [WebSocketClient](src/WebSocketClient.h) | Its network task sends continuous frames as `data` and each push-to-talk recording as one `invoke`. Text and recordings share one pending slot, discarded on disconnect. It decodes incoming audio and images before passing them to the bot. |
| [NetworkStatus](src/NetworkStatus.h) | Tracks live Wi-Fi and WebSocket status separately from the result of each settings save. A successful save can precede a failed connection. |
| [WsHost](src/WsHost.h) | Separates the optional `ws://` or `wss://` prefix from the hostname. |
| [ResponseStreamReader](src/ResponseStreamReader.h) | Tracks responses by `transaction_id` and produces a `ResponseChunk` for start and chunk events. |
| [ResponseChunk](src/ResponseChunk.h) | Carries expressions, motion, control tags and audio format. Silent chunks can carry commands. Check `staleResponse` in custom callbacks. |
| [NameMap](src/NameMap.h) | Resolves face and motion names using aliases registered with `bot.mapFace()` and `bot.mapMotion()` first, then built-in names. |
| [SpeakerOutput](src/SpeakerOutput.h) | Buffers and plays PCM and reports amplitude for the eyes and legs. During playback, the speaker uses the shared I²S bus. In continuous mode, `YadokariBot` resumes capture about 350 ms after playback stops if the server is connected. |
| [ControlTagRouter](src/ControlTagRouter.h) | Dispatches `control_tags` by name as response chunks arrive, before `final`. Display requests in `metadata.display` go to `DisplayContentRouter`. |

## 💻 Building custom firmware

Beyond using `examples/firmware` as-is, you can include `YadokariBot` as a library to build your own firmware.

### Using YadokariBot as a library (minimal example)

The firmware uses Arduino-ESP32 3.3.12 (ESP-IDF 5.5.5) from PlatformIO's `espressif32@8.0.0`. This `platformio.ini` assumes your project and `YadokariBot/` share a parent directory. Adjust `lib_deps` to match your layout.

```ini
[env:atoms3r-cam]
platform = espressif32@8.0.0
board = m5stack-atoms3
framework = arduino
board_build.arduino.memory_type = qio_opi
monitor_speed = 115200
build_unflags = -std=gnu++11
build_flags =
    -std=gnu++17
    -DARDUINO_LOOP_STACK_SIZE=16384
    -DARDUINO_USB_MODE=1
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DBOARD_HAS_PSRAM
lib_deps =
    symlink://../YadokariBot
```

This minimal `src/main.cpp` uses just the legs and the BLE controller. Keep the objects you register with the bot alive for as long as the bot runs.

```cpp
#include <M5Unified.h>
#include <YadokariBot.h>

yadokaribot::Unit8Servos4LegAdapter body;
yadokaribot::BleController ble;
yadokaribot::YadokariBot bot;
bool started = false;

void setup() {
    M5.begin();
    yadokaribot::Config config;
    // Uncomment to load saved leg trim and network settings.
    // yadokaribot::ConfigStore::load(config);
    body.configureSharedBus(config.servoI2cAddr, config.servoInvert, config.servoNeutralDeg, config.legTrimDeg);
    bot.useBody(&body);
    bot.addInput(&ble);
    started = bot.begin(config);
}

void loop() {
    M5.update();
    if (started) bot.update();
    delay(1);
}
```

In [Config](src/Config.h), `minWalkCycleMs` and `minTurnCycleMs` set the minimum time for all four legs to complete a cycle. Increase them to lower the top speed. The default I²C bus uses SDA on G2 and SCL on G1, with Glass2 at `0x3C` and U222 at `0x25`.

### Adding custom behaviors

These examples live alongside `main.cpp` in [examples/firmware/src](examples/firmware/src).

| Example component | How it uses the library |
| --- | --- |
| [HeldIdleBehavior](examples/firmware/src/HeldIdleBehavior.h) | Reads `PostureMonitor` after `bot.update()` and chooses when to fidget, stretch or look sleepy using `bot.motion()` and `bot.face()`. |
| [LedStrip](examples/firmware/src/LedStrip.cpp) | Both `ble.onCommand("PIX", ...)` and `bot.onControlTag("led", ...)` queue a pattern. `ledstrip::update()` applies the latest one in `loop()`. |
| [LegCalibration](examples/firmware/src/LegCalibration.h) | Handles `TRIM` commands from BLE and USB. Preview adjustments at neutral and use `TRIM SAVE` to persist them with `ConfigStore`. |

- **Tasks and connection state** — On the ESP32-S3, WebSocket traffic runs on core 0. Capture and playback use separate tasks on core 1. The network task stays alive during reconnects, so check `bot.isServerConnected()` for a live connection.
- **Callback context** — BLE `onCommand()` runs on the BLE task. WebSocket receive callbacks run on the network task. Strings, JSON and PCM are valid only during the callback. Copy the values you need into a queue and perform I²C writes in `loop()`.
- **Registration** — Register aliases, BLE commands, control tags and display handlers before `bot.begin(config)`. `bot.onResponseChunk()` and `bot.websocket().onResponseChunk()` share one application listener; the latest registration wins.
- **Completion and interruption** — A `final` message can arrive while audio is still playing. Conversation expressions and sound-driven gestures continue until playback drains. A WebSocket `type: "stop"` interrupts the response. To also clear a voice-requested pose and return to neutral, send the motion named `stop`.

### USB serial commands for developers (115200 baud)

| Command | Action |
| --- | --- |
| `i` / `?` | Show status / help |
| `w` / `s` / `a` / `d` | Walk forward / backward / turn left / turn right |
| `n` | Stop and center |
| `c` / `x` / `u` | Crouch / dance / wiggle |
| `POSE wave_hand` / `FACE happy` | Wave the right front leg / smile |
| `TRIM` | Show offsets in front left (FL), front right (FR), rear left (RL), rear right (RR) order |
| `TRIM RL +1` | At neutral, set the rear left offset to +1°. Positive angles open the stance, negative angles close it |
| `TRIM SAVE` / `TRIM UNDO` / `TRIM RESET` | Save all four offsets / restore saved values / preview zero trim |
| `HELD OFF` / `HELD ON` | Pause / resume in-hand reactions |
| `HELD SLEEP 10` | Shorten the time it takes the robot to get sleepy in your hand from 60 seconds to 10. Send `HELD SLEEP 60` or restart to restore the default |
| `GESTURE fidget` | Play one idle gesture. Choose `twitch`, `fidget`, `stretch`, `tuck` or `breathe` |
| `m` / `t Hello` | Toggle microphone mute / send text to the server |

Even with `HELD OFF`, `i` shows `held` and `recent` on the `[Hand]` line. If you see `[Hand] busy`, wait about three seconds after stopping, or finish the conversation, recording or leg adjustment and try again.

## 📚 More to explore

The PlatformIO package includes the library, [example firmware](examples/firmware/src/main.cpp), [YadokariDeck](tools/yadokari_deck/index.html) and [power guide](docs/power.md). The full repository also includes these resources.

- `hardware/README.md` — Print files, assembly videos and wiring diagrams
- [Individual STLs](hardware/stl/) — One body, one crown, four legs and two identical servo covers
- `hardware/yadokari-bot.blend` — Assembled model for Blender
- [YadoCarry](hardware/carry/README.md) — A strap holder and tabletop stand
- `tools/yadokari_stick/README.md` — YadokariStick build instructions and screenshots
- `examples/server/` — Python server example using AIAvatarKit
- `docs/motion.md` and `docs/display.md` — Face, motion and LED tags, plus weather on Glass2
- `docs/architecture.md` — Update order, BLE protocol and response handling

## 🤖 To Kids Who Want to Build Robots

Thanks for taking an interest in YadokariBot!

Building robots is a lot of fun, but some parts of a 3D printer get hot enough to burn you, and connecting wires the wrong way can cause a fire. Always build with a grown-up!

Now, if you'd like to build a robot of your very own, start by putting what you imagine into words or drawings.

“Wouldn't it be cute if its tail wagged?” or “I wish I could make my cardboard robot walk!” A little idea like that is enough to get started.

It's okay if you don't know how to make it happen yet. With help from AI, you can work through even tricky technical problems, one at a time.

There will probably be plenty of times when things don't go as planned. But every time you ask yourself “Why?”, look something up, or try something new, you'll discover something. Little by little, you'll learn about the technology behind robots and how they work. (I'm still figuring it all out myself, too!)

**Whatever kind of robot you make, once you've imagined it and built it yourself, you're a real robot creator!**

## 📝 License

Copyright 2026 uezo

The original software, hardware designs (Blender, STL and 3MF) and documentation are licensed under the [Apache License 2.0](LICENSE). For redistribution, see Section 4 and [NOTICE](NOTICE). Dependencies have their own licenses.

If you’d like to credit the project when sharing a build or kit, please use this line.

> YadokariBot by uezo
