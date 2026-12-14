#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""Writes a message card: 1 to 4 lines of text in the unbound alphabet, all in one size, each
centred, on black, as a PNG still or as a silent video whose glow colour runs once through the
faction colours.

Usage:
  python3 tools/logo/make_message.py OUT --line TEXT [--line TEXT ...] [--size WxH]
                                    [--duration-ms MS] [--fps N]

Without --duration-ms OUT is a PNG in the logo's glow colour. With --duration-ms OUT is an .mp4
of MS * fps / 1000 frames (fps defaults to 60) whose glow runs from the logo's green through the
MERC, CORE and DEEP effect colours and back to green, the pulse of the animated logo spread over
the whole clip. The default size is 1920x1080. The letters have the title cards' size for the
frame height, shrunk only when the widest line would pass BODY_MAX_SHARE of the frame width.

Exit codes: 0 done; 1 rsvg-convert or ffmpeg is missing or failed (its stderr is printed); 2 a bad
argument, an unsupported text or a card taller than the frame, the message printed after
"make_message: ".
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import alphabet  # noqa: E402
import logo_anim  # noqa: E402
import make_logo  # noqa: E402
import make_title  # noqa: E402

MAX_LINES = 4
BODY_MAX_SHARE = 0.85
MIN_SIZE = 64
DEFAULT_FPS = 60


class _UsageError(Exception):
    r"""\brief A bad command line; main prints its message and returns 2."""


class _Parser(argparse.ArgumentParser):
    r"""\brief An argument parser whose errors raise _UsageError instead of exiting."""

    def error(self, message):
        r"""\brief Raises _UsageError(message)."""
        raise _UsageError(message)


def message_layout(lines, width, height):
    r"""\brief Where the card's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints), else ValueError("size must be at least 64x64");
    1 <= len(lines) <= MAX_LINES, else ValueError("1 to 4 lines, got <n>").
    \detail Returns {"scale": b, "lines": [box, ...]}, one make_title.line_box per line in order.
    s = make_title.PX_PER_UNIT_AT_1080 * height / 1080; b = min(s, BODY_MAX_SHARE * width /
    (widest + make_logo.STROKE)), widest the largest alphabet.layout(t, 0, 0)[1] over lines.
    Relations, all within 1e-6 px:
      - every line: left + right == width (each line centred on its own);
      - line[i+1] top - line[i] bottom == make_title.LINE_GAP * b;
      - line[0] top + line[-1] bottom == height (the stack centred vertically);
      - every line's visible width (right - left) <= BODY_MAX_SHARE * width;
      - b <= s, and b == s when (widest + STROKE) * s <= BODY_MAX_SHARE * width.
    Errors, ValueError, in this order: the size; the line count; alphabet.check_text of each
    line in order -> "line <i>: " + message (i from 1); a stack taller than the frame (line[0]
    top < 0) -> "card is <h> px tall, more than the frame's <height> px" (<h> = height - 2 *
    line[0] top, rounded to an int). Pure."""
    if width < MIN_SIZE or height < MIN_SIZE:
        raise ValueError(f"size must be at least {MIN_SIZE}x{MIN_SIZE}")
    if not 1 <= len(lines) <= MAX_LINES:
        raise ValueError(f"1 to {MAX_LINES} lines, got {len(lines)}")
    for index, line in enumerate(lines, start=1):
        problem = alphabet.check_text(line)
        if problem is not None:
            raise ValueError(f"line {index}: {problem}")
    stroke = make_logo.STROKE
    s = make_title.PX_PER_UNIT_AT_1080 * height / 1080
    totals = [alphabet.layout(line, 0.0, 0.0)[1] for line in lines]
    b = min(s, BODY_MAX_SHARE * width / (max(totals) + stroke))
    box_height = make_title.BOX_BOTTOM - make_title.BOX_TOP
    gap = make_title.LINE_GAP * b
    stack = len(lines) * box_height * b + (len(lines) - 1) * gap
    top = (height - stack) / 2
    boxes = []
    for total in totals:
        visible = (total + stroke) * b
        x = (width - visible) / 2 + stroke / 2 * b
        boxes.append(make_title.line_box(x, top - make_title.BOX_TOP * b, b, total))
        top = boxes[-1]["bottom"] + gap
    if boxes[0]["top"] < 0:
        raise ValueError(f"card is {round(height - 2 * boxes[0]['top'])} px tall, more than "
                         f"the frame's {height} px")
    return {"scale": b, "lines": boxes}


def message_svg(lines, width, height, colour):
    r"""\brief The card as an SVG document string, its glow in `colour`.
    \pre as message_layout (same errors, same order); colour is "#rrggbb" (6 hex digits, any
    case), else ValueError("colour must be #rrggbb, got '<colour>'"), checked after the layout.
    \detail viewBox "0 0 <width> <height>", width/height attributes equal to the size; the first
    drawn element is a full-frame rect filled #000000; then each line drawn by make_title.line_svg
    at message_layout's box and scale, outline make_logo.OUTLINE, colour `colour`, ids starting
    "line<i>" (i from 1); defs hold make_logo.glow_filter("title"). Every id is unique. The
    document differs between two colours only in the glow rects' fill. Pure."""
    card = message_layout(lines, width, height)
    if re.fullmatch(r"#[0-9a-fA-F]{6}", colour) is None:
        raise ValueError(f"colour must be #rrggbb, got '{colour}'")
    defs = []
    bodies = []
    for index, (text, box) in enumerate(zip(lines, card["lines"]), start=1):
        more, body = make_title.line_svg(text, f"line{index}", box, card["scale"],
                                         make_logo.OUTLINE, colour)
        defs += more
        bodies.append(body)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}">'
            f'<rect x="0" y="0" width="{width}" height="{height}" '
            f'fill="{make_title.BACKGROUND}"/>'
            f'<defs>{make_logo.glow_filter("title")}{"".join(defs)}</defs>'
            f'{"".join(bodies)}</svg>\n')


def cycle_rgb(share, palette):
    r"""\brief The glow colour at `share` of one colour run, as an (r, g, b) tuple of ints 0..255.
    \pre 0 <= share <= 1, else ValueError("share must be in [0, 1], got <share>"); palette maps
    each of logo_anim.FACTION_ORDER to an (r, g, b) tuple (logo_anim.faction_effect_rgb's
    result), else KeyError.
    \detail Keys: share 0 and 1 -> make_logo.GLOW; 0.25, 0.5, 0.75 -> palette["MERC"],
    palette["CORE"], palette["DEEP"] (FACTION_ORDER in order); linear per channel between
    neighbouring keys, rounded to the nearest int. The same run as logo_anim.glow_rgb over the
    pulse beat: for t in that beat, cycle_rgb((t - start) / (end - start), palette) equals
    glow_rgb(t) within 1 per channel. Pure."""
    if not 0 <= share <= 1:
        raise ValueError(f"share must be in [0, 1], got {share}")
    base = tuple(int(make_logo.GLOW[i:i + 2], 16) for i in (1, 3, 5))
    keys = [base] + [tuple(palette[faction]) for faction in logo_anim.FACTION_ORDER] + [base]
    position = share * (len(keys) - 1)
    k = min(int(position), len(keys) - 2)
    fraction = position - k
    return tuple(round(a + (b - a) * fraction) for a, b in zip(keys[k], keys[k + 1]))


def frame_colours(duration_ms, fps, palette):
    r"""\brief The colour of each video frame as "#rrggbb" strings (lower-case hex).
    \pre duration_ms and fps are positive ints with duration_ms * fps divisible by 1000 and N =
    duration_ms * fps / 1000 >= 2, else ValueError("duration_ms * fps / 1000 must be a whole
    number of at least 2 frames").
    \detail N entries; entry k is cycle_rgb(k / (N - 1), palette), so the first and last entries
    are make_logo.GLOW. Pure."""
    message = "duration_ms * fps / 1000 must be a whole number of at least 2 frames"
    if (isinstance(duration_ms, bool) or isinstance(fps, bool)
            or not isinstance(duration_ms, int) or not isinstance(fps, int)
            or duration_ms <= 0 or fps <= 0 or duration_ms * fps % 1000 != 0
            or duration_ms * fps // 1000 < 2):
        raise ValueError(message)
    count = duration_ms * fps // 1000
    return ["#%02x%02x%02x" % cycle_rgb(k / (count - 1), palette) for k in range(count)]


def _parse_size(text):
    r"""\brief (width, height) from "<int>x<int>"; anything else raises _UsageError."""
    m = re.fullmatch(r"(\d+)x(\d+)", text)
    if m is None:
        raise _UsageError(f"--size must be <width>x<height>, got '{text}'")
    return int(m.group(1)), int(m.group(2))


def _rsvg(document, width, height, out):
    r"""\brief Renders the SVG text `document` to the PNG `out`; returns rsvg-convert's stderr
    text when it fails, else None."""
    done = subprocess.run(
        ["rsvg-convert", "-w", str(width), "-h", str(height), "-o", str(out)],
        input=document.encode(), stderr=subprocess.PIPE, check=False)
    if done.returncode != 0:
        return done.stderr.decode(errors="replace")
    return None


def _write_video(lines, width, height, colours, fps, out):
    r"""\brief Renders one PNG per entry of `colours` in a thread pool of os.cpu_count() workers
    and encodes them to the H.264 yuv420p file `out`; returns 0, or 1 when a tool fails."""
    with tempfile.TemporaryDirectory() as tmp:
        def render(job):
            index, colour = job
            return _rsvg(message_svg(lines, width, height, colour), width, height,
                         pathlib.Path(tmp) / f"frame_{index:05d}.png")
        with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
            errors = [e for e in pool.map(render, enumerate(colours)) if e]
        if errors:
            sys.stderr.write(errors[0])
            return 1
        encode = ["ffmpeg", "-y", "-loglevel", "error", "-framerate", str(fps), "-i",
                  f"{tmp}/frame_%05d.png", "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p",
                  str(out)]
        done = subprocess.run(encode, stderr=subprocess.PIPE, check=False)
        if done.returncode != 0:
            sys.stderr.write(done.stderr.decode(errors="replace"))
            return 1
    return 0


def main(argv):
    r"""\brief CLI: make_message.py OUT --line TEXT [--line TEXT ...] [--size WxH]
    [--duration-ms MS] [--fps N]. Returns the exit code.
    \detail Without --duration-ms: OUT.png, the card in make_logo.GLOW (width x height, opaque).
    With --duration-ms: OUT must end in ".mp4" (else exit 2, "make_message: a video needs an
    .mp4 OUT"); a silent H.264 yuv420p video of exactly N = MS * fps / 1000 frames at fps (default
    60), frame k being message_svg(lines, w, h, frame_colours(MS, fps, palette)[k]) with palette =
    logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text()); its duration is MS.
    --size defaults to 1920x1080 (a video needs even sides, else exit 2). Exit 2 on bad input
    before any file is written and before any tool is looked up ("make_message: <message>" on
    stderr): argparse errors (no --line included), a bad --size, every message_layout /
    frame_colours error. Exit 1 when rsvg-convert or (for a video) ffmpeg is missing
    ("make_message: <tool> not found") or fails (its stderr printed). Exit 0 after writing OUT.
    Missing parent directories are created; frames live in a temporary directory that is
    removed."""
    parser = _Parser(prog="make_message.py", description="Renders the unbound message card.")
    parser.add_argument("out")
    parser.add_argument("--line", action="append", required=True, dest="lines")
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument("--duration-ms", type=int, default=None)
    parser.add_argument("--fps", type=int, default=DEFAULT_FPS)
    colours = None
    try:
        args = parser.parse_args(argv)
        width, height = _parse_size(args.size)
        document = message_svg(args.lines, width, height, make_logo.GLOW)
        if args.duration_ms is not None:
            if not args.out.endswith(".mp4"):
                raise _UsageError("a video needs an .mp4 OUT")
            if width % 2 != 0 or height % 2 != 0:
                raise _UsageError("a video needs an even --size")
            palette = logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text())
            colours = frame_colours(args.duration_ms, args.fps, palette)
    except (_UsageError, ValueError) as error:
        sys.stderr.write(f"make_message: {error}\n")
        return 2
    tools = ["rsvg-convert"] + (["ffmpeg"] if colours is not None else [])
    for tool in tools:
        if shutil.which(tool) is None:
            sys.stderr.write(f"make_message: {tool} not found\n")
            return 1
    out = pathlib.Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    if colours is not None:
        return _write_video(args.lines, width, height, colours, args.fps, out)
    error = _rsvg(document, width, height, out)
    if error is not None:
        sys.stderr.write(error)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
