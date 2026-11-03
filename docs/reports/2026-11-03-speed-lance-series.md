# Run log: speed lance series (2026-11-03)

Next: D2, O1

Plans, in run order: speed-lance-1-wire, speed-lance-2-row, speed-lance-3-rules, speed-lance-4-sim, speed-lance-5-visuals (a draft at the start; finished by the planner after plan 4 lands).

## Decisions taken without the developer

- D1: The five plans were committed to `main` before the run, and they run strictly in order: plan 3 needs plan 2's enumerator, and plans 1 and 2 both bump the snapshot version.

## Open points for the developer

## Plans

### speed-lance-1-wire

`PlayerControls::melee_held` (melee key level) and `AgentMelee::deployed` are on the wire, snapshot format 73; nothing reads them. One review round, mergeable with nits only; the kernel identity hash re-pin was outside the plan's file list but required by the layout change.
MERGED 87a69c4, 533 tests + 2 smoke.
Checklist: STATUS touched (format version, identity hash, melee bullet); issues unchanged (no leftovers; the `melee_held` latch gap goes to plan 4's brief); PLAYTEST unchanged (nothing visible); KEYS unchanged (no new binding); MAP unchanged (four headers modified, none added or moved); plan deleted; worktree and branch removed; no journals.
