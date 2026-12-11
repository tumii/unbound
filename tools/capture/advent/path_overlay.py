# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Draws growing path lines over a fixed-camera capture.

Usage: python3 tools/capture/advent/path_overlay.py CAPTURE.mp4 POINTS OUT.mp4 --from MS
                                                    --line ID:#RRGGBB [--line ...] [--width PX]

POINTS is the output of tools/path_project (one size line, then "p <ms> <id> <x> <y> <front>"
lines). Each --line agent's path up to the frame's recording time is drawn as a polyline in its
colour; frames are rendered as SVG through rsvg-convert and overlaid by one ffmpeg call.
PATHS.md documents the command lines, the point format and the path-shot limits.

Public API: FPS, DEFAULT_WIDTH, PathError, load_points, frame_ns, paths_at, frame_svg,
parse_line, main.
"""

import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

FPS = 60
DEFAULT_WIDTH = 6
MAX_WIDTH = 64
USAGE = ("usage: path_overlay.py CAPTURE.mp4 POINTS OUT.mp4 --from MS --line ID:#RRGGBB "
         "[--line ...] [--width PX]")
_LINE_RE = re.compile(r"([0-9]+):#([0-9a-fA-F]{6})")
_INT_RE = re.compile(r"-?[0-9]+")


class PathError(Exception):
    r"""\brief A bad argument or input; str() is the message printed after "path_overlay: "."""


def load_points(text):
    r"""\brief (width, height, {agent_id: [(recording_ms, x, y, front), ...]}) from the point
    format text, each agent's points in file order.
    \detail The first non-empty line must be "size <W> <H>" with W, H positive ints, else
    PathError("points: no size line"); each later non-empty line "p <ms> <id> <x> <y> <f>"
    with ms and id ints, x and y floats, f 0 or 1, else PathError("points line <n>: bad
    point") (n 1-based over all lines). Pure."""
    size = None
    agents = {}
    for number, line in enumerate(text.split("\n"), start=1):
        fields = line.split()
        if not fields:
            continue
        if size is None:
            if (len(fields) != 3 or fields[0] != "size" or not fields[1].isdigit()
                    or not fields[2].isdigit() or int(fields[1]) <= 0 or int(fields[2]) <= 0):
                raise PathError("points: no size line")
            size = (int(fields[1]), int(fields[2]))
            continue
        try:
            if len(fields) != 6 or fields[0] != "p" or fields[5] not in ("0", "1"):
                raise ValueError
            point = (int(fields[1]), float(fields[3]), float(fields[4]), int(fields[5]))
            agent = int(fields[2])
        except ValueError:
            raise PathError(f"points line {number}: bad point") from None
        agents.setdefault(agent, []).append(point)
    if size is None:
        raise PathError("points: no size line")
    return size[0], size[1], agents


def frame_ns(from_ms, frame):
    r"""\brief The recording time frame `frame` shows: from_ms * 1_000_000 +
    (frame * 1_000_000_000) // FPS. Pure."""
    return from_ms * 1_000_000 + (frame * 1_000_000_000) // FPS


def paths_at(points, t_ns):
    r"""\brief The polylines of one agent at recording time t_ns: a list of lists of (x, y).
    \detail points as load_points gives one agent's, in time order. Taken: the points with
    ms * 1e6 <= t_ns. A point with front 0 ends the current polyline (and is not in any). When
    t_ns is strictly after the last taken point's time, a next point exists and both are front,
    the head (x, y) linearly interpolated at t_ns between them is appended to the last polyline.
    Empty polylines are dropped; nothing taken gives []. Pure."""
    polylines = [[]]
    taken = 0
    for ms, x, y, front in points:
        if ms * 1_000_000 > t_ns:
            break
        taken += 1
        if front:
            polylines[-1].append((x, y))
        elif polylines[-1]:
            polylines.append([])
    if 0 < taken < len(points):
        last_ms, last_x, last_y, last_front = points[taken - 1]
        next_ms, next_x, next_y, next_front = points[taken]
        last_ns = last_ms * 1_000_000
        if t_ns > last_ns and last_front and next_front:
            a = (t_ns - last_ns) / (next_ms * 1_000_000 - last_ns)
            polylines[-1].append((last_x + (next_x - last_x) * a, last_y + (next_y - last_y) * a))
    return [polyline for polyline in polylines if polyline]


def frame_svg(width, height, lines, t_ns, stroke_px):
    r"""\brief The SVG text of one overlay frame.
    \detail lines: a list of (points, "#rrggbb") in drawing order. A width x height document,
    no background; per line, per polyline of paths_at(points, t_ns), a <polyline> with the
    points "x,y" separated by spaces (x and y with 2 decimals), fill="none", stroke the
    colour, stroke-width stroke_px, stroke-linecap="round", stroke-linejoin="round",
    stroke-opacity="0.9". A single-point polyline is drawn by the round cap as a dot of the
    stroke width. Pure."""
    parts = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
             f'viewBox="0 0 {width} {height}">']
    for points, colour in lines:
        for polyline in paths_at(points, t_ns):
            if len(polyline) == 1:
                polyline = polyline * 2
            coords = " ".join(f"{x:.2f},{y:.2f}" for x, y in polyline)
            parts.append(f'<polyline points="{coords}" fill="none" stroke="{colour}" '
                         f'stroke-width="{stroke_px}" stroke-linecap="round" '
                         f'stroke-linejoin="round" stroke-opacity="0.9"/>')
    parts.append("</svg>")
    return "\n".join(parts) + "\n"


def parse_line(text):
    r"""\brief (agent_id, "#rrggbb") from "<id>:#rrggbb" (id decimal digits, hex digits any case,
    returned lowercase); else PathError("invalid --line '<text>'"). Pure."""
    match = _LINE_RE.fullmatch(text)
    if match is None:
        raise PathError(f"invalid --line '{text}'")
    return int(match.group(1)), "#" + match.group(2).lower()


def _parse_args(argv):
    if len(argv) < 3:
        return None
    capture, points, out = argv[0], argv[1], argv[2]
    from_ms = None
    lines = []
    width = None
    index = 3
    while index < len(argv):
        flag = argv[index]
        if flag not in ("--from", "--line", "--width") or index + 1 >= len(argv):
            return None
        value = argv[index + 1]
        if flag == "--from":
            if not _INT_RE.fullmatch(value):
                return None
            from_ms = int(value)
        elif flag == "--width":
            width = value
        else:
            lines.append(value)
        index += 2
    if from_ms is None or not lines:
        return None
    return capture, points, out, from_ms, lines, width


def _run(name, command, document=None):
    result = subprocess.run(command, stdout=subprocess.PIPE, check=False,
                            input=None if document is None else document.encode())
    if result.returncode != 0:
        raise _ToolFailed(name)
    return result.stdout.decode(errors="replace")


class _ToolFailed(Exception):
    pass


def _probe(capture):
    video = _run("ffprobe", ["ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0",
                             "-show_entries", "stream=width,height,r_frame_rate,nb_read_frames",
                             "-of", "default=noprint_wrappers=1", str(capture)])
    fields = dict(line.split("=", 1) for line in video.splitlines() if "=" in line)
    try:
        width, height = int(fields["width"]), int(fields["height"])
        rate, frames = fields["r_frame_rate"], int(fields["nb_read_frames"])
    except (KeyError, ValueError):
        raise _ToolFailed("ffprobe") from None
    audio = _run("ffprobe", ["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries",
                             "stream=index", "-of", "csv=p=0", str(capture)])
    return width, height, rate, frames, audio.strip() != ""


def main(argv):
    r"""\brief CLI: path_overlay.py CAPTURE.mp4 POINTS OUT.mp4 --from MS --line ID:#RRGGBB
    [--line ...] [--width PX]; returns the exit code.
    \detail --from is a decimal int (may be negative, as --capture-from); --width an int in
    1..64 (default DEFAULT_WIDTH); at least one --line; an --line whose agent has no point in
    POINTS is an error ("no points for agent <id>"). Checked in this order: the command line,
    the --line values, --width, the capture's existence, the points, the agents, the capture's
    size and rate. The capture must exist (exit 3, "path_overlay: missing <path>"), and ffprobe
    must report its first video stream at exactly the points' size and an r_frame_rate of 60/1,
    else exit 2 ("capture is <w>x<h> at <rate>, expected <W>x<H> at 60/1"). Frames:
    nb_read_frames of ffprobe -count_frames. Renders frame_<f:05d>.png per frame through
    rsvg-convert of frame_svg(..., frame_ns(from, f), width) in a temporary directory, then one
    ffmpeg overlay call writes OUT (H.264 yuv420p crf 16, 60 fps, the capture's audio copied
    when it has one); the directory is removed. Exit codes: 0 done ("path_overlay: wrote <OUT>
    (<n> frames)"); 1 a tool failed or is missing ("path_overlay: <tool> failed"); 2 a bad
    command line (usage line), unreadable or bad points, a bad --line, a bad --width, a size or
    rate mismatch, no points for an agent; 3 the capture is missing. Messages to stdout; tools
    run through subprocess.run with an argv list."""
    parsed = _parse_args(argv)
    if parsed is None:
        print(USAGE)
        return 2
    capture, points_path, out, from_ms, line_texts, width_text = parsed
    try:
        chosen = [parse_line(text) for text in line_texts]
        stroke = DEFAULT_WIDTH
        if width_text is not None:
            if not re.fullmatch(r"[0-9]+", width_text) or not 1 <= int(width_text) <= MAX_WIDTH:
                raise PathError(f"invalid --width '{width_text}'")
            stroke = int(width_text)
        if not pathlib.Path(capture).is_file():
            print(f"path_overlay: missing {capture}")
            return 3
        try:
            text = pathlib.Path(points_path).read_text()
        except (OSError, UnicodeDecodeError):
            raise PathError(f"cannot read {points_path}") from None
        width, height, agents = load_points(text)
        for agent, _ in chosen:
            if agent not in agents:
                raise PathError(f"no points for agent {agent}")
    except PathError as error:
        print(f"path_overlay: {error}")
        return 2
    lines = [(agents[agent], colour) for agent, colour in chosen]
    try:
        cap_w, cap_h, rate, frames, has_audio = _probe(capture)
        if (cap_w, cap_h, rate) != (width, height, f"{FPS}/1"):
            print(f"path_overlay: capture is {cap_w}x{cap_h} at {rate}, "
                  f"expected {width}x{height} at {FPS}/1")
            return 2
        work = pathlib.Path(tempfile.mkdtemp(prefix="path_overlay_"))
        try:
            for frame in range(frames):
                svg = frame_svg(width, height, lines, frame_ns(from_ms, frame), stroke)
                _run("rsvg-convert", ["rsvg-convert", "-w", str(width), "-h", str(height), "-o",
                                      str(work / f"frame_{frame:05d}.png")], svg)
            command = ["ffmpeg", "-y", "-v", "error", "-i", str(capture), "-framerate", str(FPS),
                       "-i", str(work / "frame_%05d.png"), "-filter_complex",
                       "[0:v][1:v]overlay=0:0:shortest=1,format=yuv420p[v]", "-map", "[v]"]
            if has_audio:
                command += ["-map", "0:a?", "-c:a", "copy"]
            command += ["-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", "-r", str(FPS),
                        str(out)]
            _run("ffmpeg", command)
        finally:
            shutil.rmtree(work, ignore_errors=True)
    except _ToolFailed as failure:
        print(f"path_overlay: {failure} failed")
        return 1
    except FileNotFoundError as error:
        print(f"path_overlay: {pathlib.Path(error.filename or 'tool').name} failed")
        return 1
    print(f"path_overlay: wrote {out} ({frames} frames)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
