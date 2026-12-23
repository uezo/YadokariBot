# Showing images on Glass2

[日本語](display_ja.md)

Design the image as seen from the front. The origin is at the top left, with X increasing to the right and Y downwards. The standard mount uses `glass2Rotation = 2`. The adapter rotates faces, still images and animations by 180°.

Glass2 has 128 × 64 pixels. Pack each row from left to right, most significant bit first, with 1 for a lit pixel. Start each row on a fresh byte. A 9-pixel row takes two bytes and uses only the top bit of the second. Smaller images appear at the top left with the remaining pixels off.

## Drawing from firmware

Follow the [firmware example](../examples/firmware/src/main.cpp) to set the pins and rotation with `glass2.configureSharedBus(...)`. Register the display with `bot.useDisplay(&glass2)`, call `bot.begin(config)` and run `bot.update()` in `loop()`. The snippets assume `using namespace yadokaribot;`.

```cpp
// An upright F at the top left confirms the orientation and bit order.
const uint8_t letterF[] = {0xF8, 0x80, 0x80, 0xF0, 0x80, 0x80, 0x80, 0x00};
bot.display().showImage(8, 8, letterF, sizeof(letterF), 3000);
```

```cpp
const uint8_t rainA[] = {0x38, 0x6C, 0xC6, 0xFF, 0x00, 0x44, 0x88, 0x00};
const uint8_t rainB[] = {0x38, 0x6C, 0xC6, 0xFF, 0x00, 0x00, 0x44, 0x88};
const DisplayFrame frames[] = {
    {rainA, sizeof(rainA), 250},
    {rainB, sizeof(rainB), 250},
};
bot.display().showAnimation({8, 8, frames, 2, 5000, DisplayPriority::Normal});
```

`showImage` and `showAnimation` copy accepted data and return `true`. They return `false` if the display is unavailable, dimensions or timing are invalid, or allocation fails. Use at most eight equally sized frames totaling 8 KiB per presentation. All durations are in milliseconds.

Use `DisplayPriority::Warning` to cover normal content. Each priority keeps its latest presentation. Timing starts at acceptance and continues while covered. When a warning expires, the current frame of any unexpired normal presentation reappears. Otherwise the face returns.

If your application detects low battery, it can display a text warning. The packaged example does not automatically detect low battery.

```cpp
DisplayRequest notice;
notice.durationMs = 5000;
notice.priority = DisplayPriority::Warning;
notice.semantic.text = "Please recharge";
bot.display().show(notice);
```

## Displaying content during an AIAvatarKit conversation

Attach `metadata.display` once to the message that should change the screen. Keep raw tool data in `structured_content`. The robot still processes audio, expressions, tool notifications and final text in that message.

### Registering a renderer

Choose a function from [src/renderers/](../src/renderers/) and bind it to a `semantic.kind` before `bot.begin(config)`. The [example](../examples/firmware/src/main.cpp) registers the weather renderer.

```cpp
#include <renderers/WeatherRenderer.h>

// In setup()
bot.onDisplayContent("weather", yadokaribot::renderers::renderWeather);
```

For a progress bar, send `{"kind":"progress","percent":65}` in `content.semantic` and register `bot.onDisplayContent("progress", renderProgress);` in `setup()`.

```cpp
bool renderProgress(JsonObjectConst content, yadokaribot::DisplayCanvas& canvas) {
    const int percent = content["percent"] | -1;
    if (percent < 0 || percent > 100) return false;
    const int y = (canvas.height() - 12) / 2;
    canvas.drawRect(0, y, canvas.width(), 12, TFT_WHITE);
    canvas.fillRect(2, y + 2, (canvas.width() - 4) * percent / 100, 8, TFT_WHITE);
    return true;
}
```

The function receives the entire `content.semantic` object and a black, screen-sized, 1-bit `M5Canvas`. Draw from the top left and return `true` on success or `false` to allow fallback. The most recent registration for a kind wins.

The renderer runs on the WebSocket receive task. Avoid blocking calls. Use the JSON and canvas only during the callback. The router copies the image when the function returns. The main loop updates the screen and the adapter handles rotation and `flush()`.

### Showing a weather forecast

In the [Muse example](../examples/server/muse.py), a reply about a forecast from Muse can contain the following tag.

```xml
<answer><display kind="weather" condition="rain" temperature_c="18" />明日の東京は雨で、最高気温は18度だよ。</answer>
```

The server validates the condition and temperature (−100 to 100°C) independently. If either is valid, it adds a five-second display request to the next `answer` chunk containing speech. It does this at most once per response and preserves any existing display request.

### Connecting to the server

For build-time settings, copy [secrets.h.example](../examples/firmware/src/secrets.h.example) to `secrets.h` alongside it. Set the Wi-Fi credentials, a bare hostname or IP in `WS_HOST` and `/ws` in `WS_PATH`. Settings saved over BLE take precedence.

You can build without `secrets.h`. If the server host is empty after loading saved settings, the example skips microphone and speaker initialization. **Restart once after setting the first server over BLE to enable audio.** The connection attempt can start before the restart.

In a BLE command, use `WS wss://example.com|8443|/ws` to select TLS on port 8443. Without a scheme, the same port retains the existing TLS setting. Changing ports enables TLS only for 443 by default. In `secrets.h`, set `WS_USE_SSL` separately.

| Endpoint | `WS_HOST` | `WS_PORT` | `WS_USE_SSL` |
|---|---|---|---|
| PC on the LAN | `my-pc.local` | `8000` | `false` |
| TLS server | `example.com` | `443` | `true` |

Follow the [server setup instructions](../README.md#server-example-and-connection-settings) to start [run.py](../examples/server/run.py). The robot responds with Morse beeps by default. The same guide explains how to enable spoken replies. Expressions, motion and LEDs work in both modes. For weather forecasts, follow the [Muse integration guide](../examples/server/MUSE.md).

Connect to `ws://<server-ip>:8000/ws`. Replace `<server-ip>` with the PC’s LAN address. `0.0.0.0` is the bind address. Use a trusted network. The sample sends `ws://` traffic in clear text and does not verify the server certificate with `wss://`. Keep `.env`, `secrets.h` and memory files private.

### Display message format

Attach the following data to the chunk announcing rain and 18°C in Tokyo.

```json
{
  "type": "chunk",
  "metadata": {
    "display": {
      "duration_ms": 5000,
      "content": {
        "semantic": {
          "kind": "weather",
          "condition": "rain",
          "temperature_c": 18,
          "text": "東京は雨、18°C"
        }
      }
    }
  }
}
```

To display a text notice, preserve the rest of the `AIAvatarResponse` metadata when adding the request.

```python
def attach_display_text(response, text, duration_ms=5000):
    response.metadata = {
        **(response.metadata or {}),
        "display": {
            "duration_ms": duration_ms,
            "content": {"semantic": {"text": text}},
        },
    }
```

When several formats are present, the robot tries them in order.

1. **`bitmap`** uses the width, height and frames shown below. An oversized or undecodable bitmap allows fallback.
2. **`semantic.kind`** selects a registered renderer. [renderWeather](../src/renderers/WeatherRenderer.cpp) supports `sunny` / `clear`, `cloudy` / `overcast`, `rain` / `rainy` and `snow` / `snowy`. The icon and numeric `temperature_c` can appear independently.
3. **`semantic.text`** supplies fallback text when a renderer is missing or returns `false`. Glass2 wraps text, including Japanese, to fit the screen. It copies up to 255 bytes without splitting a UTF-8 character and displays the lines that fit.

Set `duration_ms` to a positive integer for the full presentation. At the same level, `priority` can be `"normal"` (default) or `"warning"`. If no content is usable, the current display continues.

The ESP32 WebSockets build used for the example limits incoming messages to 15 KiB, including JSON and Base64 audio and images. Send large images separately from audio.

## Sending a standalone WebSocket image

Send this JSON as one text message on the existing connection. Each `data` field is one Base64-encoded frame. The 8 × 8 rain cloud alternates every 250 ms for five seconds. You can also draw labels into the frames on the server.

```json
{
  "type": "display",
  "width": 8,
  "height": 8,
  "duration_ms": 5000,
  "priority": "normal",
  "frames": [
    {"data": "OGzG/wBEiAA=", "duration_ms": 250},
    {"data": "OGzG/wAARIg=", "duration_ms": 250}
  ]
}
```

For a still image, supply one frame and omit its individual `duration_ms` if desired. The overall `duration_ms` is required. Use `normal` or `warning` for priority.
