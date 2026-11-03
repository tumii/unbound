# PLAN-match-rules-1-scores-and-local-respawn: a teamless match ends on one player's kills; a local respawn keeps the match

Status: ready
Pair: normal (a rule change inside `stepMatch` plus a field on the shared `MatchState`, and the local-play thread's respawn path rewritten onto a new leaf; no wire, no `stepWorld`, no threading change)
Backlog source: docs/backlog/fix-match-rules-and-lives.md, verbatim goal: "A match ends when the mode says so, and lives and suit caps hold for everyone, in local play too." This is part 1 of 2. Part 2 (`PLAN-match-rules-2-spawn-gate-and-flags`, not written yet) takes 26-10-29-02, 26-10-29-03, 26-10-28-13, 26-10-28-14 and 26-10-29-08.
Developer decisions (planning session): split the draft into two plans; in local play only the ego gets a new body at its respawn, and dead bots stay down as they do under `--host` ("Same as host: bots stay down"). Part 2's decisions are recorded there.
Concept sources: `guidance/unbound - gametypes.csv` rows ",arena/duelling/shootout,second column of competetive play: 1v1 - there will be item- and no-item-maps and a team mode" and ",tdm,""each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double""". The arena preset's "first to score_limit kills" is `unbound/game/game_mode.hpp` `rulesFor(k_arena)`. No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows. The tdm row's per-player spare lives and double-scoring flag are not in the game and not in this plan (follow-ups).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A teamless match (arena: `team_count == 0`, `ScoringKind::k_kills`) ends when one player's kills reach `score_limit`, and that player is the announced winner. Today all players' kills add up in one bucket. A local-play death and respawn (`./play` without `--host`/`--connect`) re-bodies only the ego in place. Today it rebuilds the whole server and restarts the match: warmup again, lives refilled, bots revived. With both fixed, the v0 modes behave the same locally and hosted, so team-lives playtests no longer need `--host`.

## Scope

- In:
  - Per-agent kill tally in `MatchState` for teamless `k_kills`. The teamless score limit reads that tally, and the score-limit `k_match_end` names the agent who reached it.
  - `GameServer::tick` names the top scorer only when `stepMatch` left the subject 0.
  - Teamless `k_lives` defined: lives never end the match.
  - New leaf `app/local_respawn` (`respawnLocalEgo`): local play's ego respawn in place through `selectSpawn`, the spawn gate and `GameServer::resetAgent`.
  - `app/session.cpp`'s local-play respawn branch uses it and stops rebuilding the world.
  - Closes issues 26-10-28-12, 26-10-29-01, 26-10-29-00, 26-08-04-12.
- Out:
  - Anything in part 2: lives on first spawns, team-0 first bodies, flags at go-live, the match-stats nits.
  - Respawning dead bots in local play or on the host. The orchestrator files the issue when this lands (see follow-ups).
  - A per-player score on the HUD or the wire (`MatchStateData` is unchanged).
  - Kill tallies following a rejoining player (a new agent id starts at 0).
  - The tdm row's spare lives and double-scoring flag.
  - Routing local play through `GameHost`.
  - Changing `team_scores[0]` banking (it keeps banking as today).

## Current state

- `unbound/state/match.hpp` `MatchState`: `team_scores` (index = team id, 0 = FFA bucket), `teams`, `queue`, … No per-agent score. `//unbound/state:match`.
- `src/unbound/rules/match.hpp` `stepMatch` Doxygen bullet 5: "ScoringKind::k_kills banks every non-self kill into teamOf(killer) (team 0 for a teamless mode)". Bullet "live, continuous": "a team score >= score_limit … ends the match". "Ending a continuous match": "stepMatch holds no per-player score, so it leaves the subject 0 even for a teamless mode; GameServer::tick names the top scorer there."
- `src/unbound/rules/match.cpp`:
  - `MatchCall::step` banks kills into `m.team_scores[teamOf(m, e.killer)]` (link `// ISSUE 26-10-28-12`).
  - `MatchCall::advanceClock`'s live continuous branch checks `std::ranges::any_of(m.team_scores, … >= score_limit)`, so the FFA bucket ends the match.
  - `MatchCall::livesRemainingTeam` (link `// ISSUE 26-10-29-01`) counts teams `1..team_count`. With `team_count == 0` no team stands, it returns 0, and `endContinuousMatch(0)` fires on the first live step.
  - `team_scores = startingScores(...)` is written in three places: `SetModeRules`, `goLive`, and the intermission -> warmup transition.
  - `endContinuousMatch` pushes `k_match_end` with subject 0.
- `src/unbound/server/game_server.cpp` `GameServer::tick`: for every `k_match_end` of a continuous teamless mode it sets `event.subject_agent = matchTopScorer()` unconditionally (`scoreFor` over `m_match_stats.match.base`, so the damage term can pick a non-killer). This is documented in `game_server.hpp` at `matchEvents()` ("For a continuous match of a teamless mode (team_count 0) tick() sets that k_match_end's subject to the top scorer …").
- `src/unbound/app/session.cpp`, local-play thread (around the `RespawnRequest const respawn = respawn_buffer->read();` block):
  - An accepted respawn calls `makeWorld(...)` with every bot and constructs `server = GameServer(...)`.
  - It then calls `session_view.resetRounds()`, `clearMatchSummaries()`, `server.setModeRules(mode_rules)` (back to warmup, scores refilled), `scheduled_explosions.clear()` and `rebuild_client()`. Link `// ISSUE 26-10-29-00`.
  - A preceding `else if` refuses through `server.spawnRefusalFor` and prints `spawnRefusalLine`.
  - `session_constraint` is re-pointed at `respawn.slice` when clamped.
- The listen host does it right: `GameHost::respawnLocal` (`src/unbound/server/game_host.cpp`) runs `selectSpawn` with the ego's team and the zone owners, rebuilds the spawn through the factory on relocation, refuses via `spawnRefusalFor`, then `m_server.resetAgent(k_ego_agent_id, spawn)`. The host never revives bots: `resetAgent` is called only for humans and the tutorial.
- `GameServer::resetAgent` (`game_server.hpp`) already carries the pouch record, applies the team, and silently skips a spectator, an eliminated agent and a refused spawn. `GameServer::setConstraint` re-clamps between ticks.
- Issues closed here:
  - `docs/issues/high-26-10-28-12-ffa-score-limit-sums-kills.md`
  - `docs/issues/low-26-10-29-01-lives-without-teams.md`: unreachable from config today, because `modeRulesFromConfig` keeps the preset's `team_count` when the key is 0. The rule is defined anyway.
  - `docs/issues/high-26-10-29-00-local-respawn-restarts-match.md`
  - `docs/issues/low-26-08-04-12-local-play-respawn-rebuild.md`: (a) selectSpawn bypass, (b) bot pouches, (c) rebuild at death. All three end with the in-place respawn. Its link is `src/unbound/rules/spawn_state.hpp` `/// \todo ISSUE 26-08-04-12 …`.
- STATUS "Game modes, match flow" describes `MatchState` and the modes; PLAYTEST P-MOD-29 and P-MOD-31 name 26-10-28-12 and 26-10-29-00.

## Design

- Modules: `//unbound/state` (one field), `rules` (`match`), `server` (`game_server`, one condition and its Doxygen), `app` (new `local_respawn` leaf, `session.cpp`). New target `//src/unbound/app:local_respawn` and `:local_respawn_test`. New edges are only inside `app`'s allowed set (`app -> server, rules, shell, state, common`); nothing new in `scripts/dependency_rules.txt`.
- Sim invariants: `stepWorld` is untouched. `stepMatch` stays pure and deterministic. The tally is a `std::map` (ordered), so ties are resolved by an explicit rule, never by iteration order.
- Threads: unchanged. `respawnLocalEgo` runs on the local-play thread between ticks, where the old rebuild ran.
- No config key, binding, wire, map or replay format change.
- Numbers: none new. `score_limit` comes from `ModeRules` (preset or config).

### Public API sketch

`unbound/state/match.hpp`, new member of `MatchState` (placed after `team_scores`):

```cpp
    std::map<std::uint64_t, std::int64_t>
        agent_kills;  ///< teamless k_kills only: agent id -> non-self kills banked this phase
                      ///< (stepMatch); empty in every other mode
```

`src/unbound/rules/match.hpp`, `stepMatch` Doxygen. Bullet 5, the "live, continuous" and "Ending a continuous match" bullets, and the warmup, intermission and `SetModeRules` reset lists become:

```cpp
///   5. Scoring: ScoringKind::k_kills banks every non-self kill into teamOf(killer) (team 0 for
///      a teamless mode); in a teamless mode (team_count == 0) the same kill also adds 1 to
///      agent_kills[killer]. k_captures banks every k_captured into the event's agent_team; both
///      kinds bank in every phase (warmup and intermission included); the warmup -> live
///      transition resets team_scores to startingScores and empties agent_kills. k_lives: …
///      (unchanged)
///      - live, continuous, k_lives: (unchanged text), and with team_count == 0 no team is ever
///        out, so lives never end the match (it ends only by the time limit; overtimeVerdict with
///        team_count 0 is k_none).
///      - live, continuous: with team_count == 0 and k_kills, some agent_kills value >=
///        score_limit > 0 ends the match (team_scores[0] is not read for it); with team_count > 0
///        a team score >= score_limit (scoring neither k_none nor k_lives, score_limit > 0) ends
///        it. Else … (overtime text unchanged)
///        Ending a continuous match (…) also announces k_match_end: winner_team as before;
///        subject = for the teamless k_kills score-limit end, the agent with the highest
///        agent_kills when exactly one agent holds that value, else 0; 0 for every other end.
///        GameServer::tick names the top scorer when the subject is 0 in a teamless mode.
///      - intermission, after intermission_s: … That transition (…): warmup, …, scores =
///        startingScores(rules), agent_kills emptied; …
///   - SetModeRules: … team_scores = startingScores(rules); agent_kills emptied; …
```

`src/unbound/server/game_server.hpp`, `matchEvents()` Doxygen, the teamless sentence becomes:

```cpp
///   continuous match of a teamless mode (team_count 0) tick() keeps a non-zero k_match_end
///   subject from stepMatch (the agent whose kills reached the score limit) and otherwise sets
///   it to the top scorer of matchStats().match.base (scoreFor with the mode's scoreWeightsFor,
///   world/score_rules.hpp), or 0 when the top score is shared or the table is empty;
///   winner_team stays 0; …
```

`src/unbound/app/local_respawn.hpp` (new):

```cpp
#pragma once

#include <optional>

#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::app {

/// \brief Local play's ego (re)spawn in place: the match, the clock, every other agent and the
///   rest of the world go on unchanged; only the ego's body and the session constraint change.
/// \pre Between ticks. `respawn.reserve_only` is false and server.teamOf(k_ego_agent_id) is not
///   k_spectator_team (the session swallows both requests before calling).
/// \detail In order:
///   1. refusal = server.spawnRefusalFor(k_ego_agent_id, server.teamOf(k_ego_agent_id),
///      respawn.initial_state.spawn.suit_type). With a value it is returned and nothing changes
///      (no body, constraint untouched).
///   2. server.setConstraint(constraint).
///   3. (x, y) = respawn.initial_state.live.body.position in mm; point = selectSpawn(server.map(),
///      server.teamOf(k_ego_agent_id), server.zoneOwners(), x, y, {} (no reservations), 0.0,
///      constraint.plane).
///   4. spawn = respawn.initial_state when point equals (x, y), else makeSpawnState(server.map(),
///      point.x_mm, point.y_mm, respawn.loadout, spawn_hold); either way
///      spawn.spawn.hold_until_release = respawn.hold_until_release.
///   5. server.resetAgent(k_ego_agent_id, spawn), with all of resetAgent's rules: the pouch
///      record carried, the team applied, an eliminated ego (round-based) left without a body.
///   Returns nullopt from step 2 on. Never touches another agent, the match state, flags or
///   deployables (resetAgent's own mine rule aside), and never builds a new GameServer.
[[nodiscard]] std::optional<SpawnRefusal> respawnLocalEgo(GameServer& server,
                                                          RespawnRequest const& respawn,
                                                          MovementConstraint const& constraint,
                                                          NanosecondI64 spawn_hold);

}  // namespace unbound::app
```

Use `NanosecondI64` and `k_ego_agent_id` from the headers that define them today (`unbound/common/units.hpp`, `unbound/state/world.hpp`). Include exactly what the `.cpp` uses (`spawn_select.hpp`, `spawn_state.hpp`).

`src/unbound/app/session.cpp`, local-play thread. The two respawn branches (the refusal `else if` and the rebuild `else if`) become one:

```cpp
} else if (respawn.request_id != last_processed_request_id) {
    last_processed_request_id = respawn.request_id;
    last_spawn_state = respawn.initial_state;  // what a promotion respawns us at
    MovementConstraint const constraint =
        session_constraint.clamped() ? clampedTo(respawn.slice) : freeHeading();
    if (std::optional<SpawnRefusal> const refusal =
            app::respawnLocalEgo(server, respawn, constraint, bot_spawn_hold)) {
        local_server_line(spawnRefusalLine(*refusal));
    } else {
        session_constraint = constraint;
        if (k_networked) client->setConstraintOverride(session_constraint);
    }
}
```

These calls go from that branch: `makeWorld`, the `GameServer` reassignment, `resetRounds`, `clearMatchSummaries`, `setModeRules`, `scheduled_explosions.clear()`, `rebuild_client()` and the ego team and pouch stamping loop. The `setWorld`/`setPresentation` republish lines stay out too, because the loop's end-of-tick publish carries the new body. Rewrite the comments that say local play rebuilds the server on respawn: the spectator-swallow comment above the tutorial branch, and the `session_team` comment ("Local play rebuilds the whole GameServer on respawn, so this is what carries the choice …"). The `/force restart`, map change and mode change paths (`rebuild_local_world`) are untouched: they restart the match on purpose.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/state/match.hpp` | `//unbound/state:match` | 74 |
| `src/unbound/rules/match.hpp` | `//src/unbound/rules:match` | 73 |
| `src/unbound/server/game_server.hpp` (Doxygen only) | `//src/unbound/server:game_server` | 67 |
| `src/unbound/rules/spawn_state.hpp` (link removal only) | `//src/unbound/rules:spawn_state` | (in the 73 above) |
| `src/unbound/app/local_respawn.hpp` (new) | `//src/unbound/app:local_respawn` | session only |
| `session.cpp` (no header) | `//src/unbound/app:session` | 34 |

The tree has about 1000 cc targets, so no header here is included by most of it. The one shared data header, `state/match.hpp`, gets one additive field in a step of its own (step 1).

Size:
- Coder production files: 10 (`state/match.hpp`, `rules/match.hpp`, `rules/match.cpp`, `server/game_server.hpp`, `server/game_server.cpp`, `rules/spawn_state.hpp`, `app/local_respawn.hpp`, `app/local_respawn.cpp`, `app/BUILD.bazel`, `app/session.cpp`), plus four issue files deleted.
- Tester files: `rules/match_test.cc`, `server/game_server_test.cc`, new `app/local_respawn_test.cc`.
- Four modules, but in two independent halves: steps 1–3 (state, rules, server) and steps 4–5 (app). The developer chose this cut over a three-way split.
- About 70 coder turns.

### Derived data

- None.
- Not touched: the kernel hash (`stepWorld` untouched), the snapshot and `MatchStateData` layout (the new field is not projected), maps and replays.
- Tests that pin the current teamless behaviour are rewritten by the tester to the new contract, never relaxed to pass. Examples: a teamless match ending on the summed bucket, or `livesRemainingTeam` ending at once.

## Acceptance criteria

1. Teamless `k_kills`: no end while every agent's kills are below `score_limit`, whatever their sum.
   - The step on which one agent's tally reaches `score_limit` ends the match with `k_match_end` whose subject is that agent.
   - The criterion holds for any `score_limit > 0` and any number of agents.
2. `agent_kills` is empty after `SetModeRules`, after going live from warmup, and after the intermission -> warmup transition.
   - It stays empty in every mode with `team_count > 0` or scoring other than `k_kills`.
   - Self-kills never add to it.
3. Team modes keep their current score-limit behaviour: the existing team-mode `match_test` cases pass unmodified.
4. Teamless `k_lives` stays live past its first live step. It ends at the time limit with `k_match_end` winner_team 0.
5. `GameServer`: a teamless `k_match_end` keeps a non-zero subject from `stepMatch`. A subject of 0 (time-limit end) is still replaced by the top scorer as before.
6. `respawnLocalEgo`:
   - Never changes `server.match()` (its phase, `phase_start_tick`, `team_scores`, `agent_kills`, `teams` and `queue` are equal before and after).
   - Never changes any agent other than `k_ego_agent_id`.
   - Gives the ego a body at `selectSpawn`'s point unless refused.
7. A refused `respawnLocalEgo` (team at 0 lives in live, or suit over the cap) returns the refusal and leaves the ego bodiless and the constraint unchanged.
8. `session.cpp`'s local-play respawn constructs no `GameServer` and calls no `setModeRules`: grep the branch.
   - `rg -n 'ISSUE (26-10-28-12|26-10-29-01|26-10-29-00|26-08-04-12)' src unbound` is empty.
   - The four issue files are deleted.
9. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`stepMatch`, teamless `k_kills` (rules built from `rulesFor(ModeKind::k_arena)` with `score_limit` set by the test; agents on team 0):
- Classes:
  - Two agents below the limit whose sum reaches it: still live.
  - One agent reaching exactly `score_limit`: ends. Assert `k_match_end` subject == that agent, winner_team 0, phase intermission.
  - Two agents reaching it in the same step:
    - Unequal tallies: the higher one is the subject.
    - Equal tallies: subject 0.
  - `score_limit == 0`: never ends by kills.
- Self-kill (killer == victim): no tally change.
- Kills in warmup and intermission bank into `agent_kills`. Going live empties it, and so do the intermission -> warmup transition and `SetModeRules`.
- Team `k_kills` (e.g. two teams, `ScoringKind::k_kills`): `agent_kills` stays empty and the team score limit still ends the match.

`stepMatch`, teamless `k_lives` (`ModeRules` with `scoring = k_lives`, `team_count = 0`, `time_limit_s > 0`): live for several steps with no bodies, then the time limit ends it with winner_team 0.

`GameServer::tick` / `matchEvents()`:
- A teamless `k_kills` match whose score-limit kill comes from agent A: the tick's `k_match_end` subject is A. Give another agent more damage dealt, so `matchTopScorer` alone would pick it.
- The time-limit end of a teamless match: the subject is the top scorer (existing behaviour).

`respawnLocalEgo` (a `GameServer` on a test map from `//src/unbound/testing:map_fixtures` with spawn zones, tdm-like rules, the ego assigned team 1, one bot on team 2):
- Accepted in live with lives left: returns nullopt; the ego has a body; `match()` is equal before and after; the bot's `PlayerState` is unchanged.
- Requested column outside the team's zone: the body sits at `selectSpawn`'s point. It is built from `respawn.loadout` (same suit) and `hold_until_release` equals the request's.
- Requested column already valid: the body's position equals the request's.
- The ego still alive (in-place respawn): moved, never refused for lives.
- Team at 0 lives in live, ego bodiless: returns `k_no_lives` with team 1; no body; `state().rules.constraint` unchanged.
- Suit over the team's cap: returns `k_suit_full`.
- Constraint: after success `state().rules.constraint` equals the argument.
- Not tested:
  - The `\pre` violations (reserve_only, a spectator ego), which are undefined here.
  - Spawn hold durations and positions beyond "equals `selectSpawn`'s point".

Smoke: tdm rules (`score_limit` small), ego on team 1, a bot on team 2.
1. Go live (`forceReady` plus enough ticks).
2. Record `match()`.
3. `killAgent(k_ego_agent_id)`, tick until the body is gone.
4. Call `respawnLocalEgo`.
5. Assert: the phase is still live with the same `phase_start_tick`; team 1's score is one lower than at go-live; the bot is where it was; the ego has a body.

Do not test: preset values (`score_limit` 30, warmup lengths), `team_scores[0]`'s value in a teamless mode, the internal tie-break iteration, exact ticks beyond the documented clock rules.

## Playtest steps

- Arena score limit: `./play --host` plus one `./play --connect 127.0.0.1`.
  - Server keys: `game_mode = arena`, `score_limit = 3`, `warmup_s = 5`, `time_limit_s = 300`, `bots = 0`, map `drop`. Both type `/ready`.
  - Each player kills the other twice (4 kills in total): the match goes on.
  - The third kill by one player: that player sees MATCH WON, the other MATCH OVER, and the summary names the killer.
  - Wrong: the match ends at the fourth kill overall, or names the player with more damage.
- Local TDM lives: `./play` (local) with server keys `game_mode = tdm`, `score_limit = 2`, `warmup_s = 5`, `time_limit_s = 300`, `bots = 3`, `bot_team = 2`, map `drop`. Join team 1, type `/ready`.
  - After go-live, kill one bot, then let the bots kill you.
  - After each respawn the clock keeps counting down: no WARMUP, no 3-2-1. Your team's lives read 1, then 0, and the killed bot stays down.
  - The third death: "no lives left for <your team>" and no body.
  - Check at 1280x720 and 1920x1080 that the lives row reads as above.
  - Wrong: a warmup banner or countdown after a respawn, lives refilled, the dead bot back, the clock restarted.
- Local 2D slice: `./play` in the side view on `drop`, roam. Die and respawn at a different spot: the view follows the new slice as before (wrong: stuck on the old slice).
- These replace the "issue 26-10-28-12" note in P-MOD-29 and the `--host` requirement in P-MOD-31.

## Sequencing

1. `unbound/state/match.hpp`: add `agent_kills` with its comment. It builds alone (unused). Commit.
2. `rules/match.hpp` Doxygen and `rules/match.cpp`:
   - Bank `agent_kills` in `MatchCall::step` (teamless `k_kills` only).
   - Empty it next to each `team_scores = startingScores(...)`.
   - Split the live continuous score-limit check by `team_count`.
   - Name the subject in `endContinuousMatch` for that end only: pass the subject in from the score-limit call site; every other call site passes 0.
   - Make `livesRemainingTeam` return nullopt when `team_count == 0`.
   - Remove the two `// ISSUE` links and delete issue files 26-10-28-12 and 26-10-29-01. Commit.
3. `server/game_server.hpp` Doxygen and `game_server.cpp`: replace the subject only when it is 0. Commit.
4. `app/local_respawn.hpp`/`.cpp` and the `cc_library` `local_respawn` in `src/unbound/app/BUILD.bazel`, with deps limited to what it includes: `//src/unbound/server:game_server`, `//src/unbound/rules:spawn_gate`, `:spawn_select`, `:spawn_state`, `//src/unbound/shell:session_datums`, `//unbound/state:rules`, `//unbound/state:world`, `//unbound/common:units`. The tester adds `local_respawn_test.cc` and its `cc_test` stanza. Builds alone. Commit.
5. `app/session.cpp`: add the `:local_respawn` dep to `:session`, then replace the branch as sketched and rewrite the stale comments.
   - Remove `// ISSUE 26-10-29-00` and the `\todo ISSUE 26-08-04-12` in `rules/spawn_state.hpp`, and delete both issue files. Commit.

Steps 1–3 and 4–5 touch disjoint files and may be built in either order after step 1. Part 2 edits `rules/spawn_gate.*`, `server/game_host.cpp` and `server/game_server.cpp` (step 3 here touches the latter), so it starts after this plan merges.

## Out of scope / follow-ups

- Part 2: `PLAN-match-rules-2-spawn-gate-and-flags`:
  - Refuse first spawns at 0 lives (26-10-29-02).
  - No body before a team pick in a mode with teams, for joiners and, documented and tested, for the host (26-10-29-03; tutorial `setAgentWeapons` accepted).
  - Release flag carriers when go-live resets the flags (26-10-28-13).
  - The two doc nits 26-10-28-14 and 26-10-29-08.
- Bots never respawning. When this plan lands, the orchestrator files `docs/issues/low-<YY-MM-DD>-<NN>-bots-never-respawn.md`. Area: server, app. Where: `src/unbound/app/session.cpp` (local and host threads), `GameServer`. Text: "A killed bot gets no new body until the map restarts, locally and on the host; a k_lives team of bots is never out while it has lives." Done when: bots respawn through the same gate as humans, or the developer accepts it. Link it at the local respawn branch.
- tdm row: per-player spare lives and the double-scoring flag. These are game design, so they need a backlog draft or a `guidance/deviation-*.md` from the developer.
- `team_scores[0]` still banks the summed teamless kills and is shown nowhere; dropping it is a follow-up once something reads `agent_kills` for display.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new constants; `score_limit` from `ModeRules`).
- [x] Every "Current state" claim is cited from code read for this plan (`match.cpp` scoring and `livesRemainingTeam`, `game_server.cpp` tick subject, `session.cpp` local respawn, `game_host.cpp` `respawnLocal`, `config/game_config.cpp` `modeRulesFromConfig`).
- [x] No geometric premise; derived data listed (none).
- [x] Playtest steps carry no IDs (the orchestrator numbers them); issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge outside `app`'s allowed set; no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 1 alone; 10 production files; four modules in two independent halves, by the developer's split.
- [x] Simulation invariants hold (`stepWorld` untouched, `stepMatch` pure).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
