# PLAN-flag-team-zero: a team 0 flag survives the snapshot codec

Status: ready
Pair: normal
Backlog source: docs/backlog/bugreports.md, line 1: "terminate called after throwing an instance of 'std::runtime_error' what(): deserialize: bad flag team_id (when trying to load into rabbit_hole with PLAY LOCAL in ffa/roam)"
Concept sources: none (a codec defect; the MERC flag itself is described in STATUS "Weapons, projectiles, deployables": "A team 0 (MERC) agent owns no flag ... it takes any flag, a team 0 flag included")
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Local play, hosting and replays on a map with a team 0 flag stand (rabbit_hole) no longer terminate the process. The snapshot decoder rejects a flag whose team is 0, although the sim, the map bake and the shipped `rabbit` server preset all use a team 0 flag; every decode of such a world throws, and local play decodes its own recording buffer.

## Scope

- In: `deserializeWorldState` and every decoder built on the same flag reader accept a flag `team_id` in `0..k_max_teams`.
- In: snapshot format version 79 -> 80 with both kernel identity hashes re-pinned (developer's decision: a decode-range change bumps the version, as STATUS "Current versions" says).
- Out: any change to flag rules, to `FlagSpawn`, to the encoder, to `k_replay_format_version` (the replay header stores the snapshot version, so old recordings fail on that byte already).
- Out: catching the exception in the session threads. A decode failure of the process's own bytes stays fatal.

## Current state

- `src/unbound/sync/serialization.cpp:239-245`: `checkedFlagTeam(Reader&)` calls `checkedTeam` and then throws `std::runtime_error("deserialize: bad flag team_id")` when the team is 0. Its comment says 0 is never valid for a flag. `getFlag` (line 1204) is its only caller; `putFlag` (line 1192) writes the byte unchecked.
- `checkedTeam` (line 149-156) accepts `0..k_max_teams` and `k_spectator_team` (255), else throws "deserialize: bad team_id". `k_max_teams` = 4 and `k_spectator_team` = 255 in `unbound/game/game_mode.hpp:102,112`.
- `maps/rabbit_hole_source/rabbit_hole.json:713-722`: one objective, `"kind": "flag_stand", "team": 0`. `physics/flag.hpp:27-35` `initialFlags` copies the objective's team into `FlagSpawn::team_id`.
- `src/unbound/sync/serialization.hpp:42`: `k_snapshot_format_version = 79`. The throws list of `deserializeWorldState` (line 236 on) names the team check for agents, deployables and projectiles only; the flag check is undocumented.
- Decoders reached by local play: `session/live_spool.cpp`, `session/session_feed.cpp`, `replay/reader.cpp`, `replay/replay_codec.cpp` (all through `deserializeWorldState` or the record codecs on `getFlag`).
- Pins: `src/unbound/sync/hand_slot_codec_test.cc:112` (`EXPECT_EQ(k_snapshot_format_version, 79)`), `src/unbound/physics/kernel_identity_test.cc:62` (`k_kernel_identity_hash = 0xa1e0ff80cac346f6`) and `:486` (`k_ski_lock_identity_hash = 0x46c126380c48820a`); both tests print the computed hash on a mismatch ("computed kernel identity hash: 0x..."). `src/unbound/sync/serialization_test.cc:2385-2391` `FlagTeamZeroThrows` pins the defect.
- No issue file covers this.

## Design

- One module: `src/unbound/sync`. No new file, no new dependency edge, no thread or config change.
- `checkedFlagTeam` reads one byte and throws `std::runtime_error("deserialize: bad flag team_id")` when it is above `k_max_teams`; `0..k_max_teams` is returned. It no longer goes through `checkedTeam`, so 255 (spectator) is rejected with the flag message. Replace its comment with a Doxygen `\brief` that states this range.
- `k_snapshot_format_version` becomes 80. The layout comment above it is unchanged (no byte moves).
- Wire: the bytes of every snapshot are unchanged; only the accepted range grows. Peers and files of version 79 fail on the version byte.

### Public API sketch

No signature changes. The Doxygen of `deserializeWorldState` in `src/unbound/sync/serialization.hpp` gains one line in its `@throws` list, directly after the existing team line:

```cpp
///   - a flag `FlagSpawn::team_id` byte above `k_max_teams` (0, the MERC flag, is valid; 255 is
///     not), message "deserialize: bad flag team_id"
```

and the constant:

```cpp
inline constexpr std::uint8_t k_snapshot_format_version = 80;
```

### Blast radius

- `src/unbound/sync/serialization.hpp` -> `//src/unbound/sync:serialization`: 163 dependent targets (`bazel query 'rdeps(//..., //src/unbound/sync:serialization)' | wc -l`). The header edit is one constant and one comment line; it is step 1 of the sequencing and nothing else touches the header.
- Expected size: 4 files (`serialization.hpp`, `serialization.cpp`, `kernel_identity_test.cc`, `hand_slot_codec_test.cc`), 1 module plus two pinned constants in physics' test, about 25 coder turns. Most of the wall time is the rebuild after the header edit.

### Derived data

- Kernel identity hashes: both change (the version byte is in the hashed header). In scope: re-pin both.
- `hand_slot_codec_test.cc:112`: the pinned literal 79 -> 80. In scope.
- Recorded replays under `replays/`: stop loading (the header's snapshot version byte differs). Out of scope, accepted by the developer.
- STATUS "Current versions": the orchestrator rewrites the version and both hashes when the plan lands.
- Baked maps, hold tables, layouts: untouched.

## Acceptance criteria

- `deserializeWorldState(serializeWorldState(w))` returns a world whose flag has `spawn.team_id == 0` when `w` holds one flag with `team_id` 0, for each of `0..k_max_teams`.
- The same call throws `std::runtime_error` for a flag `team_id` of `k_max_teams + 1` and of 255.
- `k_snapshot_format_version == 80`.
- `//src/unbound/physics:kernel_identity_test` passes with two hash constants that differ from `0xa1e0ff80cac346f6` and `0x46c126380c48820a`.
- `tools/run_tests.sh` passes.
- The commit message of the version step names the new version and both new hashes.

## Test contract

`deserializeWorldState` / `serializeWorldState` (flag team byte only; everything else is already covered):
- Classes: team 0 (MERC flag), a numbered team `1..k_max_teams`, above `k_max_teams`, the spectator byte 255.
- Boundaries: 0 and `k_max_teams` round-trip; `k_max_teams + 1` and 255 throw `std::runtime_error`.
- The existing test `FlagTeamZeroThrows` states the opposite of the new contract: the tester replaces it with the round-trip case.
- Smoke: a world built as local play builds it for `rabbit_hole` (flags from `initialFlags` over a map with one team 0 `flag_stand` objective; a `testing/map_fixtures.hpp` map with such an objective is enough) survives `deserializeWorldState(serializeWorldState(w))` with its flag unchanged.
- Do not test: the exception's message text, the hash values, the version literal beyond the pin that already exists.

## Playtest steps

P-NET-38: `./play`, PLAY LOCAL with the `rabbit` server preset (ffa on Rabbit Hole) and once with mode roam on `rabbit_hole`. Correct: the match loads, the MERC flag stands in the cavern, grabbing it works, "REC" shows. Wrong: the process terminates with "deserialize: bad flag team_id".

## Sequencing

1. `serialization.hpp`: version 80 and the `@throws` line. `serialization.cpp`: `checkedFlagTeam` as designed. Builds on its own; `kernel_identity_test`, `hand_slot_codec_test` and `serialization_test` (`FlagTeamZeroThrows`) fail after this step and are fixed by steps 2 and 3 and by the tester.
2. `hand_slot_codec_test.cc:112`: 79 -> 80.
3. Run `bazel test //src/unbound/physics:kernel_identity_test`, copy the two printed hashes into `k_kernel_identity_hash` and `k_ski_lock_identity_hash`, run it again.
4. `tools/run_tests.sh`; the only expected failure left for the tester is `SerializationTest.FlagTeamZeroThrows`.

Cannot run in parallel with `PLAN-roof-walk` or any other plan that re-pins the kernel hashes or bumps the snapshot version: whichever lands second recomputes both hashes on top of the first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
