# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Builds a learning video from a lesson file: logo, a three-line title card, split and grid
scenes with an info column, a summary card and the ad card.

Usage: python3 tools/capture/advent/lesson.py NN [--sections DIR] [--work DIR] [--out FILE]
                                              [--dry-run]

Reads LESSON_ROOT/NN/lesson.json and the timing and ad of assemble.SERIES_PATH, renders the stills,
info panels and segments into --work, writes --work/assembly.json (a tools/clip_edit list) and
runs tools/clip_edit/edit.py. LESSON.md documents the lesson file, the layout and the length.

Public API: LESSON_ROOT, EM_REGULAR, EM_BOLD, LessonError, wrap_text, load_lesson, panel_svg,
summary_svg, expected_length_ms, build_edit, main.
"""

import json
import math
import pathlib
import subprocess
import sys
from xml.sax.saxutils import escape

import assemble

LESSON_ROOT = pathlib.Path(__file__).resolve().parent
EM_REGULAR = 0.5
EM_BOLD = 0.55

USAGE = "usage: lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]"
REPO = pathlib.Path(__file__).resolve().parents[3]

GREEN = "#8fd6a0"
VIDEO_W = 1536
FRAME_W = 1920
FRAME_H = 1080
PANEL_W = 384
PANEL_X = 28
PANEL_TEXT_W = PANEL_W - 2 * PANEL_X
PANEL_BOTTOM = 1040
COUNTER = {"baseline": 120, "px": 24, "colour": "#808890"}
KEYWORD = {"px": 40, "first": 190, "pitch": 50, "colour": GREEN}
BODY = {"px": 30, "gap": 64, "pitch": 42, "colour": "#ffffff"}
NOTE = {"px": 26, "gap": 72, "pitch": 36, "colour": "#b0b8c0"}
SUMMARY_HEADING = {"baseline": 150, "px": 56}
SUMMARY_FIRST = 300
SUMMARY_SPAN = 660
SUMMARY_KEY = {"x": 200, "px": 48, "width": 520}
SUMMARY_BODY = {"x": 760, "px": 38, "width": 1000}
RULE = {"x": 160, "width": 1600, "height": 2, "colour": "#303840"}
TILE = {"cell_w": 512, "cell_h": 360, "w": 508, "h": 356}
POINT_LIMIT = 6


class LessonError(Exception):
    r"""\brief A bad lesson file or a text that does not fit; str() is the message."""


def _limit(px, width_px, em):
    return math.floor(width_px / (px * em))


def wrap_text(text, px, width_px, em, where):
    r"""\brief `text` split into lines of at most floor(width_px / (px * em)) characters.
    \detail Greedy over words separated by single or repeated spaces: a word joins the current
    line (with one space) while the line stays within the limit, else it starts a new line. A
    line never ends or starts with a space; a word longer than the limit raises
    LessonError("<where>: word '<word>' is longer than <limit> characters"). An empty `text`
    (or one of spaces only) gives []. Pure."""
    limit = _limit(px, width_px, em)
    lines = []
    for word in text.split():
        if len(word) > limit:
            raise LessonError(f"{where}: word '{word}' is longer than {limit} characters")
        if lines and len(lines[-1]) + 1 + len(word) <= limit:
            lines[-1] += " " + word
        else:
            lines.append(word)
    return lines


def _panel_lines(keyword, body, note, where):
    r"""\brief The panel's (keyword, body, note) line lists and baselines by the panel rule."""
    keyword_lines = wrap_text(keyword, KEYWORD["px"], PANEL_TEXT_W, EM_BOLD, where)
    body_lines = wrap_text(body, BODY["px"], PANEL_TEXT_W, EM_REGULAR, where)
    note_lines = [] if note is None else wrap_text(note, NOTE["px"], PANEL_TEXT_W, EM_REGULAR,
                                                     where)
    placed = []
    y = KEYWORD["first"]
    for i, line in enumerate(keyword_lines):
        y = KEYWORD["first"] + i * KEYWORD["pitch"]
        placed.append((KEYWORD, True, line, y))
    first = y + BODY["gap"]
    for i, line in enumerate(body_lines):
        y = first + i * BODY["pitch"]
        placed.append((BODY, False, line, y))
    first = y + NOTE["gap"]
    for i, line in enumerate(note_lines):
        y = first + i * NOTE["pitch"]
        placed.append((NOTE, False, line, y))
    return placed


def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def _text(value):
    return isinstance(value, str) and value != ""


def _is_file(value):
    return (_text(value) and "/" not in value and "\\" not in value
            and value.endswith(".mp4"))


def _object(value, where):
    if not isinstance(value, dict):
        raise LessonError(f"{where}: must be an object")


def _keys(block, where, required, optional=()):
    for key in block:
        if key not in required and key not in optional:
            raise LessonError(f"{where}: unknown key '{key}'")
    for key in required:
        if key not in block:
            raise LessonError(f"{where}: {key} is required")


def _require(ok, where, key, what):
    if not ok:
        raise LessonError(f"{where}: {key} must be {what}")


def _check_segment(segment, where, points):
    _object(segment, where)
    kind = [k for k in ("split", "grid") if k in segment]
    common = ("point", "body")
    if len(kind) != 1:
        _keys(segment, where, (), ("split", "grid", "in_ms", "out_ms", "duration_ms", *common,
                                   "note"))
        raise LessonError(f"{where}: exactly one of split, grid")
    if kind[0] == "split":
        _keys(segment, where, ("split", "in_ms", "out_ms", *common), ("note",))
        _require(_is_file(segment["split"]), where, "split", "a file name ending in .mp4")
        _require(_is_int(segment["in_ms"]) and segment["in_ms"] >= 0, where, "in_ms",
                 "a non-negative integer")
        _require(_is_int(segment["out_ms"]) and segment["out_ms"] > segment["in_ms"], where,
                 "out_ms", "an integer above in_ms")
    else:
        _keys(segment, where, ("grid", "duration_ms", *common), ("note",))
        grid = segment["grid"]
        _require(isinstance(grid, list) and len(grid) == 9, where, "grid",
                 "a list of exactly 9 tiles")
        for j, tile in enumerate(grid):
            tile_where = f"{where}.grid[{j}]"
            if tile == "U":
                continue
            if not isinstance(tile, dict):
                raise LessonError(f"{tile_where}: must be \"U\" or an object")
            _keys(tile, tile_where, ("file", "in_ms"))
            _require(_is_file(tile["file"]), tile_where, "file", "a file name ending in .mp4")
            _require(_is_int(tile["in_ms"]) and tile["in_ms"] >= 0, tile_where, "in_ms",
                     "a non-negative integer")
        _require(_is_int(segment["duration_ms"]) and segment["duration_ms"] > 0, where,
                 "duration_ms", "a positive integer")
    _require(_is_int(segment["point"]) and 1 <= segment["point"] <= len(points), where,
             "point", f"an integer from 1 to {len(points)}")
    _require(_text(segment["body"]), where, "body", "a non-empty string")
    if "note" in segment:
        _require(_text(segment["note"]), where, "note", "a non-empty string")
    placed = _panel_lines(points[segment["point"] - 1], segment["body"], segment.get("note"),
                          where)
    if placed[-1][3] > PANEL_BOTTOM:
        raise LessonError(f"{where}: panel text runs past the column's bottom")


def load_lesson(path, point_limit=POINT_LIMIT):
    r"""\brief The lesson file at `path`, checked, as a dict.
    \detail Format (no other key at any level; bool is not an int):
    {"logo_from": one of assemble.LOGO_FROM, "kicker": non-empty str, "title": non-empty str,
     "points": list of 1..point_limit non-empty str,
     "segments": non-empty list of
        {"split": file, "in_ms": int >= 0, "out_ms": int > in_ms, "point": int 1..len(points),
         "body": non-empty str, "note"?: non-empty str}
      or {"grid": list of exactly 9 entries, each "U" or {"file": file, "in_ms": int >= 0},
          "duration_ms": int > 0, "point": ..., "body": ..., "note"?: ...},
     "summary_ms": int > 0,
     "summary": list of 1..6 {"key": non-empty str, "body": non-empty str}}.
    A file is a non-empty str without "/" or "\\", ending in ".mp4". A segment has exactly one of
    "split" and "grid". Text fit, checked with the panel and summary rules of LESSON.md: each
    segment's panel (its point's keyword, its body, its note) ends at a baseline <= 1040; each
    summary key fits one line of 19 characters and each body one line of 52.
    Checked in document order: the top-level keys (unknown first, then required), logo_from,
    kicker, title, points, segments (each: unknown keys, split/grid, required keys, then its
    values in the order above, the tiles row-major, then its panel fit), summary_ms, summary
    (each row: keys, key, body, key fit, body fit).
    Raises LessonError on the first violation, messages "<path>: cannot read
    (<reason>)", "<path>: invalid JSON (<detail>)", "<where>: must be an object" (a level that is
    not an object; for a tile "<where>: must be \"U\" or an object"), "<where>: unknown key
    '<key>'", "<where>: <key> is required", "<where>: <key> must be <what>", "<where>: exactly
    one of split, grid", the wrap_text message, "<where>: panel text runs past the column's
    bottom", "<where>: key is longer than 19 characters", "<where>: body is longer than 52
    characters"; <where> is "lesson", "segments[<i>]", "segments[<i>].grid[<j>]" or
    "summary[<i>]" (0-based). Titles and kicker are not checked against the alphabet here
    (make_title refuses at render time)."""
    try:
        text = pathlib.Path(path).read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as error:
        raise LessonError(f"{path}: cannot read ({error})") from error
    try:
        lesson = json.loads(text)
    except ValueError as error:
        raise LessonError(f"{path}: invalid JSON ({error})") from error
    _object(lesson, "lesson")
    _keys(lesson, "lesson",
          ("logo_from", "kicker", "title", "points", "segments", "summary_ms", "summary"))
    _require(isinstance(lesson["logo_from"], str) and lesson["logo_from"] in assemble.LOGO_FROM,
             "lesson", "logo_from", "one of " + ", ".join(assemble.LOGO_FROM))
    _require(_text(lesson["kicker"]), "lesson", "kicker", "a non-empty string")
    _require(_text(lesson["title"]), "lesson", "title", "a non-empty string")
    points = lesson["points"]
    _require(isinstance(points, list) and 1 <= len(points) <= point_limit
             and all(_text(p) for p in points), "lesson", "points",
             f"a list of 1 to {point_limit} non-empty strings")
    segments = lesson["segments"]
    _require(isinstance(segments, list) and segments, "lesson", "segments", "a non-empty list")
    for i, segment in enumerate(segments):
        _check_segment(segment, f"segments[{i}]", points)
    _require(_is_int(lesson["summary_ms"]) and lesson["summary_ms"] > 0, "lesson", "summary_ms",
             "a positive integer")
    rows = lesson["summary"]
    _require(isinstance(rows, list) and 1 <= len(rows) <= POINT_LIMIT, "lesson", "summary",
             f"a list of 1 to {POINT_LIMIT} rows")
    key_limit = _limit(SUMMARY_KEY["px"], SUMMARY_KEY["width"], EM_BOLD)
    body_limit = _limit(SUMMARY_BODY["px"], SUMMARY_BODY["width"], EM_REGULAR)
    for i, row in enumerate(rows):
        where = f"summary[{i}]"
        _object(row, where)
        _keys(row, where, ("key", "body"))
        _require(_text(row["key"]), where, "key", "a non-empty string")
        _require(_text(row["body"]), where, "body", "a non-empty string")
        if len(row["key"]) > key_limit:
            raise LessonError(f"{where}: key is longer than {key_limit} characters")
        if len(row["body"]) > body_limit:
            raise LessonError(f"{where}: body is longer than {body_limit} characters")
    return lesson


def _svg_text(x, y, style, bold, line, anchor="start"):
    weight = ' font-weight="bold"' if bold else ""
    return (f'<text x="{x}" y="{y}" font-family="sans-serif" font-size="{style["px"]}"'
            f'{weight} fill="{style["colour"]}" text-anchor="{anchor}">{escape(line)}</text>')


def _svg(width, height, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}">'
            f'<rect x="0" y="0" width="{width}" height="{height}" fill="#000000"/>'
            f'{"".join(body)}</svg>\n')


def panel_svg(point, count, keyword, body, note):
    r"""\brief The 384x1080 info panel of one segment as an SVG string.
    \detail Black background; the counter "<point> / <count>" (x 28, baseline 120, 24 px,
    #808890); the keyword wrapped at 40 px bold in #8fd6a0 (first baseline 190, 50 px pitch);
    the body wrapped at 30 px in #ffffff (first baseline 64 below the last keyword baseline,
    42 px pitch); the note, when not None, wrapped at 26 px in #b0b8c0 (first baseline 72 below
    the last body baseline, 36 px pitch). Lines are wrap_text's over the 328 px text width, all
    at x 28, font-family sans-serif, in that order.
    \pre the texts passed load_lesson's fit check. Pure."""
    parts = [_svg_text(PANEL_X, COUNTER["baseline"], COUNTER, False, f"{point} / {count}")]
    for style, bold, line, y in _panel_lines(keyword, body, note, "panel"):
        parts.append(_svg_text(PANEL_X, y, style, bold, line))
    return _svg(PANEL_W, FRAME_H, parts)


def summary_svg(title, rows):
    r"""\brief The 1920x1080 summary card as an SVG string: heading "<title> in unbound" and
    one row per {"key", "body"} of `rows`.
    \detail Black background; the heading centred at x 960, baseline 150, 56 px bold #ffffff.
    Row k (0-based) of n sits at baseline 300 + k * pitch, pitch 180 for n <= 4 else
    floor(660 / (n - 1)), so the last baseline is at most 960; above it a 1600 x 2 rule at
    x 160, y = baseline - round(pitch * 7 / 18), #303840; the key at x 200, 48 px bold #8fd6a0;
    the body at x 760, 38 px #ffffff.
    \pre 1 <= len(rows) <= 6 and the texts passed load_lesson's fit check. Pure."""
    heading = {"px": SUMMARY_HEADING["px"], "colour": "#ffffff"}
    parts = [_svg_text(FRAME_W // 2, SUMMARY_HEADING["baseline"], heading, True,
                       f"{title} in unbound", "middle")]
    n = len(rows)
    pitch = 180 if n <= 4 else SUMMARY_SPAN // (n - 1)
    key_style = {"px": SUMMARY_KEY["px"], "colour": GREEN}
    body_style = {"px": SUMMARY_BODY["px"], "colour": "#ffffff"}
    for k, row in enumerate(rows):
        y = SUMMARY_FIRST + k * pitch
        parts.append(f'<rect x="{RULE["x"]}" y="{y - round(pitch * 7 / 18)}" '
                     f'width="{RULE["width"]}" height="{RULE["height"]}" '
                     f'fill="{RULE["colour"]}"/>')
        parts.append(_svg_text(SUMMARY_KEY["x"], y, key_style, True, row["key"]))
        parts.append(_svg_text(SUMMARY_BODY["x"], y, body_style, False, row["body"]))
    return _svg(FRAME_W, FRAME_H, parts)


def _runs(segments):
    return sum(1 for k, s in enumerate(segments)
               if k == 0 or s["point"] != segments[k - 1]["point"])


def expected_length_ms(timing, lesson, segment_ms):
    r"""\brief logo_ms + title_ms + sum(segment_ms) + summary_ms + ad_ms - (runs + 3) * fade_ms,
    runs = the number of maximal runs of equal "point" in lesson["segments"].
    \pre segment_ms[k] is segment k's length in ms (0-based, len(segment_ms) == number of
    segments). Pure."""
    return (timing["logo_ms"] + timing["title_ms"] + sum(segment_ms) + lesson["summary_ms"]
            + timing["ad_ms"] - (_runs(lesson["segments"]) + 3) * timing["fade_ms"])


def build_edit(timing, lesson, segment_ms, assets):
    r"""\brief The clip_edit list {"output": assemble.OUTPUT, "clips": [...]} of the timeline.
    \pre assets maps "logo_from", "logo", "title", "summary", "ad" and "segment_<k>" (k from 1)
    to absolute paths; segment_ms as expected_length_ms.
    \detail Clips in order: logo_from (logo_hold_ms + logo_fade_ms); logo (logo_ms -
    logo_hold_ms, "xfade_ms" logo_fade_ms, "transition" "fade"); title (title_ms); each segment
    k as {"file": segment_<k>, "in_ms": 0, "out_ms": segment_ms[k-1], "audio": true}; summary
    (summary_ms); ad (ad_ms). The title, the first segment, each segment whose point differs
    from the previous segment's, the summary and the ad carry "xfade_ms" fade_ms and
    "transition" "black"; a segment with the previous segment's point carries "xfade_ms" 0 and
    no "transition"; with fade_ms 0 no join after the logo has a "transition". Its clip_edit
    length equals expected_length_ms(timing, lesson, segment_ms). Pure."""
    fade = timing["fade_ms"]

    def image(key, duration_ms):
        return {"image": assets[key], "duration_ms": duration_ms}

    def join(clip, faded):
        clip["xfade_ms"] = fade if faded else 0
        if faded and fade > 0:
            clip["transition"] = "black"
        return clip

    clips = [
        image("logo_from", timing["logo_hold_ms"] + timing["logo_fade_ms"]),
        image("logo", timing["logo_ms"] - timing["logo_hold_ms"]),
        join(image("title", timing["title_ms"]), True),
    ]
    clips[1]["xfade_ms"] = timing["logo_fade_ms"]
    clips[1]["transition"] = "fade"
    segments = lesson["segments"]
    for k, segment in enumerate(segments):
        faded = k == 0 or segment["point"] != segments[k - 1]["point"]
        clip = {"file": assets[f"segment_{k + 1}"], "in_ms": 0, "out_ms": segment_ms[k],
                "audio": True}
        clips.append(join(clip, faded))
    clips.append(join(image("summary", lesson["summary_ms"]), True))
    clips.append(join(image("ad", timing["ad_ms"]), True))
    return {"output": dict(assemble.OUTPUT), "clips": clips}
