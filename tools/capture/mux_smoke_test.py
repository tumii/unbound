# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Muxes a generated six-frame capture with the real ffmpeg and checks the mp4 with ffprobe.

Skips when ffmpeg or ffprobe is not on the PATH.
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

MUX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "mux.py")


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
)
class MuxSmokeTest(unittest.TestCase):
    def test_six_frames_at_60_fps_give_one_h264_and_one_aac_stream(self):
        with tempfile.TemporaryDirectory() as d:
            quiet = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y"]
            subprocess.run(
                [*quiet, "-f", "lavfi", "-i", "testsrc=size=64x36:rate=60", "-frames:v", "6",
                 "-start_number", "0", os.path.join(d, "frame_%06d.png")],
                check=True,
            )  # fmt: skip
            subprocess.run(
                [*quiet, "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "0.1",
                 os.path.join(d, "audio.wav")],
                check=True,
            )  # fmt: skip
            out = os.path.join(d, "out.mp4")
            result = subprocess.run(
                [sys.executable, MUX, d, out, "--fps", "60"], capture_output=True, text=True
            )
            self.assertEqual(result.returncode, 0, result.stderr)

            probe = subprocess.run(
                ["ffprobe", "-v", "error", "-count_frames", "-show_streams", "-of", "json", out],
                capture_output=True, text=True, check=True,
            )  # fmt: skip
            streams = json.loads(probe.stdout)["streams"]
            video = [s for s in streams if s["codec_type"] == "video"]
            audio = [s for s in streams if s["codec_type"] == "audio"]
            self.assertEqual(len(video), 1)
            self.assertEqual(len(audio), 1)
            self.assertEqual(video[0]["codec_name"], "h264")
            self.assertEqual(int(video[0]["nb_read_frames"]), 6)
            self.assertEqual(video[0]["r_frame_rate"], "60/1")
            self.assertEqual(audio[0]["codec_name"], "aac")

    def test_six_frames_without_audio_give_one_h264_stream_and_a_warning(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(
                ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi",
                 "-i", "testsrc=size=64x36:rate=60", "-frames:v", "6",
                 "-start_number", "0", os.path.join(d, "frame_%06d.png")],
                check=True,
            )  # fmt: skip
            out = os.path.join(d, "out.mp4")
            result = subprocess.run(
                [sys.executable, MUX, d, out, "--fps", "60"], capture_output=True, text=True
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(f"mux: warning: {d} has no audio.wav; writing video only", result.stderr)

            probe = subprocess.run(
                ["ffprobe", "-v", "error", "-show_streams", "-of", "json", out],
                capture_output=True, text=True, check=True,
            )  # fmt: skip
            streams = json.loads(probe.stdout)["streams"]
            video = [s for s in streams if s["codec_type"] == "video"]
            audio = [s for s in streams if s["codec_type"] == "audio"]
            self.assertEqual(len(video), 1)
            self.assertEqual(video[0]["codec_name"], "h264")
            self.assertEqual(audio, [])


if __name__ == "__main__":
    unittest.main()
