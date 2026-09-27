# 2026-09-27 architecture extraction series (PLAN-extract-0 .. 6), attended

Next: D4, O1

Order (serial, from the plans' own sequencing): extract-0 game package + kernel-identity hash -> 1 weapon tables to common -> 2 arm/shock/shield to game -> 3 loadout to game -> 4 flag/deployable rules to game -> 5 pose package -> 6 weapon pose split. Pure moves: no art critic; the kernel-identity hash from extract-0 guards the simulation, and for the pose moves (5, 6) I diff scene-viewer pictures of main against the branch.

## Decisions (D)

- D1: extract-0 also clears `scripts/check_structural_deps.sh` assertion 5 (`render:visuals_test -> physics:sim`, red since `749e9a2`, ISSUES) by moving or restructuring that test, not by exempting tests; otherwise the plan's own assertion 7 runs nowhere and every later extract step reports red.
- D2: extract-0's kernel-identity scenario is widened before merge (flags on the map, a mine, melee, asserted agent-on-agent hits; scripts keyed by agent identity), because the plan's scenario ran on a flagless map and never placed a mine, so extract-2 and extract-4 would have been unguarded, and after merge no extraction plan may edit the hash.
- D3: extract-0 round 2 (reviewer said mergeable as is): one more hash re-take adding a team-2 flag stand so a capture runs, because capture reads the flag rules extract-4 moves and the scenario can only change before extract-1; plus assertion-only coverage (flag flying/dropped/return, shock landed, mine triggered).

## Open points (O)

## Plans

## Points of attention
