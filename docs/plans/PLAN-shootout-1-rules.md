# PLAN-shootout-1-rules: shootout as a sequential team duel in the match rules

Status: done (merged; kept for the developer decisions D1–D9, the API sketch and the shootout-3 follow-ups, which PLAN-shootout-2-server and the later client plan cite. The `SkipFighter` `RemoveBody` edit in the API sketch runs with shootout-2. Delete when shootout-3 exists as a plan.)
Pair: normal (rules logic in one dense state machine plus two data-header edits; no sim, wire or threading change; the stepMatch rewrite needs judgement beyond literal steps, so not `low`)
Backlog source: none. The developer gave the draft in the planning session, quoted verbatim:
> Generate a plan to implement the game mode "shootout". It's a round based mode for n team (n >=2, 2 default). A match starts once all teams are >50% ready. Then we change from warmup to the next round. In the beginning of a round, all players spawn in their chosen starting position and loadout, at full health and with full pouches. If a player dies during a round, he stays dead until the next round and is in spectator view until the next round, where he spawns in a fresh body in spawn hold. Note that the player can use the screen to change loadout and spawn position while in this "waiting for next round" state. Scoring is round-win based (like duel)

Concept sources: `guidance/unbound - gametypes.csv` rows
- `arena/duelling/shootout`: "second column of competetive play: 1v1 - there will be item- and no-item-maps and a team mode"
- `no-item maps (duel-mode)`: "round-based gameplay, you have to do with what you spawn"
- `shootout (team-duel-mode)`: "like above, only that the survivor respawns at his last hitpoints, the looser is replaced by his next-in-line team-mate"

No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.

Developer decisions taken in the planning session. They resolve where the draft and the CSV row disagree; the CSV row wins:
- D1. Shootout follows the CSV row: each team sends one fighter at a time from its line; a downed fighter is out for the round and the next teammate in line replaces it; the last team with a fighter wins the round. The draft's "all players spawn at round start" does not apply: at a round start only the two fighters get bodies.
- D2. Exactly 2 teams. Setting the mode forces `team_count = 2`, whatever a server config override says.
- D3. "The survivor respawns at his last hitpoints" means the survivor stays as it is: same body, place, armor, shield and pouch. The replacement gets a fresh body (full health, full pouch) in the ordinary timed spawn hold at its selected location.
- D4. Line order: the first round of each match uses a random draw made at that match's go-live. Every later round of the match sorts every member, worst first, by one key compared lexicographically: (k/d, damage efficiency, draw rank).
  - k/d is kills / deaths over this match; damage efficiency is damage dealt / damage taken over this match.
  - A criterion is consulted only when all earlier ones tie. The draw rank never ties, so the whole line is a strict order.
  - No position keeps the draw order unless its key ties with a neighbour's on k/d and on damage efficiency.
- D5. Bout clock: `time_limit_s` times each bout (the time since the last fighter change). Preset 180 s. Once it runs out, both fighters' armor drains by 2% of their suit's max armor per second; shield is not touched. If both fighters die on the same tick, both are replaced.
- D6. The preset's score limit is 6 round wins, like duel.
- D7. Bots sit out shootout: they are not ladder entrants, so they never join a line, and the round start removes their bodies. Dead bots stay down in every mode anyway (ISSUE 26-11-03-18).
- D8. Only hosted games run shootout fully (listen host and dedicated server). Local play is a follow-up.
- D9. Waiting players (dead fighters, teammates whose turn has not come, mid-round joiners) watch in spectator view and may change loadout and spawn spot on the spawn screen. That is the client plan (shootout-3).

This plan is the first of three; see "Out of scope / follow-ups".

## Goal

Shootout becomes the team duel the concept describes: two teams take turns fighting 1v1 from their lines, the survivor fights on as it is, and the last team standing wins the round. Today `k_shootout` is offered to players but runs as duel's 1v1 ladder, where everyone but the front two spectates. This plan puts the shootout rules into the pure match stepper (`rules/`), where they can be tested headless. The server and client plans then only apply the rules.

## Scope

In:
- The `k_shootout` preset: `team_count` 2, `score_limit` 6, `time_limit_s` 180 (bout clock), warmup 10 s and intermission 5 s unchanged, suit caps `{3, 3, 3}` unchanged. Comments describe the mode as built.
- `MatchState` fields for the line, the draw, the fighters and the bout clock.
- A new leaf `rules/shootout.hpp|.cpp`: the draw, the later-round line order, the drain schedule, and line/fighter/body-allowed queries.
- `rules/match.hpp|.cpp`:
  - `ladderRounds` splits duel's ladder (duel, slice wars) from shootout.
  - Shootout's go-live gate, round start, eliminations, fighter changes, round end, bout clock with armor drain, intermission end, and match reset.
  - New world edit `DrainArmor`, new match action `SkipFighter`, and `MatchContext::match_stats`.
  - `SetModeRules` forces 2 teams.
  - Team changes, spectating and leaving take the agent out of the round's line.
  - The phase clock shows the bout clock.
- Duel and slice wars behave exactly as before.

Out (non-goals; the coder must not add them):
- Anything in `src/unbound/server/`. `GameServer` does not apply `DrainArmor` yet: its `applyEdits` visitor has no branch for it, so it is silently skipped until shootout-2. `GameServer` does not pass match stats or call `SkipFighter`; `GameHost` does not change.
- Any client, HUD, wire (`MatchStateData`) or session change.
- Bots in lines, local-play support, more than 2 teams, map items.

Known gaps on `main` between this plan and shootout-2 (expected, not defects of this plan):
- The bout drain has no effect.
- Every round's line follows the draw order, because no stats reach the rules.
- At the next round start, a fighter who survived the last round keeps its damaged body.
- Dead players can respawn during the intermission. The round start removes those bodies again, unless the player is a fighter.
- The two front ladder entrants cannot spectate. `GameServer::isDuelist` still says true for them, and `Forfeit` is now refused in shootout.

## Current state

- `unbound/game/game_mode.hpp` defines:
  - `ModeKind` with `k_shootout`. Its `\detail` still says only roam and duel have server logic, which is stale.
  - `ModeRules`, including `team_count`, `scoring`, `life`, `score_limit`, `time_limit_s`, `match_limit`, `map_time_limit_s` and `suit_cap_thirds`.
  - `rulesFor`. Its `k_shootout` preset is `team_count 2, k_rounds, k_round_based, score_limit 10, time_limit_s 0, warmup_s 10, intermission_s 5`, and its comment describes the CSV row as if it were implemented.
  - `k_max_teams = 4`.
- `unbound/game/offered_modes.hpp` `isOfferedMode(k_shootout)` returns true, so players can pick shootout today.
- `unbound/state/match.hpp` `MatchState` holds:
  - `queue` (the ladder: humans only, front first), `eliminated`, `teams` (agent → team, `k_spectator_team` included), and `match_over`/`match_winner` (optional agent).
  - `ready`, `ready_forced`, `countdown_left` and `countdown_start_tick`.
  - It is never serialized; the wire carries `MatchStateData`.
- `src/unbound/rules/match.cpp`:
  - `MatchCall` runs every rule.
  - `roundBasedNow()` (`life == k_round_based`) gates every ladder rule: `joinQueue` spectates a fresh entrant; `forfeit`; `promoteFromQueue` in warmup and at intermission end; `duelists()`/`duelistsPresent()` in `goLiveGatesHold`; `endRoundIfDecided` (the front `team_count` entrants are the duelists); the elimination step in `step()` ("every victim on the ladder"); `rotateQueue` at match end; `mapLevel()`.
  - `beginRound()` stamps the live phase, clears eliminations, emits `RefillPouches`, and announces `k_round_start` with the first two duelists.
  - `finishRound(winner, winner_team)` banks the round, emits `k_round_end`, then `k_match_end` at `score_limit`, enters intermission, clears eliminations and emits `RefillPouches`.
  - `goLive()` resets scores, emits `ResetFlags`, then calls `beginRound()`.
  - `advanceWarmup()` runs the ready countdown.
  - Helpers: `secondsToTicks`, `ticksBetween`, `k_ticks_per_second = 1e9 / k_physics_tick_ns` (10 ms tick, `unbound/kinematics/tuning.hpp:17`, so 100 ticks/s).
- `src/unbound/rules/match.hpp`:
  - `WorldEdit` variant: `RemoveBody, SetBodyTeam, RefillPouches, ResetFlags, ClearDeployables, AddDeployable, SetMatchSessionRules`.
  - `MatchAction` variant: `SetModeRules … ForceReady`.
  - `MatchContext{GameMap const& map; WorldState const& world;}`.
  - `stepMatch`'s `\detail` is the full contract of the stepper; `phaseEndsNs`, `roundBased`, `teamOf`, `isEliminated`, `readyCounts`, `readyTally`, `readyPassed`.
- `src/unbound/server/game_server.cpp:125` `applyEdits` uses `std::visit` with an `if constexpr` chain and no `else`. A new variant alternative compiles and is skipped there. `game_server.hpp:837` builds `MatchContext{m_map, m_world}`.
- `src/unbound/server/game_host.cpp:1349`: every `k_up_next` calls `spawnPromoted`, which gives a bodiless entrant a body from its last spawn request, with the factory's timed hold and the existing body kept. `respawnForLive` (warmup → live) gives every agent with a body a fresh one. With this plan alone, shootout fighters at go-live and mid-round replacements therefore already get bodies on a hosted game.
- Stats: `unbound/state/stats.hpp` `PlayerStats{kills, deaths, damage_dealt, damage_taken, …}` and `StatsTable` (`unordered_map<id, PlayerStats>`). The server keeps the current match's table in `m_match_stats.match.base`, folded in live only and reset at warmup → live (`game_server.cpp:838–912`).
- `suit::describe(suit).armor` (`unbound/common/suit/suits.hpp`, target `//unbound/common:suit`) is the suit's max armor: 500 / 1500 / 3500 (light / medium / heavy). A spawn starts at it (`rules/spawn_state.cpp:22`).
- `GameServer::killAgent` (`game_server.cpp:655`) sets armor to 0 between ticks, and the next step's ordinary death path emits a `DeathEvent` with killer == victim. `DrainArmor` relies on the same path.
- Banners (`render/visuals.hpp` `matchBannerFor`) already handle a `k_round_end`/`k_match_end` with subject 0 and a numbered `winner_team` (ROUND WON / LOST by team), and `k_up_next` ("YOU ARE UP NEXT" to its subject).
- Issues: `docs/issues/low-26-08-04-10-modes-and-ctf-unimplemented.md` item (a) names shootout's survivor and replacement rule. It is closed for shootout when this plan and shootout-2 land; the orchestrator trims (a). The `\todo ISSUE 26-08-04-10` links in `game_mode.hpp` and `offered_modes.hpp` stay, because control and roughball remain open. ISSUE 26-11-03-18 (bots never respawn) is unchanged.
- STATUS "Game modes, match flow" lists the presets with logic as "roam, tdm, ctf, duel, slice_wars"; the orchestrator adds shootout on landing.
- Existing tests name `k_shootout` only by its token and in mode lists (`world/game_mode_test.cc:12,101`, `config/game_config_test.cc:2100`, `server/chat_commands_test.cc:398`). None pins its preset values.

## Design

### Modules and files

| File | Change |
|---|---|
| `unbound/game/game_mode.hpp` | `k_shootout` preset values and comment; the `ModeKind` and `rulesFor` `\detail` made accurate; a doc line on `ModeRules::time_limit_s` |
| `unbound/state/match.hpp` | four new `MatchState` fields |
| `src/unbound/rules/shootout.hpp`, `shootout.cpp` | new leaf `//src/unbound/rules:shootout` |
| `src/unbound/rules/match.hpp`, `match.cpp` | `DrainArmor`, `SkipFighter`, `MatchContext::match_stats`, `ladderRounds`, the shootout rules |
| `src/unbound/rules/BUILD.bazel` | the `:shootout` target; `:match` gains deps `:shootout`, `//unbound/state:stats`, `//unbound/common:suit` |

Dependencies: `rules:shootout` depends on `//unbound/state:match`, `//unbound/state:stats`, `//unbound/game:game_mode`, `//unbound/common:units` and `//unbound/kinematics:tuning` (for `k_physics_tick_ns`). `rules:match` depends on `:shootout`. All of these are allowed by `scripts/dependency_rules.txt` (`rules -> state | game | kinematics`, `* -> common`). There is no new package edge and no cycle: `shootout` never includes `match.hpp`, and it reads `MatchState` fields directly.

Data and algorithm stay apart: `MatchState` gains plain fields, `shootout.hpp` holds pure functions over them, and `match.cpp` calls them.

No threads, config keys, bindings, wire or map format change. `MatchState` is not serialized. `stepWorld` is untouched, so the kernel hash is unchanged.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| shootout `team_count` | 2, forced | D2 | preset plus `SetModeRules` |
| shootout `score_limit` | 6 | D6 | preset |
| shootout `time_limit_s` | 180 (bout clock) | D5 | preset |
| `k_shootout_drain_percent_per_s` | 2 | D5 | `rules/shootout.hpp` |
| warmup_s, intermission_s | 10, 5 | unchanged preset | preset |

Derived figures, checked:
- With 100 ticks/s, the cumulative drain after e drain ticks is `floor(M · 2 · e / 10000)`.
  - Light (M = 500): `floor(e / 10)`. Medium (1500): `floor(0.3 e)`. Heavy (3500): `floor(0.7 e)`.
  - At e = 5000 (50 s) each gives exactly M. So a fighter at full armor dies 50 s after the drain starts, whatever its suit, and a damaged one sooner.
  - The longest bout is therefore 180 s + 50 s plus one tick for the death.
- The survivor's armor is not restored between bouts (D3), so the drain it has taken carries into its next bout.

### Shootout rules (what match.cpp implements)

Terms:
- **Member of team t**: a ladder entrant (`queue`, in ladder order) whose `teams` record is t. Humans only (D7).
- **Line of team t this round**: `shootoutLine(match, t)`.
- **Fighter of t**: `shootout_fighters[t]`.
- **Bout**: the time since `bout_start_tick`.

1. **Warmup.** No ladder promotion. Go-live gates: the working roster is non-empty, and each team in {1, 2} has a member with a body in the working roster. Ready, countdown and `warmup_s` work as today.
2. **Shootout round start.** It runs inside `beginRound`, after its common part (live phase, stamps, overtime and eliminations cleared, `RefillPouches`), in place of the ladder's `k_round_start`. Order:
   1. members = every ladder entrant recorded on team 1 or 2, in ladder order.
   2. If `round_index == 0` (going live from warmup): `shootout_draw = shootoutDraw(members, seed)` with seed = `toNanos(now) / k_physics_tick_ns` (the tick index), and `shootout_line = shootout_draw`. Otherwise `shootout_line = shootoutLineOrder(members, ctx.match_stats ? *ctx.match_stats : empty table, shootout_draw)`.
   3. `shootout_fighters[t]` = the first entry of `shootoutLine(next, t)` for t = 1, 2 (nullopt when that is empty), and `bout_start_tick = now`.
   4. `RemoveBody` for every body of the working roster whose agent is neither fighter, in world order. This includes bots and team-0 bodies.
   5. Events: `k_round_start` (subject = fighter of team 1, other = fighter of team 2, 0 for none, the current round index), then for t = 1, 2 with a fighter, `k_up_next` (subject the fighter, winner_team t).
3. **Live step.** Shootout skips the ladder's elimination step 6 and `endRoundIfDecided`. In their place, after the kill and flag announcements and the scoring step:
   1. For each `DeathEvent` whose victim is a current fighter and not yet eliminated: append it to `eliminated` and emit `k_elimination` (subject victim, other killer).
   2. For t = 1, 2: f_t = the first entry of `shootoutLine(next, t)`, or nullopt.
   3. If any f_t is nullopt, the round ends and no `k_up_next` goes out this step:
      - Exactly one team has an f: that team wins.
      - No team has one: draw.
      - Scoring follows `finishRound`: the winning team gains 1; the round index goes up by 1; `k_round_end` (subject 0, winner_team the team, or 0 for a draw); at `score_limit` reached, `match_over` with `match_winner` nullopt and `k_match_end` (subject 0, winner_team); then intermission, eliminations cleared, `RefillPouches`.
      - `shootout_fighters` stays as it was, so the survivor is still the fighter through the intermission.
   4. Otherwise, for each t whose f_t differs from `shootout_fighters[t]`, in ascending t: set `shootout_fighters[t] = f_t` and emit `k_up_next` (subject f_t, winner_team t). If any fighter changed, set `bout_start_tick = now`.
   5. Bout clock, only when the round did not end this step. With `time_limit_s > 0` and e = `ticksBetween(bout_start_tick, now) − secondsToTicks(time_limit_s)` ≥ 1: for t = 1, 2, if the fighter has a body in the working roster and a = `shootoutDrainStep(suit::describe(that body's spawn.suit_type).armor, e)` > 0, emit `DrainArmor{fighter, a}`. The suit is read from `ctx.world`.
4. **Intermission end** (after `intermission_s`, match not over). If both teams have at least one member, the shootout round start runs. Otherwise the match is abandoned (`match_winner` nullopt) and the warmup transition below runs.
5. **Intermission → warmup** (match over or abandoned). This is the ladder's transition without `rotateQueue`:
   - warmup, `ready` cleared, `ready_forced` false, `countdown_left` 0;
   - `team_scores = startingScores`, `agent_kills` emptied;
   - `match_over` false, `match_winner` nullopt, round index 0;
   - `shootout_draw` and `shootout_line` emptied, every `shootout_fighters` entry nullopt;
   - `RefillPouches`.
6. **Map level never applies.** `mapLevel()` requires `ladderRounds`, so `match_limit` and `map_time_limit_s` overrides have no effect on shootout. Neither does the ladder's round clock "a round ends as a draw at `time_limit_s`".
7. **Actions.**
   - `SetModeRules` with `kind == k_shootout` stores `team_count = 2`. In every mode it empties `shootout_draw` and `shootout_line`, sets every `shootout_fighters` entry to nullopt and sets `bout_start_tick = now`.
   - In shootout, an accepted `AssignTeam` that changes an existing record, an `AssignSpectator` and a `LeaveQueue` each also erase the agent from `shootout_line`, so it waits for the next round.
   - `JoinQueue` spectates a fresh entrant only under `ladderRounds`.
   - `Forfeit` is accepted only under `ladderRounds`.
   - New `SkipFighter`.

Everything above that today reads "round-based" for ladder behaviour now reads `ladderRounds`. `roundBased` keeps its meaning (`LifeKind::k_round_based`, so true for shootout). It still gates `isEliminated`'s users, `buildMatchSummary`'s set kind and the pouch boundaries.

### Public API sketch

`unbound/game/game_mode.hpp`, `rulesFor`'s `k_shootout` case:

```cpp
// Team duel: two teams send one fighter at a time from their lines (rules/shootout.hpp); a downed
// fighter is out for the round and the next teammate in line replaces it, the survivor fights on
// as it is; the last team with a fighter wins the round. time_limit_s is the bout clock, after
// which both fighters' armor drains. Always two teams (rules/match.hpp SetModeRules).
case ModeKind::k_shootout:
    return ModeRules{.kind = ModeKind::k_shootout, .team_count = 2,
                     .scoring = ScoringKind::k_rounds, .life = LifeKind::k_round_based,
                     .score_limit = 6, .time_limit_s = 180, .warmup_s = 10,
                     .intermission_s = 5, .friendly_fire = false};
```

`ModeRules::time_limit_s` gains: `/// Seconds of the live clock: a continuous match's length, a ladder round's length (0 = none); k_shootout: the bout clock (rules/match.hpp).` Rewrite the `ModeKind` `\detail` and the `rulesFor` `\detail` to name the modes with server logic: roam, duel, shootout, ffa, tdm, ctf, slice_wars. Control and roughball have none; keep the `\todo ISSUE 26-08-04-10` line.

`unbound/state/match.hpp`, appended to `MatchState`:

```cpp
    /// k_shootout: this match's random draw (rules/shootout.hpp shootoutDraw at go-live), the
    /// last tie-break of every later line; empty outside a shootout match.
    std::vector<std::uint64_t> shootout_draw;
    /// k_shootout: this round's line, both teams interleaved, front first (a team's part is
    /// shootoutLine); empty outside a shootout round.
    std::vector<std::uint64_t> shootout_line;
    /// k_shootout: per team id, the agent fighting for it now; nullopt when none. Kept through
    /// the intermission (the round's survivor); agent 0 is a valid fighter.
    std::array<std::optional<std::uint64_t>, k_max_teams + 1> shootout_fighters{};
    /// k_shootout: the tick the current bout began (the round start or the latest fighter change).
    TickPoint bout_start_tick = tickFromNanos(0);
```

`src/unbound/rules/shootout.hpp` (new, `//src/unbound/rules:shootout`):

```cpp
/// \brief Armor drain once a shootout bout clock ran out: percent of the suit's max armor per
///   second.
inline constexpr std::int32_t k_shootout_drain_percent_per_s = 2;

/// \brief The random order of a shootout match's first round: `members` permuted by a hash of
///   (id, seed).
/// \pre No id appears twice in `members`.
/// \detail Pure and deterministic. The result is a permutation of `members` and depends only on
///   the set of ids and on `seed`, never on the input order. Different seeds give different
///   orders in general (not for every pair of seeds). The hash is splitmix64 of
///   (id XOR seed); equal keys order by ascending id. Not an RNG: it only has to differ between
///   matches.
[[nodiscard]] std::vector<std::uint64_t> shootoutDraw(std::span<std::uint64_t const> members,
                                                      std::uint64_t seed);

/// \brief The line order of a later shootout round: every id of `members` sorted worst first by
///   the key (kd, dr, draw rank), compared lexicographically.
/// \pre No id appears twice in `members` or in `draw`.
/// \detail Every position is sorted by the full key; a later criterion only decides between two
///   ids whose earlier criteria tie. s(id) = `stats`' row for id, or a zero PlayerStats when
///   absent. a ranks before b when:
///   1. kd(a) < kd(b), where kd = kills / max(deaths, 1) compared exactly
///      (a.kills · max(b.deaths, 1) < b.kills · max(a.deaths, 1));
///   2. else, on equal kd, dr(a) < dr(b), dr = damage_dealt / max(damage_taken, 1) compared the
///      same way;
///   3. else by draw rank: the index in `draw`. Ids absent from `draw` rank after every drawn id,
///      by ascending id.
///   A strict total order; the result is a permutation of `members` and does not depend on the
///   input order. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutLineOrder(std::span<std::uint64_t const> members,
                                                           StatsTable const& stats,
                                                           std::span<std::uint64_t const> draw);

/// \brief Armor a draining fighter loses on drain tick `drain_tick` (1 = the first tick after the
///   bout clock ran out).
/// \detail With T = 1e9 / k_physics_tick_ns ticks per second and
///   cum(e) = floor(max_armor · k_shootout_drain_percent_per_s · e / (100 · T)), the result is
///   cum(drain_tick) − cum(drain_tick − 1). So the drain over the first n·T ticks totals
///   floor(max_armor · k_shootout_drain_percent_per_s · n / 100), and it reaches max_armor after
///   100 / k_shootout_drain_percent_per_s seconds. Returns 0 for drain_tick <= 0 or
///   max_armor <= 0. Pure.
[[nodiscard]] std::int32_t shootoutDrainStep(std::int32_t max_armor, std::int64_t drain_tick);

/// \brief Team `team`'s remaining line this round: the ids of `match.shootout_line`, in order,
///   that are recorded on `team` (match.teams), on the ladder (match.queue) and not in
///   match.eliminated.
/// \detail Empty when match.rules.kind != k_shootout, when team is outside
///   [1, match.rules.team_count], or when no round has built a line. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutLine(MatchState const& match, std::uint8_t team);

/// \brief The agent fighting for `team` now: match.shootout_fighters[team]; nullopt for a team
///   outside [1, k_max_teams], outside k_shootout, or when the team has no fighter.
///   Agent 0 is a valid fighter. Pure.
[[nodiscard]] std::optional<std::uint64_t> shootoutFighter(MatchState const& match,
                                                           std::uint8_t team);

/// \brief Whether the server may give `agent_id` a body now.
/// \detail True when match.rules.kind != k_shootout or match.phase == k_warmup. Otherwise
///   (shootout live or intermission) true exactly when agent_id is shootoutFighter of team 1
///   or 2. The server's gate in shootout-2; pure.
[[nodiscard]] bool shootoutBodyAllowed(MatchState const& match, std::uint64_t agent_id);
```

`src/unbound/rules/match.hpp`:

```cpp
/// \brief World edit: lower the body's armor by `armor` (> 0), floored at 0; no body is a no-op.
/// \detail A body left at 0 armor dies on the next world step through the ordinary death path
///   (a DeathEvent with killer == victim), as GameServer::killAgent's does. Shield, energy and
///   damage stamps are untouched; armor_damage_reduction does not apply.
struct DrainArmor {
    std::uint64_t agent_id = 0;
    std::int32_t armor = 0;
    [[nodiscard]] bool operator==(DrainArmor const&) const = default;
};
using WorldEdit = std::variant<RemoveBody, SetBodyTeam, RefillPouches, ResetFlags, ClearDeployables,
                               AddDeployable, SetMatchSessionRules, DrainArmor>;

/// \brief Match action: the server could not give shootout fighter `agent_id` a body (no spawn on
///   record, or refused).
/// \detail Accepted iff rules.kind == k_shootout, phase live and agent_id is shootoutFighter of
///   some team. Then agent_id is appended to `eliminated`, one RemoveBody{agent_id} edit is
///   emitted (a body it still holds, e.g. from warmup, leaves the world; no body: a no-op), and a
///   k_elimination (subject agent_id, other 0, winner_team 0, the current round index) goes to
///   pending_events, so the next stepMatch moves that team's line on (or ends the round).
///   Refused: accepted false, next == prev, no edits.
struct SkipFighter {
    std::uint64_t agent_id = 0;
};
using MatchAction = std::variant<SetModeRules, AssignTeam, AssignSpectator, AssignAutoTeam,
                                 ChooseAutoTeam, JoinQueue, LeaveQueue, RecordTeam, ForgetAgent,
                                 Forfeit, SetReady, ForceReady, SkipFighter>;

struct MatchContext {
    GameMap const& map;
    WorldState const& world;
    /// The current match's per-agent stats (shootout's later-round line order,
    /// shootoutLineOrder); nullptr reads as an empty table.
    StatsTable const* match_stats = nullptr;
};

/// \brief Whether the mode runs duel's ladder: round-based (LifeKind::k_round_based) and not
///   k_shootout, i.e. k_duel and k_slice_wars among the presets. The ladder's rules (promotion,
///   duelists, rotation, Forfeit, map level) apply only then. Pure.
[[nodiscard]] bool ladderRounds(MatchState const& match);
```

The coder rewrites `stepMatch`'s `\detail`:
- Every ladder bullet now says "ladder (ladderRounds)" instead of "round-based".
- Steps 6 and 7 gain a "Shootout (k_shootout)" block that states rules 1–6 above in contract form: events with their subject, other, winner_team and order; edits with their order; the seed formula; the gates.

`applyMatchAction`'s `\detail` gains:
- `SetModeRules`: the forced team count and the cleared shootout fields.
- `AssignTeam` (a change), `AssignSpectator`, `LeaveQueue`: the line erasure in shootout.
- `JoinQueue`, `Forfeit`: under `ladderRounds`.
- `SkipFighter`: as in its struct doc.

`phaseEndsNs`'s `\detail` gains: "Live, k_shootout: with time_limit_s > 0 and b = ticks since bout_start_tick < time_limit_s, now + (time_limit_s − b) ticks in ns; else 0 (a draining bout, or no bout clock)." The round-based map-clock sentence becomes ladder-only.

### Blast radius

| Header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`, of 1250) |
|---|---|---|
| `unbound/game/game_mode.hpp` | `//unbound/game:game_mode` | 671 |
| `unbound/state/match.hpp` | `//unbound/state:match` | 79 |
| `src/unbound/rules/match.hpp` | `//src/unbound/rules:match` | 78 |
| `src/unbound/rules/shootout.hpp` | `//src/unbound/rules:shootout` (new) | 0 today; `:match` and its 78 after step 3 |

- `game_mode.hpp` is included by most of the tree. Its edit is step 1 alone: preset values and comments only, with no new declaration, so no other file changes with it.
- `state/match.hpp` gets four data fields in the same step (default-constructed, `operator==` stays defaulted).
- Every later step stays inside `src/unbound/rules/`.
- Expected size: 7 changed files (plus `BUILD.bazel`), 3 modules (game and state are data-only lines in step 1; the logic sits in rules), about 80–110 coder turns.

The 3-module count is the shared-header-first exception the containment rule allows: step 1 is small and API-stable, and the feature work after it lies in one subtree.

### Derived data

None.
- No hold tables, layouts or baked maps; no kernel hash (no physics or modelling change).
- No snapshot or wire version: `MatchState` is not serialized and `MatchStateData` is unchanged.
- No relation tests touched.
- STATUS's mode list is the orchestrator's on landing.

## Acceptance criteria

1. `rulesFor(k_shootout)` has team_count 2, scoring k_rounds, life k_round_based, score_limit 6, time_limit_s 180, warmup_s 10, intermission_s 5, suit caps {3, 3, 3}, match_limit 0 and map_time_limit_s 0. Read from `game_mode.hpp`.
2. `MatchState` has `shootout_draw`, `shootout_line`, `shootout_fighters` and `bout_start_tick` with the documented defaults.
3. `//src/unbound/rules:shootout` exists with the five functions and the constant of the sketch, and `:match` depends on it.
4. `ladderRounds` is false for k_shootout, true for k_duel and k_slice_wars, and false for every continuous mode.
5. Every existing test in `//src/unbound/rules/...` and `//src/unbound/server/...` passes unchanged: duel and slice wars behave as before.
6. In shootout:
   - going live and every later round start leave only the two fighters' bodies (shown by `RemoveBody` edits);
   - each round start announces `k_round_start` and then one `k_up_next` per fighter;
   - a fighter's death eliminates it and announces the next teammate with `k_up_next`, while the survivor gets no edit;
   - the round ends when one team's line is empty, as a team win (subject 0, winner_team) or, when both empty together, as a draw.
7. Shootout's round 1 line is a permutation of the members that `shootoutDraw` determines from the go-live tick. Every later round's line is `shootoutLineOrder` over `ctx.match_stats`.
8. Once a bout passes `time_limit_s`, each fighter with a body gets one `DrainArmor` per step whose amounts follow `shootoutDrainStep`. No drain happens in intermission, and none in the step a fighter changes.
9. `SetModeRules` with a k_shootout `ModeRules` whose team_count is 3 or 4 stores team_count 2.
10. `SkipFighter`, `Forfeit` and `JoinQueue` behave as documented in shootout.
11. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests are the tester's, from the headers and this sketch. Do not pin: the draw permutation of any concrete seed, the splitmix constants, preset numbers other than through `rulesFor`, or private `MatchCall` state. Build `MatchContext` with `map_fixtures.hpp` maps and worlds of hand-placed `PlayerState`s, as `match_test.cc` does.

`shootoutDraw`:
- Empty input gives empty output; a single id gives itself.
- 8 ids: the result is a permutation of them.
- The same ids in reversed input order and the same seed give the same result.
- The same call twice gives the same result.
- Over seeds 1..16 with the same 8 ids, at least two distinct orders appear.

`shootoutLineOrder`:
- kd decides: a with 0 kills / 1 death ranks before b with 1 kill / 1 death.
- deaths 0 counts as 1: 2 kills / 0 deaths ties with 2 kills / 1 death, and dr decides.
- dr decides on a kd tie.
- The draw decides on a kd and dr tie: the earlier draw index ranks first.
- An id missing from `stats` reads as zeros, so it ranks first against anyone with kd > 0.
- Ids missing from `draw` rank after drawn ids of equal kd and dr, by ascending id.
- The input order does not change the result.
- An empty member list gives an empty result.
- Whole-line sort: 5 members with pairwise distinct kd, given in draw order, come out in ascending kd, so positions 3–5 are sorted too, not left in draw order.
- Mixed line: 4 members where two share kd and dr come out ordered by kd first, with the tied pair in draw order.

`shootoutDrainStep`, for each suit s with M = `suit::describe(s).armor`:
- The sum over drain ticks 1..(100/k·T), with k = `k_shootout_drain_percent_per_s`, equals M.
- For n = 1..3, the sum over ticks 1..n·T equals floor(M·k·n/100).
- drain_tick 0 and −1 give 0; max_armor 0 gives 0.
- Every value is ≥ 0.

`shootoutLine`, `shootoutFighter`, `shootoutBodyAllowed`:
- `shootoutLine` drops an id when it is on the other team, off the queue or eliminated, and keeps the order otherwise. It is empty outside shootout and for teams 0 and 3.
- `shootoutFighter` returns nullopt for teams 0 and k_max_teams + 1. It returns agent 0 when agent 0 is the stored fighter.
- `shootoutBodyAllowed` is:
  - true in duel live;
  - true in shootout warmup;
  - false for a non-fighter in shootout live and in intermission;
  - true for a fighter in live and for the stored survivor in intermission.

`ladderRounds`: one case per `k_all_mode_kinds` entry through `rulesFor`; only duel and slice_wars are true.

`stepMatch` in shootout. Setup: `SetModeRules(rulesFor(k_shootout))`, then 2 humans per team via `JoinQueue` and `AssignTeam`, with bodies in the world.
- `JoinQueue` does not spectate the entrant: `teamOf` stays as assigned.
- Go-live gate: one team whose members all lack bodies keeps warmup past `warmup_s` with every human ready. With both teams bodied it goes live.
- Going live:
  - `RemoveBody` for exactly the non-fighters, and for a team-0 body added to the world;
  - events in the order `k_round_start` (subject and other are the two fighters), `k_up_next` for team 1, `k_up_next` for team 2;
  - `shootoutFighter(1)` and `shootoutFighter(2)` are the first entries of `shootout_draw` on their teams.
- A `DeathEvent` for fighter A1:
  - `k_elimination` (A1, the killer), then `k_up_next(A2, team 1)`;
  - no edit for B1;
  - `bout_start_tick` equals now.
- A `DeathEvent` for a non-fighter id: no elimination.
- A2's death next: `k_round_end` (subject 0, winner_team 2); `team_scores[2]` + 1; phase intermission; no `k_up_next` in that step; `shootoutFighter(2)` is still B1.
- Simultaneous deaths:
  - both fighters with teammates left: both `k_up_next` in the same step, ascending team;
  - both last fighters: `k_round_end` with winner_team 0 and no score.
- After `intermission_s`, with `ctx.match_stats` such that B2's kd is lower than B1's: the round 2 fighter of team 2 is B2.
- Intermission end with every team-1 member gone (`LeaveQueue`): the match is abandoned and the phase is warmup.
- With `score_limit` 1 (an override in `SetModeRules`): the first round end also emits `k_match_end` (subject 0, winner_team). After `intermission_s` the phase is warmup, round index 0, and the shootout fields are empty or nullopt.
- `AssignTeam` of fighter A1 to team 2 mid-round: the next step announces `k_up_next(A2, team 1)`, and A1 never appears in team 2's line this round.
- `AssignSpectator` of a fighter: likewise.
- `SkipFighter`:
  - accepted for a fighter in live: the step's edits are exactly `RemoveBody{fighter}`, and the next step carries its `k_elimination` with other 0, then the replacement's `k_up_next`;
  - refused for a non-fighter, in warmup, and in duel.
- Bout clock: use `SetModeRules` with `time_limit_s` 1.
  - No `DrainArmor` at bout ticks ≤ 1 s.
  - At the first tick past it, one `DrainArmor` per bodied fighter, with amount `shootoutDrainStep(M, 1)` when > 0.
  - Summed per fighter over the following steps, the amounts track `shootoutDrainStep`'s cumulative total.
  - A fighter change resets the clock: no drain in its step.
  - No drain in intermission.
  - A fighter without a body gets no `DrainArmor`.
- `phaseEndsNs` in shootout live: the bout end before the clock runs out, and 0 once draining.
- `SetModeRules` with a shootout `ModeRules` of team_count 4 stores team_count 2.
- `map_time_limit_s` 60 on shootout: no `k_map_end` after 60 s.
- `Forfeit` in shootout warmup is refused.

Duel regression: the existing `match_test.cc` cases cover it; the tester adds none.

Smoke scenario (one test, through `stepMatch`/`applyMatchAction` only). Shootout with a `score_limit` 2 override:
1. 2 + 2 humans with bodies, all `SetReady`.
2. Step through the countdown to live.
3. Kill team 1's fighters one by one until round 1 ends for team 2.
4. Step through the intermission; round 2 starts with fresh fighters and a line ordered from a supplied stats table.
5. Team 2 wins round 2: `k_match_end` (winner_team 2).
6. Step through the intermission into warmup with the shootout fields cleared.

Assert the event kinds in order and the edits per step.

## Playtest steps

`P-MOD-60` (next free; PLAYTEST ends at P-MOD-59). Shootout rules on a listen host, with the known gaps of this plan.
- Setup: `./play --host` on map `drop`, server config `game_mode = shootout`, `time_limit_s = 20`. Three joiners with `./play --connect <host ip>`, from other machines or more windows. Two players per team, each picks a loadout and a spawn spot in warmup.
- Everyone types `/ready`.
- Correct:
  - After 3, 2, 1 and the ROUND banner, exactly one player per team stands in a spawn orb; the other two have no body.
  - Kill the enemy fighter: its next teammate appears at its own picked spot in a spawn orb ("YOU ARE UP NEXT" on its screen), and the killer keeps its position and damage.
  - Killing the last enemy shows ROUND WON / ROUND LOST by team, and the score goes up by one.
  - The scoreboard clock counts the 20 s bout down.
- Wrong:
  - more than one body per team in live;
  - a dead fighter back in the same round;
  - the survivor re-placed or healed when the enemy's replacement arrives;
  - the round ending while a team still has a teammate waiting.
- Expected until shootout-2 lands (not defects):
  - no armor drain after the bout clock;
  - dead players may pop into a body during the 5 s intermission;
  - at the next round start a fighter who survived keeps its damage;
  - the two front ladder players cannot spectate.

The drain playtest (`P-MOD-61`) belongs to shootout-2, where the drain first takes effect.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green on its own.

1. **Data headers, alone.** `unbound/game/game_mode.hpp`: shootout preset and comments as sketched. `unbound/state/match.hpp`: the four fields (include `<array>` and `<optional>`; both are already there). No other file. This is the step with the 671-target rebuild; keep it to these two files.
2. **Shootout leaf.** Add `src/unbound/rules/shootout.hpp|.cpp`, and the `:shootout` target in `src/unbound/rules/BUILD.bazel` with the deps named in Design. Test targets are the tester's. Nothing includes the leaf yet.
3. **Match API.** In `src/unbound/rules/match.hpp`: `DrainArmor` in `WorldEdit`, `SkipFighter` in `MatchAction`, `MatchContext::match_stats`, `ladderRounds`. In `match.cpp`: `applyMatchAction`'s visitor handles `SkipFighter` (refused for now), and `ladderRounds` is defined. `:match` gains deps `:shootout`, `//unbound/state:stats`, `//unbound/common:suit`. The build stays green. The only `WorldEdit` visitors are `GameServer::applyEdits` (`game_server.cpp:125`, an `if constexpr` chain without `else`, so it skips `DrainArmor`) and `match_test.cc`'s `sameEdit`, which compares with `operator==`; `DrainArmor` defines it. The only `MatchAction` visitor is `applyMatchAction`'s own chain in `match.cpp`, where `SkipFighter` gets an explicit branch that sets `accepted = false`.
4. **Ladder split.** In `match.cpp`, replace `roundBasedNow()` with a `ladderNow()` (`ladderRounds`) at every ladder rule listed in "Current state". Shootout then runs no ladder rules and no round end yet. Duel tests stay green.
5. **Shootout rules.** Implement rules 1–7 in `match.cpp`: round start in `beginRound`, the live step, the bout clock, intermission end, the warmup transition, `SetModeRules`, the line erasure, `SkipFighter` accepted. Rewrite the `stepMatch`, `applyMatchAction` and `phaseEndsNs` `\detail`s in `match.hpp` to match.

Steps 2 and 3 can swap; 4 needs 3; 5 needs 2–4. The plan touches no file of `PLAN-hand-carry-2b-put-away`, `PLAN-small-6-flag-reach-head-clearance` or `PLAN-small-7-steady-hand-roll` (animation and kinematics), so it can run in parallel with them, except step 1's full rebuild.

## Out of scope / follow-ups

- **PLAN-shootout-2-server** (next; `src/unbound/server/` only). Decisions already taken:
  - `GameServer::applyEdits` applies `DrainArmor` (armor −= amount, floored at 0).
  - `matchContext()` passes `&m_match_stats.match.base`.
  - `GameServer::skipFighter(id)` wraps `SkipFighter`.
  - `isDuelist` becomes ladder-only, so a shootout player's spectate request goes to `assignSpectator`.
  - `resetAgent` gains a silent gate `!shootoutBodyAllowed(match, id)`, after the elimination gate.
  - `GameHost`, on every `k_up_next` in shootout, gives the fighter a fresh body that replaces any body it has. The body is built from its last spawn request (loadout and spot through `selectSpawn`), with the factory's timed hold and `hold_until_release` false, and the joiner is sent a Welcome. With no request on record, or a `spawnRefusalFor`, the host calls `skipFighter` instead.
  - `respawnForLive` does not run in shootout.
  - Its playtest is `P-MOD-61`: the drain with `time_limit_s = 10`, both fighters' armor falling and the first to 0 replaced; and a survivor-fighter starting the next round fresh.
- **PLAN-shootout-3-client** (session, shell, ui). Decisions already taken:
  - A waiting shootout player (dead fighter, teammate not yet up, mid-round joiner) gets the spectator follow cameras on its team's fighter. M opens the spawn screen to change loadout and spot; the pick is sent as a spawn request the server records (`last_spawn_request`) and does not spawn.
  - `ui::wantsPromotionSpawn` asks for a spawn in shootout only in warmup.
  - `ui::isLocalDuelist` becomes ladder-only, so the button says "spectate".
  - The client mirrors `shootoutBodyAllowed` through one shared predicate in `//unbound/game` (rules cannot be reached from ui). Shootout-3 moves the predicate there, and `rules/shootout.hpp` forwards to it.
  - Open for the developer when that plan is made: whether the line ("next up") goes to clients in `MatchStateData` for a HUD.
- Local-play shootout (D8). Today a local `GameServer` without `GameHost` never spawns replacement fighters.
- Bots in shootout lines; depends on ISSUE 26-11-03-18 (D7).
- More than two teams (D2).
- Architecture note for the developer: `stepMatch`'s `\detail` and `MatchCall` keep growing with every mode. A per-mode split of `match.cpp` (ladder, shootout, continuous) behind one `stepMatch` would keep later modes (control, roughball) out of one 1100-line file.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (D2, D5, D6, unchanged preset, suit table), and the drain figures were recomputed per suit (500/1500/3500 at 100 ticks/s, 50 s).
- [x] Every "Current state" claim is cited from code read for this plan (file:line where it matters).
- [x] No geometric or manoeuvre premise; derived data checked: none.
- [x] P-MOD-60 is free (PLAYTEST ends at P-MOD-59; no plan claims it); issues 26-08-04-10 and 26-11-03-18 exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge outside `scripts/dependency_rules.txt`; `shootout` never includes `match.hpp`.
- [x] Blast radius filled in; the 671-target header is step 1 alone with no API change; about 7 files.
- [x] Simulation invariants hold: `stepWorld` untouched; the rules are pure and integer-only; the draw is a deterministic hash of the tick, not an RNG.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
