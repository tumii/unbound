# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Builds a two-point learning video with a two-clip outro, and a lesson with a pointer, a box, a
design segment and a coda, a lesson of 2 x 2 and 4 x 4 grids with still tiles, and a two-tile
grid lesson, from generated captures and checks them with ffprobe.

Skips when ffmpeg, ffprobe or rsvg-convert is not on the PATH. The finished mp4 and the work
dir's PNGs are copied to $TEST_UNDECLARED_OUTPUTS_DIR when it is set; with LESSON_SMOKE_KEEP
set to a directory, the run happens there and is kept. The compose lesson's mp4 and PNGs go to
the compose/ subdirectory of both.
"""

import contextlib
import io
import json
import math
import os
import pathlib
import shutil
import struct
import subprocess
import tempfile
import unittest
import unittest.mock

import assemble
import lesson

SERIES = pathlib.Path(assemble.__file__).resolve().parent / "series.json"


def make_capture(path, size, vf="null"):
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", f"testsrc=size={size}:rate=60:duration=2,{vf}",
         "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=2",
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", str(path)],
        check=True,
    )  # fmt: skip


def make_silent_capture(path, size):
    """A 2 s capture with no audio stream."""
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", f"testsrc=size={size}:rate=30:duration=2",
         "-c:v", "libx264", "-pix_fmt", "yuv420p", str(path)],
        check=True,
    )  # fmt: skip


OUTRO = {"title": "... and shenanigans",
         "clips": [{"file": "finale_loud.mp4", "in_ms": 100, "out_ms": 1300},
                   {"file": "finale_quiet.mp4", "in_ms": 0, "out_ms": 1000}]}  # fmt: skip


def probe(path, entries, stream=None):
    command = ["ffprobe", "-v", "error"]
    if stream:
        command += ["-select_streams", stream]
    command += ["-show_entries", entries, "-of", "default=noprint_wrappers=1:nokey=1",
                str(path)]
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.split()


def frame(path, seconds, crop):
    """The decoded RGB bytes of the frame at `seconds`, cropped to (x, y, w, h)."""
    x, y, w, h = crop
    return subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-ss", f"{seconds:.3f}", "-i", str(path),
         "-frames:v", "1", "-vf", f"crop={w}:{h}:{x}:{y}", "-f", "rawvideo", "-pix_fmt", "rgb24",
         "-"],
        capture_output=True, check=True,
    ).stdout  # fmt: skip


def rms(path, start, end):
    """The RMS of the mono 16-bit audio of `path` between `start` and `end` s."""
    raw = subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-ss", f"{start:.3f}", "-to",
         f"{end:.3f}", "-i", str(path), "-vn", "-ac", "1", "-f", "s16le", "-acodec", "pcm_s16le",
         "-"],
        capture_output=True, check=True,
    ).stdout  # fmt: skip
    samples = struct.unpack(f"<{len(raw) // 2}h", raw[: len(raw) // 2 * 2])
    assert samples
    return math.sqrt(sum(v * v for v in samples) / len(samples))


def mean_difference(a, b):
    assert len(a) == len(b) and a
    return sum(abs(p - q) for p, q in zip(a, b)) / len(a)


MARK_BOX = (1208, 24, 320, 80)  # where a mark sits: (1536 - 328, 24), 320 x 80
VIDEO_AREA = (0, 0, 1536, 1080)
HOLD_MS = 500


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
             "body": "higher for the same thrust near the floor", "note": "hover low",
             "hold_ms": HOLD_MS,
             "marks": [{"from_ms": 0, "to_ms": 900, "kind": "fast", "label": "2x"}]},
            {"grid": tiles, "duration_ms": 1500, "point": 1, "body": "everyone does it",
             "hold_ms": HOLD_MS},
            {"split": "small.mp4", "in_ms": 200, "out_ms": 2000, "point": 2,
             "body": "the gauge drains while you jet"},
        ],
        "summary_ms": 2000, "narration": False,
        "summary": [{"key": "ground effect", "body": "more lift near the floor"},
                    {"key": "fuel", "body": "drains while jetting, refills on the ground"}],
    }  # fmt: skip


COMPOSE_BOX = (300, 300, 400, 200)
SPOT = (400, 300, 400, 300)  # the smoke spotlight's (x, y, w, h)
SOURCE_HEX = "d02020"  # a saturated red capture


def compose_lesson_file():
    x, y, w, h = COMPOSE_BOX
    design = {"design": {"heading": "why it works",
                         "lines": ["Ground effect",
                                   {"text": "more lift", "level": 1, "accent": "near the floor"}]},
              "left": {"file": "b.mp4", "in_ms": 0}, "right": {"file": "c.mp4", "in_ms": 200},
              "duration_ms": 1500}
    return {
        "logo_from": "core.effect",
        "kicker": "today we learn about",
        "title": "jetting",
        "points": ["ground effect"],
        "segments": [
            {"split": "a.mp4", "in_ms": 0, "out_ms": 1800, "point": 1,
             "body": "higher near the floor",
             "pointers": [{"y": 600, "text": ["flag replaces", "equipped"]}],
             "boxes": [{"x": x, "y": y, "w": w, "h": h, "from_ms": 300, "to_ms": 900}]},
            design,
        ],
        "summary_ms": 2000, "narration": False,
        "summary": [{"key": "ground effect", "body": "more lift near the floor"}],
        "coda": [dict(design, duration_ms=1200)],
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
            # The mark box is painted black so the white mark shows against it.
            x, y, w, h = MARK_BOX
            dark = f"drawbox=x={x}:y={y}:w={w}:h={h}:color=black:t=fill"
            for name in ("a.mp4", "b.mp4", "c.mp4"):
                make_capture(sections / name, "1536x1080", dark)
            make_capture(sections / "small.mp4", "1024x720")
            make_capture(sections / "finale_loud.mp4", "1280x720")
            make_silent_capture(sections / "finale_quiet.mp4", "800x800")
            self.assertEqual(probe(sections / "finale_quiet.mp4", "stream=codec_type", "a"), [])
            data = lesson_file()
            data["outro"] = OUTRO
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
            segment_ms = [1800 + HOLD_MS, 1500 + HOLD_MS, 1800]
            expected = lesson.expected_length_ms(timing, data, segment_ms)
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 17, (duration_ms, expected))
            self.assertEqual(probe(out, "stream=width,height", "v:0"), ["1920", "1080"])
            self.assertEqual(probe(out, "stream=r_frame_rate", "v:0"), ["60/1"])
            self.assertEqual(probe(out, "stream=codec_type", "a"), ["audio"])
            for name in ("outro_1.mp4", "outro_2.mp4"):
                with self.subTest(outro=name):
                    path = work / name
                    self.assertEqual(probe(path, "stream=width,height", "v:0"), ["1920", "1080"])
                    self.assertEqual(probe(path, "stream=r_frame_rate", "v:0"), ["60/1"])
                    self.assertEqual(probe(path, "stream=codec_type", "a"), ["audio"])
            self.assertTrue((work / "outro_title.png").is_file())

            # The split (segment 1): the mark shows over [0, 0.9) s and is gone after it, and
            # its last HOLD_MS are a still. A second run without marks is the reference.
            segment = work / "segment_1.mp4"
            plain_work = root / "work_plain"
            plain_work.mkdir(exist_ok=True)
            plain = lesson_file()
            del plain["segments"][0]["marks"]
            (lessons / "07" / "lesson.json").write_text(json.dumps(plain))
            with contextlib.redirect_stdout(io.StringIO()) as printed:
                code = lesson.main(["07", "--sections", str(sections), "--work", str(plain_work),
                                    "--out", str(root / "final" / "plain.mp4")])
            self.assertEqual(code, 0, printed.getvalue())
            reference = plain_work / "segment_1.mp4"
            inside = frame(segment, 0.45, MARK_BOX)
            self.assertTrue(any(v >= 200 for v in inside))
            self.assertGreater(mean_difference(inside, frame(reference, 0.45, MARK_BOX)), 2)
            self.assertLessEqual(
                mean_difference(frame(segment, 1.2, MARK_BOX), frame(reference, 1.2, MARK_BOX)), 2)
            held = [frame(segment, t, VIDEO_AREA) for t in (1.85, 2.25)]
            self.assertLessEqual(mean_difference(*held), 2)

            # The captures' tone runs 2 s, past every played span: the holds are silent.
            # Split: played 0-1.8 s, hold to 2.3 s. Grid (audio from a.mp4): played 0-1.5 s,
            # hold to 2.0 s.
            for name, played, hold_end in (("segment_1.mp4", 1.8, 2.3),
                                           ("segment_2.mp4", 1.5, 2.0)):
                with self.subTest(segment=name):
                    path = work / name
                    self.assertGreater(rms(path, 0.2, played - 0.2), 1000)
                    self.assertLess(rms(path, played + 0.1, hold_end - 0.05), 50)

            outputs = os.environ.get("TEST_UNDECLARED_OUTPUTS_DIR")
            if outputs:
                shutil.copyfile(out, os.path.join(outputs, "lesson.mp4"))
                for png in work.glob("*.png"):
                    shutil.copyfile(png, os.path.join(outputs, png.name))


    def test_compose_lesson_with_pointer_box_design_and_coda(self):
        """A split with a pointer and a box, a design segment and a one-entry coda."""
        keep = os.environ.get("LESSON_SMOKE_KEEP")
        with contextlib.ExitStack() as stack:
            if keep:
                root = pathlib.Path(keep) / "compose"
                root.mkdir(parents=True, exist_ok=True)
            else:
                root = pathlib.Path(stack.enter_context(tempfile.TemporaryDirectory()))
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            lessons = root / "lessons"
            for d in (sections, work, lessons / "07"):
                d.mkdir(parents=True, exist_ok=True)
            bx, by, bw, bh = COMPOSE_BOX
            # Black under and around the box so its outline shows against it.
            dark = f"drawbox=x={bx - 20}:y={by - 20}:w={bw + 40}:h={bh + 40}:color=black:t=fill"
            make_capture(sections / "a.mp4", "1536x1080", dark)
            for name in ("b.mp4", "c.mp4"):
                make_capture(sections / name, "1280x720")
            data = compose_lesson_file()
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

            outputs = os.environ.get("TEST_UNDECLARED_OUTPUTS_DIR")
            if outputs:
                target = pathlib.Path(outputs) / "compose"
                target.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(out, target / "lesson.mp4")
                for png in work.glob("*.png"):
                    shutil.copyfile(png, target / png.name)

            timing = assemble.load_series(series)["timing"]
            split, design, coda = data["segments"][0], data["segments"][1], data["coda"][0]
            segment_ms = [split["out_ms"] - split["in_ms"], design["duration_ms"]]
            coda_ms = [coda["duration_ms"]]
            expected = lesson.expected_length_ms(timing, data, segment_ms, coda_ms=coda_ms)
            self.assertGreater(expected, lesson.expected_length_ms(timing, data, segment_ms))
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 17, (duration_ms, expected))
            self.assertEqual(probe(out, "stream=width,height", "v:0"), ["1920", "1080"])
            for name in ("segment_2.mp4", "coda_1.mp4"):
                with self.subTest(clip=name):
                    self.assertEqual(probe(work / name, "stream=width,height", "v:0"),
                                     ["1920", "1080"])
            self.assertTrue((work / "design_2.png").is_file())
            self.assertTrue((work / "coda_design_1.png").is_file())

            # The coda plays between the summary and the ad.
            clips = json.loads((work / "assembly.json").read_text())["clips"]
            names = [pathlib.Path(c.get("file") or c.get("image")).stem for c in clips]
            self.assertEqual(names[-3:], ["summary", "coda_1", "ad"])

            segment = work / "segment_1.mp4"
            # The pointer's triangle tip sits at the panel's left edge (frame x 1536) at y.
            y = split["pointers"][0]["y"]
            self.assertTrue(any(v >= 100 for v in frame(segment, 0.5, (1536, y - 1, 4, 3))))
            self.assertFalse(any(v >= 100 for v in frame(segment, 0.5, (1536, y - 40, 4, 3))))
            # The box shows only within its span (from 300 to 900 ms of the split's clock).
            area = (bx - 10, by - 10, bw + 20, bh + 20)
            self.assertTrue(any(v >= 100 for v in frame(segment, 0.6, area)))
            for t in (0.1, 1.4):
                with self.subTest(t=t):
                    self.assertFalse(any(v >= 100 for v in frame(segment, t, area)))
            # The design segment: text on the top half, the two clips on the bottom half.
            top = frame(work / "segment_2.mp4", 0.5, (0, 0, 1920, 540))
            self.assertTrue(any(v >= 200 for v in top))
            for x in (0, 960):
                with self.subTest(side=x):
                    half = frame(work / "segment_2.mp4", 0.5, (x + 100, 640, 760, 340))
                    self.assertGreater(sum(half) / len(half), 20)
    def test_spotlight_grays_outside_its_rectangle_within_its_window(self):
        """A solid red split with one spotlight and a box inside its rectangle."""
        keep = os.environ.get("LESSON_SMOKE_KEEP")
        with contextlib.ExitStack() as stack:
            if keep:
                root = pathlib.Path(keep) / "spotlight"
                root.mkdir(parents=True, exist_ok=True)
            else:
                root = pathlib.Path(stack.enter_context(tempfile.TemporaryDirectory()))
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            lessons = root / "lessons"
            for d in (sections, work, lessons / "07"):
                d.mkdir(parents=True, exist_ok=True)
            make_capture(sections / "a.mp4", "1536x1080",
                         f"drawbox=x=0:y=0:w=iw:h=ih:color=0x{SOURCE_HEX}:t=fill")
            sx, sy, sw, sh = SPOT
            data = {
                "logo_from": "core.effect",
                "kicker": "today we learn about",
                "title": "jetting",
                "points": ["ground effect"],
                "segments": [
                    {"split": "a.mp4", "in_ms": 0, "out_ms": 1800, "point": 1,
                     "body": "higher near the floor",
                     "boxes": [{"x": sx + 20, "y": sy + 20, "w": sw - 40, "h": sh - 40,
                                "from_ms": 300, "to_ms": 900}],
                     "spotlights": [{"x": sx, "y": sy, "w": sw, "h": sh,
                                     "from_ms": 300, "to_ms": 900}]}],
                "summary_ms": 2000, "narration": False,
                "summary": [{"key": "ground effect", "body": "more lift near the floor"}],
            }  # fmt: skip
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

            segment = work / "segment_1.mp4"
            source = [int(SOURCE_HEX[k:k + 2], 16) for k in (0, 2, 4)]

            def luma(rgb):
                return 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]

            def pixel(t, x, y):
                """The mean RGB of the 2 x 2 block at (x, y) (4:2:0 needs even crops)."""
                raw = frame(segment, t, (x, y, 2, 2))
                return [sum(raw[c::3]) / 4 for c in range(3)]

            outside = (sx - 40, sy - 40)  # well over 8 px outside the rectangle
            inside = (sx + 10, sy + sh // 2)  # 10 px in, 10 px left of the box outline
            # Inside the window (300 to 900 ms of the split's clock).
            dimmed = pixel(0.6, *outside)
            self.assertLessEqual(max(dimmed) - min(dimmed), 10, dimmed)
            self.assertLessEqual(luma(dimmed), luma(source) / 2, dimmed)
            lit = pixel(0.6, *inside)
            for got, want in zip(lit, source):
                self.assertLessEqual(abs(got - want), 16, (lit, source))
            # Outside the window the frame keeps the source colour.
            for t in (0.1, 1.4):
                with self.subTest(t=t):
                    kept = pixel(t, *outside)
                    for got, want in zip(kept, source):
                        self.assertLessEqual(abs(got - want), 16, (kept, source))
            # The panel never dims: the same inside and outside the window.
            panel = (1536, 0, 384, 1080)
            self.assertLess(mean_difference(frame(segment, 0.6, panel),
                                            frame(segment, 1.4, panel)), 1)


WHITE_FRAME = 60  # the black-to-white clips turn white on this frame (1 s at 60 fps)


def make_flip_capture(path, frequency=None):
    """A 2 s 60 fps 1536 x 1080 clip, black before WHITE_FRAME and white from it, with a sine of
    `frequency` Hz or no audio stream."""
    command = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
               "-f", "lavfi", "-i", "color=c=black:s=1536x1080:r=60:d=2,"
               f"drawbox=x=0:y=0:w=iw:h=ih:color=white:t=fill:enable='gte(n,{WHITE_FRAME})'"]
    if frequency:
        command += ["-f", "lavfi", "-i", f"sine=frequency={frequency}:sample_rate=48000:duration=2"]
    command += ["-c:v", "libx264", "-pix_fmt", "yuv420p"]
    if frequency:
        command += ["-c:a", "aac", "-shortest"]
    subprocess.run(command + [str(path)], check=True)  # fmt: skip


def dominant_hz(path, start, end):
    """The frequency of the mono audio of `path` between `start` and `end` s, by zero
    crossings."""
    raw = subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-ss", f"{start:.3f}", "-to",
         f"{end:.3f}", "-i", str(path), "-vn", "-ac", "1", "-ar", "48000", "-f", "s16le",
         "-acodec", "pcm_s16le", "-"],
        capture_output=True, check=True,
    ).stdout  # fmt: skip
    samples = struct.unpack(f"<{len(raw) // 2}h", raw[: len(raw) // 2 * 2])
    crossings = sum(1 for a, b in zip(samples, samples[1:]) if (a < 0) != (b < 0))
    return crossings / 2 / (len(samples) / 48000)


TONE_STILL, TONE_PLAYING = 440, 1500
GRID_MS, GRID_HOLD_MS = 1000, 300
PLAYING_IN_MS = (200, 400, 600)  # 4 x 4 tiles cycle through these; white at 1000 - in_ms


def grid_lesson_file():
    flip = {"file": "flip.mp4", "in_ms": 0}
    big = ["U"] + [{"file": "flip.mp4", "in_ms": PLAYING_IN_MS[k % 3]} for k in range(15)]
    return {
        "logo_from": "core.effect",
        "kicker": "today we learn about",
        "title": "jetting",
        "points": ["ground effect"],
        "segments": [
            {"grid": [{"file": "tone_still.mp4", "in_ms": 1500, "still": True},
                      {"file": "tone_playing.mp4", "in_ms": 500},
                      {"file": "silent.mp4", "in_ms": 200, "still": True},
                      {"file": "silent.mp4", "in_ms": 1700, "still": True}],
             "duration_ms": GRID_MS, "point": 1, "body": "one plays", "hold_ms": GRID_HOLD_MS},
            {"grid": big, "duration_ms": GRID_MS, "point": 1, "body": "everyone"},
            {"grid": [{"file": "tone_still.mp4", "in_ms": 100, "still": True},
                      {"file": "tone_playing.mp4", "in_ms": 100, "still": True},
                      dict(flip, file="silent.mp4"), dict(flip, file="silent.mp4")],
             "duration_ms": GRID_MS, "point": 1, "body": "stills are silent"},
        ],
        "summary_ms": 2000, "narration": False,
        "summary": [{"key": "ground effect", "body": "more lift near the floor"}],
    }  # fmt: skip


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class LessonGridSmokeTest(unittest.TestCase):
    def test_grids_of_4_and_16_with_still_tiles(self):
        keep = os.environ.get("LESSON_SMOKE_KEEP")
        with contextlib.ExitStack() as stack:
            if keep:
                root = pathlib.Path(keep) / "grids"
                root.mkdir(parents=True, exist_ok=True)
            else:
                root = pathlib.Path(stack.enter_context(tempfile.TemporaryDirectory()))
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            lessons = root / "lessons"
            for d in (sections, work, lessons / "07"):
                d.mkdir(parents=True, exist_ok=True)
            make_flip_capture(sections / "tone_still.mp4", TONE_STILL)
            make_flip_capture(sections / "tone_playing.mp4", TONE_PLAYING)
            make_flip_capture(sections / "flip.mp4", TONE_PLAYING)
            make_flip_capture(sections / "silent.mp4")
            data = grid_lesson_file()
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
            expected = lesson.expected_length_ms(
                timing, data, [GRID_MS + GRID_HOLD_MS, GRID_MS, GRID_MS])
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 17, (duration_ms, expected))

            def luma(segment, t, box):
                x, y, w, h = box
                raw = frame(work / segment, t, (x + w // 2 // 2 * 2, y + h // 2 // 2 * 2, 2, 2))
                return sum(raw) / len(raw)

            def is_white(v):
                return v > 200

            def is_black(v):
                return v < 50

            frame_s = 1 / 60
            # 2 x 2: tile 1 plays from in_ms 500 and turns white at 0.5 s.
            small = lesson.grid_tile_rects(4)
            self.assertTrue(is_black(luma("segment_1.mp4", 0.5 - 2 * frame_s, small[1])))
            self.assertTrue(is_white(luma("segment_1.mp4", 0.5 + 2 * frame_s, small[1])))
            # Stills: the same from the first to the last frame (hold included), white when
            # taken after the clip's white frame, black when taken before.
            last = (GRID_MS + GRID_HOLD_MS) / 1000 - 2 * frame_s
            for tile, white in ((0, True), (2, False), (3, True)):
                with self.subTest(still=tile):
                    first = luma("segment_1.mp4", 0, small[tile])
                    self.assertLessEqual(abs(first - luma("segment_1.mp4", last, small[tile])), 8)
                    self.assertTrue(is_white(first) if white else is_black(first), first)

            # 4 x 4: every playing tile turns white on the frame its in_ms predicts.
            big = lesson.grid_tile_rects(16)
            for tile in range(1, 16):
                flip_s = (WHITE_FRAME * 1000 / 60 - PLAYING_IN_MS[(tile - 1) % 3]) / 1000
                with self.subTest(tile=tile):
                    self.assertTrue(is_black(luma("segment_2.mp4", flip_s - 2 * frame_s,
                                                  big[tile])))
                    self.assertTrue(is_white(luma("segment_2.mp4", flip_s + 2 * frame_s,
                                                  big[tile])))

            # Audio: the first non-still file tile's, never a still's; silence without one.
            hz = dominant_hz(work / "segment_1.mp4", 0.1, 0.9)
            self.assertLess(abs(hz - TONE_PLAYING), abs(hz - TONE_STILL), hz)
            self.assertGreater(rms(work / "segment_1.mp4", 0.1, 0.9), 1000)
            self.assertLess(rms(work / "segment_3.mp4", 0.1, 0.9), 50)


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class LessonPairGridSmokeTest(unittest.TestCase):
    def test_two_tile_grid_letterboxes_each_capture_in_its_half(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            lessons = root / "lessons"
            for d in (sections, work, lessons / "07"):
                d.mkdir(parents=True, exist_ok=True)
            for name in ("left.mp4", "right.mp4"):
                subprocess.run(
                    ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi",
                     "-i", "color=c=white:s=1536x1080:r=60:d=2", "-c:v", "libx264",
                     "-pix_fmt", "yuv420p", str(sections / name)],
                    check=True,
                )  # fmt: skip
            data = {
                "logo_from": "core.effect",
                "kicker": "today we learn about",
                "title": "jetting",
                "points": ["ground effect"],
                "segments": [
                    {"grid": [{"file": "left.mp4", "in_ms": 0},
                              {"file": "right.mp4", "in_ms": 0, "still": True}],
                     "duration_ms": 1000, "point": 1, "body": ["one", "", "two"]},
                ],
                "summary_ms": 2000, "narration": False,
                "summary": [{"key": "ground effect", "body": "more lift near the floor"}],
            }  # fmt: skip
            (lessons / "07" / "lesson.json").write_text(json.dumps(data))
            series = root / "series.json"
            shutil.copyfile(SERIES, series)
            printed = io.StringIO()
            with (unittest.mock.patch.object(assemble, "SERIES_PATH", series),
                  unittest.mock.patch.object(lesson, "LESSON_ROOT", lessons),
                  contextlib.redirect_stdout(printed)):
                code = lesson.main(["07", "--sections", str(sections), "--work", str(work),
                                    "--out", str(out)])
            self.assertEqual(code, 0, printed.getvalue())

            for tile, (x, y, w, h) in enumerate(lesson.grid_tile_rects(2)):
                with self.subTest(tile=tile):
                    column = frame(work / "segment_1.mp4", 0.5, (x + w // 2 // 2 * 2, y, 2, h))
                    rows = [sum(column[r * 6:(r + 1) * 6]) / 6 for r in range(h)]
                    bright = [r for r, v in enumerate(rows) if v > 200]
                    self.assertTrue(bright, "no content in the box")
                    top, bottom = bright[0], bright[-1]
                    self.assertTrue(all(v < 50 for v in rows[:top - 2]), "not black above")
                    self.assertTrue(all(v < 50 for v in rows[bottom + 3:]), "not black below")
                    self.assertLessEqual(abs(top - (h - 1 - bottom)), 2, (top, bottom))
                    self.assertLessEqual(abs(bottom - top + 1 - 537), 2, (top, bottom))


def make_quiet_capture(path, size):
    """A 2 s capture whose audio is a quiet 220 Hz tone."""
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", f"testsrc=size={size}:rate=60:duration=2",
         "-f", "lavfi", "-i", "sine=frequency=220:sample_rate=48000:duration=2,volume=0.05",
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", str(path)],
        check=True,
    )  # fmt: skip


def fake_synthesize(text, out_wav, kokoro_dir):
    """Stands in for Kokoro: a 1.0 s 440 Hz tone WAV at out_wav."""
    pathlib.Path(out_wav).parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
         "sine=frequency=440:sample_rate=24000:duration=1", str(out_wav)],
        check=True,
    )  # fmt: skip


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class NarrationSmokeTest(unittest.TestCase):
    def test_narrated_run_lasts_the_stretched_length_and_carries_the_voice(self):
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            kokoro = root / "kokoro"
            for p in (sections, work, kokoro / "venv" / "bin"):
                p.mkdir(parents=True)
            (kokoro / "venv" / "bin" / "python").write_text("")
            for name in ("a.mp4", "small.mp4"):
                make_quiet_capture(sections / name, "1536x1080")
            data = {
                "logo_from": "core.effect", "kicker": "today we learn about",
                "title": "jetting", "points": ["ground effect", "fuel"], "narration": True,
                "segments": [
                    {"split": "a.mp4", "in_ms": 0, "out_ms": 1800, "point": 1,
                     "body": "higher near the floor"},
                    {"split": "small.mp4", "in_ms": 200, "out_ms": 1200, "point": 2,
                     "body": "drains while you jet"}],
                "summary_ms": 1000,
                "summary": [{"key": "fuel", "body": "drains while jetting"}],
            }  # fmt: skip
            lesson_path = root / "narrated.json"
            lesson_path.write_text(json.dumps(data))
            series = root / "series.json"
            shutil.copyfile(SERIES, series)
            printed = io.StringIO()
            with contextlib.ExitStack() as stack:
                stack.enter_context(unittest.mock.patch.object(assemble, "SERIES_PATH", series))
                stack.enter_context(
                    unittest.mock.patch.object(lesson, "synthesize", fake_synthesize))
                stack.enter_context(contextlib.redirect_stdout(printed))
                code = lesson.main(["07", "--lesson", str(lesson_path), "--sections",
                                    str(sections), "--work", str(work), "--out", str(out),
                                    "--kokoro", str(kokoro)])
            self.assertEqual(code, 0, printed.getvalue())

            voices = {}
            for key, text in lesson.spoken_texts(data):
                if text:
                    wav = pathlib.Path(lesson.narration_path(work, text))
                    self.assertTrue(wav.is_file(), (key, wav))
                    voices[key] = int(float(probe(wav, "format=duration")[0]) * 1000)
            self.assertEqual(set(voices), {"title", "segment_1", "segment_2", "summary"})
            timing = assemble.load_series(series)["timing"]
            n_timing, n_data = lesson.narrated_timing(timing, data, voices)
            segment_ms = [s["out_ms"] - s["in_ms"] + s.get("hold_ms", 0)
                          for s in n_data["segments"]]
            expected = lesson.expected_length_ms(n_timing, n_data, segment_ms)
            self.assertGreater(expected, lesson.expected_length_ms(
                timing, data, [1800, 1000]))
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 17, (duration_ms, expected))
            self.assertEqual(probe(work / "title.mp4", "stream=codec_type", "a"), ["audio"])
            voiced = rms(work / "segment_1.mp4", 0.4, 1.4)
            self.assertGreater(voiced, rms(sections / "a.mp4", 0.4, 1.4), voiced)


@unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe") and shutil.which("rsvg-convert"),
    "needs ffmpeg, ffprobe and rsvg-convert",
)
class LessonCalloutTableSmokeTest(unittest.TestCase):
    def test_split_with_callouts_and_blackout_and_a_table_segment_render(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            sections, work, out = root / "sections", root / "work", root / "final" / "out.mp4"
            for d in (sections, work):
                d.mkdir(parents=True)
            make_capture(sections / "a.mp4", "1536x1080")
            data = {
                "logo_from": "core.effect", "kicker": "today we learn about",
                "title": "jetting", "points": ["ground effect", "score"], "narration": False,
                "segments": [
                    {"split": "a.mp4", "in_ms": 0, "out_ms": 1800, "point": 1,
                     "body": "higher near the floor",
                     "callouts": [{"text": "+900", "from_ms": 600, "to_ms": 1000},
                                  {"text": "+2700 (900 x 3)", "from_ms": 1000, "to_ms": 1600}],
                     "blackout": {"to_ms": 300, "fade_ms": 200}},
                    {"table": {"header": ["kill", "why", "points"],
                               "rows": [["one", "ground", "+900"], ["two", "air", "+1800"]]},
                     "duration_ms": 1000, "hold_ms": 400, "point": 2, "body": "it adds up"}],
                "summary_ms": 1000,
                "summary": [{"key": "score", "body": "kills add up"}],
            }  # fmt: skip
            lesson_path = root / "lesson.json"
            lesson_path.write_text(json.dumps(data))
            series = root / "series.json"
            shutil.copyfile(SERIES, series)
            printed = io.StringIO()
            with (unittest.mock.patch.object(assemble, "SERIES_PATH", series),
                  contextlib.redirect_stdout(printed)):
                code = lesson.main(["07", "--lesson", str(lesson_path), "--sections",
                                    str(sections), "--work", str(work), "--out", str(out)])
            self.assertEqual(code, 0, printed.getvalue())

            for png in ("callout_1_0.png", "callout_1_1.png", "table_2.png"):
                self.assertTrue((work / png).is_file(), png)
            self.assertEqual(probe(work / "table_2.png", "stream=width,height"), ["1536", "1080"])
            for k, ms in ((1, 1800), (2, 1400)):
                with self.subTest(segment=k):
                    got = float(probe(work / f"segment_{k}.mp4", "format=duration")[0]) * 1000
                    self.assertLessEqual(abs(got - ms), 34, got)
                    self.assertEqual(probe(work / f"segment_{k}.mp4", "stream=width,height", "v"),
                                     ["1920", "1080"])
            self.assertEqual(probe(work / "segment_2.mp4", "stream=codec_type", "a"), ["audio"])
            timing = assemble.load_series(series)["timing"]
            expected = lesson.expected_length_ms(timing, data, [1800, 1400])
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 17, (duration_ms, expected))


if __name__ == "__main__":
    unittest.main()
