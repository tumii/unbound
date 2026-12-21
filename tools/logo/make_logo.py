#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""Generates the unbound logo, its wordmark and the navigation icons as SVG, and the
application icon's shape as C++ data, from their construction rules.

The logo is a black shield whose top edge falls from left to right and
curves inwards. Inside it the letters of "unbound" sit along a U: the
capital U at the top of the left arm, `n` and `b` down the left side, `o`
at the bottom, `u`, `n` and `d` up the right arm. Letter bowls, not stems,
set the spacing: one step round the curve to `b` and `u`, a step up each
arm to the `n`, and a last step to the capital U and to `d`. The arms are
mirror images: both `n` at one height, `u` level with `b`, and the bowl of
`d` level with the bowl of the capital U, which has the same diameter, so
both bowls end at one height. `b` and `d` are turned so that their stems
lie on one line and point at each other; `u` is turned as `b`'s mirror
image. Every letter is one mono-thickness stroke (perfectly round bowls and
arches, stems no longer than the shape needs) and is drawn only as the
outline of that stroke, with a glow. Below the shield the word "Unbound" is
set upright from the same glyphs.

Spacing contract: the gap between two placed letters is the minimum distance
between their centre-line samples (glyph_points) minus STROKE. Over the
neighbour pairs (o,b), (o,u), (b,n1), (u,n2), (n1,U), (n2,d) every gap is at
least 5.5, (max - min) / mean of the six gaps is at most 0.40, and
gap(o,u) / gap(o,b) is at least 0.72.

Shield rule: the straight sides stand SHIELD_MARGIN outside the lettering's
widest stroke edge, symmetric about the letter path's axis, and run down to
the y of the letter path's circle centre, where the arms turn into the half
circle. Two cubic curves close the bottom in a point; the point is the
highest one at which every bottom-curve sample keeps SHIELD_MARGIN from
every letter stroke edge. The top edge falls by SHIELD_SLOPE per unit width
and sags inwards; at the capital U's left-leg centre line it lies
SHIELD_TOP_GAP above that leg's top. The edge glows with a band one OUTLINE
wide inside the black fill.

Spike rule: the capital U's right leg ends in a spike and a second spike
stands on the inside of its left leg, both on one axis parallel to the line
from `d`'s centre to `b`'s centre. The left spike's base starts where the
left leg meets the inner bowl; the right leg's outer top corner is where
the axis crosses the leg's outer side. The gap between the two apexes, as a
fraction of the axis length between the legs' inner sides, equals the gap
between the stem tips of `b` and `d` as a fraction of their centre distance.

Icon rule: the application icon is the shield carrying only the capital U,
enlarged and drawn as an outline. (1) A letter-space point (x, y) of the U's
outline lands at (cx + ICON_U_SCALE * (x - CAP_W / 2),
Y + ICON_U_SCALE * y), cx the shield's axis; CAP_W / 2 is the centre of the
outline's x extent, so the U is centred on the axis. Y is found by bisection
(tolerance 0.05) so that the U's smallest distance to the shield's top edge
equals its smallest distance to the bottom curves; those two clearances and
the smaller distance from the U's x extent to a straight side are each at
least ICON_OUTLINE + ICON_GAP: the dark gap between the shield's glow band
and the U is at least ICON_GAP. (2) The U's outline is walked through the corners of
cap_u_outline() with samples no more than SAMPLE_STEP apart in letter space:
the outer bowl as an arc of radius CAP_W / 2 + STROKE / 2, the inner bowl as
an arc of radius CAP_W / 2 - STROKE / 2, both about (CAP_W / 2, -CAP_W / 2),
everything else as lines. (3) The view box is a square whose side is the
shield's height plus 2 * ICON_PAD, centred on the centre of the shield's
bounding box. The shield edge and the U's outline each glow with a band
ICON_OUTLINE wide inside the shape, blurred with ICON_GLOW_SIGMA.

The word and the icons are standalone SVGs for the browser panel's top bar,
drawn with a thicker outline (SMALL_OUTLINE) so it stays visible at small
sizes. The icons are filled with currentColor, except the record icon's centre dot, which
is always #e05555. Every SVG prefixes all of its ids with its own prefix, so several of
them can share one page.

Outputs:
  docs/art/logo/unbound_logo.svg   the full logo (shield and word)
  docs/art/logo/unbound_mark.svg   the shield alone
  src/unbound/serve/logo_svg.hpp   logo, mark, word and icons as C++ strings, for the panel
  src/unbound/app/app_icon_shape.hpp   the application icon's outlines and constants

Usage: python3 tools/logo/make_logo.py [--check]
--check exits 1 when a committed output differs from what this script writes.
"""

import functools
import math
import os
import pathlib
import re
import sys

ROOT = pathlib.Path(os.path.abspath(__file__)).parents[2]

# Glyph metrics, in logo units. Each glyph is a stroke centre line; W is the
# centre-line diameter of every round part, so `o`, `n`, `u`, the bowls of
# `b` and `d` and the capital U's bowl are all W wide.
W = 30.0
R = W / 2
STROKE = 8.0
ASCENDER = 1.75 * W
OUTLINE = 1.7
CAP_W = W
CAP_LEFT = 1.85 * W

SMALL_OUTLINE = 2.2
SMALL_MARGIN = 5.0

SHIELD_MARGIN = 18.0
SHIELD_TOP_GAP = 45.0
SHIELD_SLOPE = 34.0 / 200.0
SHIELD_SAG_PER_WIDTH = 14.0 / 200.0

# The U the letters follow inside the shield: two vertical arms joined by a
# half circle; letters sit on it at arc-length steps from the bottom.
PATH_LEFT_X = 42.0
PATH_RIGHT_X = 158.0
PATH_BOTTOM_Y = 232.0
PATH_STEP_CURVE = 51.0
PATH_STEP_ARM = 56.0
PATH_STEP_TOP = 50.0

SAMPLE_STEP = 0.5

# The application icon: the capital U's enlargement, the least dark gap between
# the shield's glow band and the U's outline in logo units, the width of the
# glow bands inside the shield edge and inside the U's outline, the glow blur's
# standard deviation and the margin round the shield in the view box.
ICON_U_SCALE = 2.8
ICON_GAP = 25.8
# The glow fills the U's core, so the icon's U reads as a glowing letter, not a hollow outline.
ICON_OUTLINE = 9.0
ICON_GLOW_SIGMA = 6.0
ICON_PAD = 3 * ICON_GLOW_SIGMA

GLOW = "#8fd6a0"
SHIELD_FILL = "#000000"

LETTER_NAMES = ("U", "n1", "b", "o", "u", "n2", "d")
ICON_NAMES = ("play", "record", "settings", "loadouts", "info", "map")


def f(v):
    r"""\brief A coordinate as short text (two decimals, trailing zeros dropped)."""
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


# --- glyph centre lines --------------------------------------------------
# Letter space: baseline at y = 0, x-height at y = -W, x from 0 to the
# glyph width. SVG y grows downwards. A piece is ("line", p0, p1) or
# ("arc", centre, radius, angle0, angle1) with angles in radians, the point
# at angle a being centre + radius * (cos a, sin a).


def circle_pieces(cx, cy, r):
    r"""\brief A full circle as one arc piece."""
    return [("arc", (cx, cy), r, 0.0, 2 * math.pi)]


def glyph_pieces(letter):
    r"""\brief The centre-line pieces of a glyph in letter space.
    \pre letter is one of "o", "n", "u", "b", "d", "U"; anything else raises KeyError."""
    cr = CAP_W / 2
    pieces = {
        "o": lambda: circle_pieces(R, -R, R),
        "n": lambda: [("line", (0.0, 0.0), (0.0, -R)), ("arc", (R, -R), R, math.pi, 2 * math.pi),
                      ("line", (W, -R), (W, 0.0))],
        "u": lambda: [("line", (0.0, -W), (0.0, -R)), ("arc", (R, -R), R, math.pi, 0.0),
                      ("line", (W, -R), (W, -W))],
        "b": lambda: circle_pieces(R, -R, R) + [("line", (0.0, -R), (0.0, -ASCENDER))],
        "d": lambda: circle_pieces(R, -R, R) + [("line", (W, -R), (W, -ASCENDER))],
        "U": lambda: [("line", (0.0, -CAP_LEFT), (0.0, -cr)), ("arc", (cr, -cr), cr, math.pi, 0.0),
                      ("line", (CAP_W, -cr), (CAP_W, cap_u_spikes()["corner"][1]))],
    }
    return pieces[letter]()


def piece_d(piece):
    r"""\brief One centre-line piece as SVG path data."""
    if piece[0] == "line":
        (x0, y0), (x1, y1) = piece[1], piece[2]
        if x0 == x1 and y0 == y1:
            return f"M {f(x0)} {f(y0)} l 0 0.01"
        return f"M {f(x0)} {f(y0)} L {f(x1)} {f(y1)}"
    _, (cx, cy), r, a0, a1 = piece
    if abs(a1 - a0) >= 2 * math.pi - 1e-9:
        return (f"M {f(cx + r)} {f(cy)} A {f(r)} {f(r)} 0 1 1 {f(cx - r)} {f(cy)} "
                f"A {f(r)} {f(r)} 0 1 1 {f(cx + r)} {f(cy)}")
    sweep = 1 if a1 > a0 else 0
    large = 1 if abs(a1 - a0) > math.pi else 0
    return (f"M {f(cx + r * math.cos(a0))} {f(cy + r * math.sin(a0))} "
            f"A {f(r)} {f(r)} 0 {large} {sweep} {f(cx + r * math.cos(a1))} {f(cy + r * math.sin(a1))}")


def sample_piece(piece):
    r"""\brief Points along one piece, consecutive points no more than SAMPLE_STEP apart."""
    if piece[0] == "line":
        (x0, y0), (x1, y1) = piece[1], piece[2]
        n = max(1, math.ceil(math.hypot(x1 - x0, y1 - y0) / SAMPLE_STEP))
        return [(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n) for i in range(n + 1)]
    _, (cx, cy), r, a0, a1 = piece
    n = max(1, math.ceil(abs(a1 - a0) * r / SAMPLE_STEP))
    return [(cx + r * math.cos(a0 + (a1 - a0) * i / n), cy + r * math.sin(a0 + (a1 - a0) * i / n))
            for i in range(n + 1)]


# --- placement -----------------------------------------------------------


def transform(tx, ty, deg):
    r"""\brief An SVG transform: translate by (tx, ty), then rotate by deg degrees."""
    return f"translate({f(tx)} {f(ty)}) rotate({f(deg)})"


def rot(x, y, deg):
    r"""\brief (x, y) rotated by deg degrees about the origin (SVG sense)."""
    a = math.radians(deg)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


def glyph_width(letter):
    r"""\brief The centre-line width of a glyph."""
    return CAP_W if letter == "U" else W


def place_centered(cx, cy, deg, letter):
    r"""\brief A transform putting the letter's body centre at (cx, cy), turned by deg."""
    rx, ry = rot(glyph_width(letter) / 2, -R, deg)
    return transform(cx - rx, cy - ry, deg)


def path_point(t):
    r"""\brief The point and letter turn at arc length t along the letter path.
    \detail The letter path is two vertical arms at x = PATH_LEFT_X and x = PATH_RIGHT_X
    joined below by a half circle of radius (PATH_RIGHT_X - PATH_LEFT_X) / 2 whose lowest point
    is at y = PATH_BOTTOM_Y; the circle's centre is ((PATH_LEFT_X + PATH_RIGHT_X) / 2,
    PATH_BOTTOM_Y - (PATH_RIGHT_X - PATH_LEFT_X) / 2), where the arms meet the half circle.
    t = 0 is the bottom; t < 0 runs up the left arm, t > 0 up the right one.
    The turn keeps a letter's top facing the inside of the U."""
    radius = (PATH_RIGHT_X - PATH_LEFT_X) / 2
    cx, cy = (PATH_LEFT_X + PATH_RIGHT_X) / 2, PATH_BOTTOM_Y - radius
    quarter = math.pi * radius / 2
    side = -1.0 if t < 0 else 1.0
    s = abs(t)
    if s <= quarter:
        a = s / radius
        return cx + side * radius * math.sin(a), cy + radius * math.cos(a), -side * math.degrees(a)
    return cx + side * radius, cy - (s - quarter), -side * 90.0


@functools.lru_cache(maxsize=None)
def _letter_centres():
    arcs = {
        "U": -(PATH_STEP_CURVE + PATH_STEP_ARM + PATH_STEP_TOP),
        "n1": -(PATH_STEP_CURVE + PATH_STEP_ARM),
        "b": -PATH_STEP_CURVE,
        "o": 0.0,
        "u": PATH_STEP_CURVE,
        "n2": PATH_STEP_CURVE + PATH_STEP_ARM,
        "d": PATH_STEP_CURVE + PATH_STEP_ARM + PATH_STEP_TOP,
    }
    points = {name: path_point(t) for name, t in arcs.items()}
    bx, by, _ = points["b"]
    dx, dy, _ = points["d"]
    ang = math.degrees(math.atan2(dx - bx, -(dy - by)))
    turns = {"U": 0.0, "n1": points["n1"][2], "b": ang, "o": 0.0, "u": -ang,
             "n2": points["n2"][2], "d": ang + 180.0}
    return tuple((name, (points[name][0], points[name][1], turns[name])) for name in LETTER_NAMES)


def letter_centres():
    r"""\brief Centre and turn of each letter in the shield, keyed by LETTER_NAMES.
    \detail The centre is the bowl or arch centre (for U the bowl centre) in shield coordinates
    (SVG, y down); the turn is the glyph's rotation in degrees. Centres lie on the letter path
    (path_point) at arc lengths 0 (o), -/+PATH_STEP_CURVE (b, u), -/+(PATH_STEP_CURVE +
    PATH_STEP_ARM) (n1, n2), -/+(PATH_STEP_CURVE + PATH_STEP_ARM + PATH_STEP_TOP) (U, d). Turns:
    U and o 0; n1, n2 the path turn; b so that its stem points at d's centre; d that + 180; u
    minus b's turn. Mirror pairs (b,u), (n1,n2), (U,d) share a y."""
    return dict(_letter_centres())


def shield_layout():
    r"""\brief (glyph letter, SVG transform) for the seven letters, in LETTER_NAMES order,
    placed at letter_centres().
    \detail The capital U stays upright with its bowl centre on its letter centre."""
    items = []
    for name, (x, y, deg) in letter_centres().items():
        letter = name[0]
        if letter == "U":
            items.append(("U", transform(x - CAP_W / 2, y + CAP_W / 2, 0)))
        else:
            items.append((letter, place_centered(x, y, deg, letter)))
    return items


_TRANSFORM_RE = re.compile(
    r"translate\(\s*(-?[\d.]+)\s+(-?[\d.]+)\s*\)\s*rotate\(\s*(-?[\d.]+)\s*\)")


def apply_transform(points, tf):
    r"""\brief Points mapped by a transform of the form produced by transform()."""
    m = _TRANSFORM_RE.fullmatch(tf.strip())
    if m is None:
        raise ValueError(f"transform not of the form translate(x y) rotate(deg): {tf!r}")
    tx, ty, deg = float(m.group(1)), float(m.group(2)), float(m.group(3))
    out = []
    for x, y in points:
        rx, ry = rot(x, y, deg)
        out.append((tx + rx, ty + ry))
    return out


def glyph_points(letter, transform):
    r"""\brief Samples, no more than 0.5 units apart, of the glyph's stroke centre line after
    `transform`.
    \pre letter is one of "o", "n", "u", "b", "d", "U"; anything else raises KeyError.
    \pre `transform` has the form "translate(<x> <y>) rotate(<deg>)"; anything else raises
    ValueError.
    \detail The samples follow the glyph's centre-line pieces in turn, consecutive samples
    within a piece no more than 0.5 apart; between pieces the walk may jump. A glyph of N pieces
    has at most N - 1 jumps; N is 1 for "o", 2 for "b" and "d", 3 for "n", "u" and "U".
    For "U" the centre line is the bowl (radius CAP_W/2) and both legs up to their
    tops (left: CAP_LEFT; right: the spike corner's y); the spikes are not sampled.
    The clear gap between two placed glyphs is the minimum sample distance minus STROKE."""
    points = []
    for piece in glyph_pieces(letter):
        points += sample_piece(piece)
    return apply_transform(points, transform)


# --- the capital U -------------------------------------------------------


@functools.lru_cache(maxsize=None)
def _cap_u_spikes():
    h = STROKE / 2
    cr = CAP_W / 2
    half_base = 0.6 * STROKE
    c = letter_centres()
    bx, by = c["b"][0], c["b"][1]
    dx, dy = c["d"][0], c["d"][1]
    big_d = math.hypot(bx - dx, by - dy)
    ax, ay = (bx - dx) / big_d, (by - dy) / big_d
    bc = (h, -cr - half_base)
    to_corner = CAP_W / -ax
    corner = (bc[0] - ax * to_corner, bc[1] - ay * to_corner)
    cross_r = (corner[0] + ax * STROKE / -ax, corner[1] + ay * STROKE / -ax)
    span = (CAP_W - STROKE) / -ax
    gap = big_d - 2 * (ASCENDER - R + STROKE / 2)
    frac = gap / big_d
    if frac <= 0:
        sys.exit("make_logo: the b-d stem tips overlap (stem-tip gap fraction not positive)")
    if corner[1] <= -CAP_LEFT:
        sys.exit("make_logo: the capital U's right-leg corner is not below its left-leg top")
    spike_len = span * (1 - frac) / 2
    apex_r = (cross_r[0] + ax * spike_len, cross_r[1] + ay * spike_len)
    apex_l = (bc[0] - ax * spike_len, bc[1] - ay * spike_len)
    return (
        ("corner", corner),
        ("cross_r", cross_r),
        ("apex_r", apex_r),
        ("base_r", (CAP_W - h, cross_r[1] + 1.25 * STROKE)),
        ("base_l_low", (h, -cr)),
        ("base_l_high", (h, -cr - 2 * half_base)),
        ("apex_l", apex_l),
    )


def cap_u_spikes():
    r"""\brief The capital U's spike points in letter space (baseline y = 0, left leg centre
    line x = 0): "corner", "cross_r", "apex_r", "base_r", "base_l_low", "base_l_high", "apex_l".
    \detail The axis runs from "corner" through the left spike's base centre (the midpoint
    of "base_l_low" and "base_l_high"), parallel to the
    line from d's centre to b's centre. "base_l_low" is (STROKE/2, -CAP_W/2). "corner" has
    x = CAP_W + STROKE/2. |apex_r - apex_l| divided by the axis length between the legs'
    inner sides equals (D - 2*(ASCENDER - R + STROKE/2)) / D, D the b-d centre distance.
    Exits (SystemExit) when that fraction is not positive or the corner is not below the left
    leg's top."""
    return dict(_cap_u_spikes())


def cap_u_outline():
    r"""\brief The capital U as one closed outline (not a centre line), in letter space.
    \detail The left leg's top is cut along SHIELD_SLOPE; the right leg ends in the spike of
    cap_u_spikes() and the left leg carries the second spike on its inner side."""
    h = STROKE / 2
    cr = CAP_W / 2
    ro, ri = cr + h, cr - h
    s = cap_u_spikes()
    lt_out = (-h, -CAP_LEFT - SHIELD_SLOPE * h)
    lt_in = (h, -CAP_LEFT + SHIELD_SLOPE * h)
    pts = [
        f"M {f(lt_out[0])} {f(lt_out[1])}",
        f"L {f(-h)} {f(-cr)}",
        f"A {f(ro)} {f(ro)} 0 0 0 {f(CAP_W + h)} {f(-cr)}",
        f"L {f(s['corner'][0])} {f(s['corner'][1])}",
        f"L {f(s['apex_r'][0])} {f(s['apex_r'][1])}",
        f"L {f(s['base_r'][0])} {f(s['base_r'][1])}",
        f"L {f(CAP_W - h)} {f(-cr)}",
        f"A {f(ri)} {f(ri)} 0 0 1 {f(s['base_l_low'][0])} {f(s['base_l_low'][1])}",
        f"L {f(s['apex_l'][0])} {f(s['apex_l'][1])}",
        f"L {f(s['base_l_high'][0])} {f(s['base_l_high'][1])}",
        f"L {f(lt_in[0])} {f(lt_in[1])}",
        "Z",
    ]
    return " ".join(pts)


# --- the shield ----------------------------------------------------------


def lettering_points():
    r"""\brief All centre-line samples of the letters inside the shield."""
    points = []
    for letter, tf in shield_layout():
        points += glyph_points(letter, tf)
    return points


def cubic(p0, p1, p2, p3, t):
    r"""\brief The point at parameter t of a cubic Bezier curve."""
    u = 1 - t
    return (u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
            u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1])


def quad(p0, p1, p2, t):
    r"""\brief The point at parameter t of a quadratic Bezier curve."""
    u = 1 - t
    return (u * u * p0[0] + 2 * u * t * p1[0] + t * t * p2[0],
            u * u * p0[1] + 2 * u * t * p1[1] + t * t * p2[1])


def sample_curve(fn, controls):
    r"""\brief Points along a Bezier curve, consecutive points no more than SAMPLE_STEP apart."""
    fine = [fn(*controls, i / 400) for i in range(401)]
    length = sum(math.dist(a, b) for a, b in zip(fine, fine[1:]))
    n = max(1, math.ceil(2 * length / SAMPLE_STEP))
    return [fn(*controls, i / n) for i in range(n + 1)]


def bottom_controls(cx, hs, side_end, tip):
    r"""\brief Control points of the right and left bottom curves, each from a side to the tip."""
    right = ((cx + hs, side_end), (cx + hs, side_end + 0.62 * hs), (cx + 0.48 * hs, tip - 0.28 * hs),
             (cx, tip))
    left = ((cx - hs, side_end), (cx - hs, side_end + 0.62 * hs), (cx - 0.48 * hs, tip - 0.28 * hs),
            (cx, tip))
    return right, left


def min_distance(samples, points):
    r"""\brief The smallest distance between any sample and any point."""
    best = math.inf
    for sx, sy in samples:
        for px, py in points:
            d = (sx - px) ** 2 + (sy - py) ** 2
            if d < best:
                best = d
    return math.sqrt(best)


@functools.lru_cache(maxsize=None)
def _shield_geometry():
    cx = (PATH_LEFT_X + PATH_RIGHT_X) / 2
    pts = lettering_points()
    hs = max(abs(x - cx) for x, _ in pts) + STROKE / 2 + SHIELD_MARGIN
    left, right, width = cx - hs, cx + hs, 2 * hs
    side_end = PATH_BOTTOM_Y - (PATH_RIGHT_X - PATH_LEFT_X) / 2
    slant = SHIELD_SLOPE * width
    sag = SHIELD_SAG_PER_WIDTH * width
    ux, uy, _ = letter_centres()["U"]
    x_u = ux - CAP_W / 2
    y_u_top = uy + CAP_W / 2 - CAP_LEFT
    t = (x_u - left) / width
    top_left = y_u_top - SHIELD_TOP_GAP - (2 * t * (1 - t) * (slant / 2 + 2 * sag) + t * t * slant)
    clear = SHIELD_MARGIN + STROKE / 2
    low = [p for p in pts if p[1] > side_end - clear]

    def fits(tip):
        for controls in bottom_controls(cx, hs, side_end, tip):
            if min_distance(sample_curve(cubic, controls), low) < clear:
                return False
        return True

    lo, hi = side_end + hs, side_end + 4 * hs
    while hi - lo > 0.05:
        mid = (lo + hi) / 2
        if fits(mid):
            hi = mid
        else:
            lo = mid
    return (("left", left), ("right", right), ("top_left", top_left),
            ("top_right", top_left + slant), ("side_end", side_end), ("tip", hi), ("cx", cx))


def shield_geometry():
    r"""\brief The fitted shield: "left", "right" (x of the straight sides), "top_left",
    "top_right" (y of the top edge's ends), "side_end" (y where the sides end), "tip" (y of the
    bottom point), "cx" (x of the axis).
    \detail Design: the nearer straight side is SHIELD_MARGIN from the lettering's stroke edge;
    the bottom curves keep at least SHIELD_MARGIN and, at the tip found by bisection, come
    within 0.05 units of it; side_end is the letter path's circle centre y; at the capital U's
    left-leg centre x the top edge is SHIELD_TOP_GAP above that leg's top centre."""
    return dict(_shield_geometry())


def top_controls(g):
    r"""\brief Control points of the shield's top edge, left to right."""
    slant = g["top_right"] - g["top_left"]
    sag = SHIELD_SAG_PER_WIDTH * (g["right"] - g["left"])
    return ((g["left"], g["top_left"]), (g["cx"], g["top_left"] + slant / 2 + 2 * sag),
            (g["right"], g["top_right"]))


def shield_outline_points():
    r"""\brief Samples of the shield outline as one closed walk, each tagged "top", "side" or
    "bottom".
    \detail The walk runs along the top edge from left to right, down the right side, along the
    right bottom curve to the tip, up the left bottom curve, and up the left side back to the
    start. Consecutive samples, the last and the first included, are no more than 0.5 units
    apart."""
    g = shield_geometry()
    hs = g["right"] - g["cx"]
    right, left = bottom_controls(g["cx"], hs, g["side_end"], g["tip"])
    out = [(x, y, "top") for x, y in sample_curve(quad, top_controls(g))]
    out += [(x, y, "side") for x, y in
            sample_piece(("line", (g["right"], g["top_right"]), (g["right"], g["side_end"])))]
    out += [(x, y, "bottom") for x, y in sample_curve(cubic, right)]
    out += [(x, y, "bottom") for x, y in reversed(sample_curve(cubic, left))]
    out += [(x, y, "side") for x, y in
            sample_piece(("line", (g["left"], g["side_end"]), (g["left"], g["top_left"])))]
    return out


def shield_path():
    r"""\brief The shield outline as SVG path data (M, Q, L, C, C, Z)."""
    g = shield_geometry()
    hs = g["right"] - g["cx"]
    (l0, q1, r0) = top_controls(g)
    right, left = bottom_controls(g["cx"], hs, g["side_end"], g["tip"])
    return (
        f"M {f(l0[0])} {f(l0[1])} Q {f(q1[0])} {f(q1[1])} {f(r0[0])} {f(r0[1])} "
        f"L {f(g['right'])} {f(g['side_end'])} "
        f"C {f(right[1][0])} {f(right[1][1])} {f(right[2][0])} {f(right[2][1])} "
        f"{f(right[3][0])} {f(right[3][1])} "
        f"C {f(left[2][0])} {f(left[2][1])} {f(left[1][0])} {f(left[1][1])} "
        f"{f(left[0][0])} {f(left[0][1])} Z"
    )


# --- the application icon -------------------------------------------------


def cap_u_outline_points():
    r"""\brief Samples of the capital U's outline as one closed walk, in letter space.
    \detail The walk passes the corners of cap_u_outline() in its order: down the left leg's
    outer side, round the outer bowl, up the right leg to the spike, back down its inner side,
    round the inner bowl, over the left spike and up the left leg's inner side to its top.
    Consecutive samples, the last and the first included, are no more than SAMPLE_STEP apart.
    The bounding box is x [-STROKE/2, CAP_W + STROKE/2],
    y [-CAP_LEFT - SHIELD_SLOPE * STROKE/2, STROKE/2]: both bowls are centred at
    y = -CAP_W/2 and the outer one has radius CAP_W/2 + STROKE/2."""
    h = STROKE / 2
    cr = CAP_W / 2
    s = cap_u_spikes()
    lt_out = (-h, -CAP_LEFT - SHIELD_SLOPE * h)
    lt_in = (h, -CAP_LEFT + SHIELD_SLOPE * h)
    pieces = [
        ("line", lt_out, (-h, -cr)),
        ("arc", (cr, -cr), cr + h, math.pi, 0.0),
        ("line", (CAP_W + h, -cr), s["corner"]),
        ("line", s["corner"], s["apex_r"]),
        ("line", s["apex_r"], s["base_r"]),
        ("line", s["base_r"], (CAP_W - h, -cr)),
        ("arc", (cr, -cr), cr - h, 0.0, math.pi),
        ("line", s["base_l_low"], s["apex_l"]),
        ("line", s["apex_l"], s["base_l_high"]),
        ("line", s["base_l_high"], lt_in),
        ("line", lt_in, lt_out),
    ]
    points = []
    for piece in pieces:
        points += sample_piece(piece)[:-1]
    return points


def place_icon_u(points, baseline_y):
    r"""\brief Letter-space points of the capital U placed in the shield by Icon rule 1, with
    the baseline at baseline_y."""
    cx = shield_geometry()["cx"]
    return [(cx + ICON_U_SCALE * (x - CAP_W / 2), baseline_y + ICON_U_SCALE * y)
            for x, y in points]


@functools.lru_cache(maxsize=None)
def _icon_layout():
    if STROKE * ICON_U_SCALE <= 2 * ICON_OUTLINE:
        sys.exit("make_logo: the icon's U stroke is not wider than its two glow bands")
    g = shield_geometry()
    outline = shield_outline_points()
    top = [(x, y) for x, y, tag in outline if tag == "top"]
    bottom = [(x, y) for x, y, tag in outline if tag == "bottom"]
    letter = cap_u_outline_points()

    def clearances(baseline_y):
        placed = place_icon_u(letter, baseline_y)
        return min_distance(placed, top), min_distance(placed, bottom)

    lo = g["top_left"] - ICON_U_SCALE * min(y for _, y in letter)
    hi = g["tip"] - ICON_U_SCALE * max(y for _, y in letter)
    while hi - lo > 0.05:
        mid = (lo + hi) / 2
        top_clear, bottom_clear = clearances(mid)
        if top_clear < bottom_clear:
            lo = mid
        else:
            hi = mid
    baseline_y = (lo + hi) / 2
    top_clear, bottom_clear = clearances(baseline_y)
    xs = [x for x, _ in place_icon_u(letter, baseline_y)]
    side_clear = min(min(xs) - g["left"], g["right"] - max(xs))
    if min(top_clear, bottom_clear, side_clear) - ICON_OUTLINE < ICON_GAP:
        sys.exit("make_logo: the icon's U leaves less than ICON_GAP of dark gap inside the "
                 "shield's glow band")
    return (("scale", ICON_U_SCALE), ("baseline_y", baseline_y), ("top_clear", top_clear),
            ("bottom_clear", bottom_clear), ("side_clear", side_clear))


def icon_layout():
    r"""\brief The capital U fitted into the icon's shield: "scale" (ICON_U_SCALE),
    "baseline_y" (the Y of Icon rule 1), "top_clear", "bottom_clear", "side_clear".
    \detail top_clear is the smallest distance from the placed U's outline samples to the
    shield outline's "top" samples, bottom_clear the same against the "bottom" samples;
    side_clear is the smaller of the distances from the U's x extent to the two straight sides.
    baseline_y is found by bisection, so |top_clear - bottom_clear| <= 0.2. All three
    clearances are at least ICON_OUTLINE + ICON_GAP: the dark gap between the shield's glow
    band and the U's outline is at least ICON_GAP. Exits (SystemExit) when a clearance falls
    below ICON_OUTLINE + ICON_GAP or when STROKE * ICON_U_SCALE <= 2 * ICON_OUTLINE."""
    return dict(_icon_layout())


def icon_u_points():
    r"""\brief cap_u_outline_points() placed in the shield by Icon rule 1: a closed walk in logo
    units, inside the shield outline, its x extent centred on the shield's axis up to
    floating-point rounding. Consecutive samples are no more than SAMPLE_STEP * ICON_U_SCALE
    apart."""
    return place_icon_u(cap_u_outline_points(), icon_layout()["baseline_y"])


def icon_view_box():
    r"""\brief The icon's square view box as (x0, y0, side), in logo units.
    \detail side is the shield's height (tip - top_left) plus 2 * ICON_PAD; the square is
    centred on the centre of the shield's bounding box, so every shield and U point keeps at
    least ICON_PAD, up to floating-point rounding, from each of its edges."""
    g = shield_geometry()
    side = g["tip"] - g["top_left"] + 2 * ICON_PAD
    return ((g["left"] + g["right"]) / 2 - side / 2, (g["top_left"] + g["tip"]) / 2 - side / 2,
            side)


def icon_point_array(brief, name, points):
    r"""\brief One documented C++ array of IconPoint, eight points to a line, kept out of
    clang-format's reach.
    \detail The declared length is the number of points; each point is written as
    `{x, y}` with f()."""
    rows = [", ".join(f"{{{f(x)}, {f(y)}}}" for x, y in points[i:i + 8])
            for i in range(0, len(points), 8)]
    return (f"/// \\brief {brief}\n"
            "// clang-format off\n"
            f"inline constexpr std::array<IconPoint, {len(points)}> {name}{{{{\n    "
            + ",\n    ".join(rows) + ",\n}};\n"
            "// clang-format on\n\n")


def icon_header():
    r"""\brief The text of app_icon_shape.hpp: the application icon's shape as C++ data.
    \detail Declares, in namespace unbound::app, the struct IconPoint and the constants
    k_icon_view_x0, k_icon_view_y0, k_icon_view_side (icon_view_box()), k_icon_outline
    (ICON_OUTLINE), k_icon_glow_sigma (ICON_GLOW_SIGMA), k_icon_glow_rgb (GLOW),
    k_icon_shield_outline (shield_outline_points() without the tags) and k_icon_u_outline
    (icon_u_points()). Each outline is a `std::array<IconPoint, N>` whose N equals the number
    of `{x, y}` points it lists; numbers are written with f()."""
    x0, y0, side = icon_view_box()
    r, g, b = (GLOW[i:i + 2] for i in (1, 3, 5))
    u_step = f(SAMPLE_STEP * ICON_U_SCALE)

    def scalar(brief, name, value):
        return f"/// \\brief {brief}\ninline constexpr float {name} = {f(value)};\n"

    return (
        "/// \\copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.\n\n"
        "// Generated by tools/logo/make_logo.py -- do not edit by hand.\n"
        "#pragma once\n\n"
        "#include <array>\n"
        "#include <cstdint>\n\n"
        "namespace unbound::app {\n\n"
        "/// \\brief A point of the icon outlines, in logo units (x right, y down).\n"
        "struct IconPoint {\n    float x;\n    float y;\n};\n\n"
        + scalar("Left edge of the icon's square view box, in logo units.", "k_icon_view_x0", x0)
        + scalar("Top edge of the icon's square view box, in logo units.", "k_icon_view_y0", y0)
        + scalar("Side length of the icon's square view box, in logo units.",
                 "k_icon_view_side", side)
        + scalar("Width of the glow band inside the shield edge and inside the U outline, in "
                 "logo units.", "k_icon_outline", ICON_OUTLINE)
        + scalar("Standard deviation of the glow blur, in logo units.", "k_icon_glow_sigma",
                 ICON_GLOW_SIGMA)
        + f"/// \\brief The glow colour (the logo's {GLOW}) as R, G, B.\n"
        f"inline constexpr std::array<std::uint8_t, 3> k_icon_glow_rgb{{0x{r}, 0x{g}, 0x{b}}};\n\n"
        + icon_point_array("The shield outline as one closed walk (last point near the first), "
                           f"samples <= {f(SAMPLE_STEP)} apart.", "k_icon_shield_outline",
                           [(x, y) for x, y, _ in shield_outline_points()])
        + icon_point_array("The capital U's outline, placed in the shield, as one closed walk, "
                           f"samples <= {u_step} apart.", "k_icon_u_outline", icon_u_points())
        + "}  // namespace unbound::app\n"
    )


# --- rendering -----------------------------------------------------------

MASK_BOX = 'x="-400" y="-400" width="1200" height="1200"'


def stroke_mask_part(letter, tf, outer, outline):
    r"""\brief Mask content for a stroked glyph: the full stroke, or the stroke less its outline."""
    width = STROKE if outer else STROKE - 2 * outline
    colour = "#fff" if outer else "#000"
    body = "".join(
        f'<path d="{piece_d(p)}" fill="none" stroke="{colour}" stroke-width="{f(width)}" '
        f'stroke-linecap="round"/>'
        for p in glyph_pieces(letter)
    )
    return f'<g transform="{tf}">{body}</g>'


def outline_mask_part(tf, clip_id, outline):
    r"""\brief Mask content for the capital U: the inner band of its outline."""
    return (
        f'<g transform="{tf}"><path d="{cap_u_outline()}" fill="none" stroke="#fff" '
        f'stroke-width="{f(2 * outline)}" stroke-linejoin="miter" stroke-miterlimit="20" '
        f'clip-path="url(#{clip_id})"/></g>'
    )


def glow_filter(prefix):
    r"""\brief The glow filter with id "<prefix>-glow"."""
    return (
        f'<filter id="{prefix}-glow" x="-20%" y="-20%" width="140%" height="140%">'
        '<feGaussianBlur in="SourceGraphic" stdDeviation="2.2" result="blur"/>'
        "<feMerge><feMergeNode in=\"blur\"/><feMergeNode in=\"blur\"/>"
        '<feMergeNode in="SourceGraphic"/></feMerge></filter>'
    )


def lettering(items, uid, prefix, outline):
    r"""\brief The glowing outlines of the placed glyphs, as SVG defs and body; ids start with uid."""
    defs = []
    outer, inner, outlines = [], [], []
    for i, (letter, tf) in enumerate(items):
        if letter == "U":
            clip_id = f"{uid}-u{i}"
            defs.append(f'<clipPath id="{clip_id}"><path d="{cap_u_outline()}"/></clipPath>')
            outlines.append(outline_mask_part(tf, clip_id, outline))
        else:
            outer.append(stroke_mask_part(letter, tf, True, outline))
            inner.append(stroke_mask_part(letter, tf, False, outline))
    defs.append(
        f'<mask id="{uid}-m" maskUnits="userSpaceOnUse" {MASK_BOX}>'
        + "".join(outer + inner + outlines)
        + "</mask>"
    )
    body = (
        f'<g filter="url(#{prefix}-glow)"><rect {MASK_BOX} '
        f'fill="{GLOW}" mask="url(#{uid}-m)"/></g>'
    )
    return defs, body


def word_layout(baseline_y, centre_x):
    r"""\brief (letter, transform) for "Unbound" set upright and centred on centre_x, and its
    total centre-line width."""
    gap = 0.42 * W
    letters = "Unbound"
    total = sum(glyph_width(c) for c in letters) + gap * (len(letters) - 1)
    x = centre_x - total / 2
    items = []
    for c in letters:
        items.append((c, transform(x, baseline_y, 0)))
        x += glyph_width(c) + gap
    return items, total


def svg(with_word):
    r"""\brief The logo as an SVG document: the shield with its lettering, and with_word adds
    "Unbound" below it.
    \detail Root <svg> carries role="img" and aria-label="unbound"; ids are prefixed "logo-"
    (with_word) or "mark-" (without)."""
    prefix = "logo" if with_word else "mark"
    margin = 10.0
    g = shield_geometry()
    inside, inside_body = lettering(shield_layout(), f"{prefix}-s", prefix, OUTLINE)
    shield = shield_path()
    clip = f"{prefix}-shield-clip"
    defs = [glow_filter(prefix), f'<clipPath id="{clip}"><path d="{shield}"/></clipPath>'] + inside
    body = [
        f'<path d="{shield}" fill="{SHIELD_FILL}"/>',
        f'<g filter="url(#{prefix}-glow)"><path d="{shield}" fill="none" stroke="{GLOW}" '
        f'stroke-width="{f(2 * OUTLINE)}" clip-path="url(#{clip})"/></g>',
        inside_body,
    ]
    min_x, max_x = g["left"], g["right"]
    min_y, max_y = g["top_left"], g["tip"]
    if with_word:
        baseline = g["tip"] + 24.0 + CAP_LEFT
        items, total = word_layout(baseline, g["cx"])
        wd, wb = lettering(items, f"{prefix}-w", prefix, OUTLINE)
        defs += wd
        body.append(wb)
        max_y = baseline + 4.0
        min_x = min(min_x, g["cx"] - total / 2)
        max_x = max(max_x, g["cx"] + total / 2)
    vb = (f"{f(min_x - margin)} {f(min_y - margin)} {f(max_x - min_x + 2 * margin)} "
          f"{f(max_y - min_y + 2 * margin)}")
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}" role="img" aria-label="unbound">'
        f"<defs>{''.join(defs)}</defs>{''.join(body)}</svg>\n"
    )


def word_svg():
    r"""\brief "Unbound" set from the logo's glyphs as a standalone SVG for the top bars.
    \detail Root <svg> carries aria-hidden="true", no aria-label; ids prefixed "word-";
    outline SMALL_OUTLINE; colour GLOW."""
    items, _ = word_layout(0.0, 0.0)
    pts = []
    for letter, tf in items:
        pts += glyph_points(letter, tf)
    pad = STROKE / 2 + SMALL_MARGIN
    min_x = min(x for x, _ in pts) - pad
    min_y = min(y for _, y in pts) - pad
    max_x = max(x for x, _ in pts) + pad
    max_y = max(y for _, y in pts) + pad
    defs, body = lettering(items, "word-l", "word", SMALL_OUTLINE)
    vb = f"{f(min_x)} {f(min_y)} {f(max_x - min_x)} {f(max_y - min_y)}"
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}" aria-hidden="true" '
        f'focusable="false"><defs>{glow_filter("word")}{"".join(defs)}</defs>{body}</svg>\n'
    )


ICON_PATHS = {
    "play": ["M -8 -14 L 14 0 L -8 14 Z"],
    "record": [piece_d(circle_pieces(0.0, 0.0, R)[0])],
    "settings": [piece_d(circle_pieces(0.0, 0.0, 8.0)[0])] + [
        piece_d(("line", (8 * math.cos(a), 8 * math.sin(a)), (15 * math.cos(a), 15 * math.sin(a))))
        for a in (math.radians(30 + 60 * k) for k in range(6))
    ],
    "loadouts": ["M -4.5 -15 L -4.5 6 A 9 9 0 0 0 4.5 15"],
    "info": ["M 0 15 L 0 -1", "M 0 -14 l 0 0.01"],
    "map": ["M -14 -14 L 14 -14 L 14 14 L -14 14 Z", "M 0 -14 L 0 14", "M -14 0 L 14 0"],
}

# Centre-line paths drawn apart from ICON_PATHS in ICON_ACCENT_FILL, by icon name.
ICON_ACCENT_PATHS = {"record": ["M 0 0 l 0 0.01"]}
# Fixed fill of the accent paths, the same in every state of the element holding the icon.
ICON_ACCENT_FILL = "#e05555"


def icon_svg(name):
    r"""\brief One navigation icon drawn in the logo's glyph style.
    \pre name in ICON_NAMES; anything else raises KeyError.
    \detail viewBox "-24 -24 48 48"; root <svg> carries aria-hidden="true", no aria-label;
    ids prefixed "icon-<name>-"; the visible outline of ICON_PATHS[name] is a rect filled
    with currentColor, through mask "icon-<name>-m", so it takes the colour of the element
    holding the icon.
    Icons listed in ICON_ACCENT_PATHS add a second rect, through its own mask
    "icon-<name>-am", for those paths with the fixed fill ICON_ACCENT_FILL in every state.
    The record icon is the ring in currentColor and the centre dot in #e05555; the dot is
    a round dot at the icon origin (0, 0), drawn with the same stroke widths as the ring.
    The loadouts icon is a lowercase "l" with a foot: one round-capped path, a vertical stem
    from the top (y -15) that runs into a quarter circle of radius 9 and ends pointing right
    (horizontal) at the bottom (y 15). The centre-line bounding box is centred on x 0.
    The map icon is a map grid: a square outline centred on the origin, split into four equal
    cells by a vertical and a horizontal line through the origin."""
    prefix = f"icon-{name}"
    box = 'x="-24" y="-24" width="48" height="48"'

    def part(paths, width, colour):
        return "".join(
            f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="{f(width)}" '
            f'stroke-linecap="round" stroke-linejoin="round"/>'
            for d in paths
        )

    def layer(paths, mask_id, fill):
        mask = (f'<mask id="{mask_id}" maskUnits="userSpaceOnUse" {box}>'
                f'{part(paths, STROKE, "#fff")}'
                f'{part(paths, STROKE - 2 * SMALL_OUTLINE, "#000")}</mask>')
        return mask, f'<rect {box} fill="{fill}" mask="url(#{mask_id})"/>'

    masks, rects = layer(ICON_PATHS[name], f"{prefix}-m", "currentColor")
    if name in ICON_ACCENT_PATHS:
        mask, rect = layer(ICON_ACCENT_PATHS[name], f"{prefix}-am", ICON_ACCENT_FILL)
        masks += mask
        rects += rect
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="-24 -24 48 48" aria-hidden="true" '
        f'focusable="false"><defs>{glow_filter(prefix)}{masks}</defs>'
        f'<g filter="url(#{prefix}-glow)">{rects}</g></svg>\n'
    )


def constant(brief, name, text):
    r"""\brief One documented C++ string constant holding an SVG document."""
    return (f"/// \\brief {brief}\n"
            f'inline constexpr char const* {name} =\n    R"SVG({text.rstrip()})SVG";\n\n')


def header(full, mark):
    r"""\brief The C++ header holding the logo, mark, word and icons as string constants."""
    icons = "".join(
        constant(f"The {n} navigation icon as an inline SVG document.", f"k_icon_{n}_svg",
                 icon_svg(n))
        for n in ICON_NAMES
    )
    return (
        "/// \\copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.\n\n"
        "// Generated by tools/logo/make_logo.py -- do not edit by hand.\n"
        "#pragma once\n\n"
        "namespace unbound {\n\n"
        + constant("The unbound logo (shield and word) as an inline SVG document.", "k_logo_svg",
                   full)
        + constant("The unbound shield alone (no word) as an inline SVG document.",
                   "k_logo_mark_svg", mark)
        + constant("The word \"Unbound\" in the logo's glyphs as an inline SVG document.",
                   "k_logo_word_svg", word_svg())
        + icons
        + "}  // namespace unbound\n"
    )


def outputs():
    r"""\brief The four generated files and their contents."""
    # ISSUE 26-12-05-06 The logo SVG rasterised large draws the wordmark and shield as solid blobs
    full = svg(True)
    mark = svg(False)
    return {
        ROOT / "docs/art/logo/unbound_logo.svg": full,
        ROOT / "docs/art/logo/unbound_mark.svg": mark,
        ROOT / "src/unbound/serve/logo_svg.hpp": header(full, mark),
        ROOT / "src/unbound/app/app_icon_shape.hpp": icon_header(),
    }


def main(argv):
    r"""\brief Writes the outputs, or with --check returns 1 when one is stale."""
    check = "--check" in argv[1:]
    stale = []
    for path, text in outputs().items():
        if check:
            if not path.exists() or path.read_text() != text:
                stale.append(path)
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
    for path in stale:
        print(f"stale: {path.relative_to(ROOT)} (run tools/logo/make_logo.py)")
    return 1 if stale else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
