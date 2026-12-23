"""Optional AIAvatarKit tools and weather display. See MUSE.md for the run.py edits."""

import asyncio
import json
import logging
import os
from uuid import NAMESPACE_URL, uuid5

from aiavatar.adapter.models import AIAvatarResponse
from aiavatar.sts.llm.tools.openclaw_tool import OpenClawTool
from aiavatar.sts.models import STSRequest, STSResponse
from openai import AsyncOpenAI

logger = logging.getLogger(__name__)

MUSE_INSTRUCTIONS = """
## 依頼事項への対応
- 外部の情報検索や調査・作業が必要な依頼には、現在提供されている外部エージェントツールを使用する。
- `send_query_to_muse`を利用して、Muse（会話中では「ミューズちゃん」と呼んでよい）に調査や作業を依頼する。進捗状況は `check_running_muse_tasks` で確認できる。
- 「調べなくていい」「知識の中で教えて」と言われたときや、日常の雑談・一般的な相談ではツールを呼び出さず、手持ちの知識でテンポよく答える。その際、「確認していません」「不確かでごめんなさい」などと過剰に謝ったり免責を並べたりしない。

## 天気予報の表示
- 天気予報を聞かれたら、必要に応じてMuseに対象の場所・日時の天気と気温を調べてもらう。
- 調査結果の予報を実際に伝えるときだけ、<answer> の中で予報を話す直前に表示タグを1回入れる。表情タグを使う場合はその後に置き、表示タグと発話の間は改行しない。
- condition は晴れ sunny、曇り cloudy、雨 rain、雪 snow のいずれか。temperature_c は読み上げる摂氏の数値だけ。複数ある場合は質問に対応する予報のうち最初に伝えるものを選ぶ。不明な属性は推測せず省略する。
- 調査の予告・進捗、天気に触れただけの雑談、<ack> や <think> には表示タグを入れない。
- 例：<answer><display kind="weather" condition="rain" temperature_c="18" />明日の東京は雨で、最高気温は18度だよ。</answer>
"""

MEMORY_INSTRUCTIONS = """
## 記憶
- `save_memory` ツールが提供されている場合は、好き嫌いや呼び名、会話ルールなどユーザーのパーソナリティーに関することを保存する（提供されていない場合は言及しない）。
"""


class MuseTool(OpenClawTool):
    """Use Muse's progress/reply/cancel stream with the existing background tool lifecycle."""

    def __init__(self, *, api_key: str, base_url: str, model: str = "muse", timeout: float = 210.0):
        super().__init__(
            openclaw_api_key=api_key,
            openclaw_base_url=base_url,
            harness="muse",
            name="send_query_to_muse",
            stream=True,
            timeout=timeout,
            debug=True,
        )
        self.muse_model = model
        self.session_label = os.getenv("MUSE_SESSION_LABEL") or "yadokari-session"
        self._request_tasks = set()
        self._closed = False
        self.spec["function"]["description"] = (
            "Ask Muse to research information or perform a task. "
            "Send additional conditions for an ongoing task using this tool again. "
            "Results will be reported when Muse finishes."
        )
        self.spec["function"]["parameters"]["properties"]["query"]["description"] = (
            "The request or additional conditions to send to Muse."
        )

    async def _call_openclaw_api(self, query, context_id, user_id, task_id):
        if self._closed:
            raise asyncio.CancelledError("Muse tool is closing.")
        if not context_id:
            raise ValueError("A context_id is required for Muse conversations.")
        session_key = json.dumps([user_id, self.session_label], ensure_ascii=False, separators=(",", ":"))
        # Keep the original UUID namespace so existing Muse chats resume.
        session_id = str(uuid5(NAMESPACE_URL, f"aiavatarkit:amekoro:{session_key}"))
        task = asyncio.current_task()
        self._request_tasks.add(task)
        config = self.get_openclaw_config(user_id)
        try:
            async with asyncio.timeout(self.timeout):
                async with AsyncOpenAI(
                    api_key=config.openclaw_api_key,
                    base_url=config.openclaw_base_url,
                    timeout=self.timeout,
                    max_retries=0,
                ) as client:
                    stream = await client.chat.completions.create(
                        model=self.muse_model,
                        messages=[{"role": "user", "content": query}],
                        extra_body={"session_id": session_id},
                        stream=True,
                    )
                    replies = []
                    completed = False
                    async with stream:
                        async for chunk in stream:
                            metadata = chunk.model_dump().get("muse_proxy") or {}
                            kind = metadata.get("kind")
                            if kind == "cancel":
                                raise asyncio.CancelledError("Muse request superseded or canceled.")
                            if not chunk.choices:
                                continue
                            choice = chunk.choices[0]
                            text = choice.delta.content or ""
                            if kind == "progress":
                                self.add_progress(task_id, text)
                            elif kind == "reply":
                                replies.append(text)
                            if choice.finish_reason == "stop":
                                completed = True
                    if not completed or not "".join(replies).strip():
                        raise RuntimeError("Muse did not complete a reply.")
                    return "".join(replies)
        finally:
            self._request_tasks.discard(task)

    def get_running_tasks(self, context_id=None, user_id=None):
        if not context_id and not user_id:
            return []
        return [
            {"request": task["request"], "progress": task["progress"]}
            for task in self._running_tasks.values()
            if (not context_id or task["context_id"] == context_id)
            and (not user_id or task["user_id"] == user_id)
        ]

    async def aclose(self):
        self._closed = True
        tasks = self._request_tasks | self._background_tasks
        tasks.discard(asyncio.current_task())
        for task in tasks:
            task.cancel()
        if tasks:
            await asyncio.gather(*tasks, return_exceptions=True)


def register_muse(llm, app_websocket, *, memory=False):
    """Attach tools to the existing server and return an async shutdown callback."""
    api_key = os.getenv("MUSE_API_KEY")
    base_url = os.getenv("MUSE_BASE_URL")
    if not api_key or not base_url:
        raise RuntimeError("Set MUSE_API_KEY and MUSE_BASE_URL in examples/server/.env.")

    llm.system_prompt += MUSE_INSTRUCTIONS
    muse_tool = MuseTool(api_key=api_key, base_url=base_url)
    # Preserve this instance so the completion callback registered below is used.
    # OpenAIResponsesWebSocketService requires the flattened Responses tool schema.
    muse_tool.spec = {
        "type": "function",
        "name": muse_tool.spec["function"]["name"],
        "description": muse_tool.spec["function"]["description"],
        "parameters": muse_tool.spec["function"]["parameters"],
    }
    llm.add_tool(muse_tool, use_original=True)

    check_tool = muse_tool.create_check_tool(name="check_running_muse_tasks")
    llm.add_tool(check_tool)

    @muse_tool.on_completed
    async def on_muse_response(result: dict | None, metadata: dict):
        answer = (result or {}).get("answer") or "Museから応答を受け取れませんでした。"
        user_id = metadata["user_id"]
        context_id = metadata["context_id"]
        session_id = metadata.get("session_id")

        prompt = f"$Museから応答がありました。ユーザーに伝えてください:\n\n{answer}"
        if not session_id or session_id not in app_websocket.websockets:
            logger.warning("Muse response could not be delivered: user=%s, session=%s", user_id, session_id)
            return

        async for resp in app_websocket.sts.invoke(
            STSRequest(
                session_id=session_id,
                user_id=user_id,
                context_id=context_id,
                channel=metadata.get("channel"),
                text=prompt,
                wait_in_queue=True,
                skip_quick_response=True,
                allow_merge=False,
            )
        ):
            await app_websocket.handle_response(resp)

    register_weather(app_websocket)
    close_memory = register_memory(llm, app_websocket) if memory else None

    async def close_muse():
        try:
            await muse_tool.aclose()
        finally:
            if close_memory:
                await close_memory()

    return close_muse


WEATHER_LABELS = {
    "sunny": "晴れ", "clear": "晴れ", "cloudy": "曇り", "overcast": "曇り",
    "rain": "雨", "rainy": "雨", "snow": "雪", "snowy": "雪",
}


def weather_display(attributes: dict) -> dict | None:
    if attributes.get("kind") != "weather":
        return None

    semantic = {"kind": "weather"}
    labels = []
    condition = attributes.get("condition", "").strip().lower()
    if condition in WEATHER_LABELS:
        semantic["condition"] = condition
        labels.append(WEATHER_LABELS[condition])

    try:
        temperature = float(attributes.get("temperature_c", ""))
    except ValueError:
        temperature = None
    if temperature is not None and -100 <= temperature <= 100:
        semantic["temperature_c"] = temperature
        labels.append(f"{temperature:g}°C")

    if not labels:
        return None
    semantic["text"] = " ".join(labels)
    return {"duration_ms": 5000, "content": {"semantic": semantic}}


def register_weather(app_websocket):
    app_websocket.register_control_tag("display")

    @app_websocket.on_response
    async def attach_weather_display(response: AIAvatarResponse, sts_response: STSResponse):
        data = app_websocket.sessions[response.session_id].data
        if response.type in ("accepted", "final", "canceled", "error", "stop"):
            data.pop("weather_display", None)
            return
        if response.type != "chunk" or response.metadata.get("is_guardrail_triggered"):
            return

        # AIAvatarKit may split <answer>, <display .../> and the speech into separate chunks.
        state = data.get("weather_display")
        if not state or state["transaction_id"] != response.transaction_id:
            state = data["weather_display"] = {"transaction_id": response.transaction_id}
        if state.get("shown"):
            return
        if "<answer>" in (response.text or "") or response.voice_text_tag == "answer":
            state["in_answer"] = True
        if not state.get("in_answer"):
            return

        for tag in response.control_tags or []:
            if tag.name == "display":
                display = weather_display(tag.attributes)
                if display:
                    state["pending"] = display
                    break

        if response.voice_text_tag == "answer" and (response.voice_text or "").strip():
            display = state.pop("pending", None)
            if display and "display" not in response.metadata:
                response.metadata = {**response.metadata, "display": display}
                state["shown"] = True


def register_memory(llm, app_websocket):
    from aiavatar.sts.llm.tools.memory import MemoryTool

    llm.system_prompt += MEMORY_INSTRUCTIONS
    memory_update_client = AsyncOpenAI(api_key=os.environ["OPENAI_API_KEY"])
    memory_tool = MemoryTool(
        character_memory_dir=os.getenv("CHARACTER_MEMORY_DIR") or "memories/yadokari",
        update_client=memory_update_client,
        update_model=llm.model,
        reasoning_effort=None,
    )
    memory_tool.immediate_message = (
        "Memory update accepted and running in the background; it has not finished yet. "
        "Do not claim it is saved or forgotten yet. Only errors or clarification requests "
        "will be reported."
    )
    memory_tool.background_timeout = None

    def start_memory_update(content: str, metadata: dict = None, forget: bool = False):
        # Track the save itself, including before the deferred completion callback starts.
        task = asyncio.create_task(memory_tool.save_memory(content, metadata=metadata, forget=forget))
        memory_tool._background_tasks.add(task)
        task.add_done_callback(memory_tool._background_tasks.discard)
        return task

    memory_tool.func = start_memory_update

    @memory_tool.on_completed
    async def on_memory_completed(result: dict | None, metadata: dict):
        status = result.get("status") if result is not None else "error"
        if status == "needs_clarification":
            reason = result.get("reason") or "どの記憶をどう変更するか確認してください。"
            message = f"記憶の更新は保留中です。ユーザーへの確認が必要です: {reason}"
        elif status == "error":
            message = "記憶の更新に失敗しました。記憶できていないことをユーザーに伝えてください。"
        else:
            return

        session_id = metadata.get("session_id")
        if not session_id or session_id not in app_websocket.websockets:
            logger.warning("Memory notification could not be delivered: status=%s, session=%s", status, session_id)
            return

        try:
            async for response in app_websocket.sts.invoke(STSRequest(
                session_id=session_id,
                user_id=metadata["user_id"],
                context_id=metadata["context_id"],
                channel=metadata.get("channel"),
                text=(
                    "$記憶の更新結果に関する内部通知です。以下をユーザーに短く伝え、"
                    "確認が必要な場合は質問してください。この通知をきっかけに"
                    f"記憶の更新を再実行しないでください。\n\n{message}"
                ),
                allow_merge=False,
                wait_in_queue=True,
                skip_quick_response=True,
            )):
                await app_websocket.handle_response(response)
        except Exception:
            logger.exception("Failed to deliver memory update notification")

    llm.add_tool(memory_tool)

    @llm.get_system_prompt
    async def get_system_prompt(context_id, user_id, system_prompt_params):
        memory = await memory_tool.get_prompt(user_id) if user_id else ""
        return llm.system_prompt + "\n\n" + memory if memory else llm.system_prompt

    async def close_memory():
        try:
            tasks = list(memory_tool._background_tasks)
            if tasks:
                try:
                    await asyncio.wait(tasks, timeout=30)
                finally:
                    for task in tasks:
                        if not task.done():
                            task.cancel()
                    await asyncio.gather(*tasks, return_exceptions=True)
        finally:
            await memory_update_client.close()

    return close_memory
