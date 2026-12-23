"""Local speech synthesis with Piper for AIAvatarKit."""

import asyncio
from io import BytesIO
from math import isfinite
from pathlib import Path
from threading import Lock
import wave

from aiavatar.sts.tts import SpeechSynthesizer
from piper_tts import PiperVoice, SynthesisConfig


class PiperSpeechSynthesizer(SpeechSynthesizer):
    """playback_rate changes pitch and speed together. Increase length_scale to slow speech."""

    def __init__(
        self,
        *,
        model_path: str | Path,
        speaker_id: int | None = None,
        length_scale: float | None = None,
        playback_rate: float = 1.0,
        sample_rate: int | None = None,
        cache_dir: str | Path | None = None,
        **kwargs,
    ):
        if not isfinite(playback_rate) or playback_rate <= 0:
            raise ValueError("playback_rate must be finite and positive")
        path = Path(model_path).resolve()
        self._voice = PiperVoice.load(str(path))
        self._wav_rate = round(self._voice.config.sample_rate * playback_rate)
        self._config = SynthesisConfig(speaker_id=speaker_id, length_scale=length_scale)
        self._lock = Lock()
        self._model_path = str(path)
        super().__init__(sample_rate=sample_rate, cache_dir=cache_dir, **kwargs)

    async def make_synthesis_cache_key(self, text, style_info=None, language=None):
        return self.make_cache_key(
            url=self._model_path,
            json_body={
                "text": text,
                "speaker_id": self._config.speaker_id,
                "length_scale": self._config.length_scale,
                "wav_rate": self._wav_rate,
            },
        )

    async def generate(self, text: str, style_info=None, language=None) -> bytes:
        return await asyncio.to_thread(self._render, text)

    def _render(self, text: str) -> bytes:
        buffer = BytesIO()
        # Keep access serialized even if the awaiting conversation is cancelled.
        with self._lock, wave.open(buffer, "wb") as wav:
            # Set the playback clock directly, without resampling Piper's mono PCM.
            wav.setparams((1, 2, self._wav_rate, 0, "NONE", ""))
            self._voice.synthesize_wav(text, wav, syn_config=self._config, set_wav_format=False)
            if not wav.getnframes():
                return b""
        return buffer.getvalue()
