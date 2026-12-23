"""Run with examples/server/.venv/bin/python -m unittest tests.test_server_morse."""

import unittest

from examples.server.tts_morse import MorseSpeechSynthesizer


class MorsePrefixTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.tts = MorseSpeechSynthesizer(
            speaker="cute", sample_rate=8000, wpm=32, mode="wabun",
            prefix_limits=[(1, 2), (4, 3), (8, 4)],
        )
        self.addAsyncCleanup(self.tts.close)

    async def test_thresholds_use_original_length_including_punctuation(self):
        for text, expected in (
            ("あ", "ア"),
            (" はい！ ", "ハイ"),
            ("いいよ！", "イイヨ"),
            ("そうなんだね。", "ソウナ"),
            ("おはようさんだよ", "オハヨウ"),
        ):
            with self.subTest(text=text):
                self.assertEqual(await self.tts.preprocess(text), expected)

    async def test_read_whole_word_before_limiting_kana(self):
        # Three source characters select two kana, even though the reading is longer.
        self.assertEqual(await self.tts.preprocess("東京都"), "トウ")
        self.tts.prefix_limits = [(1, 1)]
        self.assertEqual(await self.tts.preprocess("東京"), "ト")

    async def test_audio_keeps_the_last_voiced_kana(self):
        short = await self.tts.synthesize("ありがとう！")
        self.tts.set_config({"prefix_limits": []})
        self.assertTrue(short)
        self.assertEqual(short, await self.tts.synthesize("ありが"))
        self.assertLess(len(short), len(await self.tts.synthesize("ありがとう！")))

    async def test_unlimited_by_default_and_below_first_threshold(self):
        tts = MorseSpeechSynthesizer()
        self.addAsyncCleanup(tts.close)
        self.assertEqual(await tts.preprocess("hello"), "HELLO")
        tts.set_config({"prefix_limits": [[5, 2]]})
        self.assertEqual(await tts.preprocess("test"), "TEST")
        self.assertEqual(await tts.preprocess("hello"), "HE")

    def test_invalid_rules_do_not_replace_current_limits(self):
        original = self.tts.prefix_limits
        for rules in ([(1, 0)], [(-1, 2)], [(1, True)], [(4, 2), (4, 3)], [(8, 4), (4, 3)]):
            with self.subTest(rules=rules), self.assertRaises(ValueError):
                self.tts.prefix_limits = rules
            self.assertEqual(self.tts.prefix_limits, original)
