"""Exercise the Piper speech synthesizer without installing a voice model."""

from io import BytesIO
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch
import wave


class PiperTest(unittest.IsolatedAsyncioTestCase):
    async def test_wav_and_cache(self):
        def render(text, wav, syn_config, set_wav_format):
            self.assertFalse(set_wav_format)
            if text != "...":
                wav.writeframes(b"\x01\x00" * 2205)

        voice = Mock()
        voice.config.sample_rate = 22050
        voice.synthesize_wav.side_effect = render
        piper = SimpleNamespace(PiperVoice=Mock(), SynthesisConfig=SimpleNamespace)
        piper.PiperVoice.load.return_value = voice
        with patch.dict(sys.modules, piper_tts=piper):
            from examples.server.tts_piper import PiperSpeechSynthesizer

        cache = self.enterContext(TemporaryDirectory())

        def make_tts(**kwargs):
            tts = PiperSpeechSynthesizer(cache_dir=cache, **kwargs)
            self.addAsyncCleanup(tts.close)
            return tts

        tts = make_tts(model_path="english.onnx")
        audio = await tts.synthesize("Hello!")
        with wave.open(BytesIO(audio)) as wav:
            self.assertEqual(wav.getframerate(), 22050)
            self.assertEqual(wav.getnframes(), 2205)
        self.assertEqual(await tts.synthesize("Hello!"), audio)
        voice.synthesize_wav.assert_called_once()
        piper.PiperVoice.load.assert_called_once()

        for options in ({"model_path": "other.onnx"}, {"model_path": "english.onnx", "speaker_id": 1},
                        {"model_path": "english.onnx", "length_scale": 0.9}):
            await make_tts(**options).synthesize("Hello!")
        self.assertEqual(voice.synthesize_wav.call_count, 4)
        converted = make_tts(model_path="english.onnx", sample_rate=16000)
        resampled = await converted.synthesize("Hello!")
        with wave.open(BytesIO(resampled)) as wav:
            self.assertEqual(wav.getframerate(), 16000)
            self.assertEqual(wav.getnframes(), 1600)
        self.assertEqual(await converted.synthesize("Hello!"), resampled)
        self.assertEqual(await tts.synthesize("Hello!"), audio)
        self.assertEqual(voice.synthesize_wav.call_count, 5)
        higher = make_tts(model_path="english.onnx", playback_rate=1.26)
        with wave.open(BytesIO(await higher.synthesize("Hello!"))) as wav:
            self.assertEqual(wav.getframerate(), 27783)
            self.assertEqual(wav.getnframes(), 2205)
        self.assertEqual(voice.synthesize_wav.call_count, 6)
        self.assertEqual(await tts.synthesize("..."), b"")
