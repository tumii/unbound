# PLAN-role-scoring: CTF scores by the chosen role

Status: ready
Pair: normal
Backlog source: docs/backlog/spotting-and-roles.md ("if a role is chosen, that is known on server, scoring is used regarding role (... except the ones taking the flex spot, which get's 30% of the all role-specific points for their actions)"; "this enables the spotting and role-dependent scoring that was prepared")
Concept sources: guidance/unbound - gameplay.csv rows "general,scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio", "game-mode dependent,... in objective-based ctf, e.g. dying means nothing.", "role dependent,in objective-based game modes scores might differ per role per task".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 7, the last of the spotting-and-roles series. Needs PLAN-role-pick-server (the role record) and PLAN-spot-callout-chat (`Spot`, `GameServer::spots()`, `rules/speed_class.hpp`) merged.

## Goal

A CTF player's score rewards what their chosen role is for: a capper's fast stand grabs, an offense player's kills at the enemy base, a defender's kills on enemy cappers, an on-flag player's kills at home; FLEX earns a share of everything. The points table is the developer's; the existing CTF weights (kill 10, capture 1000, return 100) stay for everyone.

## Scope

- In: the points table and share rule (`rules/role_points.hpp`); the stats fold crediting points per action with the actor's role at that tick (`foldMatchStatsStep`), plus the memory it needs (recent kills, last carry); the CTF score on the Tab board and in the map summary adding the points.
- Out: showing the points broken down anywhere (summary columns, HUD); awards by role; non-CTF modes (no roles, no extra points); tuning the table by playtest (it lives in one header); role-aware bots.

## Current state

- `src/unbound/world/score_rules.hpp`: `scoreWeightsFor(k_captures)` = kill 10, capture 1000, return 100 (damage 0); `scoreFor(kills, damage, captures, returns, w)`.
- `src/unbound/server/game_server.cpp:996-1006` `scoreboardScore`: teamless kill modes read `agent_kills`; every other mode `scoreFor` over the agent's `stats()` entry (session-long, folded every tick, `game_server.hpp:740-749`). `matchSummaries` (`game_server.cpp:1050-1062`) scores each row by `scoreFor` over the row's own `base`; CTF summaries are `k_map` (map table).
- `src/unbound/rules/match_stats.hpp` `foldMatchStatsStep` (steps 0-6, quoted in that header): 2c role damage (`damage_on_defense` when the target is near its own flag, `damage_on_offense` when near the source's team's flag), 3 spotting, 4a stand grabs (`last_grab_by_team`, `last_grab_of_team`, grab speed `llround |after velocity|` mm/s), 4b captures (capture assists = carriers of the run on the capturer's team other than the capturer), 5 deaths (assists = `lives[v].damagers` other than killer and victim; `kills_near_enemy_flag`, `kills_near_own_flag`, `kills_after_own_grab`/`kills_after_enemy_grab` within `k_grab_window` 5 s after a stand grab), 6 pruning. `isEnemy` (`rules/enemy.hpp` after PLAN-spot-callout-chat). `k_grab_window` = 5 s (`rules/match_stats.hpp:24`). Called from `GameServer::tick` (`game_server.cpp:874-876`) while live and not roam, as `StatsStepInputs{m_world, next, events, m_match}`; tests build `StatsStepInputs` the same way.
- `unbound/state/match_stats.hpp`: `MatchStatsRow`, `StatsMemory`, `MatchStatsTracker` (target `//unbound/state:match_stats`, 295 dependents). `foldMatchStatsRow` adds counts (`rules/match_stats.cpp:465`); `clearStatsLivesAndWindows` (`:498`) runs whenever a live phase begins.
- `unbound/state/flag.hpp:20` `FlagLive {phase, position, velocity, holder, ...}` (`holder` meaningful while `k_carried`); `FlagSpawn::team_id`.
- After the earlier plans: `GameServer::agentRole`, its private role map, `GameServer::spots()` (the tick's spots, computed before the stats fold), `rules/speed_class.hpp` `speedClassOf`.

## Design

Modules: state (data step), rules, server.

**The table** (the developer's, recorded as given; thousandths of a point, "milli", so every share is exact):

Base, every role including FLEX, CTF only:
- kill 10, capture 1000, return 100: unchanged, through `scoreFor`.
- capture assist 100; flag-carrier kill 100; flag-carrier assist 50 (a carrier is a victim that held an enemy flag within the last 5 s, `k_carrier_window`); spotting an enemy whose role is CAPPER 10; any other spot 1 (per spot `GameServer::spots()` lists, so the 5 s spot cooldown also limits the points).

Role rows (`RoleAction`), owner role and points per unit:
- CAPPER: stand grab 300 x grab speed multiplier (x1 up to 100 km/h, x2 above 100, x3 above 200, x4 above 300: `speedClassOf` of the grab speed); capture assist +100.
- OFFENSE: kill near an enemy flag 20; damage to an enemy near its own flag 1 per 100 hp (10 milli per hp); kill within 5 s before or after the own team's stand grab 50; kill of an enemy whose role is DEFENSE +10.
- DEFENSE: kill within 5 s before or after an enemy stand grab of the own flag 50; kill of an enemy CAPPER +100, assist on one +50; kill of an enemy OFFENSE +10.
- ON FLAG: kill near the own flag 20; damage to an enemy near the own flag 1 per 100 hp.

Shares (`roleSharePercent(holder, owner)`): own role 100; CAPPER <-> OFFENSE 60 both ways; DEFENSE <-> ON FLAG 60 both ways; FLEX 30 of every row; otherwise 0. Every row's milli value times 30 and times 60 is a multiple of 100, so `milli * units * share / 100` is exact.

**Accumulation**: `MatchStatsRow::extra_points_milli`, both tables, credited by the fold at the moment of the action with the actor's role at that tick (the developer: points already earned stay under the role held when earned). The fold gets the roles and spots through two new defaulted members of `StatsStepInputs` (`roles` a nullable pointer: null = no extra points, the non-CTF case and every existing test; `spots` an empty span by default), so existing aggregate initialisations keep compiling. Kill-before-grab needs a short memory of kills (`StatsMemory::recent_kills`, 5 s); carrier-within-5 s needs `StatsMemory::last_carry`. Both are cleared with the lives whenever a live phase begins.

**Score**: CTF (`modeHasRoles`) adds `extra_points_milli / 1000` (truncating; never negative): `scoreboardScore` adds the map table's row (`matchStats().map.rows[id]`), `matchSummaries` adds the row's own `stats.extra_points_milli`. Other modes unchanged.

### Public API sketch

```cpp
// unbound/state/match_stats.hpp  (data step)

struct MatchStatsRow {
    ...existing counts up to kills_after_enemy_grab...
    /// CTF points beyond scoreFor's kills, damage, captures and returns, in thousandths of a
    ///   point: the role points and the base extras (capture assists, carrier kills and assists,
    ///   spots). Credited by foldMatchStatsStep only while StatsStepInputs::roles is set.
    ///   Declared right after kills_after_enemy_grab, the last of the counts, so the summary
    ///   codec's "counts in declaration order" includes it.
    std::int64_t extra_points_milli = 0;
    ...existing highlights and accuracy...
};

/// \brief A kill foldMatchStatsStep remembers for k_grab_window, so a stand grab right after it
///   can still credit it.
struct KillRecord {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t killer = 0;
    std::uint8_t killer_team = 0;
    PlayerRole killer_role = PlayerRole::k_flex;  ///< the killer's role on the kill's tick
    bool credited_own_grab = false;    ///< k_kill_around_own_grab already credited
    bool credited_enemy_grab = false;  ///< k_kill_around_enemy_grab already credited
    [[nodiscard]] bool operator==(KillRecord const&) const = default;
};

struct StatsMemory {
    ...existing...
    std::map<std::uint64_t, TickPoint> last_carry;  ///< by agent: last tick it held an enemy flag
    std::deque<KillRecord> recent_kills;            ///< kills of the last k_grab_window, oldest first
};
```

`foldMatchStatsRow` gains "extra_points_milli adds"; `clearStatsLivesAndWindows` gains "and empties last_carry and recent_kills".

```cpp
// src/unbound/rules/role_points.hpp  (target :role_points, header-only;
//   deps //unbound/game:player_role, :speed_class)

/// \brief An action that earns role points, each owned by one role.
enum class RoleAction : std::uint8_t {
    k_stand_grab,              ///< CAPPER, per grab, times grabSpeedMultiplier
    k_capture_assist,          ///< CAPPER, per capture assist (on top of the base points)
    k_kill_near_enemy_flag,    ///< OFFENSE
    k_damage_near_enemy_flag,  ///< OFFENSE, per hitpoint
    k_kill_around_own_grab,    ///< OFFENSE
    k_kill_enemy_defense,      ///< OFFENSE
    k_kill_around_enemy_grab,  ///< DEFENSE
    k_kill_enemy_capper,       ///< DEFENSE
    k_assist_enemy_capper,     ///< DEFENSE
    k_kill_enemy_offense,      ///< DEFENSE
    k_kill_near_own_flag,      ///< ON FLAG
    k_damage_near_own_flag,    ///< ON FLAG, per hitpoint
    k_count
};

/// \brief One RoleAction's owner and its points per unit in thousandths of a point.
struct RoleActionRow {
    PlayerRole owner = PlayerRole::k_flex;
    std::int64_t milli_per_unit = 0;
};

/// \brief The role table by RoleAction (the developer's numbers): capper 300000, 100000;
///   offense 20000, 10, 50000, 10000; defense 50000, 100000, 50000, 10000; on flag 20000, 10.
inline constexpr std::array<RoleActionRow, static_cast<std::size_t>(RoleAction::k_count)>
    k_role_actions{{...}};

/// \brief An action every role earns in full, FLEX included.
enum class BaseAction : std::uint8_t {
    k_capture_assist, k_carrier_kill, k_carrier_assist, k_spot_capper, k_spot_other, k_count
};

/// \brief The base table by BaseAction, thousandths of a point: 100000, 100000, 50000, 10000,
///   1000.
inline constexpr std::array<std::int64_t, static_cast<std::size_t>(BaseAction::k_count)>
    k_base_actions{100'000, 100'000, 50'000, 10'000, 1'000};

/// \brief The percent of an `owner` row that a `holder` earns: 100 when holder == owner; 60 for
///   the pairs (k_capper, k_offense) and (k_defense, k_on_flag) in either order; 30 when holder
///   is k_flex; 0 otherwise. Pure.
/// \pre both < k_player_role_count.
[[nodiscard]] constexpr std::int64_t roleSharePercent(PlayerRole holder, PlayerRole owner);

/// \brief The stand-grab multiplier: 1 for k_still and k_slow, 2 for k_fast, 3 for
///   k_very_fast, 4 for k_ludicrous. Pure.
[[nodiscard]] constexpr std::int64_t grabSpeedMultiplier(SpeedClass speed);

/// \brief The thousandths of a point `units` of `action` earn a `holder`:
///   k_role_actions[action].milli_per_unit * units * roleSharePercent(holder, that row's owner)
///   / 100, exact for every row. Pure.
/// \pre action < k_count; units >= 0.
[[nodiscard]] constexpr std::int64_t rolePointsMilli(RoleAction action, std::int64_t units,
                                                     PlayerRole holder);
```

```cpp
// src/unbound/rules/match_stats.hpp

inline constexpr NanosecondI64 k_carrier_window = 5'000'000'000 * ns;

struct StatsStepInputs {
    WorldState const& before;
    WorldState const& after;
    WorldStepEvents const& events;
    MatchState const& match;
    /// \brief The chosen roles by agent (GameServer's record; a missing id is k_flex); null =
    ///   no extra points this step (every mode without roles).
    std::map<std::uint64_t, PlayerRole> const* roles = nullptr;
    /// \brief This step's spots (GameServer::spots()).
    std::span<Spot const> spots = {};
};
```

`foldMatchStatsStep` Doxygen additions ("role(x)" = `(*in.roles)[x]` or k_flex when missing; "credit(x, m)" = `extra_points_milli += m` on x's row of both tables; credits happen only while `in.roles` is set, the memory rules always apply):
- **0b. Carry**: for each flag i, when `in.before.flags[i]` is k_carried and its spawn.team_id != teamOf(match, holder), `last_carry[holder] = current`; the same for `in.after.flags[i]`.
- **2g. Damage points**, per DamageEvent passing 2's enemy test: target near its own team's flag -> credit(source, rolePointsMilli(k_damage_near_enemy_flag, amount, role(source))); target near the source's team's flag -> credit(source, rolePointsMilli(k_damage_near_own_flag, amount, role(source))) (both can apply, as in 2c).
- **3b. Spot points**, per Spot in `in.spots`: credit(spotter, k_base_actions[k_spot_capper] when role(target) == k_capper, else k_base_actions[k_spot_other]).
- **4a+. Stand grab points**, on a stand grab by g of a flag of team U != teamOf(g) = T: credit(g, rolePointsMilli(k_stand_grab, grabSpeedMultiplier(speedClassOf(grab speed)), role(g))). Then each `recent_kills` entry with current - tick <= k_grab_window: killer_team == T and not credited_own_grab -> credit(killer, rolePointsMilli(k_kill_around_own_grab, 1, killer_role)), credited_own_grab = true; killer_team == U and not credited_enemy_grab -> credit(killer, rolePointsMilli(k_kill_around_enemy_grab, 1, killer_role)), credited_enemy_grab = true.
- **4b+. Capture assist points**, per capture assist counted in 4b: credit(assister, k_base_actions[k_capture_assist] + rolePointsMilli(k_capture_assist, 1, role(assister))).
- **5c. Death points**, per DeathEvent with k an enemy of v (5b's test), "carrier" = last_carry[v] exists and current - it <= k_carrier_window, "assisters" = `lives[v].damagers` other than k and v:
  - carrier: credit(k, k_base_actions[k_carrier_kill]); each assister: credit(a, k_base_actions[k_carrier_assist]).
  - v near a flag of a team other than k's: credit(k, rolePointsMilli(k_kill_near_enemy_flag, 1, role(k))); v near k's team's flag: credit(k, rolePointsMilli(k_kill_near_own_flag, 1, role(k))).
  - role(v) == k_defense: credit(k, rolePointsMilli(k_kill_enemy_defense, 1, role(k))); role(v) == k_offense: credit(k, rolePointsMilli(k_kill_enemy_offense, 1, role(k))); role(v) == k_capper: credit(k, rolePointsMilli(k_kill_enemy_capper, 1, role(k))) and each assister credit(a, rolePointsMilli(k_assist_enemy_capper, 1, role(a))).
  - grab window after: `last_grab_by_team[k's team]` within k_grab_window -> credit(k, rolePointsMilli(k_kill_around_own_grab, 1, role(k))); `last_grab_of_team[k's team]` within it -> credit(k, rolePointsMilli(k_kill_around_enemy_grab, 1, role(k))).
  - the kill is appended to `recent_kills` with killer_role = role(k) and each credited_* flag set when the matching after-window credit applied.
- **6+. Pruning**: `recent_kills` entries with current - tick > k_grab_window and `last_carry` entries with current - tick > k_carrier_window are dropped.

A grab and a kill on the same tick: 4 runs before 5, so that kill is credited by 5c's after-window, never twice.

```cpp
// src/unbound/server/game_server.hpp
/// scoreboardScore \detail gains: "In a mode with roles (modeHasRoles) the value then adds
///   matchStats().map.rows[agent_id].extra_points_milli / 1000 (0 without a row)."
/// matchSummaries \detail gains: "In a mode with roles each row's score then adds
///   row.stats.extra_points_milli / 1000."
/// tick(): the stats fold receives roles = the role record when modeHasRoles(modeRules().kind)
///   (else null) and spots = spots().
```

### Blast radius

- `//unbound/state:match_stats`: 295 dependents; step 1 only, added fields and one new struct, no signature change. `//src/unbound/net:messages` (143): `countsOf` in the `.cpp` only, same step.
- `//src/unbound/rules:match_stats`: 84 dependents (two defaulted members, one constant). `//src/unbound/server:game_server`: 82 (Doxygen and `.cpp`). `:role_points`: new.
- Size: 8 files (`unbound/state/match_stats.hpp`, `net/messages.cpp`, `role_points.hpp`, `rules/match_stats.hpp/.cpp`, `rules/BUILD.bazel`, `game_server.hpp/.cpp`); modules state and net (one line each in step 1), rules, server; about 90 coder turns (the fold additions are the bulk).

### Derived data

- Wire: `encodeMatchSummary` writes every `MatchStatsRow` count in declaration order through `countsOf` (`net/messages.cpp:571`, a `std::array<std::int64_t*, 12>`) and promises `decode(encode(s)) == s` (`net/messages.hpp:630-645`). Step 1 adds `extra_points_milli` to `countsOf` (13 entries, in declaration order), so each summary row grows 8 bytes; the header's layout sentence stays true. No protocol version (`docs/STATUS.md:24`).
- Replays record `k_match_summary` verbatim: older recordings' summaries no longer decode (dev recordings are disposable; no `k_replay_format_version` bump for message changes).
- Snapshot, kernel hash, maps: none.

## Acceptance criteria

1. `roleSharePercent` gives 100 / 60 / 30 / 0 per the rule for all 25 (holder, owner) pairs; `rolePointsMilli` is exact for every row and share.
2. With `roles` null the fold's existing results are unchanged and `extra_points_milli` stays 0 (every existing match-stats test passes unchanged).
3. With roles set, each base and role rule credits the actor's row of both tables by the table's value times the share of the actor's role at that tick; an agent who changes role keeps the points it earned before.
4. A kill up to 5 s before a stand grab and a kill up to 5 s after it each earn the window row once; a kill 5.01 s before earns nothing.
5. A victim that dropped an enemy flag 5 s before dying still counts as a carrier; 5.01 s before, not.
6. In CTF the Tab score and the map summary score equal today's formula plus `extra_points_milli / 1000`; TDM scores are unchanged.
7. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

Write every expected value from `k_role_actions`, `k_base_actions` and `roleSharePercent`, never as literals (the table is the developer's to tune); the share percentages are the documented contract and may be literal.

- `roleSharePercent`: all 25 pairs (own 100; capper/offense and defense/on-flag 60 both ways; flex holder 30; flex owner never occurs in the table but returns 100 for a flex holder and 0 otherwise; e.g. offense holder of a defense row 0).
- `grabSpeedMultiplier`: each class. `rolePointsMilli`: one row per share class; units 0 gives 0; a damage row with an amount not a multiple of 100 stays exact.
- Fold, roles set (hand-built worlds as the existing `match_stats_test.cc` does), one case per rule:
  - damage near the enemy flag by an offense, a flex, a defense holder (full, 30%, 0); near own flag by on-flag and defense (full, 60%).
  - spot of a capper-role target vs any other target; spots ignored with roles null.
  - stand grab at each speed class (multiplier relation), by a capper and by an offense (60%).
  - kill-before-grab: kill at t, own-team stand grab at t + 5 s (credited), at t + 5.01 s (not); enemy-side variant for defense; the same kill credited at most once per row across two grabs; the killer's role at kill time used even after a role change.
  - kill-after-grab within and beyond 5 s; a kill on the grab's own tick credited once.
  - capture assist: base plus the capper row by role (capper full bonus, offense 60%, defense none, base for all).
  - carrier kill / assist: victim carrying at death; dropped 5 s before; dropped 5.01 s before (no credit); a teammate kill (no credit).
  - kills of defense-, offense- and capper-role enemies by offense / defense killers, the capper assist row.
  - kills near enemy flag and near own flag by the owning roles and by flex.
  - memory: `recent_kills` and `last_carry` pruned past their windows and emptied by `clearStatsLivesAndWindows`; `foldMatchStatsRow` adds `extra_points_milli`.
- `GameServer`: CTF `scoreboardScore` and summary score include the points (from a fixture where a defense-role agent kills a capper-role enemy); TDM unchanged.
- Smoke: a CTF `GameServer` with two teams, agent A sets k_defense, enemy B sets k_capper; tick to live; B is killed by A (damage through the server as the existing GameServer kill tests do); placed away from both flags, B carrying nothing and no stand grab in the last 5 s, so only the capper-kill row applies: A's `scoreboardScore` minus `scoreFor` over A's `stats()` entry with the CTF weights equals `rolePointsMilli(k_kill_enemy_capper, 1, k_defense) / 1000`.
- Do not test: the table's numbers as literals; internal ordering of credits within a step beyond what the Doxygen states.

## Playtest steps

- P-MOD-73 Role scoring (`./play --host`, CTF preset, `bots 0`, a second client on the other team, 3D, 1280x720): the host picks DEFENSE and the client CAPPER. The client grabs the host's flag at speed and dies to the host; the host's Tab score rises by more than a plain kill (carrier kill + capper kill), the client's by the stand grab. Swap: host OFFENSE, kill the client near the client's flag: a near-flag bonus. Host FLEX: the same kill gives a smaller bonus. Laser the client while it is CAPPER: +10 per posted spot line on the host. At map end the summary score matches the Tab score's direction. Wrong: no difference between roles, a FLEX player out-scoring the role holder for that role's action. Over-corrected: kills worth more than captures.

## Sequencing

1. State data: `extra_points_milli`, `KillRecord`, `StatsMemory::last_carry`, `recent_kills`; `countsOf` in `net/messages.cpp` gains the field; `foldMatchStatsRow` and `clearStatsLivesAndWindows` updated. Builds (295 dependents). An existing `messages_test.cc` case that counts a summary row's bytes counts 13 counts afterwards; the coder adjusts that arithmetic to keep the tree green.
2. `rules/role_points.hpp`. Builds.
3. `StatsStepInputs::roles`/`spots`, `k_carrier_window`, the fold additions 0b-6+. Builds (null roles = no change).
4. `GameServer::tick` passes roles and spots; `scoreboardScore` and `matchSummaries` add the points. Builds.

Runs after PLAN-spot-callout-chat and PLAN-role-pick-server; nothing else in the series runs beside it on `game_server.cpp`.

## Out of scope / follow-ups

- A points breakdown on the map summary (per-role columns or a tooltip).
- Role-coloured emissives on enemies (guidance/unbound - hud.csv "colors").
- Role tutorials (guidance/unbound - progression.csv "role tutorials").

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the developer's table, `k_grab_window`, the spot plan's speed classes), and every criterion and Design sentence was recomputed from those numbers (shares exact in milli).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (the fold reads stepped worlds; `stepWorld` unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
