# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""playtest_stats.py rendered for real from two small facts files: a 1920x1080 mp4 of 540 frames
with an audio stream. Skips without rsvg-convert, ffmpeg or ffprobe."""

import contextlib
import io
import json
import pathlib
import shutil
import subprocess
import tempfile
import unittest

import playtest_stats

FILE_A = [
    {"fact": "kill", "time_ms": 1000, "killer": "ada", "victim": "bo", "family": "chaingun",
     "midair": True, "flight_mm": 15000},
    {"fact": "spawn", "time_ms": 0, "agent": "ada", "suit": "light"},
    {"fact": "grab", "time_ms": 2000, "agent": "ada", "speed_mm_s": 64100},
    {"fact": "fires", "weapon": "chaingun_m", "family": "chaingun", "count": 1200},
]
FILE_B = [
    {"fact": "kill", "time_ms": 500, "killer": "bo", "victim": "ada", "family": "railgun",
     "midair": False, "flight_mm": 0},
    {"fact": "spawn", "time_ms": 0, "agent": "bo", "suit": "heavy"},
    {"fact": "pass", "throw_ms": 100, "catch_ms": 2350, "thrower": "bo", "catcher": "cy"},
]


@unittest.skipIf(any(shutil.which(t) is None for t in ("rsvg-convert", "ffmpeg", "ffprobe")),
                 "rsvg-convert, ffmpeg or ffprobe not on PATH")
class RenderSmokeTest(unittest.TestCase):
    def test_writes_540_frames_at_1080p_with_audio(self):
        with tempfile.TemporaryDirectory() as tmp:
            facts = []
            for name, lines in (("a.facts", FILE_A), ("b.facts", FILE_B)):
                p = pathlib.Path(tmp) / name
                p.write_text("\n".join(json.dumps(x) for x in lines) + "\n", encoding="utf-8")
                facts.append(str(p))
            out = pathlib.Path(tmp) / "clip" / "stats.mp4"
            with contextlib.redirect_stdout(io.StringIO()):
                code = playtest_stats.main([str(out)] + facts)
            self.assertEqual(code, 0)
            probe = subprocess.run(
                ["ffprobe", "-v", "error", "-count_frames", "-show_entries",
                 "stream=codec_type,width,height,nb_read_frames", "-of", "json", str(out)],
                capture_output=True, text=True, check=True)
        streams = json.loads(probe.stdout)["streams"]
        video = [s for s in streams if s["codec_type"] == "video"]
        audio = [s for s in streams if s["codec_type"] == "audio"]
        self.assertEqual(len(video), 1)
        self.assertEqual((video[0]["width"], video[0]["height"]), (1920, 1080))
        self.assertEqual(int(video[0]["nb_read_frames"]), 540)
        self.assertEqual(len(audio), 1)


if __name__ == "__main__":
    unittest.main()
