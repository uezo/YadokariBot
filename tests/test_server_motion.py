"""Run from the repository root with examples/server/.venv/bin/python -m unittest tests.test_server_motion."""

import io
import json
import unittest
import wave
from unittest.mock import AsyncMock, Mock

from aiavatar.adapter.base import Adapter
from aiavatar.adapter.websocket.server import AIAvatarWebSocketServer, WebSocketSessionData
from aiavatar.sts.llm.base import LLMServiceDummy
from aiavatar.sts.models import STSResponse
from examples.server.motion import register_motion


class MotionTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        # Use the installed tag parser, response hooks and PCM framing without opening a socket.
        self.server = server = AIAvatarWebSocketServer.__new__(AIAvatarWebSocketServer)
        Adapter.__init__(server, Mock())
        server.sessions = {"bot": WebSocketSessionData()}
        server.websockets = {"bot": AsyncMock()}
        server.interruption_context = None
        server.debug = False
        server.barge_in_protected_tags = ["ack"]
        server.response_audio_chunk_size = 512
        register_motion(server)

    async def send(self, kind="chunk", text="", tx="a", **kwargs):
        kwargs.setdefault("metadata", {})
        await self.server.handle_response(STSResponse(
            type=kind, session_id="bot", transaction_id=tx, text=text, **kwargs
        ))

    async def begin(self, tx="a"):
        await self.send("accepted", tx=tx)
        await self.send("start", tx=tx)

    def frames(self):
        return [json.loads(c.args[0]) for c in self.server.websockets["bot"].send_text.await_args_list]

    def motions(self):
        return [f["metadata"]["motion"] for f in self.frames() if "motion" in (f.get("metadata") or {})]

    async def test_split_face_and_motion(self):
        await self.begin()
        history = AsyncMock()
        history.get_histories.return_value = []
        llm = LLMServiceDummy(
            context_manager=history, voice_text_tag=["ack", "answer"], terminal_voice_text_tag="answer",
            response_text='<ack>うん！</ack>\n<answer><face name="joy" /><motion name="wave_hands" />やっほー！</answer>',
        )
        async for chunk in llm.chat_stream("ctx", "user", "手を振って"):
            await self.send(text=chunk.text, voice_text=chunk.voice_text, voice_text_tag=chunk.voice_text_tag)
        self.assertEqual(self.motions(), [{"name": "wave_hands"}])
        self.assertTrue(any((f.get("avatar_control_request") or {}).get("face_name") == "joy" for f in self.frames()))

    async def test_motion_once_before_pcm(self):
        await self.begin()
        await self.send(text="<answer>")
        audio = io.BytesIO()
        with wave.open(audio, "wb") as wav:
            wav.setparams((1, 2, 16000, 0, "NONE", ""))
            wav.writeframes(bytes(1536))
        await self.send(text='<motion name="turn_right" duration_ms="2000" />くるっ！',
                        voice_text_tag="answer", voice_text="くるっ！", audio_data=audio.getvalue(),
                        metadata={"display": {"duration_ms": 500}})
        await self.send(text='<motion name="forward" /></answer>')
        self.assertEqual(self.motions(), [{"name": "turn_right", "duration_ms": 2000}])
        frame = next(f for f in self.frames() if "motion" in f["metadata"])
        self.assertIn("pcm_format", frame["metadata"])
        self.assertIn("display", frame["metadata"])
        self.assertEqual(sum(bool(f.get("audio_data")) for f in self.frames()), 3)

    async def test_only_valid_answer_tags_and_new_response(self):
        await self.begin()
        await self.send(text='<ack><motion name="forward" /></ack>', voice_text_tag="ack")
        await self.send(text='<motion name="dance" /><answer>')
        for bad in ("0", "-1", "2.5", "4294967296", "1s"):
            await self.send(text=f'<motion name="forward" duration_ms="{bad}" />')
        await self.send(text='<motion name="unknown" />')
        await self.send(text='<motion name="sit" />')
        await self.send("start")
        await self.send(text='<motion name="dance" /></answer>')
        await self.begin("b")
        await self.send(text='<answer><motion name="stop" /></answer>', tx="b")
        self.assertEqual(self.motions(), [{"name": "sit"}, {"name": "stop"}])

    async def test_guardrail_and_outside_answer(self):
        await self.begin()
        await self.send(text='<answer>うん。</answer><motion name="dance" />')
        await self.send(text='<motion name="forward" />')
        await self.send(text='<answer><motion name="forward" />', metadata={"is_guardrail_triggered": True})
        self.assertEqual(self.motions(), [])
