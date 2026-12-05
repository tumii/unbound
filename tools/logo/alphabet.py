# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""The lowercase unbound alphabet: the centre lines of a-z, the period and the logo's capital U
in make_logo's letter space and piece format, and the layout of one line of text.

Letter space: baseline at y = 0, x-height at y = -W, ascender top at y = -ASCENDER, descender
bottom at y = DESCENDER, x from 0 to the glyph's advance box width; SVG y grows downwards. Every
glyph is built from the logo's own parts: the bowl of radius R, straight stems and round caps.
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import make_logo  # noqa: E402

W = make_logo.W
R = make_logo.R
ASCENDER = make_logo.ASCENDER

DESCENDER = 0.75 * W
LETTER_GAP = 0.42 * W
SPACE = 0.6 * W
CHARS = "abcdefghijklmnopqrstuvwxyzU. "

LOGO_LETTERS = "onubdU"
DOT_Y = -1.5 * W
TAIL_Y = DESCENDER - R

_WIDTHS = {"i": 0.0, "l": 0.0, ".": 0.0, "j": R, "r": R, "s": R, "t": 0.75 * W, "m": 2 * W,
           "w": 2 * W, " ": SPACE}


def _line(x0, y0, x1, y1):
    r"""\brief A line piece from (x0, y0) to (x1, y1)."""
    return ("line", (x0, y0), (x1, y1))


def _dot(x, y):
    r"""\brief A dot at (x, y): the zero-length line piece a round cap draws as a disc."""
    return ("line", (x, y), (x, y))


def _arc(cx, cy, r, a0, a1):
    r"""\brief An arc piece about (cx, cy) from angle a0 to a1 (radians, SVG sense)."""
    return ("arc", (cx, cy), r, a0, a1)


def _bowl():
    r"""\brief The x-height bowl every round letter shares: the logo's "o"."""
    return make_logo.circle_pieces(R, -R, R)


def _tail(stem_top):
    r"""\brief The descending right stem of "g" and "y" from y = stem_top, with its hook to the
    left that bottoms out at y = DESCENDER."""
    return [_line(W, stem_top, W, TAIL_Y), _arc(R, TAIL_Y, R, 0.0, 0.75 * math.pi)]


_PIECES = {
    "a": lambda: _bowl() + [_line(W, -W, W, 0.0)],
    "c": lambda: [_arc(R, -R, R, 0.25 * math.pi, 1.75 * math.pi)],
    "e": lambda: [_line(0.0, -R, W, -R), _arc(R, -R, R, 0.0, -1.75 * math.pi)],
    "f": lambda: [_line(R, 0.0, R, -(ASCENDER - R)),
                  _arc(W, -(ASCENDER - R), R, math.pi, 1.5 * math.pi),
                  _line(0.0, -W, W, -W)],
    "g": lambda: _bowl() + _tail(-W),
    "h": lambda: [_line(0.0, 0.0, 0.0, -ASCENDER), _arc(R, -R, R, math.pi, 2 * math.pi),
                  _line(W, -R, W, 0.0)],
    "i": lambda: [_line(0.0, 0.0, 0.0, -W), _dot(0.0, DOT_Y)],
    "j": lambda: [_line(R / 2, -W, R / 2, DESCENDER - R / 2),
                  _arc(0.0, DESCENDER - R / 2, R / 2, 0.0, 0.5 * math.pi), _dot(R / 2, DOT_Y)],
    "k": lambda: [_line(0.0, 0.0, 0.0, -ASCENDER), _line(W, -W, 0.0, -R),
                  _line(R, -0.75 * W, W, 0.0)],
    "l": lambda: [_line(0.0, 0.0, 0.0, -ASCENDER)],
    "m": lambda: [_line(0.0, 0.0, 0.0, -R), _arc(R, -R, R, math.pi, 2 * math.pi),
                  _line(W, -R, W, 0.0), _arc(W + R, -R, R, math.pi, 2 * math.pi),
                  _line(2 * W, -R, 2 * W, 0.0)],
    "p": lambda: _bowl() + [_line(0.0, -R, 0.0, DESCENDER)],
    "q": lambda: _bowl() + [_line(W, -R, W, DESCENDER)],
    "r": lambda: [_line(0.0, 0.0, 0.0, -R), _arc(R, -R, R, math.pi, 1.5 * math.pi)],
    "s": lambda: [_arc(R / 2, -W + R / 2, R / 2, -0.25 * math.pi, -1.5 * math.pi),
                  _arc(R / 2, -R / 2, R / 2, -0.5 * math.pi, 0.75 * math.pi)],
    "t": lambda: [_line(R / 2, -1.4 * W, R / 2, -R), _arc(R / 2 + R, -R, R, math.pi, 0.5 * math.pi),
                  _line(0.0, -W, 0.75 * W, -W)],
    "v": lambda: [_line(0.0, -W, R, 0.0), _line(R, 0.0, W, -W)],
    "w": lambda: [_line(0.0, -W, R, 0.0), _line(R, 0.0, W, -W), _line(W, -W, W + R, 0.0),
                  _line(W + R, 0.0, 2 * W, -W)],
    "x": lambda: [_line(0.0, -W, W, 0.0), _line(0.0, 0.0, W, -W)],
    "y": lambda: make_logo.glyph_pieces("u") + _tail(-R),
    "z": lambda: [_line(0.0, -W, W, -W), _line(W, -W, 0.0, 0.0), _line(0.0, 0.0, W, 0.0)],
    ".": lambda: [_dot(0.0, 0.0)],
    " ": lambda: [],
}


def glyph_pieces(ch):
    r"""\brief The centre-line pieces of `ch` in letter space (make_logo's piece format).
    \pre ch is one character of CHARS; anything else raises KeyError.
    \detail "o", "n", "u", "b", "d", "U" return make_logo.glyph_pieces(ch) unchanged; " " returns
    []. Glyph rules, which every char of CHARS except " " meets: every sample of
    glyph_points(ch) has 0 <= x <= glyph_width(ch) (within 1e-9) and
    -ASCENDER <= y <= DESCENDER, except that the logo's "U" rises to its own cap height,
    y = -make_logo.CAP_LEFT (above the ascender line); letters "bdfhkl" reach y = -ASCENDER and "gjpqy" reach
    y = DESCENDER (a sample within SAMPLE_STEP of it); "acemnorsuvwxz" stay within -W <= y <= 0;
    "i" and "j" carry a dot (a zero-length line piece) at y = -1.5 W; "." is one dot at (0, 0)."""
    if ch in LOGO_LETTERS and len(ch) == 1:
        return make_logo.glyph_pieces(ch)
    return _PIECES[ch]()


def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", "l", "."; R for "j", "r", "s"; 0.75 W
    for "t"; 2 W for "m", "w"; SPACE for " "; W for every other char of CHARS.
    \pre ch is one character of CHARS; anything else raises KeyError."""
    if len(ch) != 1 or ch not in CHARS:
        raise KeyError(ch)
    return _WIDTHS.get(ch, W)


def glyph_points(ch):
    r"""\brief Samples of `ch`'s centre line in letter space, make_logo.sample_piece over each
    piece in turn; [] for " ".
    \pre ch is one character of CHARS; anything else raises KeyError."""
    points = []
    for piece in glyph_pieces(ch):
        points += make_logo.sample_piece(piece)
    return points


def check_text(text):
    r"""\brief None when `text` can be laid out, else the first violation as a message.
    \detail Checked in this order: "" -> "empty text"; a first or last char " " -> "leading or
    trailing space"; the first char, left to right, not in CHARS -> "unsupported character
    '<c>'" (so "Grab" -> "unsupported character 'G'"; "U" is supported)."""
    if text == "":
        return "empty text"
    if text[0] == " " or text[-1] == " ":
        return "leading or trailing space"
    for c in text:
        if c not in CHARS:
            return f"unsupported character '{c}'"
    return None


def layout(text, origin_x, baseline_y):
    r"""\brief The placed non-space glyphs of one line and its centre-line width.
    \pre check_text(text) is None; anything else raises ValueError(check_text(text)).
    \detail Returns (items, total): items is [(ch, make_logo.transform(x, baseline_y, 0))] for
    every char that is not " ", in text order, where x is origin_x plus the widths of all earlier
    chars plus LETTER_GAP per earlier char; total = sum(glyph_width) + LETTER_GAP * (len(text) - 1).
    For the pieces of any two neighbouring placed chars the smallest centre-line distance is at
    least LETTER_GAP, so the clear gap is at least LETTER_GAP - STROKE (4.6)."""
    problem = check_text(text)
    if problem is not None:
        raise ValueError(problem)
    items = []
    x = origin_x
    for c in text:
        if c != " ":
            items.append((c, make_logo.transform(x, baseline_y, 0)))
        x += glyph_width(c) + LETTER_GAP
    return items, x - origin_x - LETTER_GAP
