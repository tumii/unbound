# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for edit.py against its docstrings and the validation messages of its usage contract."""

import contextlib
import io
import json
import os
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest
from unittest import mock

import edit

EXAMPLE = pathlib.Path(__file__).resolve().parent / "examples" / "demo_edit.json"


def _clip(file="a.mp4", in_ms=0, out_ms=2000, **kw):
    return {"file": file, "in_ms": in_ms, "out_ms": out_ms, **kw}


class _TmpCase(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def write(self, data, name="edit.json"):
        p = self.dir / name
        p.write_text(json.dumps(data))
        return p

    def load(self, data):
        return edit.load_edit(self.write(data))

    def error(self, data):
        with self.assertRaises(edit.EditError) as cm:
            self.load(data)
        return str(cm.exception)

    def assert_error(self, data, message):
        self.assertEqual(self.error(data), message)


class LoadEditDefaultsTest(_TmpCase):
    def test_defaults_filled_in(self):
        e = self.load({"clips": [_clip(), _clip(xfade_ms=100)],
                       "titles": [{"text": "hi", "start_ms": 0, "duration_ms": 1000}],
                       "music": {"file": "m.wav"}})
        self.assertEqual(e["output"], {"width": 1920, "height": 1080, "fps": 60, "crf": 18})
        self.assertIsNone(e["font"])
        self.assertEqual(e["clips"][0]["xfade_ms"], 0)
        self.assertIs(e["clips"][0]["audio"], True)
        t = e["titles"][0]
        self.assertEqual((t["position"], t["size"], t["fade_ms"]), ("lower_third", 64, 200))
        m = e["music"]
        self.assertEqual((m["gain_db"], m["fade_in_ms"], m["fade_out_ms"], m["game_gain_db"]),
                         (-8, 500, 1500, 0))

    def test_absent_music_is_none_and_titles_empty(self):
        e = self.load({"clips": [_clip()]})
        self.assertIsNone(e["music"])
        self.assertEqual(list(e["titles"]), [])

    def test_relative_paths_resolve_against_list_directory(self):
        sub = self.dir / "sub"
        sub.mkdir()
        p = sub / "e.json"
        p.write_text(json.dumps({"font": "f/x.ttf", "clips": [_clip("shots/a.mp4")],
                                 "music": {"file": "../m.wav"}}))
        e = edit.load_edit(p)
        for f in (e["clips"][0]["file"], e["music"]["file"], e["font"]):
            self.assertTrue(pathlib.Path(f).is_absolute(), f)
        self.assertEqual(pathlib.Path(e["clips"][0]["file"]).resolve(),
                         (sub / "shots/a.mp4").resolve())
        self.assertEqual(pathlib.Path(e["music"]["file"]).resolve(), (self.dir / "m.wav").resolve())
        self.assertEqual(pathlib.Path(e["font"]).resolve(), (sub / "f/x.ttf").resolve())

    def test_absolute_path_kept(self):
        e = self.load({"clips": [_clip("/abs/a.mp4")]})
        self.assertEqual(pathlib.Path(e["clips"][0]["file"]), pathlib.Path("/abs/a.mp4"))

    def test_touches_no_other_file(self):
        p = self.write({"clips": [_clip("nope.mp4")], "music": {"file": "nope.wav"}})
        edit.load_edit(p)
        self.assertEqual(sorted(os.listdir(self.dir)), ["edit.json"])


class LoadEditErrorsTest(_TmpCase):
    def test_out_ms_must_exceed_in_ms(self):
        self.assert_error({"clips": [_clip(), _clip(in_ms=500, out_ms=500)]},
                          "clips[1]: out_ms must exceed in_ms")

    def test_first_xfade_must_be_zero(self):
        self.assert_error({"clips": [_clip(xfade_ms=10)]}, "clips[0]: xfade_ms must be 0")

    def test_xfade_equal_to_previous_length_is_error(self):
        self.assert_error({"clips": [_clip(out_ms=1000), _clip(out_ms=3000, xfade_ms=1000)]},
                          "clips[1]: xfade_ms must be below both clip lengths")

    def test_xfade_equal_to_own_length_is_error(self):
        self.assert_error({"clips": [_clip(out_ms=3000), _clip(out_ms=1000, xfade_ms=1000)]},
                          "clips[1]: xfade_ms must be below both clip lengths")

    def test_xfade_one_below_both_lengths_is_ok(self):
        e = self.load({"clips": [_clip(out_ms=1000), _clip(out_ms=1000, xfade_ms=999)]})
        self.assertEqual(e["clips"][1]["xfade_ms"], 999)

    def test_title_ending_at_total_ok_and_one_after_error(self):
        clips = [_clip(out_ms=2000), _clip(out_ms=2000, xfade_ms=500)]  # T = 3500
        self.load({"clips": clips,
                   "titles": [{"text": "a", "start_ms": 1500, "duration_ms": 2000}]})
        self.assert_error({"clips": clips,
                           "titles": [{"text": "a", "start_ms": 1500, "duration_ms": 2001}]},
                          "titles[0]: ends after the clip (3501 > 3500)")

    def test_title_index_in_message(self):
        self.assert_error({"clips": [_clip()], "titles": [
            {"text": "a", "start_ms": 0, "duration_ms": 400},
            {"text": "b", "start_ms": 1999, "duration_ms": 2, "fade_ms": 0}]},
            "titles[1]: ends after the clip (2001 > 2000)")

    def test_fade_at_half_ok_and_one_above_error(self):
        base = {"text": "a", "start_ms": 0, "duration_ms": 1000}
        self.load({"clips": [_clip()], "titles": [{**base, "fade_ms": 500}]})
        self.assert_error({"clips": [_clip()], "titles": [{**base, "fade_ms": 501}]},
                          "titles[0]: fade_ms exceeds half the duration")

    def test_unknown_key_top_level(self):
        p = self.write({"clips": [_clip()], "bogus": 1})
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(p)
        self.assertEqual(str(cm.exception), f"{p}: unknown key 'bogus'")

    def test_unknown_key_in_output(self):
        self.assert_error({"output": {"depth": 8}, "clips": [_clip()]},
                          "output: unknown key 'depth'")

    def test_unknown_key_in_clip(self):
        self.assert_error({"clips": [_clip(), _clip(), _clip(speed=2)]},
                          "clips[2]: unknown key 'speed'")

    def test_unknown_key_in_title(self):
        self.assert_error({"clips": [_clip()], "titles": [
            {"text": "a", "start_ms": 0, "duration_ms": 100, "color": "red"}]},
            "titles[0]: unknown key 'color'")

    def test_unknown_key_in_music(self):
        self.assert_error({"clips": [_clip()], "music": {"file": "m.wav", "loop": True}},
                          "music: unknown key 'loop'")

    def test_required_keys(self):
        self.assert_error({"clips": [{"in_ms": 0, "out_ms": 10}]}, "clips[0]: needs exactly one of file, image")
        self.assert_error({"clips": [{"file": "a", "out_ms": 10}]}, "clips[0]: in_ms is required")
        self.assert_error({"clips": [{"file": "a", "in_ms": 0}]}, "clips[0]: out_ms is required")
        self.assert_error({"clips": [_clip()], "titles": [{"start_ms": 0, "duration_ms": 1}]},
                          "titles[0]: text is required")
        self.assert_error({"clips": [_clip()], "music": {}}, "music: file is required")

    def test_clips_required(self):
        p = self.write({})
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(p)
        self.assertEqual(str(cm.exception), f"{p}: clips is required")

    def test_wrong_types(self):
        title = {"text": "a", "start_ms": 0, "duration_ms": 400}
        cases = [
            ({"clips": [_clip(in_ms="0")]}, "clips[0]: in_ms must be a non-negative integer"),
            ({"clips": [_clip(in_ms=-1)]}, "clips[0]: in_ms must be a non-negative integer"),
            ({"clips": [_clip(), _clip(xfade_ms=-5)]},
             "clips[1]: xfade_ms must be a non-negative integer"),
            ({"output": {"fps": "60"}, "clips": [_clip()]}, "output: fps must be a positive integer"),
            ({"output": {"width": 0}, "clips": [_clip()]},
             "output: width must be a positive integer"),
            ({"output": {"height": -1}, "clips": [_clip()]},
             "output: height must be a positive integer"),
            ({"output": {"crf": -1}, "clips": [_clip()]},
             "output: crf must be a non-negative integer"),
            ({"clips": [_clip(file=5)]}, "clips[0]: file must be a string"),
            ({"clips": [_clip(audio="yes")]}, "clips[0]: audio must be a boolean"),
            ({"clips": [_clip()], "titles": [{**title, "start_ms": -1}]},
             "titles[0]: start_ms must be a non-negative integer"),
            ({"clips": [_clip()], "titles": [{**title, "duration_ms": 0}]},
             "titles[0]: duration_ms must be a positive integer"),
            ({"clips": [_clip()], "titles": [{**title, "size": 0}]},
             "titles[0]: size must be a positive integer"),
            ({"clips": [_clip()], "titles": [{**title, "fade_ms": -1}]},
             "titles[0]: fade_ms must be a non-negative integer"),
            ({"clips": [_clip()], "titles": [{**title, "text": ""}]},
             "titles[0]: text must be a non-empty string"),
            ({"clips": [_clip()], "music": {"file": "m", "gain_db": "x"}},
             "music: gain_db must be a number"),
            ({"clips": [_clip()], "music": {"file": "m", "game_gain_db": None}},
             "music: game_gain_db must be a number"),
            ({"clips": [_clip()], "music": {"file": "m", "fade_in_ms": -1}},
             "music: fade_in_ms must be a non-negative integer"),
            ({"clips": [_clip()], "music": {"file": "m", "fade_out_ms": 1.5}},
             "music: fade_out_ms must be a non-negative integer"),
        ]
        for data, message in cases:
            with self.subTest(message):
                self.assert_error(data, message)

    def test_gain_accepts_fractional_number(self):
        e = self.load({"clips": [_clip()], "music": {"file": "m", "gain_db": -6.5}})
        self.assertEqual(e["music"]["gain_db"], -6.5)

    def test_top_level_type_messages_use_path(self):
        cases = [
            ({"font": 3, "clips": [_clip()]}, "font must be a string"),
            ({"clips": []}, "clips must be a non-empty list"),
            ({"clips": {}}, "clips must be a non-empty list"),
            ({"clips": [_clip()], "titles": {}}, "titles must be a list"),
        ]
        for data, tail in cases:
            with self.subTest(tail):
                p = self.write(data)
                with self.assertRaises(edit.EditError) as cm:
                    edit.load_edit(p)
                self.assertEqual(str(cm.exception), f"{p}: {tail}")

    def test_block_not_an_object(self):
        self.assert_error({"output": 3, "clips": [_clip()]}, "output: must be an object")
        self.assert_error({"clips": [_clip(), 7]}, "clips[1]: must be an object")
        self.assert_error({"clips": [_clip()], "titles": ["x"]}, "titles[0]: must be an object")
        self.assert_error({"clips": [_clip()], "music": []}, "music: must be an object")
        p = self.dir / "list.json"
        p.write_text("[1]")
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(p)
        self.assertEqual(str(cm.exception), f"{p}: must be an object")

    def test_unknown_position(self):
        self.assert_error({"clips": [_clip()], "titles": [
            {"text": "a", "start_ms": 0, "duration_ms": 400, "position": "left"}]},
            "titles[0]: position must be one of center, lower_third, top")

    def test_missing_file_cannot_read(self):
        p = self.dir / "absent.json"
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(p)
        msg = str(cm.exception)
        self.assertTrue(msg.startswith(f"{p}: cannot read (") and msg.endswith(")"), msg)

    def test_directory_cannot_read(self):
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(self.dir)
        self.assertTrue(str(cm.exception).startswith(f"{self.dir}: cannot read ("))

    def test_malformed_json(self):
        p = self.dir / "bad.json"
        p.write_text('{"clips": [')
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(p)
        self.assertTrue(str(cm.exception).startswith(f"{p}: invalid JSON ("), str(cm.exception))

    def test_undecodable_bytes_are_invalid_json(self):
        p = self.dir / "bin.json"
        p.write_bytes(b"\xff\xfe\x00garbage\x80")
        with self.assertRaises(edit.EditError) as cm:
            edit.load_edit(p)
        self.assertTrue(str(cm.exception).startswith(f"{p}: invalid JSON ("), str(cm.exception))

    def test_first_violation_in_document_order(self):
        self.assert_error({"output": {"depth": 1}, "clips": [_clip(speed=1)],
                           "music": {"loop": 1}}, "output: unknown key 'depth'")
        self.assert_error({"clips": [_clip(), _clip(in_ms=5, out_ms=5)],
                           "music": {"loop": 1}}, "clips[1]: out_ms must exceed in_ms")


def _image(image="card.png", duration_ms=1000, **kw):
    return {"image": image, "duration_ms": duration_ms, **kw}


class LoadEditCardsTest(_TmpCase):
    def test_video_clip_fields(self):
        c = self.load({"clips": [_clip(in_ms=500, out_ms=2500)]})["clips"][0]
        self.assertEqual((c["kind"], c["length_ms"], c["speed_percent"], c["transition"]),
                         ("video", 2000, 100, "fade"))
        self.assertIs(c["audio"], True)

    def test_image_clip_fields(self):
        c = self.load({"clips": [_image(duration_ms=1200)]})["clips"][0]
        self.assertEqual((c["kind"], c["in_ms"], c["out_ms"], c["length_ms"], c["speed_percent"]),
                         ("image", 0, 1200, 1200, 100))
        self.assertIs(c["audio"], False)
        self.assertTrue(pathlib.Path(c["file"]).is_absolute())
        self.assertEqual(pathlib.Path(c["file"]).name, "card.png")

    def test_sped_up_clip_length_floors_and_audio_forced_false(self):
        c = self.load({"clips": [_clip(out_ms=1001, speed_percent=400, audio=True)]})["clips"][0]
        self.assertEqual(c["length_ms"], 1001 * 100 // 400)
        self.assertIs(c["audio"], False)

    def test_speed_percent_bounds(self):
        msg = "clips[0]: speed_percent must be an integer from 100 to 10000"
        self.assert_error({"clips": [_clip(speed_percent=99)]}, msg)
        self.assert_error({"clips": [_clip(speed_percent=10001)]}, msg)
        self.assert_error({"clips": [_clip(speed_percent=150.0)]}, msg)
        self.assertEqual(self.load({"clips": [_clip(speed_percent=100)]})["clips"][0]["length_ms"],
                         2000)
        self.assertEqual(self.load({"clips": [_clip(speed_percent=10000)]})["clips"][0]["length_ms"],
                         20)

    def test_sped_up_length_floors_to_zero_is_error_and_one_is_ok(self):
        self.assert_error({"clips": [_clip(out_ms=99, speed_percent=10000)]},
                          "clips[0]: shorter than 1 ms at speed_percent 10000")
        c = self.load({"clips": [_clip(out_ms=100, speed_percent=10000)]})["clips"][0]
        self.assertEqual(c["length_ms"], 1)

    def test_image_duration_bounds(self):
        self.assert_error({"clips": [_image(duration_ms=0)]},
                          "clips[0]: duration_ms must be a positive integer")
        self.assertEqual(self.load({"clips": [_image(duration_ms=1)]})["clips"][0]["length_ms"], 1)

    def test_image_duration_required(self):
        self.assert_error({"clips": [{"image": "c.png"}]}, "clips[0]: duration_ms is required")

    def test_image_must_be_string(self):
        self.assert_error({"clips": [_image(image=3)]}, "clips[0]: image must be a string")

    def test_file_and_image_together_or_neither(self):
        msg = "clips[0]: needs exactly one of file, image"
        self.assert_error({"clips": [_clip(image="c.png")]}, msg)
        self.assert_error({"clips": [{"duration_ms": 100}]}, msg)

    def test_each_forbidden_key_on_image_clip(self):
        for key, value in (("in_ms", 0), ("out_ms", 10), ("audio", True), ("speed_percent", 100)):
            with self.subTest(key):
                self.assert_error({"clips": [_image(**{key: value})]},
                                  f"clips[0]: {key} is not allowed on an image clip")

    def test_first_present_forbidden_key_is_named(self):
        self.assert_error({"clips": [_image(speed_percent=100, audio=False, out_ms=5)]},
                          "clips[0]: out_ms is not allowed on an image clip")

    def test_duration_on_video_clip(self):
        self.assert_error({"clips": [_clip(duration_ms=100)]},
                          "clips[0]: duration_ms is only for an image clip")

    def test_unknown_transition(self):
        self.assert_error({"clips": [_clip(), _clip(xfade_ms=100, transition="wipe")]},
                          "clips[1]: transition must be one of fade, black")

    def test_transition_values_accepted(self):
        e = self.load({"clips": [_clip(), _clip(xfade_ms=100, transition="black"),
                                 _clip(xfade_ms=100, transition="fade")]})
        self.assertEqual([c["transition"] for c in e["clips"][1:]], ["black", "fade"])

    def test_transition_needs_xfade(self):
        for value in ("fade", "black"):
            with self.subTest(value):
                self.assert_error({"clips": [_clip(), _clip(transition=value)]},
                                  "clips[1]: transition needs xfade_ms above 0")
        self.assert_error({"clips": [_clip(transition="black")]},
                          "clips[0]: transition needs xfade_ms above 0")

    def test_transition_on_first_clip_with_xfade_reports_xfade(self):
        self.assert_error({"clips": [_clip(xfade_ms=100, transition="black")]},
                          "clips[0]: xfade_ms must be 0")

    def test_xfade_against_image_neighbour(self):
        msg = "clips[1]: xfade_ms must be below both clip lengths"
        self.assert_error({"clips": [_image(duration_ms=500), _clip(xfade_ms=500)]}, msg)
        self.assert_error({"clips": [_clip(), _image(duration_ms=500, xfade_ms=500)]}, msg)
        self.load({"clips": [_image(duration_ms=500), _clip(xfade_ms=499)]})
        self.load({"clips": [_clip(), _image(duration_ms=500, xfade_ms=499)]})

    def test_xfade_against_sped_up_neighbour(self):
        # 2000 ms at 400 % has length_ms 500, well below its source span.
        msg = "clips[1]: xfade_ms must be below both clip lengths"
        self.assert_error({"clips": [_clip(speed_percent=400), _clip(xfade_ms=500)]}, msg)
        self.assert_error({"clips": [_clip(), _clip(speed_percent=400, xfade_ms=500)]}, msg)
        self.load({"clips": [_clip(speed_percent=400), _clip(xfade_ms=499)]})
        self.load({"clips": [_clip(), _clip(speed_percent=400, xfade_ms=499)]})

    def test_check_order_within_clip(self):
        cases = [
            (_image(speed=1, in_ms=0), "clips[0]: unknown key 'speed'"),
            ({"in_ms": 0, "speed": 1}, "clips[0]: unknown key 'speed'"),
            ({"duration_ms": 0, "in_ms": "x"}, "clips[0]: needs exactly one of file, image"),
            (_image(duration_ms=0, audio=True), "clips[0]: audio is not allowed on an image clip"),
            (_clip(file=3, in_ms=-1), "clips[0]: file must be a string"),
            (_clip(in_ms=-1, out_ms=-1), "clips[0]: in_ms must be a non-negative integer"),
            (_clip(out_ms=-1, xfade_ms=-1), "clips[0]: out_ms must be a non-negative integer"),
            (_image(duration_ms=0, xfade_ms=-1), "clips[0]: duration_ms must be a positive integer"),
            (_clip(xfade_ms=-1, transition="wipe"),
             "clips[0]: xfade_ms must be a non-negative integer"),
            (_clip(transition="wipe", audio="x"), "clips[0]: transition must be one of fade, black"),
            (_clip(audio="x", speed_percent=1), "clips[0]: audio must be a boolean"),
            (_clip(in_ms=5, out_ms=5, speed_percent=1),
             "clips[0]: speed_percent must be an integer from 100 to 10000"),
            (_clip(in_ms=5, out_ms=5, xfade_ms=10), "clips[0]: out_ms must exceed in_ms"),
            (_clip(out_ms=50, speed_percent=10000, xfade_ms=10),
             "clips[0]: shorter than 1 ms at speed_percent 10000"),
            (_clip(xfade_ms=10, transition="black"), "clips[0]: xfade_ms must be 0"),
        ]
        for clip, message in cases:
            with self.subTest(message):
                self.assert_error({"clips": [clip]}, message)

    def test_mixed_list_total_ms(self):
        e = self.load({"clips": [_clip(out_ms=3000),
                                 _image(duration_ms=1000, xfade_ms=200, transition="black"),
                                 _clip(out_ms=2000, speed_percent=400, xfade_ms=100)]})
        self.assertEqual([c["kind"] for c in e["clips"]], ["video", "image", "video"])
        self.assertEqual(edit.total_ms(e),
                         sum(c["length_ms"] for c in e["clips"])
                         - sum(c["xfade_ms"] for c in e["clips"]))


class TotalMsTest(_TmpCase):
    def test_one_clip(self):
        e = self.load({"clips": [_clip(in_ms=1000, out_ms=6000)]})
        self.assertEqual(edit.total_ms(e), 5000)

    def test_no_crossfades(self):
        e = self.load({"clips": [_clip(in_ms=1000, out_ms=6000), _clip(out_ms=4000)]})
        self.assertEqual(edit.total_ms(e), 9000)

    def test_crossfades_subtract(self):
        e = self.load({"clips": [_clip(out_ms=2000), _clip(out_ms=3000, xfade_ms=300),
                                 _clip(out_ms=1000, xfade_ms=200)]})
        self.assertEqual(edit.total_ms(e), 6000 - 500)


class TotalFramesTest(_TmpCase):
    def test_on_grid_clip_is_its_length_in_frames(self):
        e = self.load({"clips": [_clip(in_ms=1000, out_ms=2000)]})
        self.assertEqual(edit.total_frames(e), 60)

    def test_counts_source_frames_inside_the_window(self):
        e = self.load({"clips": [_clip(in_ms=5, out_ms=1003)]})
        self.assertEqual(edit.total_frames(e), 60)
        e = self.load({"clips": [_clip(in_ms=0, out_ms=1003)]})
        self.assertEqual(edit.total_frames(e), 61)

    def test_follows_output_fps(self):
        e = self.load({"output": {"fps": 30}, "clips": [_clip(in_ms=0, out_ms=1010)]})
        self.assertEqual(edit.total_frames(e), 31)

    def test_hard_cut_adds_frames(self):
        e = self.load({"clips": [_clip(in_ms=5, out_ms=1003), _clip(in_ms=0, out_ms=1003)]})
        self.assertEqual(edit.total_frames(e), 121)

    def test_crossfade_keeps_frames_before_the_offset(self):
        e = self.load({"clips": [_clip(in_ms=5, out_ms=1003),
                                 _clip(in_ms=2005, out_ms=3003, xfade_ms=300)]})
        self.assertEqual(edit.total_frames(e), 42 + 60)
        e = self.load({"clips": [_clip(in_ms=5, out_ms=1003),
                                 _clip(in_ms=2005, out_ms=3003, xfade_ms=310)]})
        self.assertEqual(edit.total_frames(e), 41 + 60)

    def test_image_rounds_to_nearest_frame(self):
        for duration, frames in ((1008, 60), (1010, 61), (1025, 62)):
            with self.subTest(duration):
                e = self.load({"clips": [_image(duration_ms=duration)]})
                self.assertEqual(edit.total_frames(e), frames)

    def test_sped_up_clip(self):
        for out_ms, speed, frames in ((1017, 300, 21), (1067, 300, 21), (1017, 250, 24)):
            with self.subTest((out_ms, speed)):
                e = self.load({"clips": [_clip(in_ms=0, out_ms=out_ms, speed_percent=speed)]})
                self.assertEqual(edit.total_frames(e), frames)

    def test_mixed_list_matches_measured_encodes(self):
        e = self.load({"clips": [_image(duration_ms=1013),
                                 _clip(in_ms=11, out_ms=1999, speed_percent=175, xfade_ms=222),
                                 _clip(in_ms=2009, out_ms=3001, xfade_ms=133, transition="black"),
                                 _image(duration_ms=777)]})
        self.assertEqual(edit.total_frames(e), 215)


def _filtergraph(argv):
    return argv[argv.index("-filter_complex") + 1]


def _inputs(argv):
    return [argv[i + 1] for i, a in enumerate(argv) if a == "-i"]


class BuildCommandTest(_TmpCase):
    def cmd(self, data, out="out.mp4"):
        return edit.build_command(self.load(data), self.dir / out, "/fonts/f.ttf")

    def test_starts_with_ffmpeg_and_ends_with_output(self):
        argv = self.cmd({"clips": [_clip()]})
        self.assertEqual(argv[0], "ffmpeg")
        self.assertEqual(argv[-2:], ["-y", str(self.dir / "out.mp4")])

    def test_input_order_clips_then_music(self):
        argv = self.cmd({"clips": [_clip("a.mp4"), _clip("b.mp4"), _clip("c.mp4")],
                         "music": {"file": "m.wav"}})
        self.assertEqual([pathlib.Path(p).name for p in _inputs(argv)],
                         ["a.mp4", "b.mp4", "c.mp4", "m.wav", "a.mp4", "b.mp4", "c.mp4"])

    def test_join_kinds_follow_xfade(self):
        g = _filtergraph(self.cmd({"clips": [_clip(), _clip(), _clip(xfade_ms=300),
                                             _clip(xfade_ms=100), _clip()]}))
        self.assertEqual(len(re.findall(r"(?<!a)xfade=", g)), 2)
        self.assertEqual(g.count("acrossfade="), 2)
        self.assertEqual(g.count("concat=n=2:v=1:a=0"), 2)
        self.assertEqual(g.count("concat=n=2:v=0:a=1"), 2)

    def test_no_xfade_without_crossfades(self):
        g = _filtergraph(self.cmd({"clips": [_clip(), _clip()]}))
        self.assertNotIn("xfade=", g)
        self.assertNotIn("acrossfade", g)

    def test_xfade_offsets_are_timeline_so_far_minus_duration(self):
        # lengths 2000, 3000, 1500; xfades 300, 200: offsets 1700 and (2000 + 3000 - 300) - 200.
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=2000), _clip(out_ms=3000, xfade_ms=300),
                                             _clip(out_ms=1500, xfade_ms=200)]}))
        found = re.findall(r"xfade=transition=fade:duration=([\d.]+):offset=([\d.]+)", g)
        self.assertEqual(found, [("0.300", "1.700"), ("0.200", "4.500")])

    def test_offset_after_hard_cut_counts_cut_clip(self):
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=2000), _clip(out_ms=1000),
                                             _clip(out_ms=1000, xfade_ms=250)]}))
        self.assertIn("duration=0.250:offset=2.750", g)

    def test_title_enable_windows(self):
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=9000)], "titles": [
            {"text": "a", "start_ms": 0, "duration_ms": 2000},
            {"text": "b", "start_ms": 6000, "duration_ms": 3000, "fade_ms": 0}]}))
        self.assertEqual(g.count("drawtext"), 2)
        self.assertIn("between(t,0.000,2.000)", g)
        self.assertIn("between(t,6.000,9.000)", g)
        self.assertLess(g.index("between(t,0.000,2.000)"), g.index("between(t,6.000,9.000)"))

    def test_fade_zero_title_has_no_alpha(self):
        title = {"text": "b", "start_ms": 0, "duration_ms": 1000}
        g = _filtergraph(self.cmd({"clips": [_clip()], "titles": [{**title, "fade_ms": 0}]}))
        self.assertNotIn("alpha=", g)
        g = _filtergraph(self.cmd({"clips": [_clip()], "titles": [{**title, "fade_ms": 100}]}))
        self.assertIn("alpha=", g)

    def test_title_textfiles_under_out_edit(self):
        g = _filtergraph(self.cmd({"clips": [_clip()], "titles": [
            {"text": "a", "start_ms": 0, "duration_ms": 400},
            {"text": "b", "start_ms": 0, "duration_ms": 400}]}))
        base = str(self.dir / "out.mp4") + ".edit/"
        self.assertIn(base + "title_0.txt", g)
        self.assertIn(base + "title_1.txt", g)
        self.assertIn("/fonts/f.ttf", g)

    def test_audio_false_uses_anullsrc(self):
        g = _filtergraph(self.cmd({"clips": [_clip(), _clip(audio=False)]}))
        self.assertEqual(g.count("anullsrc"), 1)
        self.assertIn("[2:a]", g)
        self.assertNotIn("[0:a]", g)
        self.assertNotIn("[1:a]", g)

    def test_no_anullsrc_when_all_audio(self):
        self.assertNotIn("anullsrc", _filtergraph(self.cmd({"clips": [_clip(), _clip()]})))

    def test_amix_only_with_music(self):
        self.assertNotIn("amix", _filtergraph(self.cmd({"clips": [_clip()]})))
        self.assertIn("amix", _filtergraph(self.cmd({"clips": [_clip()],
                                                     "music": {"file": "m.wav"}})))

    def test_final_labels_mapped(self):
        argv = self.cmd({"clips": [_clip()]})
        g = _filtergraph(argv)
        self.assertIn("[vout]", g)
        self.assertIn("[aout]", g)
        self.assertIn("[vout]", argv)
        self.assertIn("[aout]", argv)

    def test_equal_inputs_give_equal_argv(self):
        data = {"clips": [_clip(), _clip(xfade_ms=100, audio=False)],
                "titles": [{"text": "x", "start_ms": 0, "duration_ms": 1000}],
                "music": {"file": "m.wav"}}
        self.assertEqual(self.cmd(data), self.cmd(data))

    def test_music_fade_out_start_clamped_at_zero(self):
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=2000)],
                                   "music": {"file": "m.wav", "fade_out_ms": 3000}}))
        self.assertIn("afade=t=out:st=0.000:", g)
        self.assertNotIn("st=-", g)

    def test_music_fade_out_start_is_total_minus_fade(self):
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=2000), _clip(out_ms=2000, xfade_ms=500)],
                                   "music": {"file": "m.wav", "fade_out_ms": 1500}}))
        self.assertIn("afade=t=out:st=2.000:", g)

    def test_creates_no_file(self):
        self.cmd({"clips": [_clip()], "titles": [{"text": "x", "start_ms": 0, "duration_ms": 400}]})
        self.assertEqual(sorted(os.listdir(self.dir)), ["edit.json"])


class BuildCommandCardsTest(_TmpCase):
    def cmd(self, data, out="out.mp4"):
        return edit.build_command(self.load(data), self.dir / out, "/fonts/f.ttf")

    def test_image_input_prefix(self):
        argv = self.cmd({"output": {"fps": 30},
                         "clips": [_clip("a.mp4"), _image("card.png", duration_ms=1250)]})
        first, second = [k for k, a in enumerate(argv) if a == "-i"][:2]
        self.assertEqual(argv[second - 6:second], ["-loop", "1", "-framerate", "30", "-t", "1.250"])
        self.assertEqual(pathlib.Path(argv[second + 1]).name, "card.png")
        self.assertNotIn("-loop", argv[:first])

    def test_image_chain_has_no_trim_start(self):
        g = _filtergraph(self.cmd({"clips": [_image(duration_ms=1250)]}))
        self.assertIn("trim=duration=1.250", g)
        self.assertNotIn("trim=start", g)

    def test_speed_chain(self):
        g = _filtergraph(self.cmd({"clips": [_clip(in_ms=1000, out_ms=3001, speed_percent=400)]}))
        self.assertIn("setpts=(PTS-STARTPTS)*100/400", g)
        self.assertIn("trim=duration=0.500", g)  # (3001 - 1000) * 100 // 400 = 500

    def test_speed_100_has_no_speed_tokens(self):
        g = _filtergraph(self.cmd({"clips": [_clip(speed_percent=100)]}))
        self.assertNotIn("*100/", g)
        self.assertNotIn("trim=duration", g)

    def test_black_expr_only_on_black_joins(self):
        g = _filtergraph(self.cmd({"clips": [
            _clip(), _clip(xfade_ms=100, transition="black"), _clip(xfade_ms=100),
            _clip(xfade_ms=100, transition="fade"), _image(xfade_ms=100, transition="black")]}))
        self.assertEqual(g.count(f"xfade=transition=custom:expr='{edit.BLACK_EXPR}'"), 2)
        self.assertEqual(g.count("xfade=transition=fade:"), 2)
        self.assertNotIn("fadeblack", g)

    def test_black_offset_follows_lengths(self):
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=2000, speed_percent=200),
                                             _image(duration_ms=800, xfade_ms=300,
                                                    transition="black")]}))
        self.assertIn(f"expr='{edit.BLACK_EXPR}':duration=0.300:offset=0.700", g)

    def test_black_expr_is_symmetric_through_black(self):
        def value(p, plane, a, b):
            expr = (edit.BLACK_EXPR.replace("if(", "_if(").replace("gt(", "_gt(")
                    .replace("PLANE", str(plane)).replace("P", str(p))
                    .replace("A", str(a)).replace("B", str(b)))
            return eval(expr, {"_if": lambda c, t, f: t if c else f,
                               "_gt": lambda x, y: x > y})
        for plane, black in ((0, 16), (1, 128), (2, 128)):
            with self.subTest(plane=plane):
                self.assertAlmostEqual(value(1.0, plane, 200, 50), 200)
                self.assertAlmostEqual(value(0.0, plane, 200, 50), 50)
                self.assertAlmostEqual(value(0.5, plane, 200, 50), black)
                self.assertAlmostEqual(value(0.75, plane, 200, 200) - black,
                                       value(0.25, plane, 200, 200) - black)

    def test_anullsrc_for_image_and_speed_clips(self):
        g = _filtergraph(self.cmd({"clips": [_clip(), _image(), _clip(speed_percent=200),
                                             _clip(audio=True)]}))
        self.assertEqual(g.count("anullsrc"), 2)
        self.assertIn("[4:a]", g)
        self.assertIn("[5:a]", g)
        for k in range(4):
            self.assertNotIn(f"[{k}:a]", g)

    def test_no_audio_clips_have_no_extra_inputs(self):
        argv = self.cmd({"clips": [_image(), _clip("b.mp4", speed_percent=200),
                                   _clip("c.mp4", audio=False)],
                         "music": {"file": "m.wav"}})
        self.assertEqual([pathlib.Path(p).name for p in _inputs(argv)][1:],
                         ["b.mp4", "c.mp4", "m.wav"])
        self.assertEqual(len(_inputs(argv)), 4)

    def test_audio_clip_reads_audio_from_second_input_video_from_first(self):
        # clips 0 and 2 have audio; inputs 0..2 clips, 3 music, 4 and 5 the audio copies.
        g = _filtergraph(self.cmd({"clips": [_clip("a.mp4"), _clip("b.mp4", audio=False),
                                             _clip("c.mp4")],
                                   "music": {"file": "m.wav"}}))
        for k in range(3):
            self.assertIn(f"[{k}:v]", g)
            self.assertNotIn(f"[{k}:a]", g)
        self.assertIn("[3:a]", g)
        self.assertIn("[4:a]", g)
        self.assertIn("[5:a]", g)
        self.assertNotIn("[4:v]", g)
        self.assertNotIn("[5:v]", g)

    def test_audio_inputs_without_music_follow_clips(self):
        argv = self.cmd({"clips": [_clip("a.mp4"), _clip("b.mp4")]})
        self.assertEqual([pathlib.Path(p).name for p in _inputs(argv)],
                         ["a.mp4", "b.mp4", "a.mp4", "b.mp4"])

    def test_explicit_defaults_leave_demo_argv_unchanged(self):
        data = json.loads(EXAMPLE.read_text())
        before = self.cmd(data)
        for c in data["clips"]:
            c["speed_percent"] = 100
            if c.get("xfade_ms", 0) > 0:
                c["transition"] = "fade"
        self.assertEqual(self.cmd(data), before)


def _run_main(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = edit.main(argv)
    return code, out.getvalue(), err.getvalue()


def _ov(image="mark.png", from_ms=0, to_ms=1000, x=800, y=24, **kw):
    return {"image": image, "from_ms": from_ms, "to_ms": to_ms, "x": x, "y": y, **kw}


class LoadEditOverlaysTest(_TmpCase):
    def test_zero_one_and_two_overlays_normalised(self):
        e = self.load({"clips": [_clip(), _clip(overlays=[]),
                                 _clip(overlays=[_ov("a.png", 100, 500, 1, 2)]),
                                 _clip(overlays=[_ov("a.png"), _ov("sub/b.png", 1000, 2000, 0, 0)]),
                                 _image()]})
        clips = e["clips"]
        self.assertEqual(clips[0]["overlays"], [])
        self.assertEqual(clips[1]["overlays"], [])
        self.assertEqual(clips[2]["overlays"], [{"image": str(self.dir / "a.png"), "from_ms": 100,
                                                 "to_ms": 500, "x": 1, "y": 2}])
        self.assertEqual([o["image"] for o in clips[3]["overlays"]],
                         [str(self.dir / "a.png"), str(self.dir / "sub" / "b.png")])
        self.assertEqual(clips[3]["overlays"][1],
                         {"image": str(self.dir / "sub" / "b.png"), "from_ms": 1000,
                          "to_ms": 2000, "x": 0, "y": 0})
        self.assertEqual(clips[4]["overlays"], [])

    def test_image_path_is_absolute(self):
        e = self.load({"clips": [_clip(overlays=[_ov("m.png")])]})
        self.assertTrue(pathlib.Path(e["clips"][0]["overlays"][0]["image"]).is_absolute())

    def test_not_allowed_on_image_clip(self):
        self.assert_error({"clips": [_image(overlays=[])]},
                          "clips[0]: overlays is not allowed on an image clip")

    def test_image_clip_with_bad_overlay_reports_image_clip_first(self):
        self.assert_error({"clips": [_image(overlays=[{"bogus": 1}])]},
                          "clips[0]: overlays is not allowed on an image clip")

    def test_speed_percent_named_before_overlays_on_image_clip(self):
        self.assert_error({"clips": [_image(speed_percent=200, overlays=[])]},
                          "clips[0]: speed_percent is not allowed on an image clip")

    def test_not_a_list(self):
        for value in ({}, "a.png", 1, None):
            with self.subTest(value=value):
                self.assert_error({"clips": [_clip(overlays=value)]},
                                  "clips[0]: overlays must be a list")

    def test_element_not_an_object(self):
        for value in ([], "a.png", 3):
            with self.subTest(value=value):
                self.assert_error({"clips": [_clip(), _clip(overlays=[_ov(), value])]},
                                  "clips[1].overlays[1]: must be an object")

    def test_unknown_key(self):
        self.assert_error({"clips": [_clip(overlays=[_ov(opacity=1)])]},
                          "clips[0].overlays[0]: unknown key 'opacity'")

    def test_each_key_required(self):
        for key in ("image", "from_ms", "to_ms", "x", "y"):
            with self.subTest(key=key):
                o = _ov()
                del o[key]
                self.assert_error({"clips": [_clip(overlays=[o])]},
                                  f"clips[0].overlays[0]: {key} is required")

    def test_image_must_be_non_empty_string(self):
        for value in ("", 3, None, ["a.png"]):
            with self.subTest(value=value):
                self.assert_error({"clips": [_clip(overlays=[_ov(image=value)])]},
                                  "clips[0].overlays[0]: image must be a string")

    def test_integer_keys_refuse_negative_float_and_bool(self):
        for key in ("from_ms", "to_ms", "x", "y"):
            for value in (-1, 1.5, 100.0, True, False):
                with self.subTest(key=key, value=value):
                    self.assert_error({"clips": [_clip(overlays=[_ov(**{key: value})])]},
                                      f"clips[0].overlays[0]: {key} must be a non-negative integer")

    def test_key_order_image_from_to_x_y(self):
        self.assert_error({"clips": [_clip(overlays=[_ov(image="", from_ms=-1, to_ms=-1, x=-1, y=-1)])]},
                          "clips[0].overlays[0]: image must be a string")
        self.assert_error({"clips": [_clip(overlays=[_ov(from_ms=-1, to_ms=-1, x=-1, y=-1)])]},
                          "clips[0].overlays[0]: from_ms must be a non-negative integer")
        self.assert_error({"clips": [_clip(overlays=[_ov(to_ms=-1, x=-1, y=-1)])]},
                          "clips[0].overlays[0]: to_ms must be a non-negative integer")
        self.assert_error({"clips": [_clip(overlays=[_ov(x=-1, y=-1)])]},
                          "clips[0].overlays[0]: x must be a non-negative integer")

    def test_overlays_checked_in_order(self):
        self.assert_error({"clips": [_clip(overlays=[_ov(), _ov(x=-1), _ov(y=-1)])]},
                          "clips[0].overlays[1]: x must be a non-negative integer")

    def test_overlays_checked_after_clip_rules(self):
        self.assert_error({"clips": [_clip(), _clip(transition="black", overlays=5)]},
                          "clips[1]: transition needs xfade_ms above 0")
        self.assert_error({"clips": [_clip(in_ms=500, out_ms=500, overlays=5)]},
                          "clips[0]: out_ms must exceed in_ms")

    def test_window_bounds_accepted(self):
        e = self.load({"clips": [_clip(in_ms=1000, out_ms=3000,
                                       overlays=[_ov(from_ms=1000, to_ms=1001),
                                                 _ov(from_ms=2999, to_ms=3000),
                                                 _ov(from_ms=1000, to_ms=3000)])]})
        self.assertEqual(len(e["clips"][0]["overlays"]), 3)

    def test_window_violations(self):
        message = "clips[0].overlays[0]: needs in_ms <= from_ms < to_ms <= out_ms"
        for from_ms, to_ms in ((999, 2000), (1500, 3001), (2000, 2000), (2500, 2000)):
            with self.subTest(from_ms=from_ms, to_ms=to_ms):
                self.assert_error({"clips": [_clip(in_ms=1000, out_ms=3000,
                                                   overlays=[_ov(from_ms=from_ms, to_ms=to_ms)])]},
                                  message)

    def test_window_on_sped_clip_uses_source_clock(self):
        e = self.load({"clips": [_clip(in_ms=0, out_ms=4000, speed_percent=400,
                                       overlays=[_ov(from_ms=3000, to_ms=4000)])]})
        self.assertEqual(e["clips"][0]["overlays"][0]["to_ms"], 4000)


def _overlay_filters(graph):
    return re.findall(r"overlay=x=(\d+):y=(\d+):shortest=1:enable='gte\(t,([\d.]+)\)\*lt\(t,([\d.]+)\)'",
                      graph)


class BuildCommandOverlaysTest(_TmpCase):
    def cmd(self, data, out="out.mp4"):
        return edit.build_command(self.load(data), self.dir / out, "/fonts/f.ttf")

    def test_overlay_inputs_after_audio_inputs_in_clip_then_overlay_order(self):
        argv = self.cmd({"output": {"fps": 30},
                         "clips": [_clip("a.mp4", out_ms=2000, overlays=[_ov("o1.png"), _ov("o2.png")]),
                                   _clip("b.mp4", out_ms=1500, overlays=[_ov("o3.png")])],
                         "music": {"file": "m.wav"}})
        self.assertEqual([pathlib.Path(p).name for p in _inputs(argv)],
                         ["a.mp4", "b.mp4", "m.wav", "a.mp4", "b.mp4", "o1.png", "o2.png", "o3.png"])
        idx = [k for k, a in enumerate(argv) if a == "-i"]
        self.assertEqual(argv[idx[5] - 6:idx[5]], ["-loop", "1", "-framerate", "30", "-t", "3.000"])
        self.assertEqual(argv[idx[6] - 6:idx[6]], ["-loop", "1", "-framerate", "30", "-t", "3.000"])
        self.assertEqual(argv[idx[7] - 6:idx[7]], ["-loop", "1", "-framerate", "30", "-t", "2.500"])

    def test_overlay_input_length_follows_sped_clip_length(self):
        argv = self.cmd({"output": {"fps": 60},
                         "clips": [_clip("a.mp4", out_ms=4000, speed_percent=200,
                                         overlays=[_ov("o.png")])]})
        idx = [k for k, a in enumerate(argv) if a == "-i"][-1]
        self.assertEqual(pathlib.Path(argv[idx + 1]).name, "o.png")
        self.assertEqual(argv[idx - 6:idx], ["-loop", "1", "-framerate", "60", "-t", "3.000"])

    def test_enable_window_at_speed_100(self):
        g = _filtergraph(self.cmd({"clips": [_clip(in_ms=1000, out_ms=5000,
                                                   overlays=[_ov(from_ms=1500, to_ms=3250, x=800, y=24)])]}))
        self.assertEqual(_overlay_filters(g), [("800", "24", "0.500", "2.250")])

    def test_enable_window_at_speed_200(self):
        g = _filtergraph(self.cmd({"clips": [_clip(in_ms=1000, out_ms=5000, speed_percent=200,
                                                   overlays=[_ov(from_ms=1500, to_ms=3250, x=7, y=9)])]}))
        self.assertEqual(_overlay_filters(g), [("7", "9", "0.250", "1.125")])

    def test_overlays_chain_in_order_and_end_in_yuv420p(self):
        g = _filtergraph(self.cmd({"clips": [_clip(out_ms=4000, overlays=[
            _ov(from_ms=0, to_ms=1000, x=1), _ov(from_ms=2000, to_ms=3000, x=2)])]}))
        found = _overlay_filters(g)
        self.assertEqual([f[0] for f in found], ["1", "2"])
        last = g.rindex("overlay=x=2")
        tail = g[last:].split(";")[0]
        self.assertIn(",format=yuv420p", tail)
        self.assertTrue(tail.rstrip().endswith("[v0]"), tail)

    def test_caller_built_clip_without_overlays_key(self):
        e = self.load({"clips": [_clip(), _clip()]})
        before = edit.build_command(e, self.dir / "o.mp4", "/fonts/f.ttf")
        for c in e["clips"]:
            c.pop("overlays", None)
        self.assertEqual(edit.build_command(e, self.dir / "o.mp4", "/fonts/f.ttf"), before)
        self.assertNotIn("overlay=", _filtergraph(before))

    def test_empty_overlays_leave_argv_unchanged(self):
        data = json.loads(EXAMPLE.read_text())
        before = self.cmd(data)
        for c in data["clips"]:
            if "file" in c:
                c["overlays"] = []
        after = self.cmd(data)
        self.assertEqual(after, before)
        self.assertNotIn("overlay=", _filtergraph(after))


class MainOverlaysTest(_TmpCase):
    def test_real_run_missing_overlay_image(self):
        (self.dir / "a.mp4").write_bytes(b"")
        (self.dir / "f.ttf").write_bytes(b"")
        src = self.write({"font": "f.ttf", "clips": [_clip("a.mp4", overlays=[_ov("missing.png")])]})
        boom = mock.Mock(side_effect=AssertionError("ffmpeg must not run"))
        with mock.patch.object(subprocess, "run", boom):
            code, _, err = _run_main([str(src), str(self.dir / "o.mp4")])
        self.assertEqual(code, 2)
        self.assertIn(f"edit: missing file '{self.dir / 'missing.png'}'", err)

    def test_dry_run_does_not_check_overlay_image(self):
        src = self.write({"clips": [_clip("a.mp4", overlays=[_ov("missing.png")])]})
        code, out, _ = _run_main([str(src), str(self.dir / "o.mp4"), "--dry-run"])
        self.assertEqual(code, 0)
        self.assertIn("missing.png", out)


class MainTest(_TmpCase):
    def test_wrong_argument_count(self):
        for argv in ([], ["a.json"], ["a.json", "b.mp4", "--dry-run", "x"]):
            code, _, err = _run_main(argv)
            self.assertEqual(code, 2, argv)
            self.assertTrue(err.strip(), argv)

    def test_dry_run_creates_nothing_and_runs_nothing(self):
        src = self.write({"clips": [_clip("missing.mp4"), _clip("m2.mp4", xfade_ms=100)],
                          "titles": [{"text": "x", "start_ms": 0, "duration_ms": 1000}],
                          "music": {"file": "missing.wav"}})
        boom = mock.Mock(side_effect=AssertionError("subprocess called"))
        with tempfile.TemporaryDirectory() as outdir:
            with mock.patch.object(subprocess, "run", boom), \
                    mock.patch.object(subprocess, "Popen", boom), \
                    mock.patch.object(subprocess, "check_output", boom), \
                    mock.patch.object(subprocess, "call", boom):
                code, out, _ = _run_main([str(src), str(pathlib.Path(outdir) / "o.mp4"),
                                          "--dry-run"])
            self.assertEqual(code, 0)
            self.assertEqual(os.listdir(outdir), [])
        boom.assert_not_called()
        lines = out.splitlines()
        self.assertEqual(lines[0], "# total_ms 3900")
        self.assertEqual(lines[1], "# total_frames 234")
        self.assertEqual(lines[2], "ffmpeg")
        self.assertIn("<fc-match>", out)

    def test_bad_edit_list_exits_2_with_message(self):
        src = self.write({"clips": [_clip(xfade_ms=5)]})
        code, _, err = _run_main([str(src), str(self.dir / "o.mp4"), "--dry-run"])
        self.assertEqual(code, 2)
        self.assertIn("edit: clips[0]: xfade_ms must be 0", err)

    def test_output_path_with_quote_or_colon_refused(self):
        src = self.write({"clips": [_clip()]})
        for name in ("o'x.mp4", "o:x.mp4"):
            out = str(self.dir / name)
            code, _, err = _run_main([str(src), out, "--dry-run"])
            self.assertEqual(code, 2, name)
            self.assertIn(f"edit: output path must not contain ' or ': {out}", err)

    def test_font_path_with_colon_refused(self):
        for font in ("/f/a:b.ttf", "/f/a'b.ttf"):
            src = self.write({"font": font, "clips": [_clip()]})
            code, _, err = _run_main([str(src), str(self.dir / "o.mp4"), "--dry-run"])
            self.assertEqual(code, 2, font)
            self.assertIn(f"edit: font path must not contain ' or ': {font}", err)

    def _real_run_with_fc_match(self, stdout, returncode=0):
        """A real run whose only permitted subprocess is fc-match, faked to print `stdout`."""
        (self.dir / "a.mp4").write_bytes(b"")
        src = self.write({"clips": [_clip("a.mp4")]})

        def run(argv, *a, **kw):
            if argv[0] != "fc-match":
                raise AssertionError(f"unexpected subprocess {argv[0]}")
            if kw.get("check") and returncode != 0:
                raise subprocess.CalledProcessError(returncode, argv)
            text = kw.get("text") or kw.get("universal_newlines") or kw.get("encoding")
            out = stdout if text else stdout.encode()
            return subprocess.CompletedProcess(argv, returncode, out, out[:0])

        def check_output(argv, *a, **kw):
            if returncode != 0:
                raise subprocess.CalledProcessError(returncode, argv)
            return run(argv, *a, **kw).stdout

        with mock.patch.object(shutil, "which",
                               side_effect=lambda name, *a, **kw: f"/usr/bin/{name}"), \
                mock.patch.object(subprocess, "run", side_effect=run), \
                mock.patch.object(subprocess, "check_output", side_effect=check_output), \
                mock.patch.object(subprocess, "Popen",
                                  side_effect=AssertionError("unexpected Popen")):
            return _run_main([str(src), str(self.dir / "o.mp4")])

    def test_fc_match_font_with_colon_refused(self):
        code, _, err = self._real_run_with_fc_match("/fonts/a:b.ttf")
        self.assertEqual(code, 2)
        self.assertIn("edit: font path must not contain ' or ': /fonts/a:b.ttf", err)
        self.assertFalse((self.dir / "o.mp4").exists())

    def test_fc_match_failure_no_font(self):
        code, _, err = self._real_run_with_fc_match("", returncode=1)
        self.assertEqual(code, 2)
        self.assertIn('edit: no font found; set "font"', err)
        self.assertFalse((self.dir / "o.mp4").exists())

    def test_unreadable_edit_list_exits_2(self):
        p = self.dir / "absent.json"
        code, _, err = _run_main([str(p), str(self.dir / "o.mp4"), "--dry-run"])
        self.assertEqual(code, 2)
        self.assertIn(f"edit: {p}: cannot read (", err)

    def test_real_run_missing_input(self):
        src = self.write({"clips": [_clip("missing.mp4")]})
        boom = mock.Mock(side_effect=AssertionError("ffmpeg must not run"))
        with mock.patch.object(subprocess, "run", boom):
            code, _, err = _run_main([str(src), str(self.dir / "o.mp4")])
        self.assertEqual(code, 2)
        self.assertIn(f"edit: missing file '{self.dir / 'missing.mp4'}'", err)

    def test_real_run_missing_image(self):
        (self.dir / "a.mp4").write_bytes(b"")
        (self.dir / "f.ttf").write_bytes(b"")
        src = self.write({"font": "f.ttf", "clips": [_clip("a.mp4"), _image("missing.png")]})
        boom = mock.Mock(side_effect=AssertionError("ffmpeg must not run"))
        with mock.patch.object(subprocess, "run", boom):
            code, _, err = _run_main([str(src), str(self.dir / "o.mp4")])
        self.assertEqual(code, 2)
        self.assertIn(f"edit: missing file '{self.dir / 'missing.png'}'", err)

    def test_cards_dry_run_total_and_argv(self):
        src = self.write({"clips": [_clip(out_ms=3000),
                                    _image(duration_ms=1000, xfade_ms=200, transition="black"),
                                    _clip(out_ms=2000, speed_percent=400, xfade_ms=100)]})
        e = edit.load_edit(src)
        expected = (sum(c["length_ms"] for c in e["clips"])
                    - sum(c["xfade_ms"] for c in e["clips"]))
        code, out, _ = _run_main([str(src), str(self.dir / "o.mp4"), "--dry-run"])
        self.assertEqual(code, 0)
        self.assertEqual(out.splitlines()[0], f"# total_ms {expected}")
        self.assertIn("-loop\n1\n", out)
        self.assertIn("transition=custom", out)
        self.assertIn("setpts=(PTS-STARTPTS)*100/400", out)

    def test_example_dry_run_total(self):
        e = edit.load_edit(EXAMPLE)
        expected = sum(c["out_ms"] - c["in_ms"] - c["xfade_ms"] for c in e["clips"])
        code, out, _ = _run_main([str(EXAMPLE), str(self.dir / "out.mp4"), "--dry-run"])
        self.assertEqual(code, 0)
        self.assertEqual(out.splitlines()[0], f"# total_ms {expected}")


def _filters(graph):
    """The graph's filters in order, labels stripped."""
    return [re.sub(r"\[[^\]]*\]", "", f) for f in re.split(r"[;,]", graph)]


class CutThenCrossfadeTest(_TmpCase):
    """A hard cut (xfade_ms 0) followed later by a crossfade: the cut's video concat is re-timed."""

    def edit_list(self, fps):
        return {"output": {"fps": fps},
                "clips": [_clip("a.mp4", out_ms=1000), _clip("b.mp4", out_ms=1000),
                          _clip("c.mp4", out_ms=1000, xfade_ms=300, transition="black")]}

    def test_every_video_concat_is_followed_by_settb_of_the_fps(self):
        for fps in (60, 30):
            with self.subTest(fps=fps):
                argv = edit.build_command(self.load(self.edit_list(fps)), self.dir / "o.mp4",
                                          "/fonts/f.ttf")
                filters = _filters(_filtergraph(argv))
                concats = [k for k, f in enumerate(filters) if f.startswith("concat=")
                           and ":v=1" in f]
                self.assertTrue(concats)
                for k in concats:
                    self.assertEqual(filters[k + 1], f"settb=1/{fps}")
                xfade = next(k for k, f in enumerate(filters) if f.startswith("xfade="))
                self.assertLess(concats[0] + 1, xfade)

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"),
                         "needs ffmpeg and ffprobe")
    def test_cut_then_crossfade_encodes(self):
        for name in ("a.mp4", "b.mp4", "c.mp4"):
            subprocess.run(
                ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
                 "-f", "lavfi", "-i", "testsrc=size=320x180:rate=30:duration=1",
                 "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "1",
                 "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest",
                 str(self.dir / name)],
                check=True,
            )  # fmt: skip
        data = self.edit_list(60)
        data["output"].update({"width": 320, "height": 180})
        loaded = self.load(data)
        out = self.dir / "o.mp4"
        run = subprocess.run(edit.build_command(loaded, out, "/fonts/f.ttf"),
                             capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr[-2000:])
        probe = subprocess.run(
            ["ffprobe", "-v", "error", "-show_entries", "format=duration",
             "-of", "default=noprint_wrappers=1:nokey=1", str(out)],
            capture_output=True, text=True, check=True,
        )  # fmt: skip
        self.assertAlmostEqual(float(probe.stdout) * 1000, edit.total_ms(loaded), delta=60)


class FfmpegFailureTest(_TmpCase):
    def _run_with_ffmpeg_returncode(self, returncode):
        (self.dir / "a.mp4").write_bytes(b"")
        src = self.write({"font": "/fonts/f.ttf", "clips": [_clip("a.mp4")]})

        def run(argv, *a, **kw):
            if pathlib.Path(argv[0]).name != "ffmpeg":
                raise AssertionError(f"unexpected subprocess {argv[0]}")
            return subprocess.CompletedProcess(argv, returncode)

        with mock.patch.object(shutil, "which",
                               side_effect=lambda name, *a, **kw: f"/usr/bin/{name}"), \
                mock.patch.object(subprocess, "run", side_effect=run):
            return _run_main([str(src), str(self.dir / "o.mp4")])

    def test_nonzero_exit_reports_code_and_returns_1(self):
        code, _, err = self._run_with_ffmpeg_returncode(3)
        self.assertEqual(code, 1)
        self.assertIn("edit: ffmpeg exited with code 3", err)
        self.assertNotIn("signal", err)

    def test_killed_by_signal_reports_signal_and_returns_1(self):
        code, _, err = self._run_with_ffmpeg_returncode(-9)
        self.assertEqual(code, 1)
        self.assertIn("edit: ffmpeg killed by signal 9", err)
        self.assertNotIn("exited with code", err)

    def test_success_returns_0_without_failure_message(self):
        code, _, err = self._run_with_ffmpeg_returncode(0)
        self.assertEqual(code, 0)
        self.assertNotIn("edit: ffmpeg", err)


if __name__ == "__main__":
    unittest.main()
