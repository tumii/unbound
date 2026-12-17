# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""speed_mark.py rendered for real: a 320x80 PNG with an alpha channel. Skips without
rsvg-convert."""

import pathlib
import shutil
import struct
import tempfile
import unittest

import speed_mark


@unittest.skipIf(shutil.which("rsvg-convert") is None, "rsvg-convert not on PATH")
class RenderSmokeTest(unittest.TestCase):
    def test_writes_320x80_rgba_png(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / "marks" / "x0.25.png"
            code = speed_mark.main([str(out), "x0.25"])
            self.assertEqual(code, 0)
            data = out.read_bytes()
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(data[12:16], b"IHDR")
        width, height, _depth, color_type = struct.unpack(">IIBB", data[16:26])
        self.assertEqual((width, height), (320, 80))
        self.assertEqual(color_type, 6)  # truecolour with alpha


if __name__ == "__main__":
    unittest.main()
