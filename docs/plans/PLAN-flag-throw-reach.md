# PLAN-flag-throw-reach: a lighter, leaner flag and a stronger arm

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-16.md ("Flag needs to be more throwable (less drag, I guess)"), docs/backlog/ZZZ-housekeeping.md ("flag throw improvements (roughly double from stand as now, what are the tuning knobs? primarily drag?)")
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "All grenades have the same trajectory. [...] On flag pickup, grenades are lost, throw key now triggers flag throw." (kept: every thrown arm row shares one speed); no deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Playtesters found the flag too hard to pass. A standstill throw lands about 20 m away, and a flag thrown in flight "stops mid-air": its drag (1e-5/mm) is 6.7 times the light suit's (1.5e-6/mm), so its thrower overtakes it.
This plan doubles the standstill throw and keeps a pass thrown in flight ahead of its thrower until it lands. Developer decisions:
- the flag weighs 8 kg;
- one drag for flying and carried flags, at a quarter of today's;
- the rest comes from a stronger utility arm. It throws every arm item faster, so grenades and hover mines gain too.

These are starting values for playtest; the developer may re-tune.

## Scope

- In: flag body mass 10 kg -> 8 kg and air drag 1e-5/mm -> 2.5e-6/mm (the `ProjectileType::k_flag` row). The same values act on the carrier through `flagCarryVelocityCorrection`, so carriers get lighter loads. This is intended: "one drag for both".
- In: one shared arm throw speed `weapon::k_arm_throw_speed` = 52'500 mm/s for every thrown arm row (12 grenades, 4 hover mines; today each row repeats the literal 41'667). The flag's throw speed follows through the unchanged energy rule `flagThrowSpeed()`.
- In: code comments that quote measured flag numbers are updated to the new measurements.
- Out: any change to `flagThrowSpeed`'s formula, the conc kick (`k_flag_conc_speed_mm_s`), `k_flag_owner_catch_grace_ns`, grenade lifetimes or fuses, ground mines (placed, no launch speed), the grenade launcher rows.
- Out: higher-order drag terms (they add drag mostly at high speed, the opposite of the playtest wish).
- Out / follow-up: if grenades turn out too strong, a per-item arm speed. That would break the CSV's "same trajectory" line, so it is a developer decision.

## Current state

- `unbound/common/weapon/projectiles.hpp:136-146`: the `k_flag` row: "10 kg, no bounce; drag ten times the grenade's", `.mass = 10.0 * kg`, `.restitution = 0.0`, `.air_drag = 1e-5 / mm`. The grenade body is `k_grenade_mass` 1.2 kg, `k_grenade_air_drag` 1e-6/mm (`:18-25`).
- `unbound/common/weapon/weapons.hpp:22`: `k_arm_throw_cooldown` (shared by every arm row and the flag throw). Rows `k_grenade_{impact,bouncy,sticky}_{explosive,impulse,shock,rubber}` and `k_mine_{explosive,impulse,shock,rubber}` (hover) each carry `.launch_speed = 41'667 * mm / s` (16 literals, `:510-658`). The `k_ground_mine_*` rows have no launch speed. `launch_speed` is `MilliMeterPerSecondI32` (`weapon_description.hpp:52`). `k_default_arm_throw` = `armThrowWeapon(k_bouncy, k_explosive)` (`:854`).
- `unbound/kinematics/flag.hpp:32-40`: `flagThrowSpeed()` = `launchSpeedMmPerSecond(k_default_arm_throw) * sqrt(grenade body mass / flag body mass)`, so it follows both edits with no change. `flagCarryVelocityCorrection` (`:72-83`) reads the `k_flag` body's mass and drag.
- Other readers of the flag body's mass: `physics/shockwave.cpp:63` (`flagPushDelta`), `physics/flag_hit_volume.cpp:128` (blast push), `physics/grapple_step.cpp:749` (grapple pull). All three move a loose flag 10/8 = 1.25 times as fast after this plan. That follows from the developer's mass choice.
- `unbound/game/flag.hpp:100-104`: the conc kick comment quotes "lands about 5 m from where it was hit (5027 mm measured)". `src/unbound/physics/flag_step.hpp:113-117`: the owner grace comment says a conc'd flag's flight "lasts about 1.02 s".
- `docs/PLAYTEST.md` P-WPN-22 says "thrown standing at 45 deg lands ~16 m away". Measured today it is 19.9 to 20.2 m (probe below).

### Probe results

`probes/flag-reach-1/` (BASE `048a687281abf8895ca576c9d46c9a3428de4c90`) and `probes/flag-reach-2/` (BASE `9b6eb9b0315c6814c7d8fba47e5a60ebf628fcc4`). Method: real throws through `stepWorld` on `kilometreFlatFloor`, aim 1 km out at the given pitch, flag pole base at rest (`k_dropped`) measured from the thrower's feet. All sanity lines passed; no fixes were needed to the probe code:
- `flagThrowSpeed` 14433.9 mm/s;
- conc relaunch 5027 mm in 102 ticks (the documented values);
- a relaunch from the throw origin matched the real throw within 20 mm.

| Case | Today (10 kg, 1e-5, 41'667) | Plan (8 kg, 2.5e-6, 52'500) |
|---|---|---|
| `flagThrowSpeed` | 14434 mm/s | 20333 mm/s |
| Standstill 45 deg, light / medium / heavy | 19916 / 20058 / 20232 mm | 40689 / 40846 / 41053 mm (2.04x / 2.04x / 2.03x) |
| Standstill 30 deg, light | 18917 mm | 37217 mm |
| Standstill 60 deg, light | 16663 mm | 34658 mm |
| Conc drop, resting carrier (`k_flag_conc_speed_mm_s` at 45 deg) | 5027 mm, 102 ticks | 5162 mm, 103 ticks |
| Pitch-0 throw from 30 m up, coasting at 40 m/s, light: flag vx minus thrower vx at 2 s | -7.1 m/s, 0.7 m behind | +12.9 m/s, 30.5 m ahead |
| Same throw, heavy, at 2 s | 3.4 m behind | 28.6 m ahead |
| Impact grenade 30 deg, light | lands 141.0 m, 4.21 s | still airborne when it ends after 5.01 s, 204.4 m out |
| Impact grenade 45 deg, light | ends airborne after 5.01 s, 136.6 m out | ends airborne after 5.01 s, 168.5 m out |

Factor choice: with the new flag body, scanning the arm speed in steps of 1.02x gave s = 1.24: 39578 / 39736 / 39940 mm, under 2x for every suit; s = 1.26: 40704 / 40861 / 41191 mm, 2x for every suit. 41667 * 1.26 = 52500.4 -> 52'500 mm/s. The flag body change alone, at today's arm speed, gives 1.36x.

## Design

Modules: `common/weapon` (two tables), `game` and `physics` (comments only). No new dependency edge, no API shape change, no wire or snapshot layout change. This is a sim change, so the kernel identity hashes change. The snapshot version does not.

1. `weapons.hpp`, right after `k_arm_throw_cooldown`:
   ```cpp
   /// \brief Launch speed of every thrown arm row (grenades and hover mines; ground mines are
   ///   placed and have none): 52'500 mm/s, one speed for all, so every grenade flies the same
   ///   trajectory. The flag throw's speed derives from it (kinematics/flag.hpp flagThrowSpeed).
   inline constexpr MilliMeterPerSecondI32 k_arm_throw_speed = 52'500 * mm / s;
   ```
   Each of the 16 rows uses `.launch_speed = k_arm_throw_speed,`; no `41'667` literal remains in the file. Add a `consteval` check next to the existing `everyHitYieldRowLaunchesRounds`: every `isArmThrowable` row whose behavior is not `k_placed` has `launch_speed == k_arm_throw_speed`, and every `k_placed` arm row has launch speed 0. Message: "every thrown arm row shares k_arm_throw_speed".
2. `projectiles.hpp`, `k_flag` row: `.mass = 8.0 * kg`, `.air_drag = 2.5e-6 / mm`; comment "radius: the flag pole's radius. 8 kg, no bounce; drag 2.5 times the grenade's. No color: the team decides."
3. `game/flag.hpp` `k_flag_conc_speed_mm_s` comment: "(5027 mm measured)" -> "(5162 mm measured)".
4. `physics/flag_step.hpp` `k_flag_owner_catch_grace_ns` comment: "lasts about 1.02 s" -> "lasts about 1.03 s".
5. Kernel identity: run `bazel test //src/unbound/physics:kernel_identity_test`. If it fails, set `k_kernel_identity_hash` and `k_ski_lock_identity_hash` in `src/unbound/physics/kernel_identity_test.cc` to the values it prints, in the same commit as steps 1 and 2. That test pins the sim; a pinned value changes with a sim change.
6. Do not edit `k_game_versions`: the orchestrator appends a row at the series end (`docs/ORCHESTRATION.md`, "Game version cut").

Numbers and sources: 8 kg and the quarter drag are developer decisions in this session. 52'500 mm/s is the probe factor 1.26 (smallest scan step at which every suit's standstill 45 deg throw reaches 2x today), rounded to whole mm/s.

### Public API sketch

No signature changes. New constant (doc as in Design 1):

```cpp
/// \brief Launch speed of every thrown arm row (grenades and hover mines; ground mines are
///   placed and have none): 52'500 mm/s, one speed for all, so every grenade flies the same
///   trajectory. The flag throw's speed derives from it (kinematics/flag.hpp flagThrowSpeed).
inline constexpr MilliMeterPerSecondI32 k_arm_throw_speed = 52'500 * mm / s;
```

`flagThrowSpeed()` keeps its `\brief`. Its `\detail` gains: "With the k_flag body, a flag thrown from standstill at 45 deg above the horizontal on level ground comes to rest at least 39 832 mm (twice the 19 916 mm of the 10 kg, 1e-5/mm, 41'667 mm/s flag) from the thrower's feet, for every suit." This is the documented contract the smoke test pins.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/common/weapon/weapons.hpp`, `projectiles.hpp` | `//unbound/common:weapon` | 1439 |
| `unbound/kinematics/flag.hpp` (doc) | `//unbound/kinematics:flag` | 490 |
| `unbound/game/flag.hpp` (comment) | `//unbound/game:flag` | not counted; under `common:weapon`'s 1439 rebuild anyway |
| `src/unbound/physics/flag_step.hpp` (comment) | `//src/unbound/physics:sim` | not counted; same |

`common/weapon` is included by almost the whole tree, so every step here is a full rebuild. The plan keeps that to one value-only commit with no API change (Sequencing 1); the comment edits ride in the same commit, so the tree rebuilds once. 6 files (5 headers and the kernel test pin), about 15 to 25 coder turns.

### Derived data

- Kernel identity hashes: change (Design 5). Snapshot version: unchanged (no layout change). Game version: orchestrator at series end.
- Replays: recorded files store worlds, not inputs to re-simulate, so existing files and videos captured from them are unaffected. Scene- and route-based captures (`tools/scene_replay`, `tools/route_replay`, the advent recipes) re-simulate. Any that throw grenades, carry or throw a flag, or are hit by a blast near a loose flag come out differently after this plan.
- `routes/*.json`: still valid (the follower is closed-loop), but flag carriers have a lighter load, so run times can shrink. Tests that pin a route run's time are the tester's to update.
- Info page stats: generated from the tables at build time (`tools/info_stats`), no edit.
- Tests that pin today's flag or grenade flight numbers (e.g. `physics/flag_step_test.cc`, `flag_test.cc`, `server/flag_catch_smoke_test.cc`, grenade trajectory tests) are the tester's to update.
- P-WPN-22's distance clause becomes wrong; see Playtest steps.

## Acceptance criteria

- `weapons.hpp` defines `k_arm_throw_speed` = 52'500 mm/s, every thrown arm row (12 grenades, 4 hover mines) uses it, no `41'667` literal remains, and the `consteval` check is in place.
- The `k_flag` row has mass 8 kg and air drag 2.5e-6/mm; its comment says "8 kg, no bounce; drag 2.5 times the grenade's".
- The conc comment says 5162 mm and the grace comment says 1.03 s.
- `kernel_identity_test` passes with the pinned hashes in the same commit as the table edits.
- `flagThrowSpeed()`'s `\detail` carries the 39 832 mm contract sentence.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `k_arm_throw_speed`, relations only:
  - every `isArmThrowable` row that is not `k_placed` has `launch_speed == k_arm_throw_speed`;
  - every `k_placed` arm row has 0;
  - `flagThrowSpeed() == launchSpeedMmPerSecond(k_default_arm_throw) * sqrt(describe(k_grenade).mass / describe(k_flag).mass)` within 1e-9 relative;
  - `flagThrowSpeed() < k_arm_throw_speed` (the flag body is heavier than the grenade body).
- `flagCarryVelocityCorrection`: existing relation tests stand (zero in, zero out; opposes `dv_non_gravity` and velocity; bound `|dv| + c |v|^2 dt`). Recompute expected values from `describe(k_flag)`, never from literals.
- Smoke 1 (the contract sentence), through `stepWorld` on `kilometreFlatFloor()` with two flag stands far off the x axis:
  - a thrower of each suit stands still with the enemy flag, aims 1 km out at 45 deg, holds the arm key 10 ticks and releases;
  - the flag reaches `k_dropped` with its pole base at least 39 832 mm from the thrower's feet along x, for each of light, medium and heavy;
  - measured: 40 689 / 40 846 / 41 053 mm, so the margin is at least 857 mm.
- Smoke 2 (a flying pass does not stop): a light and a heavy thrower at z = 30 m, velocity (40 m/s, 0, 0), no other input, carrying the enemy flag, throw at pitch 0. On every tick from the throw until the flag is `k_dropped`, the flag's x velocity exceeds the thrower's (measured margin at 2 s: about 12.9 m/s for light, 11.1 m/s for heavy).
- Smoke 3 (owner grace still covers a conc): the flag launched through `launchFlagProjectile` from a pole base on level ground at `k_flag_conc_speed_mm_s` and `k_flag_conc_elevation_deg` reaches `k_dropped` in less than `k_flag_owner_catch_grace_ns` (measured 1.03 s against 1.1 s).
- Do not test: the literal 52'500, 8 kg or 2.5e-6 values, grenade landing distances (the grenade gain is information for the developer, not a contract), exact flight tick counts.

## Playtest steps

- P-WPN-108 Flag passing feel: `./play --host`, `/force mode ctf`, `/force map dangerous_crossing_ta`, one bot per team, light suit, then heavy.
  1. Skiing downhill at speed, throw the flag forward and slightly up to a free spot. Correct: it keeps flying ahead of you and lands well ahead; it never seems to hang or stop in mid-air. Wrong: you overtake it in the air.
  2. Carry the enemy flag across the map. Correct: carrying still feels heavier than running empty, but not like dragging an anchor.
  3. Throw grenades from standstill at a low angle (about 20 deg) across open ground. Correct: they land on the far side of a mid-sized valley (well over 100 m). A throw steeper than about 30 deg ends in the air after about 5 s, before landing. Today's 45 deg throw does the same (probe table).
- Supersedes: P-WPN-22's clause "thrown standing at 45 deg lands ~16 m away" (Smoke 1 now pins the distance). The orchestrator deletes that clause and keeps the rest of P-WPN-22.

## Sequencing

1. One commit: `weapons.hpp` (`k_arm_throw_speed`, 16 rows, `consteval` check), `projectiles.hpp` (flag row), `kinematics/flag.hpp` (`flagThrowSpeed` `\detail` sentence), `game/flag.hpp` and `physics/flag_step.hpp` comments, and the kernel identity pin if the test reports new hashes. The tree is green after it. One commit, because every one of these headers rebuilds the whole tree.

This plan's files are disjoint from `PLAN-voice-recording`'s, so the two can run in parallel. Both edit nothing in the other's modules. The full rebuild here will slow the other plan's coder.

## Open questions

None. (The developer asked for the grenade gain as information and signs it off unless he objects. It is in the probe table above.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (`probes/flag-reach-1/`, `probes/flag-reach-2/`, BASEs above), sanity lines passed; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (constants only; pure `stepWorld`, fixed point unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
