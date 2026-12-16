# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests assemble.py against its docstrings: load_series, expected_length_ms, build_edit, main."""

import contextlib
import copy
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
import edit

SERIES_JSON = pathlib.Path(__file__).resolve().parent / "series.json"
ASSET_NAMES = ("logo_from", "logo", "title_1", "title_2", "title_3", "ad")


def valid_series():
    return {
        "timing": {"logo_ms": 2000, "logo_hold_ms": 300, "logo_fade_ms": 1000, "title_ms": 1500,
                   "ad_ms": 4000, "fade_ms": 300},
        "ad": {"heading": "Unbound", "lines": ["stay tuned in 2013.", "more soon."],
               "signature": "- tumi"},
        "videos": {"02": {"logo_from": "core.effect", "titles": ["a", "b", "c"]}},
    }


def make_sections(directory):
    """Writes every SECTIONS name as a 1 s lavfi colour clip with a silent audio track."""
    for name in assemble.SECTIONS:
        subprocess.run(
            ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
             "-f", "lavfi", "-i", "color=c=red:size=640x360:rate=60:duration=1",
             "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "1",
             "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest",
             os.path.join(directory, f"{name}.mp4")],
            check=True,
        )  # fmt: skip


def run_main(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = assemble.main(argv)
    # The docstring names the messages but not their stream, so both are searched.
    return code, out.getvalue(), out.getvalue() + err.getvalue()


class LoadSeriesTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def write(self, data):
        path = pathlib.Path(self.dir.name) / "series.json"
        path.write_text(data if isinstance(data, str) else json.dumps(data))
        return path

    def mutated(self, fn):
        series = valid_series()
        fn(series)
        return series

    def error(self, data):
        with self.assertRaises(assemble.SeriesError) as caught:
            assemble.load_series(self.write(data))
        return str(caught.exception)

    def test_committed_series_loads_with_exactly_the_top_level_keys(self):
        series = assemble.load_series(SERIES_JSON)
        self.assertEqual(set(series), {"timing", "ad", "videos"})
        self.assertTrue(series["videos"])

    def test_valid_series_round_trips(self):
        self.assertEqual(assemble.load_series(self.write(valid_series())), valid_series())

    def test_unknown_key_at_top_level(self):
        self.assertIn("unknown key 'extra'", self.error(self.mutated(lambda s: s.update(extra=1))))

    def test_unknown_key_in_timing(self):
        self.assertEqual(
            self.error(self.mutated(lambda s: s["timing"].update(x=1))), "timing: unknown key 'x'"
        )

    def test_unknown_key_in_ad(self):
        self.assertEqual(
            self.error(self.mutated(lambda s: s["ad"].update(x=1))), "ad: unknown key 'x'"
        )

    def test_ad_without_signature_text_is_accepted(self):
        series = self.mutated(lambda s: s["ad"].update(signature="", lines=["one"]))
        self.assertEqual(assemble.load_series(self.write(series)), series)

    def test_ad_violations_give_their_messages(self):
        heading = "ad: heading must be a non-empty string"
        lines = "ad: lines must be a non-empty list of non-empty strings"
        signature = "ad: signature must be a string"
        cases = (
            (lambda ad: ad.update(heading=""), heading),
            (lambda ad: ad.update(heading=3), heading),
            (lambda ad: ad.update(lines=[]), lines),
            (lambda ad: ad.update(lines="one"), lines),
            (lambda ad: ad.update(lines=["a", ""]), lines),
            (lambda ad: ad.update(lines=["a", 1]), lines),
            (lambda ad: ad.update(signature=None), signature),
            (lambda ad: ad.update(signature=["x"]), signature),
            (lambda ad: ad.pop("heading"), "ad: heading is required"),
            (lambda ad: ad.pop("lines"), "ad: lines is required"),
            (lambda ad: ad.pop("signature"), "ad: signature is required"),
            (lambda ad: ad.update(text="coming soon"), "ad: unknown key 'text'"),
            (lambda ad: ad.update(tagline=""), "ad: unknown key 'tagline'"),
        )
        for fn, message in cases:
            with self.subTest(message=message):
                self.assertEqual(self.error(self.mutated(lambda s: fn(s["ad"]))), message)

    def test_ad_checks_heading_then_lines_then_signature(self):
        def all_bad(ad):
            ad.update(heading="", lines=[], signature=1)

        def lines_and_signature_bad(ad):
            ad.update(lines=[], signature=1)

        self.assertEqual(
            self.error(self.mutated(lambda s: all_bad(s["ad"]))),
            "ad: heading must be a non-empty string",
        )
        self.assertEqual(
            self.error(self.mutated(lambda s: lines_and_signature_bad(s["ad"]))),
            "ad: lines must be a non-empty list of non-empty strings",
        )

    def test_bad_ad_is_reported_before_a_bad_video(self):
        def both(s):
            s["ad"]["heading"] = ""
            s["videos"]["02"]["logo_from"] = "red"

        self.assertEqual(
            self.error(self.mutated(both)), "ad: heading must be a non-empty string"
        )

    def test_ad_text_is_not_checked_against_the_alphabet(self):
        series = self.mutated(lambda s: s["ad"].update(heading="GRAB", lines=["a;b"]))
        self.assertEqual(assemble.load_series(self.write(series)), series)

    def test_unknown_key_in_a_video(self):
        self.assertEqual(
            self.error(self.mutated(lambda s: s["videos"]["02"].update(x=1))),
            "videos.02: unknown key 'x'",
        )

    def test_missing_key(self):
        self.assertEqual(
            self.error(self.mutated(lambda s: s["timing"].pop("ad_ms"))),
            "timing: ad_ms is required",
        )
        self.assertEqual(
            self.error(self.mutated(lambda s: s["videos"]["02"].pop("titles"))),
            "videos.02: titles is required",
        )

    def test_logo_ms_zero_and_negative_are_rejected(self):
        for value in (0, -1):
            with self.subTest(value=value):
                message = self.error(self.mutated(lambda s: s["timing"].update(logo_ms=value)))
                self.assertTrue(message.startswith("timing: logo_ms must be "), message)

    def test_fade_ms_at_the_shortest_still_is_rejected_one_below_accepted(self):
        def with_fade(fade):
            return self.mutated(
                lambda s: s["timing"].update(
                    logo_ms=900, logo_hold_ms=1, logo_fade_ms=1, title_ms=700, ad_ms=800,
                    fade_ms=fade,
                )
            )

        message = self.error(with_fade(700))
        self.assertTrue(message.startswith("timing: fade_ms must be "), message)
        self.assertEqual(
            assemble.load_series(self.write(with_fade(699)))["timing"]["fade_ms"], 699
        )

    def test_fade_ms_zero_accepted_negative_rejected(self):
        loaded = assemble.load_series(
            self.write(self.mutated(lambda s: s["timing"].update(fade_ms=0)))
        )
        self.assertEqual(loaded["timing"]["fade_ms"], 0)
        message = self.error(self.mutated(lambda s: s["timing"].update(fade_ms=-1)))
        self.assertTrue(message.startswith("timing: fade_ms must be "), message)

    def test_bool_is_not_an_int(self):
        message = self.error(self.mutated(lambda s: s["timing"].update(title_ms=True)))
        self.assertTrue(message.startswith("timing: title_ms must be "), message)

    def test_logo_from_must_be_a_palette_token(self):
        for token in ("CORE.effect", "#35b6a4", ""):
            with self.subTest(token=token):
                message = self.error(
                    self.mutated(lambda s: s["videos"]["02"].update(logo_from=token))
                )
                self.assertTrue(message.startswith("videos.02: logo_from must be "), message)

    def test_new_timing_keys_must_be_positive_integers(self):
        for key in ("logo_hold_ms", "logo_fade_ms"):
            for value in (0, -1, True, 1.5):
                with self.subTest(key=key, value=value):
                    message = self.error(
                        self.mutated(lambda s: s["timing"].update({key: value}))
                    )
                    self.assertEqual(message, f"timing: {key} must be a positive integer")

    def with_logo_split(self, hold, fade):
        return self.mutated(
            lambda s: s["timing"].update(logo_ms=2000, fade_ms=300, logo_hold_ms=hold,
                                         logo_fade_ms=fade)
        )  # fmt: skip

    def test_logo_hold_plus_fade_plus_fade_ms_must_stay_below_logo_ms(self):
        accepted = self.with_logo_split(699, 1000)
        self.assertEqual(assemble.load_series(self.write(accepted)), accepted)
        self.assertEqual(
            self.error(self.with_logo_split(700, 1000)),
            "timing: logo_hold_ms + logo_fade_ms + fade_ms must be below logo_ms",
        )

    def test_positive_int_rule_is_reported_before_the_sum_rule(self):
        self.assertEqual(
            self.error(self.with_logo_split(0, 5000)),
            "timing: logo_hold_ms must be a positive integer",
        )

    def test_each_palette_token_is_a_valid_logo_from(self):
        self.assertEqual(len(assemble.LOGO_FROM), 6)
        for token in assemble.LOGO_FROM:
            with self.subTest(token=token):
                series = self.mutated(lambda s: s["videos"]["02"].update(logo_from=token))
                self.assertEqual(assemble.load_series(self.write(series)), series)

    def test_bad_logo_from_names_the_allowed_tokens(self):
        expected = "videos.02: logo_from must be one of " + ", ".join(assemble.LOGO_FROM)
        for token in ("CORE.effect", "#35b6a4", "", 3):
            with self.subTest(token=token):
                message = self.error(
                    self.mutated(lambda s: s["videos"]["02"].update(logo_from=token))
                )
                self.assertEqual(message, expected)

    def test_logo_from_is_required(self):
        self.assertEqual(
            self.error(self.mutated(lambda s: s["videos"]["02"].pop("logo_from"))),
            "videos.02: logo_from is required",
        )

    def test_former_logo_color_key_is_unknown(self):
        self.assertEqual(
            self.error(self.mutated(lambda s: s["videos"]["02"].update(logo_color="#35b6a4"))),
            "videos.02: unknown key 'logo_color'",
        )

    def test_titles_must_be_exactly_three_non_empty_strings(self):
        for titles in (["a", "b"], ["a", "b", "c", "d"], ["a", "", "c"]):
            with self.subTest(titles=titles):
                message = self.error(
                    self.mutated(lambda s: s["videos"]["02"].update(titles=titles))
                )
                self.assertTrue(message.startswith("videos.02: titles must be "), message)

    def test_video_key_must_be_two_digits(self):
        for key in ("2", "002"):
            with self.subTest(key=key):

                def fn(s):
                    s["videos"] = {key: s["videos"]["02"]}

                message = self.error(self.mutated(fn))
                self.assertTrue(message.startswith("videos"), message)
                self.assertIn(key, message)

    def test_empty_videos_is_rejected(self):
        message = self.error(self.mutated(lambda s: s.update(videos={})))
        self.assertTrue(message.startswith("videos"), message)

    def test_first_violation_in_document_order_wins(self):
        def fn(s):
            s["videos"]["02"]["x"] = 1
            s["timing"]["y"] = 1

        self.assertEqual(self.error(self.mutated(fn)), "timing: unknown key 'y'")

    def with_sections(self, value):
        def fn(series):
            series["videos"]["02"]["sections"] = value

        return self.mutated(fn)

    def test_sections_is_optional_and_may_hold_none_one_or_all_section_names(self):
        for value in (None, {}, {"gameplay": "x.mp4"},
                      {name: f"{name}_alt.mp4" for name in assemble.SECTIONS}):  # fmt: skip
            with self.subTest(sections=value):
                series = valid_series() if value is None else self.with_sections(value)
                self.assertEqual(assemble.load_series(self.write(series)), series)

    def test_sections_must_be_an_object(self):
        for value in (["gameplay.mp4"], "gameplay.mp4"):
            with self.subTest(sections=value):
                self.assertEqual(
                    self.error(self.with_sections(value)), "videos.02: sections must be an object"
                )

    def test_sections_rejects_a_name_outside_sections(self):
        self.assertEqual(
            self.error(self.with_sections({"intro": "a.mp4"})),
            "videos.02.sections: unknown key 'intro'",
        )

    def test_sections_value_must_be_a_plain_mp4_file_name(self):
        for value in (3, None, ["a.mp4"], "", "a.mov", "a", "dir/a.mp4", "dir\\a.mp4"):
            with self.subTest(value=value):
                self.assertEqual(
                    self.error(self.with_sections({"gameplay": value})),
                    "videos.02.sections: gameplay must be a file name ending in .mp4",
                )

    def test_missing_titles_is_reported_before_a_bad_sections(self):
        def fn(series):
            video = series["videos"]["02"]
            del video["titles"]
            video["sections"] = {"intro": "a.mp4"}

        self.assertEqual(self.error(self.mutated(fn)), "videos.02: titles is required")

    def test_invalid_json(self):
        path = self.write("{not json")
        with self.assertRaises(assemble.SeriesError) as caught:
            assemble.load_series(path)
        self.assertTrue(str(caught.exception).startswith(f"{path}: invalid JSON ("))

    def test_missing_file(self):
        path = pathlib.Path(self.dir.name) / "absent.json"
        with self.assertRaises(assemble.SeriesError) as caught:
            assemble.load_series(path)
        self.assertTrue(str(caught.exception).startswith(f"{path}: cannot read ("))


def sections(feature, gameplay, shenanigans):
    return {"feature": feature, "gameplay": gameplay, "shenanigans": shenanigans}


class ExpectedLengthTest(unittest.TestCase):
    def test_equals_the_documented_formula(self):
        t = valid_series()["timing"]
        for s in (sections(1000, 1000, 1000), sections(8123, 12001, 4567)):
            with self.subTest(s=s):
                formula = (t["logo_ms"] + 3 * t["title_ms"] + t["ad_ms"] + sum(s.values())
                           - 7 * t["fade_ms"])  # fmt: skip
                self.assertEqual(assemble.expected_length_ms(t, s), formula)

    def test_growing_one_section_by_d_grows_the_length_by_d(self):
        t = valid_series()["timing"]
        base = sections(5000, 6000, 7000)
        for name in assemble.SECTIONS:
            with self.subTest(name=name):
                grown = dict(base, **{name: base[name] + 437})
                self.assertEqual(
                    assemble.expected_length_ms(t, grown),
                    assemble.expected_length_ms(t, base) + 437,
                )


class BuildEditTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.files = {n: str(root / f"{n}.mp4") for n in assemble.SECTIONS}
        self.assets = {n: str(root / f"{n}.png") for n in ASSET_NAMES}
        self.ms = sections(4000, 5000, 3000)

    def build(self, series=None):
        return assemble.build_edit(
            series or valid_series(), "02", self.ms, self.files, self.assets
        )

    def write_and_load(self, built):
        path = pathlib.Path(self.dir.name) / "assembly.json"
        path.write_text(json.dumps(built))
        return edit.load_edit(path)

    def test_has_exactly_output_and_clips(self):
        result = self.build()
        self.assertEqual(set(result), {"output", "clips"})
        self.assertEqual(result["output"], assemble.OUTPUT)

    def test_nine_clips_in_documented_order_and_kind(self):
        clips = self.build()["clips"]
        t = valid_series()["timing"]
        expected = [
            ("image", self.assets["logo_from"], t["logo_hold_ms"] + t["logo_fade_ms"]),
            ("image", self.assets["logo"], t["logo_ms"] - t["logo_hold_ms"]),
            ("image", self.assets["title_1"], t["title_ms"]),
            ("file", self.files["feature"], None),
            ("image", self.assets["title_2"], t["title_ms"]),
            ("file", self.files["gameplay"], None),
            ("image", self.assets["title_3"], t["title_ms"]),
            ("file", self.files["shenanigans"], None),
            ("image", self.assets["ad"], t["ad_ms"]),
        ]
        self.assertEqual(len(clips), 9)
        for clip, (kind, path, duration) in zip(clips, expected):
            self.assertEqual(clip[kind], path)
            if kind == "image":
                self.assertEqual(clip["duration_ms"], duration)
            else:
                self.assertIs(clip["audio"], True)

    def test_video_clips_span_the_whole_section(self):
        clips = self.build()["clips"]
        for index, name in ((3, "feature"), (5, "gameplay"), (7, "shenanigans")):
            self.assertEqual(clips[index]["in_ms"], 0)
            self.assertEqual(clips[index]["out_ms"], self.ms[name])

    def test_only_joins_after_the_logo_fade_through_black(self):
        clips = self.build()["clips"]
        self.assertNotIn("xfade_ms", clips[0])
        self.assertNotIn("transition", clips[0])
        for clip in clips[2:]:
            self.assertEqual(clip["xfade_ms"], valid_series()["timing"]["fade_ms"])
            self.assertEqual(clip["transition"], "black")

    def test_list_loads_in_clip_edit_with_the_expected_length(self):
        series = valid_series()
        loaded = self.write_and_load(self.build(series))
        expected = assemble.expected_length_ms(series["timing"], self.ms)
        length = sum(c["length_ms"] for c in loaded["clips"]) - sum(
            c["xfade_ms"] for c in loaded["clips"]
        )
        self.assertEqual(length, expected)
        self.assertEqual(edit.total_ms(loaded), expected)

    def test_fade_zero_gives_hard_joins_accepted_by_clip_edit(self):
        series = valid_series()
        series["timing"]["fade_ms"] = 0
        built = self.build(series)
        for clip in built["clips"][2:]:
            self.assertEqual(clip["xfade_ms"], 0)
        loaded = self.write_and_load(built)
        self.assertEqual(
            edit.total_ms(loaded), assemble.expected_length_ms(series["timing"], self.ms)
        )

    def second_series(self):
        series = valid_series()
        series["timing"].update(logo_ms=900, logo_hold_ms=100, logo_fade_ms=200, fade_ms=300)
        return series

    def test_logo_clips_follow_the_documented_split_for_two_timings(self):
        for series in (valid_series(), self.second_series()):
            t = series["timing"]
            with self.subTest(timing=t):
                clips = self.build(series)["clips"]
                self.assertEqual(len(clips), 9)
                self.assertEqual(
                    clips[0],
                    {"image": self.assets["logo_from"],
                     "duration_ms": t["logo_hold_ms"] + t["logo_fade_ms"]},
                )  # fmt: skip
                self.assertEqual(
                    clips[1],
                    {"image": self.assets["logo"], "duration_ms": t["logo_ms"] - t["logo_hold_ms"],
                     "xfade_ms": t["logo_fade_ms"], "transition": "fade"},
                )  # fmt: skip
                for clip in clips[2:]:
                    self.assertEqual(clip["xfade_ms"], t["fade_ms"])
                    self.assertEqual(clip["transition"], "black")

    def test_second_timing_loads_in_clip_edit_with_the_expected_length(self):
        series = self.second_series()
        loaded = self.write_and_load(self.build(series))
        self.assertEqual(
            edit.total_ms(loaded), assemble.expected_length_ms(series["timing"], self.ms)
        )

    def test_fade_zero_keeps_the_logo_crossfade_and_hard_joins_the_rest(self):
        series = valid_series()
        series["timing"]["fade_ms"] = 0
        clips = self.build(series)["clips"]
        self.assertEqual(clips[1]["xfade_ms"], series["timing"]["logo_fade_ms"])
        self.assertEqual(clips[1]["transition"], "fade")
        for clip in clips[2:]:
            self.assertEqual(clip["xfade_ms"], 0)
            self.assertNotIn("transition", clip)

    def test_is_pure(self):
        series = valid_series()
        before = copy.deepcopy(series)
        self.assertEqual(self.build(series), self.build(series))
        self.assertEqual(series, before)


class MainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.sections = root / "sections"
        self.work = root / "work"
        self.out = root / "final" / "out.mp4"
        self.sections.mkdir()
        self.work.mkdir()
        self.video = next(iter(assemble.load_series(SERIES_JSON)["videos"]))

    def argv(self, video=None):
        return [video or self.video, "--sections", str(self.sections), "--work", str(self.work),
                "--out", str(self.out)]  # fmt: skip

    def test_bad_command_line_exits_2_with_usage(self):
        for argv in ([], ["02", "--bogus"], ["02", "03"], ["02", "--work"]):
            with self.subTest(argv=argv):
                code, _, err = run_main(argv)
                self.assertEqual(code, 2)
                self.assertIn(
                    "usage: assemble.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]",
                    err,
                )

    def test_unknown_video_exits_2(self):
        code, _, err = run_main(self.argv("99"))
        self.assertEqual(code, 2)
        self.assertIn("assemble: no video 99 in ", err)

    def test_missing_sections_exit_3_one_line_each_in_order_nothing_written(self):
        (self.sections / "gameplay.mp4").write_bytes(b"")
        code, _, err = run_main(self.argv())
        self.assertEqual(code, 3)
        missing = [line for line in err.splitlines() if line.startswith("assemble: missing ")]
        self.assertEqual(
            missing,
            [f"assemble: missing {self.sections / 'feature.mp4'}",
             f"assemble: missing {self.sections / 'shenanigans.mp4'}"],
        )  # fmt: skip
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())

    @unittest.skipUnless(
        shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
    )
    def test_dry_run_prints_the_list_and_writes_nothing(self):
        make_sections(self.sections)
        code, out, err = run_main(self.argv() + ["--dry-run"])
        self.assertEqual(code, 0, err)
        printed = json.loads(out)
        self.assertEqual(set(printed), {"output", "clips"})
        self.assertEqual(len(printed["clips"]), 9)
        for index, name in ((3, "feature"), (5, "gameplay"), (7, "shenanigans")):
            self.assertEqual(printed["clips"][index]["file"], str(self.sections / f"{name}.mp4"))
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())

    @unittest.skipUnless(
        shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
    )
    def test_renders_logo_from_then_logo_then_titles_and_ad(self):
        make_sections(self.sections)
        real_run = subprocess.run
        tools = []

        def fake_run(command, *args, **kwargs):
            if len(command) > 1 and "/tools/" in str(command[1]):
                tools.append([str(part) for part in command])
                return subprocess.CompletedProcess(command, 0, stdout="", stderr="")
            return real_run(command, *args, **kwargs)

        with unittest.mock.patch.object(assemble.subprocess, "run", fake_run):
            code, _, err = run_main(self.argv())
        self.assertEqual(code, 0, err)
        token = assemble.load_series(SERIES_JSON)["videos"][self.video]["logo_from"]
        names = [pathlib.Path(c[1]).name for c in tools]
        self.assertEqual(names[:2], ["make_logo_anim.py", "make_logo_anim.py"])
        first, second = tools[0], tools[1]
        self.assertEqual(
            first[first.index("--still") + 1], str(self.work.resolve() / "logo_from.png")
        )
        self.assertEqual(first[first.index("--color") + 1], token)
        self.assertEqual(second[second.index("--still") + 1], str(self.work.resolve() / "logo.png"))
        self.assertNotIn("--color", second)
        self.assertEqual(names[2:6], ["make_title.py"] * 3 + ["make_ad.py"])
        self.assertIn(str(self.work.resolve() / "ad.png"), tools[5])

    def video_with_gameplay_file(self):
        """Points SERIES_PATH at a fixture whose video 02 names its gameplay file; returns both."""
        name = "gameplay_take2.mp4"
        series = valid_series()
        series["videos"]["02"]["sections"] = {"gameplay": name}
        path = pathlib.Path(self.dir.name) / "series.json"
        path.write_text(json.dumps(series), encoding="utf-8")
        patcher = unittest.mock.patch.object(assemble, "SERIES_PATH", path)
        patcher.start()
        self.addCleanup(patcher.stop)
        return "02", name

    def test_sections_file_missing_is_reported_by_its_given_name(self):
        video, name = self.video_with_gameplay_file()
        for section in ("feature.mp4", "gameplay.mp4", "shenanigans.mp4"):
            (self.sections / section).write_bytes(b"")
        code, _, err = run_main(self.argv(video))
        self.assertEqual(code, 3)
        missing = [line for line in err.splitlines() if line.startswith("assemble: missing ")]
        self.assertEqual(missing, [f"assemble: missing {self.sections / name}"])
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())

    @unittest.skipUnless(
        shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
    )
    def test_dry_run_uses_the_given_sections_file(self):
        video, name = self.video_with_gameplay_file()
        make_sections(self.sections)
        (self.sections / "gameplay.mp4").rename(self.sections / name)
        code, out, err = run_main(self.argv(video) + ["--dry-run"])
        self.assertEqual(code, 0, err)
        clips = json.loads(out)["clips"]
        self.assertEqual(clips[5]["file"], str(self.sections / name))
        for index, section in ((3, "feature"), (7, "shenanigans")):
            self.assertEqual(clips[index]["file"], str(self.sections / f"{section}.mp4"))
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())

    def rendered_tools(self, series=None):
        """Runs main with the tool seam stubbed; returns the render tools' argv after the script."""
        make_sections(self.sections)
        real_run = subprocess.run
        tools = []

        def fake_run(command, *args, **kwargs):
            if len(command) > 1 and "/tools/" in str(command[1]):
                tools.append([str(part) for part in command[1:]])
                return subprocess.CompletedProcess(command, 0, stdout="", stderr="")
            return real_run(command, *args, **kwargs)

        with contextlib.ExitStack() as stack:
            stack.enter_context(unittest.mock.patch.object(assemble.subprocess, "run", fake_run))
            if series is not None:
                stack.enter_context(
                    unittest.mock.patch.object(assemble, "load_series", return_value=series)
                )
            code, _, err = run_main(self.argv())
        self.assertEqual(code, 0, err)
        renders = ("make_logo_anim.py", "make_title.py", "make_ad.py")
        return [t for t in tools if pathlib.Path(t[0]).name in renders]

    @unittest.skipUnless(
        shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
    )
    def test_make_ad_gets_heading_lines_and_signature_last(self):
        ad = assemble.load_series(SERIES_JSON)["ad"]
        self.assertNotEqual(ad["signature"], "")
        tools = self.rendered_tools()
        self.assertEqual(pathlib.Path(tools[-1][0]).name, "make_ad.py")
        self.assertEqual(sum(pathlib.Path(t[0]).name == "make_ad.py" for t in tools), 1)
        expected = [str(self.work.resolve() / "ad.png"), "--heading", ad["heading"]]
        for line in ad["lines"]:
            expected += ["--line", line]
        expected += ["--signature", ad["signature"]]
        self.assertEqual(tools[-1][1:], expected)

    @unittest.skipUnless(
        shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
    )
    def test_make_ad_gets_no_signature_when_it_is_empty(self):
        series = assemble.load_series(SERIES_JSON)
        series["ad"] = {"heading": "unbound", "lines": ["stay tuned."], "signature": ""}
        tools = self.rendered_tools(series)
        self.assertEqual(pathlib.Path(tools[-1][0]).name, "make_ad.py")
        self.assertEqual(
            tools[-1][1:],
            [str(self.work.resolve() / "ad.png"), "--heading", "unbound", "--line", "stay tuned."],
        )


def message_series(lines=("come play with us", "21:00"), ms=1000):
    series = valid_series()
    series["videos"]["11"] = {"logo_from": "merc.effect",
                              "message": {"lines": list(lines), "ms": ms}}
    return series


class MessageSeriesTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def load(self, series):
        path = pathlib.Path(self.dir.name) / "series.json"
        path.write_text(json.dumps(series))
        return assemble.load_series(path)

    def error(self, series):
        with self.assertRaises(assemble.SeriesError) as caught:
            self.load(series)
        return str(caught.exception)

    def test_a_message_video_loads(self):
        self.assertEqual(self.load(message_series()), message_series())

    def test_one_and_four_lines_load(self):
        for lines in (["a"], ["a", "b", "c", "d"]):
            with self.subTest(lines=lines):
                self.load(message_series(lines))

    def test_message_text_is_not_checked_against_the_alphabet(self):
        self.load(message_series(["Grab, all"]))

    def test_titles_or_sections_beside_message_are_unknown(self):
        for key, value in (("titles", ["a", "b", "c"]), ("sections", {})):
            with self.subTest(key=key):
                series = message_series()
                series["videos"]["11"][key] = value
                self.assertEqual(self.error(series), f"videos.11: unknown key '{key}'")

    def test_lines_must_be_1_to_4_non_empty_strings(self):
        want = "videos.11.message: lines must be a list of 1 to 4 non-empty strings"
        for lines in ([], ["a"] * 5, ["a", ""], ["a", 3], "abc"):
            with self.subTest(lines=lines):
                series = message_series()
                series["videos"]["11"]["message"]["lines"] = lines
                self.assertEqual(self.error(series), want)

    def test_ms_must_be_an_int_above_fade_ms(self):
        fade = valid_series()["timing"]["fade_ms"]
        want = "videos.11.message: ms must be an integer above fade_ms"
        for ms in (fade, 0, -1, True, float(fade + 100), "1000"):
            with self.subTest(ms=ms):
                self.assertEqual(self.error(message_series(ms=ms)), want)
        self.load(message_series(ms=fade + 1))

    def test_unknown_and_missing_message_keys(self):
        series = message_series()
        series["videos"]["11"]["message"]["extra"] = 1
        self.assertEqual(self.error(series), "videos.11.message: unknown key 'extra'")
        for key in ("lines", "ms"):
            with self.subTest(key=key):
                series = message_series()
                del series["videos"]["11"]["message"][key]
                self.assertEqual(self.error(series), f"videos.11.message: {key} is required")

    def test_message_keys_are_checked_before_lines_and_ms(self):
        series = message_series(lines=[], ms=0)
        series["videos"]["11"]["message"]["extra"] = 1
        self.assertEqual(self.error(series), "videos.11.message: unknown key 'extra'")

    def test_neither_titles_nor_message_requires_titles(self):
        series = valid_series()
        series["videos"]["11"] = {"logo_from": "merc.effect"}
        self.assertEqual(self.error(series), "videos.11: titles is required")

    def test_committed_series_holds_a_valid_message_video(self):
        series = assemble.load_series(SERIES_JSON)
        self.assertTrue(any("message" in v for v in series["videos"].values()))


class BuildMessageEditTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.message = str(root / "message.mp4")
        self.assets = {n: str(root / f"{n}.png") for n in ("logo_from", "logo", "ad")}

    def build(self, series):
        return assemble.build_message_edit(series, "11", self.message, self.assets)

    def test_four_clips_in_documented_order(self):
        series = message_series(ms=1500)
        t = series["timing"]
        built = self.build(series)
        self.assertEqual(set(built), {"output", "clips"})
        self.assertEqual(built["output"], assemble.OUTPUT)
        clips = built["clips"]
        self.assertEqual(len(clips), 4)
        self.assertEqual(clips[0], {"image": self.assets["logo_from"],
                                    "duration_ms": t["logo_hold_ms"] + t["logo_fade_ms"]})
        self.assertEqual(clips[1], {"image": self.assets["logo"],
                                    "duration_ms": t["logo_ms"] - t["logo_hold_ms"],
                                    "xfade_ms": t["logo_fade_ms"], "transition": "fade"})
        self.assertEqual(clips[2], {"file": self.message, "in_ms": 0, "out_ms": 1500,
                                    "audio": False, "xfade_ms": t["fade_ms"],
                                    "transition": "black"})
        self.assertEqual(clips[3], {"image": self.assets["ad"], "duration_ms": t["ad_ms"],
                                    "xfade_ms": t["fade_ms"], "transition": "black"})

    def test_fade_zero_drops_the_transition_on_the_last_two(self):
        series = message_series()
        series["timing"]["fade_ms"] = 0
        clips = self.build(series)["clips"]
        for clip in clips[2:]:
            self.assertEqual(clip["xfade_ms"], 0)
            self.assertNotIn("transition", clip)
        self.assertEqual(clips[1]["transition"], "fade")

    def test_loads_in_clip_edit_with_the_message_length(self):
        for fade in (300, 0):
            with self.subTest(fade=fade):
                series = message_series(ms=1500)
                series["timing"]["fade_ms"] = fade
                path = pathlib.Path(self.dir.name) / "assembly.json"
                path.write_text(json.dumps(self.build(series)))
                loaded = edit.load_edit(path)
                expected = assemble.message_length_ms(series["timing"], 1500)
                self.assertEqual(edit.total_ms(loaded), expected)

    def test_length_formula(self):
        t = valid_series()["timing"]
        self.assertEqual(assemble.message_length_ms(t, 1000),
                         t["logo_ms"] + 1000 + t["ad_ms"] - 2 * t["fade_ms"])
        self.assertEqual(assemble.message_length_ms(t, 1500) - assemble.message_length_ms(t, 1000),
                         500)


class MessageMainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.work, self.out = root / "work", root / "final" / "out.mp4"
        self.empty_sections = root / "sections"
        self.empty_sections.mkdir()
        self.work.mkdir()
        self.series = message_series(("come play with us", "21:00"), 1000)
        path = root / "series.json"
        path.write_text(json.dumps(self.series))
        patcher = unittest.mock.patch.object(assemble, "SERIES_PATH", path)
        patcher.start()
        self.addCleanup(patcher.stop)

    def argv(self):
        return ["11", "--sections", str(self.empty_sections), "--work", str(self.work),
                "--out", str(self.out)]  # fmt: skip

    def run_stubbed(self, argv, fail=None):
        calls = []

        def fake_run(command, *args, **kwargs):
            calls.append([str(part) for part in command])
            name = pathlib.Path(str(command[1])).name if len(command) > 1 else ""
            code = 1 if name == fail else 0
            return subprocess.CompletedProcess(command, code, stdout="", stderr="")

        with unittest.mock.patch.object(assemble.subprocess, "run", fake_run):
            code, out, err = run_main(argv)
        return code, out, err, calls

    def test_renders_logos_then_message_then_ad(self):
        code, out, err, calls = self.run_stubbed(self.argv())
        self.assertEqual(code, 0, err)
        self.assertFalse(any("ffprobe" in pathlib.Path(c[0]).name for c in calls), calls)
        tools = [c[1:] for c in calls if len(c) > 1 and "/tools/" in c[1]]
        names = [pathlib.Path(c[0]).name for c in tools]
        renders = [n for n in names if n != "edit.py"]
        self.assertEqual(renders, ["make_logo_anim.py", "make_logo_anim.py", "make_message.py",
                                   "make_ad.py"])
        work = self.work.resolve()
        message = tools[names.index("make_message.py")]
        self.assertEqual(message[1:], [str(work / "message.mp4"),
                                       "--line", "come play with us", "--line", "21:00",
                                       "--duration-ms", "1000",
                                       "--fps", str(assemble.OUTPUT["fps"])])
        first, second = tools[0], tools[1]
        self.assertEqual(first[first.index("--still") + 1], str(work / "logo_from.png"))
        self.assertEqual(first[first.index("--color") + 1], "merc.effect")
        self.assertEqual(second[second.index("--still") + 1], str(work / "logo.png"))
        self.assertNotIn("--color", second)
        self.assertEqual(tools[names.index("make_ad.py")][1], str(work / "ad.png"))
        length = assemble.message_length_ms(self.series["timing"], 1000)
        self.assertIn(f"assemble: wrote {self.out} ({length} ms)", out)

    def test_empty_sections_dir_is_ignored(self):
        code, out, err, _ = self.run_stubbed(self.argv())
        self.assertNotEqual(code, 3)
        self.assertNotIn("assemble: missing", out)

    def test_dry_run_prints_the_message_edit_and_writes_nothing(self):
        code, out, err, calls = self.run_stubbed(self.argv() + ["--dry-run"])
        self.assertEqual(code, 0, err)
        printed = json.loads(out)
        self.assertEqual(len(printed["clips"]), 4)
        self.assertEqual(printed["clips"][2]["out_ms"], 1000)
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())
        self.assertFalse(any(len(c) > 1 and "/tools/" in c[1] for c in calls), calls)

    def test_failed_make_message_stops_with_exit_1(self):
        code, out, err, calls = self.run_stubbed(self.argv(), fail="make_message.py")
        self.assertEqual(code, 1)
        self.assertIn("assemble: make_message failed", out)
        names = [pathlib.Path(c[1]).name for c in calls if len(c) > 1]
        self.assertNotIn("make_ad.py", names)
        self.assertFalse(self.out.exists())


def reel_series(reel=None, **extra):
    series = valid_series()
    if reel is None:
        reel = [{"message": {"lines": ["thanks"], "ms": 2500}}, "gameplay.mp4", {"title": "fun"},
                "gameplay.mp4"]  # fmt: skip
    series["videos"]["15"] = {"logo_from": "core.player", "reel": reel, **extra}
    return series


ITEM_MESSAGE = "videos.15.reel.{}: must be a file name ending in .mp4, a title or a message"
NEEDS_FFMPEG = unittest.skipUnless(
    shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg and ffprobe"
)


def make_clip(path):
    """Writes a 1 s lavfi colour clip with a silent audio track to `path`."""
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", "color=c=red:size=640x360:rate=60:duration=1",
         "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "1",
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", str(path)],
        check=True,
    )  # fmt: skip


class ReelSeriesTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def load(self, series):
        path = pathlib.Path(self.dir.name) / "series.json"
        path.write_text(json.dumps(series))
        return assemble.load_series(path)

    def error(self, series):
        with self.assertRaises(assemble.SeriesError) as caught:
            self.load(series)
        return str(caught.exception)

    def test_reels_of_one_file_and_of_four_mixed_items_load(self):
        for reel in (["a.mp4"], None):
            with self.subTest(reel=reel):
                series = reel_series(reel)
                self.assertEqual(self.load(series), series)

    def test_reel_must_be_a_non_empty_list(self):
        for reel in ([], "a.mp4"):
            with self.subTest(reel=reel):
                self.assertEqual(self.error(reel_series(reel)),
                                 "videos.15: reel must be a non-empty list")

    def test_items_that_are_no_file_title_or_message_are_refused(self):
        bad = ("a/b.mp4", "x.mov", "", 3, {}, {"file": "a.mp4"},
               {"title": "a", "message": {"lines": ["a"], "ms": 1000}})
        for item in bad:
            with self.subTest(item=item):
                self.assertEqual(self.error(reel_series([item])), ITEM_MESSAGE.format(1))

    def test_error_in_the_second_item_is_numbered_2(self):
        self.assertEqual(self.error(reel_series(["a.mp4", "x.mov"])), ITEM_MESSAGE.format(2))
        self.assertEqual(self.error(reel_series(["a.mp4", {"title": ""}])),
                         "videos.15.reel.2: title must be a non-empty string")

    def test_title_must_be_a_non_empty_string(self):
        for title in ("", 3):
            with self.subTest(title=title):
                self.assertEqual(self.error(reel_series([{"title": title}])),
                                 "videos.15.reel.1: title must be a non-empty string")

    def test_bad_message_items_give_the_message_errors_under_the_item(self):
        fade = valid_series()["timing"]["fade_ms"]
        cases = (
            ({"lines": ["a"] * 5, "ms": 1000},
             "videos.15.reel.1.message: lines must be a list of 1 to 4 non-empty strings"),
            ({"lines": ["a"], "ms": fade},
             "videos.15.reel.1.message: ms must be an integer above fade_ms"),
        )  # fmt: skip
        for message, want in cases:
            with self.subTest(message=message):
                self.assertEqual(self.error(reel_series([{"message": message}])), want)

    def test_titles_or_sections_beside_reel_are_unknown(self):
        for key, value in (("titles", ["a", "b", "c"]), ("sections", {})):
            with self.subTest(key=key):
                self.assertEqual(self.error(reel_series(["a.mp4"], **{key: value})),
                                 f"videos.15: unknown key '{key}'")

    def test_message_beside_reel_makes_reel_unknown(self):
        series = reel_series(["a.mp4"], message={"lines": ["a"], "ms": 1000})
        self.assertEqual(self.error(series), "videos.15: unknown key 'reel'")

    def test_logo_from_is_checked_before_reel(self):
        series = reel_series([])
        series["videos"]["15"]["logo_from"] = "nope"
        self.assertEqual(
            self.error(series),
            "videos.15: logo_from must be one of core.effect, core.player, deep.effect, "
            "deep.player, merc.effect, merc.player",
        )


class ReelLengthTest(unittest.TestCase):
    def test_one_item_subtracts_two_fades(self):
        t = valid_series()["timing"]
        self.assertEqual(assemble.reel_length_ms(t, [1000]),
                         t["logo_ms"] + 1000 + t["ad_ms"] - 2 * t["fade_ms"])

    def test_three_items_subtract_four_fades(self):
        t = valid_series()["timing"]
        self.assertEqual(assemble.reel_length_ms(t, [1000, 2000, 1500]),
                         t["logo_ms"] + 4500 + t["ad_ms"] - 4 * t["fade_ms"])


class BuildReelEditTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.root = pathlib.Path(self.dir.name)
        self.assets = {n: str(self.root / f"{n}.png") for n in ("logo_from", "logo", "ad")}
        self.file = str(self.root / "gameplay.mp4")

    def cases(self):
        """(series, item_ms, item_paths, expected item clips) for n = 1 and n = 3."""
        t = valid_series()["timing"]
        one = (reel_series(["gameplay.mp4"]), [4000], [self.file],
               [{"file": self.file, "in_ms": 0, "out_ms": 4000, "audio": True}])
        message, title = str(self.root / "reel_1.mp4"), str(self.root / "reel_3.png")
        three = (
            reel_series([{"message": {"lines": ["a"], "ms": 2500}}, "gameplay.mp4",
                         {"title": "fun"}]),
            [2500, 4000, t["title_ms"]], [message, self.file, title],
            [{"file": message, "in_ms": 0, "out_ms": 2500, "audio": False},
             {"file": self.file, "in_ms": 0, "out_ms": 4000, "audio": True},
             {"image": title, "duration_ms": t["title_ms"]}],
        )  # fmt: skip
        return (one, three)

    def build(self, series, item_ms, item_paths):
        return assemble.build_reel_edit(series, "15", item_ms, item_paths, self.assets)

    def test_n_plus_three_clips_in_documented_order_and_shape(self):
        for series, item_ms, item_paths, items in self.cases():
            t = series["timing"]
            with self.subTest(n=len(items)):
                built = self.build(series, item_ms, item_paths)
                self.assertEqual(set(built), {"output", "clips"})
                self.assertEqual(built["output"], assemble.OUTPUT)
                clips = built["clips"]
                self.assertEqual(len(clips), len(items) + 3)
                self.assertEqual(clips[0], {"image": self.assets["logo_from"],
                                            "duration_ms": t["logo_hold_ms"] + t["logo_fade_ms"]})
                self.assertEqual(clips[1], {"image": self.assets["logo"],
                                            "duration_ms": t["logo_ms"] - t["logo_hold_ms"],
                                            "xfade_ms": t["logo_fade_ms"], "transition": "fade"})
                join = {"xfade_ms": t["fade_ms"], "transition": "black"}
                for clip, item in zip(clips[2:-1], items):
                    self.assertEqual(clip, {**item, **join})
                self.assertEqual(clips[-1], {"image": self.assets["ad"],
                                             "duration_ms": t["ad_ms"], **join})

    def test_fade_zero_gives_hard_joins_after_the_logo(self):
        for series, item_ms, item_paths, _ in self.cases():
            series["timing"]["fade_ms"] = 0
            with self.subTest(n=len(item_ms)):
                clips = self.build(series, item_ms, item_paths)["clips"]
                self.assertEqual(clips[1]["transition"], "fade")
                for clip in clips[2:]:
                    self.assertEqual(clip["xfade_ms"], 0)
                    self.assertNotIn("transition", clip)

    def test_loads_in_clip_edit_with_the_reel_length(self):
        for fade in (300, 0):
            for series, item_ms, item_paths, _ in self.cases():
                series["timing"]["fade_ms"] = fade
                with self.subTest(fade=fade, n=len(item_ms)):
                    path = self.root / "assembly.json"
                    path.write_text(json.dumps(self.build(series, item_ms, item_paths)))
                    loaded = edit.load_edit(path)
                    self.assertEqual(edit.total_ms(loaded),
                                     assemble.reel_length_ms(series["timing"], item_ms))

    def test_is_pure(self):
        series, item_ms, item_paths, _ = self.cases()[1]
        before = copy.deepcopy((series, item_ms, item_paths, self.assets))
        first = self.build(series, item_ms, item_paths)
        self.assertEqual(self.build(series, item_ms, item_paths), first)
        self.assertEqual((series, item_ms, item_paths, self.assets), before)


class ReelMainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.work, self.out = root / "work", root / "final" / "out.mp4"
        self.sections = root / "sections"
        self.sections.mkdir()
        self.work.mkdir()
        self.path = root / "series.json"
        self.use(reel_series([{"message": {"lines": ["thanks", "guys!"], "ms": 2500}},
                              "gameplay.mp4", {"title": "fun"}]))
        patcher = unittest.mock.patch.object(assemble, "SERIES_PATH", self.path)
        patcher.start()
        self.addCleanup(patcher.stop)

    def use(self, series):
        self.series = series
        self.path.write_text(json.dumps(series))

    def argv(self):
        return ["15", "--sections", str(self.sections), "--work", str(self.work),
                "--out", str(self.out)]  # fmt: skip

    def run_stubbed(self, argv):
        """Runs main with every tools/ call stubbed; ffprobe and anything else run for real."""
        calls, real_run = [], subprocess.run

        def fake_run(command, *args, **kwargs):
            calls.append([str(part) for part in command])
            if len(command) > 1 and "/tools/" in str(command[1]):
                return subprocess.CompletedProcess(command, 0, stdout="", stderr="")
            return real_run(command, *args, **kwargs)

        with unittest.mock.patch.object(assemble.subprocess, "run", fake_run):
            code, out, err = run_main(argv)
        return code, out, err, calls

    def test_missing_files_exit_3_one_line_each_in_list_order_nothing_rendered(self):
        self.use(reel_series(["zeta.mp4", {"title": "fun"}, "alpha.mp4"]))
        code, out, _, calls = self.run_stubbed(self.argv())
        self.assertEqual(code, 3)
        missing = [line for line in out.splitlines() if line.startswith("assemble: missing")]
        self.assertEqual(missing, [f"assemble: missing {self.sections / 'zeta.mp4'}",
                                   f"assemble: missing {self.sections / 'alpha.mp4'}"])
        self.assertFalse(any(len(c) > 1 and "/tools/" in c[1] for c in calls), calls)
        self.assertFalse(self.out.exists())

    @NEEDS_FFMPEG
    def test_renders_logos_then_items_in_list_order_then_ad(self):
        make_clip(self.sections / "gameplay.mp4")
        code, out, err, calls = self.run_stubbed(self.argv())
        self.assertEqual(code, 0, out + err)
        tools = [c[1:] for c in calls if len(c) > 1 and "/tools/" in c[1]]
        names = [pathlib.Path(c[0]).name for c in tools]
        renders = [(n, t) for n, t in zip(names, tools) if n != "edit.py"]
        self.assertEqual([n for n, _ in renders],
                         ["make_logo_anim.py", "make_logo_anim.py", "make_message.py",
                          "make_title.py", "make_ad.py"])  # fmt: skip
        work = self.work.resolve()
        first, second = renders[0][1], renders[1][1]
        self.assertEqual(first[first.index("--still") + 1], str(work / "logo_from.png"))
        self.assertEqual(first[first.index("--color") + 1], "core.player")
        self.assertEqual(second[second.index("--still") + 1], str(work / "logo.png"))
        self.assertNotIn("--color", second)
        self.assertEqual(renders[2][1][1:], [str(work / "reel_1.mp4"),
                                             "--line", "thanks", "--line", "guys!",
                                             "--duration-ms", "2500",
                                             "--fps", str(assemble.OUTPUT["fps"])])
        self.assertEqual(renders[3][1][1:], ["fun", str(work / "reel_3.png")])
        self.assertEqual(renders[4][1][1], str(work / "ad.png"))
        self.assertIn(f"assemble: wrote {self.out} (", out)

    @NEEDS_FFMPEG
    def test_dry_run_prints_the_reel_edit_and_renders_nothing(self):
        make_clip(self.sections / "gameplay.mp4")
        code, out, err, calls = self.run_stubbed(self.argv() + ["--dry-run"])
        self.assertEqual(code, 0, out + err)
        clips = json.loads(out)["clips"]
        self.assertEqual(len(clips), 6)
        self.assertEqual(clips[2]["out_ms"], 2500)
        self.assertIs(clips[2]["audio"], False)
        self.assertEqual(clips[3]["file"], str(self.sections / "gameplay.mp4"))
        self.assertEqual(clips[4]["duration_ms"], self.series["timing"]["title_ms"])
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())
        self.assertFalse(any(len(c) > 1 and "/tools/" in c[1] for c in calls), calls)


if __name__ == "__main__":
    unittest.main()
