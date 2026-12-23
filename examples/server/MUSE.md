# Adding Muse to run.py

[日本語](MUSE_ja.md)

Once the [standard server](run.py) works, use [muse.py](muse.py) to add background research, progress checks and weather on Glass2. Edit `.env` and `run.py`. Persistent memory is optional.

## 1. Configure the endpoint

Set these entries in your existing `.env`. Replace the example URL with your Muse proxy’s API root.

```dotenv
MUSE_BASE_URL=https://muse.example.com/v1
MUSE_API_KEY=your-muse-key
```

Requests go to this endpoint. It must accept model `muse` and `session_id` and stream Chat Completions with `muse_proxy.kind` events (`progress`, `reply`, `cancel`). Each combination of firmware `USER_ID` and `MUSE_SESSION_LABEL` (default `yadokari-session`) reuses the same Muse chat.

## 2. Register the tools

Add this import to `run.py`.

```python
from muse import register_muse
```

In step 4, add this line immediately after `register_led(app_websocket)`.

```python
close_muse = register_muse(llm, app_websocket)
```

The model calls `send_query_to_muse` to start a task and `check_running_muse_tasks` to check progress. The completion callback delivers results to the original connection. A forecast’s `<display>` tag becomes a [Glass2 display request](../../docs/display.md#showing-a-weather-forecast).

**To save memories**, replace the line above with `close_muse = register_muse(llm, app_websocket, memory=True)`. MemoryTool reads and writes per-user memories under `memories/yadokari` and `memories/shared` by default. Assign a different `USER_ID` to each user. Keep memory files and `.env` private.

## 3. Close background tasks

Replace the `lifespan` function in step 5 with the following. This cancels Muse tasks and allows up to 30 seconds for optional memory updates before closing sessions.

```python
@asynccontextmanager
async def lifespan(app):
    try:
        yield
    finally:
        try:
            await close_muse()
        finally:
            try:
                for session_id in list(app_websocket.sessions):
                    await app_websocket.sts.finalize(session_id)
            finally:
                await app_websocket.sts.shutdown()
```

## 4. Try a forecast

Start the server as usual from `examples/server`. Keep the robot’s WebSocket path at `/ws`.

```sh
python -m uvicorn run:app --host 0.0.0.0
```

Ask “明日の東京の天気を調べて” (look up tomorrow’s weather in Tokyo). When the forecast includes a valid display tag, Glass2 shows the weather icon or temperature for five seconds. Progress updates alone leave the display unchanged.
