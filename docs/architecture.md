# YadokariBot runtime behavior

[日本語](architecture_ja.md)

Start with the architecture diagram and component tables in the [English README](../README.md#architecture) or [日本語 README](../README_ja.md#architecture). This guide follows commands from arrival to execution and explains what survives an interruption.

- [Update order and callbacks](#update-order-and-callbacks)
- [BLE and USB commands](#ble-and-usb-commands)
- [Motion and calibration](#motion-and-calibration)
- [Network settings and recovery](#network-settings-and-recovery)
- [Microphone and playback](#microphone-and-playback)
- [Server responses](#server-responses)

## Update order and callbacks

In the [example loop](../examples/firmware/src/main.cpp), a USB command can affect the current frame. A gesture chosen at the end of the loop reaches the motion controller on the next iteration. The order inside [`YadokariBot::update()`](../src/YadokariBot.cpp) explains the difference.

| When | Work on the application task |
| --- | --- |
| Before `bot.update()` | Call `M5.update()` and dispatch USB commands through `pollSerial()`. |
| Start of `bot.update()` | Advance network setup, update the input adapters and drain their commands. |
| Before motion | Switch the audio bus, sample network status, then check posture. A flip can cancel a drive command received earlier in this iteration. |
| Motion and display | Update the body and speaker, apply pending conversation requests, then update motion. Update temporary content before the face so only one draws to the screen. |
| After `bot.update()` | Process queued trim commands, evaluate in-hand gestures, publish BLE status and update the LEDs. |

### Callback ownership

The bot handles an event before it calls the application listener. The bot and the underlying module share one listener per event. For example, `bot.onResponseChunk(cb)` and `bot.websocket().onResponseChunk(cb)` register the same listener. The most recent registration wins before or after startup. Passing `nullptr` clears the listener and keeps internal processing active. A callback already running can finish.

Register a posture monitor with `bot.usePostureMonitor(&posture)` before startup. Use either `bot.onPostureEvent(cb)` or `posture.onEvent(cb)` to observe posture changes. A listener registered through the bot before attaching the monitor transfers to the monitor on attachment. WebSocket callbacks run on the receiver task. Posture callbacks run on the task that updates the monitor or simulates the event.

Copy data that must outlive a callback. For example, the [LED handler](../examples/firmware/src/LedStrip.cpp) copies commands from BLE and WebSocket callbacks into a queue. The application loop performs the I²C writes.

## BLE and USB commands

### Control commands

[InputManager](../src/InputManager.cpp) ends an adapter’s turn when `pollCommand()` returns false or the adapter reaches its per-update limit. An adapter that failed to start can be retried with `bot.inputs().beginAll()`, which reinitializes all inputs.

[BleController](../src/BleController.cpp) keeps four ordinary command frames. A fifth displaces the oldest. Stop, microphone mode, push-to-talk (PTT) and volume have separate slots, polled in that order before ordinary frames. A stop clears the ordinary backlog. A PTT release that overtakes an unprocessed press prevents recording from starting.

Use [ControlCommand.h](../src/ControlCommand.h) for the command and callback types. The BLE controller and the [serial command parser](../examples/firmware/src/SerialCommands.h) share [parseNamedCommand](../src/ControlCommandParser.h) for `POSE` and `FACE`. It accepts an uppercase or lowercase keyword, one space and a single name of 1–127 bytes without ASCII whitespace or control characters. It leaves the output unchanged on failure. Name lookup happens when the bot handles the command.

Manual `FACE` commands use the same case-insensitive native names as WebSocket responses. Aliases registered with `mapFace` apply only to server responses. A manual expression lasts four seconds. `FACE neutral` clears it immediately, and an unknown name leaves the current expression and its expiry unchanged.

Single-letter shortcuts are specific to each input. For example, `s` stops the robot over BLE and moves it backward over USB. A USB shortcut must occupy the entire line. USB discards lines containing NUL or more than 255 bytes through the next CR or LF.

### Application commands and notifications

Register `ble.onCommand("PIX", ledstrip::handleCommand)` before startup. An application command name is a case-sensitive word of at least two ASCII letters, digits or underscores. Built-in commands are reserved. The last registration for a name wins. Handlers receive a borrowed argument string on the BLE task. The example queues a copy for the main loop. After an I²C write, `ble.publish(...)` updates TX for reads and notifications, including changes requested by voice. The example publishes `PIX ERROR` on failure and the current pattern on recovery.

### Leg trim replies

The BLE callback queues commands for the application loop. The example sends notifications with `ble.notify()` on TX, preserving the LED value for reads. A BLE command produces a reply such as `TRIM D+00-02+01+00`. A USB command produces a state update such as `UTRIM D+00-02+01+00`. Both carry a status and four signed values. The status is S (matches saved settings), D (unsaved), E (save failed), B (busy), U (driver unavailable) or I (invalid command).

[YadokariDeck](../tools/yadokari_deck/index.html) and [YadokariStick](../tools/yadokari_stick/README.md) distinguish a USB state update from a BLE acknowledgement. If the Stick times out, the next click reads the current offsets before another edit.

## Motion and calibration

### Previewing and saving trim

Pass `config.legTrimDeg` as the fourth argument to `body.configureSharedBus()`. Startup applies the full offset. During a live edit, the adapter advances each offset by 1° per successful write at neutral. The logical angle returned by `getJointAngle()` excludes trim, so repeated updates never accumulate the correction.

[LegCalibration.h](../examples/firmware/src/LegCalibration.h) distinguishes requested, applied and saved values. `body.legTrim()` reports the request. `TRIM SAVE` returns busy until `body.legTrimApplied()` confirms the writes. Only a successful save updates `trim_v1`. `TRIM UNDO` restores the saved values and `TRIM RESET` previews zeros.

### Walking and turning

Before initializing the bus, `bot.begin(config)` checks that `0 <= servoMinDeg <= servoNeutralDeg <= servoMaxDeg <= 180`. Invalid or non-finite angles make initialization return `false`. The standalone U222 adapter checks the same bounds before sending any commands.

Configure `minWalkCycleMs` and `minTurnCycleMs` before startup or call `setMinCycleMs(walkMs, turnMs)` on a standalone controller. The controller rounds each limit up to a 20 ms frame, with lower bounds of 1000 ms for walking and 1200 ms for turning. The larger absolute input selects the limit. Ties use walking.

[CrawlGait](../src/CrawlGait.cpp) uses FL → FR → RR → RL for right pivots and FR → FL → RL → RR for left pivots. When changing direction, it finds the last leg to finish in the new sequence and moves the next one. On a pure pivot, the inner front leg stays at the back of its sweep until the inner rear leg finishes its return. This gives the front leg time to take weight before it moves forward again.

Each returning leg sweeps ±16° around its trimmed neutral on a pure pivot. Once the support commands succeed, the gait holds the pose for two 20 ms frames before swinging the leg. The hold counts toward the cycle budget. The controller does not sense foot contact. As forward or reverse input increases relative to turn input, the support angles and sweep approach the walking values (±22° sweep) and the hold decreases in whole frames. At equal input magnitudes the walking order and angles apply.

A change in stick speed adjusts the time remaining in the current transfer or return. The moving foot keeps its landing position until the next step takes the new direction. Releasing the stick still requests neutral immediately. The gait limits both individual joint steps and their sum. A delayed update or a missed servo command can extend a cycle. `motion.lastCycleMs()` reports the last command cycle at constant input, or zero before a complete measurement.

For direct control, `walkForward()` and `standNeutral()` both default to `MotionPriority::ManualControl`. If you call `standNeutral()` while walking, the next motion update ends the walk and starts moving the joints toward neutral. For an idle posture that yields to other actions, use `standNeutral(MotionPriority::Autonomous)`.

At a given priority, `setJointAngles(values, count)` replaces the request with targets for the first `count` joints. Each subsequent `setJointAngle(index, value)` adds or updates one target. For example, a one-element array followed by an update for joint 3 sends commands only to joints 0 and 3.

### Interruptions and recovery

[MotionController](../src/MotionController.cpp) selects among active requests on each update. Clearing a reflex releases its priority. A drive command discarded during the reflex cannot resume, but a held joystick can send a fresh one. A manual stop can keep the legs at neutral while still blocking an idle gesture.

[PostureMonitor](../src/PostureMonitor.cpp) tracks hand motion separately from reflexes. The held estimate never emits `PickedUp` or `Landed`. Simulating these events triggers a reflex wiggle or clears the reflex, respectively. Read the following values immediately after `bot.update()`.

| Query | Meaning |
|---|---|
| `justLifted()` | A sudden movement from rest suggests a pickup. True only on the update that detects it. |
| `isHeld()` | A pickup followed by three consecutive intervals of gentle sway (about 200 ms each) confirmed a hold. A change of grip or even one interval of sway can extend it. |
| `hasRecentHandMotion()` | Three consecutive intervals of gentle sway support starting a gesture. Check again before each new gesture. |
| `impactDetected()` | The current update detected an impact. It clears recent sway evidence. An impact alone leaves the held state intact. |

[MotionController](../src/MotionController.h) accepts `startSmallGesture(SmallGesture::Fidget)` on an idle four-leg body, even without an IMU. It returns `false` if busy and never queues a retry. `isIdle()` checks for neutral and excludes higher-priority requests, including a manual stop that still holds control. `isSmallGestureActive()` includes an accepted request awaiting its first update. Completion or `cancelSmallGesture()` requests neutral. Higher-priority commands take over immediately and discard the gesture.

See [HeldIdleBehavior.h](../examples/firmware/src/HeldIdleBehavior.h) for the example’s sleep timer and wake conditions, and [motion.md](motion.md#in-hand-gestures) for a gesture loop.

## Network settings and recovery

### Saving settings

[ConfigStore](../src/ConfigStore.cpp) loads each complete, valid group independently. `load()` returns true if it applied at least one group. When a network record is absent, it reads legacy keys for that group. Loading never writes to NVS. New saves leave the legacy keys unchanged. `clear()` also erases leg trim.

The bot applies a network settings command only after a successful save. If validation or storage fails, the current configuration, connection and retry schedule stay intact. The bot skips `onControlCommand` for that command.

The RX commands `WIFI <ssid>|<password>` and `WS <host>|<port>|<path>` use byte limits. The SSID accepts 1–32 bytes, the password 0–63, the host 1–127 and the path up to 127. An omitted or empty path defaults to `/ws`. The port must be between 1 and 65535 using at most five decimal digits. Invalid commands are discarded before saving. Resending unchanged Wi-Fi settings retries a disconnected station and preserves a working connection.

Prefix the BLE host with `wss://` or `ws://` to select TLS or plain WebSocket explicitly, e.g. `WS wss://example.com|8443|/ws`. The prefix is separate from the host byte limit. A bare host preserves the current TLS setting on the same port. When the port changes, the bare form defaults to TLS on 443 and plain WebSocket elsewhere. The bot saves the resolved setting with the host, port and path. The transport always honors `wsUseSsl`, including on port 443.

When creating a `SetWsConfig` command directly, pass the bare host in `arg1` and the TLS choice in `wsUseSsl`. `ConfigStore::saveWs()` rejects hosts containing a scheme or a slash before writing. Loading still accepts older records with a `ws://` or `wss://` prefix.

### Reading connection status over BLE

The example calls `ble.publishNetworkStatus(bot.networkStatus())` after each `bot.update()`. Read characteristic `6E400006-B5A3-F393-E0A9-E50E24DCCA9E` for the latest snapshot and subscribe for changes. It exposes no credentials, network names or URLs. The seven bytes of version 1 are defined in [NetworkStatus.h](../src/NetworkStatus.h).

| Byte | Meaning |
|---|---|
| 0 | Protocol version 1 |
| 1 | Wi-Fi state. 0 unconfigured, 1 connecting, 2 IP acquired, 3 SSID unavailable, 4 failed, 5 disconnected |
| 2 | WebSocket state. 0 unconfigured, 1 waiting for Wi-Fi, 2 connecting, 3 connected, 4 disconnected or retrying |
| 3, 4 | Wi-Fi save sequence and result |
| 5, 6 | WebSocket save sequence and result |

Each save attempt increments that group's sequence modulo 256. Results are 0 for no attempt, 1 for saved, 2 for failed. Compare the sequence with the snapshot before writing. A BLE write can finish before the main loop processes the command, and the connection can still fail after a successful save. If the characteristic is missing or empty, the controller reports status as unavailable.

### Connection ownership and recovery

On ESP-IDF 5.2 and later, the bot disables Wi-Fi modem sleep even when BLE is active. This reduces receive latency at the cost of higher power use. Wi-Fi and BLE still share the radio. On older SDKs, the bot leaves modem sleep unchanged when BLE is configured or Bluetooth is already running to avoid a startup crash.

When Wi-Fi settings change, [`updateNetwork()`](../src/YadokariBot.cpp) waits for the WebSocket worker to exit and the old station connection to drop before joining the new network. This prevents the old IP address from starting a socket. If Wi-Fi startup fails immediately or the worker cannot start, the loop retries after five seconds. Ordinary link loss uses Wi-Fi auto-reconnect and the existing WebSocket worker.

For a standalone [WebSocketClient](../src/WebSocketClient.h), `begin(...)` returns true when it starts the worker. Only one worker can run across all instances. During connection, retry or shutdown, `isRunning()` stays true while `isConnected()` is false. Use `requestStop()` for a nonblocking stop. Both `end()` and `disconnect()` wait for completion when called by the owner. Destroy the client or bot on the owning task, outside the receiver callbacks. Keep registered devices alive until then.

## Microphone and playback

### Monitoring input

Microphone mode describes the requested input. Check `mic.isCapturing()` to learn whether the microphone currently owns the shared I²S bus. Playback can pause capture without changing the requested mode.

`mic.isMuted()` reports whether continuous streaming is muted. `bot.isMicMuted()` reports whether all microphone input is muted.

| Mode | `mic.isMuted()` | `bot.isMicMuted()` |
|---|---|---|
| `Muted` | true | true |
| `Continuous` | false | false |
| `PushToTalk` | true | false |
| No mic | — | true |

Register `ble.setMicrophoneSource(&mic)` before startup. Characteristic `6E400005-B5A3-F393-E0A9-E50E24DCCA9E` supports reads and notifications. An empty value means unavailable, byte 0 means muted and byte 1 means input is allowed. The UI waits for confirmation of `MIC 0` or `MIC 1`. After two seconds without confirmation it cancels any unsent unmute command and offers a mute retry. Playback can temporarily pause capture while input remains enabled.

### Push-to-talk and text requests

Text and push-to-talk (PTT) share one pending `invoke` slot. `bot.invokeText(text)` and `client.sendInvoke(text)` return true when they queue up to 255 bytes of text. They return false for a null pointer, longer input, a disconnected client or an occupied slot, including while PTT is recording. The worker frees the slot when it takes the request for transmission. Disconnecting or shutting down discards pending requests and reservations. `sendStop()` uses a separate slot.

With streaming muted, `PTT 1` reserves the `invoke` slot on the current WebSocket session before interrupting speech and switching I²S to the microphone. If the slot is busy or the server is offline, the bot rejects the press without touching playback and reports 0 again. Release and press again to retry. Byte 1 confirms that recording started. A continuous `MIC 1` stream ignores both PTT commands.

`PTT 0` or the 30-second limit returns the microphone to byte 0 and submits one recording in the reserved slot. The bot releases the reservation without submitting audio if capture fails to start, the clip contains less than 200 ms of complete PCM, or a `MIC` command or loss of either link cancels the recording.

The capture task writes directly into PSRAM. At the default 16 kHz mono PCM16 rate, a full clip is 960,000 bytes. If the previous continuous stream is still sending generated silence, the clip stays in the slot until the server sends `accepted`, four seconds of silence elapse or continuous input resumes. The WebSocket worker makes one send attempt per clip. It encodes the PCM as one Base64 string without a WAV header, with empty `text`, `allow_merge=false` and `wait_in_queue=true`.

### Speaker volume

`speaker.volume()` reports the live level. `bot.config().speakerVolume` retains the startup setting. Changes survive microphone handoffs and BLE reconnects until restart.

Call `ble.setVolumeSource(&speaker)` before `bot.begin(config)` to enable readback. The controller reads characteristic `6E400004-B5A3-F393-E0A9-E50E24DCCA9E` on connection. It returns a single unsigned percentage byte, or an empty value when the speaker is unavailable. The RX command `VOL <percent>` accepts integers from 0 to 100. The example's LED state remains on the TX characteristic.

### PCM buffering

Send 16-bit mono PCM at one sample rate per playback queue. `SpeakerOutput::enqueuePcm()` accepts a whole packet or returns false without changing queued audio. It never waits for playback to make room. The PSRAM ring starts at 192 KiB and doubles as needed up to 1.5 MiB (32.768 seconds of pending audio at 24 kHz). The original buffer stays allocated so the speaker can reclaim the extra space as soon as the queue drains or stops. Expansion requires a contiguous allocation while the old ring is still live. The fallback without PSRAM holds 8,192 samples (0.34 seconds at 24 kHz).

If a packet cannot fit, the bot plays the accepted prefix, skips subsequent audio for that response and logs one warning when debug logging is enabled. Motion, control tags and callbacks continue. A new response can play normally. For devices with limited memory, pace transmission near the playback rate.

`SpeakerOutput::hasPendingPcm()` covers the ring buffer, active submissions, M5 playback slots and an estimated I²S output tail based on the configured DMA size and output rate (about 91 ms at 48 kHz). Local tones use a separate channel. The playback task drops PCM after 220 ms of repeated submission failures or 5 seconds without progress on a busy device.

Call `SpeakerOutput::begin()` and `end()` from the owning task. Shutdown stops accepting PCM, waits for the playback task to finish, then calls `M5.Speaker.end()` to release the mixer buffers before freeing the ring. A blocked device can delay shutdown.

## Server responses

### Which messages can control the robot?

[ResponseStreamReader](../src/ResponseStreamReader.cpp) opens a transaction on a valid `start` with a new ID. The start itself carries no motion or custom tags. A matching `chunk` can carry both, even without audio. An ID-less chunk can supply audio or a face while the stream is open, but cannot authorize motion or tags. The bot skips stale chunks. The application’s `onResponseChunk` listener still receives them, so check `staleResponse`.

An explicit `ack` skips controls. Subsequent untagged chunks can carry controls while their PCM still counts as acknowledgement audio. An `answer` clears that flag. A guardrail chunk skips motion and custom tags.

### Dispatch order and data lifetime

1. [WebSocketClient](../src/WebSocketClient.cpp) reads the message and dispatches any display request before decoding PCM. The two operations share a receive buffer.
2. For a current chunk, the bot processes motion, speech and face under one lock. The application loop attempts the pending motion on its next conversation update. A busy result consumes the selection for this response.
3. After releasing the lock, the bot dispatches [custom tags](motion.md#custom-tags) in order. The application chunk listener runs last. Copy borrowed strings, JSON and PCM before returning. Check `pcmSamples` before reading audio.

A selected drive, turn or stop suppresses speech gestures for the rest of that response, even if the motion expires or cannot start. The conversation face follows speech completion. `faceDurationSec` is available to the application as a hint.

### When does a response end?

A server completion and the last audible sample can occur at different times. For a matching `final`, the receiver calls `onResponseEnd` before `onFinalText`. Duplicate or stale finals can still produce a transcript. Use `bot.isResponding()` to track the bot through both reception and playback. An explicit pose can outlast both.

| Event | What the bot does |
| --- | --- |
| Matching `final` or `vision` without interruption | Flush the short PCM tail and enter `Draining`. The first conversation update with no pending speech clears the face and speech gestures and returns to `Idle`. |
| Ten seconds without a start or chunk while receiving | Return to idle once PCM drains. If the same transaction resumes, preserve the first motion selection and gesture policy. |
| PTT takes the audio bus | Cut speech and skip further audio for this response. Keep the selected motion and continue processing controls and completion events. |
| Ordinary `stop`, a new `accepted`, matching cancellation, error or interrupted completion | Discard pending speech and clear the conversation face and speech gestures. A WebSocket `stop` does not itself request neutral. A motion named `stop` does. |
| `stop` with `metadata.force_stop` | Allow replacement audio under the same ID while blocking motion and custom tags until a new response. |
| New transaction | Interrupt the old speech. A pending explicit motion can still run unless a new request replaces it. |
| Disconnect | Discard pending motion and clear conversation priority on the next update. |
