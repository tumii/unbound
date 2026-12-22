#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Drives the browser map editor in a real Chromium and checks what it does: its views, its tools
and property panel, saving, reopening and baking, from disk and through the configure panel.

    python3 maps/tools/editor_check/check.py [--only GROUP]... [--chromium PATH] [--out DIR]

Groups: views, editing, features, panel (all four without --only). Prints one line per check, one
per group and a last line `editor_check: <n> checks, <m> failed`. Screenshots go to --out.
Exit 0: every check passed; 1: a check failed; 2: something it needs is missing, named on stderr;
130: interrupted. Needs the playwright module, Chromium, and for every group but `views` the built
client or map compiler. Runs by hand, outside a command sandbox; it is no Bazel test.
"""
import argparse
import contextlib
import importlib.util
import pathlib
import signal
import sys
import tempfile
import time

import editing_checks
import features_checks
import panel_checks
import session
import views_checks

GROUPS = {
    "views": views_checks.run,
    "editing": editing_checks.run,
    "features": features_checks.run,
    "panel": panel_checks.run,
}
CLIENT = session.ROOT / "bazel-bin/src/unbound/app/main"


def missing_prerequisite(groups, chromium):
    """What the chosen groups need and do not find, with the command that provides it; None when
    everything is there."""
    for group in groups:
        if group not in GROUPS:
            return f"unknown group {group!r}; choose from: {', '.join(GROUPS)}"
    if importlib.util.find_spec("playwright") is None:
        return "no playwright module; run: pip install playwright"
    if not chromium.is_file():
        return f"no browser at {chromium}; install Chromium or pass --chromium PATH"
    if {"editing", "features"} & set(groups) and not session.MAP_COMPILE.is_file():
        return f"no {session.MAP_COMPILE}; run: bazel build //src/unbound/world:map_compile"
    if "panel" in groups and not CLIENT.is_file():
        return f"no {CLIENT}; run: bazel build //src/unbound/app:main"
    return None


def run_group(playwright, group, chromium, results, out, tmp):
    """Runs one group in its own browser and prints its summary line. An exception, or a browser
    that does not start, ends the group as the failed check `group stopped`."""
    results.begin(group)
    checks, failed, start = results.checks, results.failed, time.monotonic()
    stopped = lambda error: results.check(
        "group stopped", False, (str(error) or repr(error)).splitlines()[0])
    try:
        with session.browser_session(playwright, chromium, results, out, tmp) as current:
            try:
                GROUPS[group](current)
                if results.checks == checks:
                    results.check("group ran no check", False)
                current.shot(group)
            except Exception as error:
                stopped(error)
                with contextlib.suppress(Exception):
                    current.shot(f"{group}-stopped")
            results.check("no page errors", not current.page_errors, current.page_errors)
    except Exception as error:
        stopped(error)
    print(f"{group}: {results.checks - checks} checks, {results.failed - failed} failed, "
          f"{time.monotonic() - start:.0f} s", flush=True)


def interrupt(_signal, _frame):
    """Ends the run like Ctrl+C, so that everything it started and wrote is cleaned up."""
    raise KeyboardInterrupt


def main():
    """Runs the chosen groups; returns the exit code."""
    parser = argparse.ArgumentParser(description="Checks the map editor in a real browser.")
    parser.add_argument("--only", action="append", metavar="GROUP",
                        help=f"run this group only, may repeat ({', '.join(GROUPS)})")
    parser.add_argument("--chromium", type=pathlib.Path, default=pathlib.Path("/usr/bin/chromium"))
    parser.add_argument("--out", type=pathlib.Path, default=session.ROOT / "generated/editor_check")
    args = parser.parse_args()
    chosen = args.only or list(GROUPS)
    problem = missing_prerequisite(chosen, args.chromium)
    if problem:
        print(f"editor_check: {problem}", file=sys.stderr)
        return 2

    from playwright.sync_api import sync_playwright

    signal.signal(signal.SIGTERM, interrupt)
    signal.signal(signal.SIGHUP, interrupt)
    results = session.Results()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="editor_check_") as tmp, sync_playwright() as playwright:
            for group in GROUPS:
                if group in chosen:
                    run_group(playwright, group, args.chromium, results, out, pathlib.Path(tmp))
    except KeyboardInterrupt:
        print("editor_check: interrupted", file=sys.stderr)
        return 130
    print(f"editor_check: {results.checks} checks, {results.failed} failed")
    return 1 if results.failed else 0


if __name__ == "__main__":
    sys.exit(main())
