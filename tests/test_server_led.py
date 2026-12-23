"""Run from the repository root with examples/server/.venv/bin/python -m unittest tests.test_server_led."""

import io
import json
import unittest
import wave
from unittest.mock import AsyncMock, Mock

from aiavatar.adapter.base import Adapter
from aiavatar.adapter.websocket.server import AIAvatarWebSocketServer, WebSocketSessionData
from aiavatar.sts.llm.base import LLMServiceDummy
from aiavatar.sts.models import STSResponse
from examples.server.led import register_led
from examples.server.motion import register_motion


class LedTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        # Run the real control-tag parser and WebSocket response hooks offline.
        self.server = server = AIAvatarWebSocketServer.__new__(AIAvatarWebSocketServer)
        Adapter.__init__(server, Mock())
        server.sessions = {"bot": WebSocketSessionData()}
        server.websockets = {"bot": AsyncMock()}
        server.interruption_context = None
        server.debug = False
        server.barge_in_protected_tags = ["ack"]
        server.response_audio_chunk_size = 512
        register_motion(server)
        register_led(server)
        server.register_control_tag("display")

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

    def leds(self):
        return [t["attributes"] for f in self.frames() for t in f.get("control_tags") or [] if t["name"] == "led"]

    def test_attributes(self):
        for name in ("gaming", "comet", "breathe", "candle", "off"):
            tags = self.server.parse_control_tags(f'<led name="{name.upper()}" />')
            self.assertEqual(tags[0].attributes, {"name": name})
        for bad in ("", 'name="blink"', 'name="off" pixels="123456789012345"', 'name="comet" extra="1"',
                    'pixels="123"', 'pixels="1234567890123456"', 'pixels="12345678901234X"', 'pixels="１23456789012345"'):
            self.assertEqual(self.server.parse_control_tags(f"<led {bad} />"), [])

    async def test_split_answer_and_other_controls(self):
        await self.begin()
        history = AsyncMock()
        history.get_histories.return_value = []
        llm = LLMServiceDummy(
            context_manager=history, voice_text_tag=["ack", "answer"], terminal_voice_text_tag="answer",
            response_text='<ack><led name="off" />うん！</ack>\n<think><led name="comet" /></think>\n'
                          '<answer><face name="joy" /><motion name="sit" /><led name="candle" />'
                          '<display kind="weather" />ゆらゆら。</answer>',
        )
        async for chunk in llm.chat_stream("ctx", "user", "キャンドルにして"):
            await self.send(text=chunk.text, voice_text=chunk.voice_text, voice_text_tag=chunk.voice_text_tag)
        self.assertEqual(self.leds(), [{"name": "candle"}])
        frames = self.frames()
        self.assertEqual("".join(f.get("voice_text") or "" for f in frames), "うん！ゆらゆら。")
        self.assertTrue(any((f["metadata"] or {}).get("motion") == {"name": "sit"} for f in frames))
        self.assertTrue(any((f["avatar_control_request"] or {}).get("face_name") == "joy" for f in frames))
        self.assertTrue(any(t["name"] == "display" for f in frames for t in f.get("control_tags") or []))
        self.assertFalse(any("led" in (f["metadata"] or {}) for f in frames))

    async def test_led_once_before_split_pcm(self):
        await self.begin()
        audio = io.BytesIO()
        with wave.open(audio, "wb") as wav:
            wav.setparams((1, 2, 16000, 0, "NONE", ""))
            wav.writeframes(bytes(1536))
        await self.send(text="<answer>")
        await self.send(text='<led name="gaming" />いくよ！</answer>', voice_text_tag="answer",
                        voice_text="いくよ！", audio_data=audio.getvalue())
        chunks = [f for f in self.frames() if f["type"] == "chunk"]
        self.assertEqual(self.leds(), [{"name": "gaming"}])
        self.assertEqual(chunks[-4]["control_tags"][0]["name"], "led")
        self.assertFalse(chunks[-4]["audio_data"])
        self.assertTrue(all(f["audio_data"] for f in chunks[-3:]))

    async def test_mixed_sections_and_one_instruction_per_transaction(self):
        await self.begin()
        await self.send(text='<think><led name="off" /></think><answer><face name="joy" />'
                             '<led pixels="200000000000002" /><led name="gaming" /><display kind="weather" />'
                             '</answer><led name="comet" />')
        self.assertEqual([t["name"] for t in self.frames()[-1]["control_tags"]], ["face", "led", "display"])
        await self.send("start")
        await self.send(text='<answer><led name="off" /></answer>')
        await self.begin("b")
        await self.send(text='<answer>はい。</answer><led name="gaming" />', tx="b")
        await self.begin("c")
        await self.send(text='<answer><led name="off" /></answer>', tx="c")
        self.assertEqual(self.leds(), [{"pixels": "200000000000002"}, {"name": "off"}])

    async def test_interruption_and_guardrail(self):
        await self.begin()
        await self.send(text="<answer>")
        await self.begin("b")
        await self.send(text='<led name="candle" />')
        await self.send(text='<led name="candle" />', tx="b")
        await self.send(text='<answer><led name="candle" /></answer>', tx="b", voice_text_tag="ack")
        await self.send(text='<answer><led name="gaming" />', tx="b", metadata={"is_guardrail_triggered": True})
        await self.send(text='<answer><led name="off" />', tx="b")
        await self.begin("c")
        await self.send(text="<answer>", tx="c")
        await self.send("stop", tx="c")
        await self.send(text='<answer><led name="comet" />', tx="c")
        self.assertEqual(self.leds(), [])
