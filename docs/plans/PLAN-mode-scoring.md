# PLAN-mode-scoring: Warmup-free scores, duel sets and maps with forfeit, TDM team lives

Status: ready
Pair: normal
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 3 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen), section "Scoring for the modes"
Concept sources: guidance/unbound - gametypes.csv rows ",ctf,""first things first: the bread-and-butter mode in unbound; will ship with 5v5 mode, 9v9 (including (planned) few vehicles)""", ",general,core mechanics as usual. overtime when current play might still change result (i.e. one deciding flag is held) and if draw", ",no-item maps (duel-mode),""round-based gameplay, you have to do with what you spawn""", ",tdm,""imho a not too competetive mode, more for fun's sake""", ",general,""each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double""". Accepted deviation (developer decision in planning): TDM has team lives only (no spare lives per player, no flag); the developer records it as guidance/deviation-tdm-team-lives.md (human-owned, not part of this plan's diff).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The three test modes score the way the design asks: warmup frags never carry into the live match; a duel is sets of one-life rounds (first to 6 round wins), the set winner stays, a map is 5 sets or a 20-minute clock, and a duelist may forfeit during warmup; TDM is team lives (50 by default) where each death in live costs one and a team with no lives and nobody alive loses. Each map end produces the map summary PLAN-match-stats builds, so the summary screen (next plans) has its trigger in every mode.

## Scope

- In:
  - Warmup -> live resets team scores to the mode's starting scores and returns CTF flags home (closes ISSUE 26-10-17-06).
  - `ScoringKind::k_lives`; TDM preset uses it with `score_limit` = lives per team (50) and untimed sudden death (`overtime_min` -1).
  - TDM: a death in live costs the victim's team one life (never below 0); a team with 0 lives and no body is out; at most one team left ends the match; the time limit compares standings (lives + bodies) and a tie goes to sudden death; a respawn of a team with 0 lives is refused (server-authoritative) with a private line; the client shows "no lives left" and publishes no spawn.
  - Duel: preset `score_limit` 6 (round wins per set), new `ModeRules::match_limit` (5 sets per map) and `map_time_limit_s` (1200 s); the map level in `MatchState`; `MatchEventKind::k_map_end`; the map verdict (most set wins, tie to the higher ladder place, tied duelists play the set out); after the map's intermission the map resets.
  - Duel forfeit: `MatchAction Forfeit` (warmup only, a duelist moves to the ladder's back); reached by F8 / the M-screen spectate button (labelled "forfeit" for a duelist) and by `/forfeit`; refused outside warmup with a private line.
  - Banners "MAP WON" / "MAP OVER"; the duel map clock shown through the existing phase clock.
  - `GameServer` builds the `k_map` summary on `k_map_end`.
  - Config keys `match_limit`, `map_time_limit_s`.
- Out (non-goals and follow-ups):
  - Spare lives per player and the TDM flag (CSV row; deviation accepted).
  - Suit limits (PLAN-suit-limits) and anything drawn from the summary (PLAN-match-summary-screen).
  - Bots respawning (they do not respawn after death today; unchanged), team balance (ISSUE 26-08-04-09).
  - A dedicated forfeit key; the HUD showing set wins (summary screen plan).
  - Map rotation: a finished map restarts on the same map, as a finished match does today.

## Current state

- `unbound/game/game_mode.hpp`: `ModeRules`, `rulesFor` (duel: k_rounds, round-based, score_limit 10, time_limit 0; tdm: k_kills, score_limit 50, time 600, overtime_min 0; ctf: k_captures, score_limit 5, time 1800, overtime_min 5), `ScoringKind {k_none, k_kills, k_rounds, k_captures}`.
- `unbound/state/match.hpp`: `MatchState` (phase clock, `team_scores`, `queue` = the ladder, `eliminated`, `match_over`, `match_winner`, overtime fields).
- `src/unbound/rules/match.hpp/.cpp`: `stepMatch` (scoring step 5 banks in every phase; `advanceClock`: warmup -> `beginRound`; live round-based -> `endRoundIfDecided`; live continuous -> score limit / time limit / overtime; intermission -> next round or the finished-match transition with `rotateQueue(match_winner)`), `applyMatchAction` (variant `MatchAction`), `phaseEndsNs`. `rules/overtime.hpp`: `scoresTied`, `overtimeVerdict` (CTF flag-aware).
- After PLAN-match-stats: continuous match ends announce `k_match_end`; `GameServer::matchSummaries()` builds a `k_map` summary per continuous `k_match_end` and a `k_match` summary per round-based one, and empties the map table after a `k_map` summary.
- Spawning: `GameServer::resetAgent` silently refuses a spectator and an eliminated duelist (`game_server.cpp` ~line 470); `addAgent` is the first spawn. Host paths: `GameHost` `k_spawn_request` (`game_host.cpp` ~588), `respawnLocal` (ego), `spawnPromoted`; local play `app/session.cpp` (~line 1873). Bots are placed by world rebuilds (`spawnBots`), never respawned.
- Spectate: `TeamRequestKind::k_spectate` -> `GameHost` -> `GameServer::assignSpectator` (team k_spectator_team, body removed, the ladder place kept, so the next warmup promotion re-slots a duelist). Shell side: F8 and the funnel panel's spectate button (`app/shell_panels.cpp` `drawFunnelPanel`, label `ui::k_spectate_key_hint + ": spectate"`).
- Chat commands: `server/chat_commands.hpp` `runChatCommand` (pure; `ServerCommand` variant in `server_command.hpp`), executed by the session mains in `app/session.cpp` (~748 host, ~1453 local). Private lines: `GameHost::deliverPrivateChat`.
- Config: `config/game_config.hpp` mode fields, `config/game_config_fields.cpp` descriptors, `config/game_config.cpp` `modeRulesFromConfig` (0 keeps the preset), `configs/default.server.cfg`.
- Banners: `render/visuals.hpp` `matchBannerFor`; event log `ui/event_log.hpp`; match event decode range check `net/messages.cpp` (`kind > k_overtime` throws).
- Issues: closes 26-10-17-06 (delete the file and its `ISSUE 26-10-17-06` link in `rules/match.cpp`). Touches 26-09-28-23 (overtime gaps; unchanged), 26-08-04-10 (modes; item (a) "tdm is playable" stays true).

## Design

### Modules touched

`unbound/game/game_mode.hpp`, `unbound/game/match_event.hpp`, `unbound/state/match.hpp`, `src/unbound/rules/match.hpp/.cpp`, new `src/unbound/rules/spawn_gate.hpp/.cpp` (target `//src/unbound/rules:spawn_gate`, deps `:match`, `//unbound/state:match`, `//unbound/state:world`, `//unbound/game:game_mode`, `//src/unbound/world` for `k_team_names`), `src/unbound/server/game_server.*`, `src/unbound/server/game_host.*`, `src/unbound/server/server_command.hpp`, `src/unbound/server/chat_commands.*`, `src/unbound/net/messages.cpp` (decode range), `src/unbound/render/visuals.hpp`, `src/unbound/ui/join_flow.hpp` (helpers), `src/unbound/shell/funnel.*`, `src/unbound/app/shell_panels.cpp`, `src/unbound/app/session.cpp`, `src/unbound/config/*`, `configs/default.server.cfg`, `docs/KEYS.md` is not changed (F8 keeps its key; its effect for a duelist is described in the panel label). No new package edge (`rules -> world` exists).

### Numbers

| What | Value | Source |
|---|---|---|
| duel `score_limit` (round wins per set) | 6 | backlog draft "score limit for a round (default to 6 (aka best of 10))"; developer: round = one life, set = first to 6 |
| duel `match_limit` (sets per map) | 5 | backlog draft "round limit is 5 by default"; developer: counts sets |
| duel `map_time_limit_s` | 1200 | developer decision (20 min map, no round timeout; duel `time_limit_s` stays 0) |
| tdm `score_limit` (lives per team) | 50 | backlog draft "live per team limit (default 50)" |
| tdm `overtime_min` | -1 | developer decision: a tie at the time limit goes to untimed sudden death |
| ctf `score_limit` 5 and overtime | unchanged | backlog draft "capture limit (default 5) ... overtime mechanism (should already be in place)" |

### Rules (what stepMatch and applyMatchAction do, in addition to today)

- Starting scores (`startingScores(rules)`): k_lives -> `score_limit` for teams 1..team_count, 0 elsewhere; any other scoring -> all 0. Applied at `SetModeRules`, at intermission -> warmup, and when warmup goes live. Warmup going live in a continuous mode also emits `ResetFlags`.
- k_lives, phase live (the phase before this step): each DeathEvent whose victim's team (`teamOf`) is in [1, team_count] lowers that team's score by 1, never below 0. Nothing else banks. The score-limit check is skipped for k_lives. Team t is out when `team_scores[t] == 0` and no body of the working roster is on t. When at most one team in [1, team_count] is not out, the match ends (`k_match_end`, winner = the team not out, 0 if none).
- k_lives standings: `standing(t) = team_scores[t] + bodies on t` for a team with `teamPopulation > 0`, else 0. The time limit asks `overtimeVerdict` with the standings as scores and no carried flags; sudden death ends on the first step the standings are not tied; the continuous `k_match_end` winner for k_lives is the unique top standing (0 if shared).
- Map level (round-based modes with `match_limit > 0` or `map_time_limit_s > 0`; with both 0 nothing below happens): on each round-based `k_match_end` (not slice wars' capture): `matches_played += 1`, `match_wins[winner] += 1` (winner != 0). Then the map ends when `map_deciding`, or `matches_played >= match_limit > 0`: ask `mapVerdict`; a decided verdict ends the map; a play-out verdict sets `map_deciding` (the next set ends the map). The map clock (`map_time_limit_s > 0`, elapsed `now - map_start_tick`, any phase, not `map_over`, not `map_deciding`) asks `mapVerdict` the same way; when it decides during a live round, that round ends first with `k_round_end` (subject 0, winner_team 0, no score) and no set end; in warmup or intermission the phase restarts as intermission. Ending the map: `map_over`, `map_winner`, `k_map_end`, phase intermission (or kept as the intermission the set end entered), `match_over = true` and `match_winner = map_winner` (so the ladder rotation keeps the map winner at the front). The intermission -> warmup transition after a map end also resets the map (`matches_played` 0, `match_wins` cleared, `map_over`/`map_deciding` false, `map_winner` 0, `map_start_tick = now`).
- Forfeit: accepted iff round-based, phase warmup, and the agent is a duelist (one of the first team_count ladder entries). Effect: the agent moves to the ladder's back; nothing else (the warmup promotion of the next step re-slots, removes the forfeiter's body by its AssignSpectator and announces k_up_next for the newcomer). Refused: `accepted` false, next == prev.

### Public API sketch

`unbound/game/game_mode.hpp`:

```cpp
/// \brief How a score_limit is reached.
/// \detail k_lives: `team_scores` hold each team's lives left; score_limit is the lives a team
///   starts a live phase with; deaths in live lower them (rules/match.hpp).
enum class ScoringKind : std::uint8_t { k_none, k_kills, k_rounds, k_captures, k_lives };

struct ModeRules {
    // ... existing fields ...
    /// Round-based modes: matches (duel sets) per map; 0 = no limit. Preset: 5 for k_duel, 0 for
    /// every other mode.
    std::uint32_t match_limit = 0;
    /// Round-based modes: seconds the map runs before mapVerdict decides it; 0 = no map clock.
    /// Preset: 1200 for k_duel, 0 for every other mode.
    std::uint32_t map_time_limit_s = 0;
};
```

`rulesFor`: k_duel `score_limit` 6, `match_limit` 5, `map_time_limit_s` 1200; k_tdm `scoring` k_lives, `score_limit` 50, `overtime_min` -1. Every other preset unchanged.

`unbound/game/match_event.hpp`:

```cpp
    k_map_end = 14,
///   k_map_end      subject = the map winner (0 = none), winner_team = its team record at the
///                  event, value = its match wins this map, round_index = the current index
```

`unbound/state/match.hpp` (`MatchState`, new members):

```cpp
    TickPoint map_start_tick = tickFromNanos(0);  ///< the tick the current map began
    std::uint32_t matches_played = 0;             ///< matches (duel sets) finished this map
    std::map<std::uint64_t, std::uint32_t> match_wins;  ///< agent id -> matches won this map
    bool map_over = false;        ///< the current intermission ends the map
    std::uint64_t map_winner = 0;
    bool map_deciding = false;    ///< mapVerdict asked to play the current set out
```

`src/unbound/rules/match.hpp`:

```cpp
/// \brief Match action: a duelist gives up its slot during warmup (rules in stepMatch's
///   "Forfeit"); refused (accepted false, nothing changes) unless the mode is round-based, the
///   phase is warmup and the agent is one of the first team_count ladder entries.
struct Forfeit {
    std::uint64_t agent_id = 0;
};
using MatchAction = std::variant<SetModeRules, AssignTeam, AssignSpectator, AssignAutoTeam,
                                 ChooseAutoTeam, JoinQueue, LeaveQueue, RecordTeam, ForgetAgent,
                                 Forfeit>;

/// \brief The scores a phase starts with: for ScoringKind::k_lives, rules.score_limit at every
///   index in [1, team_count] and 0 elsewhere; for every other kind all 0. Pure.
[[nodiscard]] std::array<std::int64_t, k_max_teams + 1> startingScores(ModeRules const& rules);

/// \brief Each team's standing in a k_lives match: team_scores[t] plus the bodies in `world` on
///   t, for t in [1, team_count] with teamPopulation(match, world, t) > 0; 0 for every other
///   index. Pure.
[[nodiscard]] std::array<std::int64_t, k_max_teams + 1> livesStandings(MatchState const& match,
                                                                      WorldState const& world);

/// \brief The verdict on a map: decided with a winner, or play the current set out.
struct MapVerdict {
    bool play_out = false;      ///< the tied leaders are all current duelists
    std::uint64_t winner = 0;   ///< meaningful when !play_out (0 = nobody: no candidates)
};

/// \brief Who wins the map now.
/// \detail Candidates: every agent in `match_wins` plus every ladder entrant (0 wins when absent).
///   Leaders: the candidates with the most wins. One leader -> it wins. Several, all among the
///   first team_count ladder entries (the current duelists) -> play_out. Otherwise the leader
///   with the lowest ladder index wins; leaders not on the ladder rank after every entrant, lower
///   agent id first. No candidates -> winner 0. Pure.
[[nodiscard]] MapVerdict mapVerdict(MatchState const& match);
```

`stepMatch`'s `\detail` is rewritten where it changes (keep every other sentence):
- Step 5: "ScoringKind::k_kills banks every non-self kill into teamOf(killer) ... k_captures banks every k_captured ...; both bank in every phase (warmup and intermission included); the warmup -> live transition resets the scores to startingScores. k_lives: in live only, each DeathEvent whose victim's team is in [1, team_count] lowers that team's score by 1, never below 0."
- Warmup bullet: "Goes live ... (see round start); a continuous mode first resets team_scores to startingScores(rules) and emits ResetFlags; a round-based mode resets them when the match's first round starts from warmup."
- Live continuous bullet: "k_lives: the score-limit check does not apply; the match ends (k_match_end winner = the team not out, else 0) once at most one team in [1, team_count] is not out (score 0 and no body on it in the working roster); the time limit, sudden death and the k_match_end winner read livesStandings instead of team_scores, with no carried flags."
- Round-based bullet: the map rules of this plan's "Rules" section, verbatim in substance, including the k_map_end event and the map reset at intermission -> warmup after a map end.
- SetModeRules (applyMatchAction): also `team_scores = startingScores(rules)`, `map_start_tick = now`, `matches_played` 0, `match_wins` cleared, `map_over`/`map_deciding` false, `map_winner` 0.
- Forfeit (applyMatchAction): the Forfeit rule above.

`phaseEndsNs` (`\detail` addition): "Live, round-based, with time_limit_s == 0 and map_time_limit_s > 0 and neither map_over nor map_deciding: the map clock's end, `map_start_tick + map_time_limit_s` (never before now); map_deciding gives 0."

`src/unbound/rules/spawn_gate.hpp`:

```cpp
/// \brief Why the server refuses to give an agent a body now.
enum class SpawnRefusalKind : std::uint8_t { k_no_lives };

struct SpawnRefusal {
    SpawnRefusalKind kind = SpawnRefusalKind::k_no_lives;
    std::uint8_t team_id = 0;
};

/// \brief Whether `agent_id`, recorded on `team_id`, may not get a body now.
/// \detail k_no_lives: rules.scoring == k_lives, phase k_live, team_id in [1, team_count],
///   team_scores[team_id] == 0 and `agent_id` has no body in `world` (a living agent's re-spawn
///   in place is never refused). Otherwise nullopt. Pure.
[[nodiscard]] std::optional<SpawnRefusal> spawnRefusal(MatchState const& match,
                                                       WorldState const& world,
                                                       std::uint64_t agent_id,
                                                       std::uint8_t team_id);

/// \brief The private line for a refusal: k_no_lives -> "no lives left for <TEAM>" with <TEAM>
///   = k_team_names[team_id] (world/team_palette.hpp). Pure.
[[nodiscard]] std::string spawnRefusalLine(SpawnRefusal const& refusal);
```

`src/unbound/server/game_server.hpp`:

```cpp
    /// \brief spawnRefusal(match(), state(), agent_id, teamOf(agent_id)).
    [[nodiscard]] std::optional<SpawnRefusal> spawnRefusalFor(std::uint64_t agent_id) const;

    /// \brief Applies Forfeit{agent_id}; returns whether it was accepted.
    [[nodiscard]] bool forfeit(std::uint64_t agent_id);

    /// \brief Whether `agent_id` is one of the first team_count ladder entries of a round-based
    ///   mode (a current duelist).
    [[nodiscard]] bool isDuelist(std::uint64_t agent_id) const;
```

`resetAgent`'s `\detail` gains: "A third silent gate after the spectator and elimination gates: spawnRefusalFor(agent_id) has a value -> nothing changes." `matchSummaries()`'s `\detail` becomes: "One per k_match_end and k_map_end of the tick, in event order: a round-based k_match_end -> kind k_match (match table, no awards); a continuous k_match_end or a k_map_end -> kind k_map (map table, awards; winner from that event); after a k_map summary the map table is emptied."

`src/unbound/server/game_host.hpp`:

```cpp
    /// \brief A forfeit request from `agent_id` (the ego included): GameServer::forfeit; refused
    ///   -> deliverPrivateChat(agent_id, {k_forfeit_refused_line}). Returns whether accepted.
    bool requestForfeit(std::uint64_t agent_id);
```

with `inline constexpr std::string_view k_forfeit_refused_line = "forfeit is possible during warmup";` in `server/game_host.hpp`. A `k_team_request` of kind `k_spectate` from a joiner with an id for which `isDuelist` holds calls `requestForfeit` instead of `assignSpectator`; `requestLocalSpectate` does the same for the ego. A `k_spawn_request` (not reserve_only) from a joiner with an id, and `respawnLocal`, with `spawnRefusalFor` set deliver `spawnRefusalLine` privately and skip `resetAgent` (the reservation marker is still recorded and broadcast as today). The local-play main does the same check before its `resetAgent` and publishes the line as a server chat line (`ChatLine{k_server_chat_agent_id, ChatScope::k_all, line}` through `publishChatLine`).

`src/unbound/server/server_command.hpp` / `chat_commands.hpp`:

```cpp
/// \brief Give up the sender's duel slot during warmup (`/forfeit`).
struct ForfeitCommand {
    std::uint64_t agent_id = 0;  ///< the sender
};
```

`runChatCommand` `\detail` gains: "- "forfeit": any args ignored; yields ForfeitCommand{sender} and no reply lines (the executor answers a refusal)." Both session mains execute it: host `requestForfeit(agent_id)`; local `server.forfeit(agent_id)` and, when refused, publish `k_forfeit_refused_line` as a server chat line.

`src/unbound/ui/join_flow.hpp`:

```cpp
/// \brief Whether the local player is a current duelist: `match.round_based` and
///   `match.local_agent_id` is among the first `match.team_count` entries of `match.queue`. Pure.
[[nodiscard]] bool isLocalDuelist(MatchViewState const& match);

/// \brief The spectate button's action word: "forfeit" when isLocalDuelist(match), else
///   "spectate". Pure.
[[nodiscard]] std::string_view spectateActionWord(MatchViewState const& match);

/// \brief Whether `team` has no lives left: rulesFor(match.mode).scoring == k_lives,
///   match.phase == k_live, team in [1, match.team_count] and match.team_scores[team] == 0. Pure.
[[nodiscard]] bool teamOutOfLives(MatchViewState const& match, std::uint8_t team);
```

Shell (`shell/funnel.*`): the spectate command (F8 or the panel button) for a local duelist issues the spectate TeamRequest without setting the funnel's `watching` (the server's promotion moves the player to spectators, which the funnel already follows); `confirmRespawn` publishes nothing while `ui::teamOutOfLives(view.match, team)` for the funnel's team and the view has no body (add the `SessionView const&` parameter if the function cannot reach the frame's view). `drawFunnelPanel`: the spectate button reads `k_spectate_key_hint + ": " + spectateActionWord(match)`; when `teamOutOfLives` for the funnel's team and there is no body, one line "No lives left: watching until the match ends" above the loadout heading (thread `MatchViewState const&` into `drawFunnelPanel`).

`src/unbound/render/visuals.hpp`: `MatchBannerKind::k_map_won`, `k_map_over`; `k_map_end` -> subject is the viewer: `{k_map_won, k_banner_good_color, "MAP WON"}`, else `{k_map_over, k_banner_neutral_color, "MAP OVER"}`. `ui/event_log.hpp`: `k_map_end` -> nullopt (like `k_match_end`). `net/messages.cpp` decode accepts kinds up to `k_map_end`.

Config: `GameConfig::match_limit` (int, default 0, IntField -1..100) and `map_time_limit_s` (int, default 0, IntField -1..86400), server domain, beside `score_limit`; `modeRulesFromConfig`: > 0 overrides, -1 sets 0 (off), 0 keeps the preset. Both keys in `configs/default.server.cfg` with value 0.

## Acceptance criteria

1. In tdm, ctf, arena, control and roughball, kills or captures made in warmup are not in `team_scores` once the phase is live; a flag carried at go-live in ctf is home on the first live tick. In duel, warmup kills never score (unchanged).
2. Preset values: duel 6 / 5 / 1200 s / time_limit 0; tdm k_lives / 50 / overtime -1; ctf unchanged; config keys override, -1 turns `match_limit`/`map_time_limit_s` off, 0 keeps the preset.
3. TDM: each death in live of a team member lowers that team's lives by one, never below 0; warmup deaths cost nothing; bodies alive at go-live are free; a mid-match joiner's first body is free.
4. TDM: a respawn request of a player whose team has 0 lives produces no body (joiner, listen-host ego and local play) and one private line "no lives left for <TEAM>"; a living player's in-place re-spawn is never refused.
5. TDM: the match ends with `k_match_end` naming the remaining team when the other has 0 lives and no body; at the time limit the higher standing wins; equal standings enter sudden death, which ends with the first standing change that breaks the tie.
6. Duel: a set ends at 6 round wins; the set winner stays at the ladder's front and the loser goes to the back (unchanged rotation); the 5th set end ends the map with `k_match_end` then `k_map_end`; the map winner is the player with most set wins; a tie goes to the higher ladder place; a tie between the two current duelists plays one more set, whose winner wins the map.
7. Duel map clock: after `map_time_limit_s` the map ends at once by `mapVerdict` (a live round ends as a draw first), or plays the set out on a duelist tie; the HUD's phase clock counts the map clock down during live rounds.
8. After a map end's intermission: set counts and map clock restart, the ladder keeps the map winner at the front, and `GameServer` has produced exactly one `k_map` summary for that map (plus the `k_match` summary of its last set when the map ended by a set).
9. Forfeit: during warmup a duelist's F8, its M-screen button ("F8: forfeit") or `/forfeit` puts it at the ladder's back and the next entrant takes the slot (with k_up_next); during live or intermission nothing changes and the player gets "forfeit is possible during warmup"; a non-duelist's F8 is unchanged.
10. The banner shows "MAP WON" to the map winner and "MAP OVER" to everyone else.
11. ISSUE 26-10-17-06 is deleted with its code link; `KillsBankDuringWarmup`/`CapturesBankDuringWarmup` now assert the go-live reset (scores still bank during warmup).
12. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `startingScores`: k_lives with team_count 2 and 3 (lives at each numbered index, 0 at index 0 and past team_count); every other scoring kind all 0.
- `livesStandings`: lives plus bodies; a team with population 0 reads 0; index 0 always 0.
- `mapVerdict`: one leader; two leaders who are the current duelists (play_out); two leaders, one waiting (higher ladder place wins); a leader who left the ladder ranks after entrants; nobody has wins (ladder front-most leader, or play_out when only the two duelists are candidates); no candidates (winner 0).
- `stepMatch` (rules match tests, hand-built worlds and events):
  - Go-live: scores reset per scoring kind; continuous modes emit ResetFlags; round-based modes keep the round score rule.
  - k_lives: a death in live costs one; at 0 stays 0; a warmup death costs nothing; a team-0 or spectator victim costs nothing; elimination end (winner and a both-out draw); time limit with unequal and equal standings; sudden death ending when a death breaks the tie; the score-limit check never ends a k_lives match at go-live.
  - Duel map: set count end; play-out then decided; map clock during live (k_round_end draw, k_map_end), during warmup and during intermission; map reset after the intermission; `match_limit` 0 and `map_time_limit_s` 0 disable each trigger; slice wars and shootout unchanged (their existing tests stay green).
  - Forfeit (applyMatchAction): accepted in warmup for either duelist; the next step promotes the next entrant with k_up_next and spectates the forfeiter; refused in live, in intermission, for a waiting entrant, in a continuous mode.
  - `phaseEndsNs`: duel live with the map clock; `map_deciding` gives 0; a mode with `time_limit_s` > 0 keeps its round clock.
- `spawnRefusal` / `spawnRefusalLine`: each condition of the `\detail` toggled alone; the line text.
- `GameServer`: `resetAgent` refused at 0 lives in live, allowed in warmup and for a living agent; `forfeit`, `isDuelist`; a duel map ending by sets produces `k_match` then `k_map` summaries in that order; a map ending by the clock produces only `k_map`.
- `runChatCommand`: "/forfeit" and "/forfeit x" yield ForfeitCommand with the sender, no lines.
- `GameHost` (net session over `LoopbackLink`): a duelist joiner's spectate request in warmup forfeits, in live it gets the private line and keeps its slot and body; a TDM joiner at 0 lives gets the line and no body.
- `ui::isLocalDuelist`, `spectateActionWord`, `teamOutOfLives`: each input class (not round-based, local not in the first slots, local in a slot; scoring kinds; phases; team bounds).
- `matchBannerFor`: k_map_end for the subject and for anyone else.
- Config: `modeRulesFromConfig` for -1, 0, N on both keys; `default_config_files_test` stays green with the two keys in the default file.
- Smoke scenario (server test through `GameHost`): duel with `score_limit` 1, `match_limit` 2, `warmup_s` 1, `intermission_s` 1, three joiners A, B, C; A beats B (set 1, A stays, B to the back), C forfeits during warmup (B takes the slot), A beats B again: the map ends with `k_map_end` subject A, value 2, and the joiners receive one `k_map` summary.
- Do not test: the preset numbers beyond their documented relation to config (each mode's values are pinned once in the preset test), banner colours, panel layout.

## Playtest steps

- P-MODE-xx (TDM lives): `./play` local, server keys `game_mode = tdm`, `score_limit = 2`, `warmup_s = 5`, `time_limit_s = 120`, `bots = 3`, `bot_team = 2`, map `drop`. Join team 1. After go-live, kill two bots: the score row shows team 2 at 0 lives; kill the third: "MATCH WON". Restart; let a bot kill you three times (respawn delay default): the third death leaves your team at 0 and the funnel shows "No lives left: watching until the match ends"; the spawn button does nothing. Wrong: lives drop in warmup, the counter goes negative, you respawn at 0 lives.
- P-MODE-xx (Duel set, map and forfeit): one machine, `./play --host` with `game_mode = duel`, `score_limit = 2`, `match_limit = 2`, `warmup_s = 10`, and two `./play --connect 127.0.0.1` clients (three players). Win a set as the host: the loser goes to the back, the third player is promoted. In the next warmup press F8 as a duelist: the M screen showed "F8: forfeit"; the next player takes the slot and you watch. Press F8 during a live round: the chat shows "forfeit is possible during warmup" and you keep playing. Finish the map: "MAP WON" for the winner, "MAP OVER" for the rest; the next warmup starts at 0 sets. Set `map_time_limit_s = 60` and stall: after a minute the map ends as described in acceptance criterion 7.
- P-MODE-xx (CTF warmup flag): `game_mode = ctf`, `warmup_s = 20`; grab the enemy flag in warmup and hold it through go-live: it returns home and the score is 0:0.

## Sequencing

1. `game_mode.hpp` (`k_lives`, new fields, presets) + `match_event.hpp` (`k_map_end`) + `match.hpp` state fields + decoder range + preset tests. Builds alone (no logic reads the new fields yet).
2. `rules/match`: `startingScores`, go-live reset, k_lives scoring and end, standings, time-limit and sudden death for k_lives + tests; close ISSUE 26-10-17-06.
3. `rules/match`: map level, `mapVerdict`, map clock, `phaseEndsNs` + tests.
4. `rules/match`: `Forfeit` action + tests.
5. `rules/spawn_gate` + tests; `GameServer` (`spawnRefusalFor`, the `resetAgent` gate, `forfeit`, `isDuelist`, the `k_map_end` summary rule) + tests.
6. Config keys + `modeRulesFromConfig` + default file + tests.
7. `GameHost` (spectate-as-forfeit, `requestForfeit`, spawn refusal lines), `ForfeitCommand` and `/forfeit` parsing, session mains (command execution, local spawn refusal line) + net session tests.
8. Banner and event log; `ui` helpers; shell spectate and confirm gates; funnel panel label and line.
9. Smoke scenario.
Each step builds and passes on its own. Needs PLAN-match-stats landed (summaries, continuous `k_match_end`). Not parallel with PLAN-suit-limits (both edit `game_mode.hpp`, `GameServer::resetAgent`, `GameHost` spawn handling, `rules/spawn_gate`).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold: no sim change; all rules are server-side between ticks or in the pure match stepper.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
