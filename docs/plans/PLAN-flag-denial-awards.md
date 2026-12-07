# PLAN-flag-denial-awards: "Closest flag denial" and "Closest clutch return" awards

Status: ready
Pair: normal
Backlog source: none (the developer's request in the planning session, quoted under Goal)
Concept sources: guidance/unbound - menus.csv row "stats","we all love bars moving from left to right, right? track your progress for yourself, ..." (loose: the end screen is where a player reads their match); no guidance row defines awards, no deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 3. Part 2 is `PLAN-flag-denial-feed.md` (server one-shot event + live event-log line), part 3 is `PLAN-flag-denial-replay.md` (replay timeline markers). Each part leaves `main` green; 2 needs this plan's `GameServer::flagDenials()`, 3 needs part 2's event kind.

## Goal

The developer's request: "Add a new accolade: 'flag denied', with top stat in end screen 'closest flag denial'. [...] What is awarded: a clutch play where a flag would have been taken/returned by an enemy player. This also applies to rabbit where the flag is same team, but can be taken by all. Measured as player took a flag <500ms before an enemy would have touched it. Would have evaluated by their current trajectory propagated forward but with a slightly increased grab radius [...] (to account for steering, very tight margin denies). Also add its twin: 'clutch return' for returning an own flag shortly before the enemy could pick it up (any mode where you return a flag)."

This plan gives the server a detector for these two plays and turns them into two end-screen awards (the existing award lines in the match summary: clickable, replaying the moment). Flag games turn on plays like these, and the summary does not record them today.

Decided with the developer:
- The prediction's horizontal radius is 1.5 x the real touch radius (2.25 m).
- The prediction applies the real touch's line-of-sight test (`flagLineClear`, the grab-through-floor fix), so geometry between the enemy and the flag rules a touch out.
- The prediction steps in 50 ms and falls back to 10 ms only to break a tie between enemies.
- The replay marker comes from a server event (part 2). A live event-log line is wanted (part 2).

## Scope

- In: `findFlagDenials` (new `src/unbound/server/flag_denials.hpp/.cpp`): per world step, which grabs are denials and which returns are clutch returns, with the denied enemy and the margin.
- In: the data type `FlagDenial` / `FlagDenialKind` in `unbound/state/match_stats.hpp`.
- In: two `MatchStatsRow` highlights (`closest_flag_denial`, `closest_clutch_return`) folded by `foldMatchStatsStep` and merged by `foldMatchStatsRow`.
- In: two `AwardKind`s (`k_closest_flag_denial`, `k_closest_clutch_return`) picked by `pickAwards` in every mode (smallest margin wins). They get labels and value text in the summary layout, and the k_match_summary codec carries them.
- In: `GameServer` computes the step's denials once per folded tick, passes them to the fold, and exposes them as `flagDenials()`.
- Out: the one-shot event and the event-log line (part 2), replay markers (part 3); counts of denials per player or a table column; any change to the real grab rules or to `flagLineClear`.

## Current state

- Awards: `src/unbound/rules/awards.hpp` `pickAwards(ModeKind, span<SummaryRow const>)`:
  - There are per-mode kind lists in `AwardKind` order: a CTF list and an "every other mode" list. Per kind, the best qualifying row wins.
  - Highlight kinds read a `StatHighlight` (`highlightOf`). `smallestWins` names the kinds where the smallest value wins.
  - Ties go to the earlier `moment.tick`, then the lower agent id (`awards.cpp` `bestOf`).
- Data: `unbound/state/match_stats.hpp`:
  - `StatHighlight {value, tick, other_agent, set}`.
  - `MatchStatsRow`: counts, then eight highlights ending in `best_damage_window`, then `accuracy`.
  - `AwardKind`: 12 values, "in display order"; `k_award_kind_count = 12`.
  - `Award {kind, agent_id, value, moment}`.
  - The header includes `units.hpp`.
- Fold: `src/unbound/rules/match_stats.hpp`:
  - `StatsStepInputs {before, after, events, match, roles, spots}`.
  - `foldMatchStatsStep`: numbered steps 0 to 6. Step 4 is flags; its event-to-flag-index rule is reused below.
  - `foldMatchStatsRow`: highlight merge, larger or smaller per kind; an unset highlight never wins, and on equal values `into`'s is kept.
  - The `rules` package may not depend on `physics` (`src/unbound/rules/BUILD.bazel` header comment; `scripts/dependency_rules.txt` lists rules -> state, game, kinematics, world only).
- Server: `src/unbound/server/game_server.cpp` `GameServer::tick()` lines 949-958:
  - It calls `stepWorld(m_world, input, m_map, ...)`.
  - Then, inside `if (m_match.phase == MatchPhase::k_live && m_match.rules.kind != ModeKind::k_roam)`, it builds roles and calls `foldMatchStatsStep(m_match_stats, StatsStepInputs{m_world, next, events, m_match, roles-or-null, m_spots})`.
  - Spots set the pattern: they are computed per tick into `m_spots`, exposed as `spots()` (`game_server.hpp:883`) and passed to the fold as a span.
  - The server may depend on physics, rules, world, kinematics, state and game (`dependency_rules.txt`).
- Summary:
  - `GameServer` builds summaries with `pickAwards` (`game_server.cpp:1159`).
  - Wire: `src/unbound/net/messages.hpp` `encodeMatchSummary`/`decodeMatchSummary` (doc lines 649-670). A row carries "its eight highlights" through `messages.cpp` `highlightsOf` (`std::array<StatHighlight*, 8>`, line 573). The decoder rejects an award kind `>= k_award_kind_count` (line 711).
  - Client: `src/unbound/ui/match_summary_layout.hpp` `awardLabel` and `awardValueText` (exhaustive switches in `.cpp` lines 236-297). `src/unbound/app/match_summary_screen.cpp` draws one line per award (a button when replayable) and sizes the awards child to the line count; the rows area shrinks to make room, down to `k_rows_min_height`.
- Flag touch rules:
  - `unbound/game/flag.hpp`: `k_flag_grab_radius_mm` = 1500 mm (horizontal), `k_flag_grab_half_height_mm` = 3000 mm, `armCanHandleFlag(ArmItem)`.
  - `unbound/kinematics/flag.hpp`: `flagIsOwn`; `flagHandleable` (a flag that is not own: k_home or k_dropped; own: k_dropped; false for k_carried and k_flying); `flagTouches` (horizontal and vertical bounds, inclusive).
  - `src/unbound/physics/flag_step.cpp` `resolveFlagTouches` needs both `flagTouches(flag, agent.live.body.position)` (the feet) and `flagLineClear(map, agent, flag.live.position)`. Acting agents need `armor > 0`, `spawn_hold_remaining_ns == 0` and `!isOvercharged` (`unbound/kinematics/agent_queries.hpp`).
  - A k_flying flag is grabbed (not own) or returned (own) by any team, except by its launcher during `k_flag_owner_catch_grace_ns`. Team 0 agents never return a flag, and treat every flag, a team 0 flag included, as another team's.
- Line of sight: `src/unbound/physics/flag_line.hpp` `flagLineClear(GameMap const&, PlayerState const& agent, Vec3Point<ExactLength> const& flag_base)`, target `//src/unbound/physics:flag_line` (public):
  - It runs from the agent's capsule core (read from `agent.live.body.position` and its suit) to the pole.
  - Terrain, region solids and structures block the line; agents, deployables and flags do not.
  - `\pre`: the agent's suit is valid and the map's layer heights are finite.
  - This is the landed fix for `docs/backlog/fix-bug-flag-grabable-throug-floor.md` (STATUS `docs/status/combat.md` line 14).
- `FlagLive` (`unbound/state/flag.hpp`): `position` (pole base); `velocity` is meaningful while k_flying (zero for k_dropped).
- Teams: `src/unbound/rules/enemy.hpp` `isEnemy(match, a, b)` (target `//src/unbound/rules:enemy`, public): distinct ids and different teams, or both team 0. So in rabbit every other player is an enemy. Rabbit is ffa with flag scoring and the MERC (team 0) flag (`docs/status/modes.md`, `configs/rabbit.server.cfg`).
- STATUS: `docs/status/modes.md` "Match end, summary and stats". No open issue covers denials. `docs/issues/low-26-10-29-21-match-summary-follow-ups.md` (f) already lists summary layout clipping risks and stays open.

## Design

Modules: `server` (new detector + wiring), `state` (data header), `rules` (fold + awards), `net` (summary codec), `ui` (labels).

New target `//src/unbound/server:flag_denials` with these deps: `//src/unbound/physics:flag_line`, `//src/unbound/rules:enemy`, `//src/unbound/world:map_data`, `//unbound/kinematics:flag`, `//unbound/kinematics:agent_queries`, `//unbound/kinematics:tuning`, `//unbound/game:flag`, `//unbound/state:agent`, `//unbound/state:world`, `//unbound/state:events`, `//unbound/state:match`, `//unbound/state:match_stats`, `//unbound/common:units`, `//unbound/common:vec3`. It is used by `//src/unbound/server:game_server`. All of these are allowed server edges. `rules:match_stats` only needs the `FlagDenial` type from `state:match_stats`, which it already depends on. No new package-level edge.

Threads: everything runs on the server's tick thread, as the fold does today. Stats are server-only (never in `WorldState` or a snapshot). No sim change.

Numbers (all in `server/flag_denials.hpp`):
- `k_flag_denial_window` = 500 ms: the draft's "<500ms", half-open.
- `k_flag_denial_step` = 50 ms: the developer's decision. The coarse samples are t = 0, 50, ..., 450 ms (ten samples, all < the window).
- The tie step is `k_physics_tick_ns` (10 ms, `unbound/kinematics/tuning.hpp`): the developer's decision, used only to separate enemies tied on the same coarse sample.
- `k_flag_denial_radius_mm` = `k_flag_grab_radius_mm * 1.5` (= 2250 mm): the developer's decision. The vertical bound stays `k_flag_grab_half_height_mm`.
- Prediction at constant velocity (engineering choice, "current trajectory propagated forward"). Over 0.45 s gravity moves a falling body at most 0.99 m, inside the 3 m vertical bound.
- Consequences of the 50 ms step, accepted:
  - A touch first predicted after 450 ms and before 500 ms is not seen.
  - Margins are multiples of 50 ms unless a tie was refined.
  - An enemy can cross the 4.5 m disc between two samples only above 90 m/s, or on a chord shorter than its 50 ms travel.
- A margin of 0 is a real case: the enemy is already inside the enlarged radius with a clear line on the tick of the grab (it lost by agent order, or stood between 1.5 m and 2.25 m).

Fold step 4e (after 4d): per `FlagDenial d` of `in.denials`, `k_denial` updates `d.actor`'s `closest_flag_denial` and `k_clutch_return` updates `closest_clutch_return`. Value = `d.margin` in ns, tick = current, other = `d.denied`. It replaces the highlight when unset or strictly smaller. Both tables, as every rule.

`GameServer::tick()`: inside the existing live-and-not-roam block, before `foldMatchStatsStep`, set `m_flag_denials = findFlagDenials(m_map, m_world, next, events, m_match);` and pass `m_flag_denials` as `StatsStepInputs::denials`. On every other tick `m_flag_denials` is cleared. Spots set the pattern.

Summary codec: a row's highlights become ten; the two new ones follow `best_damage_window` in declaration order. There is no protocol version. Replay files recorded before this change carry the old summary layout: their end screen fails to decode and is skipped (`session/session_feed.cpp` catches decode errors).

### Public API sketch

`unbound/state/match_stats.hpp` (changed):

```cpp
/// \brief Which twin a FlagDenial is.
enum class FlagDenialKind : std::uint8_t {
    k_denial,         ///< the actor grabbed a flag an enemy would have grabbed or returned
    k_clutch_return,  ///< the actor returned its own flag before an enemy could grab it
};

/// \brief One denial or clutch return (src/unbound/server/flag_denials.hpp findFlagDenials): who
///   acted, which enemy it denied, on which flag, and how long before that enemy's predicted
///   touch.
struct FlagDenial {
    FlagDenialKind kind = FlagDenialKind::k_denial;
    std::uint64_t actor = 0;     ///< the grabber (k_denial) or returner (k_clutch_return)
    std::uint64_t denied = 0;    ///< the enemy predicted to touch first (any id, 0 included)
    std::size_t flag_index = 0;  ///< index into WorldState::flags
    std::uint8_t flag_team = 0;  ///< the flag's own team (spawn.team_id)
    /// A whole multiple of 10 ms in [0, 450 ms] (findFlagDenials's samples).
    NanosecondI64 margin = 0 * ns;
    [[nodiscard]] bool operator==(FlagDenial const&) const = default;
};

struct MatchStatsRow {
    // ... counts and the eight existing highlights unchanged, then:
    /// Smallest margin of a flag denial by this player (FlagDenialKind::k_denial): ns from its
    ///   grab to the denied enemy's predicted touch; other = the denied enemy.
    StatHighlight closest_flag_denial;
    /// Smallest margin of a clutch return by this player (k_clutch_return), read like
    ///   closest_flag_denial.
    StatHighlight closest_clutch_return;
    std::map<weapon::WeaponType, WeaponAccuracy> accuracy;
};

enum class AwardKind : std::uint8_t {
    k_fastest_grab, k_slowest_grab, k_quickest_conversion, k_longest_conversion, k_longest_pass,
    k_closest_flag_denial,    // new
    k_closest_clutch_return,  // new
    k_longest_midair_kill, k_longest_midair_hit, k_most_midairs, k_best_damage_window,
    k_best_accuracy, k_most_efficient, k_hardest_to_kill,
};
inline constexpr std::size_t k_award_kind_count = 14;
```

`src/unbound/server/flag_denials.hpp` (new):

```cpp
/// \brief How far ahead findFlagDenials predicts; its samples all lie before it.
inline constexpr NanosecondI64 k_flag_denial_window = 500'000'000 * ns;

/// \brief The step of findFlagDenials's coarse samples: t = 0, step, 2 step, ... while t <
///   k_flag_denial_window (0 to 450 ms). Ties between enemies are refined in k_physics_tick_ns.
inline constexpr NanosecondI64 k_flag_denial_step = 50'000'000 * ns;

/// \brief The prediction's horizontal touch radius: 1.5 x k_flag_grab_radius_mm, so an enemy
///   that steers a little at the end still counts. The vertical bound stays
///   k_flag_grab_half_height_mm.
inline constexpr MilliMeterF64 k_flag_denial_radius_mm = k_flag_grab_radius_mm * 1.5;

/// \brief The flag denials and clutch returns of one world step, one per qualifying FlagEvent of
///   `events.flags`, in event order.
/// \pre `after` is the step from `before` on `map` that produced `events` (flag indices agree);
///   flagLineClear's preconditions hold for every agent of `after` (valid suits, finite layer
///   heights).
/// \detail Per FlagEvent e:
///   1. Kind: e.kind k_grabbed -> k_denial; k_returned with e.origin != k_timer ->
///      k_clutch_return; every other event (captured, dropped, thrown, a timer return) gives none.
///   2. Flag: the lowest index i with flags[i].spawn.team_id == e.flag_team whose `after` state
///      matches (grabbed: k_carried with holder == e.agent; returned: k_home), else the lowest
///      index with that team; no such index, or i >= before.flags.size(), gives none.
///      F = before.flags[i], the flag as it was before the step.
///   3. Candidates: every agent a of `after.agents` with a.spawn.agent_id != e.agent,
///      isEnemy(match, e.agent, a.spawn.agent_id), a.live.vitals.armor > 0,
///      a.live.vitals.spawn_hold_remaining_ns == 0, !isOvercharged(a),
///      armCanHandleFlag(a.live.arm.item), and F.live.phase == k_flying or
///      flagHandleable(F, a.spawn.team_id). So in two-team CTF a stand grab never qualifies (the
///      defenders cannot touch their own flag at home), a dropped flag does, and in rabbit (team 0
///      flag, team 0 players) every other armed, live player is a candidate.
///   4. Touch at time t: the agent's feet at P(t) = a.live.body.position + a.live.body.velocity *
///      t, each axis rounded to the nearest whole mm; the flag's base at B(t) =
///      F.live.position + F.live.velocity * (dt + t), rounded the same way, with dt = after.tick -
///      before.tick, when F is k_flying, else B(t) = F.live.position. It touches when the
///      horizontal distance from P(t) to B(t) <= k_flag_denial_radius_mm, the vertical distance <=
///      k_flag_grab_half_height_mm (both inclusive), and flagLineClear(map, a with its
///      body.position set to P(t), B(t)). No catch grace.
///   5. Coarse margin c(a): the first t of 0, k_flag_denial_step, 2 k_flag_denial_step, ... (t <
///      k_flag_denial_window) at which a touches; a candidate without one drops out.
///   6. With m the smallest c among the candidates and T the candidates with c == m: one
///      candidate in T -> it is denied, margin m. Several and m == 0 -> the lowest agent id of T,
///      margin 0. Several and m > 0 -> each a in T gets f(a) = the first t of m - 40 ms, m - 30
///      ms, m - 20 ms, m - 10 ms (k_physics_tick_ns steps) at which a touches, else m; the
///      smallest f is denied with margin f, ties to the lowest agent id.
///   No candidate left: none. Pure; positions are read as mm and mm/s in double.
[[nodiscard]] std::vector<FlagDenial> findFlagDenials(GameMap const& map,
                                                      WorldState const& before,
                                                      WorldState const& after,
                                                      WorldStepEvents const& events,
                                                      MatchState const& match);
```

`src/unbound/rules/match_stats.hpp` (changed):

```cpp
struct StatsStepInputs {
    // ... unchanged members, then:
    /// \brief This step's flag denials (GameServer::flagDenials()).
    std::span<FlagDenial const> denials = {};
};
```

`foldMatchStatsStep` Doxygen gains, after 4d:

```
///   4e. Denials, per FlagDenial d of `in.denials` in order: k_denial -> d.actor's
///      closest_flag_denial, k_clutch_return -> d.actor's closest_clutch_return; value =
///      d.margin in ns, tick = current, other = d.denied; it replaces the highlight when unset or
///      strictly smaller (an equal margin keeps the earlier one). Applies in every mode the fold
///      runs in, with or without `in.roles`.
```

`foldMatchStatsRow` Doxygen: `closest_flag_denial` and `closest_clutch_return` join the "smaller" list.

`src/unbound/rules/awards.hpp` `pickAwards` Doxygen, changed parts:

```
///   Candidate kinds: for ModeKind::k_ctf: k_fastest_grab, k_slowest_grab,
///   k_quickest_conversion, k_longest_conversion, k_longest_pass, k_closest_flag_denial,
///   k_closest_clutch_return, k_longest_midair_kill, k_longest_midair_hit, k_most_midairs,
///   k_best_damage_window; for every other mode: k_closest_flag_denial, k_closest_clutch_return,
///   k_longest_midair_kill, k_longest_midair_hit, k_most_midairs, k_best_accuracy,
///   k_most_efficient, k_hardest_to_kill.
///   - highlight kinds add closest_flag_denial ns and closest_clutch_return ns; best = smallest
///     for both (with slowest_grab and quickest_conversion).
```

`src/unbound/ui/match_summary_layout.hpp`:

```
/// awardLabel: k_closest_flag_denial "Closest flag denial", k_closest_clutch_return
///   "Closest clutch return" (the list keeps AwardKind order).
/// awardValueText: both denial kinds "<value / 1'000'000> ms", integer division
///   (120'000'000 ns -> "120 ms", 0 -> "0 ms").
```

`src/unbound/net/messages.hpp` `encodeMatchSummary` Doxygen: "its ten highlights (fastest_grab, slowest_grab, quickest_conversion, longest_conversion, longest_pass, longest_midair_hit, longest_midair_kill, best_damage_window, closest_flag_denial, closest_clutch_return; ...)". The `\pre` and the decoder's rejection read `k_award_kind_count` as today.

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief The flag denials the most recent tick() found (findFlagDenials over the tick's world
///   step), the ones foldMatchStatsStep folded; empty on a tick outside the live phase, in roam,
///   or without a qualifying grab or return.
[[nodiscard]] std::vector<FlagDenial> const& flagDenials() const { return m_flag_denials; }
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/state/match_stats.hpp` | `//unbound/state:match_stats` | 378 |
| `src/unbound/net/messages.hpp` (doc only) | `//src/unbound/net:messages` | 191 |
| `src/unbound/rules/match_stats.hpp` | `//src/unbound/rules:match_stats` | 109 |
| `src/unbound/rules/awards.hpp` (doc only) | `//src/unbound/rules:awards` | 109 |
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 107 |
| `src/unbound/ui/match_summary_layout.hpp` (doc only) | `//src/unbound/ui:match_summary_layout` | 36 |
| `src/unbound/server/flag_denials.hpp` | new | 0 |

`unbound/state/match_stats.hpp` is the widest. Its edit is additive (an enum, a struct, two fields, two enum values, a count) and lands in step 1 alone with the switches it forces.

Size: 15 files (4 of them doc-only edits), 5 modules, about 85 coder turns. This is over the dozen-file guide on file count only. The award cannot reach the end screen without the state header, the codec and the labels, and every edit outside `server` and `rules` is a few lines.

### Derived data

- Snapshot version, kernel hash, replay format: unchanged (stats are server-only, no sim change).
- The k_match_summary datagram layout changes (two more highlights per row, two more award kinds). Replay files recorded before it show no end screen in playback (the decode error is caught). Accepted, no back-compat reader.
- No hold tables, layouts, baked maps or relation tests touched.

## Acceptance criteria

- `src/unbound/server/flag_denials.hpp` declares `k_flag_denial_window`, `k_flag_denial_step`, `k_flag_denial_radius_mm` and `findFlagDenials` with the Doxygen above; `k_flag_denial_radius_mm` is written as `k_flag_grab_radius_mm * 1.5`.
- `findFlagDenials` calls `flagLineClear` for every sample that passes the cylinder test, and evaluates 10 ms samples only for candidates tied on the smallest coarse margin (readable in the `.cpp`).
- `unbound/state/match_stats.hpp` declares `FlagDenialKind` and `FlagDenial`. `MatchStatsRow` has `closest_flag_denial` and `closest_clutch_return` after `best_damage_window`. `AwardKind` has the two kinds right after `k_longest_pass`. `k_award_kind_count == 14`.
- `foldMatchStatsStep` applies rule 4e to both tables; `foldMatchStatsRow` keeps the smaller of each new highlight.
- `pickAwards` offers both kinds in the CTF list and in the other-modes list, smallest wins, and returns awards in `AwardKind` order.
- `encodeMatchSummary`/`decodeMatchSummary` carry ten highlights per row; an award kind byte 13 decodes, 14 throws.
- `awardLabel` and `awardValueText` cover both kinds with the texts above.
- `GameServer::tick()` calls `findFlagDenials` once per tick inside the live, non-roam block, passes the result to the fold, and `flagDenials()` returns it; outside that block it is empty.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`findFlagDenials`: hand-built `before`/`after` worlds, events and a `MatchState`. Use the flat test map (`makeFlatMap`), and a map with a solid slab or deck between agent and flag for the line cases (as `physics/flag_line_test.cc` builds them). Place flags and agents on integer mm, velocities on integer mm/s.
- Kind classes: k_grabbed -> k_denial; k_returned with origin k_ground or k_air -> k_clutch_return; k_returned with origin k_timer, k_captured, k_dropped, k_thrown -> nothing, even with an enemy at the flag.
- Flag lookup: an event whose flag_team has no flag -> nothing. With two flags of one team, the one whose `after` state matches is used.
- Candidate classes (place one enemy so it would qualify, then change one condition):
  - A teammate -> nothing.
  - Armor 0, spawn hold > 0, overcharged, or arm item k_weapon, k_grapple or k_flag -> nothing.
  - A two-team CTF stand grab with the defender at the stand -> nothing (`flagHandleable` false); the same flag k_dropped -> denial.
  - A k_flying flag -> qualifies for either team.
  - Rabbit (actor and enemy both team 0, team 0 flag at home) -> denial.
- Clutch return: an actor on team 1 returns its own dropped flag while a team 2 enemy approaches -> k_clutch_return, with denied = that enemy.
- Horizontal boundary at t = 0 (stationary enemy, same height as the flag, flat map):
  - At exactly `k_flag_denial_radius_mm` -> margin 0.
  - 1 mm beyond -> nothing.
  - Between `k_flag_grab_radius_mm` and `k_flag_denial_radius_mm` -> margin 0.
- Vertical boundary at t = 0 (horizontal distance 0): dz = `k_flag_grab_half_height_mm` -> margin 0; 1 mm more -> nothing.
- Line of sight:
  - An enemy inside the enlarged cylinder but with a slab between it and the pole -> nothing.
  - The same placement without the slab -> margin 0.
  - An enemy blocked at its first touching coarse sample but clear at a later coarse sample -> the later sample is its margin.
- Window and coarse step: an enemy moving horizontally straight at a still flag at a whole m/s speed v.
  - Start distance = `k_flag_denial_radius_mm` + v x 450 ms - 1 mm -> margin 450 ms (`9 * k_flag_denial_step`).
  - Start distance + 2 mm -> nothing (its next sample would be 500 ms, at the window).
  - An enemy that crosses the radius between two coarse samples, with no other candidate, gets the later coarse sample (a multiple of `k_flag_denial_step`, not refined).
- Tie refinement: two enemies whose first touching coarse sample is the same m > 0.
  - The one at radius - 1 mm on the m - 40 ms sample wins over the one at radius - 1 mm only on the m - 10 ms sample; margin m - 40 ms.
  - Both reaching the radius only at m -> margin m, lower agent id.
  - Two enemies both touching at t = 0 -> lower agent id, margin 0.
  - Enemies with different coarse margins -> the smaller, unrefined.
- Moving flag: a k_flying flag moving toward a stationary enemy is reached through the flag's own velocity term (dt + t). The same flag k_dropped, with a stale non-zero velocity in `before`, is treated as still.
- Several events in one step -> one result per qualifying event, in event order.
- Precondition `after` not from `before`: undefined, not tested.

`foldMatchStatsStep` rule 4e:
- A k_denial sets the actor's `closest_flag_denial` (value = margin ns, tick = `after.tick`, other = denied) in both tables.
- A larger margin later does not replace it, a smaller one does, and an equal one keeps the first tick.
- k_clutch_return sets `closest_clutch_return` only.
- With `roles` null it still applies; empty `denials` changes nothing.

`foldMatchStatsRow`: smaller wins for both new highlights; an unset highlight never wins; on equal values `into`'s is kept.

`pickAwards`:
- CTF and a non-CTF mode each give both kinds when a row qualifies; smallest wins.
- Tie -> earlier moment tick, then lower agent id; no qualifying row -> no award of that kind.
- The result is in `AwardKind` order (both new kinds between `k_longest_pass` and `k_longest_midair_kill`).

`encodeMatchSummary`/`decodeMatchSummary`: round trip with both new highlights set on a row and both new award kinds present; award kind byte `k_award_kind_count - 1` decodes, `k_award_kind_count` throws.

`awardLabel`/`awardValueText`: the two labels; "0 ms" and "450 ms" for 0 and 450'000'000 ns.

Smoke, through `GameServer` as the app drives it, following `src/unbound/server/longest_pass_smoke_test.cc`:
- Setup: `makeFlatMap()` with one team 0 flag stand; rules `rulesFor(ModeKind::k_ffa)` with `flag_kill_holder != flag_kill_others` (flag scoring, so the MERC flag is seeded), warmup 0. Tick until live.
- Place agent B (`resetAgent`) stationary at a horizontal distance between `k_flag_grab_radius_mm` and `k_flag_denial_radius_mm` from the stand, then agent A on the stand.
- One tick later:
  - A holds the flag.
  - `flagDenials()` has one entry {k_denial, actor A, denied B, margin 0}.
  - A's match-table row has `closest_flag_denial` set with other = B.
  - `pickAwards(k_ffa, buildSummaryRows(...))` contains `k_closest_flag_denial` for A.
- A second run with B beyond `k_flag_denial_radius_mm` gives no denial.

Do not test: the 500 ms, 50 ms and 1.5 values as literals (use the constants); internal sampling helpers; summary screen pixels.

## Playtest steps

- P-MOD-89 Closest flag denial and clutch return in the end screen (listen host + one joiner, 1280x720, then again at 1920x1080).
  - (a) Rabbit: host with the `rabbit` server preset on `rabbit_hole`, `time_limit_s = 120`. The host stands about 2 m from the flag without touching it; the joiner runs in and grabs it.
    - Correct: at match end the summary lists "Closest flag denial: <joiner>  0 ms" (or a small value), and clicking it replays the grab.
    - Wrong: no line; the host credited; a value above 450 ms.
  - (b) Line of sight: the host waits directly under the flag's floor (cavern ceiling between them, or a deck on a structure map); the joiner grabs.
    - Correct: no denial is recorded for that grab.
  - (c) CTF on `ubd_stalactite` (two-flag), `time_limit_s = 180`: the joiner (team 2) grabs team 1's flag and drops it (dies or throws) near the host's base. The host (team 1) returns it while the joiner runs back at it within about half a second.
    - Correct: the summary lists "Closest clutch return: <host>  <n> ms".
    - Then make a return with the joiner several seconds out. Correct: no new clutch return is recorded (the line keeps the earlier value or is absent).
  - (d) Both resolutions, with every CTF award present (up to 11 lines):
    - Correct: the award list and the player rows both stay readable; the rows scroll rather than overlap the awards.
    - Wrong: award lines clipped off the window or covering the table.
  - Over-corrected: denials awarded for enemies clearly walking away or 5 m off.

## Sequencing

1. Data and forced switches:
   - `unbound/state/match_stats.hpp`: `FlagDenialKind`, `FlagDenial`, two fields, two enum values, count 14.
   - `src/unbound/net/messages.cpp`: `highlightsOf` to ten entries; `messages.hpp` doc.
   - `src/unbound/ui/match_summary_layout.cpp/.hpp`: labels and value text.
   - `src/unbound/rules/awards.cpp`: `highlightOf` cases for the two kinds (not yet in any kind list).
   - Builds green, no behaviour change.
2. `src/unbound/server/flag_denials.hpp/.cpp` and its `cc_library` `flag_denials` in `src/unbound/server/BUILD.bazel` (deps as in Design). Builds green, unused yet.
3. `src/unbound/rules/match_stats.hpp/.cpp`: `StatsStepInputs::denials` (defaulted, so the one existing caller still compiles), rule 4e, `foldMatchStatsRow`. `src/unbound/rules/awards.hpp/.cpp`: both kind lists, `smallestWins`.
4. `src/unbound/server/game_server.hpp/.cpp`: `m_flag_denials`, `flagDenials()`, the call before the fold, and the cleared state outside the block; BUILD dep on `:flag_denials`.

Steps 1-4 are sequential; 2 and 3 do not touch each other's files. `PLAN-flag-denial-feed.md` starts after this one lands.

## Open questions

None.

## Out of scope / follow-ups

- Part 2 `PLAN-flag-denial-feed.md`, part 3 `PLAN-flag-denial-replay.md`.
- Per-player denial counts in the summary table.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No measured premise: the rule is defined by this plan; frequency is P-MOD-89.)
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; size stated.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
