# Run log 2026-09-28: PLAN-server-commands and PLAN-trajectory-preview (parallel)

Next: D5, O2

Plans committed to main as `56c2365` (only the two plan files; the developer's other uncommitted changes on main left untouched). Two `coder`s in parallel worktrees; server-commands merges first (the plans' own order), trajectory-preview merges main in afterwards.

## Decisions (D)

- D1. Both plans run in parallel, although they share `app/main.cpp` and `app/session.hpp` (different blocks); server-commands first as both plans say, the second branch takes main by `git merge`, never rebase.
- D2. server-commands: the bot roster keeps each bot's requested team and re-resolves it on every rebuild, instead of the plan's overwrite-on-`/mode` (which lost the team through a teamless mode, reviewer D4).
- D3. server-commands: `GameServer::resetWorld` taking each rebuilt agent's own `team_id` (coder's open question) accepted on the reviewer's argument (bot ids are kept across rebuilds, a separate entry point would duplicate `resetWorld`); needs a direct test.
- D4. server-commands merged while `main` still held two untracked plan drafts of the developer's parallel planner session (`PLAN-held-weapon-poses.md`, `PLAN-weapon-carrier-arms.md`); the developer had committed everything else, the merge touches neither path, and waiting would block until the planner finishes.

## Open points for the developer (O)

- O1. Approve the second wire change of PLAN-server-commands: `MatchStateData::mode_changes` (u32), the only client signal for `/mode <current mode>` (the plan budgeted one small wire change; reviewer: smallest correct fix). ISSUES "Server-commands leftovers" (a). Developer 2026-09-28: non-blocking, to be revisited in the coming wire-signal review. Note for that review: the new-generation Welcome alone cannot replace the counter, since `/map` and `/restart` send the same Welcome and must keep teams; the Welcome would have to carry the mode (or a "teams reset" flag), or `resetTeamsForNewMode` would have to send a forced `k_team_assigned` to spectators (the plan had ruled that out).

## Plans

### PLAN-server-commands
All six commands run in local play, listen host and dedicated server; the bot roster survives `/map`, `/restart` and `/mode`; clients adopt a same-map Welcome. One fix round (forced-spectate cameras, `/mode` on the current mode, the bot cap across one poll, bot teams through a teamless mode, a `resetWorld` team-0 record); no art critic (nothing new is drawn).

MERGED `cf7e1cc`, `bazel test //...` 231/231.

Write-back (`5ae5ca7`):
- touched: STATUS "What works today" / chat commands entry
- touched: ISSUES new "Server-commands leftovers"; closed "Chat-command leftovers" (e) (mode half) and "Client-actions leftovers" (a)
- touched: PLAYTEST §EG 722–728
- unchanged: KEYS (no new binding)
- touched: MAP `### server` (`server_command`, `bot_roster`); no header moved or deleted
- touched: plan file deleted
- touched: worktree and branch removed
- unchanged: journals (none in `.handover/`)

### PLAN-trajectory-preview
C shows the ego's next 2 s as a translucent capsule tube from the real `step()`; V shines a local-only laser from the left wrist and draws a hit player's inferred path; the scene viewer gets `--predict`/`--laser`. One fix round (art-critic blocker: the beam broke into dashes at distance; tube disc banding; the frame cache moved out of `main.cpp` into a testable `PreviewOverlayCache`); main merged in cleanly after server-commands; tester was cut off once by the orchestrator's worktree switch and resumed.

MERGED `c70d6c4`, `bazel test //...` 237/237.

Write-back (`788bcf8`):
- touched: STATUS "What works today" (new entry)
- touched: ISSUES new "Trajectory-preview leftovers"; closes none
- touched: PLAYTEST §EH 729–735
- touched: KEYS C and V rows with the toggle settings
- touched: MAP new `### preview`; app `:hold_or_toggle`, `:preview_overlays`; the `render:entity_effects -> render:api` edge
- touched: plan file deleted
- touched: worktree and branch removed
- unchanged: journals (none in `.handover/`)

## Points of attention

- `EnterWorktree` on one worktree revokes write access to the other worktree for agents already running from this session: the trajectory tester was cut off mid-run (one commit, `fcca58a`) when the orchestrator entered the server-commands worktree to spawn its tester. With two plans in flight, stay at the repo root and name the worktree in the brief, or switch only between agent runs. A plain `cd` into a worktree has the same effect on the session. ORCHESTRATION.md's "at most two coders" should say so.
- Both plans' criterion "`scripts/dependency-graph.sh --check` passes" cannot pass on any branch while main carries 11 red render edges; planners should stop writing it as a criterion until `fix-render-dependency-edges` lands, or write "adds no new red edge".
- The art critic's first pass on trajectory-preview caught a real blocker (a broken beam at distance) that no test could see; worth keeping the critic on every visible plan even when the reviewer says "mergeable as is".
- Coders on both plans wrote no tests although the plans' sequencing says "with tests"; the role split (tests are the tester's) wins, but plans should stop saying "with tests" in coder steps.
