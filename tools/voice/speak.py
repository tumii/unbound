#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Speaks one text with one Kokoro voice into one shaped WAV.

Usage: speak.py --model kokoro-v1.0.onnx --voices voices-v1.0.bin --voice af_heart
       --lang en-us --text TEXT --out OUT.wav [--speed S]

Run it with the Kokoro venv's python (it needs kokoro_onnx). The samples are shaped as the
stand-in voice packs are (generate_standin.shape): trimmed, faded and peak-normalized.
"""

import argparse
import pathlib
import sys

import generate_standin


def _fail(code, message):
    r"""\brief Prints "speak: <message>" on stderr and returns `code`."""
    print(f"speak: {message}", file=sys.stderr)
    return code


def main(argv):
    r"""\brief CLI: speak.py --model PATH --voices PATH --voice NAME --lang LANG --text TEXT
    --out OUT.wav [--speed S]. Speaks TEXT with one Kokoro voice into one WAV; returns the exit
    code.
    \detail Writes OUT (parent directories created) as PCM16 mono at the rate Kokoro returns, the
    samples being generate_standin.shape(Kokoro(model, voices).create(TEXT, voice=NAME,
    speed=S, lang=LANG)) (so trimmed, faded and peak-normalized exactly as the stand-in packs),
    written by generate_standin.write_wav; prints "<OUT> <seconds with 3 decimals>s" and returns
    0. --speed defaults to 1.0.
    Exit 2 (argparse's own message and exit, or "speak: <message>" on stderr) before kokoro_onnx
    is imported and before any file is written: a missing required option, an unknown option,
    --text that is empty or only spaces ("speak: --text must not be empty"), --speed not a
    number above 0 ("speak: --speed must be above 0"), --out not ending in ".wav" ("speak: --out
    must end in .wav").
    Exit 1, nothing written: kokoro_onnx cannot be imported ("speak: kokoro_onnx not installed;
    run speak.py with the Kokoro venv's python"), or Kokoro raises while loading or speaking
    ("speak: kokoro failed: <exception text>").
    kokoro_onnx is imported inside main after the checks (`from kokoro_onnx import Kokoro`), so a
    caller may place a stub module "kokoro_onnx" in sys.modules."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model", required=True)
    parser.add_argument("--voices", required=True)
    parser.add_argument("--voice", required=True)
    parser.add_argument("--lang", required=True)
    parser.add_argument("--text", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--speed", type=float, default=1.0)
    args = parser.parse_args(argv)
    if args.text.strip() == "":
        return _fail(2, "--text must not be empty")
    if not args.speed > 0:
        return _fail(2, "--speed must be above 0")
    if not args.out.endswith(".wav"):
        return _fail(2, "--out must end in .wav")
    try:
        from kokoro_onnx import Kokoro
    except ImportError:
        return _fail(1, "kokoro_onnx not installed; run speak.py with the Kokoro venv's python")
    try:
        kokoro = Kokoro(args.model, args.voices)
        samples, rate = kokoro.create(args.text, voice=args.voice, speed=args.speed,
                                      lang=args.lang)
    except Exception as error:
        return _fail(1, f"kokoro failed: {error}")
    values = generate_standin.shape([float(s) for s in samples], rate)
    out = pathlib.Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    generate_standin.write_wav(out, values, rate)
    print(f"{args.out} {len(values) / rate:.3f}s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
