# PLAN-spot-callout-chat: spotting an enemy posts a team chat line

Status: ready
Pair: normal
Backlog source: docs/backlog/spotting-and-roles.md ("when spotting an enemy with the wrist laser (or by the marker turret) - auto generate team-chat message: "Spotted <Speed (if applies)> <Damage (if applies)> <Armor Type> <Role (if any)> <Where>" ... "Examples: "Spotted low Heavy On Flag North", "Spotted very fast full Light Capper South West"" ... "the spotting auto chat works also in non-role dependent modes (all but CTF), then without the role field.")
Concept sources: guidance/unbound - gametypes.csv row "routes" (high visibility, sight-blocking elements, "one is easily spotted"); guidance/unbound - gameplay.csv row "voicecommands (vgs)" (Tribes-style team communication).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 6 of the spotting-and-roles series. Needs PLAN-map-callouts (`calloutAt`) and PLAN-role-pick-server (`GameServer::agentRole`) merged. PLAN-role-scoring credits spot points from the spots this plan produces.

## Goal

Lasering an enemy (or having one's marker turret lock onto one) tells the team who and where, in one generated chat line from the spotter: speed, armor state, suit, role (CTF) and map area. It makes the existing spotting tools a communication tool, in the Tribes spirit of team calls.

## Scope

- In: the spot rule (`rules/spotting.hpp`: new marks, per-target team cooldown, per-spotter cooldown); the line text (`rules/spot_report.hpp` with the speed classes in `rules/speed_class.hpp`); the shared enemy predicate (`rules/enemy.hpp`); `GameServer` running the rule every tick in team modes and publishing the lines; `GameHost` and local play delivering them as team chat.
- Out: a dwell before a spot counts (the developer: couple it to information gain later, see Out of scope / follow-ups); spot points (PLAN-role-scoring); a sound or voice sample for the line; minimap pings; teamless modes (no team to tell: the developer's decision); authored callouts on maps.

## Current state

- `unbound/state/agent.hpp:61-67` `look.laser_mark`: the agent the wrist laser rests on this tick (any team, never itself; empty while the laser is not shown), written by stepWorld's marker pass, replicated. `unbound/state/deployable.hpp:92-94` `live.marked_agent`: the hostile agent a k_marker_turret's beam rests on this tick; `spawn.owner` (`:18`) the placing agent (0 = world-owned).
- `src/unbound/rules/match_stats.cpp:32-38` private `isEnemy(match, a, b)` (not self; different teams or both team 0, via `teamOf(MatchState const&, id)` in `rules/match.hpp:441`); `foldSpotting` (`:203-217`) records marks as spotters for the stats.
- `src/unbound/server/game_server.cpp:869-877` `tick()`: `stepWorld` into `next`, then `foldMatchStatsStep(... StatsStepInputs{m_world, next, events, m_match})` while live and not roam, then `m_world = next`; `m_match_summaries` is the per-tick output pattern (`game_server.hpp:774-792`, cleared each tick at `game_server.cpp:952`). `GameServer::chatVisibleTo` (`game_server.hpp:563`; a k_team line: the sender's team and spectators). `postChat` stores into the recent-chat ring (`game_server.cpp:382-390`).
- `src/unbound/server/game_host.cpp:340` `deliverChat(line)`: the local ego's queue when visible, every joiner `chatVisibleTo` admits, and the record feed (`game_host.hpp:696`). `GameHost` ticks the server at `game_host.cpp:1444`.
- `src/unbound/session/local_session.cpp:599-632`: two `server.tick` branches (predicted client and direct); chat reaches the overlay through `publishChatLine(line, nowNs(), &chat_ring, &session_view)` (e.g. `:643`).
- Suits: `suit::describe(type)` (`unbound/common/suit/suits.hpp:151`) gives `display_name` ("Light", "Medium", "Heavy") and `armor` (the maximum: 500 / 1500 / 3500). `PlayerState::live.vitals.armor` is the current armor (never regenerates, `agent.hpp:146`).
- Speed as the stats measure it: `llround(sqrt(vx^2 + vy^2 + vz^2))` mm/s over `live.body.velocity` (`rules/stats.cpp:52-59`). The HUD shows km/h (`render/hud_bar_values.cpp:30`).
- Package edges used: server -> rules, server -> world, rules -> state, rules -> game, session -> server (all in `scripts/dependency_rules.txt`).

## Design

Modules: rules (three new leaf targets, one edit), server, session (one block in `local_session.cpp`).

- `//src/unbound/rules:enemy` (`enemy.hpp/.cpp`, dep `:match`): the predicate moves here unchanged; `match_stats.cpp` uses it and loses its copy. `:match_stats` gains the dep.
- `//src/unbound/rules:speed_class` (`speed_class.hpp`, header-only, no deps): `SpeedClass` and `speedClassOf`. km/h from mm/s exactly in integers: v km/h = v_mm_s * 36 / 10000, so "above 100 km/h" is `v_mm_s * 36 > 1'000'000`. Thresholds from the backlog: below 20 still, 20..100 slow, above 100 fast, above 200 very fast, above 300 ludicrous. PLAN-role-scoring reuses it for the grab multiplier.
- `//src/unbound/rules:spot_report` (`spot_report.hpp/.cpp`, deps `:speed_class`, `//unbound/common:suit`, `//unbound/game:player_role`): the words and the line. Damage word from the backlog: armor above 90% of the suit's maximum "full", below 10% "very low", below 33% "low", else none; compared as `armor * 100 > 90 * max` etc. (integers).
- `//src/unbound/rules:spotting` (`spotting.hpp/.cpp`, deps `:enemy`, `:match`, `//unbound/state:world`, `//unbound/state:match`, `//unbound/state:agent`, `//unbound/state:deployable`, `//unbound/common:units`): the rule. Cooldowns: `k_spot_target_cooldown` 5 s (the developer: "5s cooldown for that enemy"), `k_spot_spotter_cooldown` 2 s (the accepted option: one line per spotter per 2 s).
- `GameServer`: private `SpotMemory m_spot_memory`, `std::vector<Spot> m_spots`, `std::vector<ChatLine> m_spot_lines`. In `tick()`, right after `stepWorld` and before the stats fold, both vectors are cleared and, when `modeRules().team_count > 0`, `foldSpots(m_spot_memory, next, m_match)` runs; each spot whose target is in `next.agents` becomes a line `ChatLine{spotter, ChatScope::k_team, spotLineText(facts)}` with facts from the target's `next` state (speed, armor, suit, `agentRole(target)`, `calloutAt(m_map, x_mm, y_mm)` of its position) and is kept in `m_spots`; a spot whose target is not in `next.agents` (killed and pruned in the same step) gives nothing. Spot lines do not enter the recent-chat ring (they are of the moment). `resetWorld` and `setModeRules` clear `m_spot_memory`.
- Delivery: `GameHost` after each `m_server.tick(...)`: `deliverChat(line)` for each `spotLines()` entry (so listen host, dedicated server, joiners and the record feed get them). Local play, after the tick block (either branch): `publishChatLine(line, nowNs(), &chat_ring, &session_view)` for each `server.spotLines()` entry that `server.chatVisibleTo(line, k_ego_agent_id)` admits.
- Longest line: "Spotted " 8 + "ludicrously fast " 17 + "very low " 9 + "Medium " 7 + "On Flag " 8 + a 32-byte callout = 81 bytes < `k_max_chat_text_bytes` 128.

### Public API sketch

```cpp
// src/unbound/rules/enemy.hpp  (target :enemy)

/// \brief Whether `b` is an enemy of `a` on `match`: not the same id, and teamOf(match, a) !=
///   teamOf(match, b) or both are team 0. Pure.
[[nodiscard]] bool isEnemy(MatchState const& match, std::uint64_t a, std::uint64_t b);
```

```cpp
// src/unbound/rules/speed_class.hpp  (target :speed_class, header-only)

/// \brief How fast a body moves, in the words of the spot line and the grab score.
enum class SpeedClass : std::uint8_t { k_still, k_slow, k_fast, k_very_fast, k_ludicrous };

/// \brief The class of a speed in mm/s, by km/h = speed_mm_s * 36 / 10000 compared exactly in
///   integers: k_ludicrous above 300 km/h (speed_mm_s * 36 > 3'000'000), k_very_fast above 200,
///   k_fast above 100, k_slow from 20 km/h (speed_mm_s * 36 >= 200'000) up to and including 100,
///   k_still below 20. In mm/s: k_slow from 5556, k_fast from 27778, k_very_fast from 55556,
///   k_ludicrous from 83334. Pure.
/// \pre speed_mm_s >= 0.
[[nodiscard]] constexpr SpeedClass speedClassOf(std::int64_t speed_mm_s);
```

```cpp
// src/unbound/rules/spot_report.hpp  (target :spot_report)

/// \brief What a spot line says about its target.
struct SpotFacts {
    std::int64_t speed_mm_s = 0;          ///< llround of the 3D velocity's length, mm/s
    std::int32_t armor = 0;               ///< current armor hitpoints
    suit::SuitType suit = suit::SuitType::k_light;
    std::optional<PlayerRole> role;       ///< set in a mode with roles only
    std::string_view where;               ///< the callout name (world/callout_area.hpp)
};

/// \brief The speed word: "" for k_still, "slow", "fast", "very fast", "ludicrously fast". Pure.
[[nodiscard]] std::string_view spotSpeedWord(SpeedClass speed);

/// \brief The damage word of `armor` out of `max_armor`: "full" when armor * 100 > 90 *
///   max_armor; else "very low" when armor * 100 < 10 * max_armor; else "low" when armor * 100 <
///   33 * max_armor; else "". So exactly 90% and exactly 33% say nothing, exactly 10% says "low".
///   Pure.
/// \pre max_armor > 0.
[[nodiscard]] std::string_view spotDamageWord(std::int32_t armor, std::int32_t max_armor);

/// \brief The spot line: "Spotted", then, each preceded by one space and only when non-empty:
///   spotSpeedWord(speedClassOf(facts.speed_mm_s)), spotDamageWord(facts.armor,
///   suit::describe(facts.suit).armor), suit::describe(facts.suit).display_name,
///   playerRoleName(*facts.role) when facts.role is set, facts.where. E.g. a heavy below 20 km/h
///   at 30% armor, role k_on_flag, in "North": "Spotted low Heavy On Flag North"; a light at
///   250 km/h at 95% armor, role k_capper, in "South West": "Spotted very fast full Light Capper
///   South West"; a medium at 150 km/h at 50% armor without a role in "Center": "Spotted fast
///   Medium Center". Pure.
/// \pre facts.suit < SuitType::k_count; facts.speed_mm_s >= 0.
[[nodiscard]] std::string spotLineText(SpotFacts const& facts);
```

```cpp
// src/unbound/rules/spotting.hpp  (target :spotting)

/// \brief A spot: `spotter` started marking enemy `target` and the cooldowns let it through.
struct Spot {
    std::uint64_t spotter = 0;
    std::uint64_t target = 0;
    [[nodiscard]] bool operator==(Spot const&) const = default;
};

/// \brief What foldSpots carries from tick to tick.
struct SpotMemory {
    /// By spotter: the enemies its wrist laser or its marker turrets rested on in the last step.
    std::map<std::uint64_t, std::set<std::uint64_t>> marks;
    /// By (spotter's team, target): the tick of the last spot of that target to that team.
    std::map<std::pair<std::uint8_t, std::uint64_t>, TickPoint> announced;
    /// By spotter: the tick of its last spot.
    std::map<std::uint64_t, TickPoint> said;
};

inline constexpr NanosecondI64 k_spot_target_cooldown = 5'000'000'000 * ns;
inline constexpr NanosecondI64 k_spot_spotter_cooldown = 2'000'000'000 * ns;

/// \brief The spots of one step, in ascending (spotter, target) order.
/// \detail now = after.tick. This step's marks of spotter s: `look.laser_mark` of the agent with
///   id s in `after.agents` when set and isEnemy(match, s, mark); and `live.marked_agent` of
///   every k_marker_turret deployable in `after.deployables` with spawn.owner == s != 0, when
///   set and isEnemy(match, s, marked). A pair (s, t) is new when t is not in memory.marks[s]
///   (the previous step's marks). For each new pair in ascending order: skipped when
///   memory.announced[(teamOf(match, s), t)] exists and now - it < k_spot_target_cooldown;
///   skipped when memory.said[s] exists and now - it < k_spot_spotter_cooldown; otherwise
///   Spot{s, t} is returned and both stamps become now (so a later pair of the same step sees
///   them). A mark held across steps is not new, so it spots once, however long it is held; a
///   skipped pair is not retried while held. Afterwards memory.marks holds exactly this step's
///   marks (a spotter without any is erased), and every stamp with now - stamp >=
///   k_spot_target_cooldown is erased. Deterministic (ordered containers only).
[[nodiscard]] std::vector<Spot> foldSpots(SpotMemory& memory, WorldState const& after,
                                          MatchState const& match);
```

```cpp
// src/unbound/server/game_server.hpp

/// \brief The spot lines the most recent tick() produced, in foldSpots order; empty on most
///   ticks and always in a mode without teams (modeRules().team_count == 0).
/// \detail Per tick, when team_count > 0: foldSpots(memory, the stepped world, match() as it was
///   before the tick's stepMatch); each Spot whose target is in the stepped world gives
///   ChatLine{spotter, ChatScope::k_team, spotLineText(facts)} with facts read from the
///   target's stepped state: speed llround of |velocity| in mm/s, vitals.armor,
///   spawn.suit_type, agentRole(target), and calloutAt(map(), position x, position y) (mm). A
///   Spot whose target left the world in that step gives no line. The lines never enter
///   recentChat(). resetWorld and setModeRules empty the spot memory.
[[nodiscard]] std::vector<ChatLine> const& spotLines() const { return m_spot_lines; }

/// \brief The spots behind spotLines() (same order, one per line): who spotted whom.
[[nodiscard]] std::vector<Spot> const& spots() const { return m_spots; }
```

`GameHost` class Doxygen gains: "After every GameServer::tick each spotLines() entry goes through deliverChat (the local ego when chatVisibleTo admits it, every admitted joiner, the record feed)." `runPhysicsThread`'s Doxygen (session/local_session.hpp) gains: "After each server tick, the spot lines chatVisibleTo the ego are published to the chat overlay."

### Blast radius

- `//src/unbound/server:game_server`: 82 dependents (two accessors, private members). `game_host.cpp`, `local_session.cpp`: source only. `//src/unbound/rules:match_stats`: `.cpp` only (+ a dep). New targets `:enemy`, `:speed_class`, `:spot_report`, `:spotting`: 0 dependents.
- Size: 12 files (`enemy.hpp/.cpp`, `speed_class.hpp`, `spot_report.hpp/.cpp`, `spotting.hpp/.cpp`, `rules/BUILD.bazel`, `match_stats.cpp`, `game_server.hpp/.cpp`, `game_host.hpp/.cpp`, `local_session.hpp/.cpp`, server BUILD); modules rules, server, session; about 80 coder turns.

### Derived data

- Replays: the record feed gains `k_chat_line` messages (an existing type); no format change.
- Wire, snapshot, kernel hash, maps: none.

## Acceptance criteria

1. `spotLineText` gives the backlog's two example lines from the facts in its Doxygen, and "Spotted fast Medium Center" for the third.
2. `speedClassOf` and `spotDamageWord` hold their boundaries exactly as documented.
3. `foldSpots` returns a spot when a laser or an owned marker turret starts resting on an enemy, none for a teammate, none while the same mark is held, none for the same target to the same team within 5 s (whoever spots it), none from the same spotter within 2 s, and the spots of one step in ascending (spotter, target) order.
4. In TDM and CTF a spot reaches the spotter's team (and spectators) as a chat line from the spotter, in local play, on a listen host and on a joiner; the spotted enemy never receives it; in roam and FFA no spot line exists.
5. The CTF line carries the target's role (k_flex reads "Flex"); the TDM line has no role word.
6. `match_stats.cpp` has no own enemy predicate (`grep -n 'bool isEnemy' src/unbound/rules/match_stats.cpp` is empty) and the stats fold behaves as before.
7. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- `isEnemy`: self; same numbered team; different teams; both team 0; spectator vs team 1 (different, so true).
- `speedClassOf`: 0; 5555 / 5556; 27777 / 27778; 55555 / 55556; 83333 / 83334; a very large value. Negative input violates the precondition: do not test.
- `spotSpeedWord`: each class.
- `spotDamageWord` with max 1000: 901 full, 900 none, 331 none, 330 none (exactly 33%), 329 low, 101 low, 100 low (exactly 10%), 99 very low, 0 very low; armor above max: full.
- `spotLineText`: the three Doxygen examples; each suit's display name; no speed and no damage word ("Spotted Medium Center"-type line); a role with every other word empty.
- `foldSpots` (hand-built `WorldState` and `MatchState`, two teams):
  - laser rising edge -> one spot; held next step -> none; released and re-marked after 5 s -> one; re-marked after 4.99 s (499 ticks at 10 ms) -> none, after 5.00 s -> one.
  - two teammates mark the same enemy in consecutive steps -> one spot (team cooldown).
  - one spotter marks two enemies in one step -> one spot (the lower target id), the other skipped and not retried while held; marking a third enemy 2 s later -> a spot.
  - a marker turret owned by s marking an enemy -> Spot{s, t}; turret with owner 0 -> none; laser and turret of the same spotter on the same target in one step -> one spot.
  - a teammate marked -> none; in a teamless match every other agent is an enemy (the rule itself does not check team_count).
  - memory: a spotter with no marks is erased from `marks`; stamps older than 5 s are erased.
- `GameServer::spotLines()` / `spots()`: a CTF fixture where agent A's laser lands on enemy B: one line from A, scope k_team, text built from B (its suit name and "Flex" present); TDM: no role word; roam/FFA: empty; the target pruned in the same step: no line.
- `GameHost`: a spot line reaches a joiner on the spotter's team and not one on the target's team (via `deliverChat`).
- Smoke (set up as `src/unbound/server/laser_spotting_smoke_test.cc` does): a CTF `GameServer` on a map without callouts, two agents on opposite teams, A placed facing B with the wrist laser held (laser warm-up elapsed); tick until A's `laser_mark` is B: exactly one spot line, from A, scope k_team, ending in the default callout name of B's position (`calloutAt`), and no further line in the next 5 s while held.
- Do not test: the exact cooldown constants beyond the boundary cases above, ordering inside `std::map`.

## Playtest steps

- P-MOD-72 Spot lines (`./play --host`, CTF preset, `bots 0`, a second client `./play --connect 127.0.0.1` on the other team, 3D, 1280x720): the client stands still, then skis fast past the host. The host holds the wrist laser (middle mouse) on the client. Correct: the host's chat shows "(team) <host>: Spotted full Medium Flex <area>"-style lines (a still, unhurt medium) with the right area (compare with the minimap: north is up), "slow/fast/very fast" matching the client's HUD km/h, "full" at spawn and "low" after a few hits; the client sees nothing; holding the laser on the client posts one line, letting go and re-marking within 5 s posts nothing, after 5 s posts again. The client picks CAPPER: the next line says "Capper". Place a marker turret facing the client's route: its lock posts the line from the host. Repeat in TDM: no role word. Wrong: lines on the target's screen, a line per tick, wrong area. Over-corrected: no line at all after a 5 s gap.

## Sequencing

1. `:enemy` (move the predicate; `match_stats.cpp` uses it). Builds.
2. `:speed_class`, `:spot_report`. Builds.
3. `:spotting`. Builds.
4. `GameServer`: members, `tick()` step, accessors, resets. Builds.
5. `GameHost` delivery; local play publishing. Builds.

Runs after PLAN-map-callouts and PLAN-role-pick-server. Steps 1-3 can run in parallel with PLAN-role-pick-funnel; step 5 touches `local_session.cpp`, which PLAN-role-scoreboard also edits (a different block): one after the other.

## Out of scope / follow-ups

- Dwell before a spot (the developer): couple the spot to the knowledge/information-gain rule (`game/knowledge.hpp`), which today is an edge, and add a dwell there; the spot rule then reads that rule instead of a raw mark. A backlog item for the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (km/h boundaries in mm/s; 81-byte longest line).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (the smoke places the agents; the laser's reach is today's).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (three modules, accepted by the developer).
- [x] Simulation invariants in GUIDELINES.md hold (the rule reads the stepped world; nothing in `stepWorld` changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
