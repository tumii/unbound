#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""Writes a title card: a line of text in the unbound alphabet, centred on black, with a smaller
tagline right-aligned under it (under the kicker's end when the kicker is wider), as a PNG and
optionally as the SVG it was rendered from.

Usage:
  python3 tools/logo/make_title.py TEXT OUT.png [--tagline TEXT] [--kicker TEXT] [--size WxH]
                                  [--svg OUT.svg]

The default tagline is "in Unbound" and --tagline "" draws none; --kicker draws a line at tagline
size centred above the title (default "": none); the default size is 1920x1080.
The letters have one size for a given frame height (PX_PER_UNIT_AT_1080 px per letter unit at
1080 rows), so the cards of a series line up; a text too wide for that size is refused.

Exit codes: 0 done; 1 rsvg-convert is missing or failed (its stderr is printed); 2 a bad
argument, an unsupported text or a line wider than MAX_WIDTH_SHARE of the frame, the message
printed after "make_title: ".
"""

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import alphabet  # noqa: E402
import make_logo  # noqa: E402

PX_PER_UNIT_AT_1080 = 2.4
TAGLINE_SCALE = 0.45
MAX_WIDTH_SHARE = 0.9
DEFAULT_TAGLINE = "in Unbound"

MIN_SIZE = 64
BACKGROUND = "#000000"
BOX_TOP = -(make_logo.ASCENDER + make_logo.STROKE / 2)
BOX_BOTTOM = alphabet.DESCENDER + make_logo.STROKE / 2
LINE_GAP = make_logo.STROKE
GLOW_MARGIN = 16.0


class _UsageError(Exception):
    r"""\brief A bad command line; main prints its message and returns 2."""


class _Parser(argparse.ArgumentParser):
    r"""\brief An argument parser whose errors raise _UsageError instead of exiting."""

    def error(self, message):
        r"""\brief Raises _UsageError(message)."""
        raise _UsageError(message)


def line_box(x, baseline, scale, total):
    r"""\brief The pixel box of one line whose origin is (x, baseline), drawn at `scale` px per
    letter unit with the centre-line width `total`: keys "x", "baseline", "left" (x - STROKE/2 *
    scale), "right" (x + (total + STROKE/2) * scale), "top" (baseline + BOX_TOP * scale),
    "bottom" (baseline + BOX_BOTTOM * scale)."""
    half = make_logo.STROKE / 2
    return {"x": x, "baseline": baseline, "left": x - half * scale,
            "right": x + (total + half) * scale, "top": baseline + BOX_TOP * scale,
            "bottom": baseline + BOX_BOTTOM * scale}


def _check_width(name, visible, width):
    r"""\brief Raises the over-width ValueError when the line `name` is `visible` px wide and
    that is more than MAX_WIDTH_SHARE of `width`."""
    if visible > MAX_WIDTH_SHARE * width:
        raise ValueError(f"{name} is {round(visible)} px wide, more than "
                         f"{round(MAX_WIDTH_SHARE * 100)} % of the frame's {width} px")


def title_layout(title, tagline, width, height, kicker=""):
    r"""\brief Where a card's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints); else ValueError("size must be at least 64x64").
    \detail Returns a dict:
      "scale": s = PX_PER_UNIT_AT_1080 * height / 1080 (px per title unit);
      "title": {"x": px of the title origin, "baseline": px, "left": px, "right": px,
                "top": px, "bottom": px} with left/right the visible span (centre-line extent
                +- STROKE/2) and top/bottom the fixed line box (-(ASCENDER + STROKE/2),
                DESCENDER + STROKE/2), all times s from the baseline;
      "tagline": the same keys for the tagline at scale s * TAGLINE_SCALE, or None when tagline
                 is "";
      "kicker": the same keys for the kicker at scale s * TAGLINE_SCALE, or None when kicker is
                "".
    Relations: (title left + title right) / 2 == width / 2; tagline right == title right when
    kicker is "", and == max(title right, kicker right) with a kicker; tagline top - title
    bottom == STROKE * s; (block top + block bottom) / 2 == height / 2, block = (kicker top, or
    title top without a kicker) to (tagline bottom, or title bottom without a tagline); with a
    kicker also (kicker left + kicker right) / 2 == width / 2 and title top - kicker bottom ==
    LINE_GAP * s; every title and tagline relation holds unchanged. All +-1e-6 px.
    With kicker "" the result equals the result without the parameter.
    Errors, ValueError with the message, checked in this order: the size check of \pre, before
    every text and width error (so a bad size with a bad text reports the size);
    check_text(title) -> that
    message; check_text(tagline) when tagline != "" -> "tagline: " + that message;
    check_text(kicker) when kicker != "" -> "kicker: " + that message; a title
    visible width above MAX_WIDTH_SHARE * width -> "title is <w> px wide, more than 90 % of
    the frame's <width> px" (<w> rounded to an int); the same for the tagline with "tagline"
    in place of "title"; then the same for the kicker with "kicker"."""
    if width < MIN_SIZE or height < MIN_SIZE:
        raise ValueError(f"size must be at least {MIN_SIZE}x{MIN_SIZE}")
    problem = alphabet.check_text(title)
    if problem is not None:
        raise ValueError(problem)
    if tagline != "":
        problem = alphabet.check_text(tagline)
        if problem is not None:
            raise ValueError("tagline: " + problem)
    if kicker != "":
        problem = alphabet.check_text(kicker)
        if problem is not None:
            raise ValueError("kicker: " + problem)
    s = PX_PER_UNIT_AT_1080 * height / 1080
    small = s * TAGLINE_SCALE
    title_total = alphabet.layout(title, 0.0, 0.0)[1]
    title_visible = (title_total + make_logo.STROKE) * s
    _check_width("title", title_visible, width)
    tagline_total = 0.0
    block_bottom = BOX_BOTTOM
    if tagline != "":
        tagline_total = alphabet.layout(tagline, 0.0, 0.0)[1]
        _check_width("tagline", (tagline_total + make_logo.STROKE) * small, width)
        block_bottom = BOX_BOTTOM + LINE_GAP + (BOX_BOTTOM - BOX_TOP) * TAGLINE_SCALE
    kicker_total = 0.0
    block_top = BOX_TOP
    if kicker != "":
        kicker_total = alphabet.layout(kicker, 0.0, 0.0)[1]
        _check_width("kicker", (kicker_total + make_logo.STROKE) * small, width)
        block_top = BOX_TOP - LINE_GAP - (BOX_BOTTOM - BOX_TOP) * TAGLINE_SCALE
    baseline = height / 2 - (block_top + block_bottom) / 2 * s
    title_box = line_box((width - title_visible) / 2 + make_logo.STROKE / 2 * s, baseline, s,
                          title_total)
    kicker_box = None
    if kicker != "":
        kicker_baseline = title_box["top"] - LINE_GAP * s - BOX_BOTTOM * small
        kicker_visible = (kicker_total + make_logo.STROKE) * small
        kicker_x = (width - kicker_visible) / 2 + make_logo.STROKE / 2 * small
        kicker_box = line_box(kicker_x, kicker_baseline, small, kicker_total)
    tagline_box = None
    if tagline != "":
        tagline_right = title_box["right"]
        if kicker_box is not None:
            tagline_right = max(tagline_right, kicker_box["right"])
        tagline_baseline = title_box["bottom"] + LINE_GAP * s - BOX_TOP * small
        tagline_x = tagline_right - (tagline_total + make_logo.STROKE / 2) * small
        tagline_box = line_box(tagline_x, tagline_baseline, small, tagline_total)
    return {"scale": s, "title": title_box, "tagline": tagline_box, "kicker": kicker_box}


def _stroke_mask_part(ch, tf, outer, outline):
    r"""\brief Mask content for a stroked glyph of the alphabet: the full stroke (white) when
    `outer`, else the stroke less its outline (black); make_logo.stroke_mask_part for
    alphabet.glyph_pieces."""
    stroke = make_logo.STROKE if outer else make_logo.STROKE - 2 * outline
    colour = "#fff" if outer else "#000"
    body = "".join(
        f'<path d="{make_logo.piece_d(p)}" fill="none" stroke="{colour}" '
        f'stroke-width="{make_logo.f(stroke)}" stroke-linecap="round"/>'
        for p in alphabet.glyph_pieces(ch)
    )
    return f'<g transform="{tf}">{body}</g>'


def _extra_mask_part(pieces, outer, outline):
    r"""\brief Mask content for the extra pieces of a line: their full stroke (white) when
    `outer`, else the stroke less its outline (black), in one group without a transform."""
    stroke = make_logo.STROKE if outer else make_logo.STROKE - 2 * outline
    colour = "#fff" if outer else "#000"
    body = "".join(
        f'<path d="{make_logo.piece_d(p)}" fill="none" stroke="{colour}" '
        f'stroke-width="{make_logo.f(stroke)}" stroke-linecap="round"/>'
        for p in pieces
    )
    return f"<g>{body}</g>"


def line_svg(text, uid, box, scale, outline, colour=make_logo.GLOW, extra=()):
    r"""\brief One line of text as SVG (defs, body), drawn as make_logo.lettering draws, its glow
    rect filled `colour` (any SVG colour string, default make_logo.GLOW), with optional extra
    strokes.
    \detail The glyphs stay in letter units inside a group translated to the line's origin
    (box["x"], box["baseline"]) and scaled by `scale`. The mask is the full stroke of every glyph
    minus the stroke less 2 * outline, so each letter shows as the outline of its stroke; "U"
    takes make_logo.cap_u_outline() instead. The mask and the glowing rect cover the line box
    plus GLOW_MARGIN letter units on every side. Ids start with `uid` and do not depend on
    `colour`; the glow filter referenced is "title-glow", which the document holding the body
    must define (make_logo.glow_filter("title")). `extra` is a sequence of make_logo pieces
    ("line" or "arc") in the line's letter space (the space of alphabet.layout(text, 0, 0); the
    line's origin is (0, 0)). Each is drawn into the mask as a glyph piece is: its full stroke
    (white, make_logo.STROKE, round caps) after every glyph's full stroke and its reduced stroke
    (black, STROKE - 2 * outline) after every glyph's reduced stroke, so in the mask's markup each
    extra piece's full stroke precedes the first reduced stroke and its reduced stroke follows the
    last glyph's reduced stroke. The mask area and the glow rect do not depend on `extra`. With
    extra empty (the default) the result equals, character for character, the result without the
    parameter. Ids do not depend on `extra`."""
    items, total = alphabet.layout(text, 0.0, 0.0)
    defs = []
    outer, inner, outlines = [], [], []
    for i, (ch, tf) in enumerate(items):
        if ch == "U":
            clip_id = f"{uid}-u{i}"
            defs.append(f'<clipPath id="{clip_id}"><path d="{make_logo.cap_u_outline()}"/>'
                        "</clipPath>")
            outlines.append(make_logo.outline_mask_part(tf, clip_id, outline))
        else:
            outer.append(_stroke_mask_part(ch, tf, True, outline))
            inner.append(_stroke_mask_part(ch, tf, False, outline))
    if extra:
        outer.append(_extra_mask_part(extra, True, outline))
        inner.append(_extra_mask_part(extra, False, outline))
    f = make_logo.f
    top = min(BOX_TOP, -make_logo.CAP_LEFT - make_logo.STROKE)
    area = (f'x="{f(-GLOW_MARGIN)}" y="{f(top - GLOW_MARGIN)}" '
            f'width="{f(total + 2 * GLOW_MARGIN)}" '
            f'height="{f(BOX_BOTTOM - top + 2 * GLOW_MARGIN)}"')
    defs.append(f'<mask id="{uid}-m" maskUnits="userSpaceOnUse" {area}>'
                + "".join(outer + inner + outlines) + "</mask>")
    body = (f'<g transform="translate({box["x"]:.4f} {box["baseline"]:.4f}) scale({scale:.6f})">'
            f'<g filter="url(#title-glow)"><rect {area} fill="{colour}" '
            f'mask="url(#{uid}-m)"/></g></g>')
    return defs, body


def title_svg(title, tagline, width, height, kicker=""):
    r"""\brief The title card as an SVG document string.
    \pre as title_layout (same errors in the same order, the size check first).
    \detail viewBox "0 0 <width> <height>", width and height attributes equal to the size; the
    first drawn element is a full-frame rect filled #000000; then the title line and the tagline
    line (absent when tagline is ""), then the kicker line (absent when kicker is ""), each
    drawn as make_logo.lettering draws (glow colour make_logo.GLOW, the glow filter, outline
    OUTLINE for the title and SMALL_OUTLINE for the tagline and the kicker in their letter
    units; the kicker at scale s * TAGLINE_SCALE, ids starting "kicker") at title_layout's
    positions. Every id is unique in the document. Pure."""
    card = title_layout(title, tagline, width, height, kicker)
    s = card["scale"]
    defs, body = line_svg(title, "title", card["title"], s, make_logo.OUTLINE)
    bodies = [body]
    if card["tagline"] is not None:
        more, body = line_svg(tagline, "tagline", card["tagline"], s * TAGLINE_SCALE,
                               make_logo.SMALL_OUTLINE)
        defs += more
        bodies.append(body)
    if card["kicker"] is not None:
        more, body = line_svg(kicker, "kicker", card["kicker"], s * TAGLINE_SCALE,
                               make_logo.SMALL_OUTLINE)
        defs += more
        bodies.append(body)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}">'
            f'<rect x="0" y="0" width="{width}" height="{height}" fill="{BACKGROUND}"/>'
            f'<defs>{make_logo.glow_filter("title")}{"".join(defs)}</defs>'
            f'{"".join(bodies)}</svg>\n')


def _parse_size(text):
    r"""\brief (width, height) from "<int>x<int>"; anything else raises _UsageError."""
    m = re.fullmatch(r"(\d+)x(\d+)", text)
    if m is None:
        raise _UsageError(f"--size must be <width>x<height>, got '{text}'")
    return int(m.group(1)), int(m.group(2))


def main(argv):
    r"""\brief CLI: make_title.py TEXT OUT.png [--tagline TEXT] [--kicker TEXT] [--size WxH]
    [--svg OUT.svg]; --kicker defaults to "" (no kicker line).
    \detail Returns the exit code. 2 on bad input, before any file is written and before
    rsvg-convert is looked up, printing "make_title: <message>" to stderr: argparse errors, a
    --size that is not <int>x<int>, and every title_layout error (checked in that order, so a
    size below 64x64 is reported before a bad text). 1 when rsvg-convert is missing
    ("make_title: rsvg-convert not found") or fails (its stderr printed). 0 after writing OUT.png
    (width x height, opaque) and, with --svg, the SVG text title_svg returns. Missing parent
    directories of the outputs are created."""
    parser = _Parser(prog="make_title.py", description="Renders an unbound title card.")
    parser.add_argument("text")
    parser.add_argument("out")
    parser.add_argument("--tagline", default=DEFAULT_TAGLINE)
    parser.add_argument("--kicker", default="")
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument("--svg")
    try:
        args = parser.parse_args(argv)
        width, height = _parse_size(args.size)
        document = title_svg(args.text, args.tagline, width, height, args.kicker)
    except (_UsageError, ValueError) as error:
        sys.stderr.write(f"make_title: {error}\n")
        return 2
    if shutil.which("rsvg-convert") is None:
        sys.stderr.write("make_title: rsvg-convert not found\n")
        return 1
    out = pathlib.Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    done = subprocess.run(
        ["rsvg-convert", "-w", str(width), "-h", str(height), "-o", str(out)],
        input=document.encode(), stderr=subprocess.PIPE, check=False)
    if done.returncode != 0:
        sys.stderr.write(done.stderr.decode(errors="replace"))
        return 1
    if args.svg is not None:
        svg_path = pathlib.Path(args.svg)
        svg_path.parent.mkdir(parents=True, exist_ok=True)
        svg_path.write_text(document)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
