# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
# ISSUE 26-12-19-08 lesson.py: two docstrings still describe split and grid only

"""Builds a learning video from a lesson file: logo, a three-line title card, split and grid
scenes with an info column, design-note cards, a summary card, an optional coda of design-note
cards and the ad card.

Usage: python3 tools/capture/advent/lesson.py NN [--sections DIR] [--work DIR] [--out FILE]
                                              [--lesson FILE] [--kokoro DIR] [--dry-run]

Reads LESSON_ROOT/NN/lesson.json and the timing and ad of assemble.SERIES_PATH, renders the stills,
info panels and segments into --work, writes --work/assembly.json (a tools/clip_edit list) and
runs tools/clip_edit/edit.py. LESSON.md documents the lesson file, the layout and the length.

Public API: LESSON_ROOT, ADVANCE_REGULAR, ADVANCE_BOLD, POINTER_TEXT_W, LessonError, text_width, wrap_text,
grid_tile_rects, load_lesson, panel_svg, design_svg, summary_svg, mark_svg, expected_length_ms, build_edit, main,
NARRATION_VOICE, NARRATION_LANG, NARRATION_LEAD_MS, NARRATION_TAIL_MS, sentence, spoken_texts,
narrated_card_ms, narrated_timing, narration_path, synthesize.
"""

import copy
import hashlib
import json
import math
import pathlib
import subprocess
import sys
from xml.sax.saxutils import escape

import assemble

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "logo"))

import alphabet  # noqa: E402
import make_logo  # noqa: E402
import make_title  # noqa: E402

LESSON_ROOT = pathlib.Path(__file__).resolve().parent

# Advance widths in em of the printable ASCII characters (space to '~', in code order), read once
# from the hmtx and cmap tables of /usr/share/fonts/noto/NotoSans-Regular.ttf and NotoSans-Bold.ttf
# (unitsPerEm 1000), the faces fontconfig resolves font-family="sans-serif" to for rsvg-convert.
# Kerning is not applied.
ADVANCE_REGULAR = (
    0.26, 0.269, 0.408, 0.646, 0.572, 0.831, 0.732, 0.225, 0.3, 0.3, 0.551, 0.572, 0.268, 0.322,
    0.268, 0.372, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.268,
    0.268, 0.572, 0.572, 0.572, 0.434, 0.899, 0.639, 0.65, 0.632, 0.73, 0.556, 0.519, 0.728,
    0.741, 0.339, 0.273, 0.619, 0.524, 0.907, 0.76, 0.781, 0.605, 0.781, 0.622, 0.549, 0.556,
    0.731, 0.6, 0.93, 0.586, 0.566, 0.572, 0.329, 0.372, 0.329, 0.572, 0.444, 0.281, 0.561, 0.615,
    0.48, 0.615, 0.564, 0.344, 0.615, 0.618, 0.258, 0.258, 0.534, 0.258, 0.935, 0.618, 0.605,
    0.615, 0.615, 0.413, 0.479, 0.361, 0.618, 0.508, 0.786, 0.529, 0.51, 0.47, 0.38, 0.551, 0.38,
    0.572,
)
ADVANCE_BOLD = (
    0.26, 0.282, 0.479, 0.646, 0.572, 0.902, 0.75, 0.266, 0.339, 0.339, 0.542, 0.572, 0.285, 0.32,
    0.281, 0.415, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.572, 0.281,
    0.285, 0.572, 0.572, 0.572, 0.477, 0.898, 0.692, 0.665, 0.642, 0.732, 0.56, 0.549, 0.724,
    0.765, 0.389, 0.331, 0.664, 0.559, 0.943, 0.813, 0.791, 0.621, 0.791, 0.656, 0.551, 0.577,
    0.756, 0.65, 0.967, 0.67, 0.626, 0.579, 0.331, 0.415, 0.331, 0.572, 0.411, 0.365, 0.599,
    0.632, 0.516, 0.632, 0.597, 0.387, 0.632, 0.65, 0.299, 0.298, 0.62, 0.298, 0.975, 0.65, 0.625,
    0.632, 0.632, 0.447, 0.502, 0.434, 0.65, 0.571, 0.856, 0.578, 0.571, 0.493, 0.394, 0.551,
    0.394, 0.572,
)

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
SUMMARY_HEADING = {"baseline": 150, "x": 960}
CARD_TEXT = {"baseline": 560, "x": 960, "width": 1600}
SUMMARY_FIRST = 300
SUMMARY_SPAN = 660
SUMMARY_KEY = {"x": 200, "px": 48, "width": 520, "chars": 19}
SUMMARY_BODY = {"x": 760, "px": 38, "width": 1000, "chars": 52}
RULE = {"x": 160, "width": 1600, "height": 2, "colour": "#303840"}
GRID_COUNTS = (2, 4, 9, 16)
STILL_MS = 17
# The U tile is make_title's "U" card at U_TILE_SIZE, cropped to the window U_CROP (shares of the
# card's height: width, height, centre y; centred in x) before it is fitted to the tile. On the
# 1024x720 card the glyph's lit pixels span y 285-388 (103 px, centre 336.5) and x 478-546, and
# every make_title dimension scales with the card height, so the window keeps the U about 80 % of
# the tile's height; at 2880 rows the window is 515 px tall and the fit scales it down.
U_TILE_SIZE = "4096x2880"
U_CROP = {"w": 0.2556, "h": 0.179, "cy": 0.4674}
POINT_LIMIT = 6
OUTRO_CLIP_LIMIT = 4
TEXT_WHAT = "a non-empty string of printable ASCII, not only spaces"
LINE_LIMIT = 6
MARK = {"w": 320, "h": 80, "x": VIDEO_W - 320 - 8, "y": 24, "label_end": 300, "label_px": 40,
        "gap": 12, "tri_w": 40, "tri_h": 48, "bar_w": 12, "bar_gap": 8, "opacity": 0.85,
        "label_chars": 6}
POINTER = {"x": 44, "px": 26, "colour": "#ffffff", "tri_w": 14, "tri_h": 8, "line_end": 36,
           "line_px": 2, "first": 9, "pitch": 32, "gap": 41, "limit": 2, "lines": 2}
POINTER_TEXT_W = PANEL_W - POINTER["x"] - 12
BOX = {"min": 8, "thickness": 4, "limit": 8}
SPOTLIGHT = {"limit": 4, "min": 8, "dim": 0.4}
LUMA = (0.299, 0.587, 0.114)
DESIGN_H = 540
DESIGN_HEADING = {"x": 160, "baseline": 90, "px": 32, "colour": "#808890", "width": 1600}
# ISSUE 26-12-13-06 Design card "lines run past baseline 500" can never fire
DESIGN_LINE = {"first": 170, "pitch": (64, 54), "right": 1760, "last": 500, "limit": 6}
DESIGN_LEVEL = ({"x": 160, "px": 48, "bold": True},
                {"dash_x": 200, "x": 240, "px": 38, "bold": False, "dash_colour": "#b0b8c0"})
DESIGN_CELL = {"cell_w": 960, "cell_h": 540, "w": 956, "h": 536}
CODA_LIMIT = 2
NARRATION_VOICE = "af_heart"
NARRATION_LANG = "en-us"
NARRATION_LEAD_MS = 400
NARRATION_TAIL_MS = 400
NARRATION_DUCK = 0.3
SAY_WHAT = 'a text or ""'
CALLOUT = {"limit": 8, "px": 72, "width": 1400, "w": VIDEO_W, "h": 200, "x": 768,
           "baseline": 160, "stroke": 6, "frame_y": 300}
TABLE = {"rows": 9, "cols": (2, 3), "header_px": 26, "header_baseline": 190,
         "header_colour": "#808890", "px": 38, "first": 260, "pitch": 80,
         "rule": {"x": 96, "width": 1344, "height": 2, "above": 52, "colour": "#303840"},
         "left": 96, "middle": 760, "right": 1440, "middle_colour": "#b0b8c0",
         "limits": {2: (1000, 300), 3: (620, 440, 300)}}


class LessonError(Exception):
    r"""\brief A bad lesson file or a text that does not fit; str() is the message."""


def text_width(text, px, bold):
    r"""\brief The width in px of `text` set at `px` px: the sum of its characters' advances
    (ADVANCE_BOLD when `bold`, else ADVANCE_REGULAR) times px, without kerning.
    \pre every character of `text` is printable ASCII (space to '~'). Pure."""
    table = ADVANCE_BOLD if bold else ADVANCE_REGULAR
    return sum(table[ord(ch) - 32] for ch in text) * px


def wrap_text(text, px, width_px, bold, where):
    r"""\brief `text` split into lines no wider than `width_px` by text_width(line, px, bold).
    \detail Greedy over words separated by single or repeated spaces: a word joins the current
    line (with one space) while the line's text_width stays <= width_px, else it starts a new
    line. A line never ends or starts with a space; a word wider than width_px raises
    LessonError("<where>: word '<word>' is wider than <width_px> px"). An empty `text` (or one
    of spaces only) gives [].
    \pre every character of `text` is printable ASCII. Pure."""
    lines = []
    for word in text.split():
        if text_width(word, px, bold) > width_px:
            raise LessonError(f"{where}: word '{word}' is wider than {width_px} px")
        if lines and text_width(lines[-1] + " " + word, px, bold) <= width_px:
            lines[-1] += " " + word
        else:
            lines.append(word)
    return lines


def _field_lines(value, px, where):
    r"""\brief A body or note's lines: a list kept as it is, a text wrapped at PANEL_TEXT_W."""
    if isinstance(value, list):
        return list(value)
    return wrap_text(value, px, PANEL_TEXT_W, False, where)


def _panel_lines(keyword, body, note, where):
    r"""\brief The panel's (keyword, body, note) line lists and baselines by the panel rule."""
    keyword_lines = wrap_text(keyword, KEYWORD["px"], PANEL_TEXT_W, True, where)
    body_lines = _field_lines(body, BODY["px"], where)
    note_lines = [] if note is None else _field_lines(note, NOTE["px"], where)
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
    return (isinstance(value, str) and value.strip(" ") != ""
            and all(" " <= ch <= "~" for ch in value))


def _is_file(value):
    return (isinstance(value, str) and value != "" and "/" not in value and "\\" not in value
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


def _check_field(segment, where, key, style):
    r"""\brief Checks segment[key] (body or note) is a text or a list of 1..LINE_LIMIT entries,
    each a text no wider than PANEL_TEXT_W at style's size, regular, or exactly "" (a blank
    line), the first and the last a text; raises LessonError otherwise."""
    value = segment[key]
    if isinstance(value, list):
        _require(1 <= len(value) <= LINE_LIMIT
                 and all(line == "" or _text(line) for line in value)
                 and _text(value[0]) and _text(value[-1]), where, key,
                 f"a text or a list of 1 to {LINE_LIMIT} lines, blank lines only between texts")
        for j, line in enumerate(value):
            if line != "" and text_width(line, style["px"], False) > PANEL_TEXT_W:
                raise LessonError(f"{where}: {key} line {j} is wider than {PANEL_TEXT_W} px")
    else:
        _require(_text(value), where, key,
                 f"a text or a list of 1 to {LINE_LIMIT} lines, blank lines only between texts")


def _check_marks(segment, where):
    r"""\brief Checks a split's "marks" list as load_lesson documents; raises LessonError on the
    first violation."""
    marks = segment["marks"]
    if not isinstance(marks, list):
        raise LessonError(f"{where}: marks must be a list")
    previous_end = None
    for j, mark in enumerate(marks):
        mark_where = f"{where}.marks[{j}]"
        _object(mark, mark_where)
        _keys(mark, mark_where, ("from_ms", "to_ms", "kind", "label"))
        _require(mark["kind"] in ("fast", "slow"), mark_where, "kind", "fast or slow")
        _require(_text(mark["label"]) and len(mark["label"]) <= MARK["label_chars"], mark_where,
                 "label", f"a text of at most {MARK['label_chars']} characters")
        start, end = mark["from_ms"], mark["to_ms"]
        if not (_is_int(start) and _is_int(end)
                and segment["in_ms"] <= start < end <= segment["out_ms"]):
            raise LessonError(f"{mark_where}: from_ms and to_ms must be integers with in_ms <= "
                              "from_ms < to_ms <= out_ms")
        if previous_end is not None and start < previous_end:
            raise LessonError(f"{mark_where}: starts before the previous mark ends")
        previous_end = end


def _pointer_lines(pointer):
    r"""\brief A pointer's text lines: a string as one line, a list as its entries."""
    text = pointer["text"]
    return list(text) if isinstance(text, list) else [text]


def _pointer_last(pointer):
    r"""\brief The baseline of a pointer's last text line."""
    return pointer["y"] + POINTER["first"] + (len(_pointer_lines(pointer)) - 1) * POINTER["pitch"]


# ISSUE 26-12-13-05 Lesson pointers cannot reach the lowest HUD rows
def _check_pointers(segment, where, panel_last):
    r"""\brief Checks a split's "pointers" list as load_lesson documents, `panel_last` being the
    panel text's last baseline; raises LessonError on the first violation."""
    pointers = segment["pointers"]
    _require(isinstance(pointers, list) and 1 <= len(pointers) <= POINTER["limit"], where,
             "pointers", f"a list of 1 to {POINTER['limit']} pointers")
    above = panel_last
    for j, pointer in enumerate(pointers):
        pointer_where = f"{where}.pointers[{j}]"
        _object(pointer, pointer_where)
        _keys(pointer, pointer_where, ("y", "text"))
        _require(_is_int(pointer["y"]), pointer_where, "y", "an integer")
        text = pointer["text"]
        _require(_text(text) or (isinstance(text, list) and 1 <= len(text) <= POINTER["lines"]
                                 and all(_text(line) for line in text)),
                 pointer_where, "text", f"a text or a list of 1 to {POINTER['lines']} lines")
        for n, line in enumerate(_pointer_lines(pointer)):
            if text_width(line, POINTER["px"], False) > POINTER_TEXT_W:
                raise LessonError(f"{pointer_where}: text line {n} is wider than "
                                  f"{POINTER_TEXT_W} px")
        if pointer["y"] < above + POINTER["gap"]:
            raise LessonError(f"{pointer_where}: y must be at least {above + POINTER['gap']}")
        if _pointer_last(pointer) > PANEL_BOTTOM:
            raise LessonError(f"{pointer_where}: text runs past the column's bottom")
        above = _pointer_last(pointer)


def _check_boxes(segment, where):
    r"""\brief Checks a split's "boxes" list as load_lesson documents; raises LessonError on the
    first violation."""
    boxes = segment["boxes"]
    _require(isinstance(boxes, list) and 1 <= len(boxes) <= BOX["limit"], where, "boxes",
             f"a list of 1 to {BOX['limit']} boxes")
    for j, box in enumerate(boxes):
        box_where = f"{where}.boxes[{j}]"
        _object(box, box_where)
        names = ("x", "y", "w", "h", "from_ms", "to_ms")
        _keys(box, box_where, names)
        for name in names:
            _require(_is_int(box[name]), box_where, name, "an integer")
        if not (box["x"] >= 0 and box["y"] >= 0 and box["w"] >= BOX["min"]
                and box["h"] >= BOX["min"] and box["x"] + box["w"] <= VIDEO_W
                and box["y"] + box["h"] <= FRAME_H):
            raise LessonError(f"{box_where}: must lie inside the {VIDEO_W}x{FRAME_H} video area "
                              f"with w and h at least {BOX['min']}")
        if not segment["in_ms"] <= box["from_ms"] < box["to_ms"] <= segment["out_ms"]:
            raise LessonError(f"{box_where}: from_ms and to_ms must be integers with in_ms <= "
                              "from_ms < to_ms <= out_ms")


def _check_spotlights(segment, where):
    r"""\brief Checks a split's "spotlights" list as load_lesson documents; raises LessonError on
    the first violation."""
    spotlights = segment["spotlights"]
    _require(isinstance(spotlights, list) and 1 <= len(spotlights) <= SPOTLIGHT["limit"], where,
             "spotlights", f"a list of 1 to {SPOTLIGHT['limit']} spotlights")
    previous_end = None
    for j, spot in enumerate(spotlights):
        spot_where = f"{where}.spotlights[{j}]"
        _object(spot, spot_where)
        names = ("x", "y", "w", "h", "from_ms", "to_ms")
        _keys(spot, spot_where, names)
        for name in names:
            _require(_is_int(spot[name]), spot_where, name, "an integer")
        if not (spot["x"] >= 0 and spot["y"] >= 0 and spot["w"] >= SPOTLIGHT["min"]
                and spot["h"] >= SPOTLIGHT["min"] and spot["x"] + spot["w"] <= VIDEO_W
                and spot["y"] + spot["h"] <= FRAME_H):
            raise LessonError(f"{spot_where}: must lie inside the {VIDEO_W}x{FRAME_H} video area "
                              f"with w and h at least {SPOTLIGHT['min']}")
        if not segment["in_ms"] <= spot["from_ms"] < spot["to_ms"] <= segment["out_ms"]:
            raise LessonError(f"{spot_where}: from_ms and to_ms must be integers with in_ms <= "
                              "from_ms < to_ms <= out_ms")
        if previous_end is not None and spot["from_ms"] < previous_end:
            raise LessonError(f"{spot_where}: starts before the previous spotlight ends")
        previous_end = spot["to_ms"]


def _design_lines(design):
    r"""\brief The design card's lines as (text, level, accent or None, baseline) by the layout
    rule: the first baseline DESIGN_LINE first, each later one 64 below the previous before a
    level-0 line and 54 before a level-1 line."""
    placed = []
    y = DESIGN_LINE["first"]
    for k, entry in enumerate(design["lines"]):
        if isinstance(entry, str):
            entry = {"text": entry}
        level = entry.get("level", 0)
        if k > 0:
            y += DESIGN_LINE["pitch"][level]
        placed.append((entry["text"], level, entry.get("accent"), y))
    return placed


def _design_accent_x(text, level):
    r"""\brief The x at which a line's accent starts: the text's x plus the widths of the text
    and one space at the line's size and weight."""
    style = DESIGN_LEVEL[level]
    return (style["x"] + text_width(text, style["px"], style["bold"])
            + text_width(" ", style["px"], style["bold"]))


def _grid_size(count):
    r"""\brief (cols, rows, cell_w, cell_h) of a `count`-tile grid, count in GRID_COUNTS."""
    cols, rows = {2: (2, 1), 4: (2, 2), 9: (3, 3), 16: (4, 4)}[count]
    return cols, rows, 1536 // cols, 1080 // rows


def grid_tile_rects(count):
    r"""\brief The content box (x, y, w, h) of every tile of a `count`-tile grid in the
    1920x1080 frame, row-major.
    \pre count is 2, 4, 9 or 16; any other value (including a bool) raises ValueError.
    \detail (cols, rows) = (2, 1), (2, 2), (3, 3), (4, 4) for count 2, 4, 9, 16;
    cell_w = 1536 // cols, cell_h = 1080 // rows; tile i has x = cell_w * (i % cols) + 2,
    y = cell_h * (i // cols) + 2, w = cell_w - 4, h = cell_h - 4. So 2 -> 764 x 1076 boxes side
    by side, 4 -> 764 x 536, 9 -> 508 x 356 (the 3 x 3 layout of LESSON.md), 16 -> 380 x 266.
    The boxes lie inside the 1536 x 1080 video area, do not overlap, and are separated by 4 px
    of black (2 px each side of a cell edge). A tile's content is fitted into its box keeping
    its aspect and centred; the rest of the box is black."""
    if isinstance(count, bool) or count not in GRID_COUNTS:
        raise ValueError(f"grid_tile_rects: count must be 2, 4, 9 or 16, got {count!r}")
    cols, _, cell_w, cell_h = _grid_size(count)
    return [(cell_w * (i % cols) + 2, cell_h * (i // cols) + 2, cell_w - 4, cell_h - 4)
            for i in range(count)]


def _check_clip_ref(segment, key, where):
    r"""\brief Checks segment[key] is {"file", "in_ms"} like a grid tile."""
    clip_where = f"{where}.{key}"
    _object(segment[key], clip_where)
    _keys(segment[key], clip_where, ("file", "in_ms"))
    _require(_is_file(segment[key]["file"]), clip_where, "file", "a file name ending in .mp4")
    _require(_is_int(segment[key]["in_ms"]) and segment[key]["in_ms"] >= 0, clip_where, "in_ms",
             "a non-negative integer")


def _check_design(segment, where):
    r"""\brief Checks a design segment (keys already checked) as load_lesson documents; raises
    LessonError on the first violation."""
    design_where = f"{where}.design"
    design = segment["design"]
    _object(design, design_where)
    _keys(design, design_where, ("heading", "lines"))
    _require(_text(design["heading"]), design_where, "heading", TEXT_WHAT)
    if text_width(design["heading"], DESIGN_HEADING["px"], False) > DESIGN_HEADING["width"]:
        raise LessonError(f"{design_where}: heading is wider than {DESIGN_HEADING['width']} px")
    lines = design["lines"]
    _require(isinstance(lines, list) and 1 <= len(lines) <= DESIGN_LINE["limit"], design_where,
             "lines", f"a list of 1 to {DESIGN_LINE['limit']} lines")
    for j, entry in enumerate(lines):
        line_where = f"{design_where}.lines[{j}]"
        if isinstance(entry, str):
            _require(_text(entry), design_where, f"lines[{j}]", TEXT_WHAT)
            continue
        if not isinstance(entry, dict):
            raise LessonError(f"{line_where}: must be a text or an object")
        _keys(entry, line_where, ("text",), ("level", "accent"))
        _require(_text(entry["text"]), line_where, "text", TEXT_WHAT)
        if "level" in entry:
            _require(_is_int(entry["level"]) and entry["level"] in (0, 1), line_where, "level",
                     "0 or 1")
        if "accent" in entry:
            _require(_text(entry["accent"]), line_where, "accent", TEXT_WHAT)
    placed = _design_lines(design)
    if placed[-1][3] > DESIGN_LINE["last"]:
        raise LessonError(f"{design_where}: lines run past baseline {DESIGN_LINE['last']}")
    for j, (text, level, accent, _) in enumerate(placed):
        style = DESIGN_LEVEL[level]
        right = style["x"] + text_width(text, style["px"], style["bold"])
        if accent is not None:
            right = _design_accent_x(text, level) + text_width(accent, style["px"],
                                                               style["bold"])
        if right > DESIGN_LINE["right"]:
            raise LessonError(f"{design_where}.lines[{j}]: ends past x {DESIGN_LINE['right']}")
    _check_clip_ref(segment, "left", where)
    _check_clip_ref(segment, "right", where)
    _require(_is_int(segment["duration_ms"]) and segment["duration_ms"] > 0, where,
             "duration_ms", "a positive integer")
    _check_hold(segment, where)


def _check_callouts(segment, where):
    r"""\brief Checks a split's "callouts" list as load_lesson documents; raises LessonError on
    the first violation."""
    callouts = segment["callouts"]
    _require(isinstance(callouts, list) and 1 <= len(callouts) <= CALLOUT["limit"], where,
             "callouts", f"a list of 1 to {CALLOUT['limit']} callouts")
    previous_end = None
    for j, callout in enumerate(callouts):
        callout_where = f"{where}.callouts[{j}]"
        _object(callout, callout_where)
        _keys(callout, callout_where, ("text", "from_ms", "to_ms"))
        _require(_text(callout["text"]), callout_where, "text", TEXT_WHAT)
        width = text_width(callout["text"], CALLOUT["px"], True)
        if width > CALLOUT["width"]:
            raise LessonError(f"{callout_where}: text is {width:g} px wide, over "
                              f"{CALLOUT['width']}")
        start, end = callout["from_ms"], callout["to_ms"]
        if not (_is_int(start) and _is_int(end)
                and segment["in_ms"] <= start < end <= segment["out_ms"]):
            raise LessonError(f"{callout_where}: from_ms and to_ms must be integers with in_ms <= "
                              "from_ms < to_ms <= out_ms")
        if previous_end is not None and start < previous_end:
            raise LessonError(f"{callout_where}: starts before the previous callout ends")
        previous_end = end


def _check_blackout(segment, where):
    r"""\brief Checks a split's "blackout" as load_lesson documents; raises LessonError on the
    first violation."""
    blackout = segment["blackout"]
    blackout_where = f"{where}.blackout"
    _object(blackout, blackout_where)
    _keys(blackout, blackout_where, ("to_ms", "fade_ms"))
    to_ms, fade_ms = blackout["to_ms"], blackout["fade_ms"]
    if not (_is_int(to_ms) and _is_int(fade_ms) and fade_ms >= 0
            and segment["in_ms"] < to_ms and to_ms + fade_ms <= segment["out_ms"]):
        raise LessonError(f"{blackout_where}: to_ms and fade_ms must be integers with in_ms < "
                          "to_ms and to_ms + fade_ms <= out_ms, fade_ms >= 0")


def _check_table(segment, where):
    r"""\brief Checks a table segment's "table" as load_lesson documents; raises LessonError on
    the first violation."""
    table = segment["table"]
    table_where = f"{where}.table"
    _object(table, table_where)
    _keys(table, table_where, ("rows",), ("header",))
    rows = table["rows"]
    if not (isinstance(rows, list) and 1 <= len(rows) <= TABLE["rows"]
            and all(isinstance(row, list) and len(row) in TABLE["cols"]
                    and all(_text(cell) for cell in row) for row in rows)):
        raise LessonError(f"{table_where}: rows must be a list of 1 to {TABLE['rows']} rows of "
                          "2 or 3 texts")
    count = len(rows[0])
    header = table.get("header")
    if "header" in table:
        _require(isinstance(header, list) and all(_text(cell) for cell in header), table_where,
                 "header", "a list of texts")
    if any(len(row) != count for row in rows) or (header is not None and len(header) != count):
        raise LessonError(f"{table_where}: every row and the header must have the same number "
                          "of cells")
    limits = TABLE["limits"][count]
    named = ([(f"{table_where}.header", header, TABLE["header_px"], False)]
             if header is not None else [])
    named += [(f"{table_where}.rows[{r}]", row, TABLE["px"], True) for r, row in enumerate(rows)]
    for name, row, px, bold_last in named:
        for c, cell in enumerate(row):
            width = text_width(cell, px, bold_last and c == count - 1)
            if width > limits[c]:
                raise LessonError(f"{name}[{c}]: {cell} is {width:g} px wide, over {limits[c]}")
    _require(_is_int(segment["duration_ms"]) and segment["duration_ms"] > 0, where,
             "duration_ms", "a positive integer")


def _check_say(block, where, narrated):
    r"""\brief Checks an optional "say" of `block`: "lesson: say needs narration" when the lesson
    is not narrated, "<where>: say must be a text or \"\"" when it is neither a text nor ""."""
    if "say" not in block:
        return
    if not narrated:
        raise LessonError("lesson: say needs narration")
    _require(block["say"] == "" or _text(block["say"]), where, "say", SAY_WHAT)


def _check_hold(segment, where):
    r"""\brief Checks an optional hold_ms is an int >= 0."""
    if "hold_ms" in segment:
        hold = segment["hold_ms"]
        if not (_is_int(hold) and hold >= 0):
            raise LessonError(f"{where}: hold_ms must be a non-negative integer")


def _check_segment(segment, where, points, narrated=True):
    _object(segment, where)
    kind = [k for k in ("split", "grid", "design", "table", "card") if k in segment]
    common = ("point", "body")
    if len(kind) != 1:
        _keys(segment, where, (), ("split", "grid", "design", "table", "card", "left", "right",
                                   "in_ms",
                                   "out_ms", "duration_ms", *common, "note", "hold_ms", "marks",
                                   "pointers", "boxes", "spotlights", "callouts", "blackout",
                                   "say"))
        raise LessonError(f"{where}: exactly one of split, grid, design, table")
    if kind[0] == "card":
        _keys(segment, where, ("card", "duration_ms"), ("hold_ms",))
        _require(_text(segment["card"]), where, "card", TEXT_WHAT)
        problem = alphabet.check_text(segment["card"])
        if problem is not None:
            raise LessonError(f"{where}.card: {problem}")
        scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE
        if alphabet.layout(segment["card"], 0.0, 0.0)[1] * scale > CARD_TEXT["width"]:
            raise LessonError(f"{where}.card is wider than {CARD_TEXT['width']} px")
        _require(_is_int(segment["duration_ms"]) and segment["duration_ms"] > 0, where,
                 "duration_ms", "a positive integer")
        _check_hold(segment, where)
        return
    if kind[0] == "design":
        _keys(segment, where, ("design", "left", "right", "duration_ms"), ("hold_ms", "say"))
        _check_design(segment, where)
        _check_say(segment, where, narrated)
        return
    if kind[0] == "split":
        _keys(segment, where, ("split", "in_ms", "out_ms", *common),
              ("note", "hold_ms", "marks", "pointers", "boxes", "spotlights", "callouts",
               "blackout", "say"))
        _require(_is_file(segment["split"]), where, "split", "a file name ending in .mp4")
        _require(_is_int(segment["in_ms"]) and segment["in_ms"] >= 0, where, "in_ms",
                 "a non-negative integer")
        _require(_is_int(segment["out_ms"]) and segment["out_ms"] > segment["in_ms"], where,
                 "out_ms", "an integer above in_ms")
    elif kind[0] == "table":
        _keys(segment, where, ("table", "duration_ms", *common), ("note", "hold_ms", "say"))
        _check_table(segment, where)
    else:
        _keys(segment, where, ("grid", "duration_ms", *common), ("note", "hold_ms", "say"))
        grid = segment["grid"]
        _require(isinstance(grid, list) and len(grid) in GRID_COUNTS, where, "grid",
                 "a list of 2, 4, 9 or 16 tiles")
        for j, tile in enumerate(grid):
            tile_where = f"{where}.grid[{j}]"
            if tile == "U":
                continue
            if not isinstance(tile, dict):
                raise LessonError(f"{tile_where}: must be \"U\" or an object")
            _keys(tile, tile_where, ("file", "in_ms"), ("still",))
            _require(_is_file(tile["file"]), tile_where, "file", "a file name ending in .mp4")
            _require(_is_int(tile["in_ms"]) and tile["in_ms"] >= 0, tile_where, "in_ms",
                     "a non-negative integer")
            _require(isinstance(tile.get("still", False), bool), tile_where, "still",
                     "true or false")
        _require(_is_int(segment["duration_ms"]) and segment["duration_ms"] > 0, where,
                 "duration_ms", "a positive integer")
    _require(_is_int(segment["point"]) and 1 <= segment["point"] <= len(points), where,
             "point", f"an integer from 1 to {len(points)}")
    _check_field(segment, where, "body", BODY)
    if "note" in segment:
        _check_field(segment, where, "note", NOTE)
    _check_hold(segment, where)
    if "marks" in segment:
        _check_marks(segment, where)
    placed = _panel_lines(points[segment["point"] - 1], segment["body"], segment.get("note"),
                          where)
    if placed[-1][3] > PANEL_BOTTOM:
        raise LessonError(f"{where}: panel text runs past the column's bottom")
    if "pointers" in segment:
        _check_pointers(segment, where, placed[-1][3])
    if "boxes" in segment:
        _check_boxes(segment, where)
    if "spotlights" in segment:
        _check_spotlights(segment, where)
    if "callouts" in segment:
        _check_callouts(segment, where)
    if "blackout" in segment:
        _check_blackout(segment, where)
    _check_say(segment, where, narrated)


def _check_coda(lesson):
    r"""\brief Checks the lesson's "coda" as load_lesson documents; raises LessonError on the
    first violation."""
    if "outro" in lesson:
        raise LessonError("lesson: outro and coda exclude each other")
    coda = lesson["coda"]
    _require(isinstance(coda, list) and 1 <= len(coda) <= CODA_LIMIT, "lesson", "coda",
             f"a list of 1 to {CODA_LIMIT} design segments")
    for j, entry in enumerate(coda):
        where = f"coda[{j}]"
        _object(entry, where)
        _keys(entry, where, ("design", "left", "right", "duration_ms"), ("hold_ms", "say"))
        _check_design(entry, where)
        _check_say(entry, where, lesson.get("narration", True))


def _check_outro(outro):
    r"""\brief Checks the lesson's "outro" block as load_lesson documents; raises LessonError on
    the first violation."""
    _object(outro, "outro")
    _keys(outro, "outro", ("title", "clips"))
    _require(_text(outro["title"]), "outro", "title", TEXT_WHAT)
    problem = alphabet.check_text(outro["title"])
    if problem is not None:
        raise LessonError(f"outro: title: {problem}")
    clips = outro["clips"]
    _require(isinstance(clips, list) and 1 <= len(clips) <= OUTRO_CLIP_LIMIT, "outro", "clips",
             f"a list of 1 to {OUTRO_CLIP_LIMIT} clips")
    for j, clip in enumerate(clips):
        where = f"outro.clips[{j}]"
        _object(clip, where)
        _keys(clip, where, ("file", "in_ms", "out_ms"))
        _require(_is_file(clip["file"]), where, "file", "a file name ending in .mp4")
        _require(_is_int(clip["in_ms"]) and clip["in_ms"] >= 0, where, "in_ms",
                 "a non-negative integer")
        _require(_is_int(clip["out_ms"]) and clip["out_ms"] > clip["in_ms"], where, "out_ms",
                 "an integer above in_ms")


def load_lesson(path, point_limit=POINT_LIMIT):
    r"""\brief The lesson file at `path`, checked, as a dict.
    \detail Format (no other key at any level; bool is not an int):
    {"logo_from": one of assemble.LOGO_FROM, "kicker": text, "title": text,
     "points": list of 1..point_limit texts,
     "segments": non-empty list of
        {"split": file, "in_ms": int >= 0, "out_ms": int > in_ms, "point": int 1..len(points),
         "body": text or lines, "note"?: text or lines, "hold_ms"?: int >= 0,
         "marks"?: list of {"from_ms": int, "to_ms": int, "kind": "fast" | "slow",
                            "label": text of at most 6 characters},
         "pointers"?: list, "boxes"?: list (below)}
      or {"design": ..., "left": ..., "right": ..., "duration_ms": ..., "hold_ms"?: ...} (below)
      or {"card": text, "duration_ms": int > 0, "hold_ms"?: int >= 0}: the text is checked
          after its key check as TEXT_WHAT, then alphabet.check_text (a refusal gives
          "<where>.card: <message>"), then its width at the card scale (card_svg) against 1600 px
          ("<where>.card is wider than 1600 px"); a missing duration_ms gives "<where>:
          duration_ms is required"
      or {"grid": list of 2, 4, 9 or 16 entries, each "U" or {"file": file, "in_ms": int >= 0,
          "still"?: bool}, "duration_ms": int > 0, "point": ..., "body": ..., "note"?: ..., "hold_ms"?: ...}
          (a grid takes no "marks": the unknown-key message; a grid that is not a list of 2, 4,
          9 or 16 tiles gives "<where>: grid must be a list of 2, 4, 9 or 16 tiles"; a tile's "still"
          that is not a bool gives "<where>.grid[<j>]: still must be true or false", after
          in_ms; a design side with "still" gives "<where>.left: unknown key 'still'", or
          right),
     "summary_ms": int > 0,
     "summary": list of 1..6 {"key": text, "body": text},
     "outro"?: {"title": text, "clips": list of 1..OUTRO_CLIP_LIMIT
                {"file": file, "in_ms": int >= 0, "out_ms": int > in_ms}},
     "coda"?: list of 1..2 design segments}.
    A text is a str of printable ASCII characters (space to '~') with at least one that is not a
    space; anything else gives "<where>: <key> must be a non-empty string of printable ASCII, not
    only spaces" ("lesson: points must be a list of 1 to <point_limit> texts" for points).
    Lines are a list of 1..6 entries, each a text drawn as one panel line, in order, never
    wrapped, or exactly "" (a blank line that takes a line's place and draws nothing), the first
    and the last a text; a body or note that is neither a text nor such a list (a list entry
    that is neither a text nor "" counts, and so does a blank first or last entry) gives
    "<where>: <key> must be a text or a list of 1 to 6 lines, blank lines only between texts",
    and a text line whose
    text_width (regular, at the field's size: body 30 px, note 26 px) exceeds 328 px gives
    "<where>: <key> line <j> is wider than 328 px" (j 0-based). hold_ms that is not an int >= 0
    gives "<where>: hold_ms must be a non-negative integer". Marks: "<where>: marks must be a
    list" when not a list (an empty list is allowed); per mark, "<where>.marks[<j>]: must be
    an object", its unknown and required keys as for any level, then "kind must be fast or
    slow", "label must be a text of at most 6 characters", "from_ms and to_ms must be
    integers with in_ms <= from_ms < to_ms <= out_ms" (the split's in_ms and out_ms), and
    "starts before the previous mark ends" (from_ms below the previous mark's to_ms), each
    after "<where>.marks[<j>]: ".
    kicker and title are each checked with alphabet.check_text right after their text check
    (kicker first); a refusal gives "lesson: kicker: <message>" or "lesson: title: <message>".
    A file is a non-empty str without "/" or "\\", ending in ".mp4". A segment has exactly one of
    "split", "grid", "design", "table" and "card". Text fit, checked with the panel and summary rules of LESSON.md: each
    segment's panel (its point's keyword, its body and its note, a text wrapped by wrap_text at
    328 px and a list taking one line per entry) ends at a baseline <= 1040; each summary key
    has at most 19 characters and a text_width (48 px bold) of at most 520 px, each body at
    most 52 characters and a text_width (38 px regular) of at most 1000 px.
    The optional "outro" is checked after summary, in this order: "outro: must be an object"; its
    keys (unknown first, then required) with <where> "outro"; "outro: title must be a non-empty
    string of printable ASCII, not only spaces"; alphabet.check_text(title), a refusal giving
    "outro: title: <message>"; "outro: clips must be a list of 1 to 4 clips"; per clip j (0-based,
    <where> "outro.clips[<j>]"): "<where>: must be an object", its keys, "<where>: file must be a
    file name ending in .mp4", "<where>: in_ms must be a non-negative integer", "<where>: out_ms
    must be an integer above in_ms". A lesson without "outro" loads as before.
    Checked in document order: the top-level keys (unknown first, then required), logo_from,
    kicker, title, points, segments (each: unknown keys, its kind, required keys, then its
    values: the kind's values (the tiles row-major), point, body, note, hold_ms, marks, then its
    panel fit), summary_ms, summary
    (each row: keys, key, body, key length, key width, body length, body width).
    Raises LessonError on the first violation, messages "<path>: cannot read
    (<reason>)", "<path>: invalid JSON (<detail>)", "<where>: must be an object" (a level that is
    not an object; for a tile "<where>: must be \"U\" or an object"), "<where>: unknown key
    '<key>'", "<where>: <key> is required", "<where>: <key> must be <what>", "<where>: exactly
    one of split, grid, design, table", the wrap_text message, "<where>: panel text runs past the column's
    bottom", "<where>: key is longer than 19 characters", "<where>: key is wider than 520 px",
    "<where>: body is longer than 52 characters", "<where>: body is wider than 1000 px";
    <where> is "lesson", "segments[<i>]", "segments[<i>].grid[<j>]", "summary[<i>]" (0-based),
    "outro" or "outro.clips[<j>]".
    A segment has exactly one of "split", "grid", "design", "table", "card" (else "<where>:
    exactly one of split, grid, design, table", after the unknown-key check over every key any kind takes).
    Pointers (split only, optional, checked after the panel fit): "pointers" a list of 1..2
    (else "<where>: pointers must be a list of 1 to 2 pointers"); per pointer, where
    "<where>.pointers[<j>]": must be an object; keys "y" and "text"; "y must be an integer";
    "text must be a text or a list of 1 to 2 lines"; "text line <n> is wider than 328 px"
    (text_width at 26 px regular > POINTER_TEXT_W); "y must be at least <m>" with m the last
    panel baseline + 41 for the first pointer and the previous pointer's last baseline + 41
    after it (a pointer's last baseline is y + 9 + 32 per further line); "text runs past the
    column's bottom" (last baseline > 1040).
    Boxes (split only, optional, after pointers): "boxes" a list of 1..8 (else "<where>: boxes
    must be a list of 1 to 8 boxes"); per box, where "<where>.boxes[<j>]": must be an object;
    keys "x", "y", "w", "h", "from_ms", "to_ms", each "<name> must be an integer"; "must lie
    inside the 1536x1080 video area with w and h at least 8" unless x >= 0, y >= 0, w >= 8,
    h >= 8, x + w <= 1536, y + h <= 1080; "from_ms and to_ms must be integers with in_ms <=
    from_ms < to_ms <= out_ms". Boxes may overlap in time and space.
    Spotlights (split only, optional, after boxes): "spotlights" a list of 1..4 (else "<where>:
    spotlights must be a list of 1 to 4 spotlights"); per spotlight, where
    "<where>.spotlights[<j>]": must be an object; keys "x", "y", "w", "h", "from_ms", "to_ms",
    each "<name> must be an integer"; "must lie inside the 1536x1080 video area with w and h at
    least 8" unless x >= 0, y >= 0, w >= 8, h >= 8, x + w <= 1536, y + h <= 1080; "from_ms and
    to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"; "starts before the previous
    spotlight ends" when from_ms < the previous entry's to_ms (touching is allowed).
    A grid or design segment with "pointers", "boxes", "spotlights" (or a design segment with "point",
    "body", "note", "marks") gives "<where>: unknown key '<k>'".
    Design segments {"design": {"heading": text, "lines": 1..6 entries}, "left": {"file",
    "in_ms"}, "right": {"file", "in_ms"}, "duration_ms": int > 0, "hold_ms"?: int >= 0}, checked
    in this order: keys; "<where>.design: must be an object", its keys ("heading", "lines");
    "<where>.design: heading must be ..." (a text); "<where>.design: heading is wider than
    1600 px" (32 px regular); "<where>.design: lines must be a list of 1 to 6 lines"; per entry
    j a text ("<where>.design: lines[<j>] must be ...") or an object where
    "<where>.design.lines[<j>]" ("must be a text or an object" otherwise) with "text"
    (required), "level" 0 or 1 ("level must be 0 or 1"), "accent" (a text); then
    "<where>.design: lines run past baseline 500" (the layout of design_svg);
    "<where>.design.lines[<j>]: ends past x 1760" (the text's right end, or the accent's when
    it has one); "left", then "right", each as a grid tile with where "<where>.left" /
    "<where>.right"; duration_ms; hold_ms.
    Coda (top level, optional, after outro): with "outro" present "lesson: outro and coda
    exclude each other"; "lesson: coda must be a list of 1 to 2 design segments"; each entry
    j with where "coda[<j>]": must be an object; keys of a design segment (a "split" or
    "grid" key is an unknown key); then the design checks above.
    Narration (optional): top-level "narration" true or false (else "lesson: narration must be
    true or false", right after the top-level keys); "title_say" (top level, after kicker and
    title) and "say" (on a split, grid or design segment, a coda entry and a summary row,
    checked last at its level) each a text or exactly "" (else "<where>: <key> must be a text
    or \"\""); either present while narration is false gives "lesson: say needs
    narration" before its value is checked. "narration" defaults to true.
    Callouts (split only, optional, after spotlights): "callouts" a list of 1..8 (else
    "<where>: callouts must be a list of 1 to 8 callouts"); per callout, where
    "<where>.callouts[<j>]": must be an object; keys "text", "from_ms", "to_ms"; "text must be
    a non-empty string of printable ASCII, not only spaces"; "text is <w> px wide, over 1400"
    (text_width at 72 px bold); "from_ms and to_ms must be integers with in_ms <= from_ms <
    to_ms <= out_ms"; "starts before the previous callout ends" (touching is allowed).
    Blackout (split only, optional, after callouts): "blackout" an object (where
    "<where>.blackout") with keys "to_ms" and "fade_ms"; "<where>.blackout: to_ms and fade_ms
    must be integers with in_ms < to_ms and to_ms + fade_ms <= out_ms, fade_ms >= 0".
    Table segments {"table": {"rows": list of 1..9 lists of 2 or 3 texts, "header"?: list of
    texts}, "duration_ms": int > 0, "point", "body", "note"?, "hold_ms"?, "say"?}, checked
    after the keys: "<where>.table: must be an object", its keys; "<where>.table: rows must be
    a list of 1 to 9 rows of 2 or 3 texts"; "<where>.table: header must be a list of texts";
    "<where>.table: every row and the header must have the same number of cells"; per cell,
    header first, then rows in order, "<where>.table.rows[<r>][<c>]: <text> is <w> px wide,
    over <limit>" ("<where>.table.header[<c>]" for the header; text_width at 38 px, the last
    column bold, header cells at 26 px regular; limits with 2 columns 1000, 300, with 3
    columns 620, 440, 300); "<where>: duration_ms must be a positive integer"; then point,
    body, note, hold_ms, panel fit and say as for a grid. A table segment takes no "marks",
    "pointers", "boxes", "spotlights", "callouts" or "blackout", and a grid or design segment
    no "callouts" or "blackout" (the unknown-key message). With a table kind, the kind message
    is "<where>: exactly one of split, grid, design, table"."""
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
          ("logo_from", "kicker", "title", "points", "segments", "summary_ms", "summary"),
          ("outro", "coda", "narration", "title_say"))
    narrated = lesson.get("narration", True)
    _require(isinstance(narrated, bool), "lesson", "narration", "true or false")
    _require(isinstance(lesson["logo_from"], str) and lesson["logo_from"] in assemble.LOGO_FROM,
             "lesson", "logo_from", "one of " + ", ".join(assemble.LOGO_FROM))
    for key in ("kicker", "title"):
        _require(_text(lesson[key]), "lesson", key, TEXT_WHAT)
        problem = alphabet.check_text(lesson[key])
        if problem is not None:
            raise LessonError(f"lesson: {key}: {problem}")
    if "title_say" in lesson:
        if not narrated:
            raise LessonError("lesson: say needs narration")
        _require(lesson["title_say"] == "" or _text(lesson["title_say"]), "lesson", "title_say",
                 SAY_WHAT)
    points = lesson["points"]
    _require(isinstance(points, list) and 1 <= len(points) <= point_limit
             and all(_text(p) for p in points), "lesson", "points",
             f"a list of 1 to {point_limit} texts")
    segments = lesson["segments"]
    _require(isinstance(segments, list) and segments, "lesson", "segments", "a non-empty list")
    for i, segment in enumerate(segments):
        _check_segment(segment, f"segments[{i}]", points, narrated)
    _require(_is_int(lesson["summary_ms"]) and lesson["summary_ms"] > 0, "lesson", "summary_ms",
             "a positive integer")
    rows = lesson["summary"]
    _require(isinstance(rows, list) and 1 <= len(rows) <= POINT_LIMIT, "lesson", "summary",
             f"a list of 1 to {POINT_LIMIT} rows")
    for i, row in enumerate(rows):
        where = f"summary[{i}]"
        _object(row, where)
        _keys(row, where, ("key", "body"), ("say",))
        _require(_text(row["key"]), where, "key", TEXT_WHAT)
        _require(_text(row["body"]), where, "body", TEXT_WHAT)
        _check_say(row, where, narrated)
        for name, style, bold in (("key", SUMMARY_KEY, True), ("body", SUMMARY_BODY, False)):
            if len(row[name]) > style["chars"]:
                raise LessonError(f"{where}: {name} is longer than {style['chars']} characters")
            if text_width(row[name], style["px"], bold) > style["width"]:
                raise LessonError(f"{where}: {name} is wider than {style['width']} px")
    if "outro" in lesson:
        _check_outro(lesson["outro"])
    if "coda" in lesson:
        _check_coda(lesson)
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


def panel_svg(point, count, keyword, body, note, pointers=()):
    r"""\brief The 384x1080 info panel of one split or grid segment as an SVG string.
    \detail Black background; the counter "<point> / <count>" (x 28, baseline 120, 24 px,
    #808890); the keyword wrapped at 40 px bold in #8fd6a0 (first baseline 190, 50 px pitch);
    the body wrapped at 30 px in #ffffff (first baseline 64 below the last keyword baseline,
    42 px pitch); the note, when not None, wrapped at 26 px in #b0b8c0 (first baseline 72 below
    the last body baseline, 36 px pitch). A text body or note is wrapped by wrap_text at
    328 px (measured by text_width with the Noto Sans advances); a list body or note is drawn
    one <text> per entry, in list order, never wrapped, at the same places wrapped lines take; a ""
    entry takes its line's place and pitch and emits no <text>.
    All lines at x 28, font-family sans-serif, in that order.
    Then, for each pointer {"y", "text"} of `pointers` in order: a #8fd6a0 <polygon> with the
    points (0, y), (14, y - 8), (14, y + 8), a 2 px #8fd6a0 <line> from (0, y) to (36, y), and
    the text's lines (one for a string, the list's entries in order) as <text> at x 44, 26 px
    regular #ffffff, first baseline y + 9, 32 px pitch, never wrapped.
    \pre the texts and pointers passed load_lesson's checks. Pure."""
    parts = [_svg_text(PANEL_X, COUNTER["baseline"], COUNTER, False, f"{point} / {count}")]
    for style, bold, line, y in _panel_lines(keyword, body, note, "panel"):
        if line == "":
            continue
        parts.append(_svg_text(PANEL_X, y, style, bold, line))
    p = POINTER
    for pointer in pointers:
        y = pointer["y"]
        parts.append(f'<polygon points="0,{y} {p["tri_w"]},{y - p["tri_h"]} '
                     f'{p["tri_w"]},{y + p["tri_h"]}" fill="{GREEN}"/>')
        parts.append(f'<line x1="0" y1="{y}" x2="{p["line_end"]}" y2="{y}" stroke="{GREEN}" '
                     f'stroke-width="{p["line_px"]}"/>')
        for n, line in enumerate(_pointer_lines(pointer)):
            parts.append(_svg_text(p["x"], y + p["first"] + n * p["pitch"], p, False, line))
    return _svg(PANEL_W, FRAME_H, parts)


def design_svg(design):
    r"""\brief The 1920x540 top half of a design segment as an SVG string.
    \detail Black background; the heading at (160, 90), 32 px regular #808890; the lines from
    baseline 170, each later baseline 64 below the previous before a level-0 line and 54 before
    a level-1 line (a text entry is level 0); a level-0 line 48 px bold #ffffff at x 160; a
    level-1 line a "-" at x 200 in #b0b8c0 and its text at x 240, both 38 px regular, the text
    #ffffff; an accent in #8fd6a0, the same size and weight as its line, at the text's x +
    text_width(text) + text_width(" "). All <text> elements, font-family sans-serif, heading
    first, then per line the dash (level 1), the text and the accent.
    \pre `design` passed load_lesson's checks. Pure."""
    parts = [_svg_text(DESIGN_HEADING["x"], DESIGN_HEADING["baseline"], DESIGN_HEADING, False,
                       design["heading"])]
    for text, level, accent, y in _design_lines(design):
        style = DESIGN_LEVEL[level]
        if level == 1:
            parts.append(_svg_text(style["dash_x"], y,
                                   {"px": style["px"], "colour": style["dash_colour"]}, False,
                                   "-"))
        parts.append(_svg_text(style["x"], y, {"px": style["px"], "colour": "#ffffff"},
                               style["bold"], text))
        if accent is not None:
            parts.append(_svg_text(f"{_design_accent_x(text, level):.2f}", y,
                                   {"px": style["px"], "colour": GREEN}, style["bold"], accent))
    return _svg(FRAME_W, DESIGN_H, parts)


def summary_svg(title, rows):
    r"""\brief The 1920x1080 summary card as an SVG string: the heading "<title> in Unbound" in
    the unbound lettering and one row per {"key", "body"} of `rows`.
    \detail Black background. The heading is make_title.line_svg(f"{title} in Unbound", uid,
    box, scale, make_logo.SMALL_OUTLINE, "#ffffff") with scale = make_title.PX_PER_UNIT_AT_1080
    * make_title.TAGLINE_SCALE and box = make_title.line_box(x, 150, scale, total), total being
    alphabet.layout's width of the heading and x putting (box left + box right) / 2 at 960; the
    document's defs hold make_logo.glow_filter("title") and the line's defs. The heading is not
    a <text> element.
    Row k (0-based) of n sits at baseline 300 + k * pitch, pitch 180 for n <= 4 else
    floor(660 / (n - 1)), so the last baseline is at most 960; above it a 1600 x 2 rule at
    x 160, y = baseline - round(pitch * 7 / 18), #303840; the key at x 200, 48 px bold #8fd6a0
    (load_lesson keeps it within 520 px, ending at least 40 px before the body); the body at
    x 760, 38 px #ffffff (within 1000 px, so inside x 1760).
    \pre 1 <= len(rows) <= 6; alphabet.check_text(title) is None; the row texts passed
    load_lesson's fit check. Pure."""
    heading = f"{title} in Unbound"
    scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE
    total = alphabet.layout(heading, 0.0, 0.0)[1]
    x = SUMMARY_HEADING["x"] - total * scale / 2
    box = make_title.line_box(x, SUMMARY_HEADING["baseline"], scale, total)
    defs, line = make_title.line_svg(heading, "heading", box, scale, make_logo.SMALL_OUTLINE,
                                     "#ffffff")
    parts = [f'<defs>{make_logo.glow_filter("title")}{"".join(defs)}</defs>', line]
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


def card_svg(text):
    r"""\brief The 1920x1080 card of a "card" segment as an SVG string: black, `text` in the
    unbound lettering.
    \detail make_title.line_svg(text, "card", box, scale, make_logo.SMALL_OUTLINE, "#ffffff") with
    scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE and box =
    make_title.line_box(x, 560, scale, total), total = alphabet.layout(text, 0.0, 0.0)[1] and x
    putting the box centre at 960; defs hold make_logo.glow_filter("title") and the line's defs.
    The text is not a <text> element.
    \pre alphabet.check_text(text) is None and total * scale <= 1600. Pure."""
    scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE
    total = alphabet.layout(text, 0.0, 0.0)[1]
    x = CARD_TEXT["x"] - total * scale / 2
    box = make_title.line_box(x, CARD_TEXT["baseline"], scale, total)
    defs, line = make_title.line_svg(text, "card", box, scale, make_logo.SMALL_OUTLINE, "#ffffff")
    return _svg(FRAME_W, FRAME_H,
                [f'<defs>{make_logo.glow_filter("title")}{"".join(defs)}</defs>', line])


def _still_command(png, length_ms, out):
    r"""\brief The ffmpeg argv rendering a silent still card to a 60 fps mp4 of length_ms: the PNG
    looped with silence (anullsrc), AAC 48 kHz stereo, H.264 yuv420p at
    assemble.OUTPUT["crf"]."""
    length = length_ms / 1000
    return ["ffmpeg", "-y", "-v", "error", "-loop", "1", "-t", f"{length + 1}", "-i", str(png),
            "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-filter_complex",
            f"[0:v]fps=60,setsar=1,format=yuv420p[v];[1:a]atrim=duration={length}[a]",
            "-map", "[v]", "-map", "[a]", "-t", f"{length}", "-r", "60", "-c:v", "libx264",
            "-pix_fmt", "yuv420p", "-crf", str(assemble.OUTPUT["crf"]), "-c:a", "aac",
            "-ar", "48000", "-ac", "2", str(out)]


def mark_svg(kind, label):
    r"""\brief A 320x80 speed mark as an SVG string with a transparent background (no
    background rect).
    \detail For "fast" two right-pointing triangles, each 40 wide and 48 tall, the second's
    base at the first's tip (the fast-forward symbol); for "slow" one such triangle and a
    12 x 48 bar 8 px to its right (the step symbol). Then `label` in 40 px bold sans-serif,
    text-anchor end at x 300, 12 px after the symbol (the label's width by text_width, bold).
    Symbol and label are #ffffff in one group of opacity 0.85, the symbol spanning y 16-64 and
    the label's baseline at y 54, both centred on y 40. The group also carries stroke #000000,
    stroke-width 4, stroke-linejoin round and paint-order stroke: every shape and the label get
    a 2 px dark rim outside their white fill.
    \pre kind in ("fast", "slow"); label passed load_lesson's mark check. Pure."""
    m = MARK
    right = m["label_end"] - text_width(label, m["label_px"], True) - m["gap"]
    top = (m["h"] - m["tri_h"]) / 2
    bottom = top + m["tri_h"]

    def triangle(x0):
        return (f'<path d="M {x0:.2f} {top:.2f} L {x0 + m["tri_w"]:.2f} {m["h"] / 2:.2f} '
                f'L {x0:.2f} {bottom:.2f} Z"/>')

    if kind == "fast":
        symbol = triangle(right - 2 * m["tri_w"]) + triangle(right - m["tri_w"])
    else:
        x0 = right - m["tri_w"] - m["bar_gap"] - m["bar_w"]
        symbol = (triangle(x0) + f'<rect x="{right - m["bar_w"]:.2f}" y="{top:.2f}" '
                  f'width="{m["bar_w"]}" height="{m["tri_h"]}"/>')
    baseline = m["h"] / 2 + round(m["label_px"] * 0.7 / 2)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {m["w"]} {m["h"]}" '
            f'width="{m["w"]}" height="{m["h"]}">'
            f'<g fill="#ffffff" opacity="{m["opacity"]}" stroke="#000000" stroke-width="4" '
            f'stroke-linejoin="round" paint-order="stroke">{symbol}'
            f'<text x="{m["label_end"]}" y="{baseline:g}" font-family="sans-serif" '
            f'font-size="{m["label_px"]}" font-weight="bold" text-anchor="end">'
            f'{escape(label)}</text></g></svg>\n')


def callout_svg(text):
    r"""\brief The 1536x200 transparent SVG (no background rect) of one callout: `text` in 72 px
    bold sans-serif, fill #ffffff over a 6 px #000000 stroke (paint-order stroke, so the stroke
    lies under the fill), text-anchor middle at x 768, baseline y 160.
    \pre text passed load_lesson's callout check. Pure."""
    c = CALLOUT
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {c["w"]} {c["h"]}" '
            f'width="{c["w"]}" height="{c["h"]}">'
            f'<text x="{c["x"]}" y="{c["baseline"]}" font-family="sans-serif" '
            f'font-size="{c["px"]}" font-weight="bold" fill="#ffffff" stroke="#000000" '
            f'stroke-width="{c["stroke"]}" paint-order="stroke" '
            f'text-anchor="middle">{escape(text)}</text></svg>\n')


def table_svg(table):
    r"""\brief The 1536x1080 black SVG of a table segment's "table".
    \detail The header (when present) at baseline 190, 26 px regular #808890; row r (0-based) at
    baseline 260 + 80 r, 38 px; above every row a 1344 x 2 rule #303840 at x 96, its top 52 px
    above the row's baseline. Column 0 is left-aligned at x 96 (rows white regular); with 3
    columns the middle one is left-aligned at x 760 (rows #b0b8c0 regular); the last column is
    right-aligned (text-anchor end) at x 1440 (rows #8fd6a0 bold). Header cells take their
    column's position and anchor.
    \pre table passed load_lesson. Pure."""
    t = TABLE
    count = len(table["rows"][0])
    columns = [(t["left"], "start", "#ffffff", False)]
    if count == 3:
        columns.append((t["middle"], "start", t["middle_colour"], False))
    columns.append((t["right"], "end", GREEN, True))
    parts = []
    if "header" in table:
        style = {"px": t["header_px"], "colour": t["header_colour"]}
        for cell, (x, anchor, _, _) in zip(table["header"], columns):
            parts.append(_svg_text(x, t["header_baseline"], style, False, cell, anchor))
    rule = t["rule"]
    for r, row in enumerate(table["rows"]):
        y = t["first"] + t["pitch"] * r
        parts.append(f'<rect x="{rule["x"]}" y="{y - rule["above"]}" width="{rule["width"]}" '
                     f'height="{rule["height"]}" fill="{rule["colour"]}"/>')
        for cell, (x, anchor, colour, bold) in zip(row, columns):
            parts.append(_svg_text(x, y, {"px": t["px"], "colour": colour}, bold, cell, anchor))
    return _svg(VIDEO_W, FRAME_H, parts)


def _starts_run(segments, k):
    r"""\brief Whether segment k starts a run: the first, a design or card segment, the one after
    a design or card segment, or one whose point differs from the previous one's."""
    if k == 0 or any(kind in segments[i] for kind in ("design", "card") for i in (k, k - 1)):
        return True
    return segments[k]["point"] != segments[k - 1]["point"]


def _runs(segments):
    return sum(1 for k in range(len(segments)) if _starts_run(segments, k))


def sentence(text):
    r"""\brief `text` with trailing spaces removed and "." appended unless it ends in ".", "!",
    "?" or ":". Pure."""
    text = text.rstrip(" ")
    return text if text.endswith((".", "!", "?", ":")) else text + "."


def _design_sentences(design):
    r"""\brief The automatic spoken text of a design card: the sentence of each level-0 line's
    text, then of its accent when it has one, in line order, joined by one space; the heading and
    level-1 lines (with their accents) are not read; "" without a level-0 line. A string entry is
    a level-0 line. Pure."""
    parts = []
    for entry in design["lines"]:
        if isinstance(entry, str):
            parts.append(sentence(entry))
            continue
        if entry.get("level", 0) != 0:
            continue
        parts.append(sentence(entry["text"]))
        if "accent" in entry:
            parts.append(sentence(entry["accent"]))
    return " ".join(parts)


def _segment_sentences(segments, k):
    r"""\brief The automatic spoken text of split, grid or table segment k (0-based): its body's new
    lines only, as spoken_texts says (LESSON.md, "Narration"); its previous segment is the last
    one before it that is not a card."""
    segment = segments[k]
    earlier = [s for s in segments[:k] if "card" not in s]
    previous = earlier[-1] if earlier else None
    if previous is not None and ("design" in previous or previous["point"] != segment["point"]):
        previous = None
    parts = []
    body = segment["body"]
    if isinstance(body, list):
        before = previous["body"] if previous is not None else None
        new = body
        if isinstance(before, list) and body[:len(before)] == before:
            new = body[len(before):]
        parts += [sentence(line) for line in new if line != ""]
    elif previous is None or previous["body"] != body:
        parts.append(sentence(body))
    return " ".join(parts)


def spoken_texts(lesson):
    r"""\brief The narrated cards of `lesson` in timeline order as (key, text) pairs: "title",
    "segment_<k>" (k from 1, every segment), "coda_<j>" (j from 1), "summary"; text "" for a
    silent card. A card segment's text is always "". Empty list when lesson has "narration": false; a lesson without the key is
    narrated. A table segment is read like a split.
    \detail title: "title_say", else kicker + " " + title. A split, grid or table segment: its "say",
    else the sentences of its body's new lines, joined by one space (the previous segment is
    the last one before it that is not a card segment; a list body: the entries after the
    previous segment's body when that segment has the same point, is not a design
    segment and its body is a list that is a prefix of this one, otherwise all entries, ""
    entries skipped; a text body: the text unless that same-point previous segment's body is
    the same text); the point's keyword and the note are never read, and an empty result is
    a silent segment. A design segment or coda entry: its "say", else the sentences of
    each level-0 line's text and its accent when present (heading and level-1 lines unread,
    "" without a level-0 line). summary: per row its "say"
    (skipped when "") or key + ": " + body, each through sentence, joined by one space.
    \pre lesson passed load_lesson. Pure."""
    if not lesson.get("narration", True):
        return []
    texts = [("title", lesson.get("title_say", f"{lesson['kicker']} {lesson['title']}"))]
    segments = lesson["segments"]
    for k, segment in enumerate(segments):
        if "card" in segment:
            text = ""
        elif "say" in segment:
            text = segment["say"]
        elif "design" in segment:
            text = _design_sentences(segment["design"])
        else:
            text = _segment_sentences(segments, k)
        texts.append((f"segment_{k + 1}", text))
    for j, entry in enumerate(lesson.get("coda", []), start=1):
        texts.append((f"coda_{j}", entry["say"] if "say" in entry
                      else _design_sentences(entry["design"])))
    rows = []
    for row in lesson["summary"]:
        said = row.get("say", f"{row['key']}: {row['body']}")
        if said != "":
            rows.append(sentence(said))
    texts.append(("summary", " ".join(rows)))
    return texts


def narrated_card_ms(card_ms, voice_ms):
    r"""\brief max(card_ms, NARRATION_LEAD_MS + voice_ms + NARRATION_TAIL_MS), or card_ms when
    voice_ms is 0. \pre card_ms >= 0, voice_ms >= 0. Pure."""
    if voice_ms == 0:
        return card_ms
    return max(card_ms, NARRATION_LEAD_MS + voice_ms + NARRATION_TAIL_MS)


def narrated_timing(timing, lesson, voice_ms):
    r"""\brief (timing', lesson') copies with title_ms, summary_ms and every segment's and coda
    entry's hold_ms extended; voice_ms maps spoken_texts keys to measured ms (a missing key
    counts as 0). The inputs are not modified. Pure.
    \detail title_ms becomes narrated_card_ms(title_ms, voice_ms["title"]), summary_ms likewise
    with "summary". Segment k ("segment_<k>") and coda entry j ("coda_<j>") of length L (played
    span + hold_ms) get hold_ms + narrated_card_ms(L, voice) - L; the played span never
    changes, and a card that needs no extension keeps its hold_ms as it was (absent stays
    absent). Every other field, the outro included, is copied unchanged."""
    timing = copy.deepcopy(timing)
    lesson = copy.deepcopy(lesson)
    timing["title_ms"] = narrated_card_ms(timing["title_ms"], voice_ms.get("title", 0))
    lesson["summary_ms"] = narrated_card_ms(lesson["summary_ms"], voice_ms.get("summary", 0))
    cards = [(f"segment_{k}", s) for k, s in enumerate(lesson["segments"], start=1)]
    cards += [(f"coda_{j}", e) for j, e in enumerate(lesson.get("coda", []), start=1)]
    for key, card in cards:
        length = _segment_ms(card)
        extra = narrated_card_ms(length, voice_ms.get(key, 0)) - length
        if extra > 0:
            card["hold_ms"] = card.get("hold_ms", 0) + extra
    return timing, lesson


def narration_path(work, text):
    r"""\brief <work>/narration/<first 16 hex of sha1(NARRATION_VOICE + "\n" + text)>.wav.
    The key covers the voice and the text only, not NARRATION_LANG or the model. Pure."""
    digest = hashlib.sha1(f"{NARRATION_VOICE}\n{text}".encode()).hexdigest()[:16]
    return pathlib.Path(work) / "narration" / f"{digest}.wav"


# ISSUE 26-12-10-03 Lesson segments of a non-whole frame count may each come out one frame long
def expected_length_ms(timing, lesson, segment_ms, coda_ms=()):
    r"""\brief logo_ms + title_ms + sum(segment_ms) + summary_ms + ad_ms - (runs + 3) * fade_ms,
    runs = the number of segments that start a run in lesson["segments"]: the first, every
    design or card segment, every segment after one, and every segment whose point
    differs from the previous one's (without design segments: the maximal runs of equal
    "point").
    plus, when lesson has "outro", title_ms + sum(out_ms - in_ms over its clips) - 2 * fade_ms;
    plus sum(coda_ms) - len(coda_ms) * fade_ms.
    \pre segment_ms[k] is segment k's full length in ms (0-based, len(segment_ms) == number of
    segments): its played span (split out_ms - in_ms, grid, table, design and card duration_ms)
    plus its
    hold_ms (0 when absent). coda_ms[j] is coda entry j's duration_ms + hold_ms, empty without
    a coda. Pure."""
    length = (timing["logo_ms"] + timing["title_ms"] + sum(segment_ms) + lesson["summary_ms"]
              + timing["ad_ms"] - (_runs(lesson["segments"]) + 3) * timing["fade_ms"])
    if "outro" in lesson:
        clips_ms = sum(c["out_ms"] - c["in_ms"] for c in lesson["outro"]["clips"])
        length += timing["title_ms"] + clips_ms - 2 * timing["fade_ms"]
    length += sum(coda_ms) - len(coda_ms) * timing["fade_ms"]
    return length


def build_edit(timing, lesson, segment_ms, assets, coda_ms=(), narrated_cards=frozenset()):
    r"""\brief The clip_edit list {"output": assemble.OUTPUT, "clips": [...]} of the timeline.
    \pre assets maps "logo_from", "logo", "title", "summary", "ad" and "segment_<k>" (k from 1)
    to absolute paths, and also "outro_title" and "outro_<j>" (j from 1) when lesson has
    "outro", and "coda_<j>" (j from 1) for every entry of coda_ms; segment_ms and coda_ms as
    expected_length_ms.
    \detail Clips in order: logo_from (logo_hold_ms + logo_fade_ms); logo (logo_ms -
    logo_hold_ms, "xfade_ms" logo_fade_ms, "transition" "fade"); title (title_ms); each segment
    k as {"file": segment_<k>, "in_ms": 0, "out_ms": segment_ms[k-1], "audio": true}; summary
    (summary_ms); when lesson has "outro": outro_title (title_ms, an image clip, "xfade_ms"
    fade_ms, "transition" "black"), then each clip j as {"file": outro_<j>, "in_ms": 0,
    "out_ms": out_ms - in_ms, "audio": true}, clip 1 faded ("xfade_ms" fade_ms, "transition"
    "black"), later clips cut ("xfade_ms" 0, no "transition"); each coda entry j as {"file":
    coda_<j>, "in_ms": 0, "out_ms": coda_ms[j-1], "audio": true}, faded; ad (ad_ms). The title,
    each segment that starts a run (the first, a design or card segment, the one after a design
    or card segment, one whose point differs from the previous segment's), the summary, every coda
    entry and the ad carry "xfade_ms" fade_ms and "transition" "black"; any other segment
    carries "xfade_ms" 0 and no "transition"; with fade_ms 0 no join after the logo has a
    "transition". Its clip_edit length equals expected_length_ms(timing, lesson, segment_ms,
    coda_ms). A key of narrated_cards ("title", "summary") makes that clip {"file":
    assets[key], "in_ms": 0, "out_ms": its ms, "audio": true} (a rendered card with its voice)
    in place of the image clip, with the same join; with the default every clip is as above.
    Pure."""
    fade = timing["fade_ms"]

    def image(key, duration_ms):
        if key in narrated_cards:
            return {"file": assets[key], "in_ms": 0, "out_ms": duration_ms, "audio": True}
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
        faded = _starts_run(segments, k)
        clip = {"file": assets[f"segment_{k + 1}"], "in_ms": 0, "out_ms": segment_ms[k],
                "audio": True}
        clips.append(join(clip, faded))
    clips.append(join(image("summary", lesson["summary_ms"]), True))
    if "outro" in lesson:
        clips.append(join(image("outro_title", timing["title_ms"]), True))
        for j, clip in enumerate(lesson["outro"]["clips"], start=1):
            played = {"file": assets[f"outro_{j}"], "in_ms": 0,
                      "out_ms": clip["out_ms"] - clip["in_ms"], "audio": True}
            clips.append(join(played, j == 1))
    for j, ms in enumerate(coda_ms, start=1):
        clips.append(join({"file": assets[f"coda_{j}"], "in_ms": 0, "out_ms": ms, "audio": True},
                          True))
    clips.append(join(image("ad", timing["ad_ms"]), True))
    return {"output": dict(assemble.OUTPUT), "clips": clips}


def _parse_args(argv):
    r"""\brief (video, options, dry_run) from the command line, or None when it is malformed.
    \detail options maps "sections", "work", "out", "lesson" and "kokoro" to the value of
    --sections, --work, --out, --lesson, --kokoro, or None when the flag is absent; each of
    these flags needs a value (a flag as the last argument gives None). --dry-run sets
    dry_run. None also for an unknown flag, a second positional or a video that is not two
    decimal digits."""
    video = None
    options = {"sections": None, "work": None, "out": None, "lesson": None, "kokoro": None}
    dry_run = False
    index = 0
    while index < len(argv):
        arg = argv[index]
        if arg == "--dry-run":
            dry_run = True
        elif arg in ("--sections", "--work", "--out", "--lesson", "--kokoro"):
            index += 1
            if index >= len(argv):
                return None
            options[arg[2:]] = argv[index]
        elif arg.startswith("-") or video is not None:
            return None
        else:
            video = arg
        index += 1
    if video is None or not assemble.VIDEO_RE.fullmatch(video):
        return None
    return video, options, dry_run


def _run_tool(name, command, document=None):
    result = subprocess.run(command, stdout=subprocess.PIPE, check=False,
                            input=None if document is None else document.encode())
    if result.returncode != 0:
        print(f"lesson: {name} failed")
        return None
    out = result.stdout
    return out.decode(errors="replace") if isinstance(out, bytes) else (out or "")


def _measure_ms(path):
    command = ["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0",
               str(path)]
    output = _run_tool("ffprobe", command)
    if output is None:
        return None
    try:
        return math.floor(float(output.strip()) * 1000)
    except ValueError:
        print("lesson: ffprobe failed")
        return None


def _has_audio(path):
    command = ["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries", "stream=index",
               "-of", "csv=p=0", str(path)]
    output = _run_tool("ffprobe", command)
    if output is None:
        return None
    return output.strip() != ""


def _git_path(args):
    r"""\brief The path git prints for `args`, run in this script's directory; raises OSError
    or subprocess.CalledProcessError when git is missing or fails."""
    result = subprocess.run(["git", *args], cwd=pathlib.Path(__file__).resolve().parent,
                            capture_output=True, text=True, check=True)
    return pathlib.Path(result.stdout.strip())


def _segment_uses(segment):
    r"""\brief (file, end_ms) for every capture use of a segment, tiles row-major, a design
    segment's left then right; none for a table or card segment."""
    if "split" in segment:
        return [(segment["split"], segment["out_ms"])]
    if "design" in segment:
        return [(segment[side]["file"], segment[side]["in_ms"] + segment["duration_ms"])
                for side in ("left", "right")]
    if "table" in segment or "card" in segment:
        return []
    return [(tile["file"], tile["in_ms"] + (STILL_MS if tile.get("still", False)
                                            else segment["duration_ms"]))
            for tile in segment["grid"] if tile != "U"]


def _played_ms(segment):
    r"""\brief The played span in ms: a split's out_ms - in_ms, a grid's, design, table or card
    segment's duration_ms."""
    if "split" in segment:
        return segment["out_ms"] - segment["in_ms"]
    return segment["duration_ms"]


def _segment_ms(segment):
    return _played_ms(segment) + segment.get("hold_ms", 0)


def _fit(width, height, even=False):
    r"""\brief The filter fitting a clip into width x height keeping its aspect, centred on black.
    \detail With `even` the scaled size is rounded down to even width and height, so the pad
    offsets stay even and the chroma-subsampled encode does not shift the content off centre."""
    divisible = ":force_divisible_by=2" if even else ""
    return (f"scale={width}:{height}:force_original_aspect_ratio=decrease{divisible},"
            f"pad={width}:{height}:(ow-iw)/2:(oh-ih)/2:black,setsar=1")


def synthesize(text, out_wav, kokoro_dir):
    r"""\brief Runs tools/voice/speak.py under <kokoro_dir>/venv/bin/python with the models
    <kokoro_dir>/models/kokoro-v1.0.onnx and voices-v1.0.bin, voice NARRATION_VOICE and language
    NARRATION_LANG, to write `text` spoken to out_wav. The caller creates out_wav's parent
    directory (main does). When speak.py fails it prints "lesson: speak failed" and raises
    SystemExit(1)."""
    kokoro = pathlib.Path(kokoro_dir)
    command = [str(kokoro / "venv/bin/python"), str(REPO / "tools/voice/speak.py"),
               "--model", str(kokoro / "models/kokoro-v1.0.onnx"),
               "--voices", str(kokoro / "models/voices-v1.0.bin"),
               "--voice", NARRATION_VOICE, "--lang", NARRATION_LANG, "--text", text,
               "--out", str(out_wav)]
    if _run_tool("speak", command) is None:
        raise SystemExit(1)


def _voice_filters(source, voice_index, voice_ms):
    r"""\brief The filters mixing input `voice_index`'s audio (the narration) over the audio
    label `source` into "[a]": the source ducked to NARRATION_DUCK for t in [NARRATION_LEAD_MS,
    NARRATION_LEAD_MS + voice_ms] (in seconds), the voice resampled to 48 kHz stereo and delayed
    by NARRATION_LEAD_MS, mixed without normalising for the source's duration."""
    lead = NARRATION_LEAD_MS / 1000
    end = (NARRATION_LEAD_MS + voice_ms) / 1000
    return [f"{source}aformat=channel_layouts=stereo,"
            f"volume='if(between(t,{lead},{end}),{NARRATION_DUCK},1)':eval=frame[duck]",
            f"[{voice_index}:a]aresample=48000,aformat=channel_layouts=stereo,"
            f"adelay={NARRATION_LEAD_MS}:all=1[voice]",
            "[duck][voice]amix=inputs=2:normalize=0:duration=first[a]"]


def _input_count(inputs):
    r"""\brief The number of "-i" entries in the ffmpeg argv fragment `inputs`, which is the
    index the next input gets."""
    return sum(1 for arg in inputs if arg == "-i")


def _card_command(png, voice_wav, length_ms, out):
    r"""\brief The ffmpeg argv rendering a narrated still card to a 60 fps mp4 of length_ms: the
    PNG looped, the voice delayed by NARRATION_LEAD_MS and padded with silence to the length,
    AAC 48 kHz stereo, H.264 yuv420p at assemble.OUTPUT["crf"]."""
    length = length_ms / 1000
    inputs = ["-loop", "1", "-t", f"{length + 1}", "-i", str(png), "-i", str(voice_wav)]
    filters = ["[0:v]fps=60,setsar=1,format=yuv420p[v]",
               f"[1:a]aresample=48000,aformat=channel_layouts=stereo,"
               f"adelay={NARRATION_LEAD_MS}:all=1,apad,atrim=duration={length}[a]"]
    return ["ffmpeg", "-y", "-v", "error", *inputs, "-filter_complex", ";".join(filters),
            "-map", "[v]", "-map", "[a]", "-t", f"{length}", "-r", "60", "-c:v", "libx264",
            "-pix_fmt", "yuv420p", "-crf", str(assemble.OUTPUT["crf"]), "-c:a", "aac",
            "-ar", "48000", "-ac", "2", str(out)]


def _held_enable(item, segment):
    r"""\brief The ffmpeg enable expression of a split's spotlight, box or callout:
    'gte(t,start)*lt(t,end)' with start = (from_ms - in_ms) / 1000 and end = (to_ms - in_ms) /
    1000, or 'gte(t,start)' (on to the segment's end, through the whole hold) when to_ms ==
    out_ms. Pure."""
    start = (item["from_ms"] - segment["in_ms"]) / 1000
    if item["to_ms"] == segment["out_ms"]:
        return f"gte(t,{start})"
    return f"gte(t,{start})*lt(t,{(item['to_ms'] - segment['in_ms']) / 1000})"


def _segment_command(segment, sections, panel, u_tile, marks, audio_file, audio_in_ms, out,
                     voice=None, callouts=(), table=None):
    r"""\brief The ffmpeg argv rendering one segment to a 1920x1080, 60 fps mp4: the video area
    left, the panel at x 1536, audio from `audio_file` at `audio_in_ms` or silence when it is
    None; the source audio is cut to the played span and padded with silence to played +
    hold_ms, so the hold is silent; the played span is cut, then its last frame (each tile's own) is
    cloned for hold_ms plus 1 s and the result trimmed to played + hold_ms, so the hold shows the
    last played frame and the file is never shorter than the segment. A grid of 2, 4, 9 or 16 tiles
    is laid out 2 x 1, 2 x 2, 3 x 3 or 4 x 4 (xstack, each tile fitted to its grid_tile_rects box and
    padded to its cell; in the 2-tile grid the fitted size is rounded down to even, 764 x 536 for a
    1536 x 1080 capture, so the encode keeps it centred); a tile with "still" is its capture's frame at in_ms (the first frame
    of trim=start=in_ms) cloned for the whole segment length instead of played and held. `marks` are the mark PNG
    paths of the segment's "marks" in order, each overlaid at (MARK x, MARK y) while the
    segment's clock is in [(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000) s. A split's
    "spotlights" are drawn in order after the area is padded to 1920x1080 and before the boxes:
    while the segment's clock is in [(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000), or from
    (from_ms - in_ms) / 1000 to the segment's end (through the hold) when to_ms == out_ms, every
    pixel outside (x, y, w, h) is gray at SPOTLIGHT["dim"] (0.4) times its Rec.601 luma
    (0.299 R + 0.587 G + 0.114 B), and the rectangle keeps the source; outside the window the
    frame is unchanged. A split's "boxes" are drawn in order after the area is padded to 1920x1080 and before the marks and
    the panel: a drawbox outline of thickness 4 in 0x8fd6a0 at (x, y, w, h), enabled over
    [(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000) s, or from (from_ms - in_ms) / 1000 to the
    segment's end when to_ms == out_ms; a mark always keeps its window, so the hold never shows
    one. `voice` (wav path, voice_ms), when given, is one more input
    mixed over the audio as _voice_filters says; the output keeps its length.
    A table segment's area is the PNG `table` looped, at 60 fps, trimmed to played + hold_ms,
    with silence (`audio_file` None). A split's "blackout" is fade=t=in:st=(to_ms - in_ms) /
    1000:d=fade_ms / 1000 on the area chain after the fit and before the hold, so the area is
    black up to to_ms and fades up linearly over fade_ms; with fade_ms 0 it is
    fade=t=in:st=(to_ms - in_ms) / 1000:nb_frames=1, a hard cut: black up to and including the
    frame at to_ms, the full image from the next frame; the audio and every overlay are
    unchanged. `callouts` are the callout PNG paths of the split's "callouts" in order, each
    overlaid at (0, 300) after the marks and before the panel while the segment's clock is in
    [(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000) s, or from (from_ms - in_ms) / 1000 to the
    segment's end when to_ms == out_ms.
    \pre `segment` is a split, grid or table segment; `table` is given for a table segment."""
    played = _played_ms(segment) / 1000
    length = _segment_ms(segment) / 1000
    hold = segment.get("hold_ms", 0) / 1000
    pad = f"tpad=stop_mode=clone:stop_duration={hold + 1},trim=duration={length}"
    inputs, filters = [], []
    if "split" in segment:
        inputs += ["-i", str(sections / segment["split"])]
        start, end = segment["in_ms"] / 1000, segment["out_ms"] / 1000
        fade = ""
        if "blackout" in segment:
            blackout = segment["blackout"]
            ramp = (f"d={blackout['fade_ms'] / 1000}" if blackout["fade_ms"] > 0
                    else "nb_frames=1")
            fade = f"fade=t=in:st={(blackout['to_ms'] - segment['in_ms']) / 1000}:{ramp},"
        filters.append(f"[0:v]trim=start={start}:end={end},setpts=PTS-STARTPTS,fps=60,"
                       f"{_fit(VIDEO_W, FRAME_H)},{fade}{pad}[area]")
        video_inputs = 1
        audio_index = 0
    elif "table" in segment:
        inputs += ["-loop", "1", "-t", f"{length + 1}", "-i", str(table)]
        filters.append(f"[0:v]fps=60,setpts=PTS-STARTPTS,trim=duration={length}[area]")
        video_inputs = 1
        audio_index = None
    else:
        # ISSUE 26-12-11-04 Lesson grids: the top row starts moving before rows 2 and 3
        names = []
        audio_index = None
        count = len(segment["grid"])
        cols, _, cell_w, cell_h = _grid_size(count)
        box_w, box_h = cell_w - 4, cell_h - 4
        for i, tile in enumerate(segment["grid"]):
            end = pad
            if tile == "U":
                inputs += ["-loop", "1", "-t", f"{length + 1}", "-i", str(u_tile)]
                head = (f"[{i}:v]crop=w=ih*{U_CROP['w']}:h=ih*{U_CROP['h']}:x=(iw-ow)/2:"
                        f"y=ih*{U_CROP['cy']}-oh/2,fps=60,setpts=PTS-STARTPTS")
            else:
                inputs += ["-i", str(sections / tile["file"])]
                if tile.get("still", False):
                    head = (f"[{i}:v]trim=start={tile['in_ms'] / 1000},"
                            f"setpts=PTS-STARTPTS,fps=60,trim=end_frame=1")
                    end = f"tpad=stop_mode=clone:stop_duration={length + 1},trim=duration={length}"
                else:
                    if audio_index is None:
                        audio_index = i
                    head = (f"[{i}:v]trim=start={tile['in_ms'] / 1000}:duration={played},"
                            f"setpts=PTS-STARTPTS,fps=60")
            filters.append(f"{head},{_fit(box_w, box_h, count == 2)},"
                           f"pad={cell_w}:{cell_h}:(ow-iw)/2:(oh-ih)/2:black,"
                           f"{end}[t{i}]")
            names.append(f"[t{i}]")
        layout = "|".join(f"{cell_w * (i % cols)}_{cell_h * (i // cols)}" for i in range(count))
        filters.append(f"{''.join(names)}xstack=inputs={count}:layout={layout}[area]")
        video_inputs = count
    inputs += ["-loop", "1", "-i", str(panel)]
    filters.append(f"[area]pad={FRAME_W}:{FRAME_H}:0:0:black[base]")
    base = "[base]"
    mix = ":".join(f"{out_channel}{in_channel}={SPOTLIGHT['dim'] * weight:.4f}"
                   for out_channel in "rgb" for in_channel, weight in zip("rgb", LUMA))
    for j, spot in enumerate(segment.get("spotlights", ())):
        filters.append(f"{base}split=3[sp{j}o][sp{j}g][sp{j}c]")
        filters.append(f"[sp{j}g]colorchannelmixer={mix}[sp{j}d]")
        filters.append(f"[sp{j}c]crop=w={spot['w']}:h={spot['h']}:x={spot['x']}:y={spot['y']}"
                       f"[sp{j}r]")
        filters.append(f"[sp{j}d][sp{j}r]overlay=x={spot['x']}:y={spot['y']}[sp{j}l]")
        filters.append(f"[sp{j}o][sp{j}l]overlay=x=0:y=0:"
                       f"enable='{_held_enable(spot, segment)}'[spot{j}]")
        base = f"[spot{j}]"
    for j, box in enumerate(segment.get("boxes", ())):
        # ISSUE 26-12-13-04 Lesson attention box vanishes on bright or green footage
        filters.append(f"{base}drawbox=x={box['x']}:y={box['y']}:w={box['w']}:h={box['h']}:"
                       f"color=0x{GREEN[1:]}:t={BOX['thickness']}:"
                       f"enable='{_held_enable(box, segment)}'[box{j}]")
        base = f"[box{j}]"
    for j, (mark, png) in enumerate(zip(segment.get("marks", ()), marks)):
        index = video_inputs + 1 + j
        inputs += ["-loop", "1", "-t", f"{length + 1}", "-i", str(png)]
        start = (mark["from_ms"] - segment["in_ms"]) / 1000
        end = (mark["to_ms"] - segment["in_ms"]) / 1000
        filters.append(f"{base}[{index}:v]overlay=x={MARK['x']}:y={MARK['y']}:shortest=1:"
                       f"enable='gte(t,{start})*lt(t,{end})'[mark{j}]")
        base = f"[mark{j}]"
    for j, (callout, png) in enumerate(zip(segment.get("callouts", ()), callouts)):
        index = _input_count(inputs)
        inputs += ["-loop", "1", "-t", f"{length + 1}", "-i", str(png)]
        filters.append(f"{base}[{index}:v]overlay=x=0:y={CALLOUT['frame_y']}:shortest=1:"
                       f"enable='{_held_enable(callout, segment)}'[callout{j}]")
        base = f"[callout{j}]"
    filters.append(f"{base}[{video_inputs}:v]overlay=x={VIDEO_W}:y=0:shortest=1,format=yuv420p"
                   "[v]")
    label = "[a]" if voice is None else "[src]"
    if audio_file is None:
        silence = _input_count(inputs)
        inputs += ["-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo"]
        filters.append(f"[{silence}:a]atrim=duration={length}{label}")
    else:
        filters.append(f"[{audio_index}:a]atrim=start={audio_in_ms / 1000}:duration={played},"
                       f"asetpts=PTS-STARTPTS,aresample=48000,apad,atrim=duration={length}"
                       f"{label}")
    if voice is not None:
        filters += _voice_filters(label, _input_count(inputs), voice[1])
        inputs += ["-i", str(voice[0])]
    return ["ffmpeg", "-y", "-v", "error", *inputs, "-filter_complex", ";".join(filters),
            "-map", "[v]", "-map", "[a]", "-t", f"{length}", "-r", "60", "-c:v", "libx264",
            "-pix_fmt", "yuv420p", "-crf", str(assemble.OUTPUT["crf"]), "-c:a", "aac",
            "-ar", "48000", str(out)]


def _design_command(segment, sections, top, audio_file, out, voice=None):
    r"""\brief The ffmpeg argv rendering one design segment to a 1920x1080, 60 fps mp4: the PNG
    `top` (1920x540) above two cells of 960x540, left's capture at x 0 and right's at x 960,
    each played over [in_ms, in_ms + duration_ms), fitted to 956x536 and padded on black, its
    last frame held for hold_ms; audio from `audio_file` (left's capture) at left's in_ms for
    the played span, padded with silence over the hold, or silence when it is None; H.264
    yuv420p at assemble.OUTPUT["crf"], AAC 48 kHz; the output lasts duration_ms + hold_ms.
    `voice` (wav path, voice_ms), when given, is mixed over the audio as _voice_filters says."""
    played = _played_ms(segment) / 1000
    length = _segment_ms(segment) / 1000
    hold = segment.get("hold_ms", 0) / 1000
    pad = f"tpad=stop_mode=clone:stop_duration={hold + 1},trim=duration={length}"
    cell = DESIGN_CELL
    inputs, filters = [], []
    for i, side in enumerate(("left", "right")):
        clip = segment[side]
        inputs += ["-i", str(sections / clip["file"])]
        filters.append(f"[{i}:v]trim=start={clip['in_ms'] / 1000}:duration={played},"
                       f"setpts=PTS-STARTPTS,fps=60,{_fit(cell['w'], cell['h'])},"
                       f"pad={cell['cell_w']}:{cell['cell_h']}:(ow-iw)/2:(oh-ih)/2:black,"
                       f"{pad},format=yuv420p[{side}]")
    inputs += ["-loop", "1", "-t", f"{length + 1}", "-i", str(top)]
    filters.append("[left][right]hstack=inputs=2[bottom]")
    filters.append("[2:v]fps=60,setsar=1,format=yuv420p[top]")
    filters.append("[top][bottom]vstack=inputs=2:shortest=1,format=yuv420p[v]")
    label = "[a]" if voice is None else "[src]"
    if audio_file is None:
        inputs += ["-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo"]
        filters.append(f"[3:a]atrim=duration={length}{label}")
    else:
        filters.append(f"[0:a]atrim=start={segment['left']['in_ms'] / 1000}:duration={played},"
                       f"asetpts=PTS-STARTPTS,aresample=48000,apad,atrim=duration={length}"
                       f"{label}")
    if voice is not None:
        filters += _voice_filters(label, _input_count(inputs), voice[1])
        inputs += ["-i", str(voice[0])]
    return ["ffmpeg", "-y", "-v", "error", *inputs, "-filter_complex", ";".join(filters),
            "-map", "[v]", "-map", "[a]", "-t", f"{length}", "-r", "60", "-c:v", "libx264",
            "-pix_fmt", "yuv420p", "-crf", str(assemble.OUTPUT["crf"]), "-c:a", "aac",
            "-ar", "48000", str(out)]


def _outro_command(clip, sections, audio_file, out):
    r"""\brief The ffmpeg argv rendering one outro clip to a 1920x1080, 60 fps mp4: the capture
    <sections>/<file> over [in_ms, out_ms) fitted to 1920x1080 on black, H.264 yuv420p at
    assemble.OUTPUT["crf"], AAC 48 kHz; audio from audio_file cut to the same span, or silence
    when audio_file is None; the output lasts out_ms - in_ms."""
    start, end = clip["in_ms"] / 1000, clip["out_ms"] / 1000
    length = end - start
    inputs = ["-i", str(sections / clip["file"])]
    filters = [f"[0:v]trim=start={start}:end={end},setpts=PTS-STARTPTS,fps=60,"
               f"{_fit(FRAME_W, FRAME_H)},format=yuv420p[v]"]
    if audio_file is None:
        inputs += ["-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo"]
        filters.append(f"[1:a]atrim=duration={length}[a]")
    else:
        filters.append(f"[0:a]atrim=start={start}:duration={length},asetpts=PTS-STARTPTS,"
                       f"aresample=48000,apad,atrim=duration={length}[a]")
    return ["ffmpeg", "-y", "-v", "error", *inputs, "-filter_complex", ";".join(filters),
            "-map", "[v]", "-map", "[a]", "-t", f"{length}", "-r", "60", "-c:v", "libx264",
            "-pix_fmt", "yuv420p", "-crf", str(assemble.OUTPUT["crf"]), "-c:a", "aac",
            "-ar", "48000", str(out)]


def _render_design(segment, sections, top, out, voice=None):
    r"""\brief _design_command's argv for a design segment after an ffprobe of left's audio
    streams (silence when it has none), or None when that ffprobe failed."""
    audio = _has_audio(sections / segment["left"]["file"])
    if audio is None:
        return None
    return _design_command(segment, sections, top, sections / segment["left"]["file"]
                           if audio else None, out, voice)


def main(argv):
    r"""\brief CLI: lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--lesson FILE]
    [--kokoro DIR] [--dry-run]; returns the exit code.
    \detail NN is two decimal digits. Series: assemble.load_series(assemble.SERIES_PATH), the
    module attribute read at the call (timing and ad only; NN need not be in its videos).
    Lesson: --lesson FILE, else LESSON_ROOT / NN / "lesson.json", the module attribute read at
    the call; everything else still follows NN. Dirs
    default as assemble.py's (sections <main>/generated/advent/NN, work
    <checkout>/generated/advent/NN/lesson, out <main>/generated/advent/final/NN.mp4). Segment
    and tile files are <sections>/<file>.
    Exit codes: 0 done (or the dry run printed the edit list); 1 an external tool failed
    (ffprobe, ffmpeg, rsvg-convert, make_logo_anim, make_title, make_ad, edit.py), "lesson:
    <tool> failed"; 2 a bad command line (the usage line), a SeriesError ("lesson: " + its
    message), no lesson file ("lesson: no lesson file <path>"), or a LessonError ("lesson: " +
    its message), or git failing while a default directory is needed ("lesson: cannot find the
    checkout for the default directories (<reason>)"; git runs only for the defaults of the
    options not given: --git-common-dir for --sections or --out, --show-toplevel for --work; the
    default directories are resolved right after the lesson file loads and before any capture
    check, so a git failure for a needed default exits 2 and no exit-3 line is printed);
    3 files missing, one "lesson: missing <path>" per file in segment order (tiles
    row-major, a design segment's left then right), then the outro's clips in order, then the
    coda entries' left and right in order (each path once), or a capture shorter than its use ("lesson: <path> is <m> ms,
    shorter than <n> ms", one line per use; a use needs the played span only, a hold needs no
    more capture), or a segment or summary_ms not longer than fade_ms
    ("lesson: segments[<i>] is <m> ms, not longer than fade_ms", "lesson: summary_ms is <m> ms,
    not longer than fade_ms"), or an outro clip not longer than fade_ms ("lesson:
    outro.clips[<j>] is <m> ms, not longer than fade_ms", j 0-based, after the segment and
    summary lines), or a coda entry not longer than fade_ms ("lesson: coda[<j>] is <m> ms, not
    longer than fade_ms", j 0-based, its duration_ms + hold_ms, last), nothing rendered. The
    outro's and the coda's captures join the missing, measure and short checks (the short
    check uses the clip's out_ms, a design segment's or coda entry's in_ms + duration_ms per
    side, a grid tile's in_ms + duration_ms, or in_ms + 17 for a still tile; a file used by a segment and a clip is
    measured and listed missing once). Those checks run in that order, each group
    stopping the run after its lines. All messages to stdout; a failed tool's own stderr passes
    through.
    Measuring: ffprobe format=duration once per distinct capture (first use order), floored to
    ms. When not a dry run, renders in order into work: logo_from.png, logo.png (make_logo_anim
    --still, with and without --color <logo_from>), title.png (make_title <title> --kicker
    <kicker>), u_tile.png (make_title U --tagline "" --size 4096x2880, only when a grid has a "U"
    tile; the grid crops it around the glyph so the U fills about 80 % of its tile's height),
    panel_<k>.png (rsvg-convert of panel_svg on stdin, 384x1080), mark_<k>_<j>.png per split
    mark (k 1-based, j 0-based; rsvg-convert of mark_svg, 320x80), callout_<k>_<j>.png per
    split callout (rsvg-convert of callout_svg, 1536x200), table_<k>.png per table segment
    (rsvg-convert of table_svg, 1536x1080), with the split's pointers;
    no panel for a design segment, whose design_<k>.png (rsvg-convert of design_svg,
    1920x540) and each coda entry's coda_design_<j>.png (j 1-based) render before the panels;
    summary.png (rsvg-convert of
    summary_svg, 1920x1080), outro_title.png (only with an outro: make_title <outro title>,
    default tagline, no kicker), ad.png (make_ad, as assemble), then per segment k
    an ffprobe of its audio source's audio streams (a split's capture, a grid's first file tile
    row-major that is not a still; skipped for a grid without one and for a table segment,
    which are silent) and segment_<k>.mp4 (ffmpeg, 1920x1080,
    60 fps, H.264 yuv420p, crf assemble.OUTPUT["crf"], AAC 48 kHz; silence when the source has
    no audio stream; each mark overlaid at (1536 - 328, 24) while the segment's clock t is in
    [(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000) s; a segment with hold_ms renders to
    played + hold_ms ms, its last hold_ms showing the last played frame, each tile's own for a
    grid, with the panel and silence; a 4-tile grid is laid out 2 x 2, a 9-tile grid 3 x 3 and a
    16-tile grid 4 x 4, each tile in its grid_tile_rects box; a still tile shows the frame at
    its in_ms for the segment's whole length (played span and hold) while every other file tile
    plays [in_ms, in_ms + duration_ms) and holds its own last frame; a split's boxes drawn as _segment_command says; a
    design segment through _design_command after an ffprobe of left's audio streams; a card
    segment k as card_<k>.png, rsvg-convert of card_svg, rendered silent through _still_command
    for duration_ms + hold_ms),
    outro_<j>.mp4 per outro clip (j 1-based; _outro_command; an ffprobe of the clip's audio
    streams first, silence when none), coda_<j>.mp4 per coda entry (as a design segment), then
    assembly.json, then edit.py writes OUT; prints
    "lesson: wrote <out> (<ms> ms)" with expected_length_ms (with the coda's lengths). Every tool runs through
    subprocess.run with an argv list and no shell (the Python tools as
    [sys.executable, <repo>/tools/...]); a failed one stops the run before the next. The dry
    run measures, prints build_edit's list (json, indent 2; it lists the outro and coda clips,
    the coda's after the summary and before the ad) and writes
    nothing.
    Narration (unless the lesson has "narration": false; then all of this is skipped and
    the output is as above): --kokoro DIR defaults to <checkout>/generated/kokoro (git
    --show-toplevel then also runs for it). After the fade_ms checks, a run that is not a dry
    run with <DIR>/venv/bin/python missing exits 3 with "lesson: missing <DIR>/venv/bin/python".
    For each non-empty text of spoken_texts, in order, the voice is narration_path(work, text),
    synthesized with synthesize when the file is missing (a speak failure leaves main by
    SystemExit(1), not by a return) (a dry run skips a missing one, which
    counts as 0 ms) and measured with ffprobe (failure exits 1). The timing and lesson used
    from then on are narrated_timing's; a narrated title or summary is title.mp4 / summary.mp4
    (_card_command over its PNG, rendered after the stills) and enters build_edit through
    narrated_cards; a segment, design segment or coda entry with a voice gets it mixed in with
    ducking (_voice_filters). The dry run prints that stretched edit list; "lesson: wrote"
    prints the stretched length."""
    parsed = _parse_args(argv)
    if parsed is None:
        print(USAGE)
        return 2
    video, options, dry_run = parsed
    try:
        series = assemble.load_series(assemble.SERIES_PATH)
    except assemble.SeriesError as error:
        print(f"lesson: {error}")
        return 2
    lesson_path = (pathlib.Path(options["lesson"]) if options["lesson"] is not None
                   else LESSON_ROOT / video / "lesson.json")
    if not lesson_path.is_file():
        print(f"lesson: no lesson file {lesson_path}")
        return 2
    try:
        lesson = load_lesson(lesson_path)
    except LessonError as error:
        print(f"lesson: {error}")
        return 2

    try:
        main_checkout = None
        if options["sections"] is None or options["out"] is None:
            main_checkout = _git_path(
                ["rev-parse", "--path-format=absolute", "--git-common-dir"]).parent
        checkout = None
        narrated = lesson.get("narration", True)
        if options["work"] is None or (narrated and options["kokoro"] is None):
            checkout = _git_path(["rev-parse", "--show-toplevel"])
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"lesson: cannot find the checkout for the default directories ({error})")
        return 2
    sections = pathlib.Path(
        options["sections"] or main_checkout / "generated/advent" / video).resolve()
    work = pathlib.Path(options["work"] or checkout / "generated/advent" / video / "lesson")
    out = pathlib.Path(options["out"] or main_checkout / "generated/advent/final" / f"{video}.mp4")
    kokoro = (pathlib.Path(options["kokoro"] or checkout / "generated/kokoro") if narrated
              else None)

    segments = lesson["segments"]
    uses = [use for segment in segments for use in _segment_uses(segment)]
    outro_clips = lesson["outro"]["clips"] if "outro" in lesson else []
    uses += [(clip["file"], clip["out_ms"]) for clip in outro_clips]
    coda = lesson.get("coda", [])
    uses += [use for entry in coda for use in _segment_uses(entry)]
    files = list(dict.fromkeys(file for file, _ in uses))
    missing = [sections / f for f in files if not (sections / f).is_file()]
    if missing:
        for path in missing:
            print(f"lesson: missing {path}")
        return 3
    measured = {}
    for file in files:
        ms = _measure_ms(sections / file)
        if ms is None:
            return 1
        measured[file] = ms
    short = [(f, end) for f, end in uses if measured[f] < end]
    if short:
        for file, end in short:
            print(f"lesson: {sections / file} is {measured[file]} ms, shorter than {end} ms")
        return 3
    timing = series["timing"]
    segment_ms = [_segment_ms(s) for s in segments]
    fade = timing["fade_ms"]
    brief = [f"segments[{i}] is {ms} ms" for i, ms in enumerate(segment_ms) if ms <= fade]
    if lesson["summary_ms"] <= fade:
        brief.append(f"summary_ms is {lesson['summary_ms']} ms")
    brief += [f"outro.clips[{j}] is {clip['out_ms'] - clip['in_ms']} ms"
              for j, clip in enumerate(outro_clips) if clip["out_ms"] - clip["in_ms"] <= fade]
    coda_ms = [_segment_ms(entry) for entry in coda]
    brief += [f"coda[{j}] is {ms} ms" for j, ms in enumerate(coda_ms) if ms <= fade]
    if brief:
        for line in brief:
            print(f"lesson: {line}, not longer than fade_ms")
        return 3

    work = work.resolve()
    if narrated and not dry_run and not (kokoro / "venv/bin/python").is_file():
        print(f"lesson: missing {kokoro / 'venv/bin/python'}")
        return 3
    voices = {}
    voice_ms = {}
    for key, text in spoken_texts(lesson):
        if text == "":
            continue
        wav = narration_path(work, text)
        if not wav.is_file():
            if dry_run:
                continue
            wav.parent.mkdir(parents=True, exist_ok=True)
            synthesize(text, wav, kokoro)
        ms = _measure_ms(wav)
        if ms is None:
            return 1
        voices[key] = wav
        voice_ms[key] = ms
    voice_ms = {key: ms for key, ms in voice_ms.items() if ms > 0}
    if narrated:
        timing, lesson = narrated_timing(timing, lesson, voice_ms)
        segments = lesson["segments"]
        segment_ms = [_segment_ms(s) for s in segments]
        coda = lesson.get("coda", [])
        coda_ms = [_segment_ms(entry) for entry in coda]
    narrated_cards = frozenset(key for key in ("title", "summary") if key in voice_ms)
    stills = {name: str(work / f"{name}.png")
              for name in ("logo_from", "logo", "title", "summary", "ad")}
    assets = dict(stills)
    for key in narrated_cards:
        assets[key] = str(work / f"{key}.mp4")
    for k in range(1, len(segments) + 1):
        assets[f"segment_{k}"] = str(work / f"segment_{k}.mp4")
    if outro_clips:
        assets["outro_title"] = str(work / "outro_title.png")
        for j in range(1, len(outro_clips) + 1):
            assets[f"outro_{j}"] = str(work / f"outro_{j}.mp4")
    for j in range(1, len(coda) + 1):
        assets[f"coda_{j}"] = str(work / f"coda_{j}.mp4")
    edit = build_edit(timing, lesson, segment_ms, assets, coda_ms, narrated_cards)
    if dry_run:
        print(json.dumps(edit, indent=2))
        return 0

    work.mkdir(parents=True, exist_ok=True)
    py = sys.executable
    logo_tool = str(REPO / "tools/logo/make_logo_anim.py")
    title_tool = str(REPO / "tools/logo/make_title.py")
    u_tile = work / "u_tile.png"
    renders = [
        ("make_logo_anim",
         [py, logo_tool, "--still", assets["logo_from"], "--color", lesson["logo_from"]], None),
        ("make_logo_anim", [py, logo_tool, "--still", assets["logo"]], None),
        ("make_title",
         [py, title_tool, lesson["title"], stills["title"], "--kicker", lesson["kicker"]], None),
    ]
    if any(tile == "U" for s in segments for tile in s.get("grid", ())):
        renders.append(("make_title", [py, title_tool, "U", str(u_tile), "--tagline", "",
                                       "--size", U_TILE_SIZE], None))
    points = lesson["points"]
    design_pngs = [(work / f"design_{k}.png", s["design"])
                   for k, s in enumerate(segments, start=1) if "design" in s]
    design_pngs += [(work / f"coda_design_{j}.png", entry["design"])
                    for j, entry in enumerate(coda, start=1)]
    for png, design in design_pngs:
        renders.append(("rsvg-convert",
                        ["rsvg-convert", "-w", str(FRAME_W), "-h", str(DESIGN_H), "-o", str(png)],
                        design_svg(design)))
    for k, segment in enumerate(segments, start=1):
        if "card" in segment:
            renders.append(("rsvg-convert",
                            ["rsvg-convert", "-w", str(FRAME_W), "-h", str(FRAME_H), "-o",
                             str(work / f"card_{k}.png")], card_svg(segment["card"])))
            continue
        if "design" in segment:
            continue
        document = panel_svg(segment["point"], len(points), points[segment["point"] - 1],
                             segment["body"], segment.get("note"), segment.get("pointers", ()))
        renders.append(("rsvg-convert",
                        ["rsvg-convert", "-w", str(PANEL_W), "-h", str(FRAME_H), "-o",
                         str(work / f"panel_{k}.png")], document))
        for j, mark in enumerate(segment.get("marks", ())):
            renders.append(("rsvg-convert",
                            ["rsvg-convert", "-w", str(MARK["w"]), "-h", str(MARK["h"]), "-o",
                             str(work / f"mark_{k}_{j}.png")],
                            mark_svg(mark["kind"], mark["label"])))
        for j, callout in enumerate(segment.get("callouts", ())):
            renders.append(("rsvg-convert",
                            ["rsvg-convert", "-w", str(CALLOUT["w"]), "-h", str(CALLOUT["h"]),
                             "-o", str(work / f"callout_{k}_{j}.png")],
                            callout_svg(callout["text"])))
        if "table" in segment:
            renders.append(("rsvg-convert",
                            ["rsvg-convert", "-w", str(VIDEO_W), "-h", str(FRAME_H), "-o",
                             str(work / f"table_{k}.png")], table_svg(segment["table"])))
    renders.append(("rsvg-convert",
                    ["rsvg-convert", "-w", str(FRAME_W), "-h", str(FRAME_H), "-o",
                     stills["summary"]], summary_svg(lesson["title"], lesson["summary"])))
    if outro_clips:
        renders.append(("make_title",
                        [py, title_tool, lesson["outro"]["title"], assets["outro_title"]], None))
    ad = series["ad"]
    ad_command = [py, str(REPO / "tools/logo/make_ad.py"), assets["ad"], "--heading", ad["heading"]]
    for line in ad["lines"]:
        ad_command += ["--line", line]
    if ad["signature"] != "":
        ad_command += ["--signature", ad["signature"]]
    renders.append(("make_ad", ad_command, None))
    for name, command, document in renders:
        if _run_tool(name, command, document) is None:
            return 1
    for key in sorted(narrated_cards, key=("title", "summary").index):
        ms = timing["title_ms"] if key == "title" else lesson["summary_ms"]
        if _run_tool("ffmpeg", _card_command(stills[key], voices[key], ms, assets[key])) is None:
            return 1

    def voice(key):
        return (voices[key], voice_ms[key]) if key in voice_ms else None

    for k, segment in enumerate(segments, start=1):
        if "card" in segment:
            command = _still_command(work / f"card_{k}.png", _segment_ms(segment),
                                     assets[f"segment_{k}"])
            if _run_tool("ffmpeg", command) is None:
                return 1
            continue
        if "design" in segment:
            command = _render_design(segment, sections, work / f"design_{k}.png",
                                     assets[f"segment_{k}"], voice(f"segment_{k}"))
            if command is None or _run_tool("ffmpeg", command) is None:
                return 1
            continue
        if "split" in segment:
            source, source_in = segment["split"], segment["in_ms"]
        elif "table" in segment:
            source, source_in = None, 0
        else:
            tiles = [tile for tile in segment["grid"]
                     if tile != "U" and not tile.get("still", False)]
            source, source_in = (tiles[0]["file"], tiles[0]["in_ms"]) if tiles else (None, 0)
        if source is not None:
            audio = _has_audio(sections / source)
            if audio is None:
                return 1
            if not audio:
                source = None
        marks = [work / f"mark_{k}_{j}.png" for j in range(len(segment.get("marks", ())))]
        callouts = [work / f"callout_{k}_{j}.png"
                    for j in range(len(segment.get("callouts", ())))]
        command = _segment_command(segment, sections, work / f"panel_{k}.png", u_tile, marks,
                                   source, source_in, assets[f"segment_{k}"],
                                   voice(f"segment_{k}"), callouts, work / f"table_{k}.png")
        if _run_tool("ffmpeg", command) is None:
            return 1

    for j, clip in enumerate(outro_clips, start=1):
        audio = _has_audio(sections / clip["file"])
        if audio is None:
            return 1
        command = _outro_command(clip, sections, sections / clip["file"] if audio else None,
                                 assets[f"outro_{j}"])
        if _run_tool("ffmpeg", command) is None:
            return 1

    for j, entry in enumerate(coda, start=1):
        command = _render_design(entry, sections, work / f"coda_design_{j}.png",
                                 assets[f"coda_{j}"], voice(f"coda_{j}"))
        if command is None or _run_tool("ffmpeg", command) is None:
            return 1

    edit_path = work / "assembly.json"
    edit_path.write_text(json.dumps(edit, indent=2) + "\n", encoding="utf-8")
    out.parent.mkdir(parents=True, exist_ok=True)
    edit_command = [py, str(REPO / "tools/clip_edit/edit.py"), str(edit_path), str(out)]
    if _run_tool("edit.py", edit_command) is None:
        return 1
    print(f"lesson: wrote {out} ({expected_length_ms(timing, lesson, segment_ms, coda_ms)} ms)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
