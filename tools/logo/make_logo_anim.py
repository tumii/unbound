#!/usr/bin/env python3
r"""Writes the animated unbound logo of logo_anim.py as files: one frame as SVG, or a set of
review stills as PNG.

Usage:
  python3 tools/logo/make_logo_anim.py --frame T OUT.svg
  python3 tools/logo/make_logo_anim.py --stills DIR [--width 1280]

--frame writes the frame at T seconds, 1920x1080 on black. --stills writes DIR/still_MMMMM.png
(MMMMM the time in ms, five digits) at still_times(), each width x width * 9 / 16 on black.

Exit codes: 0 done; 1 rsvg-convert failed (its stderr is printed); 2 a bad argument or a missing
rsvg-convert, the message printed after "make_logo_anim: ".
"""

import argparse
import os
import pathlib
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


def _run(argv):
    r"""\brief Parses argv and performs the chosen action; returns the exit code 0 or 1.
    \detail Raises _UsageError for a bad command line or a missing host tool."""
    parser = _Parser(prog="make_logo_anim", add_help=False)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--stills", metavar="DIR", type=pathlib.Path)
    action.add_argument("--frame", nargs=2, metavar=("T", "OUT.svg"))
    parser.add_argument("--width", type=int)
    args = parser.parse_args(argv[1:])
    if args.frame is not None:
        try:
            t = float(args.frame[0])
        except ValueError:
            raise _UsageError(f"--frame: not a time in seconds: {args.frame[0]}") from None
        out = pathlib.Path(args.frame[1])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(logo_anim.frame_svg(t, 1920, 1080, BACKGROUND))
        return 0
    return _write_stills(args.stills, 1280 if args.width is None else args.width)


def main(argv):
    r"""\brief The CLI: --stills or --frame as in the usage; returns 0, 1 or 2."""
    try:
        return _run(argv)
    except _UsageError as error:
        print(f"make_logo_anim: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
