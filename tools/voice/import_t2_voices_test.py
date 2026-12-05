# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests import_t2_voices.py from its documented contract, on synthetic archives only."""

import contextlib
import io
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
import zipfile

import import_t2_voices as t2

RATE = 22050
STEMS = sorted(t2.T2_LINES)


def _chunk(cid, payload):
    pad = b"\0" if len(payload) % 2 else b""
    return cid + struct.pack("<I", len(payload)) + payload + pad


def _block(predictor, index, data=b""):
    return struct.pack("<hBB", predictor, index, 0) + bytes(data)


def _adpcm(data, block_align, rate=RATE, tag=0x11, channels=1, bits=4, fact=None,
           with_fmt=True, with_data=True, riff=b"RIFF"):
    """A RIFF/WAVE IMA ADPCM file holding the raw block bytes `data`."""
    body = b"WAVE"
    if with_fmt:
        fmt = struct.pack("<HHIIHH", tag, channels, rate, rate // 2, block_align, bits)
        body += _chunk(b"fmt ", fmt + struct.pack("<HH", 2, 2 * (block_align - 4) + 1))
    if fact is not None:
        body += _chunk(b"fact", struct.pack("<I", fact))
    if with_data:
        body += _chunk(b"data", bytes(data))
    return riff + struct.pack("<I", len(body)) + body


def _one_block(predictor, index, data, **kw):
    return _adpcm(_block(predictor, index, data), 4 + len(data), **kw)


def _decode(wav):
    return list(t2.decode_ima_adpcm_wav(wav)[1])


def _member(set_name, stem):
    return "audio/voice/%s/%s.wav" % (set_name, t2.T2_LINES[stem])


def _zip(path, members):
    with zipfile.ZipFile(path, "w") as z:
        for name, payload in members.items():
            z.writestr(name, payload)


def _patched_zip(path, name, payload, flag=0, method=None, garble=False):
    """A one-member deflated zip whose headers or data are patched after writing."""
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(name, payload)
    raw = bytearray(open(path, "rb").read())
    local = raw.index(b"PK\x03\x04")
    central = raw.index(b"PK\x01\x02")
    for off, fl, me in ((local, 6, 8), (central, 8, 10)):
        raw[off + fl] |= flag
        if method is not None:
            struct.pack_into("<H", raw, off + me, method)
    if garble:
        start = local + 30 + len(name)
        for i in range(start, central):
            raw[i] = 0xFF
    with open(path, "wb") as f:
        f.write(raw)


def _run_main(argv):
    """(exit code, stdout+stderr) of main(argv), argparse's SystemExit included."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        try:
            code = t2.main(argv)
        except SystemExit as e:
            code = e.code
    return code, out.getvalue()


class DecodeTest(unittest.TestCase):
    def test_zero_nibbles_hold_the_predictor(self):
        self.assertEqual(_decode(_one_block(1000, 0, [0x00])), [1000, 1000, 1000])

    def test_nibble_seven_adds_the_full_diff_and_raises_the_index(self):
        samples = _decode(_one_block(1000, 0, [0x07]))
        self.assertEqual(samples[:2], [1000, 1011])
        # The high nibble 0 then steps like a block that starts at index 8.
        ref = _decode(_one_block(1011, 8, [0x00]))
        self.assertNotEqual(ref[1], 1011)
        self.assertEqual(samples[2], ref[1])

    def test_nibble_with_sign_bit_subtracts(self):
        self.assertEqual(_decode(_one_block(1000, 0, [0x0F]))[1], 1000 - 11)

    def test_predictor_clamps_at_int16_bounds(self):
        self.assertEqual(set(_decode(_one_block(32767, 0, [0x77]))), {32767})
        self.assertEqual(set(_decode(_one_block(-32768, 0, [0xFF]))), {-32768})

    def test_index_stays_within_table(self):
        # Zero nibbles at index 0 would push the index below 0.
        self.assertEqual(set(_decode(_one_block(0, 0, [0x00] * 8))), {0})
        # 7s at index 88 would push it above 88; decoding still works and clamps.
        high = _decode(_one_block(0, 88, [0x77] * 8 + [0xFF] * 8))
        self.assertEqual(len(high), 1 + 32)
        self.assertTrue(all(-32768 <= s <= 32767 for s in high))
        self.assertEqual(high[16], 32767)
        self.assertEqual(high[-1], -32768)

    def test_each_block_restarts_from_its_header(self):
        data = _block(100, 0, [0x07]) + _block(-200, 0, [0x00])
        samples = _decode(_adpcm(data, 5))
        self.assertEqual(len(samples), 6)
        self.assertEqual(samples[0], 100)
        self.assertEqual(samples[3:], [-200, -200, -200])

    def test_short_last_block_decodes_and_tiny_remainder_is_ignored(self):
        full = _block(5, 0, [0x00, 0x00])
        short = _block(7, 0, [0x00])
        self.assertEqual(_decode(_adpcm(full + short, 6)), [5] * 5 + [7] * 3)
        for extra in (1, 2, 3):
            with self.subTest(extra=extra):
                self.assertEqual(_decode(_adpcm(full + b"\x01" * extra, 6)), [5] * 5)

    def test_fact_cuts_but_never_pads(self):
        self.assertEqual(_decode(_one_block(9, 0, [0x00], fact=2)), [9, 9])
        self.assertEqual(_decode(_one_block(9, 0, [0x00], fact=10)), [9, 9, 9])

    def test_rate_comes_from_fmt(self):
        for rate in (11025, 44100):
            self.assertEqual(t2.decode_ima_adpcm_wav(_one_block(0, 0, [0], rate=rate))[0], rate)

    def test_invalid_inputs_raise_value_error(self):
        bad = {
            "non-riff": _one_block(0, 0, [0], riff=b"RIFX"),
            "garbage": b"not a wave file at all",
            "no fmt": _one_block(0, 0, [0], with_fmt=False),
            "no data": _one_block(0, 0, [0], with_data=False),
            "tag 1": _one_block(0, 0, [0], tag=1),
            "2 channels": _one_block(0, 0, [0], channels=2),
            "8 bits": _one_block(0, 0, [0], bits=8),
            "block_align 4": _adpcm(_block(0, 0), 4),
            "index 89": _one_block(0, 89, [0]),
        }
        for name, wav in bad.items():
            with self.subTest(name), self.assertRaises(ValueError):
                t2.decode_ima_adpcm_wav(wav)

    def test_boundary_values_decode(self):
        self.assertEqual(len(_decode(_one_block(0, 88, [0]))), 3)
        self.assertEqual(len(_decode(_adpcm(_block(0, 0, [0]), 5))), 3)


class Pcm16Test(unittest.TestCase):
    def _read(self, data):
        with wave.open(io.BytesIO(data)) as w:
            n = w.getnframes()
            return (w.getnchannels(), w.getsampwidth(), w.getframerate(),
                    list(struct.unpack("<%dh" % n, w.readframes(n))))

    def test_round_trips_through_wave(self):
        samples = [0, 1, -1, 32767, -32768, 1234, -4321]
        self.assertEqual(self._read(t2.pcm16_wav(16000, samples)), (1, 2, 16000, samples))

    def test_empty_samples_give_zero_frames(self):
        self.assertEqual(self._read(t2.pcm16_wav(RATE, [])), (1, 2, RATE, []))

    def test_negative_values_keep_sign(self):
        self.assertEqual(self._read(t2.pcm16_wav(RATE, [-5, -30000]))[3], [-5, -30000])


class FindVoiceSetsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp)

    def test_only_exact_voice_paths_count(self):
        path = os.path.join(self.tmp, "voices.vl2")
        _zip(path, {
            "audio/voice/Male1/gbl.Shazbot.WAV": b"x",
            "AUDIO/Voice/Fem1/x.wav": b"x",
            "audio/voice/Training/Any/y.wav": b"x",
            "audio/other/z.wav": b"x",
        })
        sets = t2.find_voice_sets(pathlib.Path(path))
        self.assertEqual(set(sets), {"Male1", "Fem1"})
        self.assertEqual(set(sets["Male1"]), {"gbl.shazbot"})
        self.assertEqual(set(sets["Fem1"]), {"x"})
        self.assertEqual(sets["Male1"]["gbl.shazbot"][1], "audio/voice/Male1/gbl.Shazbot.WAV")

    def test_earlier_archive_wins(self):
        _zip(os.path.join(self.tmp, "a.vl2"), {"audio/voice/Male1/gbl.hi.wav": b"a"})
        _zip(os.path.join(self.tmp, "b.vl2"), {"audio/voice/Male1/gbl.hi.wav": b"b"})
        sets = t2.find_voice_sets(pathlib.Path(self.tmp))
        self.assertEqual(os.path.basename(sets["Male1"]["gbl.hi"][0]), "a.vl2")

    def test_directory_is_searched_recursively(self):
        os.makedirs(os.path.join(self.tmp, "deep", "er"))
        _zip(os.path.join(self.tmp, "deep", "er", "v.vl2"), {"audio/voice/Male2/gbl.hi.wav": b"a"})
        self.assertEqual(set(t2.find_voice_sets(pathlib.Path(self.tmp))), {"Male2"})

    def test_non_zip_archive_is_skipped(self):
        with open(os.path.join(self.tmp, "a.vl2"), "wb") as f:
            f.write(b"not a zip")
        _zip(os.path.join(self.tmp, "b.vl2"), {"audio/voice/Male1/gbl.hi.wav": b"b"})
        with contextlib.redirect_stdout(io.StringIO()):
            sets = t2.find_voice_sets(pathlib.Path(self.tmp))
        self.assertEqual(set(sets), {"Male1"})

    def test_missing_source_gives_empty(self):
        self.assertEqual(t2.find_voice_sets(pathlib.Path(os.path.join(self.tmp, "nope"))), {})


def _good(predictor):
    return _one_block(predictor, 0, [0x00, 0x00])


class MainTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp)
        self.out = os.path.join(self.tmp, "out")
        self.archive = os.path.join(self.tmp, "voices.vl2")
        self.a, self.b, self.c = STEMS[0], STEMS[1], STEMS[2]
        _zip(self.archive, {
            _member("Male1", self.a): _good(100),
            _member("Male1", self.b): _good(-100),
            "audio/voice/Male1/unmapped.base.wav": _good(1),
            _member("Fem1", self.c): _good(7),
            _member("Fem1", self.a): b"broken",
            _member("Fem1", self.b): _good(8),
            "audio/voice/Derm3/unmapped.base.wav": _good(1),
        })

    def test_list_sets_prints_sorted_and_writes_nothing(self):
        code, text = _run_main([self.archive, "--list-sets", "--out", self.out])
        self.assertEqual(code, 0)
        names = [l.strip() for l in text.splitlines() if l.strip() in ("Derm3", "Fem1", "Male1")]
        self.assertEqual(names, ["Derm3", "Fem1", "Male1"])
        self.assertFalse(os.path.exists(self.out) and os.listdir(self.out))

    def test_import_writes_mapped_present_stems_and_counts_them(self):
        code, text = _run_main([self.archive, "--out", self.out])
        self.assertEqual(code, 0)
        self.assertEqual(sorted(os.listdir(self.out)), sorted([self.a + ".wav", self.b + ".wav"]))
        self.assertIn("wrote 2 of %d lines to" % len(t2.T2_LINES), text)

    def test_set_is_matched_case_insensitively(self):
        code, _ = _run_main([self.archive, "--set", "fem1", "--out", self.out])
        self.assertEqual(code, 0)
        self.assertIn(self.c + ".wav", os.listdir(self.out))

    def test_undecodable_member_is_skipped_and_the_rest_written(self):
        code, text = _run_main([self.archive, "--set", "Fem1", "--out", self.out])
        self.assertEqual(code, 0)
        self.assertTrue(any(l.startswith("skip ") for l in text.splitlines()), text)
        self.assertEqual(sorted(os.listdir(self.out)), sorted([self.b + ".wav", self.c + ".wav"]))
        self.assertIn("wrote 2 of", text)

    def test_existing_output_overwritten_and_others_left_alone(self):
        os.makedirs(self.out)
        for name in (self.a + ".wav", "keep.txt"):
            with open(os.path.join(self.out, name), "wb") as f:
                f.write(b"old")
        self.assertEqual(_run_main([self.archive, "--out", self.out])[0], 0)
        with open(os.path.join(self.out, "keep.txt"), "rb") as f:
            self.assertEqual(f.read(), b"old")
        with wave.open(os.path.join(self.out, self.a + ".wav")) as w:
            self.assertEqual(w.getnframes(), 5)

    def test_usage_and_input_errors_exit_2(self):
        empty_dir = os.path.join(self.tmp, "empty")
        os.makedirs(empty_dir)
        cases = {
            "unknown set": [self.archive, "--set", "nobody", "--out", self.out],
            "missing source": [os.path.join(self.tmp, "nope.vl2"), "--out", self.out],
            "no vl2": [empty_dir, "--out", self.out],
            "no mapped file": [self.archive, "--set", "Derm3", "--out", self.out],
            "no args": [],
            "bad flag": [self.archive, "--bogus"],
        }
        for name, argv in cases.items():
            with self.subTest(name):
                self.assertEqual(_run_main(argv)[0], 2)

    def test_unknown_set_prints_the_available_ones(self):
        _, text = _run_main([self.archive, "--set", "nobody", "--out", self.out])
        self.assertIn("Male1", text)
        self.assertIn("Fem1", text)

    def _broken_member_run(self, **patch):
        source = os.path.join(self.tmp, "src")
        os.makedirs(source)
        _zip(os.path.join(source, "a.vl2"), {_member("Male1", self.a): _good(100)})
        _patched_zip(os.path.join(source, "b.vl2"), _member("Male1", self.b),
                     _good(-100) * 4, **patch)
        code, text = _run_main([source, "--out", self.out])
        self.assertEqual(code, 0, text)
        self.assertTrue(any(l.startswith("skip ") for l in text.splitlines()), text)
        self.assertEqual(os.listdir(self.out), [self.a + ".wav"])

    def test_corrupt_deflate_stream_is_skipped(self):
        self._broken_member_run(garble=True)

    def test_unsupported_compression_method_is_skipped(self):
        self._broken_member_run(method=99)

    def test_encrypted_member_is_skipped(self):
        self._broken_member_run(flag=0x01)

    def _copy_script(self, root):
        tools = os.path.join(root, "tools")
        os.makedirs(tools)
        script = os.path.join(tools, "import_t2_voices.py")
        shutil.copy(t2.__file__, script)
        return script

    def _run_script(self, script):
        return subprocess.run([sys.executable, "-I", script, self.archive],
                              capture_output=True, text=True, check=False, cwd=self.tmp)

    def test_default_out_is_below_the_sounds_ancestor(self):
        root = os.path.join(self.tmp, "a")
        script = self._copy_script(root)
        os.makedirs(os.path.join(root, "sounds"))
        proc = self._run_script(script)
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        out = os.path.join(root, "sounds", "voice", "t2_male1")
        self.assertEqual(sorted(os.listdir(out)), sorted([self.a + ".wav", self.b + ".wav"]))

    def test_no_sounds_ancestor_without_out_exits_2(self):
        script = self._copy_script(os.path.join(self.tmp, "a"))
        d = os.path.dirname(script)
        while True:
            if os.path.isdir(os.path.join(d, "sounds")):
                self.skipTest("an ancestor of the temp dir holds sounds/")
            if os.path.dirname(d) == d:
                break
            d = os.path.dirname(d)
        self.assertEqual(self._run_script(script).returncode, 2)


class SmokeTest(unittest.TestCase):
    def test_synthetic_archive_imports_to_readable_wavs(self):
        tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, tmp)
        archive = os.path.join(tmp, "voices.vl2")
        first, second = STEMS[-1], STEMS[-2]
        _zip(archive, {
            _member("Male1", first): _one_block(500, 0, [0x07, 0x00], rate=11025),
            _member("Male1", second): _adpcm(
                _block(-300, 0, [0x0F]) + _block(42, 0, [0x00]), 5, rate=11025),
        })
        out = os.path.join(tmp, "pack")
        code, _ = _run_main([archive, "--out", out])
        self.assertEqual(code, 0)
        for stem, frames, head in ((first, 5, [500, 511]), (second, 6, [-300, -311])):
            with self.subTest(stem), wave.open(os.path.join(out, stem + ".wav")) as w:
                self.assertEqual((w.getnchannels(), w.getsampwidth(), w.getframerate()),
                                 (1, 2, 11025))
                self.assertEqual(w.getnframes(), frames)
                data = struct.unpack("<%dh" % frames, w.readframes(frames))
                self.assertEqual(list(data[:2]), head)


if __name__ == "__main__":
    unittest.main()
