# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""End-to-end renders checked by ffprobe: two clips with a crossfade and a title, and a clip
joined through black into an image card followed by a 400 % speed clip, and a 2-clip edit with
an overlay on clip 2 compared frame by frame against the same edit without it.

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

    def test_black_join_image_and_speed_clip_render(self):
        font = _font()
        if font is None:
            self.skipTest("no usable font from fc-match")
        with tempfile.TemporaryDirectory() as tmp:
            d = pathlib.Path(tmp)
            subprocess.run(
                ["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                 f"testsrc2=size={W}x{H}:rate={FPS}:duration=4", "-f", "lavfi", "-i",
                 "sine=frequency=440:duration=4", "-shortest", "-c:v", "libx264",
                 "-pix_fmt", "yuv420p", "-c:a", "aac", "-y", str(d / "a.mp4")],
                check=True)
            subprocess.run(
                ["ffmpeg", "-v", "error", "-f", "lavfi", "-i", f"color=c=red:size={W}x{H}",
                 "-frames:v", "1", "-y", str(d / "card.png")],
                check=True)
            src = d / "edit.json"
            src.write_text(json.dumps({
                "output": {"width": W, "height": H, "fps": FPS, "crf": 30},
                "font": font,
                "clips": [{"file": "a.mp4", "in_ms": 0, "out_ms": 2000},
                          {"image": "card.png", "duration_ms": 1000, "xfade_ms": 300,
                           "transition": "black"},
                          {"file": "a.mp4", "in_ms": 0, "out_ms": 4000, "speed_percent": 400}],
            }))
            out = d / "out.mp4"
            self.assertEqual(edit.main([str(src), str(out)]), 0)
            total = edit.total_ms(edit.load_edit(src))
            probe = subprocess.run(
                ["ffprobe", "-v", "error", "-show_format", "-of", "json", str(out)],
                capture_output=True, text=True, check=True)
            duration_ms = float(json.loads(probe.stdout)["format"]["duration"]) * 1000.0
            self.assertLessEqual(abs(duration_ms - total), 1000.0 / FPS + 1e-6)


    def test_overlay_shows_only_inside_its_window(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = pathlib.Path(tmp)
            for name in ("a.mp4", "b.mp4"):
                subprocess.run(
                    ["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                     f"testsrc2=size={W}x{H}:rate={FPS}:duration=2", "-f", "lavfi", "-i",
                     "sine=frequency=440:duration=2", "-shortest", "-c:v", "libx264",
                     "-pix_fmt", "yuv420p", "-c:a", "aac", "-y", str(d / name)],
                    check=True)
            subprocess.run(
                ["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "color=c=red:size=120x80",
                 "-frames:v", "1", "-y", str(d / "mark.png")],
                check=True)
            (d / "f.ttf").write_bytes(b"")
            clips = [{"file": "a.mp4", "in_ms": 0, "out_ms": 2000},
                     {"file": "b.mp4", "in_ms": 0, "out_ms": 2000}]
            base = {"output": {"width": W, "height": H, "fps": FPS, "crf": 30}, "font": "f.ttf"}
            plain, marked = d / "plain.json", d / "marked.json"
            plain.write_text(json.dumps({**base, "clips": clips}))
            marked_clips = [clips[0], {**clips[1], "overlays": [
                {"image": "mark.png", "from_ms": 500, "to_ms": 1500, "x": 10, "y": 10}]}]
            marked.write_text(json.dumps({**base, "clips": marked_clips}))
            self.assertEqual(edit.main([str(plain), str(d / "plain.mp4")]), 0)
            self.assertEqual(edit.main([str(marked), str(d / "marked.mp4")]), 0)

            def frame(video, t):
                return subprocess.run(
                    ["ffmpeg", "-v", "error", "-ss", f"{t:.3f}", "-i", str(video),
                     "-frames:v", "1", "-vf", "crop=120:80:10:10", "-f", "rawvideo",
                     "-pix_fmt", "rgb24", "-"],
                    capture_output=True, check=True).stdout

            def diff(x, y):
                self.assertEqual(len(x), len(y))
                return sum(abs(p - q) for p, q in zip(x, y)) / len(x)

            # Clip 2 starts at 2.000 s; source 1000 ms is inside the window, 1800 ms outside.
            inside = diff(frame(d / "plain.mp4", 3.0), frame(d / "marked.mp4", 3.0))
            outside = diff(frame(d / "plain.mp4", 3.8), frame(d / "marked.mp4", 3.8))
            before = diff(frame(d / "plain.mp4", 1.0), frame(d / "marked.mp4", 1.0))
            self.assertGreater(inside, 20.0)
            self.assertLess(outside, 3.0)
            self.assertLess(before, 3.0)

if __name__ == "__main__":
    unittest.main()
