# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Assembles an advent video from its three sections (logo, titles, ad still and fades) or, for a
message video, from a logo, a message clip and the ad still, or, for a reel video, from a logo, an
ordered list of footage files, title cards and message cards, and the ad still.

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

A message video (series.json "message" instead of "titles") has no section files: --sections is
ignored, make_message.py renders its message clip and the edit is logo_from, logo, message, ad.

A reel video (series.json "reel" instead of "titles") lists items, each a footage file in --sections,
a title card (make_title.py) or a message card (make_message.py); the edit is logo_from, logo, the
items in list order, ad.

Public API: SECTIONS, OUTPUT, LOGO_FROM, SERIES_PATH, SeriesError, load_series, expected_length_ms,
build_edit, message_length_ms, build_message_edit, reel_length_ms, build_reel_edit, main.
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
MESSAGE_MAX_LINES = 4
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


def _is_file_name(file):
    return (
        isinstance(file, str)
        and file.endswith(".mp4")
        and "/" not in file
        and "\\" not in file
        and file not in (".", "..")
    )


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
        if not _is_file_name(file):
            raise SeriesError(f"{where}: {name} must be a file name ending in .mp4")


def _check_object(value, where):
    if not isinstance(value, dict):
        raise SeriesError(f"{where}: must be an object")


def _check_message(message, where, fade_ms):
    _check_object(message, where)
    _check_keys(message, where, ("lines", "ms"))
    lines = message["lines"]
    if (not isinstance(lines, list) or not 1 <= len(lines) <= MESSAGE_MAX_LINES
            or not all(isinstance(line, str) and line for line in lines)):
        raise SeriesError(f"{where}: lines must be a list of 1 to {MESSAGE_MAX_LINES} "
                          "non-empty strings")
    if not _is_int(message["ms"]) or message["ms"] <= fade_ms:
        raise SeriesError(f"{where}: ms must be an integer above fade_ms")


def _check_reel(reel, where, fade_ms):
    if not isinstance(reel, list) or not reel:
        raise SeriesError(f"{where}: reel must be a non-empty list")
    for index, item in enumerate(reel, start=1):
        item_where = f"{where}.reel.{index}"
        bad = SeriesError(
            f"{item_where}: must be a file name ending in .mp4, a title or a message"
        )
        if isinstance(item, str):
            if not _is_file_name(item):
                raise bad
        elif isinstance(item, dict) and list(item) == ["title"]:
            if not isinstance(item["title"], str) or not item["title"]:
                raise SeriesError(f"{item_where}: title must be a non-empty string")
        elif isinstance(item, dict) and list(item) == ["message"]:
            _check_message(item["message"], f"{item_where}.message", fade_ms)
        else:
            raise bad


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
    time).
    A video is either a titles video (above) or a message video {logo_from, message}: an entry
    holding "message" allows no other key but logo_from ("videos.<NN>: unknown key 'titles'" /
    "'sections'"). "message" is an object with exactly the keys "lines" and "ms": lines a list
    of 1 to 4 non-empty strings, else "videos.<NN>.message: lines must be a list of 1 to 4
    non-empty strings"; ms an int above timing.fade_ms, else "videos.<NN>.message: ms must be an
    integer above fade_ms"; unknown or missing keys give the existing "<where>: unknown key" /
    "<where>: <key> is required" with where "videos.<NN>.message", checked before lines and ms.
    An entry with neither titles nor message gives "videos.<NN>: titles is required". Message
    text is not checked against the alphabet here (make_message refuses it at render time).
    A video holding "reel" (and no "message") is a reel video {logo_from, reel}: no other key is
    allowed ("videos.<NN>: unknown key 'titles'" / "'sections'" / ...), and an entry holding both
    "message" and "reel" gives "videos.<NN>: unknown key 'reel'". The classification order is
    message, then reel, then titles. logo_from is checked before reel. "reel" is a non-empty
    list, else "videos.<NN>: reel must be a non-empty list". Each item, in list order with <i> its
    1-based position, is a file name (a string ending in ".mp4" without "/" or "\\", not "." or
    ".."), {"title": a non-empty string} or {"message": {lines, ms}}. A string that is no file
    name, and any other value (another type, {}, other keys, both keys), gives "videos.<NN>.reel.<i>:
    must be a file name ending in .mp4, a title or a message"; a bad title gives
    "videos.<NN>.reel.<i>: title must be a non-empty string"; a bad message gives
    _check_message's messages with where "videos.<NN>.reel.<i>.message" (ms above fade_ms). The
    same file may appear more than once."""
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
        if "message" in video:
            _check_keys({k: v for k, v in video.items() if k != "message"}, where, ("logo_from",))
        elif "reel" in video:
            _check_keys({k: v for k, v in video.items() if k != "reel"}, where, ("logo_from",))
        else:
            _check_keys(
                {k: v for k, v in video.items() if k != "sections"}, where, ("logo_from", "titles")
            )
        logo_from = video["logo_from"]
        if not isinstance(logo_from, str) or logo_from not in LOGO_FROM:
            raise SeriesError(f"{where}: logo_from must be one of {', '.join(LOGO_FROM)}")
        if "message" in video:
            _check_message(video["message"], f"{where}.message", timing["fade_ms"])
            continue
        if "reel" in video:
            _check_reel(video["reel"], where, timing["fade_ms"])
            continue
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


def message_length_ms(timing, message_ms):
    r"""\brief A message video's timeline length: logo_ms + message_ms + ad_ms - 2 * fade_ms.
    \pre timing is load_series's "timing"; message_ms > fade_ms. Pure."""
    return timing["logo_ms"] + message_ms + timing["ad_ms"] - 2 * timing["fade_ms"]


def build_message_edit(series, video, message_file, assets):
    r"""\brief The clip_edit list of a message video: {"output": OUTPUT, "clips": [4 clips]}.
    \pre series["videos"][video] holds "message"; message_file is an absolute path string;
    assets maps "logo_from", "logo", "ad" to absolute path strings.
    \detail Clips: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms}; {"image":
    logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms, "transition":
    "fade"}; {"file": message_file, "in_ms": 0, "out_ms": message.ms, "audio": false};
    {"image": ad, "duration_ms": ad_ms}. The last two carry "xfade_ms": fade_ms and
    "transition": "black", or with fade_ms 0 "xfade_ms": 0 and no "transition" (build_edit's
    rule). Its clip_edit length equals message_length_ms(timing, message.ms). Pure."""
    timing = series["timing"]
    clips = [
        {"image": assets["logo_from"], "duration_ms": timing["logo_hold_ms"] + timing["logo_fade_ms"]},
        {"image": assets["logo"], "duration_ms": timing["logo_ms"] - timing["logo_hold_ms"],
         "xfade_ms": timing["logo_fade_ms"], "transition": "fade"},
        {"file": message_file, "in_ms": 0, "out_ms": series["videos"][video]["message"]["ms"],
         "audio": False},
        {"image": assets["ad"], "duration_ms": timing["ad_ms"]},
    ]
    for clip in clips[2:]:
        clip["xfade_ms"] = timing["fade_ms"]
        if timing["fade_ms"] > 0:
            clip["transition"] = "black"
    return {"output": dict(OUTPUT), "clips": clips}


def reel_length_ms(timing, item_ms):
    r"""\brief A reel video's timeline length: logo_ms + sum(item_ms) + ad_ms
    - (len(item_ms) + 1) * fade_ms.
    \pre timing is load_series's "timing"; item_ms is a non-empty list of ints, each > fade_ms.
    Pure."""
    return (
        timing["logo_ms"]
        + sum(item_ms)
        + timing["ad_ms"]
        - (len(item_ms) + 1) * timing["fade_ms"]
    )


def build_reel_edit(series, video, item_ms, item_paths, assets):
    r"""\brief The clip_edit list of a reel video: {"output": OUTPUT, "clips": [n + 3 clips]}.
    \pre series["videos"][video] holds "reel" with n items (load_series-checked); item_ms and
    item_paths are lists of length n in reel order: item_ms[i] the file's measured ms, title_ms
    for a title, the message's ms for a message; item_paths[i] the absolute path string of the
    file, of <work>/reel_<i+1>.png (title) or of <work>/reel_<i+1>.mp4 (message); assets maps
    "logo_from", "logo", "ad" to absolute path strings.
    \detail Clips: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms}; {"image":
    logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms, "transition":
    "fade"}; then per item: a file {"file": path, "in_ms": 0, "out_ms": item_ms[i], "audio":
    true}; a title {"image": path, "duration_ms": item_ms[i]}; a message {"file": path,
    "in_ms": 0, "out_ms": item_ms[i], "audio": false}; last {"image": ad, "duration_ms":
    ad_ms}. Every clip after the second carries "xfade_ms": fade_ms and "transition": "black",
    or with fade_ms 0 "xfade_ms": 0 and no "transition" (build_edit's rule). Its clip_edit
    length equals reel_length_ms(timing, item_ms). Pure."""
    timing = series["timing"]
    clips = [
        {"image": assets["logo_from"],
         "duration_ms": timing["logo_hold_ms"] + timing["logo_fade_ms"]},
        {"image": assets["logo"], "duration_ms": timing["logo_ms"] - timing["logo_hold_ms"],
         "xfade_ms": timing["logo_fade_ms"], "transition": "fade"},
    ]
    for item, ms, path in zip(series["videos"][video]["reel"], item_ms, item_paths):
        if isinstance(item, str):
            clips.append({"file": path, "in_ms": 0, "out_ms": ms, "audio": True})
        elif "title" in item:
            clips.append({"image": path, "duration_ms": ms})
        else:
            clips.append({"file": path, "in_ms": 0, "out_ms": ms, "audio": False})
    clips.append({"image": assets["ad"], "duration_ms": timing["ad_ms"]})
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
    exit 1 before the next one starts.
    For a message video: --sections is accepted and ignored; no section file is looked up or
    measured (no exit 3, no ffprobe). Renders, when not a dry run, in order: logo_from.png and
    logo.png (as for a titles video), then message.mp4 via make_message as [<work>/message.mp4,
    "--line", <line> per line in order, "--duration-ms", str(ms), "--fps", str(OUTPUT["fps"])],
    then ad.png (as for a titles video). --work receives logo_from.png, logo.png, message.mp4,
    ad.png and assembly.json. The dry run prints build_message_edit's list and writes nothing.
    Success prints "assemble: wrote <out> (<message_length_ms> ms)". A failed make_message prints
    "assemble: make_message failed", exit 1. Every "assemble: ..." line, the failure lines included,
    goes to stdout; only a failed tool's own stderr goes to stderr.
    For a reel video: the path of a file item is <sections dir>/<name>. Missing files print
    "assemble: missing <path>" in list order, once per file item, and return 3 before anything
    is measured or rendered. Each file is measured with ffprobe; a title item is title_ms long,
    a message item its ms. The dry run prints build_reel_edit's list after the measuring and
    writes no file. Renders, when not a dry run, in order: logo_from.png and logo.png (as for a
    titles video), then per item in list order a title via make_title as [text,
    <work>/reel_<i>.png] and a message via make_message as [<work>/reel_<i>.mp4, "--line", <line>
    per line in order, "--duration-ms", str(ms), "--fps", str(OUTPUT["fps"])] (<i> the 1-based
    position; a file renders nothing), then ad.png. Success prints "assemble: wrote <out>
    (<reel_length_ms> ms)"."""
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

    info = series["videos"][video]
    is_message = "message" in info
    is_reel = "reel" in info
    work = work.resolve()
    assets = {
        "logo_from": str(work / "logo_from.png"),
        "logo": str(work / "logo.png"),
        "ad": str(work / "ad.png"),
    }
    if is_message:
        assets["message"] = str(work / "message.mp4")
        edit = build_message_edit(series, video, assets["message"], assets)
        length_ms = message_length_ms(series["timing"], info["message"]["ms"])
    elif is_reel:
        paths = []
        for index, item in enumerate(info["reel"], start=1):
            if isinstance(item, str):
                paths.append(str(sections_dir.resolve() / item))
            elif "title" in item:
                paths.append(str(work / f"reel_{index}.png"))
            else:
                paths.append(str(work / f"reel_{index}.mp4"))
        missing = [
            path for item, path in zip(info["reel"], paths)
            if isinstance(item, str) and not pathlib.Path(path).is_file()
        ]
        if missing:
            for path in missing:
                print(f"assemble: missing {path}")
            return 3
        item_ms = []
        for item, path in zip(info["reel"], paths):
            if isinstance(item, str):
                measured = _measure_ms(path)
                if measured is None:
                    return 1
                item_ms.append(measured)
            elif "title" in item:
                item_ms.append(series["timing"]["title_ms"])
            else:
                item_ms.append(item["message"]["ms"])
        edit = build_reel_edit(series, video, item_ms, paths, assets)
        length_ms = reel_length_ms(series["timing"], item_ms)
    else:
        video_sections = info.get("sections", {})
        files = {
            name: sections_dir.resolve() / video_sections.get(name, f"{name}.mp4")
            for name in SECTIONS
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
        for index in (1, 2, 3):
            assets[f"title_{index}"] = str(work / f"title_{index}.png")
        edit = build_edit(series, video, section_ms, {k: str(v) for k, v in files.items()}, assets)
        length_ms = expected_length_ms(series["timing"], section_ms)
    if dry_run:
        print(json.dumps(edit, indent=2))
        return 0

    work.mkdir(parents=True, exist_ok=True)
    logo_tool = str(REPO / "tools/logo/make_logo_anim.py")
    title_tool = str(REPO / "tools/logo/make_title.py")
    py = sys.executable
    renders = [
        ("make_logo_anim",
         [py, logo_tool, "--still", assets["logo_from"], "--color", info["logo_from"]]),
        ("make_logo_anim", [py, logo_tool, "--still", assets["logo"]]),
    ]
    if is_message:
        message_command = [py, str(REPO / "tools/logo/make_message.py"), assets["message"]]
        for line in info["message"]["lines"]:
            message_command += ["--line", line]
        message_command += ["--duration-ms", str(info["message"]["ms"]), "--fps",
                            str(OUTPUT["fps"])]
        renders.append(("make_message", message_command))
    elif is_reel:
        title_command = [py, title_tool]
        for index, item in enumerate(info["reel"], start=1):
            if isinstance(item, str):
                continue
            if "title" in item:
                renders.append(
                    ("make_title", [*title_command, item["title"], str(work / f"reel_{index}.png")]))
            else:
                command = [py, str(REPO / "tools/logo/make_message.py"),
                           str(work / f"reel_{index}.mp4")]
                for line in item["message"]["lines"]:
                    command += ["--line", line]
                command += ["--duration-ms", str(item["message"]["ms"]), "--fps",
                            str(OUTPUT["fps"])]
                renders.append(("make_message", command))
    else:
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
    print(f"assemble: wrote {out} ({length_ms} ms)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
