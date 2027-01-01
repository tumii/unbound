# unbound

C++20, Bazel (bzlmod), clang-21, SDL3 + Dear ImGui.
A 2D/3D prototype of a jetpack shooter with a deterministic fixed-point simulation and server-authoritative netcode.
Run everything from the repo root.
Code comments and knowledge docs describe the project as it is, never its history (no plan names, dates, hashes, attributions); git holds history.

```sh
bazel build //...          # both binaries, all maps
bazel test --config=quiet //...   # the unit stage, cached: the check for every plan and fix
tools/run_tests.sh         # unit stage, then //:smoke: only at the end of a series or before a push
python3 scripts/unused_deps.py --check   # unused first-party deps (part of the merge gate)
scripts/dependency-graph.sh --check      # every first-party edge allowed by scripts/dependency_rules.txt (part of the merge gate)
python3 scripts/check_docs_refs.py --check   # no history in code or knowledge docs (part of the merge gate); --orphans lists issues no code links to
tools/merge_gate.sh --config=quiet       # run_tests.sh and the three checks in one run, one PASS/FAIL line each: end of a series or before a push
./play                     # client; --host / --connect IP / --serve / --configure
```

Lint and format run in the pre-commit hook (`tools/format_and_tidy.sh`); do not run clang-format or clang-tidy by hand.
Never `git push` on main.
A runway's series runs on its own branch `feature/<slug>` (worktree `.claude/worktrees/<slug>`; the runway and its plans live on that branch), defers the smoke stage to the branch end (`.smoke-deferred`) and runs it there in the cloud (`.github/workflows/gate.yml`): `docs/ORCHESTRATION.md`, "Feature branches".

## Where things are written down

| Read this | When |
|---|---|
| `docs/MAP.md` | First. One screen per module: purpose, key headers, allowed dependency direction. |
| `docs/STATUS.md` | Read second, whole; under 30 KB; current state only. An index: each feature area names its detail file. |
| `docs/status/<area>.md` | Before touching an area: its full current state. Open only the areas you touch. |
| `docs/GUIDELINES.md` | Before writing or reviewing any code. The coding contract and simulation invariants. |
| `docs/TARGET.md` | To know the end state. Human-owned; changes only on the developer's word. |
| `docs/background/` | Setting, suits and factions (`world`, `suit`, `core`, `deep`, `merc`): the art and story source of truth. Each `## Summary` is quoted verbatim by the info page. Human-owned. |
| `docs/issues/` | One file per open defect or TODO. `ls` it, `grep -l` by area or path, `grep -rn 'ISSUE <id>'` for the code locus. Never read all. |
| `docs/PLAYTEST.md` | What a human still has to confirm, as steps `P-<AREA>-<NN>`. |
| `docs/KEYS.md` | Every key the game reads. |
| `docs/backlog/` | Human-owned rough drafts waiting for a plan. Agents never write here. |
| `docs/plans/PLAN-*.md` | Refined, implementable plans. `PLAN-TEMPLATE.md` is the shape; a runway (`PLAN-RUNWAY-*.md`, shape `PLAN-RUNWAY-TEMPLATE.md`) is a series on a feature branch, read on that branch. |
| `docs/ORCHESTRATION.md` | How the agent loop is run and who owns which file. |
| `guidance/` | The game-design source of truth (CSVs). Human-owned. `deviation-*.md`: accepted deviations of the game from a CSV row. `under-playtest-*.md`: changes parked for playtesting, not finally decided. |

Issue files: `docs/issues/<sev>-<YY-MM-DD>-<NN>-<slug>.md`, sev crit|high|low|nit; the ID `<YY-MM-DD>-<NN>` omits the severity.
Code links an issue with `/// \todo ISSUE <id> <title>` (Doxygen), `// ISSUE <id> ...` or `# ISSUE <id> ...`; closing an issue deletes the file and every link.
Format and rubric in `docs/ORCHESTRATION.md`.

## The agent loop

Eight roles (plus the low and high coder/reviewer variants and the `art-coder-ultra`/`art-critic-ultra` pair), defined in `.claude/agents/`:
* `planner` (with the developer, drafts to plans),
* `prober` (runs the planner's throwaway measurement in a worktree, never commits),
* `orchestrator` (runs the loop as the main session, owns the docs),
* `coder` (implements a plan in its own worktree),
* `tester` (tests from public headers only),
* `reviewer` (code findings only, never edits),
* `art-critic` (judges screenshots after the reviewer),
* `debt-critic` (periodic audit of overdue work, implicit decisions and findings that should become a backlog item).

Every role runs on Opus 5.6 at a per-role effort, except `coder_low` and `prober` (Sonnet 5.6) and `art-coder-ultra` and `art-critic-ultra` (Fable 5.2).
A plan's `Pair:` line swaps coder and reviewer for a variant: `low` runs `coder_low` and `reviewer_low` (low effort) on small, fully specified plans; `high` runs `coder_high` (medium) and `reviewer_high` (high), which are also the tie-breaker after two review rounds reach an impasse; `art-ultra` runs `art-coder-ultra` (medium) and `art-critic-ultra` (high) on plans judged by how they look, with the normal reviewer.
The variants share their rules through the preloaded skills `.claude/skills/coder-contract/` and `.claude/skills/reviewer-contract/`.
Start a session with `claude --agent orchestrator` or `claude --agent planner`.
Details in `docs/ORCHESTRATION.md`.
