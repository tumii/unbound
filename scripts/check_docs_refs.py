#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Keeps the code free of history and its issue links valid.

Checks every git-tracked source file (code, BUILD files, scripts, configs):
  * every `ISSUE <YY-MM-DD>-<NN>` link names exactly one file in docs/issues/;
  * no reference to plans, the guidance directory, journal docs or dates
    (`PLAN-`, `docs/plans`, `csvs/`, `guidance/`, `ISSUES.md`, `STATUS.md`,
    `PLAYTEST.md`, `YYYY-MM-DD`);
and every file in docs/issues/ is named `<crit|high|low|nit>-<YY-MM-DD>-<NN>-<slug>.md`
with a unique id.

Usage:
  python3 scripts/check_docs_refs.py --check     exit 1 on any violation
  python3 scripts/check_docs_refs.py --orphans   also list issues no code links to
  python3 scripts/check_docs_refs.py --playtest PATH   only the PLAYTEST pass over PATH

Every run also checks docs/PLAYTEST.md with scripts/playtest_check.py: every name a step uses
(step, issue, path, map, chat command, key) must exist and no expectation may be relative; a
finding prints as `docs/PLAYTEST.md:<line>: <kind>: <message>`. With `--playtest PATH` that pass
alone runs over PATH (relative to the current directory) and prints `PATH:<line>: <kind>: <message>`.
"""

import pathlib
import re
import subprocess
import sys

import playtest_check

ROOT = pathlib.Path(__file__).resolve().parent.parent
ISSUE_DIR = ROOT / 'docs' / 'issues'
ISSUE_NAME = re.compile(r'^(crit|high|low|nit)-(\d\d-\d\d-\d\d-\d\d)-[a-z0-9]+(?:-[a-z0-9]+)*\.md$')
ISSUE_LINK = re.compile(r'\bISSUE (\d\d-\d\d-\d\d-\d\d)\b')
FORBIDDEN = re.compile(
    r'PLAN-[a-z]|docs/plans|csvs/|guidance/|ISSUES\.md|STATUS\.md|PLAYTEST\.md'
    r'|\b20\d\d-\d\d-\d\d\b')
SOURCE_SUFFIXES = ('.cpp', '.hpp', '.cc', '.h', '.py', '.bzl', '.bazel', '.sh', '.ps1', '.cfg',
                   '.vert', '.frag', '.glsl', '.js', '.html')
SKIP = {'scripts/check_docs_refs.py', 'scripts/playtest_check.py',
        'scripts/playtest_check_test.py'}
SKIP_DIRS = ('third_party/',)


def tracked_names():
    return [n for n in subprocess.run(['git', 'ls-files'], cwd=ROOT, capture_output=True, text=True,
                                      check=True).stdout.split('\n') if n]


def tracked_sources(names):
    for name in names:
        if (name and name not in SKIP and not name.startswith(SKIP_DIRS) and
                (name.endswith(SOURCE_SUFFIXES) or name.split('/')[-1] in ('BUILD', '.bazelrc'))):
            path = ROOT / name
            if path.is_file():
                yield name, path


def issue_ids(errors):
    ids = {}
    if not ISSUE_DIR.is_dir():
        return ids
    for path in sorted(ISSUE_DIR.iterdir()):
        match = ISSUE_NAME.match(path.name)
        if not match:
            errors.append(f'docs/issues/{path.name}: name is not <sev>-<YY-MM-DD>-<NN>-<slug>.md')
            continue
        if match.group(2) in ids:
            errors.append(
                f'docs/issues/{path.name}: id {match.group(2)} also used by {ids[match.group(2)]}')
        ids[match.group(2)] = path.name
    return ids


def playtest_errors(text, label, names, ids):
    """The PLAYTEST pass over `text` as error lines.

    Each finding is `<label>:<line>: <kind>: <message>`, in (line, kind, message) order. When the
    catalogue cannot be built (a ValueError for an unreadable command table, an OSError for a
    missing required file) the result is the single line `str(error)` and no finding.
    `names` are the tracked file names, `ids` the issue ids of docs/issues/.
    """
    try:
        catalog = playtest_check.load_catalog(ROOT, names, ids)
    except (ValueError, OSError) as error:
        return [str(error)]
    return [f'{label}:{f.line}: {f.kind}: {f.message}'
            for f in playtest_check.check_playtest(text, catalog)]


def main():
    """Runs the checks selected by sys.argv, prints every error line, and returns the exit code.

    Default: the history and issue-link checks over tracked sources, the issue-file name checks,
    and the PLAYTEST pass over docs/PLAYTEST.md (skipped when it does not exist), printed as
    `docs/PLAYTEST.md:<line>: <kind>: <message>`. `--orphans` also lists unlinked issues.
    `--playtest PATH`: only the PLAYTEST pass over PATH (relative to the current directory),
    printed as `PATH:<line>: <kind>: <message>`; an unreadable PATH prints `PATH: cannot read`.
    The exit code is 1 when `--check` is given and any error line was printed, else 0.
    """
    errors = []
    ids = issue_ids(errors)
    names = tracked_names()
    if '--playtest' in sys.argv:
        index = sys.argv.index('--playtest')
        path = sys.argv[index + 1] if index + 1 < len(sys.argv) else ''
        try:
            text = pathlib.Path(path).read_text(encoding='utf-8')
            errors = playtest_errors(text, path, names, ids)
        except (OSError, UnicodeDecodeError):
            errors = [f'{path}: cannot read']
        for error in errors:
            print(error)
        return 1 if errors and '--check' in sys.argv else 0
    linked = set()
    for name, path in tracked_sources(names):
        try:
            text = path.read_text(encoding='utf-8')
        except UnicodeDecodeError:
            continue
        for number, line in enumerate(text.splitlines(), 1):
            for link in ISSUE_LINK.findall(line):
                linked.add(link)
                if link not in ids:
                    errors.append(f'{name}:{number}: ISSUE {link} has no file in docs/issues/')
            hit = FORBIDDEN.search(line)
            if hit:
                errors.append(f'{name}:{number}: history/doc reference "{hit.group(0)}"')
    playtest = ROOT / 'docs' / 'PLAYTEST.md'
    if playtest.is_file():
        errors += playtest_errors(playtest.read_text(encoding='utf-8'), 'docs/PLAYTEST.md', names,
                                  ids)
    for error in errors:
        print(error)
    if '--orphans' in sys.argv:
        for issue_id, file_name in sorted(ids.items()):
            if issue_id not in linked:
                print(f'not linked from code: docs/issues/{file_name}')
    return 1 if errors and '--check' in sys.argv else 0


if __name__ == '__main__':
    sys.exit(main())
