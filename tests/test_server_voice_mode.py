"""Exercise the server's voice selection without an API key, network or voice models."""

from contextlib import chdir
import os
from pathlib import Path
import runpy
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch


class VoiceModeTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.server = Path(__file__).resolve().parents[1] / "examples" / "server"
        self.enterContext(chdir(self.enterContext(TemporaryDirectory())))
        self.enterContext(patch.object(sys, "path", [str(self.server), *sys.path]))
        self.enterContext(patch.dict(os.environ, OPENAI_API_KEY="test"))
        os.environ.pop("VOICE_MODE", None)
        self.enterContext(patch("dotenv.load_dotenv"))
        self.enterContext(patch("aiavatar.sts.vad.silero.SileroSpeechDetector"))
        self.enterContext(patch.dict(sys.modules))
        sys.modules.pop("tts_piper", None)

    async def start(self, mode):
        os.environ["VOICE_MODE"] = mode
        server = runpy.run_path(str(self.server / "run.py"))
        app = server["app"]
        await self.enterAsyncContext(app.router.lifespan_context(app))
        return server

    async def test_morse_needs_no_speech_engines(self):
        sys.modules["tts_piper"] = None
        voicevox = self.enterContext(patch("aiavatar.sts.tts.voicevox.VoicevoxSpeechSynthesizer"))
        for mode in ("morse", "  "):
            with self.subTest(mode=mode):
                server = await self.start(mode)
                self.assertIsInstance(server["tts"], server["MorseSpeechSynthesizer"])
        voicevox.assert_not_called()

    async def test_morse_plays_a_cue_for_unreadable_text(self):
        tts = (await self.start("morse"))["tts"]
        cue = await tts.synthesize("ピ")
        self.assertTrue(cue)
        self.assertEqual(await tts.synthesize("안녕", language="ko"), cue)
        with patch("tts_morse._read_kanji", side_effect=ValueError):
            self.assertEqual(await tts.synthesize("你好", language="zh"), cue)
        self.assertFalse(await tts.synthesize("  "))

    async def test_speech_loads_three_voices_and_routes_by_language(self):
        piper = sys.modules["piper_tts"] = Mock()
        piper.PiperVoice.load.return_value.config.sample_rate = 22050
        Path("piper_voices").mkdir()
        for name in ("en_GB-cori-medium", "zh_CN-huayan-medium", "ko_KR-kss-medium"):
            for suffix in (".onnx", ".onnx.json"):
                Path("piper_voices", name + suffix).touch()
        server = await self.start(" Speech ")
        self.assertEqual(piper.PiperVoice.load.call_count, 3)
        voices = server["tts"].synthesizers
        self.assertIs(voices["other"], voices["en"])
        for language, route in [(None, "ja"), ("ja-JP", "ja"), ("en-GB", "en"),
                                ("zh-Hant-TW", "zh"), ("ko", "ko"), ("fr", "other")]:
            self.assertEqual(server["tts_route"]("", None, language), route)

    async def test_invalid_mode(self):
        with self.assertRaisesRegex(RuntimeError, "VOICE_MODE.*morse.*speech"):
            await self.start("speach")

    async def test_missing_piper(self):
        sys.modules["piper_tts"] = None
        with self.assertRaisesRegex(RuntimeError, "requirements-speech.txt"):
            await self.start("speech")

    async def test_missing_models(self):
        sys.modules["piper_tts"] = Mock()
        with self.assertRaisesRegex(RuntimeError, "Missing Piper model"):
            await self.start("speech")
