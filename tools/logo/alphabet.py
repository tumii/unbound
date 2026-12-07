# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""The lowercase unbound alphabet: the centre lines of a-z, the period and the logo's capital U
in make_logo's letter space and piece format, and the layout of one line of text.

Letter space: baseline at y = 0, x-height at y = -W, ascender top at y = -ASCENDER, descender
bottom at y = DESCENDER, x from 0 to the glyph's advance box width; SVG y grows downwards. Every
glyph is built from the logo's own parts: curves of exactly two radii, R (the logo's "o") and
SMALL_R (the foot of the loadouts icon's "l"), straight stems and round caps. Glyphs are placed by
equidistant kerning: every glyph sits LETTER_GAP (centre line to centre line) from the glyphs
before it in its word.
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import make_logo  # noqa: E402

W = make_logo.W
R = make_logo.R
ASCENDER = make_logo.ASCENDER

SMALL_R = 0.3 * W
DESCENDER = W
LETTER_GAP = 0.42 * W
SPACE = 0.6 * W
CHARS = "abcdefghijklmnopqrstuvwxyzU. "

LOGO_LETTERS = "onubdU"
DOT_Y = -1.5 * W
TAIL_Y = DESCENDER - R

_WIDTHS = {"i": 0.0, ".": 0.0, "j": SMALL_R, "l": SMALL_R, "s": 2 * SMALL_R, "f": 0.75 * W,
           "r": 0.75 * W, "t": 0.75 * W, "m": 2 * W, "w": 2 * W, " ": SPACE}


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
    left, a half circle of radius R that bottoms out at y = DESCENDER."""
    return [_line(W, stem_top, W, TAIL_Y), _arc(R, TAIL_Y, R, 0.0, math.pi)]


_PIECES = {
    "a": lambda: _bowl() + [_line(W, -W, W, 0.0)],
    "c": lambda: [_arc(R, -R, R, 0.25 * math.pi, 1.75 * math.pi)],
    "e": lambda: [_arc(R, -R, R, 0.25 * math.pi, 1.75 * math.pi),
                  _line(R + R * math.cos(0.25 * math.pi), -R - R * math.sin(0.25 * math.pi),
                        R - math.sqrt(R * R - (R - W / 3) ** 2), -W / 3)],
    "f": lambda: [_line(0.0, 0.0, 0.0, -(ASCENDER - R)),
                  _arc(R, -(ASCENDER - R), R, math.pi, 1.5 * math.pi + math.pi / 6),
                  _line(0.0, -W, R, -W)],
    "g": lambda: _bowl() + _tail(-W),
    "h": lambda: [_line(0.0, 0.0, 0.0, -ASCENDER), _arc(R, -R, R, math.pi, 2 * math.pi),
                  _line(W, -R, W, 0.0)],
    "i": lambda: [_line(0.0, 0.0, 0.0, -W), _dot(0.0, DOT_Y)],
    "j": lambda: [_line(SMALL_R, -W, SMALL_R, DESCENDER - SMALL_R),
                  _arc(0.0, DESCENDER - SMALL_R, SMALL_R, 0.0, 0.5 * math.pi),
                  _dot(SMALL_R, DOT_Y)],
    "k": lambda: [_line(0.0, 0.0, 0.0, -ASCENDER), _line(W, -W, 0.0, -R),
                  _line(R, -0.75 * W, W, 0.0)],
    "l": lambda: [_line(0.0, -ASCENDER, 0.0, -SMALL_R),
                  _arc(SMALL_R, -SMALL_R, SMALL_R, math.pi, 0.5 * math.pi)],
    "m": lambda: [_line(0.0, 0.0, 0.0, -R), _arc(R, -R, R, math.pi, 2 * math.pi),
                  _line(W, -R, W, 0.0), _arc(W + R, -R, R, math.pi, 2 * math.pi),
                  _line(2 * W, -R, 2 * W, 0.0)],
    "p": lambda: _bowl() + [_line(0.0, -R, 0.0, DESCENDER)],
    "q": lambda: _bowl() + [_line(W, -R, W, DESCENDER)],
    "r": lambda: [_line(0.0, 0.0, 0.0, -R),
                  _arc(R, -R, R, math.pi, 1.5 * math.pi + math.pi / 6)],
    "s": lambda: [_line(2 * SMALL_R, -W, 0.0, -W), _line(0.0, -W, 0.0, -R - SMALL_R),
                  _arc(SMALL_R, -R - SMALL_R, SMALL_R, math.pi, 0.5 * math.pi),
                  _arc(SMALL_R, -R + SMALL_R, SMALL_R, 1.5 * math.pi, 2 * math.pi),
                  _line(2 * SMALL_R, -R + SMALL_R, 2 * SMALL_R, 0.0),
                  _line(2 * SMALL_R, 0.0, 0.0, 0.0)],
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
    []. Glyph rules, which every char of CHARS except " " meets: every arc piece has radius R or
    SMALL_R (within 1e-9); every sample of glyph_points(ch) has 0 <= x <= glyph_width(ch)
    (within 1e-9) and -ASCENDER <= y <= DESCENDER, except that the logo's "U" rises to its own
    cap height, y = -make_logo.CAP_LEFT; letters "bdfhkl" reach y = -ASCENDER and "gjpqy"
    reach y = DESCENDER (a sample within SAMPLE_STEP of it); "acemnorsuvwxz" stay within
    -W <= y <= 0; "i" and "j" carry a dot (a zero-length line piece) at y = -1.5 W; "." is one
    dot at (0, 0). Shapes: the stems of "j" and "l" end in a quarter arc of radius SMALL_R (the
    arc is "l"'s last piece; "j"'s last piece is its dot); "j"'s arc ends at (0, DESCENDER),
    "l"'s at (SMALL_R, 0); "s" uses only radius SMALL_R and otherwise
    horizontal and vertical lines; "g" and "y" end in a half arc of radius R about
    (R, DESCENDER - R) from angle 0 to pi (a1 > a0, clockwise on screen: right side, over the
    bottom, to the left side); "f" and "r" carry an arc of radius R from angle pi
    to 5 pi / 3 (30 degrees past the top); "f"'s crossbar at y = -W runs from x = 0 to x = R;
    "e" is the arc of "c" plus one straight line from that arc's upper end to the point of the
    bowl's left side at y = -W / 3."""
    if ch in LOGO_LETTERS and len(ch) == 1:
        return make_logo.glyph_pieces(ch)
    return _PIECES[ch]()


def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", "."; SMALL_R for "j", "l"; 2 SMALL_R
    for "s"; 0.75 W for "f", "r", "t"; 2 W for "m", "w"; SPACE for " "; W for every other char
    of CHARS.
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


def _bucket(points):
    r"""\brief `points` grouped by floor(y / LETTER_GAP) into a dict of lists."""
    buckets = {}
    for p in points:
        buckets.setdefault(math.floor(p[1] / LETTER_GAP), []).append(p)
    return buckets


def _kern(placed, ch_buckets):
    r"""\brief The smallest x of a glyph with sample buckets `ch_buckets` that keeps every sample
    LETTER_GAP from every sample of the glyphs in `placed` ((x, buckets) pairs); None when no
    sample pair differs vertically by less than LETTER_GAP."""
    best = None
    for gx, g_buckets in placed:
        for k, qs in ch_buckets.items():
            for nk in (k - 1, k, k + 1):
                for p in g_buckets.get(nk, ()):
                    for q in qs:
                        dy = p[1] - q[1]
                        if abs(dy) < LETTER_GAP:
                            x = gx + p[0] - q[0] + math.sqrt(LETTER_GAP * LETTER_GAP - dy * dy)
                            if best is None or x > best:
                                best = x
    return best


def layout(text, origin_x, baseline_y):
    r"""\brief The placed non-space glyphs of one line and its centre-line width, spaced so that
    every glyph is exactly LETTER_GAP from the glyphs before it in its word.
    \pre check_text(text) is None; anything else raises ValueError(check_text(text)).
    \detail Returns (items, total): items is [(ch, make_logo.transform(x, baseline_y, 0))] for
    every char that is not " ", in text order. A word is a maximal run of non-space chars.
    The first glyph has x = origin_x. A glyph after a run of k spaces has
    x = right + k * SPACE + (k + 1) * LETTER_GAP, right = max of (x_g + glyph_width(g)) over
    all earlier glyphs. Any other glyph has the smallest x such that each of its samples
    (glyph_points) is at least LETTER_GAP from each sample of every earlier glyph of its word
    whose y differs by less than LETTER_GAP, and lies right of it: x = max of
    x_g + p.x - q.x + sqrt(LETTER_GAP^2 - (p.y - q.y)^2) over those sample pairs (p of the
    earlier glyph g, q of this glyph); with no such pair, x = (max of x_g + glyph_width(g) over
    the word's earlier glyphs) + LETTER_GAP.
    Consequences: inside a word the smallest sampled centre-line distance from a glyph to all
    earlier glyphs of its word is LETTER_GAP (within 1e-6), so the clear gap is
    LETTER_GAP - STROKE (4.6); "unbound" is placed at origin_x + i * (W + LETTER_GAP) within
    i * 0.005 + 0.005 (kerning works on samples, each kerned glyph loses at most 0.005 of
    the exact distance, and the transform text rounds x to two decimals), and its total is
    7 W + 6 LETTER_GAP = 285.6 within 0.035.
    total = max of (x_g + glyph_width(g)) over all placed glyphs - origin_x; it does not
    depend on origin_x or baseline_y."""
    problem = check_text(text)
    if problem is not None:
        raise ValueError(problem)
    items = []
    placed = []
    right = origin_x
    word_right = origin_x
    spaces = 0
    for c in text:
        if c == " ":
            spaces += 1
            continue
        buckets = _bucket(glyph_points(c))
        if not items:
            x = origin_x
        # ISSUE 26-12-07-10 The space before a word starting with j looks wider
        elif spaces > 0:
            x = right + spaces * SPACE + (spaces + 1) * LETTER_GAP
            placed = []
            word_right = x
        else:
            x = _kern(placed, buckets)
            if x is None:
                x = word_right + LETTER_GAP
        spaces = 0
        items.append((c, make_logo.transform(x, baseline_y, 0)))
        placed.append((x, buckets))
        word_right = max(word_right, x + glyph_width(c))
        right = max(right, x + glyph_width(c))
    return items, right - origin_x
