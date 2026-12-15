# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests speak.py from its documented contract; Kokoro is replaced by a stub module."""

import contextlib
import io
import math
import os
import sys
import tempfile
import types
import unittest
import wave
from unittest import mock

import generate_standin
import speak

RATE = 24000
SAMPLES = [0.0] * 2000 + [0.5 * math.sin(i / 7.0) for i in range(6000)] + [0.0] * 2000


def stub_module(create):
    class Kokoro:
        def __init__(self, model, voices):
            pass

        def create(self, text, voice, speed, lang):
            return create()

    module = types.ModuleType("kokoro_onnx")
    module.Kokoro = Kokoro
    return module


def failing():
    raise RuntimeError("boom")


class SpeakTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.out = os.path.join(self.dir, "sub", "line.wav")

    def argv(self, **over):
        opts = {"--model": "m.onnx", "--voices": "v.bin", "--voice": "af_heart",
                "--lang": "en-us", "--text": "hello there", "--out": self.out}
        opts.update(over)
        return [x for k, v in opts.items() if v is not None for x in (k, v)]

    def run_main(self, argv, module):
        err = io.StringIO()
        with mock.patch.dict(sys.modules, {"kokoro_onnx": module}), \
                contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
            try:
                code = speak.main(argv)
            except SystemExit as e:
                code = e.code
        return code, err.getvalue()

    def written(self):
        return [f for _, _, fs in os.walk(self.dir) for f in fs]

    def test_bad_arguments_exit_2_and_write_nothing(self):
        cases = (self.argv(**{"--text": None}), self.argv(**{"--text": ""}),
                 self.argv(**{"--text": "   "}), self.argv() + ["--speed", "0"],
                 self.argv() + ["--speed", "-1"],
                 self.argv(**{"--out": os.path.join(self.dir, "x.mp3")}))
        for argv in cases:
            with self.subTest(argv=argv):
                code, _ = self.run_main(argv, stub_module(lambda: (SAMPLES, RATE)))
                self.assertEqual(code, 2)
                self.assertEqual(self.written(), [])

    def test_without_kokoro_exits_1(self):
        code, err = self.run_main(self.argv(), None)
        self.assertEqual(code, 1)
        self.assertIn("speak: kokoro_onnx not installed", err)
        self.assertEqual(self.written(), [])

    def test_stub_voice_writes_shaped_mono_pcm16(self):
        code, _ = self.run_main(self.argv(), stub_module(lambda: (list(SAMPLES), RATE)))
        self.assertEqual(code, 0)
        with wave.open(self.out, "rb") as w:
            self.assertEqual(w.getnchannels(), 1)
            self.assertEqual(w.getsampwidth(), 2)
            self.assertEqual(w.getframerate(), RATE)
            frames = w.readframes(w.getnframes())
        values = [int.from_bytes(frames[i:i + 2], "little", signed=True)
                  for i in range(0, len(frames), 2)]
        self.assertEqual(values, list(generate_standin.shape(SAMPLES, RATE)))

    def test_kokoro_failure_exits_1_and_writes_nothing(self):
        code, err = self.run_main(self.argv(), stub_module(failing))
        self.assertEqual(code, 1)
        self.assertIn("speak: kokoro failed: boom", err)
        self.assertEqual(self.written(), [])


if __name__ == "__main__":
    unittest.main()
