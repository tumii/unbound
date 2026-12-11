# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""path_overlay's pure helpers and main's argument and input checks."""

import contextlib
import io
import pathlib
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

import path_overlay

SVG = "{http://www.w3.org/2000/svg}"
MS = 1_000_000


def svg_polylines(text):
    root = ET.fromstring(text)
    return root, [e for e in root.iter() if e.tag in ("polyline", SVG + "polyline")]


class LoadPointsTest(unittest.TestCase):
    def test_valid_text_gives_per_agent_lists_in_file_order(self):
        width, height, points = path_overlay.load_points(
            "\nsize 320 240\np 0 1 10.5 20 1\np 0 2 30 40 0\n\np 10 1 11.25 21 1\n"
            "p 10 2 31 41 1\n")
        self.assertEqual((width, height), (320, 240))
        self.assertEqual(points, {1: [(0, 10.5, 20.0, 1), (10, 11.25, 21.0, 1)],
                                  2: [(0, 30.0, 40.0, 0), (10, 31.0, 41.0, 1)]})

    def test_missing_size_line_is_an_error(self):
        for text in ("", "p 0 1 1 2 1\n", "size 0 240\n", "size 320\n"):
            with self.subTest(text=text):
                with self.assertRaises(path_overlay.PathError) as caught:
                    path_overlay.load_points(text)
                self.assertEqual(str(caught.exception), "points: no size line")

    def test_malformed_point_line_names_its_line(self):
        for bad in ("p 0 1 1 2 2", "p 0 1 1 2", "p x 1 1 2 1", "q 0 1 1 2 1", "p 0 1 a 2 1"):
            with self.subTest(bad=bad):
                with self.assertRaises(path_overlay.PathError) as caught:
                    path_overlay.load_points(f"size 32 24\np 0 1 1 2 1\n\n{bad}\n")
                self.assertEqual(str(caught.exception), "points line 4: bad point")


class FrameNsTest(unittest.TestCase):
    def test_frame_zero_is_from_ms(self):
        self.assertEqual(path_overlay.frame_ns(250, 0), 250 * MS)

    def test_frames_at_sixty_fps_floor(self):
        self.assertEqual(path_overlay.FPS, 60)
        self.assertEqual(path_overlay.frame_ns(0, 3), 50_000_000)
        self.assertEqual(path_overlay.frame_ns(0, 1), 16_666_666)

    def test_negative_from_shifts(self):
        self.assertEqual(path_overlay.frame_ns(-100, 3), 50_000_000 - 100 * MS)


class PathsAtTest(unittest.TestCase):
    LINE = [(0, 0.0, 0.0, 1), (10, 10.0, 20.0, 1), (20, 30.0, 20.0, 1)]

    def test_before_first_point_is_empty(self):
        self.assertEqual(path_overlay.paths_at([(10, 1.0, 2.0, 1)], 9 * MS), [])

    def test_exactly_at_a_point_ends_on_it_without_head(self):
        self.assertEqual(path_overlay.paths_at(self.LINE, 10 * MS), [[(0.0, 0.0), (10.0, 20.0)]])

    def test_halfway_head_is_the_midpoint(self):
        self.assertEqual(path_overlay.paths_at(self.LINE, 5 * MS), [[(0.0, 0.0), (5.0, 10.0)]])

    def test_after_last_point_ends_on_it(self):
        self.assertEqual(path_overlay.paths_at(self.LINE, 1000 * MS),
                         [[(0.0, 0.0), (10.0, 20.0), (30.0, 20.0)]])

    def test_front_zero_point_splits_and_drops_its_head(self):
        points = [(0, 0.0, 0.0, 1), (10, 1.0, 1.0, 1), (20, 2.0, 2.0, 0), (30, 3.0, 3.0, 1),
                  (40, 4.0, 4.0, 1)]
        # Before the behind point: no head toward it.
        self.assertEqual(path_overlay.paths_at(points, 15 * MS), [[(0.0, 0.0), (1.0, 1.0)]])
        # On and after it: no head away from it either.
        self.assertEqual(path_overlay.paths_at(points, 25 * MS), [[(0.0, 0.0), (1.0, 1.0)]])
        self.assertEqual(path_overlay.paths_at(points, 1000 * MS),
                         [[(0.0, 0.0), (1.0, 1.0)], [(3.0, 3.0), (4.0, 4.0)]])

    def test_single_point_piece_is_kept(self):
        points = [(0, 0.0, 0.0, 0), (10, 5.0, 6.0, 1)]
        self.assertEqual(path_overlay.paths_at(points, 10 * MS), [[(5.0, 6.0)]])


class FrameSvgTest(unittest.TestCase):
    def test_document_has_one_polyline_per_piece_in_line_order(self):
        first = [(0, 0.0, 0.0, 1), (10, 10.0, 0.0, 1), (20, 0.0, 0.0, 0), (30, 5.0, 5.0, 1),
                 (40, 6.5, 7.25, 1)]
        second = [(0, 1.0, 2.0, 1), (10, 3.0, 4.0, 1)]
        text = path_overlay.frame_svg(320, 240, [(first, "#00ff00"), (second, "#ff0000")],
                                      100 * MS, 6)
        root, lines = svg_polylines(text)
        self.assertEqual((root.get("width"), root.get("height")), ("320", "240"))
        self.assertEqual([e.get("stroke") for e in lines], ["#00ff00", "#00ff00", "#ff0000"])
        self.assertEqual([e.get("points") for e in lines],
                         ["0.00,0.00 10.00,0.00", "5.00,5.00 6.50,7.25", "1.00,2.00 3.00,4.00"])
        for e in lines:
            self.assertEqual(e.get("fill"), "none")
            self.assertEqual(float(e.get("stroke-width")), 6)
            self.assertEqual(e.get("stroke-linecap"), "round")
            self.assertEqual(e.get("stroke-linejoin"), "round")
            self.assertEqual(e.get("stroke-opacity"), "0.9")

    def test_nothing_taken_gives_an_empty_document(self):
        _, lines = svg_polylines(path_overlay.frame_svg(
            64, 48, [([(10, 1.0, 1.0, 1)], "#123456")], 0, 6))
        self.assertEqual(lines, [])


class ParseLineTest(unittest.TestCase):
    def test_lowercases_the_colour(self):
        self.assertEqual(path_overlay.parse_line("0:#8FD6A0"), (0, "#8fd6a0"))
        self.assertEqual(path_overlay.parse_line("12:#abcdef"), (12, "#abcdef"))

    def test_refuses_malformed(self):
        for text in ("0:8fd6a0", "x:#8fd6a0", "0:#8fd6a", "0:#8fd6a00", ":#8fd6a0", "-1:#8fd6a0"):
            with self.subTest(text=text):
                with self.assertRaises(path_overlay.PathError) as caught:
                    path_overlay.parse_line(text)
                self.assertEqual(str(caught.exception), f"invalid --line '{text}'")


class MainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        root = pathlib.Path(self.dir.name)
        self.points = root / "points.txt"
        self.points.write_text("size 64 48\np 0 1 1 2 1\np 10 1 3 4 1\n")
        self.capture = root / "cap.mp4"
        self.capture.write_bytes(b"not a video")
        self.out = root / "out.mp4"

    def tearDown(self):
        self.dir.cleanup()

    def main(self, *extra, capture=None):
        argv = [str(capture or self.capture), str(self.points), str(self.out), *extra]
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            code = path_overlay.main(argv)
        return code, printed.getvalue()

    def test_missing_capture_exits_3(self):
        missing = pathlib.Path(self.dir.name) / "missing.mp4"
        code, printed = self.main("--from", "0", "--line", "1:#00ff00", capture=missing)
        self.assertEqual(code, 3)
        self.assertIn(f"path_overlay: missing {missing}", printed)

    def test_bad_line_exits_2(self):
        code, printed = self.main("--from", "0", "--line", "1:00ff00")
        self.assertEqual(code, 2)
        self.assertIn("invalid --line '1:00ff00'", printed)

    def test_width_out_of_range_exits_2(self):
        for width in ("0", "65"):
            with self.subTest(width=width):
                code, _ = self.main("--from", "0", "--line", "1:#00ff00", "--width", width)
                self.assertEqual(code, 2)

    def test_bad_command_line_exits_2(self):
        for extra in ((), ("--from", "0"), ("--line", "1:#00ff00"),
                      ("--from", "x", "--line", "1:#00ff00")):
            with self.subTest(extra=extra):
                code, _ = self.main(*extra)
                self.assertEqual(code, 2)

    def test_agent_without_points_exits_2(self):
        code, printed = self.main("--from", "0", "--line", "1:#00ff00", "--line", "7:#ff0000")
        self.assertEqual(code, 2)
        self.assertIn("no points for agent 7", printed)

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"),
                         "needs ffmpeg and ffprobe")
    def test_size_mismatch_exits_2(self):
        subprocess.run(
            ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
             "testsrc=size=320x240:rate=60:duration=0.2", "-c:v", "libx264", "-pix_fmt",
             "yuv420p", str(self.capture)],
            check=True)  # fmt: skip
        code, printed = self.main("--from", "0", "--line", "1:#00ff00")
        self.assertEqual(code, 2)
        self.assertIn("capture is 320x240 at 60/1, expected 64x48 at 60/1", printed)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
