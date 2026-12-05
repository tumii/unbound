# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Writes build_stamp.cpp from Bazel's stable status file and the build note."""

import argparse


def literal(text):
    """Returns `text` as a C++ string literal: UTF-8 bytes, `\\` and `"` escaped, others octal."""
    out = []
    for b in text.encode("utf-8"):
        c = chr(b)
        if c in '\\"':
            out.append("\\" + c)
        elif 0x20 <= b < 0x7F:
            out.append(c)
        else:
            out.append("\\%03o" % b)
    return '"' + "".join(out) + '"'


def main():
    """Reads STABLE_GIT_COMMIT from --status and writes buildCommit/buildNote to --out."""
    p = argparse.ArgumentParser()
    p.add_argument("--status", required=True)
    p.add_argument("--note", required=True)
    p.add_argument("--out", required=True)
    a = p.parse_args()
    commit = ""
    with open(a.status, encoding="utf-8") as f:
        for line in f:
            key, _, value = line.rstrip("\r\n").partition(" ")
            if key == "STABLE_GIT_COMMIT":
                commit = value.strip()
    short = commit[:8].lower()
    if len(short) != 8 or any(ch not in "0123456789abcdef" for ch in short):
        short = "unknown"
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write('#include "src/unbound/app/build_stamp.hpp"\n\nnamespace unbound::app {\n\n')
        f.write("std::string_view buildCommit() { return %s; }\n\n" % literal(short))
        f.write("std::string_view buildNote() { return %s; }\n\n" % literal(a.note))
        f.write("}  // namespace unbound::app\n")


if __name__ == "__main__":
    main()
