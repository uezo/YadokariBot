# Faces, motions and custom tags

[日本語](motion_ja.md)

Try [in-hand gestures](#in-hand-gestures) offline, without starting a server.

The [firmware](../examples/firmware/src/main.cpp) reads `avatar_control_request.face_name` and `metadata.motion` from the [server connection](display.md#connecting-to-the-server). In the [example server](../examples/server/run.py), [motion.py](../examples/server/motion.py) converts the first valid `<motion>` inside the model’s `<answer>` to `metadata.motion`. The robot receives structured data and never parses the XML itself.

```xml
<answer><face name="joy" /><motion name="wave_hands" />やっほー！</answer>
```

## Mapping names

Register aliases in `setup()` before `bot.begin(config)`. The first argument is the server name and the second is the native name.

```cpp
bot.mapFace("joy", "happy");
bot.mapFace("fun", "happy");
bot.mapFace("sorrow", "struggling");
bot.mapFace("relaxed", "sleepy");
bot.mapMotion("sit", "crouch");
bot.mapMotion("wave_hands", "wave_hand");
```

Lookup tries aliases first, then native names. Both ignore case. Unknown names leave the current face and motion unchanged.

Native faces are `neutral`, `happy`, `surprised`, `struggling` (`><`), `sleepy`, `walking` and `angry`.

The conversation face clears when the response and playback finish. The server’s `avatar_control_request.face_duration` is available as `chunk.faceDurationSec` in `onResponseChunk`. It does not set a timer on the robot.

## Sending a motion

Start each response with a new `transaction_id` of 1–64 bytes.

```json
{ "type": "start", "transaction_id": "example-001" }
```

Attach `metadata.motion` once to a `chunk` with the same ID. This example requests two seconds of forward travel.

```json
{
  "type": "chunk",
  "transaction_id": "example-001",
  "metadata": {
    "motion": { "name": "forward", "duration_ms": 2000 }
  }
}
```

Keep `transaction_id` at the top level of both messages. The first valid motion wins. If a name is unknown, a later chunk can supply a valid one. Repeating `start` with the same ID does not replay the motion. Use `answer` if setting `voice_text_tag`. Chunks marked `metadata.is_guardrail_triggered` cannot request motion.

A silent chunk can start a motion on the next loop update. To wave with a smile, specify `avatar_control_request.face_name` in the same chunk. The motion itself leaves the face unchanged.

## Receiving chunks in your application

Register `bot.onResponseChunk()` before or after startup. It receives both `start` and `chunk`. Only a new valid response sets `startsResponse`. Skip stale messages and check `pcmSamples` before accessing audio.

```cpp
bot.onResponseChunk([](const yadokaribot::ResponseChunk& chunk) {
    if (chunk.staleResponse) return;
    if (chunk.startsResponse) Serial.println("Response started");
    if (chunk.faceName) Serial.println(chunk.faceName);
});
```

The callback runs on the WebSocket receive task. Copy PCM, strings and JSON attributes before returning if you need them later. For a particular tag, use `bot.onControlTag()` below.

## Custom tags

Register application commands before `bot.begin(config)`. The [firmware](../examples/firmware/src/main.cpp) registers its [LED handler](../examples/firmware/src/LedStrip.cpp) as follows.

```cpp
bot.onControlTag("led", ledstrip::handleTag);
```

Register the name with AIAvatarKit’s `register_control_tag` and explain its usage in the prompt. The [LED example](../examples/server/led.py) accepts the first valid LED instruction in each answer alongside face and motion tags. Supply exactly one attribute. Use `name` with `gaming`, `comet`, `breathe`, `candle` or `off`, or set `pixels` to 15 ASCII digits.

```xml
<answer><face name="joy" /><motion name="wave_hands" /><led name="candle" />ゆらゆら。</answer>
```

AIAvatarKit places parsed tags in the top-level `control_tags` array. Send this chunk after the example `start`.

```json
{
  "type": "chunk",
  "transaction_id": "example-001",
  "control_tags": [{"name": "led", "attributes": {"name": "candle"}}]
}
```

- A matching chunk can trigger commands before `final`, even without audio. Set `voice_text_tag` to `answer` or `null`, or omit it. Guardrail chunks are excluded.
- Names are case-sensitive. The last registration wins. Tags run in array order. Unknown or malformed entries are skipped.
- A `void handler(JsonObjectConst attributes)` runs on the receive task. Copy data before returning. The LED example shares a queue with BLE and writes over I²C in `ledstrip::update()` on the main loop.

## Motion names and timing

A new accepted motion replaces the previous one. Speech ending or a later response without motion leaves the active motion running.

| Native name | Action | Without `duration_ms` | With `duration_ms` |
|---|---|---|---|
| `forward` / `backward` | Travel | Until timeout | Shorter of duration and timeout |
| `turn_left` / `turn_right` | Turn | Until timeout | Shorter of duration and timeout |
| `crouch` / `prone` | Sit / lie down | Hold until replaced | Hold for the duration |
| `wave_hand` | Wave right front leg | Four strokes in 2.82 s | Same |
| `dance` | Dance | Once, 3 s | Same |
| `wiggle` | Wiggle | Once, 2.4 s | Same |
| `stop` | Return to neutral | Stop conversation motion on the next update | Same |

Travel and turns use full stick input (±1.0). All inputs share the [gait settings](../src/Config.h). Increasing `minWalkCycleMs` or `minTurnCycleMs` lowers the corresponding maximum speed without extending the request.

Set `config.conversationMoveTimeoutMs` before `bot.begin(config)` to limit travel and turns. The default is ten seconds. Zero restores the default.

Use an integer from 1 to 4,294,967,295 for `duration_ms`. One-shot actions still run once. Invalid durations invalidate the motion except for `stop`, which ignores duration.

## Stopping and priority

**To stand up or end a conversation motion, send a new `start` and a matching chunk with `metadata.motion.name` set to `stop`.** This also suppresses speech gestures for that response. A WebSocket message with `type: "stop"` interrupts the response but can leave the robot moving.

In continuous mode with the server connected, capture pauses during playback and resumes about 350 ms later. For immediate manual control, use stop/neutral in [YadokariDeck](../tools/yadokari_deck/index.html) or send `n` over USB serial at 115200 baud.

Priority runs from reflexes through manual input and conversation to idle behavior. Explicit motions take precedence over speech gestures. Manual motion, a reflex or WebSocket loss cancels the conversation motion permanently.

A flip clears manual motion and discards new manual requests until recovery. A held joystick keeps sending fresh commands and can restart movement. A simulated `PickedUp` also triggers a reflex. Ordinary hand detection leaves manual control intact.

Acknowledgement audio (`ack`) can change the face without starting speech gestures. An `answer` can use gestures. Travel and turns suppress them for the rest of the response, even after a short movement ends.

The robot keeps its face and gestures across pauses. Send `final` with the same ID after the last audio. The robot releases them once playback drains and it receives completion, or after ten seconds without a start or chunk once audio has drained.

With debugging enabled, `Motion: forward (accepted)` indicates that the next motion update can start travel. `Motion: forward (busy)` means manual input or a reflex took priority. The bot will not retry that request.

## In-hand gestures

The [example firmware](../examples/firmware/src/main.cpp) occasionally moves the legs while held at idle. Send `HELD OFF` over USB serial to pause automatic reactions and `HELD ON` to resume. While paused, try each command on its own line. Each gesture plays once and returns to neutral.

| USB serial | C++ `SmallGesture` | Action | Duration |
|---|---|---|---|
| `GESTURE twitch` | `Twitch` | Open one front leg 12° | 0.3 s |
| `GESTURE fidget` | `Fidget` | Open the front legs 16° in sequence | 0.8 s |
| `GESTURE stretch` | `Stretch` | Open the four legs 18° in sequence | 1.5 s |
| `GESTURE tuck` | `Tuck` | Close both front legs 10° | 0.7 s |
| `GESTURE breathe` | `Breathe` | Slowly open front and rear pairs 10° with a delay | 2 s |

Angles are relative to neutral before trim. Pass `true` as the second argument to `bot.motion().startSmallGesture(yadokaribot::SmallGesture::Twitch, true)` to mirror the gesture. No IMU is required. The call returns `true` at idle and `false` while busy, including a manual stop. Interrupted gestures never resume.

### Combining gestures with hand detection

Register a [PostureMonitor](../src/PostureMonitor.h) with `bot.usePostureMonitor(&posture)` before `bot.begin(config)`. Leave `config.autonomousEnabled` at `false`. Put this code immediately after `bot.update()` in `loop()` to react to a lift and move the front legs once after a confirmed hold.

```cpp
static bool gestureStarted = false;
if (posture.justLifted() && bot.motion().isIdle()) {
    bot.face().setExpression(yadokaribot::Expression::Surprised, yadokaribot::ExpressionSource::Idle, 500);
}
if (!posture.isHeld()) {
    gestureStarted = false;
} else if (!gestureStarted && posture.hasRecentHandMotion() && body.legTrimApplied()) {
    gestureStarted = bot.motion().startSmallGesture(yadokaribot::SmallGesture::Fidget);
}
```

Once the legs settle, pickup detection can resume while a manual stop still blocks gestures. The example retries on later loops while sway continues.

Read `justLifted()` and `impactDetected()` on every update. Each reports only the current update’s pickup hint or impact.

After a lift, three consecutive intervals of gentle acceleration and rotation changes (about 200 ms each) establish `isHeld()`. A grip change or one sway interval can extend the hold. It normally expires after about three seconds of stillness.

[HeldIdleBehavior.h](../examples/firmware/src/HeldIdleBehavior.h) starts with `Fidget`, then chooses among `Fidget`, `Stretch` and `Tuck`. About 60 seconds after the first gesture starts, the robot gets sleepy and usually chooses `Breathe`, sometimes `Twitch`.

Tilting about 30° from the sleep orientation, shaking briskly or an impact wakes the robot and interrupts the automatic gesture. Waking while held restarts the sleep timer.

Set a temporary delay with `HELD SLEEP <seconds>` using a positive integer. Try `HELD SLEEP 10`, then restore 60 seconds with `HELD SLEEP 60` or restart. Send `i` to inspect `sleepy` and `sleep_s`.

After the legs stop, allow about 0.5 s for settling and three fresh sway intervals (about 0.6 s) for `hasRecentHandMotion()`. A break in sway extends the minimum 1.1 s wait.

An impact cancels the automatic gesture without necessarily clearing the hold. A gentle set-down may let the current gesture finish. Motor vibrations alone cannot trigger the next one.

[main.cpp](../examples/firmware/src/main.cpp) blocks automatic gestures and rejects USB gesture requests during a response, speaker playback, PTT recording or pending trim writes.

Send `HELD OFF` to inspect detection alone. Default logs show `[Hand] lift=1`, `[Hand] held=1` or `0`, and `[Hand] impact=1`. With `HELD ON`, look for `[Hand] start=fidget`. Compare typing nearby, lifting and gently setting down the robot. See [PostureMonitor.cpp](../src/PostureMonitor.cpp) for thresholds.
