"""Check the standard server and optional Muse integration without real credentials, audio models or web requests."""

from contextlib import chdir
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import AsyncMock, Mock, patch

from aiavatar.adapter.websocket.server import WebSocketSessionData
from aiavatar.sts.models import STSResponse


class MuseTest(unittest.IsolatedAsyncioTestCase):
    async def test_standard_and_muse(self):
        server_dir = Path(__file__).resolve().parents[1] / "examples" / "server"
        # AIAvatarKit opens its SQLite store in the working directory.
        self.enterContext(chdir(self.enterContext(TemporaryDirectory())))
        self.enterContext(patch.object(sys, "path", [str(server_dir), *sys.path]))
        self.enterContext(patch.dict(sys.modules, piper_tts=None))
        self.enterContext(patch.dict(os.environ, OPENAI_API_KEY="test"))
        os.environ.pop("VOICE_MODE", None)
        self.enterContext(patch("dotenv.load_dotenv"))
        self.enterContext(patch("aiavatar.sts.vad.silero.SileroSpeechDetector"))
        os.environ.pop("MUSE_API_KEY", None)
        os.environ.pop("MUSE_BASE_URL", None)

        import run
        await self.enterAsyncContext(run.app.router.lifespan_context(run.app))
        self.assertEqual(run.VOICE_MODE, "morse")
        self.assertTrue(await run.tts.synthesize("こんにちは"))
        self.assertFalse(run.llm.tools)
        self.assertNotIn("Muse", run.llm.system_prompt)
        self.assertNotIn("save_memory", run.llm.system_prompt)
        tags = '<motion name="sit" /><led name="off" /><display kind="weather" />'
        self.assertEqual([t.name for t in run.app_websocket.parse_control_tags(tags)], ["motion", "led"])

        os.environ.update(MUSE_API_KEY="test", MUSE_BASE_URL="http://localhost:8766/v1",
                          CHARACTER_MEMORY_DIR="memories/test")
        import muse
        from aiavatar.sts.llm.tools.memory import MemoryTool

        close_muse = muse.register_muse(run.llm, run.app_websocket)
        self.addAsyncCleanup(close_muse)
        self.assertEqual(set(run.llm.tools), {"send_query_to_muse", "check_running_muse_tasks"})
        self.assertIn("send_query_to_muse", run.llm.system_prompt)
        await self.check_muse_stream(muse, run.llm.tools["send_query_to_muse"])
        await self.check_weather(run.app_websocket)

        close_memory = muse.register_memory(run.llm, run.app_websocket)
        self.addAsyncCleanup(close_memory)
        self.assertIn("save_memory", run.llm.tools)
        with patch.object(MemoryTool, "get_prompt", AsyncMock(return_value="saved")):
            prompt = await run.llm._get_system_prompt("ctx", "user", {})
            self.assertIn("saved", prompt)

    async def check_muse_stream(self, module, tool):
        def event(kind, text, finish=None):
            chunk = Mock(choices=[Mock(delta=Mock(content=text), finish_reason=finish)])
            chunk.model_dump.return_value = {"muse_proxy": {"kind": kind}}
            return chunk

        stream = AsyncMock()
        stream.__aiter__.return_value = [
            event("progress", "checking"), event("reply", "rain"), event("reply", " 18°C", "stop"),
        ]
        with patch.object(module, "AsyncOpenAI") as client:
            create = AsyncMock(return_value=stream)
            client.return_value.__aenter__.return_value.chat.completions.create = create
            result = await tool.func("weather", metadata={"user_id": "user", "context_id": "ctx"})
        self.assertEqual(result["answer"], "rain 18°C")
        self.assertTrue(create.await_args.kwargs["stream"])
        self.assertEqual(tool.get_running_tasks(user_id="user"), [])

    async def check_weather(self, adapter):
        adapter.sessions["bot"] = WebSocketSessionData()
        adapter.websockets["bot"] = AsyncMock()
        try:
            for kind in ("accepted", "start"):
                await adapter.handle_response(STSResponse(
                    type=kind, session_id="bot", transaction_id="tx", text="", metadata={},
                ))
            for text, voice in [('<answer><display kind="weather" condition="rain" temperature_c="18" />', ""),
                                ("雨だよ", "雨だよ"), ("またね", "またね")]:
                await adapter.handle_response(STSResponse(
                    type="chunk", session_id="bot", transaction_id="tx", text=text,
                    voice_text=voice, voice_text_tag="answer", metadata={},
                ))
            frames = [call.args[0] for call in adapter.websockets["bot"].send_text.await_args_list]
            metadata = [json.loads(frame).get("metadata") or {} for frame in frames]
            displays = [m["display"] for m in metadata if "display" in m]
            self.assertEqual(len(displays), 1)
            self.assertEqual(displays[0]["duration_ms"], 5000)
            self.assertEqual(displays[0]["content"]["semantic"]["temperature_c"], 18)
        finally:
            del adapter.sessions["bot"]
            del adapter.websockets["bot"]
