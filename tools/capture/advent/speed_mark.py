"""Renders the advent speed mark: python3 tools/capture/advent/speed_mark.py OUT.png LABEL"""

import pathlib
import subprocess
import sys

import lesson

USAGE = "usage: speed_mark.py OUT.png LABEL"


def mark_command(out_path, label):
    r"""\brief The rsvg-convert argv and the SVG document that render the fast-kind mark with
    `label` to `out_path`: (["rsvg-convert", "-w", "320", "-h", "80", "-o", str(out_path)],
    lesson.mark_svg("fast", label)). Pure.
    \pre label is 1 to lesson.MARK["label_chars"] printable ASCII characters, not all spaces."""
    argv = ["rsvg-convert", "-w", str(lesson.MARK["w"]), "-h", str(lesson.MARK["h"])]
    return argv + ["-o", str(out_path)], lesson.mark_svg("fast", label)


def _valid_label(label):
    r"""\brief Whether `label` meets mark_command's precondition."""
    return (1 <= len(label) <= lesson.MARK["label_chars"]
            and all(" " <= c <= "~" for c in label) and label.strip() != "")


def main(argv):
    r"""\brief CLI OUT.png LABEL: creates OUT's parent directory, runs mark_command's argv with
    the SVG on stdin and returns 0.
    \detail Exit 2 with "usage: speed_mark.py OUT.png LABEL" on stderr for a wrong argument
    count; exit 2 with "speed_mark: label must be 1 to 6 printable characters" for a label that
    breaks mark_command's precondition (6 = lesson.MARK["label_chars"]); exit 1 with
    "speed_mark: rsvg-convert failed (<code>)" when rsvg-convert returns non-zero, or
    "speed_mark: rsvg-convert not found" when it is missing."""
    if len(argv) != 2:
        print(USAGE, file=sys.stderr)
        return 2
    out_path, label = pathlib.Path(argv[0]), argv[1]
    if not _valid_label(label):
        print(f"speed_mark: label must be 1 to {lesson.MARK['label_chars']} printable characters",
              file=sys.stderr)
        return 2
    command, svg = mark_command(out_path, label)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    try:
        result = subprocess.run(command, input=svg, text=True, check=False)
    except FileNotFoundError:
        print("speed_mark: rsvg-convert not found", file=sys.stderr)
        return 1
    if result.returncode != 0:
        print(f"speed_mark: rsvg-convert failed ({result.returncode})", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
