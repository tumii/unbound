# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Builds a two-point learning video from generated captures and checks it with ffprobe.

Skips when ffmpeg, ffprobe or rsvg-convert is not on the PATH. The finished mp4 and the work
dir's PNGs are copied to $TEST_UNDECLARED_OUTPUTS_DIR when it is set; with LESSON_SMOKE_KEEP
set to a directory, the run happens there and is kept.
"""

import contextlib
import io
import json
import os
import pathlib
import shutil
import subprocess
import tempfile
import unittest
import unittest.mock

import assemble
import lesson

SERIES = pathlib.Path(assemble.__file__).resolve().parent / "series.json"


def make_capture(path, size):
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", f"testsrc=size={size}:rate=60:duration=2",
         "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=2",
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", str(path)],
        check=True,
    )  # fmt: skip


def probe(path, entries, stream=None):
    command = ["ffprobe", "-v", "error"]
    if stream:
        command += ["-select_streams", stream]
    command += ["-show_entries", entries, "-of", "default=noprint_wrappers=1:nokey=1",
                str(path)]
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.split()


def lesson_file():
    tiles = [{"file": name, "in_ms": in_ms}
             for name in ("a.mp4", "b.mp4", "c.mp4", "small.mp4")
             for in_ms in (0, 250)]
    tiles.insert(4, "U")
    return {
        "logo_from": "core.effect",
        "kicker": "today we learn about",
        "title": "jetting",
        "points": ["ground effect", "fuel"],
        "segments": [
            {"split": "a.mp4", "in_ms": 0, "out_ms": 1800, "point": 1,
             "body": "higher for the same thrust near the floor", "note": "hover low"},
            {"grid": tiles, "duration_ms": 1500, "point": 1, "body": "everyone does it"},
            {"split": "small.mp4", "in_ms": 200, "out_ms": 2000, "point": 2,
             "body": "the gauge drains while you jet"},
        ],
        "summary_ms": 2000,
        "summary": [{"key": "ground effect", "body": "more lift near the floor"},
                    {"key": "fuel", "body": "drains while jetting, refills on the ground"}],
    }  # fmt: skip


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class LessonSmokeTest(unittest.TestCase):
    def test_real_run_lasts_the_expected_length(self):
        keep = os.environ.get("LESSON_SMOKE_KEEP")
        with contextlib.ExitStack() as stack:
            if keep:
                root = pathlib.Path(keep)
                root.mkdir(parents=True, exist_ok=True)
            else:
                root = pathlib.Path(stack.enter_context(tempfile.TemporaryDirectory()))
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            lessons = root / "lessons"
            for d in (sections, work, lessons / "07"):
                d.mkdir(parents=True, exist_ok=True)
            for name in ("a.mp4", "b.mp4", "c.mp4"):
                make_capture(sections / name, "1536x1080")
            make_capture(sections / "small.mp4", "1024x720")
            data = lesson_file()
            (lessons / "07" / "lesson.json").write_text(json.dumps(data))
            series = root / "series.json"
            shutil.copyfile(SERIES, series)
            stack.enter_context(unittest.mock.patch.object(assemble, "SERIES_PATH", series))
            stack.enter_context(unittest.mock.patch.object(lesson, "LESSON_ROOT", lessons))
            printed = io.StringIO()
            with contextlib.redirect_stdout(printed):
                code = lesson.main(["07", "--sections", str(sections), "--work", str(work),
                                    "--out", str(out)])
            self.assertEqual(code, 0, printed.getvalue())

            timing = assemble.load_series(series)["timing"]
            segment_ms = [1800, 1500, 1800]
            expected = lesson.expected_length_ms(timing, data, segment_ms)
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 17, (duration_ms, expected))
            self.assertEqual(probe(out, "stream=width,height", "v:0"), ["1920", "1080"])
            self.assertEqual(probe(out, "stream=r_frame_rate", "v:0"), ["60/1"])
            self.assertEqual(probe(out, "stream=codec_type", "a"), ["audio"])

            outputs = os.environ.get("TEST_UNDECLARED_OUTPUTS_DIR")
            if outputs:
                shutil.copyfile(out, os.path.join(outputs, "lesson.mp4"))
                for png in work.glob("*.png"):
                    shutil.copyfile(png, os.path.join(outputs, png.name))


if __name__ == "__main__":
    unittest.main()
