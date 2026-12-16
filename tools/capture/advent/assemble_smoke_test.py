# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Assembles three generated 1 s sections, and a message video, end to end and checks the mp4
length with ffprobe.

Skips when ffmpeg, ffprobe or rsvg-convert is not on the PATH.
"""

import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import json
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

    def test_message_video_lasts_its_length_at_full_hd(self):
        series = assemble.load_series(SCRIPT.parent / "series.json")
        series["videos"] = {"11": {"logo_from": "merc.effect",
                                   "message": {"lines": ["come play", "21:00"], "ms": 1000}}}
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            path, work, out = root / "series.json", root / "work", root / "final" / "out.mp4"
            path.write_text(json.dumps(series))
            code = (
                "import pathlib, sys, assemble; "
                f"assemble.SERIES_PATH = pathlib.Path({str(path)!r}); "
                "sys.exit(assemble.main(sys.argv[1:]))"
            )
            result = subprocess.run(
                [sys.executable, "-c", code, "11", "--work", str(work), "--out", str(out)],
                capture_output=True, text=True, cwd=SCRIPT.parent,
            )  # fmt: skip
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            expected = assemble.message_length_ms(series["timing"], 1000)
            self.assertLessEqual(abs(probe_ms(out) - expected), 20)
            probe = subprocess.run(
                ["ffprobe", "-v", "error", "-select_streams", "v:0",
                 "-show_entries", "stream=width,height", "-of", "csv=p=0", str(out)],
                capture_output=True, text=True, check=True,
            )  # fmt: skip
            self.assertEqual(probe.stdout.strip(), "1920,1080")
            self.assertTrue((work / "message.mp4").is_file())


    def test_reel_of_a_clip_and_a_title_lasts_its_length(self):
        series = assemble.load_series(SCRIPT.parent / "series.json")
        series["videos"] = {"15": {"logo_from": "core.player",
                                   "reel": ["clip.mp4", {"title": "fun"}]}}
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            path, sections = root / "series.json", root / "sections"
            work, out = root / "work", root / "final" / "out.mp4"
            sections.mkdir()
            subprocess.run(
                ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
                 "-f", "lavfi", "-i", "color=c=red:size=640x360:rate=60:duration=1",
                 "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "1",
                 "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest",
                 str(sections / "clip.mp4")],
                check=True,
            )  # fmt: skip
            path.write_text(json.dumps(series))
            code = (
                "import pathlib, sys, assemble; "
                f"assemble.SERIES_PATH = pathlib.Path({str(path)!r}); "
                "sys.exit(assemble.main(sys.argv[1:]))"
            )
            result = subprocess.run(
                [sys.executable, "-c", code, "15", "--sections", str(sections),
                 "--work", str(work), "--out", str(out)],
                capture_output=True, text=True, cwd=SCRIPT.parent,
            )  # fmt: skip
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            item_ms = [round(probe_ms(sections / "clip.mp4")), series["timing"]["title_ms"]]
            expected = assemble.reel_length_ms(series["timing"], item_ms)
            self.assertLess(abs(probe_ms(out) - expected), 100)
            self.assertTrue((work / "reel_2.png").is_file())


if __name__ == "__main__":
    unittest.main()
