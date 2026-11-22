# Run log: overview lighting and classic map imports

Next: D2, O4

## Decisions

- D1: PLAN-far-view-clear's fog weight promised "strictly between 0 and 1 inside the open interval", which float cannot keep 1 mm from either end. Kept the implementation, weakened the promise to "from 1 m inside either end" and re-pinned the test at ±1 m (plan test contract changed accordingly).

## Open points

- O1: `.claude/agents/orchestrator.md` line 69 still says to ask for scene-viewer permission in unattended runs, though `.claude/settings.local.json` already allows and excludes `bazel-bin/tools/scene_viewer/scene_viewer *` from the sandbox; a fresh orchestrator would stop and ask needlessly.
- O2: `docs/ORCHESTRATION.md` line 117 has dropped words ("builds `//tools/scene_viewer` in the, ... hands over one of PNGs ... switches the HUD or a on").

- O3: Issue 26-11-22-20 (Decide): with the fog gone, high free and top views show the full terrain grid and height lines, which map select hides; keep them or fade them with height?

## Plans

### PLAN-far-view-clear (lane A)

Distance fog is now weighted by camera height (full to 100 m above the highest terrain, none from 300 m), map select draws no skybox or stars, and the field ring is a steady 2 px at the fit zoom; issues 14 to 16 closed. One fix round (fog-weight header wording plus two nits); reviewer and art critic mergeable; the actual death zoom and spectator top view are unphotographed and sit in P-REN-122.
MERGED 3bede3b, 804 unit + 2 smoke tests green.
Checklist: STATUS unchanged (summary still holds); status/presentation.md touched (scene light bullet); issues touched (17-20 filed, 26-11-01-01 evidence added; no link dangles); PLAYTEST touched (P-REN-122, P-REN-121 notes); KEYS unchanged (no bindings); MAP touched (`distance_fog`); plan deleted; worktree and branch removed; no journals.
Runs: coder 47 calls / 5.8 min + fix 6 calls / 1.3 min; tester 21 / 2.7 min + 4 / 0.6 min; reviewer 24 / 2.7 min; art critic 32 / 2.9 min; 15 files changed.

## Points of attention

- The scene viewer ran outside the sandbox without a prompt (permission in settings.local.json); 12 shots in two batches.
- A `cd` into `docs/issues` left an empty `docs/issues/.claude/.cc-writes` (harness debris) that failed `check_docs_refs`; stay at the repo root. The untracked `.claude/` and `.mcp.json` under `maps/` and `src/` are the same kind of debris and are left for the developer.
