Next: D8, O2

# Small changes series

Plans: `PLAN-small-1` .. `PLAN-small-5` (ready). `PLAN-small-6` and `PLAN-small-7` are drafts with pending probes and are not run.

## Decisions

- D1: Order and lanes: small-1 and small-5 run in parallel (disjoint files); small-2, small-3, small-4 follow one at a time after small-1 (small-3 builds on small-1's rename and shares config files with small-2; small-4 needs small-3's predicate).
- D2: The leftover probe worktree `worktree-agent-a64e02b4157daf43d` (damage-model part 4 probe, "not for merge") is left in place for the developer.
- D3: small-5 runs without an art critic: the scene viewer renders a local world and cannot show a joined client's reconstructed rounds, and the renderer is unchanged; the beam geometry is pinned by the plan's smoke test and the visual check is P-NET-37.

- D4: small-1 skipped the tester rerun after its header-only round: the added line ("arena" names no mode) was already pinned by the tester's `ModeNameTest.TheTeamlessKillModeIsFfaAndArenaNamesNoMode`.
- D5: small-1 ran without an art critic: its only visible change is the mode token in menus and chat; covered by P-MOD-57.
- D6: The tester's gap "`parseGameConfigDomain` does not say `game_mode` is a server field" is dismissed, not filed: that header leaves field domains to the schema data by design.
- D7: small-2, small-3 and small-4 ran without an art critic: their visible changes are in the browser panel and in combo lists, which the scene viewer cannot show; each has a PLAYTEST step.

## Open points

- O1: `PLAN-small-6` (flag reach head clearance) and `PLAN-small-7` (steady hand roll) are drafts waiting on their probes; they are untracked in `docs/plans/` and need the planner before they can run.

## Plans

### small-5-remote-rail-beam

A remote beam round is now published from the shooter's muzzle at every step, frozen linger and catch-up included; the renderer is unchanged. One header-only round closed a contract gap (a round before its fire tick is published unstepped). Reviewer nits not taken: the smoke case lives in the unit test file.
MERGED 23e1982, 614 unit + 2 smoke.
Checklist: STATUS touched (remote rounds bullet); issues unchanged (none closed or filed); PLAYTEST touched (P-NET-37); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.

### small-1-ffa-rename

The teamless kill mode is `ffa` in `/mode`, `/force mode`, `/vote` and `game_mode`; "arena" names no mode. One header-only round added the plan's `modeKindFromName` line.
MERGED fda0dab, 614 unit + 2 smoke.
Checklist: STATUS touched (match bullet, "(ffa)"); issues touched (26-11-03-20 renamed to ffa, 26-08-04-10 wording); PLAYTEST touched (P-HUD-35, P-MOD-29 reworded, P-MOD-57 added); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.

### small-2-host-tab-and-arm-picker

The host tab picks the map from `GET /maps` (internal maps left out, a hand-set value kept), `server_clamp` is advanced, and the browser arm picker offers the railgun with no "none". No fix round; reviewer nits (route comment column, smoke reads the real maps dir) not taken. The page JavaScript was not run by any agent and no picture exists (browser panel): P-CFG-37.
MERGED 73021e8, 614 unit + 2 smoke.
Checklist: STATUS touched (browser panel bullet); issues touched (26-11-03-03 item (a) closed by the coder, re-linked in `loadout_panel_model.cpp`); PLAYTEST touched (P-CFG-37); KEYS unchanged (no binding); MAP unchanged (no header added or moved; `serve` gained a dep on `world:map_catalog`, allowed by the graph check); plan deleted; worktree and branch removed; journals none.

### small-3-offered-modes-config

Control, roughball and slice wars leave both editors' mode lists (`isOfferedMode`, `EnumField::unlisted`) and still start from a hand-edited config. No fix round; reviewer nits (case-sensitivity pinned, hidden modes named literally in the test) not taken. The `setEnumFieldChoices` row of the test contract was skipped as the plan allows (no seam without mutating the global table). Unphotographed (browser panel and an open combo): P-MOD-58.
MERGED ade0331, 615 unit + 2 smoke.
Checklist: STATUS touched (match bullet, hidden modes); issues unchanged (26-08-04-10 (a) stays: the modes are hidden, not implemented); PLAYTEST touched (P-MOD-58); KEYS unchanged (no binding); MAP touched (`offered_modes` in game, config's dep on game); plan deleted; worktree and branch removed; journals none.

### small-4-offered-modes-chat

`/mode`, `/force mode` and `/vote` list and match only offered modes; `/mode` still names a running hidden mode. No fix round. The slice-wars map fact is no longer observable through chat while slice wars is hidden: filed as nit 26-11-07-01 with a link on the test. Reviewer nits not taken: `/vote <map> ctf` not tested directly, a "matches:" premise unasserted in one test.
MERGED bd23c83, 615 unit + 2 smoke.
Checklist: STATUS touched (chat commands bullet); issues touched (26-11-07-01 filed, linked in `game_host_commands_test.cc`); PLAYTEST touched (P-MOD-59); KEYS touched (`/mode` line); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.

## Points of attention

- Contract gaps that are one Doxygen sentence (small-5, small-1) cost a coder resume plus a tester rerun each; planners could put the exact sentence for every behaviour the test contract names into the API sketch, and coders could treat the sketch's Doxygen as verbatim.
- `coder_low` read "the contract tells coders not to add tests" as also covering the plan's API-sketch Doxygen lines it saw as test-related; the low pair otherwise ran the four small plans cleanly with no functional fix round.
- Orchestrator tooling: running `bazel clean --expunge` must start with an explicit `cd` into the worktree in the same command; a bare call (or `bazel --output_user_root=` with an empty value) hits the main checkout (one expunge of main's output base and one stray output root in the repo root happened this run, both cleaned up).
- `git worktree remove` from inside the removed worktree leaves the shell in a deleted directory; run it from the repo root.
