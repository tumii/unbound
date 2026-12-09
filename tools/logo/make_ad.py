#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""Writes the advent ad card: a heading in the title cards' lettering and size, centred in the
upper part of the frame, body lines in a smaller size under it, and an optional signature
right-aligned under the body, on black, as a PNG and optionally as its SVG.

Usage:
  python3 tools/logo/make_ad.py OUT.png --heading TEXT --line TEXT [--line TEXT ...]
                                [--signature TEXT] [--size WxH] [--svg OUT.svg]

The default size is 1920x1080 and no --signature draws none. The heading has the title cards'
size for the frame height; the body lines and the signature share one smaller size, which shrinks
until the widest of them fits BODY_MAX_SHARE of the frame width.

Exit codes: 0 done; 1 rsvg-convert is missing or failed (its stderr is printed); 2 a bad
argument, an unsupported text, a heading wider than make_title.MAX_WIDTH_SHARE of the frame, a
signature reaching left of the frame or a card taller than the frame, the message printed after
"make_ad: ".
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
import make_title  # noqa: E402

BODY_MAX_SHARE = 0.85

MIN_SIZE = 64


class _UsageError(Exception):
    r"""\brief A bad command line; main prints its message and returns 2."""


class _Parser(argparse.ArgumentParser):
    r"""\brief An argument parser whose errors raise _UsageError instead of exiting."""

    def error(self, message):
        r"""\brief Raises _UsageError(message)."""
        raise _UsageError(message)


def _checked(prefix, text):
    r"""\brief Raises ValueError(prefix + message) when alphabet.check_text(text) gives a
    message."""
    problem = alphabet.check_text(text)
    if problem is not None:
        raise ValueError(prefix + problem)


def ad_layout(heading, lines, signature, width, height):
    r"""\brief Where the card's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints), else ValueError("size must be at least 64x64");
    lines is a non-empty list, else ValueError("no body line").
    \detail Returns {"scale": s, "body_scale": b, "heading": box, "lines": [box, ...],
    "signature": box or None}; each box has make_title.line_box's keys, and "signature" is None
    exactly when signature is "". s = make_title.PX_PER_UNIT_AT_1080 * height / 1080. b =
    min(make_title.TAGLINE_SCALE * s, BODY_MAX_SHARE * width / (widest + make_logo.STROKE)),
    widest = the largest alphabet.layout(t, 0, 0)[1] over lines and the signature (when not "").
    The heading is drawn at s, the lines and the signature at b.
    Relations, all within 1e-6 px:
      - heading left + heading right == width;
      - every line box has the same "x";
      - min line left + max line right == width (the body block is centred);
      - signature right == max line right;
      - line[0] top - heading bottom == (make_title.BOX_BOTTOM - make_title.BOX_TOP) * b;
      - line[i+1] top - line[i] bottom == make_title.LINE_GAP * b;
      - signature top - last line bottom == make_title.LINE_GAP * b;
      - heading top + (signature bottom, or last line bottom without a signature) == height;
      - every body line's and the signature's visible width (right - left) <= BODY_MAX_SHARE *
        width.
    Errors, ValueError with the message, in this order: the size; "no body line"; check_text of
    the heading -> "heading: " + message; of each line in order -> "line <i>: " + message (i from
    1); of the signature when not "" -> "signature: " + message; a heading visible width above
    make_title.MAX_WIDTH_SHARE * width -> "heading is <w> px wide, more than 90 % of the frame's
    <width> px" (<w> rounded to an int); a signature whose left edge would lie left of x 0 ->
    "signature's left edge is at <x> px, left of the frame" (<x> rounded to an int); a heading top
    above y 0, i.e. a stack of heading, lines and signature taller than the frame -> "card is <h>
    px tall, more than the frame's <height> px" (<h> = height - 2 * heading top, rounded to an
    int). Pure."""
    if width < MIN_SIZE or height < MIN_SIZE:
        raise ValueError(f"size must be at least {MIN_SIZE}x{MIN_SIZE}")
    if not lines:
        raise ValueError("no body line")
    _checked("heading: ", heading)
    for index, line in enumerate(lines, start=1):
        _checked(f"line {index}: ", line)
    if signature != "":
        _checked("signature: ", signature)
    stroke = make_logo.STROKE
    s = make_title.PX_PER_UNIT_AT_1080 * height / 1080
    heading_total = alphabet.layout(heading, 0.0, 0.0)[1]
    heading_visible = (heading_total + stroke) * s
    if heading_visible > make_title.MAX_WIDTH_SHARE * width:
        raise ValueError(f"heading is {round(heading_visible)} px wide, more than "
                         f"{round(make_title.MAX_WIDTH_SHARE * 100)} % of the frame's {width} px")
    totals = [alphabet.layout(line, 0.0, 0.0)[1] for line in lines]
    signature_total = alphabet.layout(signature, 0.0, 0.0)[1] if signature != "" else 0.0
    block_total = max(totals)
    b = min(make_title.TAGLINE_SCALE * s,
            BODY_MAX_SHARE * width / (max(block_total, signature_total) + stroke))
    box_height = make_title.BOX_BOTTOM - make_title.BOX_TOP
    gap = make_title.LINE_GAP * b
    rows = len(lines) + (1 if signature != "" else 0)
    stack = box_height * s + box_height * b + rows * box_height * b + (rows - 1) * gap
    heading_baseline = (height - stack) / 2 - make_title.BOX_TOP * s
    heading_box = make_title.line_box((width - heading_visible) / 2 + stroke / 2 * s,
                                      heading_baseline, s, heading_total)
    body_x = (width - (block_total + stroke) * b) / 2 + stroke / 2 * b
    top = heading_box["bottom"] + box_height * b
    line_boxes = []
    for total in totals:
        line_boxes.append(make_title.line_box(body_x, top - make_title.BOX_TOP * b, b, total))
        top = line_boxes[-1]["bottom"] + gap
    signature_box = None
    if signature != "":
        block_right = body_x + (block_total + stroke / 2) * b
        signature_box = make_title.line_box(
            block_right - (signature_total + stroke / 2) * b, top - make_title.BOX_TOP * b, b,
            signature_total)
        if signature_box["left"] < 0:
            raise ValueError(f"signature's left edge is at {round(signature_box['left'])} px, "
                             "left of the frame")
    if heading_box["top"] < 0:
        raise ValueError(f"card is {round(height - 2 * heading_box['top'])} px tall, more than "
                         f"the frame's {height} px")
    return {"scale": s, "body_scale": b, "heading": heading_box, "lines": line_boxes,
            "signature": signature_box}


def ad_svg(heading, lines, signature, width, height):
    r"""\brief The ad card as an SVG document string.
    \pre as ad_layout (same errors, same order).
    \detail viewBox "0 0 <width> <height>" and width/height attributes equal to the size; the
    first drawn element is a full-frame rect filled #000000; then the heading, each body line
    and the signature (none when ""), each drawn by make_title.line_svg at ad_layout's boxes, the
    heading with make_logo.OUTLINE, the others with make_logo.SMALL_OUTLINE. The line ids start
    with "heading", "line<i>" (i from 1) and "signature". Every id is unique in the document.
    Pure."""
    card = ad_layout(heading, lines, signature, width, height)
    b = card["body_scale"]
    defs, body = make_title.line_svg(heading, "heading", card["heading"], card["scale"],
                                     make_logo.OUTLINE)
    bodies = [body]
    rows = [(line, f"line{index}", box)
            for index, (line, box) in enumerate(zip(lines, card["lines"]), start=1)]
    if card["signature"] is not None:
        rows.append((signature, "signature", card["signature"]))
    for text, uid, box in rows:
        more, body = make_title.line_svg(text, uid, box, b, make_logo.SMALL_OUTLINE)
        defs += more
        bodies.append(body)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}">'
            f'<rect x="0" y="0" width="{width}" height="{height}" '
            f'fill="{make_title.BACKGROUND}"/>'
            f'<defs>{make_logo.glow_filter("title")}{"".join(defs)}</defs>'
            f'{"".join(bodies)}</svg>\n')


def _parse_size(text):
    r"""\brief (width, height) from "<int>x<int>"; anything else raises _UsageError."""
    m = re.fullmatch(r"(\d+)x(\d+)", text)
    if m is None:
        raise _UsageError(f"--size must be <width>x<height>, got '{text}'")
    return int(m.group(1)), int(m.group(2))


def main(argv):
    r"""\brief CLI: make_ad.py OUT.png --heading TEXT --line TEXT [--line TEXT ...]
    [--signature TEXT] [--size WxH] [--svg OUT.svg]. Returns the exit code.
    \detail 2 on bad input, before any file is written and before rsvg-convert is looked up,
    printing "make_ad: <message>" to stderr: argparse errors (a missing --heading or no --line
    included), a --size that is not <int>x<int>, and every ad_layout error. 1 when rsvg-convert is
    missing ("make_ad: rsvg-convert not found") or fails (its stderr printed). 0 after writing
    OUT.png (width x height, opaque) and, with --svg, the SVG text ad_svg returns. Missing parent
    directories are created. --signature defaults to "" and --size to 1920x1080."""
    parser = _Parser(prog="make_ad.py", description="Renders the unbound advent ad card.")
    parser.add_argument("out")
    parser.add_argument("--heading", required=True)
    parser.add_argument("--line", action="append", required=True, dest="lines")
    parser.add_argument("--signature", default="")
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument("--svg")
    try:
        args = parser.parse_args(argv)
        width, height = _parse_size(args.size)
        document = ad_svg(args.heading, args.lines, args.signature, width, height)
    except (_UsageError, ValueError) as error:
        sys.stderr.write(f"make_ad: {error}\n")
        return 2
    if shutil.which("rsvg-convert") is None:
        sys.stderr.write("make_ad: rsvg-convert not found\n")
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
