# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Draws a path over a generated capture for real and checks the output with ffprobe and pixels.

Skips when ffmpeg, ffprobe or rsvg-convert is not on the PATH.
"""

import contextlib
import io
import pathlib
import shutil
import subprocess
import tempfile
import unittest

import path_overlay


def make_capture(path):
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", "color=c=black:size=320x240:rate=60:duration=1",
         "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=1",
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", str(path)],
        check=True,
    )  # fmt: skip


def probe(path, entries, stream, count=False):
    command = ["ffprobe", "-v", "error", "-select_streams", stream]
    if count:
        command.append("-count_frames")
    command += ["-show_entries", entries, "-of", "default=noprint_wrappers=1:nokey=1", str(path)]
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.split()


def pixel(path, frame_index, x, y):
    """The decoded (r, g, b) of pixel (x, y) of frame `frame_index`."""
    raw = subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-i", str(path),
         "-vf", f"select=eq(n\\,{frame_index}),crop=2:2:{x}:{y}", "-frames:v", "1",
         "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
        capture_output=True, check=True,
    ).stdout  # fmt: skip
    assert len(raw) == 12, len(raw)
    return tuple(raw[:3])


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class PathOverlaySmokeTest(unittest.TestCase):
    def test_line_grows_over_the_capture(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            capture, points, out = root / "cap.mp4", root / "points.txt", root / "out.mp4"
            make_capture(capture)
            lines = ["size 320 240"]
            for i in range(101):
                lines.append(f"p {i * 10} 0 {10 + 3 * i:.2f} 120.00 1")
            points.write_text("\n".join(lines) + "\n")
            printed = io.StringIO()
            with contextlib.redirect_stdout(printed):
                code = path_overlay.main([str(capture), str(points), str(out), "--from", "0",
                                          "--line", "0:#00ff00"])
            self.assertEqual(code, 0, printed.getvalue())

            self.assertEqual(probe(out, "stream=nb_read_frames", "v:0", count=True), ["60"])
            self.assertEqual(probe(out, "stream=width,height", "v:0"), ["320", "240"])
            self.assertEqual(probe(out, "stream=codec_type", "a"), ["audio"])

            # The last frame (t ~ 983 ms) has drawn past x = 160; frame 0 has not reached 300.
            before, after = pixel(capture, 59, 160, 120), pixel(out, 59, 160, 120)
            self.assertGreater(after[1] - before[1], 50, (before, after))
            before, after = pixel(capture, 0, 300, 120), pixel(out, 0, 300, 120)
            self.assertLessEqual(abs(after[1] - before[1]), 10, (before, after))


if __name__ == "__main__":
    unittest.main()
