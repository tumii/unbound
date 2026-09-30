# Run log 2026-09-30: the body series (14 plans)

Next: D3, O1

Started on the developer's word ("15 ready plans just landed, go orchestrate"), plans on main at `109ccd1`. 14 plans carry `Status: ready`; PLAN-deep-heavy-shell is `draft` and is not part of the run. Order from the plans' own "start only after" lines:

1. PLAN-animation-split
2. PLAN-skeleton-joint-tree, in parallel PLAN-steep-aim-standoff (High pair) if the file sets are disjoint
3. PLAN-human-proportions (High pair)
4. PLAN-human-hands (High pair)
5. PLAN-robot-grippers
6. PLAN-movable-rig (High pair)
7. PLAN-body-motion (High pair; needs movable-rig and steep-aim-standoff)
8. PLAN-death-debris, in parallel PLAN-stride-and-surface-lean if the file sets are disjoint
9. PLAN-suit-mesh-pipeline (High pair)
10. PLAN-limb-hinge-roll, in parallel PLAN-suit-shading (High pair) if the file sets are disjoint
11. PLAN-deep-plates

## Decisions (D)

- D1. Plan choice (orchestrator): "go orchestrate" is read as the go for the whole series in dependency order, since only PLAN-animation-split is eligible at the start and every other plan names its predecessor.
- D2. animation-split (orchestrator): merged with acceptance criterion 10 unmet, because `dependency-graph.sh --check` fails on main's 11 known render edges and the branch adds none (reviewer confirmed); the same holds for every later plan of the series and is not recorded again.

## Open points (O)

(none yet)

## Plans

### PLAN-animation-split

`src/unbound/pose` is now `src/unbound/animation` with the same 28 target names; `muzzleIndexForShot` and `isDiscLikeProjectile` live in `//unbound/modelling`. No path or name deviates from the plan; no fix round, reviewer nits and both rejected contract gaps are in ISSUES "Animation-split leftovers".

MERGED `693a301`, 280 tests + smoke green on main.

- STATUS: touched: the `sub_tick.hpp` path in the dev-time-scale entry
- ISSUES: touched: new "Animation-split leftovers"; closed "`isDiscLikeProjectile` compares `k_disc` twice"
- PLAYTEST: touched: §FU step 935
- KEYS: unchanged: no binding
- MAP: touched: "animation" section (was "pose"), modelling paragraph, physics `weapon_pose.hpp` entry, diagram line
- graphs: touched: `docs/graphs/packages.{dot,svg}` regenerated
- plan file: deleted
- worktree and branch: removed
- journals: unchanged: none written

## Points of attention

(filled at the close)
