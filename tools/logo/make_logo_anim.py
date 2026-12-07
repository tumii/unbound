#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""Writes the animated unbound logo of logo_anim.py as files: the committed animated SVG and its
C++ header, one frame as SVG, a set of review stills as PNG, or the video.

Outputs of the plain run, generated from logo_anim.anim_svg():
  docs/art/logo/unbound_anim.svg        the animated shield mark (SMIL)
  src/unbound/serve/logo_anim_svg.hpp   the same document as a C++ string constant

Usage:
  python3 tools/logo/make_logo_anim.py [--check]
  python3 tools/logo/make_logo_anim.py --frame T OUT.svg [--color HEX|TOKEN]
  python3 tools/logo/make_logo_anim.py --still OUT.png [--color HEX|TOKEN] [--width 1920]
                                       [--height 1080]
  python3 tools/logo/make_logo_anim.py --stills DIR [--width 1280]
  python3 tools/logo/make_logo_anim.py --video [DIR] [--width 1920] [--height 1080] [--fps 60]
                                       [--hold-ms 1000] [--dry-run]

Without a mode flag the script writes the two outputs; --check writes nothing and exits 1 when
a committed output differs from what the script writes or is missing, printing
"stale: <path> (run tools/logo/make_logo_anim.py)" for each.
--frame writes the frame at T seconds, 1920x1080 on black. --still writes the finished logo
(the frame at DURATION_S) on black as a PNG of --width x --height (default 1920x1080, each at
least 16), creating OUT's parent directory. --color HEX ("#rrggbb" or "rrggbb") or TOKEN (one of
core.effect, core.player, deep.effect, deep.player, merc.effect, merc.player, read from
team_palette.hpp) draws the glowing elements, glow included, in that colour instead of the
animation's own; it is valid only with --still and --frame. --stills writes DIR/still_MMMMM.png
(MMMMM the time in ms, five digits) at still_times(), each width x width * 9 / 16 on black.
--video writes DIR/svg/frame_NNNNN.svg and DIR/frames/frame_NNNNN.png (RGBA, transparent
background) for frame_times(), then DIR/unbound_logo_anim.mp4 (the frames over black, H.264
yuv420p, crf 18); the default DIR is generated/logo_anim under the repository root. The frames
after DURATION_S hold the settled mark for --hold-ms. --dry-run prints the video's commands, one
per line, and writes nothing.

Exit codes: 0 done; 1 rsvg-convert or ffmpeg failed (its stderr is printed) or --check found a
stale output; 2 a bad argument or
a missing rsvg-convert or ffmpeg, the message printed after "make_logo_anim: ".
"""

import argparse
import concurrent.futures
import functools
import os
import pathlib
import shlex
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import logo_anim  # noqa: E402

BACKGROUND = "#000000"


class _UsageError(Exception):
    r"""\brief A bad command line or a missing host tool; the CLI answers it with exit code 2."""


class _Parser(argparse.ArgumentParser):
    r"""\brief An argument parser that raises _UsageError instead of exiting."""

    def error(self, message):
        r"""\brief Raises _UsageError with argparse's message."""
        raise _UsageError(message)


def still_times():
    r"""\brief The review still times: each beat's midpoint and end, sorted, without duplicates."""
    times = set()
    for b in logo_anim.beats():
        times.add((b.start + b.end) / 2)
        times.add(b.end)
    return tuple(sorted(times))


@functools.lru_cache(maxsize=None)
def _palette_colours():
    r"""\brief logo_anim.faction_colours of the repository's team_palette.hpp, read once."""
    return logo_anim.faction_colours(logo_anim.PALETTE_HEADER.read_text())


def parse_colour(text):
    r"""\brief The colour `text` names, as "#rrggbb" in lowercase.
    \detail Accepts "#rrggbb" or "rrggbb" with hex digits in any case, or a palette token of
    logo_anim.PALETTE_ROLES (lowercase only, e.g. "core.player"), which yields that entry of
    logo_anim.faction_colours over the repository's team_palette.hpp (read at most once per
    process). Anything else (another length, a non-hex digit, an empty string, "#rgb", an
    unknown or upper-case token such as "CORE.effect" or "core.team") raises
    ValueError("not a colour: <text>")."""
    if text in logo_anim.PALETTE_ROLES:
        return "#%02x%02x%02x" % _palette_colours()[text]
    digits = text[1:] if text.startswith("#") else text
    if len(digits) != 6 or any(c not in "0123456789abcdefABCDEF" for c in digits):
        raise ValueError(f"not a colour: {text}")
    return "#" + digits.lower()


def _require(tool):
    r"""\brief Raises _UsageError when the host tool is not on the PATH."""
    if shutil.which(tool) is None:
        raise _UsageError(f"{tool} not found on the PATH")


def _write_stills(out_dir, width):
    r"""\brief Renders the review stills into out_dir; returns 0, or 1 when rsvg-convert fails."""
    _require("rsvg-convert")
    if width < 16:
        raise _UsageError("--width must be at least 16")
    height = round(width * 9 / 16)
    out_dir.mkdir(parents=True, exist_ok=True)
    for t in still_times():
        png = out_dir / f"still_{round(t * 1000):05d}.png"
        done = subprocess.run(
            ["rsvg-convert", "-w", str(width), "-h", str(height), "-o", str(png)],
            input=logo_anim.frame_svg(t, width, height, BACKGROUND).encode(),
            stderr=subprocess.PIPE, check=False)
        if done.returncode != 0:
            sys.stderr.write(done.stderr.decode(errors="replace"))
            return 1
    return 0


def _write_still(out, width, height, glow):
    r"""\brief Renders the finished logo, frame_svg(DURATION_S, width, height, BACKGROUND, glow),
    to the PNG `out` through rsvg-convert, creating out's parent directory; returns 0, or 1 when
    rsvg-convert fails (its stderr printed).
    \detail Raises _UsageError when width or height is below 16 or rsvg-convert is missing."""
    if width < 16 or height < 16:
        raise _UsageError("--still needs a size of at least 16x16")
    _require("rsvg-convert")
    out.parent.mkdir(parents=True, exist_ok=True)
    done = subprocess.run(
        ["rsvg-convert", "-w", str(width), "-h", str(height), "-o", str(out)],
        input=logo_anim.frame_svg(logo_anim.DURATION_S, width, height, BACKGROUND, glow).encode(),
        stderr=subprocess.PIPE, check=False)
    if done.returncode != 0:
        sys.stderr.write(done.stderr.decode(errors="replace"))
        return 1
    return 0


def frame_times(fps, hold_ms):
    r"""\brief The video's frame times: k / fps for k = 0 .. N - 1, N = round((DURATION_S +
    hold_ms / 1000) * fps) + 1.
    \pre fps >= 1 and hold_ms >= 0 (integers); otherwise raises ValueError."""
    if fps < 1 or hold_ms < 0:
        raise ValueError("fps must be at least 1 and hold-ms at least 0")
    count = round((logo_anim.DURATION_S + hold_ms / 1000) * fps) + 1
    return tuple(k / fps for k in range(count))


def video_commands(out_dir, width, height, fps, hold_ms):
    r"""\brief The video's jobs as (frames, encode): frames a list of (t, svg_path, png_path,
    rsvg_argv) in frame_times order, encode the ffmpeg argv.
    \pre width and height are positive even integers, fps >= 1, hold_ms >= 0; otherwise raises
    ValueError.
    \detail svg_path is out_dir/svg/frame_NNNNN.svg and png_path out_dir/frames/frame_NNNNN.png
    (NNNNN the frame index, five digits); rsvg_argv is ["rsvg-convert", "-w", W, "-h", H, "-o",
    png_path, svg_path]. encode reads out_dir/frames/frame_%05d.png at fps over a black colour
    source of the same size, overlays, writes yuv420p H.264 at crf 18 to
    out_dir/unbound_logo_anim.mp4, and overwrites (-y). All argv items are strings."""
    if width < 2 or height < 2 or width % 2 or height % 2:
        raise ValueError("width and height must be positive even integers")
    frames = []
    for k, t in enumerate(frame_times(fps, hold_ms)):
        svg = out_dir / "svg" / f"frame_{k:05d}.svg"
        png = out_dir / "frames" / f"frame_{k:05d}.png"
        frames.append((t, svg, png, ["rsvg-convert", "-w", str(width), "-h", str(height), "-o",
                                     str(png), str(svg)]))
    encode = ["ffmpeg", "-y", "-loglevel", "error",
              "-f", "lavfi", "-i", f"color=c=black:s={width}x{height}:r={fps}",
              "-framerate", str(fps), "-i", str(out_dir / "frames" / "frame_%05d.png"),
              "-filter_complex", "[0:v][1:v]overlay=shortest=1,format=yuv420p",
              "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p",
              str(out_dir / "unbound_logo_anim.mp4")]
    return frames, encode


def _render_frame(job, width, height):
    r"""\brief Writes one video frame's SVG and renders its PNG; returns rsvg-convert's stderr
    text, empty on success."""
    t, svg, png, argv = job
    svg.write_text(logo_anim.frame_svg(t, width, height))
    done = subprocess.run(argv, stderr=subprocess.PIPE, check=False)
    if done.returncode != 0:
        return done.stderr.decode(errors="replace") or f"rsvg-convert failed on {svg}\n"
    return ""


def _write_video(out_dir, width, height, fps, hold_ms, dry_run):
    r"""\brief Renders the video's frames in a thread pool of os.cpu_count() workers and encodes
    them, or with dry_run only prints the commands; returns 0, or 1 when a tool fails."""
    try:
        frames, encode = video_commands(out_dir, width, height, fps, hold_ms)
    except ValueError as error:
        raise _UsageError(str(error)) from None
    if dry_run:
        for _, _, _, argv in frames:
            print(shlex.join(argv))
        print(shlex.join(encode))
        return 0
    _require("rsvg-convert")
    _require("ffmpeg")
    (out_dir / "svg").mkdir(parents=True, exist_ok=True)
    (out_dir / "frames").mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        errors = [e for e in pool.map(lambda job: _render_frame(job, width, height), frames) if e]
    if errors:
        sys.stderr.write(errors[0])
        return 1
    done = subprocess.run(encode, stderr=subprocess.PIPE, check=False)
    if done.returncode != 0:
        sys.stderr.write(done.stderr.decode(errors="replace"))
        return 1
    return 0


def outputs():
    r"""\brief The two generated files and their contents: docs/art/logo/unbound_anim.svg (anim_svg()
    and a newline) and src/unbound/serve/logo_anim_svg.hpp (the copyright line, the generated-file line, #pragma once,
    namespace unbound, k_logo_anim_svg through make_logo.constant)."""
    svg = logo_anim.anim_svg()
    header = (
        "/// \\copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.\n\n"
        "// Generated by tools/logo/make_logo_anim.py -- do not edit by hand.\n"
        "#pragma once\n\n"
        "namespace unbound {\n\n"
        + logo_anim.m.constant("The animated unbound shield mark (SMIL) as an inline SVG document.",
                               "k_logo_anim_svg", svg)
        + "}  // namespace unbound\n"
    )
    return {
        logo_anim.m.ROOT / "docs/art/logo/unbound_anim.svg": svg + "\n",
        logo_anim.m.ROOT / "src/unbound/serve/logo_anim_svg.hpp": header,
    }


def _write_outputs(check):
    r"""\brief Writes outputs(), or with check only compares them with the files on disk;
    returns 1 when check finds a stale or missing file (each printed as "stale: <path> (run
    tools/logo/make_logo_anim.py)", the path relative to the repository root), else 0."""
    stale = []
    for path, text in outputs().items():
        if check:
            if not path.exists() or path.read_text() != text:
                stale.append(path)
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
    for path in stale:
        print(f"stale: {path.relative_to(logo_anim.m.ROOT)} (run tools/logo/make_logo_anim.py)")
    return 1 if stale else 0


def _run(argv):
    r"""\brief Parses argv and performs the chosen action; returns the exit code 0 or 1.
    \detail Raises _UsageError for a bad command line or a missing host tool."""
    parser = _Parser(prog="make_logo_anim", add_help=False)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--check", action="store_true")
    action.add_argument("--stills", metavar="DIR", type=pathlib.Path)
    action.add_argument("--frame", nargs=2, metavar=("T", "OUT.svg"))
    action.add_argument("--still", metavar="OUT.png", type=pathlib.Path)
    action.add_argument("--video", nargs="?", metavar="DIR", type=pathlib.Path,
                        const=logo_anim.m.ROOT / "generated" / "logo_anim")
    parser.add_argument("--width", type=int)
    parser.add_argument("--height", type=int, default=1080)
    parser.add_argument("--fps", type=int, default=60)
    parser.add_argument("--hold-ms", type=int, default=1000)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--color", metavar="HEX|TOKEN")
    args = parser.parse_args(argv[1:])
    glow = None
    if args.color is not None:
        if args.frame is None and args.still is None:
            raise _UsageError("--color needs --still or --frame")
        try:
            glow = parse_colour(args.color)
        except ValueError as error:
            raise _UsageError(f"--color: {error}") from None
    if args.frame is not None:
        try:
            t = float(args.frame[0])
        except ValueError:
            raise _UsageError(f"--frame: not a time in seconds: {args.frame[0]}") from None
        out = pathlib.Path(args.frame[1])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(logo_anim.frame_svg(t, 1920, 1080, BACKGROUND, glow))
        return 0
    if args.still is not None:
        return _write_still(args.still, 1920 if args.width is None else args.width, args.height,
                            glow)
    if args.video is not None:
        return _write_video(args.video, 1920 if args.width is None else args.width, args.height,
                            args.fps, args.hold_ms, args.dry_run)
    if args.stills is not None:
        return _write_stills(args.stills, 1280 if args.width is None else args.width)
    return _write_outputs(args.check)


def main(argv):
    r"""\brief The CLI: no mode flag writes outputs() and returns 0; --check returns 1 and prints
    "stale: <path> (run tools/logo/make_logo_anim.py)" per stale or missing output, else 0;
    --video, --stills, --still or --frame as in the usage, --color as in the module docstring;
    returns 0, 1 or 2."""
    try:
        return _run(argv)
    except _UsageError as error:
        print(f"make_logo_anim: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
