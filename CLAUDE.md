# unbound

C++20, Bazel (bzlmod), clang-21, SDL3 + Dear ImGui.
A 2D/3D prototype of a jetpack shooter with a deterministic fixed-point simulation and server-authoritative netcode.
Run everything from the repo root.

```sh
bazel build //...          # both binaries, all maps
tools/run_tests.sh         # the safety net: bazel test //... (248 targets), then //:smoke
python3 scripts/unused_deps.py --check   # unused first-party deps (part of the merge gate)
./play                     # client; --host / --connect IP / --serve / --configure
```

Lint and format run in the pre-commit hook (`tools/format_and_tidy.sh`); do not run clang-format or clang-tidy by hand.
Never `git push` on main.

## Where things are written down

| Read this | When |
|---|---|
| `docs/MAP.md` | First. One screen per module: purpose, key headers, allowed dependency direction. |
| `docs/GUIDELINES.md` | Before writing or reviewing any code. The coding contract and simulation invariants. |
| `docs/TARGET.md` | To know the end state. Human-owned; changes only on the developer's word. |
| `docs/STATUS.md` | Per section, when a plan or finding points at it. Long; do not read it whole. |
| `docs/ISSUES.md` | Open defects and small TODOs, by theme. |
| `docs/PLAYTEST.md` | What a human still has to confirm, with exact steps. |
| `docs/KEYS.md` | Every key the game reads. |
| `docs/backlog/` | Human-owned rough drafts waiting for a plan. Agents never write here. |
| `docs/plans/PLAN-*.md` | Refined, implementable plans. `PLAN-TEMPLATE.md` is the shape. |
| `docs/ORCHESTRATION.md` | How the agent loop is run and who owns which file. |
| `csvs/` | The game-design source of truth. Human-owned. |

## The agent loop

Seven roles, defined in `.claude/agents/`:
* `planner` (with the developer, drafts to plans),
* `orchestrator` (runs the loop as the main session, owns the docs),
* `coder` (implements a plan in its own worktree),
* `tester` (tests from public headers only),
* `reviewer` (code findings only, never edits),
* `art-critic` (judges screenshots after the reviewer),
* `debt-critic` (periodic audit of overdue work, implicit decisions and findings that should become a backlog item).

Every role runs on Opus 5.5 at a per-role effort.
Two higher-effort stand-ins, `coder_high` (medium) and `reviewer_high` (high), run only when a plan asks for them or as the tie-breaker after two review rounds reach an impasse.
Start a session with `claude --agent orchestrator` or `claude --agent planner`.
Details in `docs/ORCHESTRATION.md`.
