#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Unused first-party dependency check: one bazel query, a pure core (unit-tested by
unused_deps_test.py), and a small CLI.

Usage: python3 scripts/unused_deps.py [--check]
  default   prints every `T -> D` finding, one per line: `D` is a direct first-party dep of the
            cc target `T` (cc_library, cc_binary or cc_test under //src, //unbound or //tools)
            that has at least one header, and no file of `T`'s own `srcs` or `hdrs` includes
            any of `D`'s headers. Exits 0.
  --check   the same findings minus scripts/unused_deps_allow.txt; prints the remaining ones and
            every stale allowlist pair (one that suppresses no finding, as `stale allowlist
            line: T -> D`), and exits 1 when there is either, 0 otherwise.
allowlist   one `//a:b -> //c:d  # reason` per line; `#` starts a comment; blank lines ignored.
query       one `bazel query --output=xml` call (QUERY_ARGV) over //src/..., //unbound/...,
            //tools/... and //third_party/..., read for every cc rule's `srcs`, `hdrs`,
            `includes` and `deps`; the third_party rules are read only as deps.
limits      a type named only through an included header's signatures counts as provided
            by that header (the type's own dep is not required); neither the include scan
            nor a name sweep over the sources sees free functions or templates reached
            transitively, so every removal the check suggests still has to build, link and
            pass the tests.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
import xml.etree.ElementTree as ElementTree
from dataclasses import dataclass, field
from pathlib import Path

FIRST_PARTY_PREFIXES = ("//src/", "//unbound/", "//tools/", "//third_party/")

CHECKED_PREFIXES = ("//src/", "//unbound/", "//tools/")

QUERY_EXPRESSION = (
    'kind("cc_(library|binary|test) rule", '
    "//src/... + //unbound/... + //tools/... + //third_party/...)"
)

QUERY_ARGV = ("bazel", "query", "--output=xml", QUERY_EXPRESSION)
r"""\brief The full argv `runBazelQuery` executes: every cc rule of the first-party tree with
  its attributes, as XML.
\detail A plain pattern query (no `deps()`) returns each rule's declared attributes, which is
  exactly the direct `deps` list this check audits; `manual`-tagged targets are included
  because a pattern under `bazel query` does not filter by tag.
"""

HEADER_SUFFIXES = (".h", ".hh", ".hpp", ".hxx", ".inc", ".ipp")
r"""\brief The file suffixes that make an `hdrs` entry a header path; an entry naming a rule
  (a generated-header rule such as the embedded shaders' `*_gen`) has none, so a dep whose
  `hdrs` are only such rules counts as header-less and is never reported.
"""

INCLUDE_LINE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)


@dataclass
class TargetInfo:
    r"""\brief One cc target as the check sees it: the workspace-relative paths of its own
      `srcs` and `hdrs` files, and its direct `deps` labels."""

    files: list[str] = field(default_factory=list)
    deps: list[str] = field(default_factory=list)


def isFirstParty(label: str) -> bool:
    r"""\brief True when `label` names a target in //src, //unbound, //tools or //third_party."""
    return label.startswith(FIRST_PARTY_PREFIXES)


def labelToPath(label: str) -> str:
    r"""\brief The workspace-relative file path a first-party file label names
      (`//src/a/b:c/d.hpp` -> `src/a/b/c/d.hpp`); a label without a package path
      (`//:x`) maps to `x`.
    \pre `label` starts with `//`."""
    package, _, name = label[2:].partition(":")
    return f"{package}/{name}" if package else name


def unused_deps(
    targets: dict[str, TargetInfo],
    headers_of: dict[str, list[str]],
    includes_of: dict[str, set[str]],
    allow: set[tuple[str, str]],
) -> list[tuple[str, str]]:
    r"""\brief Every (target, dep) pair where `dep` is a direct first-party dep of `target` with at
      least one header in `headers_of[dep]` and no file of `target` (`includes_of` keyed by file
      path, values the `#include "..."` paths of that file) includes any of them; allowlisted
      pairs omitted. Sorted by target, then dep. Pure.
    \pre every label in `targets[*].deps` that is first party has an entry in `headers_of`.
    \detail First party means a label under //src, //unbound, //tools or //third_party; every
      other dep (`@repo//...`) is never reported. A dep whose `headers_of` entry is empty is
      never reported. An include counts only when its path string equals a header path
      exactly, so a same-named header in another directory does not count. A file of `target`
      missing from `includes_of` includes nothing. A dep listed twice is reported once.
    """
    findings: set[tuple[str, str]] = set()
    for target, info in targets.items():
        included: set[str] = set()
        for path in info.files:
            included |= includes_of.get(path, set())
        for dep in info.deps:
            if not isFirstParty(dep):
                continue
            headers = headers_of[dep]
            if not headers:
                continue
            if included.isdisjoint(headers) and (target, dep) not in allow:
                findings.add((target, dep))
    return sorted(findings)


def parseIncludes(text: str) -> set[str]:
    r"""\brief The set of paths (a `set[str]`) of every `#include "..."` directive in `text`,
      one per distinct path; angle-bracket includes are ignored.
    \detail A directive counts when its line starts, after optional whitespace, with `#`,
      optional whitespace, `include`, optional whitespace and a quoted path, so `  #  include "x.h"`
      is accepted. Empty set for text without such a directive."""
    return set(INCLUDE_LINE.findall(text))


def parseAllow(text: str) -> set[tuple[str, str]]:
    r"""\brief Parses the allowlist into a `set[tuple[str, str]]` of (target, dep) pairs, both
      sides whitespace-stripped; the set is the `allow` argument of `unused_deps`.
    \detail One `//a:b -> //c:d` per line; everything after the first `#` is a comment and is
      removed before the line is read, so a line whose only `->` is inside the comment is
      ignored like any other line without `->`. Empty set for empty text."""
    allow: set[tuple[str, str]] = set()
    for raw_line in text.splitlines():
        line = raw_line.split("#", 1)[0].strip()
        if "->" not in line:
            continue
        lhs, rhs = (part.strip() for part in line.split("->", 1))
        allow.add((lhs, rhs))
    return allow


def staleAllow(
    allow: set[tuple[str, str]], findings: list[tuple[str, str]]
) -> list[tuple[str, str]]:
    r"""\brief The allowlist pairs of `allow` that suppress nothing: every pair not among
      `findings` (the findings computed with an empty allowlist). Sorted by target, then dep.
      Pure; empty list when every pair matches a finding."""
    found = set(findings)
    return sorted(pair for pair in allow if pair not in found)


def formatStale(stale: list[tuple[str, str]]) -> str:
    r"""\brief A single string with one `stale allowlist line: T -> D` line per pair, in the given
      order, joined by `\n` with no trailing newline; the empty string for no pairs."""
    return "\n".join(f"stale allowlist line: {target} -> {dep}" for target, dep in stale)


def formatFindings(findings: list[tuple[str, str]]) -> str:
    r"""\brief A single string with one `T -> D` line per finding, in the given order, joined by
      `\n` with no trailing newline; the empty string for no findings."""
    return "\n".join(f"{target} -> {dep}" for target, dep in findings)


def checkExitCode(
    findings: list[tuple[str, str]], stale: list[tuple[str, str]] | None = None
) -> int:
    r"""\brief The `--check` exit status: 1 when `findings` (already allowlist-filtered) or
      `stale` (the `staleAllow` pairs; none when omitted) is non-empty, 0 otherwise."""
    return 1 if findings or stale else 0


def parseQueryXml(
    text: str,
) -> tuple[dict[str, TargetInfo], dict[str, list[str]]]:
    r"""\brief Reads a `bazel query --output=xml` result into the tuple `(targets, headers_of)`:
      `targets` maps each checked rule's label to a `TargetInfo` whose `files` are the
      workspace-relative paths of its `srcs` then `hdrs` (`//` labels only) and whose `deps` are
      its `deps` labels as written in the XML; `headers_of` maps every rule's label (checked or
      not) to its header paths.
    \detail Checked targets are the rules under //src, //unbound and //tools (not
      //third_party). A rule's header paths are its `hdrs` entries ending in one of
      `HEADER_SUFFIXES`, as workspace-relative paths, plus,
      for each entry of its `includes` attribute, the same path relative to that directory
      (how `includes = ["."]` lets consumers write `#include "stb_image.h"`).
    """
    root = ElementTree.fromstring(text)
    targets: dict[str, TargetInfo] = {}
    headers_of: dict[str, list[str]] = {}
    for rule in root.iter("rule"):
        name = rule.get("name", "")
        lists: dict[str, list[str]] = {}
        for attribute in rule.findall("list"):
            values = [child.get("value", "") for child in attribute]
            lists[attribute.get("name", "")] = values
        package = name[2:].partition(":")[0]
        hdr_paths = [
            labelToPath(label)
            for label in lists.get("hdrs", [])
            if label.startswith("//") and label.endswith(HEADER_SUFFIXES)
        ]
        spellings = list(hdr_paths)
        for include_dir in lists.get("includes", []):
            prefix = str(Path(package) / include_dir).rstrip("/") + "/"
            prefix = "" if prefix in ("./", "/") else prefix.removeprefix("./")
            spellings.extend(path[len(prefix) :] for path in hdr_paths if path.startswith(prefix))
        headers_of[name] = spellings
        if name.startswith(CHECKED_PREFIXES):
            files = [
                labelToPath(label)
                for label in lists.get("srcs", []) + lists.get("hdrs", [])
                if label.startswith("//")
            ]
            targets[name] = TargetInfo(files=files, deps=lists.get("deps", []))
    return targets, headers_of


def runBazelQuery(root: Path) -> str:
    r"""\brief Runs `QUERY_ARGV` in `root` and returns its stdout; on a non-zero bazel exit,
      echoes bazel's stderr and raises SystemExit with that code.
    \pre `bazel` is on PATH and `root` is a bazel workspace root.
    """
    result = subprocess.run(
        list(QUERY_ARGV), cwd=root, capture_output=True, text=True, check=False
    )
    if result.returncode != 0:
        sys.stderr.write(result.stderr)
        raise SystemExit(result.returncode)
    return result.stdout


def main(argv: list[str]) -> int:
    r"""\brief The CLI: queries bazel, reads the `#include`s of every checked target's files that
      exist in the tree, and prints the findings.
    \detail Without `--check`: every finding is printed (no allowlist) and the result is 0.
      With `--check`: `scripts/unused_deps_allow.txt` (when present) is parsed with `parseAllow`,
      its pairs are filtered out by `unused_deps`, the remaining findings are printed, then the
      `staleAllow` pairs (allowlist pairs that match no unfiltered finding) with `formatStale`
      (or a `clean` line when neither remains), and the result is `checkExitCode` of both (1 when
      any remain, 0 otherwise). A first-party dep absent from the query gets an empty header list,
      so it is never reported. A failing bazel query exits with bazel's code.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)

    script_dir = Path(__file__).resolve().parent
    root = script_dir.parent
    targets, headers_of = parseQueryXml(runBazelQuery(root))
    for info in targets.values():
        for dep in info.deps:
            if isFirstParty(dep):
                headers_of.setdefault(dep, [])
    includes_of: dict[str, set[str]] = {}
    for info in targets.values():
        for path in info.files:
            source = root / path
            if path not in includes_of and source.is_file():
                includes_of[path] = parseIncludes(source.read_text(errors="replace"))

    allow_path = script_dir / "unused_deps_allow.txt"
    allow = parseAllow(allow_path.read_text()) if args.check and allow_path.exists() else set()
    findings = unused_deps(targets, headers_of, includes_of, allow)
    if findings:
        print(formatFindings(findings))
    if args.check:
        stale = staleAllow(allow, unused_deps(targets, headers_of, includes_of, set()))
        if stale:
            print(formatStale(stale))
        if not findings and not stale:
            print(f"unused deps check: clean ({len(targets)} targets)")
        return checkExitCode(findings, stale)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
