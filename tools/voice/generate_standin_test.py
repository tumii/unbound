# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests generate_standin.py from its documented contract and the shipped faction packs."""

import math
import os
import re
import subprocess
import sys
import unittest
import wave

import generate_standin as g

RATE = 24000
LEVEL = 0.5


def _peak():
    return round(g.PEAK * 32767)


def _fade():
    return round(g.FADE_S * RATE)


def _pad():
    return int(g.PAD_S * RATE)


class ShapeTest(unittest.TestCase):
    def test_silent_input_returns_zeros_of_same_length(self):
        self.assertEqual(list(g.shape([0.0] * 500, RATE)), [0] * 500)

    def test_empty_input_returns_empty(self):
        self.assertEqual(list(g.shape([], RATE)), [])

    def test_loud_span_is_padded_on_both_sides(self):
        quiet = 4 * _pad() + 50
        span = 1000
        out = g.shape([0.0] * quiet + [LEVEL] * span + [0.0] * quiet, RATE)
        self.assertEqual(len(out), span + 2 * _pad())

    def test_padding_is_clamped_at_input_ends(self):
        span = 1000
        out = g.shape([LEVEL] * span + [0.0] * (4 * _pad() + 50), RATE)
        self.assertEqual(len(out), span + _pad())

    def test_clip_starts_and_ends_on_zero(self):
        out = list(g.shape([LEVEL] * 2400, RATE))
        self.assertEqual(out[0], 0)
        self.assertEqual(out[-1], 0)

    def test_fade_reaches_full_level_at_fade_length(self):
        out = list(g.shape([LEVEL] * 2400, RATE))
        n = _fade()
        self.assertLessEqual(abs(out[n] - _peak()), 1)
        self.assertLessEqual(abs(out[len(out) - 1 - n] - _peak()), 1)

    def test_peak_is_normalized(self):
        samples = [0.3 * math.sin(i * 0.05) * (1 + i / 3000) for i in range(3000)]
        out = list(g.shape(samples, RATE))
        self.assertLessEqual(abs(max(abs(v) for v in out) - _peak()), 1)

    def test_span_shorter_than_two_fades_still_shaped(self):
        out = list(g.shape([LEVEL] * (2 * _fade() - 3), RATE))
        self.assertEqual(out[0], 0)
        self.assertEqual(out[-1], 0)
        self.assertLessEqual(abs(max(abs(v) for v in out) - _peak()), 1)

    def test_one_sample_span_returns_zeros_unscaled(self):
        self.assertEqual(list(g.shape([LEVEL], RATE)), [0])
        self.assertEqual(list(g.shape([-LEVEL], RATE)), [0])


class FactionsTest(unittest.TestCase):
    def test_factions_keys(self):
        self.assertEqual(set(g.FACTIONS), {"deep", "core", "merc"})

    def test_voice_and_lang_forms(self):
        for faction, (voice, lang) in g.FACTIONS.items():
            with self.subTest(faction=faction):
                self.assertRegex(voice, r"^[ab]m_[a-z]+$")
                self.assertIn(lang, ("en-us", "en-gb"))


class MainTest(unittest.TestCase):
    def _run(self, *args):
        code = ("import runpy, sys; sys.modules['kokoro_onnx'] = None; "
                "sys.argv = [sys.argv[0]] + sys.argv[2:]; "
                "runpy.run_path(%r, run_name='__main__')" % g.__file__)
        return subprocess.run([sys.executable, "-c", code, "x", *args], capture_output=True,
                              text=True)

    def test_missing_faction_exits_2(self):
        res = self._run("--model", "m", "--voices", "v", "--out", "o")
        self.assertEqual(res.returncode, 2, res.stderr)
        self.assertNotIn("kokoro_onnx", res.stderr)

    def test_unknown_faction_exits_2(self):
        res = self._run("--model", "m", "--voices", "v", "--out", "o", "--faction", "pirate")
        self.assertEqual(res.returncode, 2, res.stderr)
        self.assertNotIn("kokoro_onnx", res.stderr)


def _pack_dir(faction):
    return os.path.join(os.environ["TEST_SRCDIR"], os.environ["TEST_WORKSPACE"], "sounds",
                        "voice", "standin_" + faction)


class ShippedPacksTest(unittest.TestCase):
    def test_each_pack_holds_shaped_pcm16_mono_clip_per_line(self):
        rates = set()
        for faction in g.FACTIONS:
            for stem, _ in g.LINES:
                path = os.path.join(_pack_dir(faction), stem + ".wav")
                with self.subTest(path=path):
                    self.assertTrue(os.path.isfile(path))
                    with wave.open(path, "rb") as w:
                        self.assertEqual(w.getsampwidth(), 2)
                        self.assertEqual(w.getnchannels(), 1)
                        rates.add(w.getframerate())
                        frames = w.readframes(w.getnframes())
                    self.assertGreaterEqual(len(frames), 4)
                    self.assertEqual(frames[:2], b"\0\0")
                    self.assertEqual(frames[-2:], b"\0\0")
        self.assertEqual(len(rates), 1, rates)


if __name__ == "__main__":
    unittest.main()
