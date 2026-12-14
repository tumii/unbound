# PLAN-vgs-grab-timing-points: stand-grab points multiplied for a grab on the called time

Status: ready
Pair: normal
Backlog source: none (the developer's request in the planning session), quoted: "scoring: if the cap was done within 2s of the countdown, multiply the grab points by 3, within 4s by 2, within 6s by 1.5"
Concept sources: guidance/unbound - gameplay.csv row 9 ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"". The role points table is the developer's own numbers (`rules/role_points.hpp`), not a CSV row. No deviation or under-playtest file touches either.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third of three plans: runs after `PLAN-vgs-grab-call-line` has landed (it needs `voiceGrabCallSeconds`). Independent of `PLAN-vgs-grab-clock` (disjoint files).

## Goal

A capper who calls the grab time and keeps it earns more: a stand grab within 2 s of the called zero is worth 3 times its stand-grab points, within 4 s 2 times, within 6 s 1.5 times. This pays for the team communication the VGS exists for.

Decided with the developer: the window is symmetric (early or late alike), bounds inclusive; the factor multiplies on top of the existing grab-speed multiplier; only stand grabs score it (the only grabs that earn stand-grab points); the speaker's latest timed grab call counts, and the speaker's next grab of an enemy flag uses it up.

## Scope

- In: the server records each speaker's announced grab time when it admits a timed grab call; the stats fold multiplies the stand-grab credit by the timing percent; a used or stale call never pays twice.
- Out: showing the bonus anywhere (feed line, summary column, clock); bonus for any other credit (kills around the grab, assists); timing of captures.

## Current state

- `src/unbound/server/game_server.cpp:490` `admitVoiceCall(speaker, call)`: k_refused when `!acceptsVoiceCall`; rate limit on `m_voice_rate[speaker]` at `now_ns = toNanos(m_world.tick)`; else `recordVoiceLine` and k_said. `GameHost::routeVoiceCall` calls it before any delivery.
- `game_server.cpp:130` (resetWorld) clears `m_voice_rate`; `game_server.cpp:1151` calls `clearStatsLivesAndWindows(m_match_stats.memory)` whenever a live phase begins.
- `game_server.cpp:1043-1055` (the world step): when the phase is k_live and the mode is not roam, `foldMatchStatsStep(m_match_stats, StatsStepInputs{m_world, next, events, m_match, with_roles ? &roles : nullptr, m_spots, m_flag_denials})`; `events.flags` is the step's `std::vector<FlagEvent>` (`unbound/state/events.hpp:301`: `kind`, `agent`, `flag_team`, `agent_team`, `origin`).
- `src/unbound/rules/match_stats.hpp:44` `StatsStepInputs` (before, after, events, match, roles, spots, denials). Rule 4a+ (doc lines 120-126, code `match_stats.cpp` `foldGrab` ~line 285): `credit(g, rolePointsMilli(k_stand_grab, grabSpeedMultiplier(speedClassOf(speed)), role(g)))`, only for a stand grab (`before` had the flag k_home), only while `in.roles` is set.
- `src/unbound/rules/role_points.hpp`: `k_stand_grab` 300000 milli per unit, capper-owned; `roleSharePercent` 100 / 60 / 30 / 0; `grabSpeedMultiplier` 1..4. Every stand-grab credit is a multiple of 300000 * 30 / 100 = 90000, so `* 150 / 100` stays exact.
- `unbound/common/units.hpp`: `TickPoint`, `toNanos(TickPoint)`, `fromNanos(std::int64_t)`; `k_grab_window` etc. in match_stats.hpp are `NanosecondI64`.
- After PLAN-vgs-grab-call-line: `unbound/game/voice_rules.hpp` `voiceGrabCallSeconds(call)`, set exactly for a well-formed k_grab_route, k_grab_exit or k_grab_time with time_step >= 1. The client's offense clock uses the same function.

## Design

- New leaf header `src/unbound/rules/grab_timing.hpp` (header-only `cc_library` `grab_timing`, deps `//unbound/common:units`): the three windows and `grabTimingPercent`. Values from the draft: 2 s → 300, 4 s → 200, 6 s → 150, else 100.
- `StatsStepInputs` gains `std::map<std::uint64_t, TickPoint> const* grab_calls = nullptr` (last member, so every existing positional initializer compiles): each agent's announced grab time (the zero) on the server's world clock. Rule 4a+ becomes `credit(g, rolePointsMilli(k_stand_grab, grabSpeedMultiplier(speedClassOf(speed)), role(g)) * p / 100)` with `p = grabTimingPercent(current - zero)` when `in.grab_calls` is non-null and holds g, else 100. The fold only reads the map.
- `GameServer` keeps `std::map<std::uint64_t, TickPoint> m_grab_calls` (ordered: deterministic). It is server metadata like `m_voice_rate`, never on WorldState, a snapshot or the wire.
  - In `admitVoiceCall`, on k_said only: when `voiceGrabCallSeconds(call)` is set, `m_grab_calls[speaker] = m_world.tick + fromNanos(seconds * 1'000'000'000)`. A later timed grab call replaces it; time_step 0, other lines, refused and rate-limited calls change nothing. This is the client clock's rule: the same predicate and "the same speaker's newer call replaces".
  - The step passes `&m_grab_calls` in StatsStepInputs. After the stats block (whether or not the fold ran), every `FlagEvent` of the step with `kind == k_grabbed` erases its `agent`'s entry: a grab uses up the call, stand grab or not.
  - Cleared in resetWorld (beside `m_voice_rate.clear()`) and when a live phase begins (beside `clearStatsLivesAndWindows`), so a warmup call never pays in the live phase.
  - No pruning of stale entries: an entry more than 6 s past its zero pays 100 %, and the map holds at most one entry per speaker.
- Worked numbers (capper, still grab, `grabSpeedMultiplier` 1, so 300000 milli): offset 0 → 900000; 3 s late → 600000; 5 s early → 450000; 7 s → 300000. An offense holder (60 %) at offset 0: 180000 * 3 = 540000. A flex holder (30 %), ludicrous (4): 360000 * 150 / 100 = 540000 at 6 s.
- Dependencies: rules → common (existing); server → game:voice_rules (existing, via acceptsVoiceCall). No new module edge.

### Public API sketch

```cpp
// src/unbound/rules/grab_timing.hpp (new)
/// \brief A stand grab this close to its announced time (either side, inclusive) scores 3x.
inline constexpr NanosecondI64 k_grab_timing_triple_window = 2'000'000'000 * ns;
/// \brief ... 2x.
inline constexpr NanosecondI64 k_grab_timing_double_window = 4'000'000'000 * ns;
/// \brief ... 1.5x.
inline constexpr NanosecondI64 k_grab_timing_half_window = 6'000'000'000 * ns;

/// \brief The percent a stand grab's points are multiplied by when it happens `offset` after
///   its announced grab time (negative: before it): 300 when |offset| <=
///   k_grab_timing_triple_window, 200 when <= k_grab_timing_double_window, 150 when <=
///   k_grab_timing_half_window, 100 otherwise. Pure.
/// \pre offset is not the most negative NanosecondI64 value (its absolute value fits).
[[nodiscard]] constexpr std::int64_t grabTimingPercent(NanosecondI64 offset);

// src/unbound/rules/match_stats.hpp, StatsStepInputs, appended:
    /// \brief Each agent's announced grab time on the server's world clock
    ///   (GameServer::grabCallZero); null = no timing bonus this step.
    std::map<std::uint64_t, TickPoint> const* grab_calls = nullptr;

// foldMatchStatsStep \detail rule 4a+ becomes:
///      a+. Stand grab points, on that stand grab by g (team T) of a flag of team U: credit(g,
///         rolePointsMilli(k_stand_grab, grabSpeedMultiplier(speedClassOf(speed)), role(g)) * p
///         / 100), where p = grabTimingPercent(current - (*in.grab_calls)[g]) when
///         `in.grab_calls` is set and holds g, else 100 (exact: every stand-grab credit is a
///         multiple of 90000). Then each `recent_kills` entry ... (unchanged)

// src/unbound/server/game_server.hpp
/// \brief Admits `call` ... (existing text), and on k_said, when voiceGrabCallSeconds(call) is
///   set, records the speaker's announced grab time: the world tick at admission plus that many
///   seconds, replacing the speaker's earlier one (grabCallZero). Refused and rate-limited calls
///   record nothing.
[[nodiscard]] VoiceAdmission admitVoiceCall(std::uint64_t speaker, VoiceCall call);

/// \brief `speaker`'s announced grab time, if any: set by admitVoiceCall; erased in the step in
///   which `speaker` grabs any enemy flag (a k_grabbed FlagEvent with agent == speaker, after
///   that step's stats fold has read it), by resetWorld, and for everyone when a live phase
///   begins. The stats fold reads every entry as StatsStepInputs::grab_calls.
[[nodiscard]] std::optional<TickPoint> grabCallZero(std::uint64_t speaker) const;
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/rules/grab_timing.hpp` (new) | `//src/unbound/rules:grab_timing` | 0 today |
| `src/unbound/rules/match_stats.hpp` | `//src/unbound/rules:match_stats` | 140 |
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 138 |

`StatsMemory` (`unbound/state/match_stats.hpp`, 448 rdeps) is deliberately not touched: the calls live on GameServer and enter the fold as an input. Size: 7 files (grab_timing.hpp, rules BUILD, match_stats.hpp/.cpp, game_server.hpp/.cpp, server BUILD if the dep is missing), modules rules and server, about 50 coder turns.

### Derived data

None. No WorldState, snapshot, wire, replay or kernel change. Replays carry no stats, so no recorded file changes meaning.

## Acceptance criteria

- `grabTimingPercent` is the only place the 300/200/150/100 steps appear; `foldGrab` multiplies the stand-grab credit by it and by nothing else new.
- `admitVoiceCall` records through `voiceGrabCallSeconds` (grep), not a local list of lines.
- `m_grab_calls` is cleared in resetWorld and at the live-phase start, and k_grabbed events erase entries after the fold (code order in the step).
- No other credit in `foldMatchStatsStep` changes (diff touches only rule 4a+'s credit line and the input struct).
- `tools/run_tests.sh` and the four merge-gate scripts pass.

## Test contract

- `grabTimingPercent`, integer ns, so boundaries are exact: 0 → 300; ±k_grab_timing_triple_window → 300; ±(triple + 1 ns) → 200; ±k_grab_timing_double_window → 200; ±(double + 1 ns) → 150; ±k_grab_timing_half_window → 150; ±(half + 1 ns) → 100; a large value (1 h either side) → 100. The most negative value is a precondition violation (undefined, not tested).
- `foldMatchStatsStep` rule 4a+ (synthetic before/after worlds as the existing match_stats tests build them, roles set): with `grab_calls` holding g at zero Z and a stand grab at `after.tick`:
  - offset 0, still grab, capper: credit = 3 × the credit with `grab_calls` null (relation, not a literal).
  - offset within the double and the half window: 2× and 1.5× that credit; beyond the half window: equal to it.
  - Stacks: a fast grab (speed class k_fast) at offset 0 is 3 × the fast credit without a call.
  - Holder share: an offense-role grabber at offset 0 gets 3 × its 60 % credit; a flex grabber 3 × its 30 % credit; exact integers.
  - `grab_calls` holding another agent only, or null: no change. A non-stand grab (flag not k_home in `before`) with a call: no stand-grab credit at all (as today). `in.roles` null: no credit (as today).
  - Kill-around-grab credits in the same step are unchanged by a call.
- `GameServer::grabCallZero`: after an admitted `{k_grab_time, step 2}` at world tick t: t + 10 s. A later admitted `{k_grab_exit, west, step 1}` replaces it (its tick + 5 s). An admitted time_step-0 grab call, a k_capper_incoming call and a rate-limited timed grab call leave it unchanged; a refused call (offense role saying k_grab_time) records nothing. resetWorld empties it. A warmup-to-live transition empties it.
- Smoke (GameHost, ctf, live via `stageLiveMatch`, roles: capper chosen): the capper routes `{k_grab_time, k_team, k_radio, none, none, 1}`; the world steps until 5 s have passed, then the capper is placed (`placeAgent`) on the enemy flag stand so it grabs within one tick. The capper's match-table `extra_points_milli` grows by 3 × `rolePointsMilli(k_stand_grab, grabSpeedMultiplier(class of its grab speed), k_capper)`, and `grabCallZero(capper)` is empty afterwards. A second run with no call grows by 1 × that amount.
- Do not test: the window values themselves as literals beyond the named constants, the map's container type.

## Playtest steps

None: every rule here is asserted by the test contract and nothing is drawn.

## Sequencing

1. `rules/grab_timing.hpp` and its BUILD target (leaf, nothing uses it yet).
2. `rules/match_stats.hpp/.cpp`: `StatsStepInputs::grab_calls`, rule 4a+ doc and `foldGrab`'s credit line; BUILD dep on `:grab_timing`. The server still passes nothing, so behaviour is unchanged and the tree is green.
3. `server/game_server.hpp/.cpp`: `m_grab_calls`, the record in `admitVoiceCall`, `grabCallZero`, the input pointer in the fold call, the erase after the stats block, both clears.

Runs after PLAN-vgs-grab-call-line; parallel with PLAN-vgs-grab-clock (disjoint files).

## Open questions

None.
