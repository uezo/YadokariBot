# YadokariStick 1.14

**English** | [日本語](README_ja.md)

YadokariStick turns an M5StickC and a joystick HAT into a handheld BLE remote for YadokariBot. You can drive without a phone or Wi-Fi. Only voice interaction needs a connection from the robot to a conversation server.

**Click the joystick to open the menu.** Tilt up or down to choose an item, click to confirm and tilt left to go back. The front **A** button exits the menu or stops the robot on the driving screen. Hold the side **B** button for [push-to-talk](#hold-b-to-talk).

## Set up the Stick

Fit a Mini JoyC HAT (U156) or Joystick HAT (U073) to an M5StickC Plus or the original M5StickC. See the [parts links](../../README.md#-yadokaristick) and [build and upload instructions](#build-and-upload).

- The [Plus SE](https://docs.m5stack.com/en/core/StickC-Plus_SE) shares the Plus button pins (A/B on GPIO 37/39) and HAT pins (SDA 0, SCL 26). The remote does not use the IMU omitted on the SE. This combination is untested. If it works for you, please tell us which HAT you used.
- The [StickS3](https://docs.m5stack.com/en/core/StickS3) uses GPIO 11/12 for A/B and needs ESP32-S3 firmware. The Mini JoyC HAT does not fit.

## Connect and drive

1. Disconnect the browser remote if you were using it. Start the robot and Stick in either order.
2. Hold the Stick with the **joystick at the top and USB port at the bottom**. Leave the joystick untouched at startup so the Stick can measure its center.
3. When **BLE turns green** and **Ready** appears, select **Motions → Wave** to identify the robot without walking.

![Driving screen, menu, motions, faces, LED effects and solid colors on the M5StickC Plus](docs/screen.png)

The battery icon at the top right shows the **Stick’s battery level**. It updates about every 10 seconds. The Plus also shows an estimated percentage.

| Control | Result |
| --- | --- |
| Tilt up or down | Walk forward or backward. Tilt farther to speed up. |
| Tilt left or right | Turn left or right. Tilt diagonally to turn while walking. |
| Center the joystick | Stop walking or turning. |
| Press and release the joystick | Stop walking or turning on press and open the menu on release. |
| Press A on the driving screen | Stop walking, turning, waving or dancing. |
| Press A in the menu | Return to the driving screen and let the selected motion continue. |
| Hold B while muted | Record on the robot and release to send. This is disabled while adjusting legs. |

**Before disconnecting**, center the joystick and press A on the driving screen. Check that the robot stops. If the connection or power fails, the robot may continue its last movement until the firmware timeout. The defaults are 3 seconds for driving and 10 seconds for waving or dancing.

## Use the menu

The first time you open the menu, three clicks from the driving screen open the menu, select **Motions** and start **Dance**. Hold the joystick up or down to scroll. A left tilt goes back one level. Center the joystick before tilting left again. From the top level, left returns to the driving screen.

While a menu is open, the joystick controls the menu. Center it before driving again. After sending a command the list stays open so you can try another face or light. The Stick remembers your position in the motion, face and LED lists until power-off.

| Menu | Choices |
| --- | --- |
| Motions | Dance, Wiggle, Crouch, Neutral, Lie down, Wave, Lean left, Lean right, Lean forward, Lean back |
| Faces | Happy, Surprised, Struggling, Sleepy, Angry, Walking, Normal |
| LED | Gaming, Comet, Breathe, Candle, All off, White, Red, Orange, Yellow, Green, Cyan, Blue, Purple, Pink |
| [Volume](#adjust-speaker-volume) | Robot speaker volume from 0 to 100% |
| [Network](#check-wi-fi-and-websocket-status) | Wi-Fi and WebSocket status |
| [Leg trim](#trim-individual-legs) | Front L, Front R, Rear L, Rear R, Save to bot, Undo edits, Neutral, Refresh |
| [Language](#change-the-display-language) | English, 日本語, 简体中文, 한국어 |
| [Calibrate](#calibrate-the-joystick) | Push up, Release, Push right |
| [Robots](#choose-and-save-a-robot) | Link & save, Save robot |

**Sent** confirms a successful BLE write. For LEDs, **●** marks the setting reported by the robot. **Applied** means the report matches your selection. There is no marker for unsupported LEDs or a custom multicolor pattern. **LED error** indicates a control failure on the robot. The remote cannot detect whether the LEDs lit up.

By default, faces reset after about 4 seconds. Lights stay on until changed. Select **LED → All off** to turn them off.

## Change the display language

**English is the default.** Once the joystick initializes, you can change languages even without a robot connected.

1. Open the menu and move up three times from **Motions** to **Language**. In the other languages this item is labeled 言語, 语言 or 언어.
2. Click to open the list. Move up or down to select **English**, **日本語**, **简体中文** or **한국어** and click to apply immediately. Each language name always appears in its own script.
3. Press **A** to return to the driving screen. The Stick remembers your language across restarts.

![Language selection in English, Japanese, Simplified Chinese and Korean](docs/languages.png)

**●** marks the current language. If the Stick cannot write the `lang` key in its `yado-stick` NVS namespace, it displays **Save failed** and retains the previous language.

| Language | Startup log | UI text | Screenshots |
| --- | --- | --- | --- |
| English | `lang=en` | [en.h](src/lang/en.h) | [English](docs/screen.png) |
| Japanese | `lang=ja` | [ja.h](src/lang/ja.h) | [Japanese](docs/screen-ja.png) |
| Simplified Chinese | `lang=zh` | [zh.h](src/lang/zh.h) | [Simplified Chinese](docs/screen-zh.png) |
| Korean | `lang=ko` | [ko.h](src/lang/ko.h) | [Korean](docs/screen-ko.png) |

To edit a translation, change the quoted strings in its language file. All four dictionaries use the keys in [Language.h](src/Language.h). The build checks for missing or empty entries. BLE commands, button functions, joystick calibration and serial diagnostics are the same in every language.

## Choose and save a robot

Once the joystick initializes you can open the menu even if the screen still says **BLE scanning** or **Waiting**.

1. Click the joystick and move up once from **Motions** to **Robots**. Click again to open the list.
2. If you see **No robots yet**, turn on the robot. The list updates automatically. Check the BLE address, especially for custom names or other devices advertising the same service. Signal strength is in dBm. Values closer to zero indicate a stronger signal.
3. Select a robot with up or down and click. The prompt reads **Save robot** for the current connection or **Link & save** for a different robot. Wait for **Saved**.
4. Press **A** and center the joystick.

A circle marks the connected robot. A bookmark marks the saved one. Select and save another entry to change which robot connects at startup.

![Robot selection and connection screens with fictitious BLE addresses](docs/robots.png)

- **No saved robot.** The Stick tries candidates in order of signal strength. It remembers an automatic connection only until power-off and looks for the same robot if disconnected.
- **Saved robot.** The Stick looks only for that robot at startup and when reconnecting. If it is out of range, choose another one manually.
- **List open.** Automatic connection pauses. The Stick scans continuously and lists up to 16 candidates in stable order. **Not found** marks a robot that is no longer visible. Reopen the list to start a fresh scan.
- **Switching robots.** The Stick sends a stop command to the current robot, connects to the selected one and checks its BLE functions before saving. **Can't connect** preserves the previous target. Close the list to resume searching for it. If you see **Save failed**, try saving again before restarting.

## Calibrate the joystick

If the robot moves in the wrong direction, select **Calibrate** immediately above **Robots** and click to start.

1. At **Push up**, tilt the joystick up.
2. At **Release**, let it return to center.
3. At **Push right**, tilt right and return to center to finish.

The Stick saves directions separately for each HAT model. Click the joystick or press **A** to cancel. The Stick suspends driving commands during calibration.

## Trim individual legs

Use Stick 1.14 with [robot firmware that supports leg trim](../../README.md#4-calibrate-the-legs). The claws mark the front. Left and right are from the robot’s perspective.

1. Set the robot on a level table and press **A** on the driving screen to center the legs. Open the menu and move up four times from **Motions** to **Leg trim**.
2. When all four offsets appear, choose **Front L**, **Front R**, **Rear L** or **Rear R** and click. The diagram highlights that leg.
3. Tilt up for **+1°** or down for **−1°**, within ±15°. Positive values move the front legs forward and the rear legs backward. White marks the original value and yellow shows the proposed value.
4. **Click to apply the change to that leg only.** When **Applied** appears, adjust again or tilt left to return to the list with that leg still selected. Tilting left before clicking cancels the change.
5. Press gently on alternate diagonals (front left and rear right, then front right and rear left). Once the robot sits flat without rocking, choose **Save to bot** below the four legs and check for **Saved**.

![Changing Front R from 0° to −2°, applying the change and saving it on the robot](docs/trim.png)

**Save to bot** saves all four applied values together. **Undo edits** restores the last saved values. Unsaved adjustments survive a BLE disconnect but are lost when the robot restarts. Push-to-talk is disabled in the leg list and angle editor.

If you see **Set neutral**, choose **Neutral** and wait for the legs to stop before trying again. Select **Refresh** to read the values again. At **No reply**, click to retry the read.

## Hold B to talk

Use Stick 1.12 or later and [set up voice interaction](../../README.md#-voice-interaction) on the robot. The robot records the audio and needs a connection to the server.

1. With **Mic muted** on the driving screen, hold **B**. You can also start from a menu except **Leg trim**. Walking and turning stop before recording. A wave or dance can continue.
2. Wait for the green microphone and **Speak now**. Keep holding B and speak into the robot.
3. **Release B as soon as you finish.** The robot sends one recording to the server and returns to mute. It discards clips under 0.2 seconds and sends automatically at 30 seconds if you keep holding B.

Releasing B in a menu returns you to the same item. Center the joystick before driving again.

If **Mic ON** is already displayed while idle, continuous input is enabled. Speak directly to the robot. Pressing B leaves that setting unchanged. For **No mic**, check the robot’s audio hardware and server configuration.

If BLE or WebSocket disconnects during recording, the robot discards the clip. Release B and try again after reconnecting.

![Push-to-talk before, during and after recording, with an example of switching to Japanese below](docs/switch.png)

## Adjust speaker volume

1. In the menu, move down three times from **Motions** and click **Volume** to read the robot’s current speaker level. The label is 音量 in Japanese and Chinese, and 음량 in Korean.
2. Tilt up or down to change the level by **5 percentage points**. Hold to repeat. The range is 0–100%. At 0% the speaker is muted and the microphone setting stays unchanged.
3. A white line marks the previous level. Yellow shows the new one. **Click to confirm** or tilt left to cancel.
4. **Applied** appears when the robot reports the selected level. Adjust again or press **A** to return to the driving screen.

![Volume menu, current and edited levels, applied change, mute and unavailable states](docs/volume.png)

**Unavailable** disables changes. Check that the speaker initialized on the robot. **Not applied** restores the displayed value to the level read from the robot. Restarting the robot restores the initial volume set in its firmware.

## Check Wi-Fi and WebSocket status

The top row shows the Stick’s **BLE** link to the robot, the robot’s **WiFi** connection and its **WS** (WebSocket) link to the conversation server. You can drive over BLE even if the other two links are down.

Move down four times from **Motions** and click **Network** (通信状態, 网络状态 or 네트워크). Tilt left to return to the menu.

| Color and Plus symbol | WiFi | WS |
| --- | --- | --- |
| Green ● | Connected | Connected |
| Yellow ○ | Connecting | Needs Wi-Fi or connecting |
| Red × | No SSID, failed or disconnected | Disconnected |
| Light blue − | Not set | Not set |
| Gray − | Unavailable | Unavailable |

![Opening Network and identifying waiting, failed and unavailable connections](docs/network.png)

**No SSID** means the robot cannot find the configured Wi-Fi network. **Needs Wi-Fi** means Wi-Fi must connect first. **Unavailable** appears when BLE is disconnected, the robot has yet to report its status or the firmware lacks this feature.

The Stick shows connection status only. Use [YadokariDeck](../yadokari_deck/index.html) to configure Wi-Fi or change the conversation server.

## Troubleshooting

- **BLE scanning** means the Stick is searching. The on-screen robot still shows joystick direction. Open **Robots** to select another robot if your saved one is out of range.
- **No joystick** means the Stick did not detect the HAT. Turn it off, check connector orientation and reseat the HAT. If readings stop during use, the Stick requests a stop and tries to detect the HAT again.
- **Center stick** or **Release** means let go of the joystick and buttons. The Stick waits for a stable center at startup and after reconnecting.
- If the serial log stops at `waiting for download` after upload, unplug USB, power off the Stick and restart with the HAT attached. Mini JoyC communication and boot mode selection share GPIO 0.
- At **115200 bps** on USB serial, `pad=hat` means Joystick HAT, `pad=mini` means Mini JoyC and `BLE=connected state=ready` means the remote can send commands. The Stick reports input and link status. It cannot measure actual leg movement.

## Build and upload

Open this folder in PlatformIO. You can build the Stick firmware without the robot project or credentials. On macOS, use `~/.platformio/penv/bin/pio` if `pio` is unavailable.

```sh
pio run -e stick
pio device list
```

Identify the **Stick** in the port list and replace `PORT` with its port. Do not upload this firmware to the robot’s Atom.

```sh
pio run -e stick -t upload --upload-port PORT
```

## Implementation

- The [font generator](scripts/subset_fonts.py) extracts the required glyphs from M5GFX 0.3.1 efont during the PlatformIO build. It writes 12 px and 16 px fonts to `generated/StickFonts.h` in the build directory. A missing glyph fails the build. Check the affected text. [DisplayFonts.h](src/DisplayFonts.h) selects fonts per language and per row in the language list.
- [Joystick.cpp](src/Joystick.cpp) detects the [Joystick HAT U073](https://docs.m5stack.com/en/hat/Hat_Joystick) at `0x38` and [Mini JoyC HAT U156](https://docs.m5stack.com/en/hat/Hat_Mini_JoyC) at `0x54` on I²C (SDA 0, SCL 26, 100 kHz). It reads the Mini JoyC axes and button separately to match the [HAT firmware](https://github.com/m5stack/M5Unit-MiniJoyC-Internal-FW/blob/main/HAT_MiniJoyC/Core/Src/main.c#L314-L340).
- [RobotLink.cpp](src/RobotLink.cpp) scans for the Nordic UART service UUID, even without an advertised name. It checks the volume, microphone and RX characteristics. The Stick saves the BLE address and address type in the `robot` key under `yado-stick` in NVS. It does not perform authenticated pairing.
- [Volume.h](src/Volume.h) tracks the reported and proposed levels. The BLE characteristic returns a one-byte percentage or an empty value if unavailable. Confirming sends `VOL <percent>` once. The Stick reads back every 250 ms for up to about 1.5 seconds. It discards pending edits on exit or disconnect.
- [Network.h](src/Network.h) decodes the 7-byte status on `6E400006-B5A3-F393-E0A9-E50E24DCCA9E`. The Stick reads it on connection and subscribes to changes. If only reads work, it polls about every 3 seconds while **Network** is open. Disconnecting clears the status.
- [Trim.h](src/Trim.h) tracks four reported offsets and one edit. Confirming sends the selected leg’s absolute offset. [TrimReport.h](src/TrimReport.h) distinguishes USB updates from BLE replies in TX notifications. After 3 seconds without a reply, clicking sends `TRIM GET`. Edits and saves are never replayed automatically.
- The Stick reads microphone status at connection and then uses notifications. `0` means muted. `1` means continuous input or active push-to-talk. The current source sends `PTT 1` once on a B press while muted and `PTT 0` on release or loss of joystick input. After 1 second without the expected notification it reads the status again. On a write error it retries `PTT 0` only while connected. It never resumes recording on reconnect or sends `MIC` to change continuous input.
- [Controller.cpp](src/Controller.cpp) sends `M <forward> <turn>` about every 120 ms while driving. Centering after a drive or pressing A on the driving screen sends `N` immediately. Wave sends `POSE wave_hand` and Dance sends `D`.
- [Menu.cpp](src/Menu.cpp) maps labels to BLE commands. Update it when adding robot commands because the robot does not expose a command list over BLE. Solid colors send one repeated color index for all 15 LEDs. Only `PIX` reports update the selection marker. Leg trim shares the characteristic.
- [Input tests](tests/controller_test.cpp) and [receiver integration tests](tests/receiver_test.cpp) include instructions at the top of each file. Only the integration tests require YadokariBot source and test headers.

See [platformio.ini](platformio.ini) for library versions and [licenses](licenses/) for bundled notices.
