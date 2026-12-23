import asyncio
import io
import math
import re
import unicodedata
import wave
from collections.abc import Iterator, Sequence

import numpy as np

from aiavatar.sts.tts import SpeechSynthesizer


# International Morse and Wabun (無線局運用規則, 別表第一号).
_CODES = {
    "A": ".-", "B": "-...", "C": "-.-.", "D": "-..", "E": ".",
    "F": "..-.", "G": "--.", "H": "....", "I": "..", "J": ".---",
    "K": "-.-", "L": ".-..", "M": "--", "N": "-.", "O": "---",
    "P": ".--.", "Q": "--.-", "R": ".-.", "S": "...", "T": "-",
    "U": "..-", "V": "...-", "W": ".--", "X": "-..-", "Y": "-.--", "Z": "--..",
    "0": "-----", "1": ".----", "2": "..---", "3": "...--", "4": "....-",
    "5": ".....", "6": "-....", "7": "--...", "8": "---..", "9": "----.",
    ".": ".-.-.-", ",": "--..--", ":": "---...", "?": "..--..", "'": ".----.",
    "-": "-....-", "(": "-.--.", ")": "-.--.-", "/": "-..-.", "=": "-...-",
    "+": ".-.-.", '"': ".-..-.", "@": ".--.-.", "!": "-.-.--",
    "ア": "--.--", "イ": ".-", "ウ": "..-", "エ": "-.---", "オ": ".-...",
    "カ": ".-..", "キ": "-.-..", "ク": "...-", "ケ": "-.--", "コ": "----",
    "サ": "-.-.-", "シ": "--.-.", "ス": "---.-", "セ": ".---.", "ソ": "---.",
    "タ": "-.", "チ": "..-.", "ツ": ".--.", "テ": ".-.--", "ト": "..-..",
    "ナ": ".-.", "ニ": "-.-.", "ヌ": "....", "ネ": "--.-", "ノ": "..--",
    "ハ": "-...", "ヒ": "--..-", "フ": "--..", "ヘ": ".", "ホ": "-..",
    "マ": "-..-", "ミ": "..-.-", "ム": "-", "メ": "-...-", "モ": "-..-.",
    "ヤ": ".--", "ユ": "-..--", "ヨ": "--",
    "ラ": "...", "リ": "--.", "ル": "-.--.", "レ": "---", "ロ": ".-.-",
    "ワ": "-.-", "ヰ": ".-..-", "ヱ": ".--..", "ヲ": ".---", "ン": ".-.-.",
    "\u3099": "..", "\u309a": "..--.", "ー": ".--.-", "、": ".-.-.-",
    "」": ".-.-..", "（": "-.--.-", "）": ".-..-.",
}
_SMALL_KANA = str.maketrans("ァィゥェォッャュョヮヵヶ", "アイウエオツヤユヨワカケ")
_DIGITS = str.maketrans("〇一二三四五六七八九", "0123456789")
_KANJI = r"々\u3400-\u4dbf\u4e00-\u9fff\uf900-\ufaff\U00020000-\U0002fa1f\U00030000-\U000323af"
_KANJI_WORD = re.compile(f"[{_KANJI}][{_KANJI}ぁ-ゖ]*")
# Digits and spaces between kana do not interrupt a Wabun passage.
_WABUN_RUN = re.compile(r"[ァ-ンー][ァ-ンー\u3099\u309a、」]*(?:[0-9\s]+[ァ-ンー\u3099\u309a、」]+)*")
# Keep callsigns, model numbers and punctuation with the Latin text.
_LATIN = re.compile(r"\((?P<group>[^()ァ-ンー]*)\)|[A-Z0-9.,:?!'/@+=-]+")
_HORE = "-..---"  # Enter Wabun. Each prosign is keyed as one continuous character.
_RATA = "...-."   # Return to international Morse.


def _read_kanji(text: str) -> str:
    if not _KANJI_WORD.search(text):
        return text
    try:
        from pykakasi import kakasi
    except ImportError as ex:
        raise ImportError(
            "Kanji input requires pykakasi. Install pykakasi or supply kana."
        ) from ex

    converter = kakasi()

    def reading(match: re.Match) -> str:
        word = match.group()
        parts = converter.convert(word)
        # Unknown characters may be omitted entirely or have an empty reading.
        kana = "".join(p["kana"] for p in parts)
        if (
            "".join(p["orig"] for p in parts) != word
            or any(not p["kana"] for p in parts)
            or _KANJI_WORD.search(kana)
        ):
            raise ValueError(f"Cannot read {word!r}. Supply its reading in kana.")
        return kana

    return _KANJI_WORD.sub(reading, text)


def _normalize(text: str, max_reading_chars: int | None = None) -> str:
    # Avoid the extra space NFKC adds to ゛ and ゜.
    text = text.replace("゛", "\u3099").replace("゜", "\u309a")
    text = unicodedata.normalize("NFKC", text)
    # A zero marks digit-by-digit notation, e.g. 二〇二六. Keep 一人 and similar words intact.
    text = re.sub(
        r"[〇一二三四五六七八九]+",
        lambda m: m[0].translate(_DIGITS) if "〇" in m[0] else m[0],
        text,
    )
    text = _read_kanji(text)
    # Read whole words first and keep the voicing mark with its kana.
    if max_reading_chars is not None:
        text = text[:max_reading_chars]
    # Decompose voiced kana into two separately timed characters.
    text = unicodedata.normalize("NFD", text.upper())
    text = "".join(chr(ord(c) + 0x60) if "ぁ" <= c <= "ゖ" else c for c in text)
    return text.translate(_SMALL_KANA).replace("。", " ")


def _characters(text: str) -> Iterator[str]:
    for char in text:
        if char.isspace():
            yield " "
        elif char in _CODES:
            yield _CODES[char]


def _wabun_body(text: str) -> str:
    def enclose(match: re.Match) -> str:
        # Both widths of parentheses are ASCII after NFKC. Reuse explicit groups.
        if match["group"] is not None:
            return f"（{match['group'].strip()}）"
        token = match[0]
        if re.search(r"[A-Z+=/]", token):
            return f"（{token}）"
        return token

    body = _LATIN.sub(enclose, text)
    # Keep adjacent Latin words in a single pair of Wabun parentheses.
    body = re.sub(r"）([ \t]+)（", r"\1", body)
    # Parentheses around Japanese prose do not signal a switch to Latin.
    return body.replace("(", " ").replace(")", " ")


def _transmission(text: str, mode: str) -> Iterator[str]:
    if mode == "international":
        # English message with one or more Japanese passages.
        start = 0
        for match in _WABUN_RUN.finditer(text):
            yield from _characters(text[start:match.start()])
            yield _HORE
            yield from _characters(match[0])
            yield _RATA
            start = match.end()
        yield from _characters(text[start:])
    elif mode == "wabun":
        yield from _characters(_wabun_body(text))
    elif _WABUN_RUN.search(text):
        yield _HORE
        yield from _characters(_wabun_body(text).strip())
        yield _RATA
    else:
        yield from _characters(text)


# Each mark advances one step in a short phrase. Pitches are semitones relative
# to frequency. A step can be a glide, a stepped arpeggio or a single note.
_PHRASES = {
    "normal": ((0,),),
    "cute": (
        # Start, sustain and end of each beep.
        (-4, 0, 1), (1, 3, 5), (4, 0, -2), (-1, 0, 6),
        (5, 1, 1), (0, -1, 4), (3, 3, 5), (1, 0, -5),
        (-4, 0, 0), (2, 2, 5), (-1, 0, -1), (0, 0, 4), (4, 0, -3),
    ),
    "chiptune": ((-12, -8, -5), (-5, 0, 4), (0, -5, -8), (-8, -5, 0)),
    "bell": ((0,), (7,), (4,), (12,), (9,), (7,), (2,), (-5,)),
}


# Semitone offsets for the first, middle and last marks of each character.
# A character with a single mark uses the middle pitch.
_INTONATION = {
    "neutral": (0, 0, 0),
    "happy": (1, 2, 3),
    "sad": (-1, -2, -3),
    "angry": (3, 1, -1),
    "excited": (2, 3, 4),
    "calm": (-1, -1, -1),
}


def _style_pitch(style: str | float) -> tuple[float, float, float]:
    if style in _INTONATION:
        return _INTONATION[style]
    try:
        shift = float(style)
    except (TypeError, ValueError):
        raise ValueError(f"Unknown Morse style: {style!r}") from None
    if not -12 <= shift <= 12:
        raise ValueError("Morse pitch shift must be between -12 and 12 semitones")
    return shift, shift, shift


def _tone(
    mark: str, unit: int, sample_rate: int, frequency: float, volume: float,
    speaker: str, notes: tuple[int, ...],
) -> bytes:
    frames = unit if mark == "." else 3 * unit
    index = np.arange(frames)
    if speaker == "normal":
        samples = np.sin(index * (2 * np.pi * frequency / sample_rate))
    elif speaker == "cute":
        # Hold a pure tone through the middle third, with bends at the edges.
        start, sustain, end = notes
        pitch = np.interp(index / frames, (0, 1 / 3, 2 / 3, 1), (start, sustain, sustain, end))
        hz = frequency * np.exp2(pitch / 12)
        phase = np.cumsum(hz) * (2 * np.pi / sample_rate)
        samples = np.sin(phase)
    elif speaker == "chiptune":
        # Step through a chord on dashes, keeping the oscillator phase continuous.
        hz = frequency * np.exp2(np.array(notes) / 12)
        phase = np.cumsum(hz[index // unit]) * (2 * np.pi / sample_rate)
        samples = np.sin(phase)
        for harmonic in (3, 5, 7, 9):
            if harmonic * hz.max() < sample_rate / 2:
                samples += np.sin(harmonic * phase) / harmonic
    elif speaker == "bell":
        # Inharmonic partials decay faster than the sustained fundamental.
        hz = frequency * 2 ** (notes[0] / 12)
        phase = index * (2 * np.pi * hz / sample_rate)
        progress = index / frames
        samples = np.sin(phase) * np.exp(-1.4 * progress)
        for ratio, gain, decay in ((2.01, 0.33, 3), (2.76, 0.48, 4.5), (5.41, 0.28, 8)):
            if ratio * hz < sample_rate / 2:
                samples += gain * np.sin(ratio * phase) * np.exp(-decay * progress)

    # A short raised-cosine envelope prevents clicks at the keying edges.
    fade = min(round(sample_rate * 0.005), frames // 2)
    if fade:
        ramp = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, fade))
        samples[:fade] *= ramp
        samples[-fade:] *= ramp[::-1]
    if speaker != "normal":
        samples /= max(1.0, np.max(np.abs(samples)))
    return (samples * (32767 * volume)).astype("<i2").tobytes()


def _render(
    text: str, mode: str, speaker: str, frequency: float, wpm: float, volume: float, sample_rate: int,
    pitch: tuple[float, float, float] = _INTONATION["neutral"],
) -> bytes:
    # The reference word PARIS, including its following space, lasts 50 dots.
    unit = round(1.2 * sample_rate / wpm)
    phrase = _PHRASES[speaker]
    if speaker != "normal":
        # Leave room for pitch bends below Nyquist without flattening individual notes.
        highest_note = max(max(notes) for notes in phrase) + max(pitch)
        frequency = min(frequency, 0.45 * sample_rate / 2 ** (highest_note / 12))
    elif frequency * 2 ** (max(pitch) / 12) >= sample_rate / 2:
        raise ValueError("Morse style raises frequency to or above half the sample rate")
    first, middle, last = (frequency * 2 ** (offset / 12) for offset in pitch)
    step = 0
    tones = {}
    gaps = {n: bytes(2 * n * unit) for n in (1, 3, 7)}
    output = io.BytesIO()
    with wave.open(output, "wb") as wav:
        wav.setparams((1, 2, sample_rate, 0, "NONE", "not compressed"))
        gap = 0
        for code in _transmission(text, mode):
            if code == " ":
                if gap:
                    gap = 7
                continue
            for i, mark in enumerate(code):
                if gap:
                    wav.writeframesraw(gaps[gap])
                hz = middle
                if i == 0 and len(code) > 1:
                    hz = first
                elif i > 0 and i == len(code) - 1:
                    hz = last
                key = (mark, step, hz)
                if key not in tones:
                    tones[key] = _tone(mark, unit, sample_rate, hz, volume, speaker, phrase[step])
                wav.writeframesraw(tones[key])
                step = (step + 1) % len(phrase)
                gap = 1
            gap = 3
    return output.getvalue() if gap else b""


class MorseSpeechSynthesizer(SpeechSynthesizer):
    """Generate mono PCM WAV using automatic, continuous Wabun or international Morse.

    Each prefix_limits pair gives a minimum input length and a maximum number
    of characters to play from the reading. The last matching pair applies.
    With no match, the whole input is played.
    Set fallback_text to play a cue when a reply has no encodable reading.
    """

    def __init__(
        self,
        *,
        speaker: str = "normal",
        frequency: float = 700.0,
        wpm: float = 20.0,
        volume: float = 0.3,
        sample_rate: int = 24000,
        mode: str = "auto",
        prefix_limits: Sequence[tuple[int, int]] = (),
        fallback_text: str = "",
        **kwargs,
    ):
        self.speaker = speaker
        self.frequency = frequency
        self.wpm = wpm
        self.volume = volume
        self.mode = mode
        self.prefix_limits = prefix_limits
        self._fallback = _normalize(fallback_text) if fallback_text else ""
        self._validate(sample_rate)
        super().__init__(sample_rate=sample_rate, **kwargs)

    @property
    def speaker(self) -> str:
        return self._speaker

    @speaker.setter
    def speaker(self, speaker: str) -> None:
        if not isinstance(speaker, str) or speaker not in _PHRASES:
            raise ValueError(f"speaker must be one of {', '.join(_PHRASES)}")
        self._speaker = speaker

    @property
    def prefix_limits(self) -> tuple[tuple[int, int], ...]:
        return self._prefix_limits

    @prefix_limits.setter
    def prefix_limits(self, limits: Sequence[tuple[int, int]]) -> None:
        rules = []
        for minimum, limit in limits:
            if not all(isinstance(n, int) and not isinstance(n, bool) and n > 0 for n in (minimum, limit)):
                raise ValueError("prefix_limits must contain pairs of positive integers")
            if rules and minimum <= rules[-1][0]:
                raise ValueError("prefix_limits minimum lengths must be strictly increasing")
            rules.append((minimum, limit))
        self._prefix_limits = tuple(rules)

    def _validate(self, sample_rate: int) -> None:
        if self.mode not in ("auto", "wabun", "international"):
            raise ValueError("mode must be 'auto', 'wabun' or 'international'")
        if not isinstance(sample_rate, int) or isinstance(sample_rate, bool) or sample_rate <= 0:
            raise ValueError("sample_rate must be a positive integer")
        if not 0 < self.frequency < sample_rate / 2:
            raise ValueError("frequency must be positive and below half the sample rate")
        if not math.isfinite(self.wpm) or self.wpm < 1 or 1.2 * sample_rate / self.wpm < 3:
            raise ValueError("wpm must be at least 1 and allow at least three samples per dot")
        if not 0 <= self.volume <= 1:
            raise ValueError("volume must be between 0 and 1")

    def _audio_config(self, language: str = None, style_info: dict = None) -> dict:
        mode = self.mode
        if mode == "auto" and re.match(r"en(?:[-_]|$)", language or "", re.IGNORECASE):
            mode = "international"
        config = {
            "mode": mode,
            "speaker": self.speaker,
            "frequency": self.frequency,
            "wpm": self.wpm,
            "volume": self.volume,
            "sample_rate": self.sample_rate,
        }
        style = self.parse_style(style_info)
        if style is None:
            return config
        if not isinstance(style, (str, int, float)) or isinstance(style, bool):
            raise ValueError("Morse style must be a style name, speaker or semitone offset")
        if style in _PHRASES:
            # Existing mappings can still explicitly select another speaker.
            config["speaker"] = style
        else:
            pitch = _style_pitch(style)
            if pitch != _INTONATION["neutral"]:
                config["pitch"] = pitch
        return config

    def get_config(self) -> dict:
        return {**super().get_config(), **self._audio_config(), "prefix_limits": self.prefix_limits}

    async def preprocess(self, text: str, style_info: dict = None, language: str = None) -> str:
        text = await super().preprocess(text, style_info, language)
        limit = None
        if self.prefix_limits:
            text = text.strip()
            for minimum, max_chars in self.prefix_limits:
                if len(text) < minimum:
                    break
                limit = max_chars
        try:
            reading = await asyncio.to_thread(_normalize, text, limit)
        except ValueError:
            # Some CJK characters have no Japanese reading in the dictionary.
            if not self._fallback:
                raise
            return self._fallback
        if self._fallback and text.strip() and not any(c in _CODES for c in reading):
            return self._fallback
        return reading

    async def make_synthesis_cache_key(
        self, text: str, style_info: dict = None, language: str = None,
    ) -> str:
        config = self._audio_config(language, style_info)
        if config["speaker"] == "cute":
            config["voice_version"] = 3
        return self.make_cache_key(
            url="local://morse",
            json_body={"text": text, **config},
        )

    async def generate(self, text: str, style_info: dict = None, language: str = None) -> bytes:
        self._validate(self.sample_rate)
        return await asyncio.to_thread(_render, text, **self._audio_config(language, style_info))
