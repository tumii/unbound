# Run log: rubber series (2026-10-25)

Next: D5, O5

Plans: `PLAN-rubber-patch-sim.md`, then `PLAN-rubber-patch-render.md` (requires the first).

## Decisions taken without the developer

- D1: Deleted the superseded `PLAN-rubber-payload-loadout.md` (planning artifact, marked "Superseded: folded into PLAN-rubber-patch-sim.md") and committed the two ready plans to `main` before the first coder.
- D2: The rubber readout's "Blast 0 hp, knockback 0 N·s, splash 2.0 m" line (art critic should-fix; the plan does not cover the generic blast line) went into the loadout-text cluster as item (h) of issue 26-09-20-08 instead of a fix round.
- D3: The tester's unrelated observation of a ~483 m/s upward velocity on an impact round's burst tick (reviewer: likely self-push, not reproduced) is filed as issue 26-10-25-04 rather than investigated now.
- D4: The render coder's rim fix differs from the plan's shader text: the rim band is full payload pink in every phase (emissive only when on) and at least 2 px wide on screen (`k_rubber_rim_min_px` 2.0 in both shaders, not in the plan's numbers table). Taken because acceptance 2 asks for a pink rim in off-phases and the 150 mm rim broke into dashes at ~20 m.

## Open points for the developer

- O1: Taste items from the art critic on rubber: the burst flash is smaller than the 2 m patch it leaves; rubber pink equals the grapple line's pink; a player colour override for enemy projectiles would hide the difference between a harmless rubber burst and a lethal one (true of every payload today).
- O2: Untested beyond the predicate: a rubber burst in a mine chain reaction, and a slab underside or a thin wall's far side driven through `stepWorld` (plan acceptance 6). Reviewer rated both nits.
- O3: Taste items on the drawn patch (art critic), for P-REN-31: fill is candy pink on light surfaces and mauve on grass; the steady rim clips toward lilac/white; overlapping patches show inner rings and a darker pink; the 1/8 blinks are barely brighter than the border; patch colour ignores a player's colour override (a colour-handling backlog line, if wanted).
- O4: A stale, empty, read-only `.git/config.lock` dated 2026-10-24 23:49 makes every git config write fail (branch deletion left no config behind, so no harm yet). Not created by this run; delete it when nothing git is running.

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

### PLAN-rubber-patch-render
The patch is painted by the terrain and structure shaders exactly where the simulation bounces, with a rim that stays steady 2 s and then blinks 2/4/8 times per second at falling brightness, plus a slice circle in 2D. One fix round: two dependency-rule edges were missing (the coder's first report misread the gate as passing), and the art critic's two rim findings (dashes at range, no border in off-phases) were fixed and confirmed on reshoots.
MERGED fb506d7, 465 tests + 2 smoke.
- touched: STATUS (rubber bullet now says how it is drawn; scene viewer `--rubber-patch`; trimmed to stay under the cap)
- unchanged: issues (nothing deferred; the viewer camera notes match open issues 26-09-03-15 and 26-09-13-00)
- touched: PLAYTEST (P-REN-31..33, P-REP-15; the "not drawn yet" note dropped from P-WPN-39)
- unchanged: KEYS (no binding)
- touched: MAP (`render/rubber_patch_visual.hpp`)
- touched: plan file deleted; worktree and branch removed; no journals

## Points of attention

- Moving the orchestrator's shell into `generated/` moved the session's sandbox root and killed every subagent's Bazel server ("Socket closed"); keep the shell at the repo root and write under `generated/` with absolute paths.
- The first tester pass left a third of the plan's test contract unwritten (net, replay, late round, mine smokes) without being asked; a second pass was needed.
- Coders report a gate as passing from the tail of its output; the dependency gate failed on both plans. The reviewer catches it, but a coder brief could ask for the gate's exit code.
- The scene viewer's `--camera-at`/`--look-at` are read in `--camera-frame` (agent-relative by default); the orchestrator's world-coordinate free shots missed their targets. Brief the critic and myself on the frame before free-camera batches.
- Running the art critic right after the reviewer, before the fix round, saved a round: its findings rode with the reviewer's gate fix.
