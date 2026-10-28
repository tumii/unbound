# PLAN-match-stats: Server-recorded match and map stats, awards and the match summary message

Status: ready
Pair: normal
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 2 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen)
Concept sources: guidance/unbound - gameplay.csv rows ",general,scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio", ",game-mode dependent,""of course, in duelling, done damage and made kills matter, in objective-based ctf, e.g. dying means nothing.""", ",role dependent,in objective-based game modes scores might differ per role per task"; guidance/unbound - core features.csv row ",""...being a spectator """"e-sport"""""",implies good observer/replay support"; guidance/unbound - spectating.csv row ",general,""have tools available (hotkeys for players, places, flags; mini stats (see starcraft)) at launch!""". No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The server records, from the sim's event stream, the per-player stats the end-of-match screen needs (assists, flag work, role-zone kills, per-weapon accuracy, best moments with their tick) for the current match and for the current map, picks the awards, and sends one reliable summary to every client and into the replay when a match or map ends. This is the data layer for TARGET.md horizon item 3 ("player stats & scoreboard ... derived from sim events, never tallied in the hot path"); the screen itself is PLAN-match-summary-screen. Each best moment keeps its tick and the other agent, so a later replay or kill-cam jump can find the scene.

## Scope

- In:
  - `DamageEvent::projectile_id`: the round that delivered a hit (direct, its own blast, a shockwave part), 0 otherwise.
  - Datum `MatchStatsRow` / `MatchStatsTable` / `MatchStatsTracker` / `MatchSummary` / `Award` (`//unbound/state:match_stats`).
  - Pure fold `foldMatchStatsStep`, row merge `foldMatchStatsRow`, table resets (`//src/unbound/rules:match_stats`).
  - Pure `roleOf` and `pickAwards` (`//src/unbound/rules:awards`).
  - `stepMatch`: a continuous match that ends now announces `k_match_end` (today only round-based modes do); the banner reads "MATCH DRAW" for a `k_match_end` with winner team 0.
  - `GameServer`: one tracker; folds only live, non-roam steps; resets the match table when warmup goes live and both tables on `setModeRules`/`resetWorld`; folds rows on uid continuity like `m_stats`; builds `MatchSummary`s on `k_match_end`.
  - Wire `MessageType::k_match_summary` (reliable, to every joiner incl. id-less ones, recorded in both replay roles).
  - `SessionView::match_summary` / `map_summary` on every session main (local, listen host, joining client, replay).
- Out (non-goals and follow-ups):
  - Drawing anything of the summary (PLAN-match-summary-screen). No HUD, no ImGui window in this plan beyond the banner text.
  - Duel's map level (sets per map, map clock, `k_map_end`): PLAN-mode-scoring. In this plan a round-based `k_match_end` makes a `k_match` summary and never a `k_map` one.
  - Moving the live Tab scoreboard (`k_stats`, `GameServer::stats()`) onto the tracker; it stays on `PlayerStats` as today.
  - Melee accuracy; picture-in-picture replay; jumping to a highlight.
  - Pruning the tracker for departed players (same policy as ISSUE 26-09-21-13 for `m_stats`).

## Current state

- `unbound/state/stats.hpp`: `PlayerStats` (kills, deaths, damage dealt/taken, top speed, captures, returns, midairs), `StatsTable` (unordered_map by agent id). `src/unbound/rules/stats.hpp`: `foldStats`, `foldStepStats` (the counting rules; read its Doxygen, the new tracker reuses it for the base columns).
- `GameServer` (`src/unbound/server/game_server.hpp/.cpp`): `tick()` steps the world (`WorldState next = stepWorld(m_world, ...)`, then `m_world = std::move(next)`), folds `foldStepStats(m_stats, events, m_world.agents)`, then `stepMatch` and `applyEdits`. `m_stats` is session-long, cleared only in `resetWorld`; `setAgentUid` and `removeAgent` fold a departed same-uid row into the survivor with `foldStats`. `matchEvents()` returns the tick's announcements.
- `src/unbound/rules/match.hpp/.cpp`: `stepMatch`. `endContinuousMatch()` (live -> intermission for tdm/ctf on score limit, time limit or overtime verdict) emits no event; round-based `endRoundIfDecided` and `sliceWarsHandleCapture` emit `k_match_end` (subject = winner, winner_team).
- `unbound/game/match_event.hpp`: `MatchEventKind` up to `k_overtime = 13`; `k_flag_taken` carries the grabber's speed in `value`.
- `unbound/state/events.hpp`: `DamageEvent` has no round id; `ExplosionEvent`, `FireEvent`, `DespawnEvent` do (`projectile_id`). Emitters: `physics/projectile.cpp` (direct hits, ~line 951), `physics/explosion.cpp` `applyExplosionForce` (blast), `physics/world_step.cpp` (the blast loop already back-patches `midair` on the events `[first, size)` it added, ~line 615), `physics/shockwave.cpp` (part pushes).
- `FireEvent` is emitted once per spawned round (each shotgun pellet, each protector round with `weapon == k_protector`, each thrown grenade).
- Marker turret: `DeployableLive::marked_agent` (`unbound/state/deployable.hpp`), owner `DeployableSpawn::owner`. Wrist laser: `AgentLook::laser_mark` (`unbound/state/agent.hpp`), resolved in the sim and replicated by PLAN-laser-mark, which lands first.
- `unbound/game/knowledge.hpp`: `k_flag_stand_detection.full_range` = 100 m (a stand's full-information sphere).
- Wire: `src/unbound/net/messages.hpp` `MessageType` up to `k_voice_line = 43`; reliable sends `joiner.reliable.send(...)`; `GameHost::tick` sends match events only to joiners with an agent id; recorder feed `feedRecord`; `replay/stream_memory.hpp` `isRecordedMessage(role, type)`.
- Client view: `app/session_feed.hpp` `applyViewMessage`; `app/session_view.hpp` `SessionViewBuilder`; `shell/session_datums.hpp` `SessionView`; `render/session_types.hpp` holds the view tags (`MatchEventTag`, `PlayerScore`). Session mains in `app/session.cpp`: local (`server.matchEvents()` ~line 1854), listen host (`host.matchEvents()` ~2273), joining client (~2903), replay/spool (`SpoolPublisher`, `session_feed.hpp`).
- Banner: `render/visuals.hpp` `matchBannerFor` (`k_match_end` -> MATCH WON / MATCH LOST / MATCH OVER); `ui/event_log.hpp` ignores `k_match_end`.
- Issues touched, not closed: 26-09-23-03 (crash credit; assists below give damagers credit, the kill credit rule is unchanged), 26-10-26-05 (k_stats in one message; the summary is bounded instead, see Design), 26-09-21-13 (pruning). STATUS "Game modes, match flow" and "Netcode" describe the touched area.

## Design

### Modules and files

- `unbound/state/match_stats.hpp` (new target `//unbound/state:match_stats`; deps `:stats`, `//unbound/common:units`, `//unbound/common:weapon`, `//unbound/game:game_mode`): data only.
- `unbound/state/events.hpp`: `DamageEvent::projectile_id`.
- `src/unbound/rules/match_stats.hpp/.cpp` (new target `//src/unbound/rules:match_stats`; deps `:stats`, `:match`, `//unbound/state:match_stats`, `//unbound/state:events`, `//unbound/state:world`, `//unbound/state:agent`, `//unbound/state:flag`, `//unbound/state:deployable`, `//unbound/state:match`, `//unbound/game:knowledge`, `//unbound/game:flag`, `//unbound/common:weapon`, `//unbound/common:units`).
- `src/unbound/rules/awards.hpp/.cpp` (new target `//src/unbound/rules:awards`; deps `//unbound/state:match_stats`, `//unbound/game:game_mode`).
- `src/unbound/rules/match.cpp/.hpp`: continuous `k_match_end`.
- `src/unbound/server/game_server.hpp/.cpp` (+ BUILD dep on `//src/unbound/rules:match_stats`, `:awards`, `//unbound/state:match_stats`).
- `src/unbound/net/messages.hpp/.cpp`: `k_match_summary = 44`, `encodeMatchSummary` / `decodeMatchSummary`, `k_max_summary_rows`.
- `src/unbound/server/game_host.hpp/.cpp`: broadcast and record feed; `matchSummaries()` passthrough.
- `src/unbound/replay/stream_memory.cpp`: `k_match_summary` recorded in both roles (one-shot, not convergent).
- `src/unbound/render/session_types.hpp`: `MatchSummaryTag`; `src/unbound/shell/session_datums.hpp`: two `SessionView` fields; `src/unbound/app/session_view.hpp/.cpp`: `setMatchSummary`; `src/unbound/app/session_feed.hpp/.cpp`: `applyViewMessage` case; `src/unbound/app/session.cpp`: local and listen-host mains publish `matchSummaries()`.
- `src/unbound/render/visuals.hpp`: `MatchBannerKind::k_match_draw`.
- Dependency direction: every edge used exists in `scripts/dependency_rules.txt` (`rules -> state, game`, `server -> rules`, `net -> state`, `render:api -> state`, `replay -> net`). No new package edge.

### Where the fold runs and what it reads

`GameServer::tick()` calls `foldMatchStatsStep` after `stepWorld` and before `m_world = std::move(next)`, with `before = m_world`, `after = next`, the step's events and `m_match` as it was before this tick's `stepMatch`. It folds only when `m_match.phase == MatchPhase::k_live` and `m_match.rules.kind != ModeKind::k_roam` (warmup and intermission activity is never in a table; the last step of a live phase is, because the phase is read before `stepMatch`). Then, after `stepMatch`:

1. Warmup went live this tick (previous phase `k_warmup`, new phase `k_live`): `resetMatchStatsTable(tracker.match)` and `clearStatsMemoryWindows(tracker.memory)`.
2. For each `k_match_end` event of the tick, in order, one `MatchSummary` (kind `k_map` for a continuous mode, `k_match` for a round-based one; see `buildMatchSummary`). After a `k_map` summary, `resetMatchStatsTable(tracker.map)`.

`setModeRules` and `resetWorld` reset the whole tracker (`MatchStatsTracker{}`). `setAgentUid` and `removeAgent` fold the departed row into the survivor in both tables with `foldMatchStatsRow` exactly where they fold `m_stats`, and erase the departed row.

The base columns (kills, deaths, damage, top speed, captures, returns, midairs) are not re-implemented: each table holds a `StatsTable base` folded by the existing `foldStepStats` over the same events and `after.agents`.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_near_flag_radius` | `k_flag_stand_detection.full_range` (100 m) | engineering choice: the stand's own full-information sphere (`game/knowledge.hpp`) is what "close to the flag" means elsewhere in the game | `rules/match_stats.hpp` |
| `k_grab_window` | 5 s | backlog draft ("Kills within 5s of own-team Grab") | `rules/match_stats.hpp` |
| `k_damage_window` | 3 s | backlog draft ("DP3S (max damage done within 3 second)") | `rules/match_stats.hpp` |
| `k_accuracy_min_rounds` | 10 | engineering choice: one lucky shot must not win "best accuracy" | `rules/awards.hpp` |
| `k_max_summary_rows` | 64 | engineering choice: the worst-case 64-row summary (every eligible weapon, 32-byte names) encodes under `k_max_message_bytes` (~75 KB); see the test contract | `net/messages.hpp` |

### Decisions taken (do not revisit)

- "Enemy" of agent a: any other agent b with `teamOf(match, a) != teamOf(match, b)`, or both on team 0 (MERC). Self is never an enemy; a teammate never is.
- Assist: an enemy of the victim who dealt > 0 damage to it during its current life and is not the killer; a self-kill (killer == victim) still gives assists.
- Carrier: an agent who grabbed a flag of another team during its current life ("also counts if the enemy passed it off within this life").
- Spotting: marker-turret marks (`DeployableLive::marked_agent`, spotter = the turret's owner) and wrist-laser marks (`AgentLook::laser_mark` from PLAN-laser-mark, spotter = the lasering agent); credited once per (spotter, enemy life) when that enemy grabs a flag of the spotter's team.
- Role (pure, from three pairs, see `roleOf`): offense or defense by pairs won, `k_flex` on a tie. Computed for every mode; only CTF shows it (next plan).
- Accuracy counts fired and thrown rounds whose weapon's payload is `k_explosive`, `k_kinetic`, `k_impulse` or `k_shock`, except `k_protector` (turret rounds). Melee is not counted. A round is a hit once: its first damage event with amount > 0 on an enemy of its owner.
- Midair distance: 3D distance from the round's muzzle (its `FireEvent::position`) to the hit's `DamageEvent::position`, rounded to mm. No minimum distance; the "longest midair hit" award only shows when it beats the "longest midair kill" award.
- Conversion: credited to the capturer; time from the flag's stand grab to the capture.
- Most efficient = lowest damage dealt per kill; hardest to take down = highest damage taken per death (0 deaths counts as 1).

### Public API sketch

`unbound/state/events.hpp` (added to `DamageEvent`, last member):

```cpp
    /// \brief The round that delivered this hit: `ProjectileSpawn::id` of the impacting round for a
    ///   k_projectile hit, of the exploding round for a k_explosion hit from a round's blast, of
    ///   the shockwave part for a shockwave push; 0 for melee, environment, collision and a mine's
    ///   blast.
    std::uint64_t projectile_id = 0;
```

`unbound/state/match_stats.hpp`:

```cpp
/// \brief A best value a player reached and where: the value, the world tick it happened on and
///   the other agent involved (the victim of a hit or kill; 0 when none, e.g. a grab or a damage
///   window). `set` is false until the first value is recorded; an unset highlight's other fields
///   are zero.
struct StatHighlight {
    std::int64_t value = 0;
    TickPoint tick = tickFromNanos(0);
    std::uint64_t other_agent = 0;
    bool set = false;
    [[nodiscard]] bool operator==(StatHighlight const&) const = default;
};

/// \brief Rounds of one weapon a player fired and how many of them hit an enemy.
struct WeaponAccuracy {
    std::int64_t fired = 0;
    std::int64_t hit = 0;  ///< always <= fired
    [[nodiscard]] bool operator==(WeaponAccuracy const&) const = default;
};

/// \brief The per-player stats beyond PlayerStats, one row per agent id.
/// \detail Units: grab speeds mm/s, conversions ns, midair distances mm, damage hitpoints.
///   Every rule is foldMatchStatsStep's (src/unbound/rules/match_stats.hpp).
struct MatchStatsRow {
    std::int64_t assists = 0;
    std::int64_t grabs = 0;             ///< flags of another team taken from their stand
    std::int64_t capture_assists = 0;
    std::int64_t carrier_kills = 0;
    std::int64_t carrier_assists = 0;
    std::int64_t spotted_carriers = 0;
    std::int64_t damage_on_defense = 0;  ///< to enemies near their own team's flag
    std::int64_t damage_on_offense = 0;  ///< to enemies near this player's team's flag
    std::int64_t kills_near_enemy_flag = 0;
    std::int64_t kills_near_own_flag = 0;
    std::int64_t kills_after_own_grab = 0;
    std::int64_t kills_after_enemy_grab = 0;
    StatHighlight fastest_grab;
    StatHighlight slowest_grab;
    StatHighlight quickest_conversion;
    StatHighlight longest_conversion;
    StatHighlight longest_midair_hit;
    StatHighlight longest_midair_kill;
    StatHighlight best_damage_window;  ///< most damage dealt to enemies within k_damage_window
    std::map<weapon::WeaponType, WeaponAccuracy> accuracy;  ///< only weapons with fired > 0
    [[nodiscard]] bool operator==(MatchStatsRow const&) const = default;
};

/// \brief One stats table: the PlayerStats base columns (foldStepStats's rules) and the
///   MatchStatsRow columns, both keyed by agent id.
struct MatchStatsTable {
    StatsTable base;
    std::map<std::uint64_t, MatchStatsRow> rows;
};

/// \brief A round foldMatchStatsStep has seen fired and not yet seen leave the world.
struct RoundOrigin {
    std::uint64_t owner = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> muzzle;
    bool hit_counted = false;
};

/// \brief What foldMatchStatsStep remembers of one agent's current life.
struct LifeRecord {
    std::set<std::uint64_t> damagers;          ///< enemies that dealt > 0 damage this life
    std::set<std::uint64_t> carrier_damagers;  ///< enemies that did so while it carried a flag
    std::set<std::uint64_t> spotters;          ///< marker owners and wrist lasers that marked it this life
    std::set<std::uint64_t> spotters_credited; ///< spotters already credited for this life
    bool carried_flag = false;                 ///< grabbed a flag of another team this life
};

/// \brief One flag's current run since its last stand grab: the tick of that grab (unset when the
///   flag was not taken from its stand since it was last home) and every agent that grabbed it
///   since, in grab order, without repeats.
struct FlagRun {
    std::optional<TickPoint> stand_grab_tick;
    std::vector<std::uint64_t> carriers;
};

/// \brief One damage sample of an attacker's sliding window.
struct DamageSample {
    TickPoint tick = tickFromNanos(0);
    std::int64_t amount = 0;
};

/// \brief The cross-tick memory both tables read.
struct StatsMemory {
    std::map<std::uint64_t, RoundOrigin> rounds;  ///< by projectile id
    std::map<std::uint64_t, LifeRecord> lives;    ///< by agent id
    std::vector<FlagRun> flag_runs;               ///< by WorldState::flags index
    std::array<std::optional<TickPoint>, k_max_teams + 1> last_grab_by_team{};  ///< team grabbed an enemy stand
    std::array<std::optional<TickPoint>, k_max_teams + 1> last_grab_of_team{};  ///< team's stand was grabbed
    std::map<std::uint64_t, std::deque<DamageSample>> damage_windows;  ///< by attacker
};

/// \brief The server's stats: the memory, the current match's table and the current map's table.
/// \detail Server-only, never on WorldState, a snapshot or the wire (MatchSummary is its
///   projection). Default-constructed: everything empty.
struct MatchStatsTracker {
    StatsMemory memory;
    MatchStatsTable match;
    MatchStatsTable map;
};

/// \brief A player's role read from its role stats (rules/awards.hpp roleOf).
enum class PlayerRole : std::uint8_t { k_flex, k_offense, k_defense };

/// \brief Every award pickAwards can give, in display order.
enum class AwardKind : std::uint8_t {
    k_fastest_grab,
    k_slowest_grab,
    k_quickest_conversion,
    k_longest_conversion,
    k_longest_midair_kill,
    k_longest_midair_hit,
    k_most_midairs,
    k_best_damage_window,
    k_best_accuracy,
    k_most_efficient,
    k_hardest_to_kill,
};
/// \brief Number of AwardKind values (the wire decoder rejects bytes at or past it).
inline constexpr std::size_t k_award_kind_count = 11;

/// \brief One award: who won it, its value (units per AwardKind in pickAwards) and, for an award
///   read from a StatHighlight, that highlight's tick and other agent (`moment.set` true);
///   `moment` is unset for a count or ratio award.
struct Award {
    AwardKind kind = AwardKind::k_most_midairs;
    std::uint64_t agent_id = 0;
    std::int64_t value = 0;
    StatHighlight moment;
    [[nodiscard]] bool operator==(Award const&) const = default;
};

/// \brief Whether a summary closes a match (a duel set) or a map (a CTF/TDM match, or a duel's
///   last set).
enum class MatchSummaryKind : std::uint8_t { k_match, k_map };

/// \brief One player's row of a summary.
struct SummaryRow {
    std::uint64_t agent_id = 0;
    std::string name;  ///< GameServer::nameOf, at most k_max_player_name_bytes on the wire
    std::uint8_t team_id = 0;
    bool present = true;
    PlayerStats base;
    MatchStatsRow stats;
    PlayerRole role = PlayerRole::k_flex;
    [[nodiscard]] bool operator==(SummaryRow const&) const = default;
};

/// \brief What a client is told when a match or map ends.
struct MatchSummary {
    MatchSummaryKind kind = MatchSummaryKind::k_match;
    ModeKind mode = ModeKind::k_roam;
    std::uint32_t round_index = 0;
    TickPoint tick = tickFromNanos(0);  ///< the world tick the summary was built at
    std::uint64_t winner_agent = 0;     ///< the k_match_end subject (0 = none)
    std::uint8_t winner_team = 0;       ///< the k_match_end winner_team (0 = draw or none)
    std::array<std::int64_t, k_max_teams + 1> team_scores{};
    std::vector<SummaryRow> rows;
    std::vector<Award> awards;  ///< empty for k_match
    [[nodiscard]] bool operator==(MatchSummary const&) const = default;
};
```

`src/unbound/rules/match_stats.hpp`:

```cpp
inline constexpr MilliMeterF64 k_near_flag_radius = k_flag_stand_detection.full_range;
inline constexpr NanosecondI64 k_grab_window = 5'000'000'000 * ns;
inline constexpr NanosecondI64 k_damage_window = 3'000'000'000 * ns;

/// \brief Whether `weapon`'s fired or thrown rounds count for accuracy: payload k_explosive,
///   k_kinetic, k_impulse or k_shock, and not k_protector. Pure.
[[nodiscard]] bool countsForAccuracy(weapon::WeaponType weapon);

/// \brief What one fold reads: the world before and after the step, the step's events, and the
///   match as it was before this tick's stepMatch (for teamOf).
struct StatsStepInputs {
    WorldState const& before;
    WorldState const& after;
    WorldStepEvents const& events;
    MatchState const& match;
};

/// \brief Folds one world step into `tracker`: both tables and the memory, in place.
/// \pre `in.after` was produced by stepWorld from `in.before` with `in.events`; called once per
///   step, in tick order.
/// \detail Every rule below updates BOTH tables (`tracker.match` and `tracker.map`) the same way;
///   a row is created the first time a rule names its id. "Enemy" is defined on `in.match`
///   (`teamOf`): different team ids, or both team 0; never self. Positions are read from
///   `in.before` (falling back to `in.after` for an agent absent from `before`; an agent in
///   neither is skipped by positional rules). "Near flag F" = 3D distance from a position to
///   `F.live.position` <= k_near_flag_radius; a team's own flag is a flag with
///   `spawn.team_id == team`. The current tick is `in.after.tick`. In this order:
///   0. `foldStepStats(table.base, in.events, in.after.agents)` for each table.
///   1. Fires: each FireEvent adds `rounds[projectile_id] = {owner, weapon, position, false}`;
///      when countsForAccuracy(weapon), the owner's `accuracy[weapon].fired += 1`.
///   2. Damage, per DamageEvent with amount > 0, source != target and the target an enemy of the
///      source (others skip 2a-2e):
///      a. `lives[target].damagers` gains the source; also `carrier_damagers` when
///         `lives[target].carried_flag` as it stood before this fold (a grab in step 4 of this
///         tick counts from the next tick on).
///      b. Accuracy: projectile_id != 0, the round is in `rounds`, not yet `hit_counted`, and
///         countsForAccuracy(its weapon): its owner's `accuracy[weapon].hit += 1`, hit_counted.
///      c. Role damage: target near its own team's flag -> source's damage_on_defense += amount;
///         target near the source's team's flag -> source's damage_on_offense += amount (both can
///         apply).
///      d. Midair hit: `midair` set and the round known: distance = llround(|position - muzzle|)
///         mm; it replaces the source's longest_midair_hit when unset or larger (tick, other =
///         target).
///      e. The amount joins `damage_windows[source]` at the current tick.
///   2f. Damage windows: for every attacker with a sample this tick, samples with
///      `tick <= current - k_damage_window` are dropped and the remaining sum replaces that
///      attacker's best_damage_window when unset or larger (tick = current, other = 0).
///   3. Spotting: each deployable of `in.after` with `marked_agent` set adds its owner to
///      `lives[marked].spotters`, and each agent of `in.after` with `look.laser_mark` set adds
///      itself to `lives[mark].spotters`, when the spotter is an enemy of the marked agent.
///   4. Flags, per FlagEvent in order. The event's flag is the lowest index i with
///      `spawn.team_id == flag_team` whose state matches (grabbed: `after` holder == agent;
///      captured/dropped/thrown: `before` holder == agent; returned: `after` k_home), else the
///      lowest index with that team; no such flag skips the event.
///      a. k_grabbed by agent g of a flag of another team: `lives[g].carried_flag = true`; the
///         run's carriers gain g (no repeat). If `before` had the flag k_home (a stand grab): the
///         run restarts (stand_grab_tick = current, carriers = {g}); g's grabs += 1; speed =
///         llround |g's after velocity| mm/s replaces fastest_grab when unset or larger and
///         slowest_grab when unset or smaller (tick, other 0); last_grab_by_team[team of g] and
///         last_grab_of_team[flag_team] = current. Spotting: every spotter in
///         `lives[g].spotters` whose team == flag_team and not in spotters_credited gets
///         spotted_carriers += 1 and is credited. A grab of a flag of g's own team (a return by
///         touch reports k_returned, not this) changes nothing.
///      b. k_captured by agent c: with stand_grab_tick set, conversion = current -
///         stand_grab_tick (ns) replaces c's quickest_conversion when unset or smaller and
///         longest_conversion when unset or larger (tick, other 0); every carrier of the run
///         other than c whose team equals c's gets capture_assists += 1. The run is cleared.
///      c. k_returned: the run is cleared. k_dropped / k_thrown: nothing.
///   5. Deaths, per DeathEvent (victim v, killer k):
///      a. Every agent in `lives[v].damagers` other than k and v: assists += 1. When
///         `lives[v].carried_flag`: every agent in `carrier_damagers` other than k and v:
///         carrier_assists += 1.
///      b. k an enemy of v (so never a self-kill): carried_flag -> k's carrier_kills += 1; v near a
///         flag of a team other than k's -> kills_near_enemy_flag += 1; v near k's team's flag ->
///         kills_near_own_flag += 1; last_grab_by_team[k's team] within k_grab_window
///         (current - it <= k_grab_window) -> kills_after_own_grab += 1; last_grab_of_team[k's
///         team] within it -> kills_after_enemy_grab += 1; `midair` set: the attributed
///         DamageEvent (the last of the tick on v with amount > 0) with a known round gives
///         distance = llround(|its position - muzzle|) mm, which replaces k's longest_midair_kill
///         when unset or larger (tick, other = v).
///   6. Memory pruning: `rounds` entries whose id is not in `in.after.projectiles`; `lives`
///      entries whose agent is not in `in.after.agents` (a death or a removed body ends the
///      life); `flag_runs` resized to `in.after.flags.size()`; empty damage windows.
///   Deterministic (ordered containers only).
void foldMatchStatsStep(MatchStatsTracker& tracker, StatsStepInputs const& in);

/// \brief Adds `from` into `into`: every count adds; each StatHighlight keeps the better one
///   (larger for fastest_grab, longest_conversion, longest_midair_hit, longest_midair_kill,
///   best_damage_window; smaller for slowest_grab, quickest_conversion; an unset one never wins;
///   equal values keep `into`'s); accuracy adds per weapon. Pure.
void foldMatchStatsRow(MatchStatsRow& into, MatchStatsRow const& from);

/// \brief Empties `table` (base and rows).
void resetMatchStatsTable(MatchStatsTable& table);

/// \brief Empties every damage window and the grab ticks (`last_grab_by_team`,
///   `last_grab_of_team`); rounds, lives and flag runs are kept.
void clearStatsMemoryWindows(StatsMemory& memory);
```

`src/unbound/rules/awards.hpp`:

```cpp
inline constexpr std::int64_t k_accuracy_min_rounds = 10;

/// \brief The role a row reads as, from three pairs: (damage_on_defense, damage_on_offense),
///   (kills_near_enemy_flag, kills_near_own_flag), (kills_after_own_grab,
///   kills_after_enemy_grab). The first of a pair larger -> an offense pair, the second larger
///   -> a defense pair, equal -> neither. More offense pairs -> k_offense, more defense pairs ->
///   k_defense, else k_flex. Pure.
[[nodiscard]] PlayerRole roleOf(MatchStatsRow const& row);

/// \brief The awards of a map summary for `mode`, from `rows`, in AwardKind order.
/// \pre Every row's base and stats are from the same table.
/// \detail Candidate kinds: for ModeKind::k_ctf: k_fastest_grab, k_slowest_grab,
///   k_quickest_conversion, k_longest_conversion, k_longest_midair_kill, k_longest_midair_hit,
///   k_most_midairs, k_best_damage_window; for every other mode: k_best_accuracy,
///   k_longest_midair_kill, k_longest_midair_hit, k_most_midairs, k_most_efficient,
///   k_hardest_to_kill. Per kind, among the rows that qualify, the best wins; ties go to the
///   earlier `moment.tick` (highlight kinds), then the lower agent id. A kind no row qualifies for
///   gives no award. Per kind (value; qualifies; best):
///   - highlight kinds (fastest_grab mm/s, slowest_grab mm/s, quickest_conversion ns,
///     longest_conversion ns, longest_midair_kill mm, longest_midair_hit mm, best_damage_window
///     hitpoints): the highlight's value with `moment` = the highlight; qualifies when set; best =
///     largest, except slowest_grab and quickest_conversion = smallest.
///   - k_longest_midair_hit is dropped afterwards unless its value is larger than the
///     k_longest_midair_kill award's value (or there is no such award).
///   - k_most_midairs: base.midairs; qualifies when > 0; largest.
///   - k_best_accuracy: per mille, sum(hit) * 1000 / sum(fired) over `stats.accuracy`, integer
///     division; qualifies when sum(fired) >= k_accuracy_min_rounds; largest.
///   - k_most_efficient: base.damage_dealt / base.kills, integer division; qualifies when
///     base.kills > 0; smallest.
///   - k_hardest_to_kill: base.damage_taken / max(base.deaths, 1), integer division; qualifies
///     when base.damage_taken > 0; largest.
///   `moment` is unset for the last four. Pure.
[[nodiscard]] std::vector<Award> pickAwards(ModeKind mode, std::span<SummaryRow const> rows);
```

`src/unbound/rules/match.hpp` (stepMatch's `\detail`, "live, continuous" bullet, appended):

```cpp
///      Ending a continuous match (score limit, time limit with a k_none verdict, a sudden death
///      that is decided or spent into k_none) also announces k_match_end: subject 0, winner_team
///      = the one team in [1, team_count] with the highest team score (team 0 for a teamless
///      mode's FFA bucket when team_count == 0), 0 when the highest score is shared, round index
///      = the index after the increment.
```

`unbound/game/match_event.hpp` (the `k_match_end` line of `MatchEventData`'s `\detail`): "k_match_end subject = the match winner (0 for a continuous match), winner_team its team (0 = draw)".

`src/unbound/render/visuals.hpp`: `MatchBannerKind::k_match_draw`; `matchBannerFor`: `k_match_end` with `winner_team == 0` and `subject_agent == 0` -> `{k_match_draw, k_banner_neutral_color, "MATCH DRAW"}`, before the existing won/lost/over rules (a round-based match with a subject keeps them).

`src/unbound/server/game_server.hpp`:

```cpp
    /// \brief The stats this server recorded (rules/match_stats.hpp): the match table since warmup
    ///   last went live, the map table since setModeRules/resetWorld or the last k_map summary.
    /// \detail tick() folds a step only when the match was in k_live before the step and the mode
    ///   is not k_roam. setAgentUid / removeAgent fold a departed same-uid row into the survivor
    ///   in both tables (foldMatchStatsRow, and foldStats for `base`) exactly when they fold
    ///   stats(), and erase the departed row.
    [[nodiscard]] MatchStatsTracker const& matchStats() const;

    /// \brief The summaries the most recent tick() produced, in event order; empty on most ticks.
    /// \detail One per k_match_end of the tick: kind k_map for a continuous mode, k_match for a
    ///   round-based one; mode = modeRules().kind; round_index, winner_agent (subject) and
    ///   winner_team from the event; team_scores = teamScores() after the tick's stepMatch; tick =
    ///   state().tick; rows = buildSummaryRows of the kind's table (match table for k_match, map
    ///   table for k_map); awards = pickAwards(mode, rows) for k_map, empty for k_match. After a
    ///   k_map summary the map table is emptied.
    [[nodiscard]] std::vector<MatchSummary> const& matchSummaries() const;
```

`src/unbound/rules/match_stats.hpp` (also):

```cpp
/// \brief Who a summary row is: name, team and presence (GameServer::nameOf, teamOf, isPresent).
struct RowIdentity {
    std::string name;
    std::uint8_t team_id = 0;
    bool present = true;
};

/// \brief A table as summary rows: one per agent id that has a base or a stats row, `base` and
///   `stats` from the table (default when only one exists), role = roleOf(stats), name, team and
///   presence from `identities` (an id missing there reads as RowIdentity{}); ordered present
///   rows first, then by agent id ascending; at most `max_rows` rows (the rest dropped from the
///   end). Pure.
[[nodiscard]] std::vector<SummaryRow> buildSummaryRows(
    MatchStatsTable const& table, std::size_t max_rows,
    std::map<std::uint64_t, RowIdentity> const& identities);
```

`src/unbound/net/messages.hpp`:

```cpp
    k_match_summary = 44,  ///< server -> clients: one MatchSummary (reliable)

/// \brief The most rows a k_match_summary carries (GameServer builds at most this many).
inline constexpr std::size_t k_max_summary_rows = 64;

/// \brief A k_match_summary datagram: the type byte, then every MatchSummary field in declaration
///   order (u8 kind, u8 mode, u32 round_index, i64 tick ns, u64 winner_agent, u8 winner_team,
///   k_max_teams + 1 x i64 team_scores, u8 row count, rows, u8 award count, awards), all
///   little-endian. A row: u64 agent_id, u8 name length + bytes, u8 team_id, u8 present, the
///   PlayerStats fields in declaration order (i64, top_speed i32), the MatchStatsRow counts in
///   declaration order (i64 each), its seven highlights (u8 set, i64 value, i64 tick ns, u64
///   other_agent), u8 accuracy entry count then per entry (u8 weapon, i64 fired, i64 hit) in
///   weapon order, u8 role. An award: u8 kind, u64 agent_id, i64 value, one highlight.
/// \pre `summary.rows.size() <= k_max_summary_rows`, every name <= k_max_player_name_bytes,
///   awards.size() <= k_award_kind_count.
std::vector<std::byte> encodeMatchSummary(MatchSummary const& summary);

/// \brief The MatchSummary encodeMatchSummary wrote (decode(encode(s)) == s).
/// \detail Throws std::runtime_error on a datagram of another type, a truncated one ("net
///   message: truncated match summary"), a kind byte >= 2, a mode byte >= k_all_mode_kinds.size(),
///   a row count > k_max_summary_rows, a weapon byte >= weapon::WeaponType::k_count, a role byte
///   >= 3, an award kind >= k_award_kind_count, or hit > fired ("net message: bad match
///   summary").
MatchSummary decodeMatchSummary(std::vector<std::byte> const& datagram);
```

`src/unbound/server/game_host.hpp`:

```cpp
    /// \brief GameServer::matchSummaries() of the most recent tick(). Each is also encoded once,
    ///   fed to the record feed and sent on the reliable stream of EVERY joiner, with or without
    ///   an agent id (a bodiless spectator gets it too), in the same tick.
    [[nodiscard]] std::vector<MatchSummary> const& matchSummaries() const;
```

`src/unbound/replay/stream_memory.hpp`: `isRecordedMessage` lists `k_match_summary` for both roles (one-shot; `isConvergentMessage` stays false for it).

`src/unbound/render/session_types.hpp`:

```cpp
/// \brief A received match summary and when it arrived (now-ns of the publishing thread).
struct MatchSummaryTag {
    MatchSummary summary;
    std::int64_t received_at_ns = 0;
};
```

`src/unbound/shell/session_datums.hpp` (`SessionView`):

```cpp
    /// The latest k_match summary and the latest k_map summary this session received or produced;
    /// null until the first of that kind. Kept across rounds and matches; cleared on a map change
    /// or reconnect (the same moments `resetRounds` runs).
    std::shared_ptr<MatchSummaryTag const> match_summary;
    std::shared_ptr<MatchSummaryTag const> map_summary;
```

`src/unbound/app/session_view.hpp`:

```cpp
    /// \brief Replaces `SessionView::match_summary` (kind k_match) or `map_summary` (kind k_map)
    ///   with a fresh shared_ptr over {summary, received_at_ns}.
    void setMatchSummary(MatchSummary summary, std::int64_t received_at_ns);
    /// \brief Sets both summary fields to null.
    void clearMatchSummaries();
```

`src/unbound/app/session_feed.hpp` `applyViewMessage` `\detail` gains: "k_match_summary -> setMatchSummary(decoded, stamp_ns)". The local and listen-host mains call `setMatchSummary(summary, nowNs())` for each of `matchSummaries()` after their tick, next to their `matchEvents()` loop; the joining client reaches it through `applyViewMessage`; the replay path through `SpoolPublisher`'s one-shot replay (summaries inside the one-shot window are re-applied like chat lines).

## Acceptance criteria

1. Every direct-hit DamageEvent carries the impacting round's id, every round-blast DamageEvent the exploding round's id, every shockwave push the part's id; melee, environment, collision and mine-blast events carry 0. `k_kernel_identity_hash` and `k_snapshot_format_version` are unchanged.
2. `foldMatchStatsStep` implements every rule of its `\detail`; folding the same inputs twice from equal trackers gives equal trackers.
3. Per-weapon accuracy counts only eligible weapons, at most one hit per round, never more hits than rounds, for a shotgun per pellet.
4. Assists, carrier kills and carrier assists follow the victim's current life only: damage dealt before the victim's previous death never counts.
5. Grabs, grab speeds, conversions and capture assists hold for a flag grabbed from its stand, dropped, re-grabbed by a teammate and captured; a grab of a dropped flag is not a grab and starts no conversion.
6. Kills and damage near a flag use the flag's current position (stand, carrier, dropped spot).
7. A continuous match (ctf, tdm, arena, control, roughball) that ends announces exactly one `k_match_end` with the winner rule above, for score limit, time limit and overtime endings; round-based and slice-wars announcements are unchanged.
8. The banner shows "MATCH DRAW" for a draw `k_match_end` and is unchanged for every other event.
9. `GameServer` folds no warmup, intermission or roam step; the match table is empty right after warmup goes live; the map table survives a duel set end and is emptied right after a `k_map` summary; `setModeRules`/`resetWorld` empty the tracker.
10. A reconnecting uid's rows fold into the new id in both tables like `stats()`.
11. A CTF match end produces one `k_map` summary with awards; a duel set end one `k_match` summary without awards.
12. `decodeMatchSummary(encodeMatchSummary(s)) == s` for every kind and mode; a worst-case summary (64 rows, every eligible weapon, 32-byte names, every award) encodes to at most `k_max_message_bytes`.
13. A joining client, a bodiless spectating joiner, the listen host's own view and local play each see the summary in `SessionView` within the tick it is produced (plus link latency); a replay recorded through the end of a match shows it in its view at that time.
14. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `DamageEvent::projectile_id` (physics tests, beside the existing projectile/explosion/shockwave event tests): classes direct hit, own-round blast (struck target and a bystander), surface blast, shockwave part push, melee, landing damage, agent crash, mine blast. Assert the id equals the round's `ProjectileSpawn::id` (or 0). Do not assert damage amounts.
- `countsForAccuracy`: one weapon per payload class (explosive disc, kinetic chaingun, impulse grenade, shock grenade) true; rubber grenade, boom blaster, grapple, flag throw, marker, protector false.
- `foldMatchStatsStep` (hand-built `WorldState`s and `WorldStepEvents`, `MatchState` with team records; no `stepWorld` needed):
  - Fires: a FireEvent creates the round and counts fired for an eligible weapon, not for an ineligible one.
  - Accuracy: two damage events of one round -> one hit; a round hitting a teammate or itself -> no hit; a round leaving `after.projectiles` is forgotten (a later event with its id counts nothing).
  - Assists: damager A, killer B -> A assists; A damaged the victim, the victim died and respawned, B kills it -> no assist for A; self-kill -> every damager assists; a teammate's damage never makes an assist.
  - Carrier: victim grabbed an enemy flag, threw it to a teammate, then is killed -> carrier kill; damage while carrying by C, kill by B -> C carrier-assists; damage before the grab -> no carrier assist.
  - Flags: stand grab -> grabs, speed in both highlights, run started; drop + teammate grab + capture -> conversion for the capturer, capture assist for the first carrier, none for the capturer; return clears the run (a later capture of a grab from a dropped spot gives no conversion); a grab of a dropped flag adds no grab.
  - Spotting: marked enemy grabs the spotter's flag -> one spotted carrier; a second grab in the same life -> none; a new life -> counts again; a teammate's marker on an ally -> nothing; a wrist-laser `laser_mark` on the grabber credits the lasering agent the same way; marker and laser of the same spotter on one life credit once.
  - Role kills: victim within / just outside `k_near_flag_radius` of the enemy flag (carried by the killer's teammate) and of the own flag; kill at exactly `k_grab_window` after a stand grab counts, one tick later does not.
  - Damage window: damage at t and at t + window - 1 tick sums; at t + window it does not.
  - Midair: distance from muzzle to impact; a midair kill finished by the round's own blast uses the attributed event's round.
  - Both tables receive identical updates; `foldStepStats` columns match a direct `foldStepStats` call.
- `foldMatchStatsRow`: counts add; each highlight direction (larger, smaller, unset never wins, equal keeps `into`); accuracy per weapon adds.
- `resetMatchStatsTable`, `clearStatsMemoryWindows`: postconditions only.
- `roleOf`: all three pairs offense; two offense one defense; one each with one tie (flex); all zero (flex).
- `pickAwards`: per kind one winner, the tie on value broken by tick then id; a kind nobody qualifies for is absent; `k_longest_midair_hit` present only when larger than the kill award; ctf vs non-ctf kind sets; accuracy below `k_accuracy_min_rounds` excluded; efficient with zero kills excluded; hardest with zero deaths divides by 1.
- `buildSummaryRows`: ordering, the cap, rows from base-only or stats-only ids.
- `stepMatch`: continuous `k_match_end` for score limit, time limit with no overtime, sudden death decided; winner team for a lead and 0 for a tie; teamless mode team 0; no extra `k_match_end` for round-based modes (existing tests stay green).
- `matchBannerFor`: draw `k_match_end` -> "MATCH DRAW"; a round-based `k_match_end` with a subject keeps won/lost/over.
- `GameServer` (server tests, scripted ticks): warmup kills are not in either table; after warmup -> live the match table is empty; a CTF capture limit produces one `k_map` summary with the captures in rows and the map table empty afterwards; a duel set end gives `k_match` with no awards and keeps the map table; uid reconnect folds rows; `setModeRules` empties the tracker.
- `encodeMatchSummary` / `decodeMatchSummary`: round trip for both kinds and every ModeKind; each documented throw; the worst-case size bound.
- `GameHost` (net session test over `LoopbackLink`): a summary reaches a joiner with an id and a bodiless joiner without one; it is fed to the record feed.
- `applyViewMessage`: a k_match_summary datagram sets `match_summary` or `map_summary` by kind.
- Smoke scenario (server test through the entry points the app uses): `GameHost` running ctf with `score_limit` 1, two joiners on a flat test map with one flag stand per team, built the way `server/game_host_test.cc` adds `ObjectiveKind::k_flag_stand` objectives; one grabs the enemy flag and captures; the joiners' views receive a `k_map` summary whose rows show one grab and one capture for the capturer and whose awards include `k_fastest_grab` for it.
- Do not test: the radius or window values themselves, award values beyond the relations above, `RoundOrigin`/`LifeRecord` contents directly (assert their effects on rows), wire byte offsets.

## Playtest steps

- P-MATCH-xx (CTF match end banner): `./play` local, server keys `game_mode = ctf`, `score_limit = 1`, `warmup_s = 5`, `time_limit_s = 60`, `ctf_overtime_min = 0`, `bots = 0`, map `drop`. Do nothing until the clock runs out: correct = "MATCH DRAW" banner at the end; wrong = "MATCH LOST" or no banner. Restart, capture once: correct = "MATCH WON".
- P-MATCH-xx (summary in a replay): same settings with `record_replays = 1`; capture once; open the replay with `./play --replay FILE`, seek to the capture; `bazel run //src/unbound/replay:replay_info -- FILE` lists a k_match_summary message. (Drawing it is the next plan.)

## Sequencing

1. `DamageEvent::projectile_id` + the four emitters + physics tests. Builds alone.
2. `//unbound/state:match_stats` (datum header, BUILD target). Builds alone.
3. `//src/unbound/rules:match_stats` (`countsForAccuracy`, `foldMatchStatsStep`, `foldMatchStatsRow`, resets, `buildSummaryRows`) + tests.
4. `//src/unbound/rules:awards` (`roleOf`, `pickAwards`) + tests.
5. `stepMatch` continuous `k_match_end` + `matchBannerFor` draw + tests (update the event Doxygen in `match_event.hpp`).
6. `GameServer`: tracker, fold gating, resets, uid folds, `matchSummaries()` + tests.
7. `net/messages`: `k_match_summary`, codec, `k_max_summary_rows` + tests.
8. `GameHost` broadcast + record feed + `isRecordedMessage`; net session test.
9. `MatchSummaryTag`, `SessionView` fields, `setMatchSummary`/`clearMatchSummaries` (called where `resetRounds` is), `applyViewMessage`, local and host mains; the smoke scenario.
The whole plan needs PLAN-laser-mark landed (step 3's spotting reads `AgentLook::laser_mark`). Steps 1-2 are independent; 3 needs 1-2; 4 needs 2; 5 is independent of 1-4; 6 needs 3-5; 7 needs 2; 8 needs 6-7; 9 needs 7-8. Each step leaves a green tree.
Parallel with other plans: none of this series (mode-scoring edits `rules/match.*` and `GameServer` too). Disjoint from render/animation work.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time): the only sim change is an event field; the fold runs server-side outside `stepWorld`.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
