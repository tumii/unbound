# PLAN-copyright-license: copyright line in every first-party source file, LICENSE.md at the root

Status: ready
Pair: low
Backlog source: none (developer request in a planning session)
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Scheduling: this plan touches about 2,400 files. The orchestrator runs it alone, with no other coder active, and only when no other plan is `ready`. Every open worktree conflicts with it afterwards on line 1.**

## Goal

State ownership in every first-party source file and give the repository a licence. Others may reuse it non-commercially if they credit the author; commercial use needs permission.

## Scope

- In: `LICENSE.md` at the repo root (CC BY-NC 4.0, text below).
- In: one copyright line at the top of every tracked first-party source file of the kinds listed under Design.
- In: a `## License` section in `README.md` (two lines, text below).
- Out: `third_party/**`, `generated/**`, `.claude/**`, `guidance/**`, `docs/**`, every `*.md`, `*.json`, `*.csv`, `*.cfg`, `*.txt`, `*.html`, binaries (`png spv jpg webp` and similar), `MODULE.bazel.lock`, files with no comment syntax.
- Out: a check script or hook that enforces the line on new files (follow-up below).
- Out: any other edit. No reformatting, no tidy fixes, no reordered includes.

## Current state

- No `LICENSE*` file at the root, and no first-party file has a copyright line (checked with `ls LICENSE*` and `grep -rl copyright` over the tracked sources: the only hits are under `generated/probe/` and `third_party/`).
- First-party C++ files begin with `#pragma once` (headers) or an `#include` (sources). There is no `/// \file` block.
- The pre-commit hook (`tools/format_and_tidy.sh`) runs clang-format and `clang-tidy --fix` on staged `*.cpp *.hpp *.cc *.h` files and stages the result again.
- `scripts/check_docs_refs.py` has no rule about authors or copyright (`grep -niE 'attrib|author|copyright'` finds nothing). The line passes the merge gate.
- The kernel hash and the snapshot version hash state, not source text. Changing comments leaves both alone.

## Design

The exact line (one space after each comment marker):

| Files | Line |
|---|---|
| `*.cc *.hpp *.cpp *.h *.frag *.vert *.comp *.glsl` | `/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.` |
| `*.js *.ts` | `// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.` |
| `*.sh *.py *.bazel *.bzl` `BUILD` `.bazelrc` `*.ps1` `play` `run_map_editor` and other tracked extension-less shell scripts | `# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.` |
| `*.bat` | `REM Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.` |

The backticks around `tumi` are literal characters in the file.

Placement:
- The line goes on line 1, followed by one empty line, then the file's existing content unchanged.
- Exception: if line 1 is a shebang (`#!`), the copyright line goes on line 2. The same applies to a Python encoding line, or to `#Requires` in `.ps1`. The copyright line goes after these, followed by one empty line.
- A file that already contains the exact line is skipped, so the run is idempotent.
- GLSL: `///` is a valid `//` comment. If a shader's first line is `#version`, it must stay the first line, so the copyright line goes on line 2.

Method: a throwaway script outside the repo (in `$TMPDIR`) walks `git ls-files` and applies the table. Do not commit the script.

`LICENSE.md` content. Write it verbatim:

```markdown
# License

Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved, except as granted below.

The contents of this repository that are not under `third_party/` are licensed under the
**Creative Commons Attribution-NonCommercial 4.0 International License (CC BY-NC 4.0)**.

You may copy, redistribute, remix, transform and build upon this work for **non-commercial** purposes,
provided you give appropriate credit: name "Benjamin `tumi` Heinrich" as the author, link to this
repository or to the license, and indicate if you made changes.

Commercial use requires prior written permission from the author.

Full legal text: https://creativecommons.org/licenses/by-nc/4.0/legalcode

Files under `third_party/` keep their own licenses, found in their directories.
```

`README.md`: append at the end:

```markdown
## License

CC BY-NC 4.0 (non-commercial reuse with credit); see [LICENSE.md](LICENSE.md). `third_party/` keeps its own licenses.
```

### Public API sketch

None. No declarations change.

### Blast radius

Every first-party target is rebuilt, because comment changes invalidate every action. There are about 2,070 C++/GLSL files and about 330 script and BUILD files, all comment-only edits, in 1 logical change. Expect about 20 coder turns. The file count exceeds the usual limit, but the change is mechanical and has no semantics, so it is not split. The scheduling rule above contains the cost instead.

### Derived data

None. The kernel hash, the snapshot version, maps, layouts and hold tables are untouched. Baked map files are `.json` or generated, which is out of scope.

## Acceptance criteria

- `LICENSE.md` exists at the root with the text above, verbatim.
- `README.md` ends with the `## License` section above.
- For every tracked file in the In set, `grep -c` finds the table's line exactly once, on line 1, or on line 2 after a shebang, encoding, `#Requires` or `#version` line.
- `git diff --stat main...` shows each changed file (except `LICENSE.md` and `README.md`) with only 1 or 2 insertions and 0 deletions: `git diff main... --numstat | awk '$2!=0'` lists nothing.
- No file under `third_party/`, `generated/`, `.claude/`, `guidance/` or `docs/` changed.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` all pass.
- `./play --help`, or any script run through its shebang, still works. The shebang stays on line 1.

## Test contract

No tests. Nothing behavioural changes, so the tester has nothing to add. Existing tests must stay green. Do not write a test that greps for the copyright line. Enforcing the line is a follow-up.

## Playtest steps

None.

## Sequencing

1. Add `LICENSE.md` and the `README.md` section, then commit.
2. Run the throwaway script over the In set. Check with `git diff --numstat | awk '$2!=0'`, which must list nothing. Spot-check a header, a `.cc` file, a shader with `#version`, a shell script with a shebang and a `BUILD.bazel`.
3. Run `bazel build //...` and `tools/run_tests.sh`.
4. Commit in batches by top-level directory (`src`, `unbound`, `tools`, `tests`, `maps`, `scripts`, then the root files) so each pre-commit hook run stays bounded. The hook's `clang-tidy --fix` may change more than the inserted line. If a batch's staged diff shows any deletion (`git diff --cached --numstat | awk '$2!=0'`), restore those files to their step-2 content and commit them with `--no-verify`. This is the only permitted use of `--no-verify`, and the commit message must say so.
5. Run the four merge-gate checks.

This step cannot run in parallel with any other plan.

## Out of scope / follow-ups

- A check in `scripts/` (and the merge gate) that every new first-party source file carries the line, plus a note in `docs/GUIDELINES.md`.
- The year stays 2026. There is no yearly bump rule.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` (none).
- [x] Every number has a source.
- [x] Current-state claims cited from code read for this plan.
- [x] No geometric premises; derived data listed (none).
- [x] No playtest or issue IDs; no "with tests".
- [x] No new dependency edge.
- [x] Blast radius filled in; oversize justified as mechanical and scheduled alone.
- [x] Simulation invariants unaffected.
- [x] Acceptance criteria cover every In line.
