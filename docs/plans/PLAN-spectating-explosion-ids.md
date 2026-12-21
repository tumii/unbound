# PLAN-spectating-explosion-ids: a drawn explosion carries its owner and round id

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "spectator: ... only see the things your team knows of"
Concept sources: guidance/unbound - hud.csv row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; runway `PLAN-RUNWAY-spectating.md` decision D12 (an explosion is known when its linked round or mine is known, its owner is known, or its centre lies inside a detection sphere).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A team watcher must not see an enemy explosion its team does not know of (D12). K1's lookup `explosionShown(knowledge, projectile_id)` needs the round id of the blast. The explosions the client draws (`WorldState::explosions`, `Explosion`) carry only position, weapon and start tick, on every path: the local game, the listen host, a joiner's snapshots and a joiner's remote explosion feed.

This plan gives `Explosion` the `owner` and `projectile_id` its `ExplosionEvent` already has. They are filled wherever an `Explosion` is made, and carried in the snapshot. That is a snapshot layout change. The developer decided on 2026-12-21 to take it on this branch: the snapshot version goes up, the kernel hashes are re-pinned, and older replays stop loading.

## Scope

- In:
  - two new members on `Explosion`;
  - every place that makes an `Explosion` fills them;
  - snapshot encode and decode;
  - `k_snapshot_format_version` 87 → 88;
  - both kernel identity hashes re-pinned.
- Out:
  - Using the ids: the round-knowledge step is K2b, the scene filter K2c.
  - Wire messages (`net/messages.hpp`, `NetGameEvent`): the `k_explosion` game event already carries owner and projectile id.
  - Rubber patches (`RubberPatch`), which keep their shape.

## Current state (read at a74a940bb on `feature/spectating`)

**`unbound/state/explosion.hpp`** (`//unbound/state:explosion`, 761 dependents): `struct Explosion { Vec3Point<ExactLength> position; weapon::WeaponType source_weapon; TickPoint spawn_timestamp; }`. It has no `operator==`.

**`ExplosionEvent`** (`unbound/state/events.hpp:200`) holds `{tick, owner, projectile_id, weapon, position}`.

**Where an `Explosion` is made:**
- `src/unbound/physics/world_step.cpp:901-940`, a round's blast:
  - `explosion.position = p.live.position`, `spawn_timestamp = next.tick`;
  - the event is `ExplosionEvent{next.tick, p.spawn.owner, p.spawn.id, ...}`;
  - pushed to `next.explosions`.
- `world_step.cpp:978-998`, a mine's blast: the event's id is `deployableProjectileId(mine.spawn.id, 0)` and its owner `mine.spawn.owner`.
- `src/unbound/physics/flag_step.cpp:430`: a local `Explosion` built from an `ExplosionEvent` to push a flag. It is not stored in the world.
- `src/unbound/client/remote_explosion_feed.cpp:49-53` (`ingest`): `Explosion` from a received `NetGameEvent e` (position, weapon, tick); `e.owner` and `e.projectile_id` are at hand. `RemoteExplosionFeed::lead(projectile_id, predicted)` (`remote_explosion_feed.hpp:53`) stores `predicted` as given.
- `src/unbound/session/client_session.cpp:578-583` builds the `predicted` passed to `lead` from an `ExplosionEvent detonation`.

**Snapshot** (`src/unbound/sync/serialization.cpp`):
- `putExplosion` (line 1205) writes position, weapon byte and tick;
- `getExplosion` (line 1240) reads them back;
- records are keyed by `spawnRecordKeys` over the spawn times (line 1396).
- `k_snapshot_format_version = 87` (`src/unbound/sync/serialization.hpp:44`).

**Kernel hashes** (`src/unbound/physics/kernel_identity_test.cc:69` and the ski-lock constant next to it): STATUS "Current versions" says they change "with sim behaviour, snapshot layout or any snapshot version bump". The last bump (commit 679f7b885) changed only `serialization.hpp` and the two constants.

## Design

1. **`Explosion` gains two members, last:**
   - `std::uint64_t owner = 0;`, the agent whose round or mine blew up (`ExplosionEvent::owner`);
   - `std::uint64_t projectile_id = 0;`, the `ExplosionEvent::projectile_id` (a round's `spawn.id`, or for a mine `deployableProjectileId(mine.spawn.id, 0)`).

   Appending them last keeps every designated initialiser valid.
2. **Every place that makes an `Explosion` fills them from the same values as its event:**
   - `world_step.cpp` at both sites: `p.spawn.owner` and `p.spawn.id`; `mine.spawn.owner` and `deployableProjectileId(mine.spawn.id, 0)`.
   - `flag_step.cpp:430`: `event.owner` and `event.projectile_id`.
   - `remote_explosion_feed.cpp` `ingest`: `e.owner` and `e.projectile_id`.
   - `RemoteExplosionFeed::lead` sets the stored copy's `projectile_id` to its `projectile_id` argument and keeps the caller's `owner`.
   - `client_session.cpp:580` fills `.owner = detonation.owner` and `.projectile_id = detonation.projectile_id`.
3. **Snapshot:**
   - `putExplosion` appends `putU64(owner)` and `putU64(projectile_id)` after the tick;
   - `getExplosion` reads them in the same order (every value is valid);
   - record keys are unchanged.
   - `k_snapshot_format_version` = 88.
4. **Kernel hashes:** run `//src/unbound/physics:kernel_identity_test`, which prints the computed hash on a mismatch, and pin both new values. The test's own second run tells a deliberate change from nondeterminism.
5. **Size:** 16 bytes more per explosion record. Explosions stay in the world only for their fade window, so a snapshot carries a few records at most.

The sim reads neither member. `world_step` writes them, and `applyExplosionForce` and the payloads do not change, so the simulation's behaviour is unchanged. The hashes move only because the hashed snapshot layout and version byte change.

### Public API sketch

```cpp
// unbound/state/explosion.hpp
struct Explosion {
    Vec3Point<ExactLength> position;
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    TickPoint spawn_timestamp = tickFromNanos(0);
    /// The agent whose round or mine made this blast (ExplosionEvent::owner); 0 when unknown.
    std::uint64_t owner = 0;
    /// The blast's ExplosionEvent::projectile_id: the round's spawn.id, or for a mine
    /// deployableProjectileId(mine.spawn.id, 0). The id unbound/kinematics/round_knowledge.hpp's
    /// explosionShown looks up.
    std::uint64_t projectile_id = 0;
};
```

`RemoteExplosionFeed::lead`'s `\detail` gains: "The stored copy's `projectile_id` is `projectile_id`; every other field is `predicted`'s."
`ingest`'s `\detail` gains: "Each Explosion it adds carries the event's `owner` and `projectile_id`."

The contract the tester pins:
- Every `Explosion` that `stepWorld` appends to `WorldState::explosions` has `owner` and `projectile_id` equal to the `ExplosionEvent` it emits for that blast. That event has the same tick and position (`WorldStepEvents::explosions`).
- Snapshot round trip keeps both members.

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `unbound/state/explosion.hpp` | `//unbound/state:explosion` | 761 |
| `src/unbound/sync/serialization.hpp` (the constant) | `//src/unbound/sync:serialization` | not counted; a value change only |
| `src/unbound/client/remote_explosion_feed.hpp` (Doxygen only) | `//src/unbound/client:remote_explosion_feed` | comment only |

The 761-dependent header change is additive (two defaulted members) and is the first step alone.
Files:
- `explosion.hpp`;
- `world_step.cpp` and `flag_step.cpp`;
- `remote_explosion_feed.hpp` and `.cpp`;
- `client_session.cpp`;
- `serialization.cpp` and `.hpp`;
- `kernel_identity_test.cc`.

That is 9 files in state, physics, client, session and sync. Every edit is one to four lines. About 30 to 50 coder turns, most of it build time.

### Derived data

- **Snapshot version** 87 → 88: every replay recorded before stops loading ("a replay from another version or snapshot fails to load", STATUS). No replay is committed to the repo (`git ls-files` has no `.replay.ubd`).
- **Kernel hashes:** both re-pinned in this plan.
- **STATUS "Current versions"** names 87 and both hashes; the orchestrator updates them at the merge.
- **The runway's branch rule** "Kernel hash must stay as on main" is lifted for this piece by the developer's decision; the orchestrator records it in the runway.
- **The game version** is cut at the branch end (runway "Branch end").
- Tests that pin explicit snapshot byte counts that include explosions change with the layout. The coder lists them under "Tests I rewrote or deleted".

## Acceptance criteria

1. `Explosion` has `owner` and `projectile_id` as sketched, after `spawn_timestamp`.
2. In a `stepWorld` tick where a round blows up and one where a mine blows up, the appended `Explosion` and the emitted `ExplosionEvent` agree on `owner`, `projectile_id`, position and tick.
3. `RemoteExplosionFeed::explosions()` entries from `ingest` carry the event's owner and id, and an entry from `lead(id, predicted)` carries `id`.
4. A `WorldState` with explosions of distinct owners and ids survives serialize then deserialize with both members equal.
5. `k_snapshot_format_version == 88`, and `kernel_identity_test` passes with the re-pinned constants. The commit message names both new hash values.
6. `bazel test //...` is green.

## Test contract

- **`stepWorld`:** a disc round meeting the ground, and a hover mine triggered by an enemy. Assert that `next.explosions.back()` and the tick's `ExplosionEvent` agree on `owner` and `projectile_id` (relation, not literal ids).
- **`RemoteExplosionFeed`:**
  - `ingest` of one `k_explosion` `NetGameEvent`: the entry's `owner` and `projectile_id` equal the event's.
  - `lead(id, predicted)` with `predicted.projectile_id` different from `id`: the entry carries `id`.
  - `lead` then `ingest` of the same id within `k_led_explosion_match_mm`: one entry, carrying the led one's fields.
- **Snapshot:**
  - round trip of explosions with owner and id at 0, at a mid value, and at `UINT64_MAX`;
  - a deployable-flagged id (`deployableProjectileId(n, 0)`) survives unchanged;
  - a version-87 header is refused (the existing version check; one case).
- **Smoke:** a local `GameServer` match tick with a disc blast. The serialized and deserialized world's explosion has the shooter's id as `owner`, and `explosionShown` (K1) on a `RoundKnowledge` holding a known entry with that `projectile_id` returns true.
- **Must not be tested:** the hash values themselves beyond `kernel_identity_test`, and record byte layouts beyond the round trip.

## Playtest steps

None: nothing visible changes.

## Sequencing

1. `unbound/state/explosion.hpp`: the two members. Build `//unbound/state:explosion` (the recompile of its dependents comes with step 5's full build).
2. `world_step.cpp` and `flag_step.cpp`. Build `//src/unbound/physics/...`.
3. `remote_explosion_feed.hpp/.cpp` and `client_session.cpp:580`. Build `//src/unbound/client/...` and `//src/unbound/session/...`.
4. `serialization.cpp` (encode and decode) and the version constant. Build and test `//src/unbound/sync/...`.
5. `bazel test //src/unbound/physics:kernel_identity_test`; pin both printed hashes; then `bazel test //...`.

Steps 1 to 4 build on their own. Between step 4 and step 5 `kernel_identity_test` fails by design, so do steps 4 and 5 in one commit.
Disjoint from L1b, H1b and H1c except `client_session.cpp` (H1b and H1c do not touch it; L1b does not either).

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration documented; no function with a precondition.
- [x] No tuning number; the version comes from STATUS (87 → 88).
- [x] Every "Current state" claim is cited from code read at a74a940bb.
- [x] No geometric premise.
- [x] No playtest step; no IDs.
- [x] No new dependency edge.
- [x] Blast radius filled; the 761-dependent header is an additive first step.
- [x] Simulation invariants: `stepWorld` stays pure; the new members are written, never read by the sim.
- [x] Derived data: snapshot version, kernel hashes, replays and STATUS named.
- [x] Open questions empty.
