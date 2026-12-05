# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""End-to-end render: two generated 2 s clips, a 300 ms crossfade and one title, checked by ffprobe.

Skips when ffmpeg, ffprobe or a font from fc-match is missing.
"""

import json
import pathlib
import shutil
import subprocess
import tempfile
import unittest

import edit

W, H, FPS = 320, 240, 30


def _font():
    if shutil.which("fc-match") is None:
        return None
    r = subprocess.run(["fc-match", "-f", "%{file}", "DejaVu Sans:bold"],
                       capture_output=True, text=True, check=False)
    path = r.stdout.strip()
    if r.returncode != 0 or not path or not pathlib.Path(path).is_file():
        return None
    if "'" in path or ":" in path:
        return None
    return path


@unittest.skipIf(shutil.which("ffmpeg") is None or shutil.which("ffprobe") is None,
                 "ffmpeg/ffprobe not on PATH")
class RenderSmokeTest(unittest.TestCase):
    def test_crossfade_and_title_render(self):
        font = _font()
        if font is None:
            self.skipTest("no usable font from fc-match")
        with tempfile.TemporaryDirectory() as tmp:
            d = pathlib.Path(tmp)
            for name, freq in (("a.mp4", 440), ("b.mp4", 660)):
                subprocess.run(
                    ["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                     f"testsrc2=size={W}x{H}:rate={FPS}:duration=2", "-f", "lavfi", "-i",
                     f"sine=frequency={freq}:duration=2", "-shortest", "-c:v", "libx264",
                     "-pix_fmt", "yuv420p", "-c:a", "aac", "-y", str(d / name)],
                    check=True)
            src = d / "edit.json"
            src.write_text(json.dumps({
                "output": {"width": W, "height": H, "fps": FPS, "crf": 30},
                "font": font,
                "clips": [{"file": "a.mp4", "in_ms": 0, "out_ms": 2000},
                          {"file": "b.mp4", "in_ms": 0, "out_ms": 2000, "xfade_ms": 300}],
                "titles": [{"text": "UNBOUND", "start_ms": 0, "duration_ms": 1000}],
            }))
            out = d / "out.mp4"
            self.assertEqual(edit.main([str(src), str(out)]), 0)
            total = edit.total_ms(edit.load_edit(src))

            probe = subprocess.run(
                ["ffprobe", "-v", "error", "-show_streams", "-show_format", "-of", "json",
                 str(out)], capture_output=True, text=True, check=True)
            info = json.loads(probe.stdout)
            video = [s for s in info["streams"] if s["codec_type"] == "video"]
            audio = [s for s in info["streams"] if s["codec_type"] == "audio"]
            self.assertEqual(len(video), 1)
            self.assertEqual(len(audio), 1)
            self.assertEqual(video[0]["codec_name"], "h264")
            self.assertEqual((video[0]["width"], video[0]["height"]), (W, H))
            num, den = (int(x) for x in video[0]["avg_frame_rate"].split("/"))
            self.assertAlmostEqual(num / den, FPS, places=2)
            self.assertEqual(audio[0]["codec_name"], "aac")
            duration_ms = float(info["format"]["duration"]) * 1000.0
            self.assertLessEqual(abs(duration_ms - total), 1000.0 / FPS + 1e-6)


if __name__ == "__main__":
    unittest.main()
