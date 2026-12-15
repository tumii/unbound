# PLAN-live-rounds-backfill: rounds leave the muzzle in kill-cams, highlights and spooled spectating

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-recordings.md bullet 1 ("Projectiles in recordings seem to spawn far of the observer ... back propagate the projectiles so they spawn directly at the muzzle"). Developer, planning session: "missing backfill of bullets in killcams (and when spooling as spectator); esp short lived (short distance chain gun) sometimes do not render". The developer also chose to anchor late rounds on their first sighting rather than on the fire velocity (see Design, "Why an anchor").
Concept sources: guidance/unbound - spectating.csv row `watched how?,"external demo player ... (including fast forward, rewind etc.)"`. No deviation or under-playtest file touches it.
Owner of the plan: planner + developer.

## Goal

The kill-cam, the highlight and live spooling (the spectator's rewind) play from the in-memory k_low live buffer, which is never back-filled. So remote rounds pop in 10-150 m ahead of the shooter's gun, and a round that lives less than one k_low period (5 ticks), such as short-range chaingun fire, is never drawn at all. After this plan every non-beam round shown by the replay publisher flies from the muzzle. In live playback it flies to where the session first saw it; for a round no world held, it flies to its end event and ends there with its trail.

## Scope

- In:
  - `replay/round_sightings`: the first sighting (tick, position) of every late round, taken from the per-tick worlds the recording session is fed. `RecordingSession` keeps one for the live buffer and exposes it.
  - `session/replay_beams` becomes `session/replay_rounds` (`ReplayBeamQueue` → `ReplayRoundQueue`). The beam rule stays as it is. New: it remembers non-beam fires and their end events, and `applyGhosts` puts each anchored round into the published world on the chord from its muzzle to its anchor, plus a despawning copy at an end anchor.
  - `SpoolPublisher::publish` takes an optional sightings pointer, reads events on every forward frame (and 500 ms back after a reset), and applies ghosts before the world is chained and published. `publishLiveOrSpooled` passes the live sightings.
  - Replay files and captures get the end-anchored ghosts too, through the same publisher with no sightings. That fixes their never-recorded short rounds, which a k_low file's back-fill misses when no world record falls inside the round's life.
- Out (non-goals, follow-ups):
  - Live (not spooled) play: the live view keeps `RoundLedger` and `addEnded` as now.
  - Reverse playback (negative speed): no ghosts. The queue resets as the beam queue does today.
  - A round held by a world record that ends before the next record stays frozen at its last recorded position until that record (interpolateWorld's "only in a" rule). Follow-up.
  - The 5 of 970 heavy-chaingun handovers measured at 4.4-19.6 m (ghost-4, below). The orchestrator files them as an issue at merge. Follow-up.
  - The server-side delayed spectator feed (does not exist yet). When it is built it uses `SpoolPublisher` and can pass a sightings object the same way.
  - The low-fidelity server plus high-fidelity client merge.

## Current state

Read for this plan at 767a598:
- `SpoolPublisher::publish` (`src/unbound/session/session_feed.hpp:130-189`, `.cpp:307-419`) is the one publisher for replay files (`session/replay_thread.cpp:93`), captures (`session/replay_capture_feed.cpp:46`) and the live buffer (`session/live_spool.cpp`, `publishLiveOrSpooled` → kill-cam, highlight and spooling).
  - Its step 4 runs after `setWorld`. It feeds `ReplayBeamQueue` (`session/replay_beams.hpp`) the game events from `oneShotsBetween(max(scanned_to, previous position), min(p + 1 s, clock.end()))`, but only while `position > previous position`. It then adds `takeDue(world.tick)` as ended rounds.
  - The queue only handles beam fires (`isBeamProjectile(weapon::projectile(weapon))`).
  - `jumped`, a negative speed or a world tick going back call `view->resetRounds()`, `m_beams.reset()` and `m_beam_scanned_to.reset()`.
- `ReplayReader::worldAt` interpolates with `interpolateWorld` (`replay/interpolate.hpp`). A free, non-beam projectile found only in the later record b is drawn from its `spawn_timestamp` on at `b.position - b.velocity * (b.tick - t)`. A round in no record is never drawn.
- `RecordingSession` (`replay/recording_session.{hpp,cpp}`):
  - `serverTick(world, ...)` (host, dedicated, local play) and `clientWorld(world, ...)` (joiner, once per client tick, `session/client_session.cpp:1500`, with the reconstructor's full-rate remote rounds) feed every recorder.
  - The live recorder is k_low (`k_low_period_ticks = 5`, `replay/replay_format.hpp:61`); its records go to `m_live_reader` (`drainLive`).
  - `clearLive()` (`.cpp:289`) empties the live buffer and is called by `restartMap`.
- Files are back-filled on open by `backfillRounds` (`replay/round_backfill.hpp`, `k_backfill_max_span_ticks = 50`). It anchors a round on its first world record ("seen") or its first end event ("unseen") and inserts chord copies into the records in [T0, Ta) only.
- `RoundLedger` (`session/round_ledger.hpp`, behind `SessionViewBuilder::observeRounds`) ends a round that leaves the observed world at its last observed position. The renderers draw every non-beam ended round from its muzzle (`spawn.origin`) to its end (`render/visuals.hpp:800-805`).
- Fire events carry `position` (muzzle after launch clearance, equal to `ProjectileSpawn::origin`) and launch `velocity` (`net/game_events.hpp:39-57`).
- STATUS: `docs/status/network.md`, "Replay, spectating, kill-cam". Related issue, not closed by this plan: `low-26-10-11-05-killcam-fatal-shot-search-residuals.md`.

### Measurements (probes, BASE 767a598, sanity lines passed: round-1 values reproduced, production `replay_enrich` seen/unseen counts equal the probe's own on every file)

Data: the three 2026-12-14 client-high files with fires (one world per tick, the same per-tick world `clientWorld` sees). The k_low buffer is simulated as the records on multiples of 5 ticks. The older `.ubreplay` and 2650B files no longer decode.
- `probes/ghost-1/`, `ghost-2/`: remote rounds are first recorded 4-5 ticks after their fire, 2.7-51.6 m from the muzzle. In the ubd_drop file, 509 of 2306 fires are never in any world record: remote chaingun S/L, life p50 2 ticks, max 5.
- `probes/ghost-3/`: a fire-velocity ghost, p0 + v0·(t − T0 + 1 tick), is within 0.06 m of the recorded round for every weapon but chaingun L. There, 10 % of rounds (bursts) are first recorded 1-4 ticks of flight behind it: a backward step of 9.8 m at p90 and 31 m at p99.
- `probes/ghost-4/`: the chord from (T0, p0) to the first sighting (Ta, pa). The handover is pa against the b-only position drawn at Ta from the first k_low record. Its p99 is ≤ 0.027 m for every weapon row with n ≥ 10. 5 of 970 rounds (chaingun L) exceed 0.25 m, at 4.4-19.6 m. The chord flies 1.20-1.25× the fire speed, which matches the one-tick lead: (n+1)/n for n = 4-5 ticks.

## Design

### Why an anchor, and which

The developer chose the anchor over the fire-velocity ghost because of the chaingun-L burst step (ghost-3). The chord from muzzle to first sighting is the rule `backfillRounds` already uses for files ("seen" anchor). A file and the live buffer therefore draw the same path. The first sighting comes from the per-tick worlds `RecordingSession` already holds: no decoding and no reader change. Rounds that no world ever held anchor on their end event (backfillRounds' "unseen" anchor).

### Modules, files, dependencies

- `src/unbound/replay/round_sightings.{hpp,cpp}` (new target `//src/unbound/replay:round_sightings`). Deps: `:round_backfill` (for `k_backfill_max_span_ticks`), `//unbound/state:world`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/kinematics:tuning`.
- `src/unbound/replay/recording_session.{hpp,cpp}`: owns `RoundSightings m_live_sightings`; new dep `:round_sightings`.
- `src/unbound/session/replay_rounds.{hpp,cpp}`: `git mv` of `replay_beams.{hpp,cpp}`; target `:replay_beams` → `:replay_rounds`. New deps: `//src/unbound/replay:round_sightings`, `//src/unbound/replay:round_backfill`, `//unbound/common:interp`, `//unbound/state:projectile`, `//src/unbound/sync:serialization` (for `k_max_wire_speed_mm_s`), `//unbound/kinematics:tuning`.
- `src/unbound/session/replay_beams_test.cc` → `replay_rounds_test.cc`: `git mv` and a mechanical rename of the class and constant only. List it under "Tests I rewrote or deleted".
- `src/unbound/session/session_feed.{hpp,cpp}`: the publish parameter and the round steps; dep `:replay_beams` → `:replay_rounds`, plus `//src/unbound/replay:round_sightings`.
- `src/unbound/session/live_spool.cpp`: passes `&replay.liveSightings()`.
- `src/unbound/session/BUILD.bazel`, `src/unbound/replay/BUILD.bazel`.
- New edges: session → replay is already allowed (session_feed depends on `//src/unbound/replay:playback`), and replay → replay is internal. Run `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`.

### Threads

`RecordingSession` and `publishLiveOrSpooled` run on the same session thread (`live_spool.hpp`: "The live spool the networked session threads end each iteration with"), so the sightings are read without locks. Replay and capture threads pass nullptr.

### Rules (the numbers)

- Span: `k_backfill_max_span_ticks` (50 ticks, 500 ms), the same cap as the file back-fill. Measured lateness max is 5-8 ticks (ghost-2).
- Back-scan after a reset: `k_replay_round_backscan_ns` = 50 × `k_physics_tick_ns` (500 ms). A round fired up to one span before a seek is still read.
- End window: `k_replay_round_end_window_ns` = 100 ms (engineering choice). A despawning copy shows only on a frame within 100 ms after the end tick, so any frame rate ≥ 10 fps at 1× catches it, and a seek far past an end shows no stale impact.
- Lookahead: `k_replay_round_lookahead_ns` = 1 s (the renamed `k_replay_beam_lookahead_ns`, unchanged value).
- Fire memory: as the beam queue's, forgotten in `takeDue` once older than `k_trail_history_retention_ns` (1.5 s > 500 ms span + 100 ms window).

### Public API sketch

```cpp
// src/unbound/replay/round_sightings.hpp
namespace unbound::replay {

/// \brief Where and when a round was first held by an observed world.
struct RoundSighting {
    TickPoint tick = tickFromNanos(0);
    Vec3Point<ExactLength> position;
};

/// \brief The first sightings of late rounds in a stream of worlds: rounds first held by a world
///   whose tick is after their `spawn_timestamp`. Not thread-safe.
/// \detail A round is "observed" the first time a world given to `observe` holds it with
///   d = world.tick - spawn.spawn_timestamp <= k_backfill_max_span_ticks * k_physics_tick_ns.
///   On that observation it gets a sighting {world.tick, live.position} exactly when d > 0. Later
///   observations never change or add a sighting for it. A world holding the round with a larger
///   d changes nothing (no observation, no sighting). Memory: the observed ids without sighting
///   are kept only while d is within the span; sightings are kept until `clear`.
class RoundSightings {
   public:
    /// \brief Observes every projectile of `world` by the rule above, in any tick order (a world
    ///   whose tick is earlier than a previous one is fine: its d is computed the same way).
    void observe(WorldState const& world);
    /// \brief The sighting of projectile `id`, or nullopt when it has none (never observed,
    ///   observed with d <= 0, or cleared).
    [[nodiscard]] std::optional<RoundSighting> find(std::uint64_t id) const;
    /// \brief Forgets every observation and sighting.
    void clear();
};

}  // namespace unbound::replay

// src/unbound/replay/recording_session.hpp (additions)
/// \brief The live buffer's round sightings: every world fed through `serverTick` or `clientWorld`
///   while `settings.live_buffer` is on is observed (RoundSightings::observe) before the recorders
///   get it; `clearLive` (and so `beginMap`'s change of stem and `restartMap`) clears them. Empty
///   when `settings.live_buffer` is off.
[[nodiscard]] RoundSightings const& liveSightings() const;
```

```cpp
// src/unbound/session/replay_rounds.hpp (replaces replay_beams.hpp)
namespace unbound {

/// \brief How far ahead of the playback position SpoolPublisher reads a replay's game events (1 s):
///   more than a client recording's input lead plus round trip, the delay between a shot in the
///   presented world and the arrival of its events.
inline constexpr std::int64_t k_replay_round_lookahead_ns = 1'000'000'000;
/// \brief How far behind the playback position SpoolPublisher starts reading events after a reset
///   (one back-fill span, 500 ms), so a round fired before a seek is known.
inline constexpr std::int64_t k_replay_round_backscan_ns =
    replay::k_backfill_max_span_ticks * k_physics_tick_ns;
/// \brief How long after its end tick a round anchored on its end event is shown once, despawning,
///   at its end position (100 ms).
inline constexpr std::int64_t k_replay_round_end_window_ns = 100'000'000;

/// \brief Rebuilds, from a replay's game events, the beam rounds no world record held (as ended
///   rounds) and the flight of non-beam rounds a world record holds late or never (as projectiles
///   in the published world). Not thread-safe; one per publisher.
class ReplayRoundQueue {
   public:
    /// \brief Takes one decoded `k_game_events` batch, in event order.
    /// \detail Beams (unchanged): a `k_fire` whose body is a beam kind
    ///   (`isBeamProjectile(weapon::projectile(weapon))`) is remembered by `projectile_id`; a later
    ///   beam `k_fire` with the same id replaces it. A `k_despawn` or `k_explosion` whose
    ///   `projectile_id` is a remembered beam queues one EndedRound and forgets the fire: `id` =
    ///   projectile_id, `weapon`, `muzzle` and `spawn_tick` = the fire's weapon, position and tick,
    ///   `end_position` and `end_tick` = the end event's, `owner` = the fire's owner, `owner_team`
    ///   = `spawn.team_id` of the agent in `agents` whose `spawn.agent_id` is that owner (0 when
    ///   none is).
    ///   Rounds (new): a `k_fire` whose weapon is not `k_none`, not a beam kind and whose body is
    ///   not `weapon::ProjectileType::k_flag` is remembered by `projectile_id` with its tick T0,
    ///   position p0, owner, weapon and the owner's team in `agents` (same rule, 0 when none),
    ///   unless that id is already remembered (the first fire counts). A `k_despawn` or
    ///   `k_explosion` for a remembered round with no end yet and tick >= T0 sets its end (tick Te,
    ///   position pe); an end event before its fire is read, or with tick < T0, is ignored.
    ///   Every other event is ignored.
    void addEvents(std::span<NetGameEvent const> events, std::span<PlayerState const> agents);

    /// \brief Remembers the `spawn.id` of every projectile in `world.projectiles` as held by a
    ///   world, seen last at `world.tick` (used by `takeDue` for beams only).
    void noteWorld(WorldState const& world);

    /// \brief Puts every remembered round's rebuilt flight into `world`, with X = world->tick.
    /// \detail Anchor of a round (T0, p0): the sighting `sightings->find(id)` when `sightings` is
    ///   non-null and it returns one with tick > T0 ("sighting anchor", Ta = its tick, pa = its
    ///   position); else its end when set with Te > T0 ("end anchor", Ta = Te, pa = pe); else none,
    ///   and the round is skipped. A round with Ta - T0 > k_backfill_max_span_ticks ticks is
    ///   skipped. For each remaining round, in ascending id order:
    ///   - T0 <= X < Ta: every projectile with that id is removed from `world->projectiles`, and
    ///     one copy is appended: `spawn` = {id, owner, owner_team, weapon, spawn_timestamp = T0,
    ///     origin = p0}; `live.position` = lerpPoint(p0, pa, (X - T0) / (Ta - T0)) (each axis
    ///     rounded to the mm); `prev_position` = that position; `velocity` per axis
    ///     round((pa - p0) / (Ta - T0)) in mm/s, clamped to +-k_max_wire_speed_mm_s; `motion`
    ///     k_free; `should_despawn` false; every other field default (as backfillRounds' copy).
    ///   - End anchor, Ta <= X < Ta + k_replay_round_end_window_ns, no projectile with that id in
    ///     `world`, and this round's despawning copy not yet appended since it was remembered: the
    ///     same copy with `position` = `prev_position` = pe and `should_despawn` true is appended
    ///     once.
    ///   - Otherwise nothing (X < T0; a sighting anchor at X >= Ta, where the recorded world holds
    ///     the round; an end anchor after its window).
    ///   Appended copies follow the world's existing projectiles. Nothing else in `world` changes.
    /// \pre world is non-null.
    void applyGhosts(WorldState* world, replay::RoundSightings const* sightings);

    /// \brief Beams: removes every queued beam round with `end_tick <= tick` and returns those whose
    ///   id is not a remembered seen id, in queue order. Rounds whose id was seen are dropped,
    ///   because the ledger already observes them. Rounds with a later end_tick stay queued.
    /// \detail Then forgets, so memory stays bounded over a long replay: every seen id last seen
    ///   more than k_trail_history_retention_ns before `tick` that no still-queued round has, and
    ///   every remembered beam fire and non-beam round whose fire tick lies more than
    ///   k_trail_history_retention_ns before `tick`.
    [[nodiscard]] std::vector<EndedRound> takeDue(TickPoint tick);

    /// \brief Forgets remembered fires, rounds, queued rounds and seen ids, as if
    ///   default-constructed.
    void reset();
};

}  // namespace unbound
```

`SpoolPublisher::publish` gains the trailing parameter `replay::RoundSightings const* sightings = nullptr`. Its Doxygen changes as follows (the rest is unchanged):
- In step 1, after the world decoded and before `prev_position` chaining, insert a **rounds step**. It runs only when this publish decoded its world; a failed decode keeps the previous world as now. Its parts:
  - (a) When `jumped`, the speed is negative, or the world tick is earlier than the last one observed since the last reset, the round queue and its read position are reset.
  - (b) At a positive speed (paused included): the queue notes the decoded world (`noteWorld`). It then reads the `k_game_events` of `oneShotsBetween(from, to)`, with `to` = min(p + k_replay_round_lookahead_ns, clock.end()) and `from` = the end of the last read, or p - k_replay_round_backscan_ns when nothing was read since the last reset or construction. It reads only when from < to, through `addEvents(decodeGameEvents(..), world.agents)`, and skips undecodable batches. Then `applyGhosts(&world, sightings)`.
  - (c) The prev-position chaining then sees the ghosts like every other projectile: a ghost id in the previously published world gets its previously published position.
- Step 4 keeps only the ledger part: `resetRounds()` under the reset conditions; otherwise `observeRounds(world)` (the world with ghosts) and `addEndedRounds(takeDue(world.tick))` when non-empty.

`publishLiveOrSpooled`'s Doxygen: "`SpoolPublisher::publish` (..., `&replay.liveSightings()`)".

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `replay/round_sightings.hpp` (new) | `//src/unbound/replay:round_sightings` | new |
| `replay/recording_session.hpp` | `//src/unbound/replay:recording_session` | 55 |
| `session/replay_beams.hpp` → `replay_rounds.hpp` | `//src/unbound/session:replay_beams` → `:replay_rounds` | 56 |
| `session/session_feed.hpp` | `//src/unbound/session:session_feed` | 54 |

`live_spool.cpp` (24 rdeps on `:live_spool`) changes only in its `.cpp`. No header the whole tree includes is touched; the largest is 56 of the tree. Size: 12 files (4 new or renamed), 2 modules (replay, session), about 80-110 coder turns.

### Derived data

None. There is no wire, snapshot, replay-format or map change, and no relation tests are involved. Recorded files are unchanged (the ghosts exist only in published views). The live buffer gains one `RoundSighting` (about 32 B) per late round until `clearLive`.

## Acceptance criteria

1. `src/unbound/replay/round_sightings.hpp` declares `RoundSighting` and `RoundSightings` with the Doxygen of the sketch.
2. `RecordingSession::liveSightings()` exists. `serverTick` and `clientWorld` observe their world when `settings.live_buffer` is on. `clearLive` clears the sightings.
3. `src/unbound/session/replay_beams.*` no longer exist. `src/unbound/session/replay_rounds.hpp` declares `ReplayRoundQueue` and the three constants of the sketch with that Doxygen. `grep -rn 'ReplayBeamQueue\|k_replay_beam_lookahead_ns\|replay_beams' src` is empty.
4. `SpoolPublisher::publish` has the `sightings` parameter (default nullptr), and its Doxygen describes the rounds step and step 4 as above. `publishLiveOrSpooled` passes `&replay.liveSightings()`. `replay_thread.cpp` and `replay_capture_feed.cpp` pass nothing.
5. The beam behaviour is unchanged: the existing beam tests (renamed) pass unmodified apart from the names.
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`RoundSightings::observe` / `find` / `clear` (with S = k_backfill_max_span_ticks × k_physics_tick_ns):
- d = 0 (the round held in its spawn tick): no sighting, and a later world holding it with d > 0 adds none.
- 0 < d ≤ S on its first observation: the sighting is that world's tick and that projectile's position. A later world with another position does not change it.
- Boundaries: d = S gives a sighting; d = S + 1 ns gives none (and no observation).
- d < 0 (a world tick earlier than the spawn): observed, no sighting.
- Several projectiles in one world: each by its own d.
- `clear()`: `find` is nullopt for every id. After that, the same id first held with 0 < d ≤ S gets a sighting again.
- `find` of an id never seen: nullopt.

`RecordingSession::liveSightings` (live_buffer on, server role): a world fed by `serverTick` with a round whose spawn is earlier than the world tick (within S) gives its sighting. After `clearLive()` it is gone. With `live_buffer` off, nothing is ever found. Client role: the same through `clientWorld`.

`ReplayRoundQueue::addEvents` / `applyGhosts` (X = world tick; fire at T0 with p0, end at Te with pe):
- No anchor (fire only, sightings null or without the id): the world is unchanged.
- End anchor:
  - X < T0: unchanged.
  - X = T0: one copy at p0.
  - T0 < X < Te: copy at lerpPoint(p0, pe, f) with its id, owner, weapon, spawn_timestamp T0, origin p0, k_free, should_despawn false, velocity (pe − p0)/(Te − T0).
  - X = Te with the world lacking the id: despawning copy at pe, appended once. A second call at the same or a later X within the window appends nothing.
  - X ≥ Te + window, with no earlier call: nothing.
  - X in [Te, Te + window) while the world holds the id: nothing.
  - Te ≤ T0: no anchor.
- Sighting anchor: for T0 ≤ X < Ta the copy is on the chord to the sighting, and it replaces a copy with that id already in the world (the result holds exactly one). For X ≥ Ta the world is unchanged, even with an end event set. The sighting wins over an end anchor. A sighting with tick ≤ T0 falls back to the end anchor.
- Span: Ta − T0 = 50 ticks fills; 50 ticks + 1 ns does not.
- Beam fires, `k_none` and flag-throw fires: never ghosted (beam fires keep the beam rule).
- A second `k_fire` with the same id does not move the first. An end event read before its fire is ignored. The second end event is ignored.
- `owner_team` comes from `agents` at `addEvents`, or 0 when the owner is absent.
- Several ghosts: appended in ascending id after the existing projectiles.
- `reset()`: nothing is ghosted afterwards until new events arrive.
- Precondition: `applyGhosts(nullptr, ...)` is undefined; do not test it.

`SpoolPublisher::publish` with ghosts:
- A reader whose worlds never hold round R. Its game events hold R's `k_fire` at T0 between two world records and its `k_despawn` at Te = T0 + 2 ticks. Publishing forward at 100 % on the 10 ms grid: some published `SessionView` world holds R at the fire position at T0. The view's ended rounds then list R with `muzzle` = the fire position and `end_position` = the despawn position.
- With a `RoundSightings` holding R's sighting (Ta, pa) and the reader's worlds holding R from a later record: at frames in [T0, Ta), the published R lies on the chord p0 → pa, and there is exactly one R per world.
- A publish with `jumped` to a position 200 ms after T0 (before Ta) shows the ghost on the next forward publish (back-scan).
- At a negative speed no ghost appears.

Smoke (`session` package, a `*_smoke_test` tagged like the existing ones, or extend `session_feed_test.cc`): a `RecordingSession` (server role, live_buffer on) is fed per-tick worlds in which round R appears 3 ticks after its fire, together with the `k_fire` datagram. Then `SpoolPublisher::publish(*liveReader(), clock, ..., &liveSightings())` frame by frame from before T0. Every frame in [T0, Ta) publishes R on the chord, and no published R is farther than 0.1 m from the chord or from the recorded path. A seeded scenario of that shape exercises the entry points the app uses.

Do not test: the constants' values (1 s, 500 ms, 100 ms, 50 ticks), the rounding of single mm beyond the lerpPoint rule, the forgetting in `takeDue` (internal), the probe measurements.

## Playtest steps

The orchestrator takes `P-REP-97` (next free) at merge:
- P-REP-97 Kill-cam and spooling rounds leave the muzzle (3D, 1280x720, `respawn_delay_s 3`, `kill_cam 1`).
  1. `./play --host` on `ubd_drop`, and a joiner `./play --connect 127.0.0.1`. Both take the heavy suit with the chaingun L, and the medium suit with the disc launcher. The host kills the joiner with the chaingun at about 10 m and at about 40 m, and with the disc at about 30 m.
     - Correct: in the joiner's kill-cam each tracer starts at the host's drawn gun and flies out; the 10 m bursts draw each tracer from gun to impact.
     - Wrong: tracers pop in 10 m or more ahead of the gun, or close-range bursts draw nothing.
     - Over-corrected: a tracer standing at the gun before the shot, or a round lingering at its impact beyond a frame.
  2. The same with the joiner killing the host (the host's kill-cam, from its k_low live buffer).
  3. As the joiner, spectate (8 on the spawn screen), rewind 10 s in the live timeline (spooling) while the host fires the chaingun at 10 m at a wall, and play at 25 % (Keypad -). Correct and Wrong as in step 1.

Supersedes: none. P-NET-42 keeps the file case.

## Sequencing

1. `replay/round_sightings.{hpp,cpp}` and its BUILD target. Builds alone.
2. `RecordingSession::liveSightings`, with the observe calls in `serverTick`/`clientWorld` and the clear in `clearLive`; BUILD dep. One commit (55 rdeps).
3. `git mv` of `session/replay_beams.{hpp,cpp,_test.cc}` → `replay_rounds.*`. Rename the class, the target and the constant in the renamed files, in `session/BUILD.bazel` and in `session_feed.{hpp,cpp}`, with no behaviour change. Builds and tests green.
4. `ReplayRoundQueue`: non-beam round memory in `addEvents`, `applyGhosts`, the forgetting in `takeDue`, the constants; BUILD deps.
5. `SpoolPublisher::publish`: the `sightings` parameter, the rounds step moved before chaining, the back-scan, step 4 reduced to the ledger part; Doxygen. Then `live_spool.cpp` passes `&replay.liveSightings()` and its Doxygen says so.

Steps 1-2 can run in parallel with another plan that does not touch `replay/recording_session.*`. Steps 3-5 conflict with any plan touching `session/session_feed.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (ghost-1..4, BASE 767a598, sanity passed in rounds 2-4).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene script; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (presentation only; no sim, no wire change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
