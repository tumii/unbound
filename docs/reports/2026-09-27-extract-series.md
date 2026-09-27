# 2026-09-27 architecture extraction series (PLAN-extract-0 .. 6), attended

Next: D7, O1

Order (serial, from the plans' own sequencing): extract-0 game package + kernel-identity hash -> 1 weapon tables to common -> 2 arm/shock/shield to game -> 3 loadout to game -> 4 flag/deployable rules to game -> 5 pose package -> 6 weapon pose split. Pure moves: no art critic; the kernel-identity hash from extract-0 guards the simulation, and for the pose moves (5, 6) I diff scene-viewer pictures of main against the branch.

## Decisions (D)

- D1: extract-0 also clears `scripts/check_structural_deps.sh` assertion 5 (`render:visuals_test -> physics:sim`, red since `749e9a2`, ISSUES) by moving or restructuring that test, not by exempting tests; otherwise the plan's own assertion 7 runs nowhere and every later extract step reports red.
- D2: extract-0's kernel-identity scenario is widened before merge (flags on the map, a mine, melee, asserted agent-on-agent hits; scripts keyed by agent identity), because the plan's scenario ran on a flagless map and never placed a mine, so extract-2 and extract-4 would have been unguarded, and after merge no extraction plan may edit the hash.
- D3: extract-0 round 2 (reviewer said mergeable as is): one more hash re-take adding a team-2 flag stand so a capture runs, because capture reads the flag rules extract-4 moves and the scenario can only change before extract-1; plus assertion-only coverage (flag flying/dropped/return, shock landed, mine triggered).
- D4: extract-3 kept the moved `loadout.hpp`'s `namespace detail` as `unbound::detail` (outside `inline namespace game`, against move rule 2 as written, because a nested `game::detail` made `detail::` ambiguous in core headers), and moved `toNanos(NanosecondI64)` verbatim from core to `unbound/common/units.hpp` (not in the plan; the plan's current state missed that `weapon_rating.hpp` used it). Both accepted by the reviewer; extract-4..6 are briefed with the `detail` rule.
- D5: extract-5 kept `FlagPose`/`flagPoseAt` in physics as a new `physics/flag_standing_pose.hpp` (the plan moved `flag_pose.hpp` whole, but the sim's `flag_hit_volume.cpp` reads `flagPoseAt`, and physics may not depend on pose); the tester moved the four `flagPoseAt` tests next to it. Accepted by the reviewer.
- D6: extract-6 kept `slotSwitchProgress`, `k_slot_switch_ticks` and `meleeSwingDirection` in physics because physics sim tests call them (the plan's rule counted only non-test sim sources; moving would have meant a physics -> pose test edge or moving sim-behaviour tests), and `k_arm_throw_return_ns` next to `k_arm_throw_swing_ns` (shared Doxygen and `static_assert`). The weapon parts tables also stayed, by the rule itself: the sim's `muzzlePoint` reads the chaingun ring radius from them (the plan's expected list and its step-1 premise were wrong). Accepted by the reviewer.

## Open points (O)

## Plans

### PLAN-extract-0-game-package

`//unbound/game` exists (common only, nothing in `//src`, assertion 7 live), `match_phase` and `bot_name` moved there, a stale physics dep is gone, and a kernel-identity test pins the simulation for the rest of the series. Review widened the scenario twice while the hash could still change (D2 flags, mine, melee, hits; D3 capture), and the long-red structural script was cleared on the way (D1).

MERGED `bc6f5c0`, 216/216 tests; hash `0x13d2a44498e66d6b`; `check_structural_deps.sh` green; depgraph the 11 known render edges. Two fix rounds, counted; reviewer "mergeable as is". No art critic: no visible change.
- STATUS: unchanged: no player-visible capability; MAP and ISSUES carry the structure and the guard.
- ISSUES: touched: new "Extract-0 leftovers"; closes "`check_structural_deps.sh` is red on `main` since `749e9a2`".
- PLAYTEST: unchanged: nothing to confirm by hand.
- KEYS: unchanged: no bindings.
- MAP: touched: package `unbound/game`, dependency lines, `tests/render_sim` (name-status: two headers moved to `unbound/game`, new BUILD packages `unbound/game`, `tests/render_sim`).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-extract-1-weapon-tables-to-common

`slot.hpp`, `weapon_table.hpp`, `melee_table.hpp` and `projectile_properties.hpp` moved verbatim from physics to `//unbound/common:weapon`, three tests with them; `render:hud_layout` no longer depends on physics. The kernel-identity test's `mine_placed` now requires an agent-placed mine (assertion only; a placed mine never arms within the run, so `k_mine_arm_delay_ns` is guarded only through the serialized countdown, which the extract-4 reviewer is told).

MERGED `5334016`, 216/216 tests; hash unchanged; structural check green; depgraph 11. No fix round; reviewer "mergeable as is".
- STATUS: unchanged: no player-visible capability.
- ISSUES: touched: new "Extraction-series comment sweep" (stale path mentions, collected for one sweep after extract-6).
- PLAYTEST: unchanged: nothing to confirm.
- KEYS: unchanged: no bindings.
- MAP: touched: common `weapon/` list, physics `:types` note, audio line, common dependency line (name-status: four headers moved to `unbound/common/weapon`).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-extract-2-arm-shock-shield-to-game

`arm_item.hpp`, the eight arm functions with three arm constants (new `arm.hpp`), `shock.hpp` and the two shield constants (new `shield.hpp`) moved verbatim to `//unbound/game`; `physics/weapon.hpp` keeps only the firing lookup. Review found game includes added only for names in comments (among them `state.hpp` and `world_state.hpp` pulling in the arm rules) and one rules line resting on a comment; round 1 removed them, verified by a comment-stripped symbol grep.

MERGED `f55304e`, 217/217 tests; hash unchanged; structural check green; depgraph 11. One fix round, counted; reviewer "mergeable as is".
- STATUS: unchanged: no player-visible capability.
- ISSUES: touched: "Extraction-series comment sweep" extended.
- PLAYTEST: unchanged: nothing to confirm.
- KEYS: unchanged: no bindings.
- MAP: touched: `unbound/game` entry and its in-edges (name-status: `arm_item.hpp`, `shock.hpp` moved; `arm.hpp`, `shield.hpp` added in `unbound/game`).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-extract-3-loadout-to-game

`k_damage_per_joule` (new `damage.hpp`), `weapon_rating.hpp` and `loadout.hpp` moved verbatim to `//unbound/game`, two tests with them; `app:loadout_screen_row` and `app:shell_panels` no longer depend on physics. Two deviations accepted (D4): the `detail` namespace placement and `toNanos` moving to common.

MERGED `981c558`, 217/217 tests; hash unchanged; structural check green; depgraph 11. No fix round; reviewer "mergeable as is".
- STATUS: unchanged: no player-visible capability.
- ISSUES: touched: "Extraction-series comment sweep" extended (stale paths, dead includes, unused deps).
- PLAYTEST: unchanged: nothing to confirm.
- KEYS: unchanged: no bindings.
- MAP: touched: `unbound/game` entry, game in-edges, `toNanos` in common units (name-status: `loadout.hpp`, `weapon_rating.hpp` moved; `damage.hpp` added in `unbound/game`).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-extract-4-flag-deployable-rules-to-game

The flag's and deployables' definitions and rule constants split off into `//unbound/game:flag` / `:deployable` (physics keeps `FlagState`, `DeployableState` and their functions), and `loadout_stats` moved to game, leaving `physics:types` header-only; `serve:serve`, `serve:config_server_test` and `app:loadout_panel_model` no longer depend on physics. The two constants the guard cannot see (`k_mine_arm_delay_ns`, `k_flag_return_default_ns`) were checked byte-identical by the reviewer. Round 1 moved a test left behind, added a missing direct include and pruned stale `physics:types` deps; the tester added `//unbound/game:deployable_test`, which the plan's contract named but main never had.

MERGED `eb81b93`, 219/219 tests; hash unchanged; structural check green; depgraph 11. One fix round, counted; reviewer "mergeable as is".
- STATUS: unchanged: no player-visible capability.
- ISSUES: touched: "Extraction-series comment sweep" extended.
- PLAYTEST: unchanged: nothing to confirm.
- KEYS: unchanged: no bindings.
- MAP: touched: physics `flag.hpp`/`deployable.hpp`/`loadout_stats` lines, `unbound/game` entry, game in-edges (name-status: `loadout_stats.{hpp,cpp}` moved; `flag.hpp`, `deployable.hpp` added in `unbound/game`).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-extract-5-pose-package

`//src/unbound/pose` exists: the arm IK chain, the arm, held-flag and grapple-rope poses moved there from physics, with their tests; only render depends on it. The standing flag pose stayed in physics as `flag_standing_pose.hpp` (D5). 44 scene-viewer pictures from 17 pose, flag and weapon scenes are byte-identical to main (`/tmp/unbound_sv/pose/`, harness `shoot.sh`).

MERGED `fd525b8`, 220/220 tests; hash unchanged; structural check green; depgraph 11. No fix round; reviewer "mergeable as is"; pixel diff clean instead of an art critic.
- STATUS: unchanged: no player-visible capability.
- ISSUES: touched: "Extraction-series comment sweep" extended.
- PLAYTEST: unchanged: nothing to confirm (pictures identical).
- KEYS: unchanged: no bindings.
- MAP: touched: new `pose` package, physics lines for the moved poses (name-status: `arm_chain.{hpp,cpp}`, `arm_pose.hpp`, `flag_pose.hpp`, `grapple_pose.hpp` moved to `src/unbound/pose`; `flag_standing_pose.hpp` added in physics; new BUILD package `src/unbound/pose`).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-extract-6-weapon-pose-split

The drawn weapon motion and the drawn-only sizes moved to `//src/unbound/pose:weapon` (`weapon_motion.hpp`, `weapon_parts.hpp`) with their tests; physics keeps everything the simulation reads, including the parts tables behind the chaingun muzzle (D6). The same 44 scene-viewer pictures are byte-identical to main; the sim test binary stayed cached through both steps.

MERGED `cf8effd`, 222/222 tests; hash unchanged; structural check green; depgraph 11. No fix round; reviewer "mergeable as is"; pixel diff clean.
- STATUS: unchanged: no player-visible capability.
- ISSUES: touched: comment sweep extended; new "`isDiscLikeProjectile` compares `k_disc` twice".
- PLAYTEST: unchanged: nothing to confirm (pictures identical).
- KEYS: unchanged: no bindings.
- MAP: touched: physics `weapon_shape`/`weapon_pose` lines, pose `:weapon` (name-status: `pose/weapon_motion.hpp`, `pose/weapon_parts.hpp` added; physics headers split).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

## Series result

All seven merged, main `cf8effd`, 222/222. `//unbound/game` now holds the game rules (match phase, bot names, arm items and arm rules, shock, shield, damage, weapon rating, loadout and its readout, flag and deployable definitions) and reaches nothing in `//src`; `//unbound/common:weapon` holds the weapon, melee and projectile tables; `//src/unbound/pose` holds every presentation pose and nothing below render depends on it. The kernel-identity hash `0x13d2a44498e66d6b` held unchanged from extract-1 to extract-6, `check_structural_deps.sh` is green for the first time since 2026-09-08, and the depgraph shows only the 11 long-known render edges. Fix rounds: extract-0 two (widening the guard), extract-2 and extract-4 one each; no third round, no tie-breaker.

## Points of attention
- The guard came first and was widened twice before any move depended on it (D2, D3). Every later plan's reviewer could check "hash unchanged" instead of re-deriving behaviour; the reviews then spent their time on include hygiene, which is where every real finding of extract-1..6 was.
- Include lines added from a name grep pull in headers mentioned only in comments (extract-2 round 1). The brief "check with comments stripped" from extract-3 onward prevented a repeat.
- Every plan's "current state" missed at least one consumer (`toNanos` in weapon_rating, the sim's `flagPoseAt`, the parts tables behind `muzzlePoint`, physics tests calling `slotSwitchProgress`). The coders' allocation-by-compiler handled each without a fix round; a planner check "grep every moved name in sim sources before listing it as moving" would have made the expected lists right.
- For pose moves, a byte-level pixel diff of 17 checked-in scenes (44 pictures, `/tmp/unbound_sv/pose/shoot.sh`, deterministic on repeat) replaced the art critic; it is cheap and should be the default for any render-neutral refactor.
- The comment sweep ISSUES entry now lists every stale path mention from the series; it is one small plan, not per-plan work.
- The coder's report did not arrive once (extract-4 round 1); the branch reflog plus a suite run of my own was enough to continue.

