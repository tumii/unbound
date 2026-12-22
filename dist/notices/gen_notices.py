#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""gen_notices.py --out FILE [--component TITLE FILE [FILE ...]]...

Writes the notices file: an introduction, the titles in the given order, then for each component a
line of 80 '=', its title on a line of its own, a second such line, and the contents of its files in
order. File contents appear unchanged except that CRLF becomes LF. Exit 2, and no output file, when
a component has no file, a file is missing, is empty or is not UTF-8, or a title is given twice.

A blank line stands around each file's contents; a file that does not end in a line end gets one.
The output is UTF-8 with LF line ends on every platform. Every exit 2 names the reason on stderr.
"""
import argparse
import pathlib
import sys

INTRODUCTION = """\
Third-party notices

unbound contains the works listed here, each under its own licence, given in
full below. The same file ships with the client and with the dedicated server;
the server contains fewer of these works than the file names.
"""

RULE = "=" * 80


def read_text(path):
    """Returns the text of the file at `path` with CRLF turned into LF.

    Raises ValueError, naming the path, when the file cannot be read, has no bytes or is not UTF-8.
    """
    try:
        text = pathlib.Path(path).read_bytes().decode("utf-8")
    except OSError as error:
        raise ValueError(f"{path}: {error.strerror}") from error
    except UnicodeDecodeError as error:
        raise ValueError(f"{path}: not UTF-8") from error
    if not text:
        raise ValueError(f"{path}: empty")
    return text.replace("\r\n", "\n")


def notices(components):
    """Returns the notices file's text for `components`, a list of (title, [path, ...]).

    Raises ValueError for a title given twice, a component without a file, and as read_text() does.
    """
    titles = [title for title, _ in components]
    for title in titles:
        if titles.count(title) > 1:
            raise ValueError(f"{title}: title given twice")
    parts = [INTRODUCTION, "".join(f"  {title}\n" for title in titles)]
    for title, paths in components:
        if not paths:
            raise ValueError(f"{title}: no file")
        parts.append(f"{RULE}\n{title}\n{RULE}\n")
        for path in paths:
            text = read_text(path)
            parts.append(text if text.endswith("\n") else text + "\n")
    return "\n".join(parts)


def main():
    """Parses the command line, writes --out and returns the exit code."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--out", required=True)
    parser.add_argument("--component", action="append", nargs="+", default=[], metavar=("TITLE", "FILE"))
    args = parser.parse_args()
    try:
        text = notices([(component[0], component[1:]) for component in args.component])
    except ValueError as error:
        print(f"gen_notices: {error}", file=sys.stderr)
        return 2
    pathlib.Path(args.out).write_bytes(text.encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
