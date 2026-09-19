# Unattended run from 2026-09-19: polishing-and-overcharge series, one sub-agent at a time

Developer instruction: run the twelve plans in their sequence numbers, at most one agent at a time, unattended; this report is the only thing read at the end. Nothing is pushed, no history rewritten.

## Per plan (end result)

1. **rail-beam-visibility** `dcd00ad`, 178/178 on main. The beam holds 1.3 s and fades over 0.2 s in both backends (`beamTrailAlpha`), `isBeamProjectile` is the single kind list, the remote reconstructor lingers a finished slug 200 ms and ignores a same-batch despawn. Tester added 3 commits (10 tests, one smoke over the loopback link), no defects. Reviewer: mergeable, nits only. Art critic: round 1 blocked on byte-identical frames; the cause was the checked-in scene never capturing the fire tick (viewer renders only at `--at` times, the slug lives one tick), not the plan's code. One fix round (scene scripts only, `6e34d7c`), then mergeable: hold identical 200-1450 ms, measured alpha 0.50 at 1600 ms, gone at 1750 ms. Leftovers in ISSUES "Rail-beam-visibility leftovers"; PLAYTEST §CG 494-497 (remote shooter, 2D view and real terrain have no picture).

## Decisions taken without the developer

- D1. The twelve untracked plan files were committed on main (`8e8ac4c`) so worktree branches carry them. The uncommitted `docs/backlog/*` files are disjoint from every plan and were left untouched; merges proceed beside them.
- D2. Plan 1: the critic's round-1 findings about an opaque, 1 m long beam were not sent to the coder; the shape it judged is there before the shot, so it is not the beam. The critic withdrew them in round 2.

## Open points

- `scripts/check_structural_deps.sh` is still red on `render:visuals_test -> physics:sim` (known since `749e9a2`, see ISSUES "Debt critic"); plan 1's acceptance list names the check, the edge predates the plan.
- The scene viewer cannot load `rolling_hills` when run from a worktree's `bazel-bin` from the repo root, and `jet` does not lift the agent in it; both filed under the plan 1 leftovers.
