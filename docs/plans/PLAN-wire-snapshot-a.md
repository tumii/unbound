# PLAN-wire-snapshot-a: explosion and rubber-patch records keep their key for their whole life

Status: ready
Pair: low
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `wire-bump` ("stable explosion and rubber-patch keys"), developer go in §2/§3 (wire-bump is lossless, auto-go); docs/reports/2026-12-10-netcode-16v16-audit.md finding #2 (N0/N77/N14) and plan candidate B.
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data` (fewer bytes per snapshot keep server data flowing on a home uplink). No deviation or under-playtest file touches it.
Depends on: nothing. Touches only `src/unbound/sync/`. Series order: PLAN-timing-visibility-a, -b, then this part (any time before PLAN-wire-snapshot-b, which gets its explosion savings from it), PLAN-wire-transport-a, -b, -c, -d, PLAN-wire-snapshot-b, PLAN-actions-in-inputs-a, -b, -c, PLAN-wire-renumber, PLAN-lead-shedding. Its files are disjoint from every other plan of the series (PLAN-timing-visibility-a/b, PLAN-wire-transport-a/b/c/d, PLAN-wire-snapshot-b, PLAN-actions-in-inputs-a/b/c, PLAN-wire-renumber, PLAN-lead-shedding).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A snapshot record delta matches each record to the base record with the same key. Explosions and rubber patches are keyed by their index in the world's vector today. When the oldest one expires, every later one shifts down one index and is then encoded against a different element's bytes, so it costs about as much as a new record. This part keys them by their spawn tick, so a surviving explosion or patch costs its key plus one byte against any base that holds it. Part b bases full snapshots' rounds on the newest acked full. Together they make a 16v16 fight's snapshots grow with what changed rather than with what is alive. Neither the wire format nor the snapshot bytes change.

## Scope

- In:
  - New leaf `src/unbound/sync/record_keys.hpp/.cpp` (target `//src/unbound/sync:record_keys`): `k_spawn_key_period_ticks` and `spawnRecordKeys`.
  - `snapshotRecords` (`src/unbound/sync/serialization.cpp:1394-1399`, `:1417-1421`) keys explosions by `spawnRecordKeys` of their `spawn_timestamp` and rubber patches by `spawnRecordKeys` of their `spawn_tick`; its Doxygen in `serialization.hpp:177-179` says so.
  - The existing test that pins index keys (`src/unbound/sync/snapshot_records_test.cc:229` `ElementKeysAreIdsOrIndicesInStateOrder`, lines `:241` and `:244`) follows the new rule. The coder retargets it (coder contract: an existing test follows a behaviour change the plan asks for).
- Out (non-goals and follow-ups):
  - Flags stay keyed by index (`serialization.cpp:1411-1416`): the vector never shrinks, so indices are stable.
  - Any change to `serializeWorldState` bytes, `k_snapshot_format_version`, the record-delta format (`record_delta.hpp`) or its decoder. Keys are written on the wire but the decoder takes whatever key the encoder wrote, so the delta format is unchanged.
  - Any id field on `Explosion` or `RubberPatch`: that would change the state, the snapshot bytes and the kernel hash.
  - Which base a full snapshot uses: part b.

## Current state

- `snapshotRecords` (`src/unbound/sync/serialization.cpp:1365-1427`) keys agents by `spawn.agent_id`, projectiles and deployables by `spawn.id`, and explosions (`:1397` `r.key = i`), flags (`:1413`) and rubber patches (`:1419`) by their index. The header contract states this at `serialization.hpp:177-179`. `narrowedRecords` (`:1429-1446`) copies records as they are.
- An explosion record is `putExplosion` (`serialization.cpp:1204-1208`): point (24 B), weapon (1 B), spawn tick (8 B), 33 bytes, immutable for its life. A rubber patch record is `putRubberPatch` (`:1220-1224`), the same 33-byte shape, also immutable.
- Expiry is uniform per kind. `stepWorld` erases explosions whose age reaches `k_explosion_visual_lifetime_ns` = 350 ms (`src/unbound/physics/world_step.cpp:61`, `:1021-1023`) and rubber patches whose age reaches `k_rubber_patch_lifetime_ns` = 5 s (`unbound/game/rubber_patch.hpp:15`, `world_step.cpp:372-374`). New ones are appended (`:937-940`, `:995-998`). So elements with the same spawn tick leave together, and the oldest leave first: every expiry shifts the index of every younger element.
- Record delta (`src/unbound/sync/record_delta.hpp:44-66`): a section entry is `varint key, body`; its base is the first base record with that key in that section; a record equal to it costs `varint(key) + 1` bytes, any other is written by XOR tokens against it (`record_delta.cpp:62-70`, `:370-385`). The decoder (`:571-620`) reads the key from the wire. So the key rule is the encoder's alone.
- Who builds records through `snapshotRecords`: the host (`src/unbound/server/game_host.cpp:2286-2290`), the stress tally (`tests/stress/stress_client.cpp:246-247`) and `SnapshotBaselines::remember(ReceivedSnapshot const&)` (`src/unbound/net/snapshot_baselines.cpp:72-75`), whose only caller is `snapshot_baselines_test.cc`. The client session builds none: its intake remembers the decoded records with the keys the host wrote (`src/unbound/net/snapshot_intake.cpp:84-91`, through `SnapshotBaselines::remember(tick, records)`, `snapshot_baselines.cpp:77-82`, which stores them as given). One pure rule in `snapshotRecords` keeps every builder of one build in agreement.
- No other code reads explosion or rubber-patch record keys (grep for `RecordSection::k_explosions` and `k_rubber_patches` outside `sync/record_delta` and `serialization.cpp` finds only `snapshot_records_test.cc`).
- Kernel identity: `src/unbound/physics/kernel_identity_test.cc:500-502` hashes `serializeWorldState` bytes, which carry no keys (`snapshot_records.hpp:43-45` "Keys are not written").
- Replays store `serializeWorldState` bytes and selected messages, never snapshot parts (`src/unbound/replay/replay_format.hpp:32-38`; `src/unbound/replay/stream_memory.cpp:23-38` does not list `k_snapshot_part`).
- STATUS: `docs/status/network.md` line 7 (snapshots, record delta). No issue file covers this.

## Design

Module: `sync` only. New target `//src/unbound/sync:record_keys` (deps `//unbound/kinematics:tuning` for `k_physics_tick_ns`; `sync -> kinematics` is allowed, `scripts/dependency_rules.txt:770`, and `:record_delta` already uses it). `:serialization` gains the dep `:record_keys`. No new cross-module edge, no include cycle (`record_keys.hpp` includes only the standard library; the `.cpp` includes `tuning.hpp`).

### The key rule

For element i of a section, in vector order, let `s_i = floor(spawn_ns_i / k_physics_tick_ns)` (whole ticks, rounded toward negative infinity) and `n_i` = the number of earlier elements j < i with `s_j == s_i`. Then `key_i = (s_i mod P) + P * n_i`, with `P = k_spawn_key_period_ticks` = 1024 and the mod taken into [0, P).

Why it is stable: an element's key depends only on its own spawn tick and the earlier elements of that same tick. Appending leaves earlier keys alone. Uniform expiry removes whole spawn-tick groups, oldest first, so it leaves every survivor's key alone too.

Why P = 1024 (engineering choice): P exceeds the longest life plus the oldest base the host ever encodes against. Rubber patches live 500 ticks, and the host's ring spans 64 cadence snapshots of 5 ticks (`game_host.cpp:49` `k_max_cached_snapshots` = 64, `src/unbound/session/session_tuning.hpp:19` `k_snapshot_period_ticks` = 5), so at most 315 ticks between base and target. This also holds for both bases PLAN-wire-snapshot-b uses (the newest acked tick and the rounds base), because each must be a ring entry. Two elements alive in a base and a target within the ring are less than 500 + 315 = 815 < 1024 ticks apart. So equal keys mean equal spawn tick and ordinal: the same element. Within one state, keys are distinct for the same reason. A key costs a 2-byte varint while `n_i < 16` (key < 16384), one byte more than today's index for a small vector. That is noise next to the 33-byte record it saves.

Explosions use `toNanos(Explosion::spawn_timestamp)`, rubber patches `toNanos(RubberPatch::spawn_tick)`. Flags keep their index.

The coder computes the ordinals in O(n) expected time (for example an `std::unordered_map<std::int64_t, std::uint64_t>` of counts per whole tick). The floor division must not overflow for any `int64` input: divide, then subtract 1 when the remainder is non-zero and the dividend negative.

### Public API sketch

New `src/unbound/sync/record_keys.hpp`:

```cpp
/// \brief The period, in physics ticks, of the spawn-tick part of a spawn record key
///   (spawnRecordKeys).
/// \detail Longer than any keyed element lives (a rubber patch, 500 ticks) plus the most ticks
///   between a snapshot and the base the host encodes it against (64 cadence snapshots of 5
///   ticks), so two elements of a base and a target the host pairs never share a key unless they
///   share their spawn tick and ordinal.
inline constexpr std::int64_t k_spawn_key_period_ticks = 1024;

/// \brief The record keys of a snapshot section whose elements are identified by when they
///   spawned (explosions, rubber patches): one key per element of `spawn_ns`, in order.
/// \detail For element i, s_i = floor(spawn_ns[i] / k_physics_tick_ns) (whole ticks, rounded
///   toward negative infinity, defined for every int64) and n_i = the number of j < i with
///   s_j == s_i; key_i = (s_i mod P) + P * n_i with P = k_spawn_key_period_ticks and the mod in
///   [0, P). Consequences: appending elements leaves every earlier key unchanged; removing every
///   element whose whole tick is some s leaves every other key unchanged (removing only some of a
///   tick's elements renumbers that tick's later ones); keys are pairwise distinct whenever every
///   s_i lies in one window of P consecutive ticks; elements P ticks apart with the same ordinal
///   share a key. Pure.
[[nodiscard]] std::vector<std::uint64_t> spawnRecordKeys(std::span<std::int64_t const> spawn_ns);
```

`src/unbound/sync/serialization.hpp`, `snapshotRecords` Doxygen: the sentence at `:177-179` becomes "agents keyed by `spawn.agent_id`, projectiles by `spawn.id`, deployables by `spawn.id`, explosions by `spawnRecordKeys` of their `spawn_timestamp` and rubber patches by `spawnRecordKeys` of their `spawn_tick` (sync/record_keys.hpp), flags by their index in their vector (0, 1, ...)." Nothing else in the header changes.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf`:
- `//src/unbound/sync:serialization`: 246 (83 direct includers of `serialization.hpp`). One Doxygen sentence changes and the target gains one dep. It goes into step 2 and is API-stable (no declaration changes): dependents recompile, and nothing else changes for them.
- New `record_keys.hpp`: no dependents before step 2.
- Size: 5 changed files (2 new, `sync/BUILD.bazel`, `serialization.hpp`, `serialization.cpp`) plus the retargeted test. One module, about 30-40 coder turns.

### Derived data

- Kernel identity hashes: unchanged (they hash `serializeWorldState` bytes, which carry no keys). `kernel_identity_test.cc` is not edited.
- `k_snapshot_format_version` (86, `serialization.hpp:44`): unchanged (no byte of `serializeWorldState` changes).
- Replay layout: unchanged (replays never store record keys).
- Net message layout: unchanged (same delta grammar, different key values). `net/messages.cpp` is not edited.
- Cross-build snapshots: checked in the code, and the session path stays compatible across the key change. A client's baselines are the records it decoded, carrying the keys the host wrote: `SnapshotIntake::rememberComplete` remembers `decode`'s records (`src/unbound/net/snapshot_intake.cpp:84-91`), and `decodeRecordDelta` reads each `rec.key` from the wire (`src/unbound/sync/record_delta.cpp:590`). So a client with either key rule decodes a host with either rule. Only two places rebuild records with the running build's own rule. One is `SnapshotBaselines::remember(ReceivedSnapshot const&)` (`snapshot_baselines.cpp:72-75`), whose only caller is `snapshot_baselines_test.cc`. The other is the stress tally (`tests/stress/stress_client.cpp:246-247`), where host and stress client are always the same build. A mixed build would break the `\pre` of `SnapshotBaselines::remember(tick, records)` ("equal what remember(ReceivedSnapshot) would build", `snapshot_baselines.hpp:90-91`), but no production code relies on that equality. In any case no playtest build is handed out until the whole series has merged, so no mixed builds meet.
- Game version table (`unbound/common/game_version.hpp`): this part adds no row. The orchestrator cuts one row after the series' last net-layout change (PLAN-wire-renumber), per `docs/ORCHESTRATION.md` "Game version cut".
- Golden or size-pinned tests that assume index keys: only `snapshot_records_test.cc:241`/`:244` found by grep. The coder lists any other test it has to retarget.

## Acceptance criteria

1. `src/unbound/sync/record_keys.hpp` declares `k_spawn_key_period_ticks` and `spawnRecordKeys` with the sketch's Doxygen; target `//src/unbound/sync:record_keys` exists and `//src/unbound/sync:serialization` depends on it.
2. `snapshotRecords` sets the explosion section's keys to `spawnRecordKeys` of the explosions' `toNanos(spawn_timestamp)` and the rubber-patch section's keys to `spawnRecordKeys` of the patches' `toNanos(spawn_tick)`, both in vector order; flag keys stay indices; `serialization.hpp`'s `snapshotRecords` Doxygen states this.
3. `joinSnapshotRecords(snapshotRecords(...))` still equals `serializeWorldState(...)` for every input (existing tests stay green).
4. The diff does not touch `kernel_identity_test.cc`, `k_snapshot_format_version`, `record_delta.hpp/.cpp`, `net/messages.*` or `unbound/common/game_version.hpp`.
5. `ElementKeysAreIdsOrIndicesInStateOrder` (`snapshot_records_test.cc:229`) asserts the new explosion and rubber-patch keys through `spawnRecordKeys` and keeps its agent, projectile, deployable and flag expectations.
6. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`spawnRecordKeys(spawn_ns)`. Use `k_spawn_key_period_ticks` and `k_physics_tick_ns` by name, never their literal values.
- Empty span: empty result. Result size always equals input size.
- One element at a whole tick s in [0, P): key s. At s >= P: s mod P.
- Several distinct whole ticks: each key is its tick mod P (ordinal 0).
- A whole tick repeated k times (contiguous): keys `s mod P + P*n` for n = 0..k-1 in order.
- Same tick interleaved with others (s, t, s, t, s): the ordinals count only earlier equal ticks (s→n 0,1,2; t→n 0,1).
- Sub-tick nanoseconds: `s*tick + 1` and `s*tick + tick - 1` give the same key as `s*tick`; two such values in one input count as the same tick (ordinal 1 for the second).
- Negative and boundary values: `-1` ns gives whole tick -1, key `P - 1`; `INT64_MIN` and `INT64_MAX` give a key in [0, P) and do not crash (floor without overflow).
- Relations, each checked on a random-looking input of 20-50 elements:
  - appending any element leaves the first keys unchanged;
  - erasing every element of one whole tick leaves every other element's key unchanged;
  - with every tick inside one window of P consecutive ticks, keys are pairwise distinct;
  - two elements exactly P ticks apart with ordinal 0 share a key (the documented collision).
- Not to test: the hash-map choice, complexity beyond "a 10,000-element input completes".

`snapshotRecords` (changed contract only):
- A world with explosions and rubber patches: the explosion keys equal `spawnRecordKeys` of the explosions' `toNanos(spawn_timestamp)` and the patch keys equal `spawnRecordKeys` of the patches' `toNanos(spawn_tick)`, in vector order. This holds with and without `k_per_viewer`/`k_expiry_ticks`, and in `narrowedRecords` of a full set.
- Removing the first explosion (or the first patch) of a world leaves every remaining record's key and bytes as they were. So `encodeRecordDelta(before, after)` writes each survivor as its key varint plus one byte. The tester asserts this through the format's own relation: the base record with the survivor's key equals the survivor.
- `decodeRecordDelta(b, encodeRecordDelta(b, t)) == t` for such pairs (both codings).

Smoke (end to end through the sim): step a world with `stepWorld` (map fixtures in `//src/unbound/testing`) in which a round detonates and a rubber round bursts. Take `snapshotRecords(world, k_full | k_per_viewer | k_expiry_ticks)` every tick from the blast until the explosion expires and for 100 ticks of the patch. At every tick each live explosion and patch has the key and bytes it had at its first tick. On the tick after the explosion expires, every remaining explosion and patch still has its earlier key.

Must not be tested: the values 1024, 350 ms or 5 s; byte counts of a delta beyond the format's own relations.

## Playtest steps

None. The keys are invisible: the decoded world is identical (criterion 3), and the existing P-NET-12 (rubber over the wire) and P-NET-24 (delta snapshots on a real link) already exercise rubber patches and explosions over the wire. This part supersedes no step.

## Sequencing

1. Add `src/unbound/sync/record_keys.hpp/.cpp` and the `cc_library(name = "record_keys", ...)` in `src/unbound/sync/BUILD.bazel` (deps `//unbound/kinematics:tuning`, visibility public). Builds alone.
2. One commit: `serialization.cpp` uses `spawnRecordKeys` for explosions and rubber patches. `serialization.hpp` changes one Doxygen sentence, and `:serialization` gains the `:record_keys` dep. Retarget `snapshot_records_test.cc:241`/`:244` (add `:record_keys` to that test's deps if it calls `spawnRecordKeys`). Run the gate (`tools/run_tests.sh`).

Its files are disjoint from the other plans of the wire series. Per the one-build rule it still runs alone.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: defined for every input).
- [x] Every number has a source (P from the lifetimes and the ring span, each cited).
- [x] Every "Current state" claim is cited from code read at `02e1df8`.
- [x] No geometric premise; the stability premise rests on uniform expiry, cited from `world_step.cpp`.
- [x] No playtest step needed; none superseded.
- [x] No new cross-module dependency edge.
- [x] Blast radius: `bazel query` rdeps counts measured at `3f0aabf`.
- [x] Simulation untouched; kernel hash unchanged.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
