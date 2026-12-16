# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""The unbound alphabet: the centre lines of a-z, the digits 0-9, the capitals U and D, the
period, the colon, the comma, the question mark, the dash, the underscore, the macron, the
slashes, the parentheses, the heart, the lightning bolt and the katakana tsu in make_logo's
letter space and piece format, and the layout of one
line of text.

Letter space: baseline at y = 0, x-height at y = -W, ascender top at y = -ASCENDER, descender
bottom at y = DESCENDER, x from 0 to the glyph's advance box width; SVG y grows downwards. Every
glyph is built from the logo's own parts: curves of exactly two radii, R (the logo's "o") and
SMALL_R (the foot of the loadouts icon's "l"), straight stems and round caps. The digits are
lining figures: each stands on the baseline and rises to the ascender line. Glyphs are placed by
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
CHARS = "abcdefghijklmnopqrstuvwxyzUD.:,?!-_¯\\/()0123456789♥⚡ツ "

LOGO_LETTERS = "onubdU"
DOT_Y = -1.5 * W
TAIL_Y = DESCENDER - R
DASH_WIDTH = 0.6 * W
ONE_WIDTH = 0.4 * W
TOP_Y = -(ASCENDER - R)
SMALL_TOP_Y = -(ASCENDER - SMALL_R)
SMALL_LOW_Y = -(W + SMALL_R)
OPEN_END = 0.75 * math.pi

_WIDTHS = {"i": 0.0, ".": 0.0, ":": 0.0, "!": 0.0, "j": SMALL_R, "l": SMALL_R, "s": 2 * SMALL_R, "f": 0.75 * W,
           "r": 0.75 * W, "t": 0.75 * W, "m": 2 * W, "w": 2 * W, " ": SPACE,
           "-": DASH_WIDTH, "1": ONE_WIDTH, ",": 0.25 * W, "_": DASH_WIDTH, "¯": DASH_WIDTH,
           "\\": 0.75 * W, "/": 0.75 * W, "(": R, ")": R, "♥": 2 * W, "ツ": 1.2 * W}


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


def _two():
    r"""\brief The pieces of "2": the top half circle of radius R about (R, TOP_Y), continued
    clockwise to the point where the straight line to the baseline's left end (0, 0) leaves it
    as a tangent, that line, and the foot along the baseline to (W, 0)."""
    reach = math.hypot(R, TOP_Y)
    along = math.sqrt(reach * reach - R * R)
    heading = math.atan2(TOP_Y, R) + math.asin(R / reach)
    tx, ty = along * math.cos(heading), along * math.sin(heading)
    end = 2 * math.pi + math.atan2(ty - TOP_Y, tx - R)
    return [_arc(R, TOP_Y, R, math.pi, end), _line(tx, ty, 0.0, 0.0), _line(0.0, 0.0, W, 0.0)]


def _heart():
    r"""\brief The pieces of "♥": a line from the tip (W, 0) to the point where it touches the
    left lobe (radius R about (R, TOP_Y)) on the lobe's outer side, that lobe's arc clockwise to
    the dip (W, TOP_Y), the right lobe's arc (radius R about (3R, TOP_Y)) from the dip to the
    mirror image of the left touch point, and the line from there back to the tip."""
    reach = math.hypot(W - R, -TOP_Y)
    base = math.atan2(-TOP_Y, W - R)
    spread = math.acos(R / reach)
    theta = min((base + spread, base - spread), key=lambda a: R + R * math.cos(a))
    theta %= 2 * math.pi
    tx, ty = R + R * math.cos(theta), TOP_Y + R * math.sin(theta)
    return [_line(W, 0.0, tx, ty), _arc(R, TOP_Y, R, theta, 2 * math.pi),
            _arc(3 * R, TOP_Y, R, math.pi, 3 * math.pi - theta), _line(2 * W - tx, ty, W, 0.0)]


def _low_bowl():
    r"""\brief The lower bowl "3" and "5" share: the circle of radius R about (R, -R) from its
    top (R, -W) clockwise over the right side and the bottom to the open end at angle
    OPEN_END, on the lower left."""
    return [_arc(R, -R, R, 1.5 * math.pi, 2 * math.pi + OPEN_END)]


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
    ":": lambda: [_dot(0.0, 0.0), _dot(0.0, -W)],
    "-": lambda: [_line(0.0, -R, DASH_WIDTH, -R)],
    "0": lambda: [_arc(R, TOP_Y, R, math.pi, 2 * math.pi), _line(W, TOP_Y, W, -R),
                  _arc(R, -R, R, 0.0, math.pi), _line(0.0, -R, 0.0, TOP_Y)],
    "1": lambda: [_line(0.0, -ASCENDER + ONE_WIDTH, ONE_WIDTH, -ASCENDER),
                  _line(ONE_WIDTH, -ASCENDER, ONE_WIDTH, 0.0)],
    "2": _two,
    "3": lambda: [_arc(R, SMALL_TOP_Y, SMALL_R, 1.25 * math.pi, 2 * math.pi),
                  _line(R + SMALL_R, SMALL_TOP_Y, R + SMALL_R, SMALL_LOW_Y),
                  _arc(R, SMALL_LOW_Y, SMALL_R, 0.0, 0.5 * math.pi)] + _low_bowl(),
    "4": lambda: [_line(0.75 * W, 0.0, 0.75 * W, -ASCENDER), _line(0.75 * W, -ASCENDER, 0.0, -R),
                  _line(0.0, -R, W, -R)],
    "5": lambda: [_line(W, -ASCENDER, 0.0, -ASCENDER), _line(0.0, -ASCENDER, 0.0, -W),
                  _line(0.0, -W, R, -W)] + _low_bowl(),
    "6": lambda: _bowl() + [_line(0.0, -R, 0.0, TOP_Y),
                            _arc(R, TOP_Y, R, math.pi, 1.5 * math.pi + math.pi / 6)],
    "7": lambda: [_line(0.0, -ASCENDER, W, -ASCENDER), _line(W, -ASCENDER, SMALL_R, 0.0)],
    "8": lambda: make_logo.circle_pieces(R, -R, R) + [
        _arc(R, SMALL_TOP_Y, SMALL_R, math.pi, 2 * math.pi),
        _line(R + SMALL_R, SMALL_TOP_Y, R + SMALL_R, SMALL_LOW_Y),
        _arc(R, SMALL_LOW_Y, SMALL_R, 0.0, math.pi),
        _line(R - SMALL_R, SMALL_LOW_Y, R - SMALL_R, SMALL_TOP_Y)],
    "9": lambda: make_logo.circle_pieces(R, TOP_Y, R) + [
        _line(W, TOP_Y, W, -R), _arc(R, -R, R, 0.0, 0.5 * math.pi + math.pi / 6)],
    "D": lambda: [_line(0.0, 0.0, 0.0, -ASCENDER), _line(0.0, -ASCENDER, R, -ASCENDER),
                  _arc(R, TOP_Y, R, 1.5 * math.pi, 2 * math.pi), _line(W, TOP_Y, W, -R),
                  _arc(R, -R, R, 0.0, 0.5 * math.pi), _line(R, 0.0, 0.0, 0.0)],
    ",": lambda: [_line(0.25 * W, 0.0, 0.0, 0.5 * W)],
    "?": lambda: [_arc(R, TOP_Y, R, math.pi, 2.5 * math.pi),
                  _line(R, TOP_Y + R, R, -0.5 * W), _dot(R, 0.0)],
    "!": lambda: [_line(0.0, -ASCENDER, 0.0, -0.5 * W), _dot(0.0, 0.0)],
    "_": lambda: [_line(0.0, 0.0, DASH_WIDTH, 0.0)],
    "¯": lambda: [_line(0.0, -ASCENDER, DASH_WIDTH, -ASCENDER)],
    "\\": lambda: [_line(0.0, -ASCENDER, 0.75 * W, 0.0)],
    "/": lambda: [_line(0.0, 0.0, 0.75 * W, -ASCENDER)],
    "(": lambda: [_arc(R, TOP_Y, R, math.pi, 1.5 * math.pi),
                  _line(0.0, TOP_Y, 0.0, DESCENDER - R),
                  _arc(R, DESCENDER - R, R, 0.5 * math.pi, math.pi)],
    ")": lambda: [_arc(0.0, TOP_Y, R, 1.5 * math.pi, 2 * math.pi),
                  _line(R, TOP_Y, R, DESCENDER - R),
                  _arc(0.0, DESCENDER - R, R, 0.0, 0.5 * math.pi)],
    "♥": _heart,
    "⚡": lambda: [_line(0.75 * W, -ASCENDER, 0.0, -0.8 * W), _line(0.0, -0.8 * W, W, -W),
                  _line(W, -W, 0.25 * W, 0.0)],
    "ツ": lambda: [_line(0.0, -1.15 * W, 0.2 * W, -0.8 * W),
                  _line(0.45 * W, -1.3 * W, 0.65 * W, -0.95 * W),
                  _line(1.2 * W, -1.4 * W, 1.2 * W, -R),
                  _arc(1.2 * W - R, -R, R, 0.0, 0.5 * math.pi),
                  _line(1.2 * W - R, 0.0, 0.3 * W, 0.3 * W)],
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
    dot at (0, 0); ":" is exactly two dots (zero-length line pieces), at (0, 0) and at (0, -W).
    Shapes: the stems of "j" and "l" end in a quarter arc of radius SMALL_R (the
    arc is "l"'s last piece; "j"'s last piece is its dot); "j"'s arc ends at (0, DESCENDER),
    "l"'s at (SMALL_R, 0); "s" uses only radius SMALL_R and otherwise
    horizontal and vertical lines; "g" and "y" end in a half arc of radius R about
    (R, DESCENDER - R) from angle 0 to pi (a1 > a0, clockwise on screen: right side, over the
    bottom, to the left side); "f" and "r" carry an arc of radius R from angle pi
    to 5 pi / 3 (30 degrees past the top); "f"'s crossbar at y = -W runs from x = 0 to x = R;
    "e" is the arc of "c" plus one straight line from that arc's upper end to the point of the
    bowl's left side at y = -W / 3.
    Digits "0"-"9": arcs of radius R or SMALL_R only (within 1e-9); every sample has
    -ASCENDER <= y <= 0 and 0 <= x <= glyph_width(d) (within 1e-9); each digit has a sample within
    SAMPLE_STEP of y = -ASCENDER and one within SAMPLE_STEP of y = 0. "0" is an upright oval, two
    half circles of radius R joined by stems; "1" is a stem at x = ONE_WIDTH with a straight flag
    rising to its top from (0, -ASCENDER + ONE_WIDTH); "2" is _two; "3" is a narrow upper bowl of
    radius SMALL_R over the open lower bowl of radius R, "5" a top bar and a stem with a square
    corner into that same lower bowl; "4" is a stem at x = 0.75 W, a diagonal from its top to
    (0, -R) and a crossbar at y = -R; "6" is the bowl of "o" with a stem that hooks to the right
    at the ascender line, "9" the same turned half round; "7" is a top bar and a diagonal to
    (SMALL_R, 0); "8" is the bowl of "o" carrying an upright oval of radius SMALL_R.
    "-" is exactly one line piece from (0, -W/2) to (0.6 W, -W/2).
    Symbols: "D" is a stem at x = 0 from the baseline to y = -ASCENDER, bars along y = -ASCENDER
    and y = 0 from x = 0 to x = R, and the right side of "0" (two quarter arcs of radius R
    about (R, TOP_Y) and (R, -R) joined by a stem at x = W); "," is one line from (0.25 W, 0) to
    (0, 0.5 W); "?" is an arc of radius R about (R, TOP_Y) from pi to 2.5 pi, a line from
    (R, TOP_Y + R) to (R, -0.5 W) and a dot at (R, 0); "!" is a line from (0, -ASCENDER) to
    (0, -0.5 W) and a dot at (0, 0); "_" and "¯" are one line of length
    0.6 W along y = 0 and y = -ASCENDER, from x = 0; "\\" runs from (0, -ASCENDER) to (0.75 W, 0)
    and "/" from (0, 0) to (0.75 W, -ASCENDER); "(" and ")" are mirror images about x = R / 2:
    a quarter arc of radius R into a stem at x = 0 (resp. x = R) from y = TOP_Y to
    y = DESCENDER - R and a quarter arc out, reaching y = -ASCENDER and y = DESCENDER;
    "♥" (heart) has two arcs of radius R about (R, TOP_Y) and (3R, TOP_Y), which meet at
    (W, TOP_Y), and two lines from the tip (W, 0), each tangent to its arc at the arc's other
    end (the line's direction is perpendicular to the radius there, within 1e-9); its pieces are
    mirror-symmetric about x = W (within 1e-9) and reach y = -ASCENDER; "⚡" (lightning) is
    three lines through (0.75 W, -ASCENDER), (0, -0.8 W), (W, -W), (0.25 W, 0) in that order;
    "ツ" is two lines of the ticks (0, -1.15 W)-(0.2 W, -0.8 W) and (0.45 W, -1.3 W)-
    (0.65 W, -0.95 W), a stem at x = 1.2 W from y = -1.4 W to y = -R, a quarter arc of radius R
    about (1.2 W - R, -R) from 0 to 0.5 pi and a line from (1.2 W - R, 0) to (0.3 W, 0.3 W)."""
    if ch in LOGO_LETTERS and len(ch) == 1:
        return make_logo.glyph_pieces(ch)
    return _PIECES[ch]()


def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", ".", ":", "!"; 0.25 W for ","; SMALL_R for
    "j", "l"; R for "(", ")"; 2 SMALL_R for "s"; 0.6 W for "-", "_", "¯"; 0.75 W for "f",
    "r", "t", "\\", "/"; 1.2 W for "ツ"; 2 W for "m", "w", "♥"; ONE_WIDTH (0.4 W, the reach of
    its flag left of the stem) for "1"; SPACE for " "; W for every other char of CHARS (so "D",
    "?", "⚡", "0" and "2"-"9").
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
    '<c>'" (so "Grab" -> "unsupported character 'G'" and "a;b" -> "unsupported character ';'";
    "U", "D", the digits and every symbol of CHARS (":", ",", "?", "!", "-", "_", "¯", "\\", "/",
    "(", ")", "♥", "⚡", "ツ") are supported)."""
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


# ISSUE 26-12-15-23 Logo lettering: a dash after a t fuses with the crossbar and touches the next letter
# ISSUE 26-12-15-22 Logo lettering: a dot after a dash slides under the dash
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


# ISSUE 26-12-07-15 a full stop after an open letter tucks under it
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
    LETTER_GAP - STROKE (4.6); the one exception is a glyph with no sample within LETTER_GAP
    vertically of the earlier glyphs, which among two-glyph words is a pair whose samples are all at
    least LETTER_GAP apart vertically (for example "-" beside "." or ":", "¯" beside a glyph confined to the
    x-height band or to the baseline marks, "-" beside ","): it takes the box rule and
    sits farther away than LETTER_GAP. "unbound" is placed at origin_x + i * (W + LETTER_GAP) within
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
