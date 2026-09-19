# Unattended run from 2026-09-19: polishing-and-overcharge series, one sub-agent at a time

Developer instruction: run the twelve plans in their sequence numbers, at most one agent at a time, unattended; this report is the only thing read at the end. Nothing is pushed, no history rewritten.

## Per plan (end result)

1. **rail-beam-visibility** `dcd00ad`, 178/178 on main. The beam holds 1.3 s and fades over 0.2 s in both backends (`beamTrailAlpha`), `isBeamProjectile` is the single kind list, the remote reconstructor lingers a finished slug 200 ms and ignores a same-batch despawn. Tester added 3 commits (10 tests, one smoke over the loopback link), no defects. Reviewer: mergeable, nits only. Art critic: round 1 blocked on byte-identical frames; the cause was the checked-in scene never capturing the fire tick (viewer renders only at `--at` times, the slug lives one tick), not the plan's code. One fix round (scene scripts only, `6e34d7c`), then mergeable: hold identical 200-1450 ms, measured alpha 0.50 at 1600 ms, gone at 1750 ms. Leftovers in ISSUES "Rail-beam-visibility leftovers"; PLAYTEST §CG 494-497 (remote shooter, 2D view and real terrain have no picture).
2. **rail-idle-and-crosshair** `bf75a48`, 178/178 on main. `idleArmWeaponTopZ` caps the idle arm railgun at the held pose's top (pitch-invariant), the idle hand is lowered in z and re-solved, the railgun gets a ring-and-dot crosshair group. Tester: 6 tests, no defects. Reviewer: mergeable, nits. Art critic: mergeable after a second picture batch, no fix round; the crosshair ring is good, the centre dot rasterises as a dash. Leftovers in ISSUES "Rail-idle-and-crosshair leftovers"; PLAYTEST §CH 498-502.
3. **chaingun-tracer** `89c1d98`, 179/179 on main. `buildTracerCones` plus a frustum overload of `addTranslucentOrientedCone`; chaingun rounds, shotgun pellets and turret rounds draw tapered cones, other kinds unchanged. The entity vertex shader gained a `radius_range` uniform (the plan allowed it if unavoidable; the reviewer confirmed it is, that it is a no-op elsewhere and that the layout matches; a disc shot is byte-identical branch vs. main). Tester: 13 tests, no defects; the GPU overload is unreachable headless. Reviewer and art critic: mergeable, no fix round. The critic's main point: geometrically right, but at 15 m the 8 mm cone is a dotted 1 px hairline, so the plan's goal is not yet reached on screen. Leftovers in ISSUES "Chaingun-tracer leftovers"; PLAYTEST §CI 503-505.

## Decisions taken without the developer

- D1. The twelve untracked plan files were committed on main (`8e8ac4c`) so worktree branches carry them. The uncommitted `docs/backlog/*` files are disjoint from every plan and were left untouched; merges proceed beside them.
- D2. Plan 1: the critic's round-1 findings about an opaque, 1 m long beam were not sent to the coder; the shape it judged is there before the shot, so it is not the beam. The critic withdrew them in round 2.
- D3. Plan 2: `border=` instead of the plan's `thickness=` for the crosshair circles (the grammar requires it); only `armPose` applies the idle drop (the box follows the hand); both accepted by the reviewer.
- D4. **Plan 2 merged with the idle tip above the helmet** (0.1 m light to 0.38 m heavy): the plan's Design and acceptance criteria define the cap that way, its playtest text and two scene scripts say "never above the helmet". Code follows the criteria; the choice is the developer's (ISSUES (a), PLAYTEST 498).
- D5. Plan 3: the critic's should-fix "screen-space minimum thickness and contrast" was filed, not sent to the coder; the plan fixes the radius source and calls the look a playtest, so it is outside the plan. **The old ISSUES entry "Chaingun tracer look" therefore stays open.**

## Open points

- `scripts/check_structural_deps.sh` is still red on `render:visuals_test -> physics:sim` (known since `749e9a2`, see ISSUES "Debt critic"); plan 1's acceptance list names the check, the edge predates the plan.
- The scene viewer cannot load `rolling_hills` when run from a worktree's `bazel-bin` from the repo root, and `jet` does not lift the agent in it; both filed under the plan 1 leftovers.
- The removed worktrees' directories under `.claude/worktrees/` cannot be deleted from inside the sandbox ("Device or resource busy"), and `git worktree prune` cannot lock `.git/config`; branches are deleted. Needs one `git worktree prune` and an `rm -rf` of the stale directories outside the sandbox.
