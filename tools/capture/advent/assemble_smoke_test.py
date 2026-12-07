# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Assembles three generated 1 s sections end to end and checks the mp4 length with ffprobe.

Skips when ffmpeg, ffprobe or rsvg-convert is not on the PATH.
"""

import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

import assemble

SCRIPT = pathlib.Path(assemble.__file__).resolve()


def probe_ms(path):
    probe = subprocess.run(
        ["ffprobe", "-v", "error", "-show_entries", "format=duration",
         "-of", "default=noprint_wrappers=1:nokey=1", str(path)],
        capture_output=True, text=True, check=True,
    )  # fmt: skip
    return float(probe.stdout.strip()) * 1000


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class AssembleSmokeTest(unittest.TestCase):
    def test_real_run_lasts_the_expected_length(self):
        series = assemble.load_series(SCRIPT.parent / "series.json")
        video = next(iter(series["videos"]))
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            sections.mkdir()
            for name in assemble.SECTIONS:
                subprocess.run(
                    ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
                     "-f", "lavfi", "-i", "color=c=red:size=640x360:rate=60:duration=1",
                     "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "1",
                     "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest",
                     os.path.join(sections, f"{name}.mp4")],
                    check=True,
                )  # fmt: skip
            result = subprocess.run(
                [sys.executable, str(SCRIPT), video, "--sections", str(sections),
                 "--work", str(work), "--out", str(out)],
                capture_output=True, text=True,
            )  # fmt: skip
            self.assertEqual(result.returncode, 0, result.stderr)
            section_ms = {n: round(probe_ms(sections / f"{n}.mp4")) for n in assemble.SECTIONS}
            expected = assemble.expected_length_ms(series["timing"], section_ms)
            self.assertLess(abs(probe_ms(out) - expected), 100)
            self.assertTrue((work / "logo_from.png").is_file())
            self.assertTrue((work / "logo.png").is_file())
            self.assertTrue((work / "ad.png").is_file())


if __name__ == "__main__":
    unittest.main()
