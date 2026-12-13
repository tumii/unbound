#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Compare two profile summaries (summary.json from the bench or from --profile-out).

usage: python3 tools/bench/compare.py BASE NEW [--threshold-percent P] [--floor-us F]
       [--stats {p99+mean,mean}]

BASE and NEW are directories holding summary.json, or the summary files themselves. P defaults
to 10 and F to 50.

Output: one block per thread name present in NEW. Its rows: `frame` (from `frame_us`), then every
scope name of either file's thread, in NEW's order, then the BASE-only names in BASE's order. Each
row shows the base and new `mean` and `p99` (of `per_frame_us`; `frame_us` for `frame`) with the
percent change (`n/a` when the base value is 0).

A row present in both is REGRESSED when new p99 > base p99 * (1 + P/100) and new p99 - base p99
>= F, or the same holds for mean (`--stats p99+mean`, the default). With `--stats mean` only the
mean is judged; the table still shows both columns. A row only in NEW is marked `new`, one only in BASE `gone`;
neither is ever REGRESSED. A thread only in NEW shows every row as `new`; a thread only in BASE is
not shown.

Exit 0 with no REGRESSED row, 1 with at least one, 2 when a file is missing or not a summary (not
JSON, or no `threads` list of objects with `name`, `frame_us` and `scopes`), or on bad arguments (including an unknown `--stats` value).
"""

import argparse
import json
import os
import sys


def load_summary(path):
    """The parsed summary at `path` (a directory holding summary.json, or the file); None when it
    is missing or not a summary."""
    if os.path.isdir(path):
        path = os.path.join(path, "summary.json")
    try:
        with open(path, encoding="utf-8") as handle:
            data = json.load(handle)
    except (OSError, ValueError):
        return None
    threads = data.get("threads") if isinstance(data, dict) else None
    if not isinstance(threads, list):
        return None
    for thread in threads:
        if not isinstance(thread, dict) or not {"name", "frame_us", "scopes"} <= thread.keys():
            return None
    return data


def thread_rows(thread):
    """The ordered (name, stats) rows of one thread: `frame` first, then its scopes."""
    rows = [("frame", thread["frame_us"])]
    rows.extend((scope["name"], scope["per_frame_us"]) for scope in thread["scopes"])
    return rows


def regressed(base, new, threshold_percent, floor_us, keys=("p99", "mean")):
    """Whether `new` regressed against `base` on any statistic named in `keys`."""
    for key in keys:
        b, n = base[key], new[key]
        if n > b * (1.0 + threshold_percent / 100.0) and n - b >= floor_us:
            return True
    return False


def change(base_value, new_value):
    """The percent change as text."""
    if base_value == 0:
        return "n/a"
    return f"{(new_value - base_value) / base_value * 100.0:+.1f}%"


def compare(base, new, threshold_percent, floor_us, keys=("p99", "mean")):
    """Prints the comparison, judging the statistics named in `keys`; returns the number of REGRESSED rows."""
    base_threads = {thread["name"]: thread for thread in base["threads"]}
    count = 0
    for new_thread in new["threads"]:
        name = new_thread["name"]
        print(f"== {name}")
        print(f"{'row':32} {'base mean':>10} {'new mean':>10} {'chg':>8} {'base p99':>10} {'new p99':>10} {'chg':>8}")
        new_rows = thread_rows(new_thread)
        base_rows = thread_rows(base_threads[name]) if name in base_threads else []
        base_map = dict(base_rows)
        new_names = {row for row, _ in new_rows}
        for row, stats in new_rows:
            if row in base_map:
                b = base_map[row]
                mark = "REGRESSED" if regressed(b, stats, threshold_percent, floor_us, keys) else ""
                count += 1 if mark else 0
                print(f"{row:32} {b['mean']:10.1f} {stats['mean']:10.1f} {change(b['mean'], stats['mean']):>8} "
                      f"{b['p99']:10.1f} {stats['p99']:10.1f} {change(b['p99'], stats['p99']):>8} {mark}")
            else:
                print(f"{row:32} {'-':>10} {stats['mean']:10.1f} {'':>8} {'-':>10} {stats['p99']:10.1f} {'':>8} new")
        for row, stats in base_rows:
            if row not in new_names:
                print(f"{row:32} {stats['mean']:10.1f} {'-':>10} {'':>8} {stats['p99']:10.1f} {'-':>10} {'':>8} gone")
    return count


def main(argv):
    """Entry point; returns the exit status."""
    parser = argparse.ArgumentParser(description="Compare two profile summaries.")
    parser.add_argument("base")
    parser.add_argument("new")
    parser.add_argument("--threshold-percent", type=float, default=10.0)
    parser.add_argument("--floor-us", type=float, default=50.0)
    parser.add_argument("--stats", choices=("p99+mean", "mean"), default="p99+mean")
    try:
        args = parser.parse_args(argv)
    except SystemExit:
        return 2
    base = load_summary(args.base)
    new = load_summary(args.new)
    for path, data in ((args.base, base), (args.new, new)):
        if data is None:
            print(f"compare: '{path}' is missing or not a summary", file=sys.stderr)
            return 2
    try:
        count = compare(base, new, args.threshold_percent, args.floor_us,
                        ("mean",) if args.stats == "mean" else ("p99", "mean"))
    except (KeyError, TypeError):
        print("compare: malformed summary", file=sys.stderr)
        return 2
    return 1 if count > 0 else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
