#!/usr/bin/env python3
"""Tests for maps/tools/r16_to_layer.py on synthetic levels (no Tribes: Ascend files)."""
import contextlib
import io
import struct
import os
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import r16_to_layer as m
from ter_to_source import write_png16

TOOL = Path(__file__).resolve().parent / "r16_to_layer.py"


def run_tool(args):
    """Runs the CLI as a subprocess with its own directory importable (Bazel runs Python with
    safe-path, so the script's directory is not on sys.path by itself)."""
    env = dict(os.environ, PYTHONPATH=str(TOOL.parent))
    return subprocess.run([sys.executable, str(TOOL)] + args, capture_output=True, text=True,
                          check=False, env=env)


def read_png16_gray(path):
    """`(width, height, rows)` of a 16-bit grayscale PNG, rows top (north) first."""
    data = Path(path).read_bytes()
    pos, idat, width, height = 8, b"", 0, 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
            assert (depth, color) == (16, 0), (depth, color)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw, stride, bpp = zlib.decompress(idat), width * 2, 2
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(height):
        ftype, line = raw[i], bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ftype == 1:
                line[x] = (line[x] + a) & 0xFF
            elif ftype == 2:
                line[x] = (line[x] + b) & 0xFF
            elif ftype == 3:
                line[x] = (line[x] + (a + b) // 2) & 0xFF
            elif ftype == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        rows.append(list(struct.unpack(">%dH" % width, bytes(line))))
        prev = line
    return width, height, rows


class R16ToGridTest(unittest.TestCase):

    def test_constant_grid_is_all_zero(self):
        self.assertEqual(m.r16_to_grid([[700, 700, 700], [700, 700, 700]], 0.01),
                         [[0, 0, 0], [0, 0, 0]])

    def test_two_values_give_zero_and_the_scaled_span(self):
        q, low, span = 0.013, 1000, 777
        grid = m.r16_to_grid([[low, low + span], [low + span, low]], q)
        top = int(round(span * q * 32))
        self.assertEqual(grid, [[0, top], [top, 0]])

    def test_lowest_sample_maps_to_zero(self):
        grid = m.r16_to_grid([[5, 9], [3, 40]], 0.5)
        self.assertEqual(min(min(row) for row in grid), 0)
        self.assertEqual(grid[1][0], 0)

    def test_row_order_survives_png_round_trip_row_zero_south(self):
        levels = [[0, 0, 0], [10, 10, 10], [20, 20, 20]]
        grid = m.r16_to_grid(levels, 1.0)
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "l.png"
            write_png16(out, grid)
            _w, _h, rows = read_png16_gray(out)
        # The PNG's top row is north; reversing it gives row 0 = south = the first .r16 row.
        self.assertEqual(list(reversed(rows)), grid)

    def test_span_hitting_65535_exactly_passes_one_more_level_raises(self):
        # q = 1/32 m: one level is one PNG unit.
        q = 1.0 / 32.0
        grid = m.r16_to_grid([[0, 65535]], q)
        self.assertEqual(grid[0][1], 65535)
        with self.assertRaises(ValueError):
            # The same levels at a Q one PNG unit larger over the span give 65536.
            m.r16_to_grid([[0, 65535]], 65536.0 / 65535.0 / 32.0)

    def test_non_positive_m_per_unit_raises(self):
        for q in (0.0, -0.01):
            with self.subTest(q=q), self.assertRaises(ValueError):
                m.r16_to_grid([[0, 1], [2, 3]], q)


class MainTest(unittest.TestCase):

    def _write_r16(self, path, levels):
        Path(path).write_bytes(b"".join(struct.pack("<H", v) for row in levels for v in row))

    def test_size_mismatch_exits_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            r16 = Path(tmp) / "a.r16"
            self._write_r16(r16, [[1, 2, 3], [4, 5, 6]])
            err = io.StringIO()
            with contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
                code = m.main(["--r16", str(r16), "--size", "4", "2", "--m-per-unit", "0.01",
                               "--out", str(Path(tmp) / "o.png")])
            self.assertEqual(code, 2)
            self.assertTrue(err.getvalue())
            self.assertFalse((Path(tmp) / "o.png").exists())

    def test_non_positive_m_per_unit_exits_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            r16 = Path(tmp) / "a.r16"
            self._write_r16(r16, [[1, 2, 3], [4, 5, 6]])
            with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
                code = m.main(["--r16", str(r16), "--size", "3", "2", "--m-per-unit", "0",
                               "--out", str(Path(tmp) / "o.png")])
            self.assertEqual(code, 2)

    def test_smoke_cli_writes_3x2_png_and_prints_relief(self):
        levels = [[100, 150, 200], [300, 250, 100]]
        q = 0.02
        with tempfile.TemporaryDirectory() as tmp:
            r16, out = Path(tmp) / "s.r16", Path(tmp) / "s.png"
            self._write_r16(r16, levels)
            proc = run_tool(["--r16", str(r16), "--size", "3", "2", "--m-per-unit", str(q),
                             "--out", str(out)])
            self.assertEqual(proc.returncode, 0, proc.stderr)
            width, height, rows = read_png16_gray(out)
        self.assertEqual((width, height), (3, 2))
        self.assertEqual(list(reversed(rows)), m.r16_to_grid(levels, q))
        self.assertIn("3x2", proc.stdout)
        self.assertIn("relief_m {:.2f}".format((300 - 100) * q), proc.stdout)

    def test_help_documents_the_flags(self):
        proc = run_tool(["--help"])
        self.assertEqual(proc.returncode, 0)
        for flag in ("--r16", "--size", "--m-per-unit", "--out"):
            self.assertIn(flag, proc.stdout)


if __name__ == "__main__":
    unittest.main()
