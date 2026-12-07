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

import assemble
import edit

SERIES_JSON = pathlib.Path(__file__).resolve().parent / "series.json"
ASSET_NAMES = ("logo_from", "logo", "title_1", "title_2", "title_3", "ad")


def valid_series():
    return {
        "timing": {"logo_ms": 2000, "logo_hold_ms": 300, "logo_fade_ms": 1000, "title_ms": 1500,
                   "ad_ms": 2500, "fade_ms": 300},
        "ad": {"text": "coming soon", "tagline": ""},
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

    def test_eight_clips_in_documented_order_and_kind(self):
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

    def video_with_gameplay_file(self):
        """A committed video naming its gameplay file, and that file name, or skips."""
        for number, video in assemble.load_series(SERIES_JSON)["videos"].items():
            name = video.get("sections", {}).get("gameplay")
            if name and name != "gameplay.mp4":
                return number, name
        self.skipTest("no committed video names a gameplay file")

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


if __name__ == "__main__":
    unittest.main()
