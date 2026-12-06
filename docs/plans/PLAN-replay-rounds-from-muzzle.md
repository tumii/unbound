# PLAN-replay-rounds-from-muzzle: replay rounds leave the muzzle

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-recordings.md (bullet 1; bullets 2-4 are the follow-up plans named under "Out of scope / follow-ups")
Concept sources: guidance/unbound - spectating.csv rows `saved where?,"server side and client side => server-side demos can be ""enriched"" by client-side more dense input data"` and `watched how?,"external demo player ... (including fast forward, rewind etc.)"`; guidance/unbound - core features.csv row `"...being a spectator ""e-sport""",implies good observer/replay support`. No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The draft says: "Projectiles in recordings seem to spawn far of the observer (seen from a client replay, spectating another body) => back propagate the projectiles so they spawn directly at the muzzle. It is fine if this requires and extra "enrichment" run for recordings."
In a client recording, a remote player's round first shows up 7-18 ticks after its shot, 10-160 m from the gun. Up to 45 % of remote rounds never show up at all.
This plan adds an enrichment pass that back-fills every such round from its recorded muzzle. The pass runs on every opened replay file, and a `replay_enrich` tool writes it to disk. A playback rule shows a round between two low-fidelity samples from its spawn tick on. Watched replays then read as the fight did, which TARGET's spectator/e-sport goal needs. The enrichment tool is also the seed of the planned low/high merge.

## Scope

- In:
  - `backfillRounds`: a pure pass over a `DecodedReplay`.
    - A round that first appears in a world record later than its `k_fire` tick is inserted into every earlier world record from its fire tick on. It flies straight from the `k_fire` muzzle to its first sighting.
    - A round that appears in no world record is inserted from its fire tick to its recorded end event (`k_despawn`/`k_explosion`). It flies straight from the muzzle to the end point.
  - The pass runs in memory whenever `./play --replay FILE` opens a file (interactive viewer and `--capture`).
  - A `replay_enrich IN OUT` binary writes the back-filled file.
  - `interpolateWorld`: a free, non-beam round that is only in the later record shows from its spawn tick on, extrapolated back along its velocity.
- Out (non-goals and follow-ups): see "Out of scope / follow-ups". In particular: live spooling, rewind and kill-cam buffers are not back-filled; no new world records at new times; no change to the file format, snapshot format, recorder or renderer.

## Current state

- **How rounds get into a client recording.** A client recording stores the presented world. `src/unbound/session/client_session.cpp:1225-1234` replaces `render_world.projectiles` with `remote_reconstructor.projectiles()` plus the own predicted shots, then calls `replay.clientWorld(render_world, ...)`. That leads to `RecordingSession::clientWorld` and `Recorder::recordPresentedWorld` (`replay/recording_session.cpp:226-231`), which samples every `k_low_period_ticks` = 5 ticks at low fidelity.
- **Why remote rounds start late.** `RemoteProjectileReconstructor` (`client/remote_projectile_reconstructor.hpp`) creates a remote round only when its reliable `k_fire` arrives, then steps it up to the client's present. So the round's first recorded state is already far down its path. A round whose life ends during that catch-up is never published, so no world record holds it.
- **What a fire and an end event carry.** Game events are recorded in both roles: `isRecordedMessage` returns true for `MessageType::k_game_events` (`replay/stream_memory.cpp:23-38`).
  - `NetGameEvent` (`net/game_events.hpp:43-55`): a `k_fire` carries `tick`, `owner`, `projectile_id`, `weapon`, `position` (the muzzle, `FireEvent::position`, `state/events.hpp:184`) and the launch `velocity`.
  - `k_despawn` and `k_explosion` carry `tick`, `projectile_id`, `weapon` and `position` (the impact or blast point, `DespawnEvent::position`, `state/events.hpp:220`).
  - `decodeGameEvents(datagram)` decodes a batch (`net/game_events.hpp:140`).
- **How the viewer gets its worlds.**
  - `ReplayReader::worldAt` (`replay/reader.hpp`) returns `interpolateWorld(a, b, f)` between the two bracketing world records. `interpolateWorld` (`replay/interpolate.hpp`, `.cpp`) keeps "Agents and projectiles only in `a` unchanged; those only in `b` are absent". It is the only production caller of that rule.
  - The viewer draws `worldAt`'s projectiles through `SpoolPublisher::publish` (`session/session_feed.hpp`). Nothing on the replay path reconstructs rounds from events.
- **Where a file is opened.** `src/unbound/app/main.cpp:665` runs `replay_reader.emplace(unbound::replay::decodeReplay(readReplayFile(net.replay_path)))`, the single open path for the interactive replay and `--capture`.
- **Chain and codec helpers.**
  - `replay/replay_codec.hpp`: `DecodedReplay`, `decodeReplay`, `encodeHeader`, `encodeRecord`, `ChainDecoder::feed`.
  - The world payload is `serializeWorldState(world, k_full | k_loadouts | k_presentation, &presentation)` (`replay/recorder.cpp:66-75`). A delta is `encodeByteDelta(previous_full, full)` (`sync/byte_delta.hpp:28`).
  - The world is decoded back by `deserializeWorldState(full, nullptr, &presentation)` (`replay/reader.cpp:116`).
- **Projectile fields.** `ProjectileState` (`unbound/state/projectile.hpp`) carries `spawn.id`, `owner`, `owner_team`, `spawn_timestamp`, `weapon`, and `live.position`, `prev_position`, `velocity`, `motion` and the other live fields. `isBeamProjectile(weapon::projectile(w))` (`unbound/common/weapon/projectile_properties.hpp:91`, inline namespace `unbound::common`) is true for the railgun slug only. Its renderer convention (`render/visuals.hpp` `beamMuzzleFromFlight`) already draws a beam from its muzzle, so beams are left alone.
- **Rounding helper.** `lerpPoint(a, b, f)` (`unbound/common/interp.hpp:23`) rounds each axis to the mm with `llround`.
- **Wire limits.** `k_max_wire_coordinate_mm` and `k_max_wire_speed_mm_s` are both `1 << 31` (`sync/serialization.hpp:54-58`).
- **Status and related issues.** STATUS: `docs/status/network.md` "Replay, spectating, kill-cam".
  - ISSUE 26-11-05-03 (`low-26-11-05-03-trail-starts-mid-barrel.md`) is the renderer side of a trail start. It is related and not closed here.
  - ISSUE 26-09-30-43 (`low-26-09-30-43-replay-record-gaps.md`) is not touched.
- **The existing test that pins today's rule.** `src/unbound/replay/interpolate_test.cc` `ProjectilesFollowTheSameRules` asserts that projectile 9, only in `worldB()`, is absent at f = 0.5. Its `spawn_timestamp` is the default tick 0, so the new rule would show it.

### Measured (probes `generated/probe/backfill-1/` and `generated/probe/backfill-2/`, BASE `6b5ab5442618faacaa68806bb5fac632748e306e`, both sanity lines passed)

The probes ran over the six 12-02 client-low files in `replays/` and two 12-01 server-low files.

- **Remote rounds first seen late (client files):**
  - Gap from `k_fire` tick to first sighting: p50 11-14 ticks, max 18.
  - Distance from the `k_fire` muzzle at first sighting: p50 15.7-19.5 m for slow weapons; 65-160 m for the fast ones (weapon values 5, 6, 7, 12, 13, 14).
  - 100 % of seen non-beam remote rounds have a `k_fire` whose tick equals the round's `spawn_timestamp`. Own rounds: 2 mismatches out of 529 in one file.
- **Own rounds:**
  - In client files: gap 0-4 ticks (the low-fidelity period), max 25 in `ubd_rabbit_hole`. Distance p90 17-42 m for fast weapons. This is what the `interpolateWorld` rule covers.
  - In server-low files: distance p50 0.9-1.4 m.
- **Remote rounds never in any world record:** 11, 66, 317, 412, 432 and 1541 per file (the last against 1856 seen).
  - `k_despawn`/`k_explosion` found for 65/66 in one file and 100 % in the others.
  - No end position is (0,0,0).
  - Fire-to-end span: p50 2-7 ticks, max 22.
- **Muzzle against the drawn body.** The recorded `k_fire` muzzle sits at the same offset from the owner's recorded body for remote shooters as for the exact own body. p90 of remote minus p90 of own: -0.18 to +0.56 m across all six files. So the server's muzzle matches the drawn shooter, and the plan anchors on it.
- **Cost and byte stability.**
  - Decoding plus re-serializing every world of the largest file (32 226 worlds, 11.6 MB): 40 + 60 ms.
  - `serializeWorldState(deserializeWorldState(bytes))` reproduced the recorded bytes for every world of all eight files.
- **Tick order.** World ticks are not strictly increasing in client files: 1469 decreases in `20261202-203218-ubd_rabbit_hole`, 0-2 in the others. The back-fill rule below is defined per record tick, so it needs no ordering.

## Design

### Modules, files, dependencies

- `replay` (all new code lives here, in new leaf files):
  - `src/unbound/replay/round_backfill.hpp`, `round_backfill.cpp`: new target `//src/unbound/replay:round_backfill`. Deps: `:codec`, `:format`, `//src/unbound/net:game_events`, `//src/unbound/net:messages`, `//src/unbound/sync:byte_delta`, `//src/unbound/sync:serialization`, `//unbound/common:interp`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/common:weapon`, `//unbound/state:agent_presentation`, `//unbound/state:world`. Every edge is replay -> sync, net, state or common, all allowed in `scripts/dependency_rules.txt` (lines 818-824 and `replay -> common`). No new package edge.
  - `src/unbound/replay/replay_enrich_main.cpp`: new `cc_binary` `//src/unbound/replay:replay_enrich`, deps `:codec`, `:format`, `:round_backfill`.
  - `src/unbound/replay/interpolate.hpp` (Doxygen) and `interpolate.cpp` (rule); `:playback` gains the dep `//unbound/common:weapon`.
- `app`:
  - `src/unbound/app/main.cpp:665` wraps the decode in `backfillRounds(...).replay` and prints one line.
  - `src/unbound/app/BUILD.bazel`: target `main` gains `//src/unbound/replay:round_backfill`. app -> replay is already allowed.
- No threads involved. The pass runs on the main thread before the window opens (100 ms measured on the largest file).
- No config keys, bindings or KEYS.md change. No wire, snapshot or replay-format change.

### Numbers

- `k_backfill_max_span_ticks = 50` (500 ms), in `round_backfill.hpp`. This is an engineering choice: about twice the largest measured gap (25 ticks, own, `ubd_rabbit_hole`) and span (22 ticks, unseen remote, `raindance_ta`). A longer gap is not network catch-up, and is left alone.
- One tick is `k_physics_tick_ns` (10 ms).

### The back-fill rule (what the code implements; the Doxygen below repeats it as the contract)

1. **Fires.** Scan every `k_message` in file order.
   - Skip a payload whose `messageType` is not `k_game_events` or that `decodeGameEvents` rejects.
   - Each `k_fire` is keyed by `projectile_id`; the first in file order wins.
   - Each `k_despawn` or `k_explosion` is an end candidate for its `projectile_id`.
2. **Worlds.**
   - Feed every record through one `ChainDecoder`. Each rebuildable world record (a `k_world_key`, or a `k_world_delta` after one) is deserialized with its presentation.
   - Orphan deltas take no part and stay byte-identical.
3. **Anchors.** For each `k_fire` F with T0 = F.tick and p0 = F.position, whose weapon is not a beam kind:
   - **Seen.** Let S be the first world record in file order whose world holds a projectile with id F.projectile_id. Let R1 be that projectile and Ta = S's world tick.
     - Eligible when R1.spawn.spawn_timestamp == T0 and 0 < Ta - T0 <= k_backfill_max_span_ticks ticks.
     - Then pa = R1.live.position, and the template is R1.
   - **Unseen.** No world record holds that id. Let E be the first end candidate in file order with that id and E.tick >= T0, and Ta = E.tick.
     - Eligible when 0 < Ta - T0 <= the cap.
     - Then pa = E.position, and the template is built from F: `spawn = {id, owner, owner_team, spawn_timestamp = T0, weapon = F.weapon}`. `owner_team` is the owner agent's `spawn.team_id` in the record being written to, else 0.
4. **Insertion.** For each eligible anchor, take every rebuildable world record W with T0 <= W.tick < Ta whose world holds no projectile with that id. Append to W a copy of the template with:
   - `live.position = lerpPoint(p0, pa, (W.tick - T0) / (Ta - T0))`.
   - `live.prev_position = lerpPoint(p0, pa, (max(W.tick - 1 tick, T0) - T0) / (Ta - T0))`.
   - `live.velocity`: per axis `llround((pa - p0)_mm * 1e9 / (Ta - T0)_ns)` mm/s, clamped to ±`k_max_wire_speed_mm_s`.
   - `motion = k_free`, `should_despawn = false`, `armed_remaining_ns = 0`, `attached_agent = 0`, `attach_offset = {}`, `left_map_at = nullopt`, `shockwave_hits = {}`, and `scratch` default.
   - Rounds inserted into one W are appended after its existing projectiles in ascending id.
5. **Re-encoding.**
   - Each W that gained a round is re-serialized as `serializeWorldState(world, k_full | k_loadouts | k_presentation, &its decoded presentation)`. Every other world keeps its full bytes.
   - Then the world chain is rewritten in place, in file order:
     - A `k_world_key` keeps its kind, and its payload becomes its full bytes.
     - A `k_world_delta` keeps its kind, and its payload becomes `encodeByteDelta(previous world record's full bytes, its full bytes)`, both after the rewrite.
     - A delta whose own world and whose predecessor's world are both unchanged keeps its payload byte for byte, because the encoder is deterministic.
   - Every non-world record, the header and `truncated` are unchanged in kind, time, order and payload.
6. **Idempotence.** After one pass every anchor's first sighting is the first record at or after T0, so a second pass inserts nothing.

### The interpolation rule

In `interpolateWorld(a, b, f)` with 0 < f < 1 and `b.tick > a.tick`:
- **Which rounds are added.** Every projectile P of `b` qualifies when all of these hold:
  - its id is not in `a`;
  - `P.live.motion == k_free`;
  - `!isBeamProjectile(weapon::projectile(P.spawn.weapon))`;
  - `P.spawn.spawn_timestamp <= out.tick`.
- **Its state.** Each qualifying P is appended to `out.projectiles` after `a`'s, in `b`'s order, as a copy of P. `live.position` is per axis `llround(P_mm - P.velocity_mm_s * (b.tick - out.tick)_ns / 1e9)`, and `prev_position` equals that position.
- **Unchanged cases.** When `b.tick <= a.tick` (a reset lies between) no such round is added, as before. Every other rule of `interpolateWorld` is unchanged.

After a back-fill, a client-low file's first inserted record carries the chord velocity, so this rule extends the straight muzzle-to-sighting line back to the spawn tick.

### Public API sketch

`src/unbound/replay/round_backfill.hpp`:

```cpp
namespace unbound::replay {

/// \brief The longest fire-to-anchor span, in ticks, that `backfillRounds` fills (500 ms).
inline constexpr std::int64_t k_backfill_max_span_ticks = 50;

/// \brief What one `backfillRounds` call changed.
struct BackfillStats {
    std::size_t seen_rounds = 0;      ///< anchors on a later first sighting that got >= 1 insert
    std::size_t unseen_rounds = 0;    ///< anchors on an end event that got >= 1 insert
    std::size_t insertions = 0;       ///< projectile copies appended over all world records
    std::size_t records_rewritten = 0;  ///< world records whose world gained a round
};

/// \brief A back-filled replay and what changed.
struct BackfillResult {
    DecodedReplay replay;
    BackfillStats stats;
};

/// \brief Inserts every late or never-recorded round into the world records between its recorded
///   `k_fire` and its first sighting (or its end event), flying straight from the muzzle. Pure.
/// \detail Fires and ends: every `k_message` whose payload is a `k_game_events` datagram that
///   `decodeGameEvents` accepts contributes its events; others are skipped without error. Per
///   projectile id the first `k_fire` in file order counts; a fire whose weapon is a beam kind
///   (`isBeamProjectile(weapon::projectile(weapon))`) or `k_none` is never back-filled.
///   Worlds: the rebuildable world records (a `k_world_key`, or a `k_world_delta` after one, in
///   file order through one ChainDecoder); orphan deltas and input records take no part.
///   With T0 = fire tick and p0 = fire position, a fire is anchored:
///   - seen: when some world record holds a projectile with its id, on the first such record in
///     file order (tick Ta, the projectile R1 there); only when R1's `spawn_timestamp == T0`;
///   - unseen: when no world record holds its id, on the first `k_despawn` or `k_explosion` in
///     file order with that id and tick >= T0 (tick Ta, its position); no such event: no anchor.
///   An anchor with Ta - T0 <= 0 or Ta - T0 > k_backfill_max_span_ticks ticks inserts nothing.
///   Every rebuildable world record W with T0 <= W.tick < Ta whose world holds no projectile with
///   that id gets one copy appended (after its existing projectiles, ascending id among the
///   copies W receives): the seen anchor's R1, or for an unseen anchor a projectile with id,
///   owner, weapon and spawn_timestamp = T0 from the fire and owner_team = the owner agent's team
///   in W (0 when W lacks the owner); in both cases position = lerpPoint(p0, pa, (W.tick - T0) /
///   (Ta - T0)), prev_position = the same at max(W.tick - 1 tick, T0), velocity per axis
///   round((pa - p0) / (Ta - T0)) in mm/s clamped to +-k_max_wire_speed_mm_s, motion k_free,
///   should_despawn false, armed_remaining_ns 0, attached_agent 0, attach_offset zero,
///   left_map_at empty, shockwave_hits empty, scratch default. pa is R1's position (seen) or the
///   end event's position (unseen).
///   Output: same header, `truncated`, record count, kinds, times and order. A changed world is
///   re-serialized with `k_full | k_loadouts | k_presentation` and its decoded presentation; the
///   world chain is re-encoded so every key holds its world's full bytes and every delta is
///   `encodeByteDelta` against the previous world record's full bytes; a world record whose world
///   and predecessor are unchanged, and every other record, keeps its payload byte for byte.
///   A replay with nothing to fill comes back equal to the input with all stats 0. Applying it
///   to its own result inserts nothing (stats all 0).
/// \throws std::runtime_error when a world delta does not decode against its base or a world
///   does not deserialize (the ChainDecoder / deserializeWorldState errors), as ReplayReader does.
[[nodiscard]] BackfillResult backfillRounds(DecodedReplay replay);

}  // namespace unbound::replay
```

`src/unbound/replay/interpolate.hpp`: replace the sentence "Agents and projectiles only in `a` are kept unchanged; those only in `b` are absent." with:

```cpp
///   Agents and projectiles only in `a` are kept unchanged; agents only in `b` are absent. A
///   projectile only in `b` is absent, except when b.tick > a.tick, it is `k_free`, its weapon is
///   not a beam kind (`isBeamProjectile(weapon::projectile(weapon))`) and its `spawn_timestamp`
///   is at or before the result's tick: then it is appended after a's projectiles (in b's order)
///   as b's copy with `position` = b's position minus b's velocity times (b.tick - result tick),
///   each axis rounded to the mm, and `prev_position` = that position.
```

`replay_enrich` (`replay_enrich_main.cpp`, Doxygen on `main`):

```cpp
/// \brief `replay_enrich IN OUT`: reads IN, writes `encodeHeader` plus `encodeRecord` of every
///   record of `backfillRounds(decodeReplay(IN)).replay` to OUT (IN == OUT allowed: IN is read
///   whole first), prints `replay_enrich: <seen_rounds> seen, <unseen_rounds> unseen,
///   <insertions> insertions, <records_rewritten> records` to stdout and exits 0. An unreadable
///   or invalid IN, a back-fill error or an unwritable OUT prints `replay_enrich: <path>:
///   <reason>` to stderr and exits 1 (OUT is not created or left partial on a read or back-fill
///   error); any other argument count prints `usage: replay_enrich IN OUT` to stderr and exits 2.
int main(int argc, char** argv);
```

`main.cpp:665` becomes, in effect:
`BackfillResult filled = backfillRounds(decodeReplay(readReplayFile(path)));`
then `std::printf("[replay] back-filled %zu rounds (%zu insertions)\n", seen + unseen, insertions)` and `replay_reader.emplace(std::move(filled.replay))`. A back-fill throw takes the existing `replay: <path>: <what>` / return 1 branch.

### Blast radius

| Changed file | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) | Edit |
|---|---|---|---|
| `replay/round_backfill.hpp/.cpp` | `//src/unbound/replay:round_backfill` (new) | 0 before this plan; `app:main` after | new leaf |
| `replay/replay_enrich_main.cpp` | `//src/unbound/replay:replay_enrich` (new binary) | 0 | new |
| `replay/interpolate.hpp/.cpp` | `//src/unbound/replay:playback` | 83 | Doxygen + rule; its own step |
| `replay/interpolate_test.cc` | `:interpolate_test` | 0 | retarget one assertion |
| `replay/BUILD.bazel` | — | — | two new targets, one dep |
| `app/main.cpp`, `app/BUILD.bazel` | `//src/unbound/app:main` | 6 | one call, one dep |

- Size: 9 files, 2 modules (replay, app), about 60-90 coder turns. No other open plan edits these files (`grep` of `docs/plans/`).
- `interpolate.hpp` is the one widely included header (83 rdeps). Its edit is a Doxygen-only header change in a step of its own (step 1).

### Derived data

- Snapshot version (84), kernel identity hashes and `k_replay_format_version` (9): unchanged. No serialized field changes, and STATUS's version block stays as is.
- Recordings on disk are not rewritten. Only `replay_enrich` writes a new file, on demand.
- No hold tables, layouts or baked maps are involved. No relation tests are touched.

## Acceptance criteria

1. `src/unbound/replay/round_backfill.hpp` declares `k_backfill_max_span_ticks`, `BackfillStats`, `BackfillResult` and `backfillRounds` with the Doxygen of the sketch. `//src/unbound/replay:round_backfill` builds and its deps are the listed ones (`python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass).
2. For a client-role replay in which a remote round first appears n ticks after its `k_fire` (0 < n <= 50 ticks), every world record with a tick in [T0, T0 + n) holds that round after `backfillRounds`. Its position lies on the segment from the `k_fire` position to the first-sighting position, at the record's time fraction (±1 mm per axis). This holds for every non-beam weapon, both fidelities and both roles.
3. A round with a `k_fire` and an end event but no world record holds the same between T0 and the end tick, on the muzzle-to-end segment.
4. Beam-kind rounds, rounds whose `k_fire` tick differs from their `spawn_timestamp`, rounds without a `k_fire`, unseen rounds without an end event, and spans of 0 or more than `k_backfill_max_span_ticks`: no record changes.
5. A replay with nothing to fill returns byte-identical records with zero stats. `backfillRounds` on its own output returns zero stats.
6. Every record of the output that is not a world record is identical to the input's (kind, time, order, payload). `ReplayReader` built from the output answers `start`, `end`, `convergentAt`, `oneShotsBetween` and `viewerAt` as it does for the input.
7. `interpolateWorld` shows a `k_free`, non-beam projectile that is only in `b` from its spawn tick on, at b's position minus b's velocity times the time remaining to b. It still hides a beam kind, a non-free one, one spawned after the result tick, and every b-only round when `b.tick <= a.tick`.
8. `./play --replay FILE` and `./play --replay FILE --capture DIR` open the back-filled replay. `main.cpp` calls `backfillRounds` exactly once, at the decode site, and prints the `[replay] back-filled` line.
9. `bazel run //src/unbound/replay:replay_enrich -- IN OUT` writes a file that `replay_info OUT` reads with the same `kind` counts as IN, except that world-delta byte counts may differ. Wrong argument count: exit 2; unreadable IN: exit 1.
10. `tools/run_tests.sh` is green. `interpolate_test.cc`'s `ProjectilesFollowTheSameRules` keeps its intent (a round spawned after the interpolated tick stays absent).

## Test contract

Tests are written from `round_backfill.hpp` and `interpolate.hpp` only. Build replays with `Recorder` (both roles; `recordServerTick` with `messages` carrying `encodeGameEvents` datagrams, or `beginClientTick` + `recordReceivedMessage` + `recordPresentedWorld`), then `DecodedReplay{header, recorder.takeRecords()}`. Read results back through `ReplayReader` or `ChainDecoder` + `deserializeWorldState`.

`backfillRounds`:
- **Seen-late classes.**
  - Gap n in {1, 7, 50} ticks inserts into every record with tick in [T0, T0+n).
  - Gap 51 inserts nothing.
  - Gap 0 (the round is in the record at its spawn tick) inserts nothing.
- **Position.**
  - The inserted position at a record of tick T0 equals the `k_fire` position (±1 mm).
  - At a record halfway between, the midpoint (±1 mm).
  - Velocity equals the chord velocity (±1 mm/s per axis).
  - `motion` is `k_free` even when the first sighting is `k_stuck` or `k_attached`.
- **Unseen classes.**
  - With `k_despawn`, and separately with `k_explosion`: inserted on the muzzle-to-end segment.
  - No end event: nothing.
  - An end event with tick < T0 is ignored: if no other end event qualifies, nothing.
  - Two end events: the first in file order at or after T0 counts.
  - `owner_team` equals the owner's team in the record, and 0 when the record lacks the owner.
- **Exclusions.** Each of these leaves the records unchanged:
  - a beam-kind weapon;
  - `spawn_timestamp != k_fire` tick;
  - no `k_fire`;
  - an undecodable `k_game_events` payload (no throw);
  - an orphan delta before the first key (its payload unchanged).
- **Duplicates.** Two `k_fire` events with the same id: the first counts.
- **Records that already hold the round.** A record that already holds the id is not given a second copy.
- **Ordering in one record.** Several rounds inserted into one record come after the existing projectiles, in ascending id.
- **Chain integrity.** After a back-fill, every world record decodes through `ChainDecoder`. An untouched record before the first change keeps its payload bytes. Keys stay keys and deltas stay deltas.
- **Stats.** `seen_rounds`, `unseen_rounds`, `insertions` and `records_rewritten` match the scenario's counts.
- **Idempotence and identity.** The second application yields zero stats. With no rounds at all, the output records equal the input.
- **Error.** A delta corrupted so that it does not decode against its base throws `std::runtime_error`.

`interpolateWorld` (new rule; existing cases unchanged):
- **Qualifying round.** A b-only `k_free` non-beam round with `spawn_timestamp` = a.tick is present at f = 0.5 at b.position - b.velocity × (b.tick - mid tick) (±1 mm), with `prev_position == position`.
- **Spawn time.**
  - `spawn_timestamp` one tick after the result tick: absent.
  - `spawn_timestamp` exactly at the result tick: present.
- **Other exclusions.**
  - A beam kind: absent.
  - `k_stuck`: absent.
  - `b.tick <= a.tick`: absent.
  - f <= 0 returns `a` exactly, and f >= 1 returns `b` exactly (unchanged).
- **Ordering.** Appended after a's projectiles in b's order.

Smoke scenario:
1. Record a client-role, low-fidelity replay of a remote shooter at a fixed position. Its round first appears in `recordPresentedWorld` 12 ticks after a `k_fire` that `recordReceivedMessage` delivered.
2. `backfillRounds` it, and build a `ReplayReader` from the result.
3. Expect:
   - `worldAt` at the fire tick's recording time holds the round within one tick's travel of the `k_fire` position.
   - At every 10 ms step up to the first sighting, the round is on the muzzle-to-sighting line.
   - From the first sighting on, the round equals the un-back-filled reader's.

Do not test:
- the value of `k_backfill_max_span_ticks` beyond the 50/51 boundary above;
- exact byte counts of re-encoded deltas;
- the `[replay]` print text;
- `main.cpp`;
- `replay_enrich`'s output text beyond its exit codes;
- timings.

## Playtest steps

P-NET-42 (replay rounds leave the muzzle):
1. `bazel build //src/unbound/app:main //src/unbound/replay:replay_enrich`, then `./play --replay replays/20261202-211148-ubd_drop-client-low.ubreplay`. 3D at 1280x720 is fine.
2. Follow a remote player who fires the chaingun or the disc launcher, first person and third person (Keypad . / Keypad 3). Play at 25 % speed (Keypad -).
   - Correct: each round starts at that player's drawn gun and flies out from there. Shots that used to be invisible (close-range chaingun hits) now show briefly.
   - Wrong: rounds still pop into existence 15-120 m ahead of the gun.
   - Over-corrected: rounds visible before the shot, rounds standing still at the gun, or rounds lingering at an impact after it ended.
3. Do the same with the own viewer (the file's player) in a server-low file: `replays/20261201-150522-katabatic_t2-server-low.ubreplay`.
4. `bazel run //src/unbound/replay:replay_enrich -- $PWD/replays/20261202-211148-ubd_drop-client-low.ubreplay $PWD/generated/enriched.ubreplay` prints the stats line. `./play --replay generated/enriched.ubreplay` looks the same as step 2.

## Sequencing

1. **`interpolate` rule.**
   - Edit `interpolate.hpp` (Doxygen, as in the sketch) and `interpolate.cpp` (the rule; `#include "unbound/common/weapon/projectile_properties.hpp"` and `weapons.hpp`).
   - Add `//unbound/common:weapon` to `:playback`'s deps.
   - Retarget `interpolate_test.cc` `ProjectilesFollowTheSameRules`: give projectile 9 in `worldB()` a `spawn_timestamp` equal to `worldB().tick`, so it stays absent at f = 0.5 as the test intends.
   - Commit alone (83 rdeps). Builds and tests green on its own.
2. **`round_backfill`.** Add `round_backfill.hpp/.cpp` and its `cc_library` in `replay/BUILD.bazel`. Commit. Nothing uses it yet; green.
3. **`replay_enrich`.** Add `replay_enrich_main.cpp` and its `cc_binary` (place it next to `replay_info`, with a one-line comment as `replay_info` has). Commit.
4. **Open path.** Add `//src/unbound/replay:round_backfill` to `//src/unbound/app:main`'s deps, and change `main.cpp:665` as described. Commit.
5. Run `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` and `tools/run_tests.sh`.

Steps 2-3 can run in parallel with any plan not touching `src/unbound/replay/BUILD.bazel`. Step 4 touches `app/main.cpp`; no open plan edits it today.

## Out of scope / follow-ups

- **This is the first of the plans from `docs/backlog/improve-recordings.md`.** The others are independent of this one:
  - `PLAN-spectator-pov-hud` (bullets 2 and 3);
  - `PLAN-spectator-speed-hud-keys` and `PLAN-spectator-free-fly-keys` (bullet 4).
- **Live spooling, rewind and kill-cam buffers** (`ReplayReader` fed by `append`) are not back-filled, because the pass needs the whole file. That is `PLAN-live-rounds-backfill` (draft).
- **Rounds that fall entirely between two low-fidelity records** (span shorter than the gap to the next record) still draw nothing. Fixing that needs world records at new times, or a round ledger on the replay publisher.
- **Client recordings whose world tick runs backwards** (1469 times in `20261202-203218-ubd_rabbit_hole-client-low`) are a finding for an issue. The back-fill does not depend on tick order.
- **The low-fidelity server plus high-fidelity client merge** ("enrich a low server-side recording with a high local one") reuses `replay_enrich` as its entry point. It is its own plan.
- **ISSUE 26-11-05-03**: the trail starting mid-barrel is a renderer question and stays open.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input class is defined).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result: backfill-1 and backfill-2, BASE `6b5ab544`, sanity lines passed; derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-NET-42 is free; 26-11-05-03, 26-09-30-43 and 26-12-06-03 exist); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius is filled in; the shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants hold: no sim, kernel or serialized-field change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions are empty.
