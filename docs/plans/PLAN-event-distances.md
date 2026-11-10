# PLAN-event-distances: match events carry a crater cause and midair, pass and return distances

Status: ready
Pair: normal
Backlog source: docs/backlog/update-hud.md ("event log messages shorter/smaller": "(midair over n m) who --WEAPON-> whom", "who cratered", "(with n kph/over n m) who grabbed/caught/returned [FLAG]")
Concept sources: guidance/unbound - hud.csv has no event-log row; the lines are the draft's. No deviation or under-playtest file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The server tells every client three things the event log is going to print and cannot know today: that a self-kill was a crash into a surface, how far a midair kill's round flew, and how far a flag was passed or brought home.
This is the data half of the draft's event-log block; the wording half (PLAN-eventlog-lines) reads these fields and changes no data.

## Scope

- In:
  - `MatchEventData::distance_mm` and `k_kill_detail_crater` (`unbound/game/match_event.hpp`).
  - A server-side origin memory with a per-step fold, `rules/event_distances.hpp`, owned by `GameServer`, read by `stepMatch` through `MatchContext`.
  - The field on the wire (`net/messages.cpp` `k_match_event`) and the replay format version.
- Out:
  - Any change to `ui/event_log.hpp` texts or the HUD (PLAN-eventlog-lines). After this plan a crater still reads "k-ed out" and no distance is shown.
  - Any change to `stepWorld`, `WorldState`, snapshots or the kernel hash.
  - `rules/match_stats` keeps its own round and throw memory. Follow-up for the developer: let the stats fold read `EventOrigins` instead of `StatsMemory::rounds` and `flag_throws`.
  - Issue 26-09-23-03 (a death by being knocked into a surface credits nobody) stays open; such a death is a crater here.

## Current state

- `unbound/game/match_event.hpp`: `MatchEventData {kind, round_index, subject_agent, other_agent, winner_team, detail, value}`. k_kill: `detail` = weapon byte or `k_kill_detail_melee` 250 / `_environment` 251 / `_collision` 252; `value` = `k_kill_value_midair` (1) or 0. k_flag_taken: `value` = grabber speed mm/s, `detail` 0 stand / 1 ground / 2 air. k_flag_returned: `detail` 0 by agent / 1 timer / 2 intercepted.
- `src/unbound/rules/match.cpp` `MatchCall::announceStep` (line 807) builds these from `WorldStepEvents`. A self-kill (`killer == victim`) always gets `k_kill_detail_environment`, whether it was the K key, an own blast or a surface impact.
- `unbound/state/events.hpp`: a surface impact raises `DamageEvent{victim, victim, amount, position, velocity, k_environment}` (`physics/world_step.cpp` line 234); a death is attributed from the last `DamageEvent` on the victim with `amount > 0`; a death with none (the K key) defaults to `k_environment`. `DamageEvent::projectile_id`, `position` (the target's) and `midair` exist. `FireEvent` carries `projectile_id` and the muzzle `position`. `FlagEvent {kind, agent, flag_team, agent_team, origin}`.
- `unbound/state/projectile.hpp` `ProjectileSpawn` holds no origin, so the sim cannot report a flight distance without a state change.
- `src/unbound/rules/match_stats.cpp` computes the same midair distance (`midairDistance`: muzzle to the attributed `DamageEvent::position`, line 139 and 376) from `StatsMemory::rounds`, but `GameServer::tick` folds it only in live, non-roam matches (`game_server.cpp` line 872).
- `src/unbound/server/game_server.cpp`: `stepWorld` at line 870 (`m_world` is the world before, `next` after), `stepMatch(m_match, events, matchContext())` at line 941.
- `src/unbound/rules/match.hpp` `MatchContext {map, world, match_stats}`.
- `src/unbound/net/messages.cpp` `encodeMatchEvent` / `decodeMatchEvent` (line 1096): every integer as u64 LE; a k_kill `value` other than 0 or 1 throws "net message: bad kill value".
- `src/unbound/replay/stream_memory.cpp` records `k_match_event` datagrams, so their layout is part of a recording; `k_replay_format_version` = 6 (`replay/replay_format.hpp`).
- Readers of the kill detail bytes outside rules and ui: `session/local_death.hpp` (line 45).

## Design

Modules: `game` (one data header), `rules` (new leaf, `match`), `server`, `net`, `replay` (one constant). New edges: `rules:event_distances` -> `//unbound/state` (events, world, flag), `//unbound/common`; `rules:match` -> `rules:event_distances`; `server` -> `rules:event_distances`. All inside what MAP allows for `rules` and `server`. Server thread only; nothing in the sim.

- `EventOrigins` lives in `GameServer` (`m_event_origins`), cleared wherever the world is rebuilt (the places that reset `m_match_stats.memory`). `GameServer::tick` calls `foldEventOrigins(m_event_origins, m_world, next, events)` right after `stepWorld`, in every phase and mode, and passes the returned `StepDistances` to `stepMatch` through `MatchContext::distances`.
- `announceStep` copies `death_mm[i]` into the i-th death's kill event and `flag_mm[i]` into the i-th flag event's announcement, and sets `k_kill_detail_crater`.
- Distances are 3D, rounded to mm, clamped to `[0, INT32_MAX]`; 0 means "none".
- Wire: `distance_mm` is appended to the `k_match_event` payload as one u64 LE after `value`. `k_replay_format_version` becomes 7. No protocol version exists; old peers fail to decode (accepted in dev).

Numbers: none new; `k_kill_detail_crater = 253` is the next free sentinel above `k_kill_detail_collision`.

### Public API sketch

```cpp
// unbound/game/match_event.hpp

/// \brief `MatchEventData::detail` for a k_kill where the victim killed itself by hitting a
///   surface: `killer == victim` and the death is attributed from a `DamageSource::k_environment`
///   DamageEvent. Every other self-kill (the suicide key, an own blast) stays
///   k_kill_detail_environment.
inline constexpr std::uint8_t k_kill_detail_crater = 253;

struct MatchEventData {
    // ... existing fields unchanged ...
    /// \brief A distance in mm, 0 = none. k_kill: how far the killing round flew, muzzle to the
    ///   victim, when the kill is a midair and the round's muzzle is known. k_flag_taken with
    ///   detail 2 (caught in the air): from where the flag was thrown to the catcher, when it
    ///   was thrown by an agent. k_flag_returned with detail 0 or 2: from the flag's place
    ///   before the return to its stand. Every other kind and case: 0. Never negative.
    std::int32_t distance_mm = 0;
};
```

The per-kind table in `MatchEventData`'s Doxygen gains the same three statements and, for k_kill, "detail ... / k_kill_detail_crater".

```cpp
// src/unbound/rules/event_distances.hpp   (target //src/unbound/rules:event_distances)

/// \brief What the server remembers between steps to measure event distances.
struct EventOrigins {
    std::map<std::uint64_t, Vec3Point<ExactLength>> round_muzzle;  ///< projectile id -> muzzle
    /// Indexed by flag team id: where that flag's last throw started, while it is still out.
    std::array<std::optional<Vec3Point<ExactLength>>, k_max_teams + 1> flag_throw;
    [[nodiscard]] bool operator==(EventOrigins const&) const = default;
};

/// \brief One step's distances, aligned with that step's event lists.
struct StepDistances {
    std::vector<std::int32_t> death_mm;  ///< one per `events.deaths` entry, same order
    std::vector<std::int32_t> flag_mm;   ///< one per `events.flags` entry, same order
    [[nodiscard]] bool operator==(StepDistances const&) const = default;
};

/// \brief Folds one world step into `origins` and returns the step's distances.
/// \pre `after` was produced by stepWorld from `before` with `events`; called once per step in
///   tick order.
/// \detail Distances are 3D, rounded to the nearest mm and clamped to [0, INT32_MAX]. An agent's
///   position is read from `before`, else from `after`; an agent in neither gives 0. In order:
///   1. Every `round_muzzle` entry whose id is not a projectile of `before` is erased.
///   2. Every FireEvent adds `round_muzzle[projectile_id] = position`.
///   3. `death_mm[i]` for `events.deaths[i]`: 0 unless `midair`. Else with D = the last
///      DamageEvent of `events.damage` whose target is the victim and whose amount > 0: the
///      distance from `round_muzzle[D.projectile_id]` to `D.position`; 0 when there is no such
///      D, `D.projectile_id == 0`, or the id has no entry.
///   4. `flag_mm[i]` for `events.flags[i]`, in list order, each event also updating the memory
///      of its `flag_team` (a `flag_team > k_max_teams` gives 0 and changes nothing):
///      - k_thrown: 0; `flag_throw[flag_team]` = the thrower's position.
///      - k_grabbed with origin k_air: the distance from `flag_throw[flag_team]` to the
///        grabber's position in `after` (else `before`) when a throw is remembered, else 0;
///        then the entry is cleared.
///      - k_returned with an origin other than k_timer: the distance from that flag's
///        `live.position` in `before` to its `spawn.stand`; 0 when `before` has no flag of
///        that team; then the entry is cleared.
///      - every other flag event: 0; the entry is cleared.
///   So a throw and its catch in two different steps measure the pass; a round keeps its
///   muzzle through the step in which it ends. Pure apart from `origins`.
[[nodiscard]] StepDistances foldEventOrigins(EventOrigins& origins, WorldState const& before,
                                             WorldState const& after,
                                             WorldStepEvents const& events);
```

```cpp
// src/unbound/rules/match.hpp

struct MatchContext {
    GameMap const& map;
    WorldState const& world;
    StatsTable const* match_stats = nullptr;
    /// This step's distances from foldEventOrigins, aligned with the `events` given to
    /// stepMatch; nullptr or a shorter list reads as 0 for the missing entries.
    StepDistances const* distances = nullptr;
};
```

`stepMatch`'s Doxygen, announcement step: "detail k_kill_detail_crater for a self-kill whose last DamageEvent on the victim with amount > 0 has source k_environment, k_kill_detail_environment for every other self-kill"; "distance_mm = ctx.distances->death_mm[i] for the i-th death, flag_mm[i] for the i-th flag event's announcement, 0 without them".

`net/messages.hpp`, `encodeMatchEvent` / `decodeMatchEvent` Doxygen: "payload ends with `distance_mm` as u64 LE; decode throws std::runtime_error("net message: bad event distance") for a value above INT32_MAX and "net message: truncated match event" for a datagram shorter than the full layout".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/game/match_event.hpp` | `//unbound/game:match_event` | 317 |
| `rules/match.hpp` | `//src/unbound/rules:match` | 81 |
| `net/messages.hpp` (Doxygen) | `//src/unbound/net:messages` | 134 |
| `rules/event_distances.hpp` (new) | new leaf | server, rules:match |

`match_event.hpp` is included by most of the tree: its edit is step 1, alone, and adds only a defaulted trailing member and a constant, so every aggregate initializer in the tree keeps compiling.
Size: about 11 files (the header, the new leaf's `.hpp`/`.cpp`/BUILD entry, `match.hpp`/`.cpp`, `game_server.hpp`/`.cpp`, `messages.hpp`/`.cpp`, `replay_format.hpp`), five modules with one-line edits in three of them, about 80 coder turns. The module count is over the usual three; it cannot be cut further without leaving the field unsent.

### Derived data

- `k_replay_format_version` 6 -> 7 (recordings store `k_match_event` datagrams): in scope. STATUS "Current versions" is the orchestrator's.
- Snapshot version, kernel hash: unchanged (no sim or snapshot change); `kernel_identity_test` must pass untouched.
- Readers that branch on `k_kill_detail_environment` (`grep -rn k_kill_detail_environment src unbound tools tests`): `session/local_death.hpp` and `ui/event_log.hpp`. `event_log.hpp` already treats any self-kill as "k-ed out" by `subject == other`; in `local_death` treat `k_kill_detail_crater` exactly like `k_kill_detail_environment`.

## Acceptance criteria

- `MatchEventData{}` has `distance_mm == 0`; `k_kill_detail_crater` is above every `weapon::WeaponType` byte and differs from the three existing sentinels.
- A scripted fall that kills (through `GameServer::tick`) yields a k_kill with `subject == other` and `detail == k_kill_detail_crater`; the suicide key and a self-kill by an own blast yield `k_kill_detail_environment`.
- A midair kill yields `distance_mm` equal to `rules/match_stats`' longest-midair-kill value for the same step (live, non-roam), and the same value in warmup and in roam; a non-midair kill yields 0.
- A flag thrown by one agent and caught in the air by another, in any mode with flags, yields a k_flag_taken (detail 2) whose `distance_mm` is the throw-to-catch distance; a flag caught after a drop yields 0; `value` (speed) is unchanged in both.
- A touch return and an air interception yield the flag's distance from its stand; a timer return yields 0.
- `decodeMatchEvent(encodeMatchEvent(e)) == e` for every kind including a non-zero `distance_mm`.
- `k_replay_format_version == 7`; `kernel_identity_test` unchanged and green.
- `git diff` shows no change under `src/unbound/physics`, `src/unbound/ui`, `src/unbound/render`.

## Test contract

- `foldEventOrigins`:
  - rounds: fired in step n, killing midair in step n (same step), in step n+k, after the round left `before` (entry erased, distance 0); attributed event without projectile id (melee, collision): 0; `midair == false`: 0; two deaths in one step each get their own distance; a zero-amount later DamageEvent does not win attribution.
  - flags: throw then air catch in a later step (distance = thrower's position at the throw to the catcher), throw then ground pick-up (0, memory cleared), throw then touch return, drop then air catch (0), timer return (0), touch return and interception (flag position in `before` to stand), a team id above `k_max_teams` (0, memory unchanged), two flags' throws kept apart.
  - result sizes always equal `events.deaths.size()` / `events.flags.size()`; rounding to the nearest mm; a distance beyond INT32_MAX clamps (construct with far points).
  - Precondition violations (events of another step) are undefined, not tested.
- `stepMatch`: with `distances == nullptr` every `distance_mm` is 0; with a list shorter than the events the missing ones are 0; crater detail for each of the three self-kill classes; an enemy kill by `k_environment` cause keeps its existing detail.
- `encodeMatchEvent` / `decodeMatchEvent`: round trip per kind; `distance_mm` 0, 1, INT32_MAX; a payload with the distance word INT32_MAX + 1 throws; a datagram one byte short throws.
- Smoke: a `GameServer` on a flat map: one agent throws its flag to a teammate who catches it in the air; the server's match events of that tick hold one k_flag_taken with detail 2 and `distance_mm` within 1 mm of the two positions' distance.
- Must not be tested: the value 253, `EventOrigins`' container types, where `GameServer` stores it.

## Playtest steps

None of its own: nothing visible changes until PLAN-eventlog-lines, whose step P-HUD-40 covers the numbers.

## Sequencing

1. `unbound/game/match_event.hpp`: the constant, the member, Doxygen. Whole tree rebuilds once; green.
2. `rules/event_distances.hpp` / `.cpp` and its BUILD target. Leaf, green alone.
3. `rules/match.hpp` (`MatchContext::distances`, Doxygen) and `match.cpp` (`announceStep`: crater detail, copy distances). BUILD dep on `:event_distances`.
4. `server/game_server.hpp` / `.cpp`: `m_event_origins`, fold after `stepWorld`, pass through `matchContext()`, clear on world rebuild. `session/local_death` crater handling.
5. `net/messages.cpp` / `.hpp` and `replay/replay_format.hpp` in one commit (layout and version together).

Parallel with the HUD layout plans (disjoint files). PLAN-eventlog-lines comes after step 5.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Current state cited from code read for this plan.
- [x] No geometric or search premise; no probe.
- [x] No playtest or issue ID claimed (26-09-23-03 exists); no scene shots; no "with tests".
- [x] New edges stay inside MAP's `rules` and `server` rules; no cycle (`event_distances` is below `match`).
- [x] Blast radius filled in; the shared header is step 1 alone. Module count is above three and said so.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
