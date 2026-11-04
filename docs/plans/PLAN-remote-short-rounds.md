# PLAN-remote-short-rounds: show remote rounds that ended before a joiner first saw them

Status: ready
Pair: normal
Backlog source: docs/backlog/carry-remote-presentation.md, absorbing issue `low-26-09-26-08-remote-round-reconstruction.md`. Developer decisions (session 11-04h):
- item (c): every reconstructed remote round's trail starts at its fire event's muzzle, and a round that ended before it was ever shown is still drawn muzzle to impact (the impact may appear about one round trip after the shot);
- item (b): all three trail edge cases are accepted as they are;
- item (a), the thrown flag, is `PLAN-remote-thrown-flag.md`.

Concept sources: guidance/unbound - netcode.csv row "hit-dection: based on uncertainties; preliminary by client but ground-truth is the server's state" (presentation only; damage stays server-side). No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a joined client, remote rounds are re-simulated from reliable fire events (`RemoteProjectileReconstructor`). A fire event arrives about one round trip late, and the reconstructor catches the round up in one `step`. So a round whose whole flight is shorter than that delay is removed in the same `step` that first advances it, or in `ingest` when its despawn arrives in the same batch, and is never drawn. Examples are a close shotgun volley and a chaingun round out to tens of metres.

This plan reports such rounds to the session's `RoundLedger` as ended rounds with their true muzzle and end point, so the renderer's ended-round trails draw them.

## Scope

- In:
  - `RemoteProjectileReconstructor`:
    - an unpublished non-beam round with a server despawn or explosion is caught up to that event's tick (or its own end) instead of being dropped at once;
    - `unseenEnded()` lists every round removed without ever having been published.
  - `RoundLedger::addEnded`, `SessionViewBuilder::addEndedRounds`;
  - the joiner path in `session.cpp` feeding them.
- Out:
  - beam kinds (already published frozen for `k_remote_beam_linger`);
  - re-timing a round to the present;
  - the trail edge cases (b), which are accepted;
  - the thrown flag (a);
  - any server or wire change.

## Current state

- `RemoteProjectileReconstructor` (`src/unbound/client/remote_projectile_reconstructor.hpp`, ISSUE link at `:31`):
  - `ingest(events, constraint)` spawns a tracked round on a remote `k_fire`, with `stepped_to` one tick before the fire tick.
  - For a non-beam tracked round, `k_despawn` or `k_explosion` removes it immediately. A beam round only records `despawn_requested` and is caught up to its own end.
  - `step(now_tick, …)` catches every round up to `now_tick` and removes a non-beam round that hits or outlives its lifetime. A beam round stays frozen in `projectiles()` for `k_remote_beam_linger` (200 ms).
  - `projectiles()` is the published output. The private `Tracked` holds `state`, `stepped_to`, `despawn_requested` and `finished_at`.
- `RoundLedger` (`src/unbound/app/round_ledger.hpp`):
  - `observe(world)` tracks every round of each stepped world, its muzzle being the first observation's `prev_position`. It moves rounds absent from the next world to `ended()` (oldest end first) and drops ended rounds `k_trail_history_retention_ns` (1.5 s, `render/ended_round.hpp:14`) older than the world tick.
  - `EndedRound` (`render/ended_round.hpp:20-29`) holds `id`, `weapon`, `muzzle`, `spawn_tick`, `end_position`, `end_tick`, `owner` and `owner_team`.
- `SessionViewBuilder::observeRounds(world)` (`src/unbound/app/session_view.hpp:101-117`) feeds the ledger. Its Doxygen documents the gap this plan closes.
- Joiner path (`src/unbound/app/session.cpp`):
  - after each predict: `remote_reconstructor.step(...)` at `:3412`, then `observeRounds` of a world with the reconstructor's rounds plus own rounds (`:3420-3426`);
  - a second `step` per loop at `:3484`.
- Dependency rules allow `app -> *`. They do not allow `client -> render`, so the reconstructor cannot return `EndedRound`.

## Design

### Reconstructor (`src/unbound/client`)

- **Tracked state.** `Tracked` gains:
  - `muzzle`: the `k_fire` event's position;
  - `published`: set when the round appears in a `step`'s `projectiles()` output;
  - `despawn_tick`: the server event's tick.
- **Despawn of an unpublished round.** A `k_despawn` or `k_explosion` for a tracked non-beam round that is not yet published sets `despawn_requested` and `despawn_tick` instead of removing it. The next `step` steps it while `stepped_to` is below `min(despawn_tick, now_tick)` and it has not ended by collision or lifetime, then removes it. For a published non-beam round the event still removes it at once, as today.
- **Unseen report.** `unseenEnded()` lists the rounds removed since the previous `step` call, by `ingest` or by this `step`, that no `step` ever published:
  - `muzzle` and `spawn_tick` from the fire event;
  - `end_position`: the position of its last stepped state, or the muzzle if it was never stepped;
  - `end_tick`: that state's tick, or the fire tick;
  - `id`, `weapon`, `owner`, `owner_team` from the spawn.

  Beam rounds never appear (they are always published). The list is in removal order and is replaced by each `step`.

The reconstructor returns its own leaf struct `UnseenRemoteRound` with `EndedRound`'s fields, because client may not depend on render.

### Ledger and session (`src/unbound/app`)

- **Ledger.** `RoundLedger::addEnded(EndedRound)` inserts into `ended()` keeping ascending `end_tick`; among equal end ticks it goes after the existing ones. The next `observe` applies the usual retention drop to it.
- **View builder.** `SessionViewBuilder::addEndedRounds(std::span<EndedRound const>)` forwards each to its ledger. The joiner path converts `unseenEnded()` and calls it after every `remote_reconstructor.step` call (`:3412` and `:3484`).
- **Docs.** `observeRounds`' Doxygen drops the "never observed and stays undrawn" sentence and names `addEndedRounds`. The ISSUE link at `remote_projectile_reconstructor.hpp:31` moves to `PLAN-remote-thrown-flag`'s scope (it stays until that plan deletes the issue). The link at `session_feed.cpp:365` stays as it is.

### Expected effect

A remote shotgun volley at 5 m on a 60 ms link draws its pellet trails from the muzzle to the wall, about 60 ms plus the lead after the shot. Each trail fades over its kind's window, counted from its true end tick, so on a long round trip part of the fade has already passed. That is accepted (decision c).

### Public API sketch

`src/unbound/client/remote_projectile_reconstructor.hpp`:

```cpp
/// \brief A remote round the reconstructor removed without ever publishing it in projectiles().
struct UnseenRemoteRound {
    std::uint64_t id = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// The k_fire event's position.
    Vec3Point<ExactLength> muzzle;
    /// The k_fire event's tick.
    TickPoint spawn_tick = tickFromNanos(0);
    /// Its last stepped position (the muzzle when it was never stepped).
    Vec3Point<ExactLength> end_position;
    /// The tick of that state (the fire tick when it was never stepped).
    TickPoint end_tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    bool operator==(UnseenRemoteRound const&) const = default;
};

// ingest(), added to the k_despawn/k_explosion paragraph:
/// \detail For a tracked non-beam round that no step() has published yet (it never appeared in
///   projectiles()), a k_despawn or k_explosion does not remove it: it records the event's tick,
///   and the next step() steps the round on while its stepped tick is below
///   min(event tick, now_tick) and it has not hit a solid or outlived its lifetime, then removes
///   it. A published non-beam round is removed at once, as before.

/// \brief The rounds removed since the previous step() call (by ingest or by this step) that no
///   step() ever published, in removal order; replaced by every step(). Never a beam kind. Empty
///   before the first step() and after reset().
[[nodiscard]] std::vector<UnseenRemoteRound> const& unseenEnded() const;
```

`src/unbound/app/round_ledger.hpp`:

```cpp
/// \brief Lists `round` as ended without it ever being observed (a remote round the
///   reconstructor removed before publishing it).
/// \detail Inserted into ended() keeping ascending end_tick, after every listed round with the
///   same end_tick. The next observe() drops it by the usual retention rule; reset() forgets it.
///   An id already tracked or listed is still added (ids of unseen rounds are never observed).
void addEnded(EndedRound const& round);
```

`src/unbound/app/session_view.hpp`:

```cpp
/// \brief RoundLedger::addEnded for each of `rounds`, in order.
void addEndedRounds(std::span<EndedRound const> rounds);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `remote_projectile_reconstructor.hpp` | client target | small (session, sound feed, visuals docs) |
| `round_ledger.hpp`, `session_view.hpp` | app | small |

Size:
- files: 7 (`remote_projectile_reconstructor.hpp/.cpp`, `round_ledger.hpp/.cpp`, `session_view.hpp/.cpp`, `session.cpp`);
- modules: 2 (client, app);
- about 60 to 80 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Wire, formats, kernel hash | None. |
| STATUS | The remote rounds sentence: short remote rounds now draw from their muzzle. |
| Issue | When this merges, the orchestrator ticks (c) and records (b) as accepted ("all three accepted, developer 11-04h") in `low-26-09-26-08-…md`. The file and its links go with `PLAN-remote-thrown-flag`. |

## Acceptance criteria

1. The reconstructor, ledger and view-builder declarations and Doxygen are as sketched.
2. The joiner path calls `addEndedRounds` after every reconstructor `step`.
3. `observeRounds`' Doxygen no longer says such rounds stay undrawn.
4. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**Reconstructor**
- Setup: flat map, remote owner 2, chaingun or shotgun rounds.
- **Short flight, one batch.** A fire event at tick F and its explosion at F + 3 ticks, ingested together. `step(F + 20 ticks)`:
  - `projectiles()` never holds it;
  - `unseenEnded()` holds one entry with `muzzle` the fire position, `spawn_tick` F, `end_tick` F + 3 ticks (or earlier if it hit a solid first) and `end_position` the round's position at that tick from an independent `stepProjectile` run.
- **Ended by a solid within the catch-up.** Fire at F aimed at a wall 1 m away, ingested alone, `step(F + 20 ticks)`: one unseen entry ending at the wall tick.
- **Published round.** A round published by one `step`, then its explosion: no unseen entry.
- **Beam round** (railgun): never in `unseenEnded()`.
- **Replacement.** A second `step` without new events gives an empty `unseenEnded()`; `reset()` empties it.
- **Never stepped.** A fire and a despawn whose tick is below the round's first step tick: `end_position == muzzle`, `end_tick == spawn_tick`.

**`RoundLedger::addEnded`**
- Order: after observed rounds ended at ticks 10 and 30, adding one ending at 20 lists 10, 20, 30; adding another at 20 lists it after the first 20.
- Retention: an added round older than the retention window is dropped at the next `observe`.
- `reset()` forgets it.

**Must not be tested:** render output, trail fade.

## Playtest steps

- **P-NET-31 Short remote rounds on a joined client.**
  - Setup: machine A runs `./play --host` on `drop`; machine B joins over the Internet (60 ms or more round trip).
  - On A, fire the shotgun at a wall 3 m away, then the chaingun at a wall 15 m away, while B watches from the side.
  - Correct: B sees pellet and tracer trails from A's muzzle to the wall, shortly after the shot.
  - Wrong: no trails for close shots; trails start mid-air.
  - Over-corrected: trails that go through the wall, or appear twice.

## Sequencing

1. **Reconstructor:** `Tracked` fields, deferred despawn for unpublished rounds, `unseenEnded`. Run `bazel test //src/unbound/client/...`, commit.
2. **Ledger, view builder and session wiring;** Doxygen. Run `tools/run_tests.sh`, commit.

Disjoint from every queued netcode plan. `PLAN-remote-thrown-flag` follows net-17 and deletes the issue.

## Open questions

None.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; no preconditions beyond the existing ones.
- [x] Numbers sourced (`k_remote_beam_linger`, retention 1.5 s).
- [x] "Current state" cited from the reconstructor, ledger, view-builder and session code read for this plan.
- [x] No geometry premise.
- [x] P-NET-31 follows P-NET-30 (net-17); the orchestrator renumbers if the order changes. The issue named exists.
- [x] No new dependency edge (`app -> *`; the client struct avoids `client -> render`).
- [x] Blast radius filled in; 7 files, 2 modules.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
