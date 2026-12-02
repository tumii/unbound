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
"""

import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ISSUE_DIR = ROOT / 'docs' / 'issues'
ISSUE_NAME = re.compile(r'^(crit|high|low|nit)-(\d\d-\d\d-\d\d-\d\d)-[a-z0-9]+(?:-[a-z0-9]+)*\.md$')
ISSUE_LINK = re.compile(r'\bISSUE (\d\d-\d\d-\d\d-\d\d)\b')
FORBIDDEN = re.compile(
    r'PLAN-[a-z]|docs/plans|csvs/|guidance/|ISSUES\.md|STATUS\.md|PLAYTEST\.md'
    r'|\b20\d\d-\d\d-\d\d\b')
SOURCE_SUFFIXES = ('.cpp', '.hpp', '.cc', '.h', '.py', '.bzl', '.bazel', '.sh', '.ps1', '.cfg',
                   '.vert', '.frag', '.glsl', '.js', '.html')
SKIP = {'scripts/check_docs_refs.py'}
SKIP_DIRS = ('third_party/',)


def tracked_sources():
    names = subprocess.run(['git', 'ls-files'], cwd=ROOT, capture_output=True, text=True,
                           check=True).stdout.split('\n')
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


def main():
    errors = []
    ids = issue_ids(errors)
    linked = set()
    for name, path in tracked_sources():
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
    for error in errors:
        print(error)
    if '--orphans' in sys.argv:
        for issue_id, file_name in sorted(ids.items()):
            if issue_id not in linked:
                print(f'not linked from code: docs/issues/{file_name}')
    return 1 if errors and '--check' in sys.argv else 0


if __name__ == '__main__':
    sys.exit(main())
