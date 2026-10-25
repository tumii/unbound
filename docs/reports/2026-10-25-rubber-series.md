# Run log: rubber series (2026-10-25)

Next: D4, O3

Plans: `PLAN-rubber-patch-sim.md`, then `PLAN-rubber-patch-render.md` (requires the first).

## Decisions taken without the developer

- D1: Deleted the superseded `PLAN-rubber-payload-loadout.md` (planning artifact, marked "Superseded: folded into PLAN-rubber-patch-sim.md") and committed the two ready plans to `main` before the first coder.
- D2: The rubber readout's "Blast 0 hp, knockback 0 N·s, splash 2.0 m" line (art critic should-fix; the plan does not cover the generic blast line) went into the loadout-text cluster as item (h) of issue 26-09-20-08 instead of a fix round.
- D3: The tester's unrelated observation of a ~483 m/s upward velocity on an impact round's burst tick (reviewer: likely self-push, not reproduced) is filed as issue 26-10-25-04 rather than investigated now.

## Open points for the developer

- O1: Taste items from the art critic on rubber: the burst flash is smaller than the 2 m patch it leaves; rubber pink equals the grapple line's pink; a player colour override for enemy projectiles would hide the difference between a harmless rubber burst and a lethal one (true of every payload today).
- O2: Untested beyond the predicate: a rubber burst in a mine chain reaction, and a slab underside or a thin wall's far side driven through `stepWorld` (plan acceptance 6). Reviewer rated both nits.

## Plans

### PLAN-rubber-patch-sim
Rubber is a fifth grenade payload on every chassis: a harmless 2 m burst that leaves a 5 s patch on the wire, where agents and bouncing rounds rebound at full speed without landing damage. One fix round (gate fix in the unused-deps allow list, header contracts, two nits); art critic passed the loadout readout and the pink round and flash with no blockers.
MERGED 4df76e0, 464 tests + 2 smoke.
- touched: STATUS (versions, rubber bullet under Weapons; trimmed to stay under the cap)
- touched: issues (26-09-03-20 item b drops rubber and its code link title; 26-09-20-08 item h; new 26-10-25-04 with code link)
- touched: PLAYTEST (P-WPN-39..42, P-NET-12, P-CFG-19)
- unchanged: KEYS (no binding)
- touched: MAP (four new rubber_patch headers in game, state, kinematics, physics:types)
- touched: plan file deleted; worktree and branch removed; no journals

## Points of attention

- Moving the orchestrator's shell into `generated/` moved the session's sandbox root and killed every subagent's Bazel server ("Socket closed"); keep the shell at the repo root and write under `generated/` with absolute paths.
- The first tester pass left a third of the plan's test contract unwritten (net, replay, late round, mine smokes) without being asked; a second pass was needed.
