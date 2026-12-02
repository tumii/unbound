# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests mux.py from its documented contract: build_command's argv and main's exit codes."""

import os
import subprocess
import sys
import tempfile
import unittest

import mux

MUX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "mux.py")


def run_mux(args, env=None):
    return subprocess.run(
        [sys.executable, MUX, *args], capture_output=True, text=True, env=env, check=False
    )


def make_capture(directory, frame=True, audio=True):
    if frame:
        with open(os.path.join(directory, "frame_000000.png"), "wb") as f:
            f.write(b"x")
    if audio:
        with open(os.path.join(directory, "audio.wav"), "wb") as f:
            f.write(b"x")


class BuildCommandTest(unittest.TestCase):
    def test_returns_the_documented_argv(self):
        self.assertEqual(
            mux.build_command("cap", "out.mp4", 30),
            [
                "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
                "-framerate", "30", "-i", "cap/frame_%06d.png",
                "-i", "cap/audio.wav",
                "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
                "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", "out.mp4",
            ],
        )  # fmt: skip

    def test_the_fps_and_paths_follow_the_arguments(self):
        argv = mux.build_command("a/b", "c.mp4", 240)
        self.assertEqual(argv[argv.index("-framerate") + 1], "240")
        self.assertIn("a/b/frame_%06d.png", argv)
        self.assertIn("a/b/audio.wav", argv)
        self.assertEqual(argv[-1], "c.mp4")


class MainExitTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = self._tmp.name

    def tearDown(self):
        self._tmp.cleanup()

    def test_a_missing_file_alone_exits_2_with_the_no_capture_message(self):
        for frame, audio in ((False, True), (True, False), (False, False)):
            with self.subTest(frame=frame, audio=audio), tempfile.TemporaryDirectory() as d:
                make_capture(d, frame=frame, audio=audio)
                result = run_mux([d, os.path.join(self.dir, "o.mp4")])
                self.assertEqual(result.returncode, 2)
                self.assertIn(
                    f"mux: {d} holds no capture (frame_000000.png and audio.wav)", result.stderr
                )

    def test_a_bad_fps_exits_2_with_the_fps_message(self):
        make_capture(self.dir)
        for fps in ("0", "241", "x"):
            with self.subTest(fps=fps):
                result = run_mux([self.dir, "o.mp4", "--fps", fps])
                self.assertEqual(result.returncode, 2)
                self.assertIn("mux: --fps must be a whole number in 1..240", result.stderr)

    def test_the_fps_band_edges_pass_the_fps_check(self):
        # With no capture in the directory the next check fails, so a valid fps reaches it.
        for fps in ("1", "240"):
            with self.subTest(fps=fps):
                result = run_mux([self.dir, "o.mp4", "--fps", fps])
                self.assertEqual(result.returncode, 2)
                self.assertIn("holds no capture", result.stderr)

    def test_a_usage_error_exits_2(self):
        self.assertEqual(run_mux([]).returncode, 2)

    def test_no_ffmpeg_on_the_path_exits_3(self):
        make_capture(self.dir)
        with tempfile.TemporaryDirectory() as empty:
            env = dict(os.environ, PATH=empty)
            result = run_mux([self.dir, os.path.join(self.dir, "o.mp4")], env=env)
        self.assertEqual(result.returncode, 3)
        self.assertIn("mux: ffmpeg not found", result.stderr)

    def test_main_returns_the_same_codes_in_process(self):
        self.assertEqual(mux.main([self.dir, "o.mp4", "--fps", "0"]), 2)
        self.assertEqual(mux.main([self.dir, "o.mp4"]), 2)


if __name__ == "__main__":
    unittest.main()
