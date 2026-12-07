# PLAN-projectile-origin: every round stores where it was fired from

Status: ready. Merging it forks the advent videos first: it changes both kernel hashes and the snapshot version, so the orchestrator runs "The fork" of `docs/plans/PLAN-RUNWAY-advent-videos.md` before the merge (runway phase A → B). Developer instruction, 12-08, relayed by the orchestrator: run this chain after video 05; it triggers the video branching. That supersedes the earlier "no advent fork". Planner's reason: videos 02–05 are rendered but not yet accepted (P-REP-39, 48–56), and only the branch keeps the snapshot-84 replays and scenes playable for a re-render.
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-02.md, line "rail shall have a minimap visualization matching its beam nature (staying for the same time, giving higher minimap visibility for snipe positions)", and the developer's direction that a round's origin always comes from its fire. First of three plans: this one, PLAN-beam-origin-readers, PLAN-beam-3d-stateless.
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... railgun (nigh-hitscan, only 3/4/5 shots) ..."; no deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Readers today reconstruct a round's fire position: `RoundLedger` from the step's fire events (host and server only) or `beamFireOrigin`, the 3D beam from `beamMuzzleFromFlight`, the overview from `beamFireOrigin`. Each path has gaps:
- replays, loopback and snapshot-delivered rounds get no fire events (ISSUE 26-12-07-11);
- per-tick rounding, slice projection and despawning rounds break the reconstruction (ISSUE 26-12-07-12).

This plan stores the fire position once, in the round's spawn data, set where the round is created and carried unchanged by stepping, snapshots and replays. It adds the field and serializes it; readers switch to it in PLAN-beam-origin-readers.

## Scope

- In:
  - `ProjectileSpawn::origin`, set at every creation site.
  - `stepProjectile` carries `spawn` whole.
  - The snapshot format writes and reads it: `k_snapshot_format_version` 84 → 85, both kernel identity hashes rewritten.
- Out (non-goals and follow-ups):
  - No reader changes (ledger, overview, 3D, fire-event plumbing): PLAN-beam-origin-readers and PLAN-beam-3d-stateless.
  - No change to the overview wire codec, `NetGameEvent` or `FireEvent`. The `k_fire` event already carries the position the client uses.
  - No backward-compatible reader for snapshot 84 (GUIDELINES: dev formats are unversioned across commits); replays recorded before this plan stop opening.
  - No sim behaviour change: no reader of `origin` exists in the sim.

## Current state

- `ProjectileSpawn` (`unbound/state/projectile.hpp:40`): `id`, `owner`, `owner_team`, `spawn_timestamp`, `weapon`. Target `//unbound/state:projectile`, 635 dependents.
- Creation sites (`grep -rn 'ProjectileState [a-z_]*;'` over non-test code):
  - `physics/projectile.cpp:1290` `projectileFromBasis`: position and `prev_position` = `basis.origin`. Used by `spawnFromBasis` (line 1350) for every fired and thrown round, pellets included.
  - `physics/launch_clearance.cpp:43` `clearLaunchStart`: may move a new round to `launchSafePoint` (line 69, `position = prev_position = safe`).
  - `physics/world_step.cpp:314–325` (fire) and `:411–419` (throw): the `FireEvent` carries `fired.live.position` *after* `clearLaunchStart`. `catchUpLateRound` (line 90) then steps a late round.
  - `physics/deployable_step.cpp:74` `protectorRound` (turret muzzle); its `FireEvent` is `world_step.cpp:495` with `round.live.position`.
  - `physics/flag_step.cpp:209` `flagProjectileFromState` (flag throw; no `FireEvent`).
  - `client/remote_projectile_reconstructor.cpp:43` (`k_fire`: position = `e.position`).
  - `replay/round_backfill.cpp:49,58` (`Sighting` copies a recorded round; an unseen anchor builds one from the recorded fire, `p0` = fire position, per `round_backfill.hpp`).
  - `sync/serialization.cpp:1039` `getProjectile`.
- Copy sites:
  - `physics/projectile.cpp:737–751` `stepProjectile` rebuilds `out` and copies `id`, `owner`, `owner_team`, `spawn_timestamp`, `weapon` one by one. All of `ProjectileSpawn` is immutable after spawn.
  - `flownOutOfMap` (line 193) copies the whole state.
- Serialization: `sync/serialization.cpp:1017` `putProjectile` / `:1037` `getProjectile`; `putPoint` writes three `putLen`. `k_snapshot_format_version = 84` (`sync/serialization.hpp:44`).
- `docs/STATUS.md:26` and `:81`: the version byte is hashed, so a serialized-field change bumps the version, rewrites `k_kernel_identity_hash` (`physics/kernel_identity_test.cc:64`) and `k_ski_lock_identity_hash` (`:488`), and invalidates replays, all together.
- Snapshots go out fragmented (`net/fragment.hpp`, `k_max_datagram_bytes = 1200`), so the added 12 bytes per round in a full snapshot need no size budget change. Deltas (`encodeByteDelta`) carry an unchanged origin as unchanged bytes.

## Design

- `unbound/state/projectile.hpp`: add `Vec3Point<ExactLength> origin;` to `ProjectileSpawn`, after `spawn_timestamp`, with the doc below.
- Set it:
  - `projectileFromBasis`: `out.spawn.origin = basis.origin`.
  - `clearLaunchStart`: where it moves the round to `safe`, also `round.spawn.origin = safe`. Every other return leaves the round's position and origin as they came in.
  - `protectorRound`: `fired.spawn.origin = fired.live.position`.
  - `flagProjectileFromState`: `projectile.spawn.origin = projectile.live.position`.
  - `RemoteProjectileReconstructor::ingest` (`k_fire`): `ps.spawn.origin = e.position`.
  - `round_backfill.cpp` unseen anchor: `origin = p0`. The seen anchor copies the recorded round, origin included.
- Carry it: `stepProjectile` replaces the five per-field `out.spawn.*` copies with `out.spawn = prev.spawn;`, so any later spawn field is carried too. The comments there move onto that line.
- Serialize: `putProjectile` writes `putPoint(b, p.spawn.origin)` right after `putTick(b, p.spawn.spawn_timestamp)`; `getProjectile` reads it in the same place. `k_snapshot_format_version = 85`.
- Kernel: run `bazel test //src/unbound/physics:kernel_identity_test --test_output=all`, copy the two new hash values into `k_kernel_identity_hash` and `k_ski_lock_identity_hash`. Sim behaviour is unchanged; only the hashed snapshot bytes change.
- Invariant this plan establishes (stated in the field doc, tested): for every fired, thrown or turret round, `spawn.origin` equals the `position` of the round's `FireEvent`. A late round keeps it through catch-up stepping.
- Dependencies: no new edge. Every touched file already includes `unbound/state/projectile.hpp`.

### Public API sketch

```cpp
struct ProjectileSpawn {
    // ... id, owner, owner_team, spawn_timestamp unchanged ...
    /// \brief Where the round entered the world, set once where it is created and never changed:
    ///   for a fired or thrown round the launch position after launch clearance (the `position` of
    ///   its FireEvent), for a protector round the turret muzzle (also its FireEvent's
    ///   `position`), for a thrown flag its first position; for a round a client reconstructs from
    ///   a `k_fire` event that event's `position`. Carried unchanged by stepProjectile, snapshots
    ///   and replays. Not read by the simulation.
    Vec3Point<ExactLength> origin;
    // ... weapon unchanged ...
};
```

`sync/serialization.hpp`: `k_snapshot_format_version = 85`. The doc of the projectile layout, where one lists fields, names `origin` after `spawn_timestamp`.

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `unbound/state/projectile.hpp` | `//unbound/state:projectile` | 635 |
| `sync/serialization.hpp` | `//src/unbound/sync:serialization` | 226 |

The plan is a whole-tree step by nature: one field in a tree-wide header plus the format bump. It is kept to that alone, with no reader changes.
Files: `state/projectile.hpp`, `physics/projectile.cpp`, `physics/launch_clearance.cpp`, `physics/deployable_step.cpp`, `physics/flag_step.cpp`, `client/remote_projectile_reconstructor.cpp`, `replay/round_backfill.cpp`, `sync/serialization.{hpp,cpp}`, `physics/kernel_identity_test.cc` (hash constants): 10 files.
Modules: state, physics, client, replay, sync. This is over the three-module guideline, but the edits outside state and sync are one line each, and the field, its setters and its serialization must land together: a field set but not serialized would read as (0, 0, 0) on every client.
About 30 coder turns plus one full build and test run.

### Derived data

- Snapshot version 84 → 85; both kernel identity hashes (values from the test run). STATUS's version and kernel block is updated by the orchestrator at merge.
- Every replay recorded before this plan becomes unreadable on `main`, the main checkout's `replays/` included. Expected and decided. The advent videos keep them on `feature/advent-videos`, forked before this merge.
- Bot routes, capture windows and route digests are unaffected: no sim behaviour changes. If `tools/capture/` digests hash snapshot bytes, they change on `main`; the advent scripts run on the branch from the fork on.
- No map, hold table or layout change.

## Acceptance criteria

- `ProjectileSpawn::origin` exists with the sketched doc; `k_snapshot_format_version == 85`; the kernel identity test passes with the new constants.
- For a fired round, a thrown round, a pellet of a multi-pellet shot, a round moved by launch clearance and a protector round, `spawn.origin` equals its `FireEvent`'s `position` (test).
- A late round (fire tick before the stepped tick) keeps `origin` through `catchUpLateRound` (test).
- `origin` survives `stepProjectile` over many ticks, `flownOutOfMap`, and a `serializeWorldState`/deserialize round trip (tests).
- A reconstructed remote round's `origin` equals the `k_fire` event's `position`; a back-filled unseen round's `origin` equals its fire's position (tests).
- `stepProjectile` copies `spawn` whole (diff).
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- Spawn sites through public entry points (`stepWorld` with `WorldStepEvents`):
  - each kind above: `origin == FireEvent.position`;
  - launch clearance: a muzzle inside a wall, so the round is moved, gives `origin == FireEvent.position == launchSafePoint(...)`;
  - a thrown flag: `origin` equals its first position.
- Carry:
  - `stepProjectile` for n ticks (n ∈ {1, 10}) leaves `spawn` (all fields) equal;
  - a round leaving the map (`flownOutOfMap`) keeps `origin`;
  - a clamped (slice) session: `origin` is unchanged after slice projection moves `position`.
- Serialization:
  - round trip of a world with rounds of several kinds keeps `origin` (a negative and a large coordinate included);
  - a buffer with version byte 84 is rejected (the existing bad-version path).
- Reconstructor: `ingest` a `k_fire`, `step` several ticks: `origin == e.position` throughout and in the linger state.
- Backfill: an unseen anchor's inserted copies have `origin == p0`; a seen anchor's copies equal the recorded round's `origin`.
- Do not test: the hash values as anything but the kernel test's own constants; byte offsets beyond "round trip equal".

## Playtest steps

None of its own (no visible change). P-HUD-60 and the 3D beam checks of the follow-up plans cover the effect.

## Sequencing

1. The field in `state/projectile.hpp` and `out.spawn = prev.spawn` in `stepProjectile`. Builds alone; the field is zero everywhere and is not serialized yet. A test-visible gap, but no reader exists.
2. The setters in `projectileFromBasis`, `clearLaunchStart`, `protectorRound`, `flagProjectileFromState`, the reconstructor and the backfill.
3. Serialization, version 85, kernel hash constants. Steps 2 and 3 may be one commit; after step 3 the tree is green with the new hashes.

The orchestrator forks the advent branch before merging it (runway "The fork"). Conflicts with any plan touching `sync/serialization.*` or the kernel hashes; the orchestrator runs it with no other kernel-changing plan in flight.

## Open questions

None. Decided with the developer: the origin is a state field (not derived from fire events). It merges after video 05, with the advent fork (developer instruction 12-08, see Status).

## Ready checklist (planner)

- [x] API sketch has `\brief`; no precondition.
- [x] Every number has a source (version 84 from `serialization.hpp:44`; hashes from the test run).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data listed (version, hashes, replays).
- [x] No playtest; issue IDs exist (26-12-07-11, -12 are closed by the follow-up plans, not here).
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan is the tree-wide step itself; the module count is justified above.
- [x] Simulation invariants: fixed-point field, set at spawn, not read by `stepWorld`; `stepWorld` stays pure.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
