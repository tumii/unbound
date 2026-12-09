# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Assembles an advent video from its three sections: logo, titles, ad still and fades.

Usage: python3 tools/capture/advent/assemble.py NN [--sections DIR] [--work DIR] [--out FILE]
                                                [--dry-run]

Reads SERIES_PATH (series.json next to the script; main looks the module attribute up on every
call, so a caller may point it at another file), measures the file of each of NN's feature, gameplay and
shenanigans sections (<name>.mp4, or the file series.json "sections" names for it) with ffprobe,
renders the two logo stills (the start colour and the unbound green), three title cards and the
ad still into --work, writes
--work/assembly.json (a tools/clip_edit list: logo in its start colour, logo in green joined by a
crossfade, title 1, feature, title 2, gameplay, title 3, shenanigans, ad, each later join a fade
through black) and runs tools/clip_edit/edit.py.
Defaults: --sections is <main>/generated/advent/NN, --work is <checkout>/generated/advent/NN/asm,
--out is <main>/generated/advent/final/NN.mp4; <main> is the main checkout and <checkout> the
checkout the command runs in. Every tool runs without a shell as [sys.executable, <repo>/tools/...]
with <repo> the checkout the script lies in.

Public API: SECTIONS, OUTPUT, LOGO_FROM, SERIES_PATH, SeriesError, load_series, expected_length_ms,
build_edit, main.
"""

import json
import math
import pathlib
import re
import subprocess
import sys

SECTIONS = ("feature", "gameplay", "shenanigans")
OUTPUT = {"width": 1920, "height": 1080, "fps": 60, "crf": 18}

USAGE = "usage: assemble.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]"
SERIES_PATH = pathlib.Path(__file__).resolve().parent / "series.json"
REPO = pathlib.Path(__file__).resolve().parents[3]
LOGO_FROM = ("core.effect", "core.player", "deep.effect", "deep.player", "merc.effect",
             "merc.player")
TIMING_KEYS = ("logo_ms", "logo_hold_ms", "logo_fade_ms", "title_ms", "ad_ms", "fade_ms")
VIDEO_RE = re.compile(r"[0-9]{2}")


class SeriesError(Exception):
    r"""\brief A bad series file; str() is the message printed after "assemble: "."""


def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def _check_keys(block, where, allowed):
    for key in block:
        if key not in allowed:
            raise SeriesError(f"{where}: unknown key '{key}'")
    for key in allowed:
        if key not in block:
            raise SeriesError(f"{where}: {key} is required")


def _check_sections(video, where):
    if "sections" not in video:
        return
    sections = video["sections"]
    if not isinstance(sections, dict):
        raise SeriesError(f"{where}: sections must be an object")
    where = f"{where}.sections"
    for name, file in sections.items():
        if name not in SECTIONS:
            raise SeriesError(f"{where}: unknown key '{name}'")
        if (
            not isinstance(file, str)
            or not file.endswith(".mp4")
            or "/" in file
            or "\\" in file
            or file in (".", "..")
        ):
            raise SeriesError(f"{where}: {name} must be a file name ending in .mp4")


def _check_object(value, where):
    if not isinstance(value, dict):
        raise SeriesError(f"{where}: must be an object")


def load_series(path):
    r"""\brief The series file at `path`, checked, as a dict with exactly the keys "timing",
    "ad" and "videos" of the format below.
    \detail Format: "timing" {logo_ms, logo_hold_ms, logo_fade_ms, title_ms, ad_ms, fade_ms}:
    the first five positive ints, checked in that order ("timing: <key> must be a positive
    integer"); then 0 <= fade_ms < min(logo_ms, title_ms, ad_ms) (the existing message); then
    logo_hold_ms + logo_fade_ms + fade_ms < logo_ms, else "timing: logo_hold_ms + logo_fade_ms +
    fade_ms must be below logo_ms". "ad" {heading: non-empty string; lines: a non-empty list of
    non-empty strings; signature: string, may be empty}, checked in that order with "ad: heading
    must be a non-empty string", "ad: lines must be a non-empty list of non-empty strings", "ad:
    signature must be a string"; the former keys give "ad: unknown key 'text'" / "ad: unknown key
    'tagline'". "videos": a non-empty object whose keys are two decimal digits, each {logo_from: one
    of LOGO_FROM, titles: a list of exactly 3 non-empty strings, and optionally sections: an
    object (may be empty) whose keys are
    names of SECTIONS and whose values are file names -- a non-empty string containing neither
    "/" nor "\\", ending in ".mp4"}. No other key is allowed at any level. bool is not an int.
    Raises SeriesError on the first violation in document order (timing, ad, videos in file
    order; inside a video logo_from, titles, sections), with messages "<path>: cannot read
    (<reason>)", "<path>: invalid JSON (<detail>)", "<where>: unknown key '<key>'", "<where>:
    <key> is required", "<where>: <key> must be <what>", <where> being "timing", "ad", "videos",
    "videos.<NN>" or "videos.<NN>.sections". A bad logo_from gives "videos.<NN>: logo_from must be
    one of core.effect, core.player, deep.effect, deep.player, merc.effect, merc.player"; the
    former key logo_color gives "videos.<NN>: unknown key 'logo_color'". A sections value that is
    not an object gives
    "videos.<NN>: sections must be an object"; a bad file name gives "videos.<NN>.sections:
    <name> must be a file name ending in .mp4". A bad video key gives "videos: key '<key>' must
    be two decimal digits"; an empty "videos" gives "videos: must not be empty". Title and ad
    text are not checked against the alphabet here (make_title and make_ad refuse it at render
    time)."""
    try:
        text = pathlib.Path(path).read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as error:
        raise SeriesError(f"{path}: cannot read ({error})") from error
    try:
        series = json.loads(text)
    except ValueError as error:
        raise SeriesError(f"{path}: invalid JSON ({error})") from error
    _check_object(series, str(path))
    _check_keys(series, str(path), ("timing", "ad", "videos"))

    timing = series["timing"]
    _check_object(timing, "timing")
    _check_keys(timing, "timing", TIMING_KEYS)
    for key in TIMING_KEYS[:5]:
        if not _is_int(timing[key]) or timing[key] <= 0:
            raise SeriesError(f"timing: {key} must be a positive integer")
    limit = min(timing["logo_ms"], timing["title_ms"], timing["ad_ms"])
    if not _is_int(timing["fade_ms"]) or not 0 <= timing["fade_ms"] < limit:
        raise SeriesError(
            "timing: fade_ms must be an integer from 0 to below the shortest of "
            "logo_ms, title_ms and ad_ms"
        )
    if timing["logo_hold_ms"] + timing["logo_fade_ms"] + timing["fade_ms"] >= timing["logo_ms"]:
        raise SeriesError("timing: logo_hold_ms + logo_fade_ms + fade_ms must be below logo_ms")

    ad = series["ad"]
    _check_object(ad, "ad")
    _check_keys(ad, "ad", ("heading", "lines", "signature"))
    if not isinstance(ad["heading"], str) or not ad["heading"]:
        raise SeriesError("ad: heading must be a non-empty string")
    lines = ad["lines"]
    if (not isinstance(lines, list) or not lines
            or not all(isinstance(line, str) and line for line in lines)):
        raise SeriesError("ad: lines must be a non-empty list of non-empty strings")
    if not isinstance(ad["signature"], str):
        raise SeriesError("ad: signature must be a string")

    videos = series["videos"]
    _check_object(videos, "videos")
    if not videos:
        raise SeriesError("videos: must not be empty")
    for number, video in videos.items():
        if not VIDEO_RE.fullmatch(number):
            raise SeriesError(f"videos: key '{number}' must be two decimal digits")
        where = f"videos.{number}"
        _check_object(video, where)
        _check_keys(
            {k: v for k, v in video.items() if k != "sections"}, where, ("logo_from", "titles")
        )
        logo_from = video["logo_from"]
        if not isinstance(logo_from, str) or logo_from not in LOGO_FROM:
            raise SeriesError(f"{where}: logo_from must be one of {', '.join(LOGO_FROM)}")
        titles = video["titles"]
        if (
            not isinstance(titles, list)
            or len(titles) != 3
            or not all(isinstance(t, str) and t for t in titles)
        ):
            raise SeriesError(f"{where}: titles must be a list of 3 non-empty strings")
        _check_sections(video, where)
    return series


def expected_length_ms(timing, section_ms):
    r"""\brief The finished video's timeline length in ms: logo_ms + 3 * title_ms + ad_ms +
    sum(section_ms[s] for s in SECTIONS) - 7 * fade_ms.
    The logo's colour fade overlaps inside logo_ms and does not change it.
    \pre `timing` is load_series's "timing"; section_ms holds every SECTIONS name. Pure."""
    return (
        timing["logo_ms"]
        + 3 * timing["title_ms"]
        + timing["ad_ms"]
        + sum(section_ms[s] for s in SECTIONS)
        - 7 * timing["fade_ms"]
    )


def build_edit(series, video, section_ms, section_files, assets):
    r"""\brief The clip_edit list of one video: {"output": OUTPUT, "clips": [9 clips]}.
    \pre video is a key of series["videos"]; section_ms maps every SECTIONS name to an int >
    series["timing"]["fade_ms"]; section_files maps every SECTIONS name to an absolute path
    string; assets maps "logo_from", "logo", "title_1", "title_2", "title_3", "ad" to
    absolute path strings.
    \detail Clips in order: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms};
    {"image": logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms,
    "transition": "fade"}; {"image": title_1, "duration_ms": title_ms}; {"file":
    section_files["feature"], "in_ms": 0, "out_ms":
    section_ms["feature"], "audio": true}; title_2; gameplay; title_3; shenanigans;
    {"image": ad, "duration_ms": ad_ms}. The second clip always carries its "fade" join, also when
    fade_ms is 0. The first clip has no "xfade_ms" and no "transition" key; each of the last
    seven has "xfade_ms": fade_ms and "transition": "black", except that
    with fade_ms 0 the seven carry "xfade_ms": 0 and no "transition" key (a hard join; clip_edit
    refuses a transition without a crossfade). The list
    has exactly the keys "output" (== OUTPUT) and "clips". Its clip_edit length (load_edit's
    rule) equals expected_length_ms(series["timing"], section_ms). Pure."""
    timing = series["timing"]

    def image(key, duration_ms):
        return {"image": assets[key], "duration_ms": duration_ms}

    def section(name):
        return {
            "file": section_files[name],
            "in_ms": 0,
            "out_ms": section_ms[name],
            "audio": True,
        }

    clips = [
        image("logo_from", timing["logo_hold_ms"] + timing["logo_fade_ms"]),
        image("logo", timing["logo_ms"] - timing["logo_hold_ms"]),
        image("title_1", timing["title_ms"]),
        section("feature"),
        image("title_2", timing["title_ms"]),
        section("gameplay"),
        image("title_3", timing["title_ms"]),
        section("shenanigans"),
        image("ad", timing["ad_ms"]),
    ]
    clips[1]["xfade_ms"] = timing["logo_fade_ms"]
    clips[1]["transition"] = "fade"
    for clip in clips[2:]:
        clip["xfade_ms"] = timing["fade_ms"]
        if timing["fade_ms"] > 0:
            clip["transition"] = "black"
    return {"output": dict(OUTPUT), "clips": clips}


def _git_path(args):
    result = subprocess.run(
        ["git", *args],
        cwd=pathlib.Path(__file__).resolve().parent,
        capture_output=True,
        text=True,
        check=True,
    )
    return pathlib.Path(result.stdout.strip())


def _parse_args(argv):
    video = None
    options = {"sections": None, "work": None, "out": None}
    dry_run = False
    index = 0
    while index < len(argv):
        arg = argv[index]
        if arg == "--dry-run":
            dry_run = True
        elif arg in ("--sections", "--work", "--out"):
            index += 1
            if index >= len(argv):
                return None
            options[arg[2:]] = argv[index]
        elif arg.startswith("-") or video is not None:
            return None
        else:
            video = arg
        index += 1
    if video is None:
        return None
    return video, options, dry_run


def _run_tool(name, command):
    result = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=False)
    if result.returncode != 0:
        print(f"assemble: {name} failed")
        return None
    return result.stdout


def _measure_ms(path):
    command = [
        "ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(path),
    ]
    output = _run_tool("ffprobe", command)
    if output is None:
        return None
    try:
        return math.floor(float(output.strip()) * 1000)
    except ValueError:
        print("assemble: ffprobe failed")
        return None


def main(argv):
    r"""\brief The command line; returns the exit code.
    \detail argv = [NN] [--sections DIR] [--work DIR] [--out FILE] [--dry-run]. The series is
    load_series(SERIES_PATH), the module attribute read at the call. Exit codes:
    0 done (or the dry run printed); 1 an external tool failed (ffprobe, make_logo_anim,
    make_title, make_ad, edit.py; its stderr is passed through and "assemble: <tool> failed" printed);
    2 a bad command line ("usage: assemble.py NN [--sections DIR] [--work DIR] [--out FILE]
    [--dry-run]"), a SeriesError, or NN not in videos ("assemble: no video NN in
    <series path>"); 3 one or more section files missing, one line "assemble: missing <path>"
    per missing file in SECTIONS order, nothing rendered. The usage line and every "assemble: ..."
    message, including "no video" and "missing", go to stdout; only a failed tool's own stderr goes
    to stderr. The dry run prints build_edit's list
    (json.dumps, indent 2) to stdout and writes no file. The file of section <name> is
    <sections dir>/<file>, <file> being series["videos"][NN]["sections"][<name>] when given,
    else "<name>.mp4"; the "missing" lines, the measuring and the edit list use that path.
    Renders, after the measuring and when not a dry run, in this order: logo_from.png
    via make_logo_anim as `--still <work>/logo_from.png --color <token>` (<token> being the
    video's logo_from), then logo.png via make_logo_anim as `--still <work>/logo.png` without
    `--color`, then title_1.png to title_3.png (the video's titles in order) via make_title,
    then ad.png via make_ad as [<ad.png>, "--heading", heading, then "--line", <line> per line in
    order, then "--signature", signature unless it is ""], ad.png last. --work therefore receives
    logo_from.png, logo.png, title_1.png to title_3.png, ad.png and assembly.json. Every tool
    runs through subprocess.run with an argv list and no shell, as [sys.executable,
    <repo>/tools/...]; that call is the seam a test stubs. A failed render stops the run with
    exit 1 before the next one starts."""
    parsed = _parse_args(argv)
    if parsed is None:
        print(USAGE)
        return 2
    video, options, dry_run = parsed
    try:
        series = load_series(SERIES_PATH)
    except SeriesError as error:
        print(f"assemble: {error}")
        return 2
    if video not in series["videos"]:
        print(f"assemble: no video {video} in {SERIES_PATH}")
        return 2

    main_checkout = _git_path(["rev-parse", "--path-format=absolute", "--git-common-dir"]).parent
    checkout = _git_path(["rev-parse", "--show-toplevel"])
    sections_dir = pathlib.Path(options["sections"] or main_checkout / "generated/advent" / video)
    work = pathlib.Path(options["work"] or checkout / "generated/advent" / video / "asm")
    out = pathlib.Path(options["out"] or main_checkout / "generated/advent/final" / f"{video}.mp4")

    video_sections = series["videos"][video].get("sections", {})
    files = {
        name: sections_dir.resolve() / video_sections.get(name, f"{name}.mp4") for name in SECTIONS
    }
    missing = [path for path in files.values() if not path.is_file()]
    if missing:
        for path in missing:
            print(f"assemble: missing {path}")
        return 3

    section_ms = {}
    for name in SECTIONS:
        measured = _measure_ms(files[name])
        if measured is None:
            return 1
        section_ms[name] = measured

    work = work.resolve()
    assets = {
        "logo_from": str(work / "logo_from.png"),
        "logo": str(work / "logo.png"),
        "title_1": str(work / "title_1.png"),
        "title_2": str(work / "title_2.png"),
        "title_3": str(work / "title_3.png"),
        "ad": str(work / "ad.png"),
    }
    edit = build_edit(series, video, section_ms, {k: str(v) for k, v in files.items()}, assets)
    if dry_run:
        print(json.dumps(edit, indent=2))
        return 0

    work.mkdir(parents=True, exist_ok=True)
    info = series["videos"][video]
    logo_tool = str(REPO / "tools/logo/make_logo_anim.py")
    title_tool = str(REPO / "tools/logo/make_title.py")
    py = sys.executable
    renders = [
        ("make_logo_anim",
         [py, logo_tool, "--still", assets["logo_from"], "--color", info["logo_from"]]),
        ("make_logo_anim", [py, logo_tool, "--still", assets["logo"]]),
    ]
    for index, title in enumerate(info["titles"], start=1):
        renders.append(("make_title", [py, title_tool, title, assets[f"title_{index}"]]))
    ad = series["ad"]
    ad_command = [py, str(REPO / "tools/logo/make_ad.py"), assets["ad"], "--heading", ad["heading"]]
    for line in ad["lines"]:
        ad_command += ["--line", line]
    if ad["signature"] != "":
        ad_command += ["--signature", ad["signature"]]
    renders.append(("make_ad", ad_command))
    for name, command in renders:
        if _run_tool(name, command) is None:
            return 1

    edit_path = work / "assembly.json"
    edit_path.write_text(json.dumps(edit, indent=2) + "\n", encoding="utf-8")
    out.parent.mkdir(parents=True, exist_ok=True)
    edit_command = [py, str(REPO / "tools/clip_edit/edit.py"), str(edit_path), str(out)]
    if _run_tool("edit.py", edit_command) is None:
        return 1
    print(f"assemble: wrote {out} ({expected_length_ms(series['timing'], section_ms)} ms)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
