#!/usr/bin/env python3
"""Generates the unbound logo as SVG from its construction rules.

The logo is a black shield with a slanted top edge. Inside it the letters of
"unbound" run along a U: the capital U at the top of the left arm, `n` and
`b` down the left side, `o` at the bottom, `u`, `n` and `d` up the right
arm, which ends lower than the left one. `b` and `d` are turned so that
their stems lie on one line and point at each other. Every letter is one
mono-thickness stroke (perfectly round bowls and arches, stems no longer
than the shape needs) and is drawn only as the outline of that stroke, with
a glow. The capital U repeats the whole mark: its right leg is shorter, both
leg tops are cut at the slant of the shield's top edge, and two small spikes
inside it stand for the stems of `b` and `d`. Below the shield the word
"Unbound" is set upright from the same glyphs.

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
CAP_RIGHT_DROP = 0.32 * W  # how much lower the right leg ends

# The shield.
SHIELD_W = 200.0
SHIELD_SLANT = 34.0  # the top edge falls this much from left to right
SHIELD_SIDE = 170.0  # straight left side length
SHIELD_H = 300.0
SLOPE = SHIELD_SLANT / SHIELD_W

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


# Where each stem of b and d ends, in letter space: (foot, tip).
STEM_B = ((0.0, -R), (0.0, -ASCENDER))
STEM_D = ((W, -R), (W, -ASCENDER))


def cap_u_geometry():
    """The capital U: the stroke, the leg-top cut lines and the spikes.

    Returns (paths, cuts, spikes): cuts are (x, y_at_x) points of the lines
    the leg tops are cut along (slope SLOPE, falling to the right), one per
    leg; spikes are triangles (three points each).
    """
    cr = CAP_W / 2
    # The legs are drawn past their cuts; the cut trims them.
    over = STROKE
    left_top = -CAP_LEFT
    right_top = -CAP_LEFT + CAP_RIGHT_DROP
    paths = [
        f"M 0 {f(left_top - over)} V {f(-cr)} A {f(cr)} {f(cr)} 0 0 0 {f(CAP_W)} {f(-cr)} "
        f"V {f(right_top - over)}"
    ]
    cuts = [(0.0, left_top), (CAP_W, right_top)]
    # Spikes: from the inner side of each leg, on one diagonal, pointing at
    # each other, the way the stems of b and d do in the shield.
    inner_l = STROKE / 2
    inner_r = CAP_W - STROKE / 2
    y_l = -cr - 0.05 * W  # low on the left leg
    y_r = -CAP_LEFT + CAP_RIGHT_DROP + 0.55 * W  # high on the right leg
    dx, dy = inner_r - inner_l, y_r - y_l
    length = math.hypot(dx, dy)
    ux, uy = dx / length, dy / length
    spike_len = 0.34 * length  # visible length, from the leg's inner edge
    half_base = 0.95 * STROKE  # at the leg's centre line

    def spike(x, y, sx, sy, centre_x):
        # The triangle starts at the leg's centre line (the leg hides that
        # part) so its outline joins the leg's without a seam.
        back = abs(x - centre_x) / abs(sx)
        bx, by = x - sx * back, y - sy * back
        return [(bx, by - half_base), (x + sx * spike_len, y + sy * spike_len), (bx, by + half_base)]

    spikes = [spike(inner_l, y_l, ux, uy, 0.0), spike(inner_r, y_r, -ux, -uy, CAP_W)]
    return paths, cuts, spikes


def inset_triangle(tri, d):
    """The triangle shrunk inwards by distance d (homothety about the incentre)."""
    (ax, ay), (bx, by), (cx, cy) = tri
    a = math.hypot(bx - cx, by - cy)
    b = math.hypot(ax - cx, ay - cy)
    c = math.hypot(ax - bx, ay - by)
    p = a + b + c
    ix, iy = (a * ax + b * bx + c * cx) / p, (a * ay + b * by + c * cy) / p
    area = abs((bx - ax) * (cy - ay) - (cx - ax) * (by - ay)) / 2
    r_in = 2 * area / p
    k = max(0.0, (r_in - d) / r_in)
    return [(ix + (x - ix) * k, iy + (y - iy) * k) for x, y in tri]


GLYPHS = {"o": glyph_o, "n": glyph_n, "u": glyph_u, "b": glyph_b, "d": glyph_d}
WIDTH = {"o": W, "n": W, "u": W, "b": W, "d": W, "U": CAP_W}


# --- placement -----------------------------------------------------------


def transform(tx, ty, deg):
    return f"translate({f(tx)} {f(ty)}) rotate({f(deg)})"


def place_centered(cx, cy, deg, letter):
    """A transform putting the letter's body centre at (cx, cy), turned by deg."""
    w = WIDTH[letter]
    # Body centre in letter space is (w/2, -R); rotate it and subtract.
    a = math.radians(deg)
    ox, oy = w / 2, -R
    rx = ox * math.cos(a) - oy * math.sin(a)
    ry = ox * math.sin(a) + oy * math.cos(a)
    return transform(cx - rx, cy - ry, deg)


def rot(x, y, deg):
    a = math.radians(deg)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


def place_stem(tip_x, tip_y, deg, stem_tip):
    """A transform putting the stem tip (letter space) at (tip_x, tip_y), turned by deg."""
    rx, ry = rot(stem_tip[0], stem_tip[1], deg)
    return transform(tip_x - rx, tip_y - ry, deg)


def shield_layout():
    """(letter, transform) for every glyph inside the shield.

    Letters run down the left arm, round the bottom and up the right arm,
    their tops facing the inside of the U.
    """
    items = []
    items.append(("U", place_cap_top_left(32.0, 28.0)))
    items.append(("n", place_centered(50.0, 122.0, 90, "n")))
    # b and d: with both body centres on one line and b turned to point
    # along it (d the opposite way), the two stems lie on that line.
    b_c = (55.0, 180.0)
    d_c = (148.0, 113.0)
    ang = math.degrees(math.atan2(d_c[0] - b_c[0], -(d_c[1] - b_c[1])))
    items.append(("b", place_centered(b_c[0], b_c[1], ang, "b")))
    items.append(("d", place_centered(d_c[0], d_c[1], ang + 180.0, "d")))
    items.append(("o", place_centered(100.0, 244.0, 0, "o")))
    items.append(("u", place_centered(145.0, 213.0, -50, "u")))
    items.append(("n", place_centered(154.0, 163.0, -90, "n")))
    return items


def place_cap_top_left(x0, top_y):
    """The capital U upright with the top of its left leg at (x0, top_y)."""
    return transform(x0, top_y + CAP_LEFT, 0)


# --- rendering -----------------------------------------------------------


def shield_path():
    w, s, side, h = SHIELD_W, SHIELD_SLANT, SHIELD_SIDE, SHIELD_H
    mid = w / 2
    return (
        f"M 0 0 L {f(w)} {f(s)} L {f(w)} {f(side)} "
        f"C {f(w)} {f(side + 62)} {f(mid + 48)} {f(h - 28)} {f(mid)} {f(h)} "
        f"C {f(mid - 48)} {f(h - 28)} 0 {f(side + 62)} 0 {f(side)} Z"
    )


def letter_mask_parts(letter, tf, uid, outer):
    """Mask content for one glyph: the full stroke (outer) or the stroke less its outline."""
    width = STROKE if outer else STROKE - 2 * OUTLINE
    colour = "#fff" if outer else "#000"
    cap = "round"
    out = []
    if letter == "U":
        paths, cuts, spikes = cap_u_geometry()
        # Each leg top is cut along a line of slope SLOPE; the inner stroke
        # is cut OUTLINE further down so the cut edge keeps its outline.
        shift = 0 if outer else OUTLINE / math.cos(math.atan(SLOPE))
        clip_id = f"{uid}-cut-{'o' if outer else 'i'}"
        big = 400.0
        (lx, ly), (rx, ry) = cuts
        mid = CAP_W / 2

        def y_at(x0, y0, x):
            return y0 + SLOPE * (x - x0) + shift

        poly = [
            (-big, y_at(lx, ly, -big)),
            (mid, y_at(lx, ly, mid)),
            (mid, y_at(rx, ry, mid)),
            (big, y_at(rx, ry, big)),
            (big, big),
            (-big, big),
        ]
        pts = " ".join(f"{f(x)},{f(y)}" for x, y in poly)
        out.append(f'<clipPath id="{clip_id}"><polygon points="{pts}"/></clipPath>')
        body = "".join(
            f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="{f(width)}" '
            f'stroke-linecap="butt"/>'
            for d in paths
        )
        out.append(f'<g transform="{tf}"><g clip-path="url(#{clip_id})">{body}</g>')
        for tri in spikes:
            t = tri if outer else inset_triangle(tri, OUTLINE)
            pts = " ".join(f"{f(x)},{f(y)}" for x, y in t)
            out.append(f'<polygon points="{pts}" fill="{colour}"/>')
        out.append("</g>")
        return out
    body = "".join(
        f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="{f(width)}" '
        f'stroke-linecap="{cap}"/>'
        for d in GLYPHS[letter]()
    )
    out.append(f'<g transform="{tf}">{body}</g>')
    return out


def lettering(items, uid):
    """The glowing outlines of the placed glyphs, as SVG elements and defs."""
    defs = []
    mask = [f'<mask id="{uid}-m" maskUnits="userSpaceOnUse" x="-50" y="-50" width="400" height="500">']
    outer, inner = [], []
    for i, (letter, tf) in enumerate(items):
        outer += letter_mask_parts(letter, tf, f"{uid}{i}", True)
        inner += letter_mask_parts(letter, tf, f"{uid}{i}", False)
    # clipPaths go to defs, the rest into the mask.
    for part in outer + inner:
        if part.startswith("<clipPath"):
            defs.append(part)
    mask += [p for p in outer if not p.startswith("<clipPath")]
    mask += [p for p in inner if not p.startswith("<clipPath")]
    mask.append("</mask>")
    defs += mask
    body = (
        f'<g filter="url(#logo-glow)"><rect x="-50" y="-50" width="400" height="500" '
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
        if c == "U":
            items.append(("U", transform(x, baseline_y, 0)))
        else:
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


def header(text):
    return (
        "// Generated by tools/logo/make_logo.py -- do not edit by hand.\n"
        "#pragma once\n\n"
        "namespace unbound {\n\n"
        "/// \\brief The unbound logo (shield and word) as an inline SVG document.\n"
        f'inline constexpr char const* k_logo_svg = R"SVG({text.rstrip()})SVG";\n\n'
        "}  // namespace unbound\n"
    )


def outputs():
    full = svg(True)
    return {
        ROOT / "docs/art/logo/unbound_logo.svg": full,
        ROOT / "docs/art/logo/unbound_mark.svg": svg(False),
        ROOT / "src/unbound/serve/logo_svg.hpp": header(full),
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
