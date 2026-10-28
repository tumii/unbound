#!/usr/bin/env python3
"""Generates the unbound logo as SVG from its construction rules.

The logo is a black shield whose top edge falls from left to right and
curves inwards. Inside it the letters of "unbound" sit along a U: the
capital U at the top of the left arm, `n` and `b` down the left side, `o`
at the bottom, `u`, `n` and `d` up the right arm. Letter bowls, not stems,
set the spacing: one step round the curve to `b` and `u`, tighter steps up
the arms. The arms are mirror images (both `n` at one height, `u` level
with `b`, the bowl of `d` level with the bowl of the capital U), so the
right arm ends lower because the U's legs stand taller than `d`. `b` and
`d` are turned so that their stems lie on one line and point at each other.
Every letter is one mono-thickness stroke (perfectly round bowls and
arches, stems no longer than the shape needs) and is drawn only as the
outline of that stroke, with a glow. The capital U repeats the whole mark:
its right leg is shorter and its top is a spike, cut by one line that starts
at the leg's outer top corner and points down at a second spike low on the
inside of the left leg, the way the stems of `b` and `d` point at each
other. Below the shield the word "Unbound" is set upright from the same
glyphs.

Outputs:
  docs/art/logo/unbound_logo.svg   the full logo (shield and word)
  docs/art/logo/unbound_mark.svg   the shield alone
  src/unbound/serve/logo_svg.hpp   the full logo as a C++ string, for the config panel

Usage: python3 tools/logo/make_logo.py [--check]
--check exits 1 when a committed output differs from what this script writes.
"""

import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]

# Glyph metrics, in logo units. Each glyph is a stroke centre line; W is the
# centre-line diameter of every round part, so `o`, `n`, `u` and the bowls of
# `b` and `d` are all W wide and W tall.
W = 30.0
R = W / 2
STROKE = 8.0  # stroke width of every glyph
ASCENDER = 1.75 * W  # top of the b/d stem above the baseline
OUTLINE = 1.7  # width of the visible outline of a stroke
CAP_W = 1.15 * W  # centre-line width of the capital U
CAP_LEFT = 1.85 * W  # left leg top above the baseline (at the leg's centre line)
CAP_RIGHT_DROP = 0.38 * W  # how much lower the right leg's outer corner ends

# The shield.
SHIELD_W = 200.0
SHIELD_SLANT = 34.0  # the top edge's right end is this much lower than its left
SHIELD_SAG = 14.0  # how far the top edge curves in below its chord
SHIELD_SIDE = 170.0  # straight left side length
SHIELD_H = 300.0
SLOPE = SHIELD_SLANT / SHIELD_W

# The U the letters follow inside the shield: two vertical arms joined by a
# half circle. Letters sit on it at fixed arc-length steps from the bottom:
# one step round the curve to `b` and `u`, tighter steps up the arms.
PATH_LEFT_X = 38.0
PATH_RIGHT_X = 162.0
PATH_BOTTOM_Y = 232.0  # lowest point, the centre of `o`
PATH_STEP_CURVE = 50.0  # arc length from `o` to `b` and to `u`
PATH_STEP_ARM = 48.0  # arc length between neighbouring letters further up an arm

GLOW = "#8fd6a0"
SHIELD_FILL = "#000000"


def f(v):
    """A coordinate as short text."""
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


# --- glyph centre lines --------------------------------------------------
# Letter space: baseline at y = 0, x-height at y = -W, x from 0 to the
# glyph width. SVG y grows downwards.


def glyph_o():
    return [f"M {f(W)} {f(-R)} A {f(R)} {f(R)} 0 1 1 0 {f(-R)} A {f(R)} {f(R)} 0 1 1 {f(W)} {f(-R)}"]


def glyph_n():
    # A round arch on two legs that just reach the baseline.
    return [f"M 0 0 V {f(-R)} A {f(R)} {f(R)} 0 0 1 {f(W)} {f(-R)} V 0"]


def glyph_u():
    return [f"M 0 {f(-W)} V {f(-R)} A {f(R)} {f(R)} 0 0 0 {f(W)} {f(-R)} V {f(-W)}"]


def glyph_b():
    # The stem starts where it touches the bowl.
    return glyph_o() + [f"M 0 {f(-R)} V {f(-ASCENDER)}"]


def glyph_d():
    return glyph_o() + [f"M {f(W)} {f(-R)} V {f(-ASCENDER)}"]


def cap_u_outline():
    """The capital U as one closed outline (not a centre line).

    The left leg's top is cut along the shield's slope. The right leg's top
    is a spike: its upper edge starts at the leg's outer top corner and runs
    down-inwards along the spike axis. The axis ends on the inner side of the
    left leg, low down, where a second spike points back up along it.
    """
    h = STROKE / 2
    cr = CAP_W / 2
    ro, ri = cr + h, cr - h  # outer and inner bowl radius
    left_top = -CAP_LEFT
    corner = (CAP_W + h, -CAP_LEFT + CAP_RIGHT_DROP)  # the right leg's outer top corner
    target = (h, -cr - 0.12 * W)  # where the axis meets the left leg's inner side
    dx, dy = target[0] - corner[0], target[1] - corner[1]
    length = math.hypot(dx, dy)
    ux, uy = dx / length, dy / length  # down-left along the axis

    def on_axis(t):
        return corner[0] + ux * t, corner[1] + uy * t

    # The right spike: the axis crosses the leg's inner side, then runs on.
    cross = STROKE / -ux
    spike_len = 0.45 * W
    apex_r = on_axis(cross + spike_len)
    # Its lower edge returns to the inner side; the spike is as deep as the leg.
    base_r = (CAP_W - h, on_axis(cross)[1] + 1.25 * STROKE)
    # The left spike, on the same axis, pointing back up at the right one.
    apex_l = on_axis(length - spike_len)
    half_base = 0.6 * STROKE
    lt_out = (-h, left_top - SLOPE * h)
    lt_in = (h, left_top + SLOPE * h)
    pts = [
        f"M {f(lt_out[0])} {f(lt_out[1])}",
        f"L {f(-h)} {f(-cr)}",
        f"A {f(ro)} {f(ro)} 0 0 0 {f(CAP_W + h)} {f(-cr)}",
        f"L {f(corner[0])} {f(corner[1])}",
        f"L {f(apex_r[0])} {f(apex_r[1])}",
        f"L {f(base_r[0])} {f(base_r[1])}",
        f"L {f(CAP_W - h)} {f(-cr)}",
        f"A {f(ri)} {f(ri)} 0 0 1 {f(h)} {f(-cr)}",
        f"L {f(h)} {f(target[1] + half_base)}",
        f"L {f(apex_l[0])} {f(apex_l[1])}",
        f"L {f(h)} {f(target[1] - half_base)}",
        f"L {f(lt_in[0])} {f(lt_in[1])}",
        "Z",
    ]
    return " ".join(pts)


GLYPHS = {"o": glyph_o, "n": glyph_n, "u": glyph_u, "b": glyph_b, "d": glyph_d}
WIDTH = {"o": W, "n": W, "u": W, "b": W, "d": W, "U": CAP_W}


# --- placement -----------------------------------------------------------


def transform(tx, ty, deg):
    return f"translate({f(tx)} {f(ty)}) rotate({f(deg)})"


def rot(x, y, deg):
    a = math.radians(deg)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


def place_centered(cx, cy, deg, letter):
    """A transform putting the letter's body centre at (cx, cy), turned by deg."""
    rx, ry = rot(WIDTH[letter] / 2, -R, deg)
    return transform(cx - rx, cy - ry, deg)


def path_point(t):
    """The point and letter turn at arc length t along the U path.

    t = 0 is the bottom; t < 0 runs up the left arm, t > 0 up the right one.
    The turn keeps a letter's top facing the inside of the U.
    """
    radius = (PATH_RIGHT_X - PATH_LEFT_X) / 2
    cx, cy = (PATH_LEFT_X + PATH_RIGHT_X) / 2, PATH_BOTTOM_Y - radius
    quarter = math.pi * radius / 2
    side = -1.0 if t < 0 else 1.0
    s = abs(t)
    if s <= quarter:
        a = s / radius
        return cx + side * radius * math.sin(a), cy + radius * math.cos(a), -side * math.degrees(a)
    return cx + side * radius, cy - (s - quarter), -side * 90.0


def shield_layout():
    """(letter, transform) for every glyph inside the shield."""
    centres = {}
    for name, side, steps in [("U", -1, 2), ("n1", -1, 1), ("b", -1, 0), ("o", 0, -1),
                              ("u", 1, 0), ("n2", 1, 1), ("d", 1, 2)]:
        t = 0.0 if steps < 0 else PATH_STEP_CURVE + steps * PATH_STEP_ARM
        centres[name] = path_point(side * t)
    items = []
    # The capital U stays upright with its bowl centred on its path point,
    # level with the bowl of d; its legs reach higher than d does.
    ux, uy, _ = centres["U"]
    items.append(("U", transform(ux - CAP_W / 2, uy + CAP_W / 2, 0)))
    for name, letter in [("n1", "n"), ("o", "o"), ("u", "u"), ("n2", "n")]:
        x, y, deg = centres[name]
        items.append((letter, place_centered(x, y, deg, letter)))
    # b and d: with both body centres on one line, b turned to point its stem
    # along it and d the opposite way, the two stems lie on that line.
    bx, by, _ = centres["b"]
    dx, dy, _ = centres["d"]
    ang = math.degrees(math.atan2(dx - bx, -(dy - by)))
    items.append(("b", place_centered(bx, by, ang, "b")))
    items.append(("d", place_centered(dx, dy, ang + 180.0, "d")))
    return items


# --- rendering -----------------------------------------------------------


def shield_path():
    w, s, side, h = SHIELD_W, SHIELD_SLANT, SHIELD_SIDE, SHIELD_H
    mid = w / 2
    return (
        f"M 0 0 Q {f(mid)} {f(s / 2 + 2 * SHIELD_SAG)} {f(w)} {f(s)} L {f(w)} {f(side)} "
        f"C {f(w)} {f(side + 62)} {f(mid + 48)} {f(h - 28)} {f(mid)} {f(h)} "
        f"C {f(mid - 48)} {f(h - 28)} 0 {f(side + 62)} 0 {f(side)} Z"
    )


def stroke_mask_part(letter, tf, outer):
    """Mask content for a stroked glyph: the full stroke, or the stroke less its outline."""
    width = STROKE if outer else STROKE - 2 * OUTLINE
    colour = "#fff" if outer else "#000"
    body = "".join(
        f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="{f(width)}" '
        f'stroke-linecap="round"/>'
        for d in GLYPHS[letter]()
    )
    return f'<g transform="{tf}">{body}</g>'


def outline_mask_part(tf, clip_id):
    """Mask content for the capital U: the inner band of its outline."""
    return (
        f'<g transform="{tf}"><path d="{cap_u_outline()}" fill="none" stroke="#fff" '
        f'stroke-width="{f(2 * OUTLINE)}" stroke-linejoin="miter" stroke-miterlimit="20" '
        f'clip-path="url(#{clip_id})"/></g>'
    )


def lettering(items, uid):
    """The glowing outlines of the placed glyphs, as SVG defs and body."""
    defs = []
    outer, inner, outlines = [], [], []
    for i, (letter, tf) in enumerate(items):
        if letter == "U":
            clip_id = f"{uid}-u{i}"
            defs.append(f'<clipPath id="{clip_id}"><path d="{cap_u_outline()}"/></clipPath>')
            outlines.append(outline_mask_part(tf, clip_id))
        else:
            outer.append(stroke_mask_part(letter, tf, True))
            inner.append(stroke_mask_part(letter, tf, False))
    defs.append(
        f'<mask id="{uid}-m" maskUnits="userSpaceOnUse" x="-100" y="-50" width="400" height="500">'
        + "".join(outer + inner + outlines)
        + "</mask>"
    )
    body = (
        f'<g filter="url(#logo-glow)"><rect x="-100" y="-50" width="400" height="500" '
        f'fill="{GLOW}" mask="url(#{uid}-m)"/></g>'
    )
    return defs, body


def word_layout(baseline_y):
    """(letter, transform) for "Unbound" set upright, centred on the shield."""
    gap = 0.42 * W
    letters = "Unbound"
    total = sum(WIDTH[c] for c in letters) + gap * (len(letters) - 1)
    x = SHIELD_W / 2 - total / 2
    items = []
    for c in letters:
        items.append((c, transform(x, baseline_y, 0)))
        x += WIDTH[c] + gap
    return items, total


GLOW_FILTER = (
    '<filter id="logo-glow" x="-20%" y="-20%" width="140%" height="140%">'
    '<feGaussianBlur in="SourceGraphic" stdDeviation="2.2" result="blur"/>'
    "<feMerge><feMergeNode in=\"blur\"/><feMergeNode in=\"blur\"/>"
    '<feMergeNode in="SourceGraphic"/></feMerge></filter>'
)


def svg(with_word):
    margin = 10.0
    inside, inside_body = lettering(shield_layout(), "logo-s")
    defs = [GLOW_FILTER] + inside
    body = [f'<path d="{shield_path()}" fill="{SHIELD_FILL}"/>', inside_body]
    height = SHIELD_H
    min_x, width = 0.0, SHIELD_W
    if with_word:
        baseline = SHIELD_H + 24.0 + CAP_LEFT
        items, total = word_layout(baseline)
        wd, wb = lettering(items, "logo-w")
        defs += wd
        body.append(wb)
        height = baseline + 4.0
        min_x = min(0.0, SHIELD_W / 2 - total / 2)
        width = max(SHIELD_W, total)
    vb = f"{f(min_x - margin)} {f(-margin)} {f(width + 2 * margin)} {f(height + 2 * margin)}"
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}" role="img" aria-label="unbound">'
        f"<defs>{''.join(defs)}</defs>{''.join(body)}</svg>\n"
    )


def header(full, mark):
    return (
        "// Generated by tools/logo/make_logo.py -- do not edit by hand.\n"
        "#pragma once\n\n"
        "namespace unbound {\n\n"
        "/// \\brief The unbound logo (shield and word) as an inline SVG document.\n"
        f'inline constexpr char const* k_logo_svg =\n    R"SVG({full.rstrip()})SVG";\n\n'
        "/// \\brief The unbound shield alone (no word) as an inline SVG document.\n"
        f'inline constexpr char const* k_logo_mark_svg =\n    R"SVG({mark.rstrip()})SVG";\n\n'
        "}  // namespace unbound\n"
    )


def outputs():
    full = svg(True)
    mark = svg(False)
    return {
        ROOT / "docs/art/logo/unbound_logo.svg": full,
        ROOT / "docs/art/logo/unbound_mark.svg": mark,
        ROOT / "src/unbound/serve/logo_svg.hpp": header(full, mark),
    }


def main(argv):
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
