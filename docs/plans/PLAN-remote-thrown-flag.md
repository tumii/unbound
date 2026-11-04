# PLAN-remote-thrown-flag: a remote's thrown flag flies on a joined client between full snapshots

Status: ready (runs after PLAN-net-17-carried-remote-controls has merged; both change `game_client.cpp`)
Pair: normal
Backlog source: docs/backlog/carry-remote-presentation.md, absorbing issue `low-26-09-26-08-remote-round-reconstruction.md` item (a). Developer decision (session 11-04h): when a snapshot shows a flag in flight whose projectile the client lacks, the client spawns that projectile from the flag's own position and velocity, so it flies in prediction until the next snapshot corrects it.
Concept sources: guidance/unbound - netcode.csv row "movement: no instantanious movement (warping) possible due to approach …". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A thrown flag flies on the server as a projectile of `k_flag_throw`, which `advanceFlags` mirrors into the flag's state. A joined client gets projectiles only in full snapshots (every fourth, 5 Hz). Lean snapshots keep the client's own predicted projectiles, and the client never predicted a remote's throw. So between a remote throw and the next full snapshot the client's flag has no projectile to fly and only moves when a snapshot moves it.

This plan has the client spawn the missing flag projectile from the flag state at the snapshot tick. The replay then flies it to the present, and lean snapshots keep it like any other predicted round.

## Scope

- In:
  - `flagProjectileFromState` (`physics/flag_step`);
  - `GameClient::applySnapshot` spawning the missing flag projectile;
  - deleting issue 26-09-26-08 and its code links. Its (b) and (c) are settled by `PLAN-remote-short-rounds` and the developer's acceptance.
- Out: changing which snapshots carry projectiles; server code; flag touches or catch rules.

## Current state

- `launchFlagProjectile` (`src/unbound/physics/flag_step.hpp:20-54`) sets the flag `k_flying`, increments `launches` and appends a `ProjectileState`:
  - `weapon = k_flag_throw`;
  - `id = flagProjectileId(flag_index, launches)`;
  - centre `pole_base + (0, 0, r)`, with `r` the `k_flag` body radius rounded to mm, and `prev_position` the same;
  - `velocity`, `owner`, `owner_team = 0`, `spawn_timestamp = next->tick`, `motion = k_free`, no countdown.
- `advanceFlags` mirrors a `k_flying` flag from its projectile. A flying flag whose projectile is missing gets no projectile flight, and unclaimed flag projectiles are erased (`:56-90`). `FlagLive` (`unbound/state/flag.hpp:19-35`) holds `phase`, `position` (pole base), `velocity`, `holder`, `return_remaining_ns` and `launches`.
- The owner matters only for the owner's own catch grace: `flyingFlagCatchable`, `flag_step.cpp:33-41`, with `k_flag_owner_catch_grace_ns = 250 ms`. Agent ids are 0 (host ego) and counted up from 1, so `UINT64_MAX` is no agent's id.
- `GameClient::applySnapshot` (`src/unbound/client/game_client.cpp:175-…`):
  - for a lean (`full == false`, also for an incomplete tick since net-14) it saves the pre-call predicted projectiles;
  - sets `m_world = authoritative` (a lean has no projectiles);
  - replays;
  - then puts the saved projectiles back.

  So a projectile added to `m_world` before the replay is stepped to the present and then replaced by the saved set.
- Issue 26-09-26-08 has code links at `src/unbound/client/remote_projectile_reconstructor.hpp:31` and `src/unbound/app/session_feed.cpp:365`.

## Design

### Physics helper

`flagProjectileFromState(world, flag_index, owner)` returns the projectile `launchFlagProjectile` appends, rebuilt from the flag's current state. The coder may have `launchFlagProjectile` build its projectile through it; its behaviour stays unchanged.
- `id = flagProjectileId(flag_index, launches)`;
- centre = `position + (0, 0, r)`, `prev_position` the same;
- `velocity`, `owner`, `owner_team 0`;
- `spawn_timestamp = world.tick`;
- `motion k_free`, no countdown.

### Client

In `applySnapshot`, after `m_world = authoritative` and before the replay, for every flag `i` of `m_world` that is `k_flying` and whose projectile id is in neither `m_world.projectiles` nor, for a lean or incomplete tick, the saved predicted projectiles:
- append `flagProjectileFromState(m_world, i, UINT64_MAX)` to `m_world.projectiles`;
- note its id.

After the replay, for a lean or incomplete tick, the saved projectiles are put back as today, plus each noted projectile as stepped by the replay. A full snapshot never needs this (its projectiles include the flag's), but the rule is the same for it.

The owner `UINT64_MAX` belongs to no agent, so nobody's catch grace applies, matching what a remote throw is to this client. The server stays authoritative over every catch.

### Public API sketch

`src/unbound/physics/flag_step.hpp`:

```cpp
/// \brief The flag projectile of flag `flag_index` of `world` as launchFlagProjectile builds it,
///   from the flag's current state: weapon k_flag_throw, id flagProjectileId(flag_index,
///   launches), centre `position + (0, 0, r)` (r the k_flag body radius,
///   weapon::describe(ProjectileType::k_flag).radius rounded to mm) and prev_position the same
///   point, the flag's velocity, `owner`, owner_team 0, spawn_timestamp `world.tick`, motion
///   k_free, no countdown. Pure.
/// \pre flag_index < world.flags.size().
[[nodiscard]] ProjectileState flagProjectileFromState(WorldState const& world,
                                                      std::size_t flag_index,
                                                      std::uint64_t owner);
```

`src/unbound/client/game_client.hpp`, `applySnapshot` `\detail` gains:

```cpp
///   Before the replay, every flag of `authoritative` that is k_flying and whose projectile
///   (flagProjectileId(index, launches)) is neither in `authoritative.projectiles` nor, for a
///   lean or incomplete call, among the preserved predicted projectiles, gets that projectile
///   rebuilt from the flag (flagProjectileFromState, owner UINT64_MAX: no agent's), so the replay
///   flies it; for a lean or incomplete call it is kept with the preserved projectiles after the
///   replay. The server's next full snapshot replaces it.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/physics/flag_step.hpp` | physics target | moderate (physics internals) |
| `src/unbound/client/game_client.hpp` | `//src/unbound/client:game_client` | 48 (Doxygen only) |

Size: 4 source files (`flag_step.hpp/.cpp`, `game_client.hpp/.cpp`) plus the issue file and two links removed; 2 modules (physics, client); about 40 to 60 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Wire, formats, kernel hash | None. `launchFlagProjectile`'s output is unchanged; `kernel_identity_test` guards it. |
| Issue | 26-09-26-08 closes: file deleted, links at `remote_projectile_reconstructor.hpp:31` and `session_feed.cpp:365` removed. |
| STATUS | The flags sentence. |

## Acceptance criteria

1. `flagProjectileFromState` exists as sketched. If `launchFlagProjectile` uses it, its output is unchanged and the kernel identity hash is unchanged.
2. `applySnapshot` spawns and keeps the missing flag projectile as sketched; the Doxygen reads as the sketch.
3. The issue file and both links are deleted (`grep -rn "26-09-26-08" src` is empty).
4. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`flagProjectileFromState`**
- For a flag thrown on the server (`stepWorld` with a throw), the projectile in `next->projectiles` equals `flagProjectileFromState(next, i, thrower)` with `spawn_timestamp` set to the launch tick. Compare every field.
- The centre's z exceeds the flag position's z by the rounded body radius.

**`GameClient::applySnapshot`**
- Setup: a server world with a flying flag thrown by remote 2 at tick L. A client with local agent 1 receives a lean snapshot at L + 5 ticks with no projectiles.
- Afterwards `state()` holds the flag's projectile. Predicting further ticks moves the flag along its flight: position changes each tick, matching the server's flag to within the flight model given the same start state.
- The next lean keeps exactly one flag projectile, and no duplicate appears.
- A full snapshot that carries the projectile leaves exactly the server's.
- A flag that is not `k_flying` gets no projectile.

**Must not be tested:** catch behaviour (server-side).

## Playtest steps

- Extend P-NET-31, or run alone: on a CTF map with two machines, A carries the enemy flag and throws it high while B watches.
- Correct: on B the flag flies a smooth arc from A's hand.
- Wrong: the flag jumps in steps or hangs at A's hand until it lands.

## Sequencing

1. **Physics helper** (and optionally `launchFlagProjectile` through it). Run `bazel test //src/unbound/physics/...` including `kernel_identity_test`, commit.
2. **Client spawn and keep;** Doxygen; delete the issue file and both links. Run `tools/run_tests.sh`, commit.

After net-17 (same `game_client.cpp`). Disjoint from `PLAN-remote-short-rounds`, net-18 and net-19.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` and `\pre` for the new function; changed Doxygen sketched.
- [x] Numbers sourced (catch grace 250 ms, full every fourth snapshot).
- [x] "Current state" cited from `flag_step.hpp/.cpp`, `flag.hpp`, `game_client.cpp` read for this plan.
- [x] No geometry premise beyond the existing launch rule.
- [x] Issue exists; no "with tests" in coder steps.
- [x] No new dependency edge (client already depends on physics).
- [x] Blast radius filled in; 4 files, 2 modules.
- [x] Simulation invariants hold: no `stepWorld` change, and the helper is pure.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
