# PLAN-scene-staging-server: GameServer and GameHost setters that stage a live match

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"); runway part 2b, first half. The second half, PLAN-scene-staging.md (scene grammar and `scene_replay` flags), uses these setters and starts after this plan has merged.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A scripted scene replay should be able to start mid-match: "4:4, 20 s left, Alpha carries the enemy flag". The server has no way to set scores, the live clock or a carried flag from outside. This plan adds two additive setters on `GameServer` and forwards them on `GameHost`, kept in a plan of their own because those headers have about 100 and 55 dependent targets.

## Scope

- In:
  - **`GameServer::stageLiveMatch(team_scores, clock_left_s)`.**
  - **`GameServer::stageFlagCarry(flag_team, agent_id)`.**
  - **`GameHost` forwards of both.** `GameHost::stageLiveMatch` also broadcasts and feeds k_match_state at once.
- Out:
  - Any caller. `tools/scene_replay` adopts the setters in PLAN-scene-staging.
  - A chat command or admin path to these setters.
  - Staging teamless kill counts (`agent_kills`).
  - Any rules change in `rules/match.hpp`.

## Current state

- **Match state.**
  - **Where it lives.** `GameServer::m_match` (`src/unbound/server/game_server.hpp` ~line 952) is a `MatchState` (`unbound/state/match.hpp`). Its fields include `team_scores` (`std::array<std::int64_t, k_max_teams + 1>`, index = team id) and `phase_start_tick`.
  - **Clock.** `phaseEndsNs()` (`game_server.cpp` line ~1174) calls `unbound::phaseEndsNs(m_match, m_world.tick)`. For the live phase this is `now + max(0, time_limit_s - (now - phase_start_tick))` ticks, in ns (`src/unbound/rules/match.hpp` ~line 465).
  - **Public access.** The only accessors are `match()`, `teamScores()` and the other read-only accessors; no setter exists.
  - **Starting scores.** The warmup-to-live step resets `team_scores` to `startingScores(rules)`: `score_limit` per team for `k_lives`, else 0 (`rules/match.hpp` ~line 479).
- **Flags.**
  - **Where they live.** In `m_world.flags`. The type is `FlagState` (`unbound/state/flag.hpp`): `spawn.team_id`, `live.phase` (`k_home`, `k_carried`, `k_flying`, `k_dropped`), `live.holder`, `live.position`, `live.velocity`, `live.return_remaining_ns`.
  - **A grab.** In `src/unbound/physics/flag_step.cpp` lines ~331-340 a grab writes:
    - the agent's `live.arm.item = ArmItem::k_flag`, `items_ready = 1`, `refill_remaining_ns = 0`, `charge_ns = 0`, `cooldown_remaining = 0`;
    - the flag's `live.phase = k_carried`, `holder = agent id`, `position = agent position`, `velocity = 0`, `return_remaining_ns = 0`.
  - **Who holds what.** `flagIndexHeldBy(flags, agent_id)` is in `unbound/kinematics/flag.hpp` line ~81.
- **GameHost.**
  - **Forwards.** `GameHost::placeAgent` (`game_host.cpp` line 136) is a one-line forward to `m_server.resetAgent`.
  - **Feeding.** `broadcastAndFeed(encodeMatchState(matchState()))` is how a k_match_state reaches clients and the record feed. On its own the host sends it only every `k_roster_rebroadcast_ticks` (`game_host.cpp` ~line 1784; issue 26-11-03-15 notes the up-to-2 s lag).
- **Probe `generated/probe/scene-staging-1/`** (BASE `80e93c017393da2f06117b90af713fd25b99f20a`). A scratch copy of exactly the setters below was called from a copy of `runSceneReplay` between `placeAgent` and the recording's start:
  - **ctf**, scores {4, 4} and a 20 s clock: the recording's k_match_state at time 0 read 4:4 with 19.99 s left. The first recorded world is one tick after the staging.
  - **tdm**, {3, 7} and 45 s: 3:7 with 44.99 s left.
  - **Carry.** The team-2 flag staged on agent 0 was carried by agent 0 in the first recorded world. Walking into its own stand, the carrier captured (`event flag captured 0 2 1`). The score became 5:4 and the phase left live (match won).
  - **No announcements from staging.** Neither the ctf nor the tdm run recorded a k_chat_line or a k_match_event; the capture run recorded exactly one match event (the capture).
  - **Sanity.** The production `runSceneReplay` demo's death sits in the same scene tick as today's `scene_trace`. The bridge trace runs on host world time, offset by the 301-tick ctf pre-roll (7740 ms against 4730 ms).

## Design

Both setters are between-tick mutations of authoritative server state, like `resetAgent`. They emit no event and no chat line, and leave every other field alone.

### Public API sketch

```cpp
// src/unbound/server/game_server.hpp (class GameServer, public, after resetAgent)

/// \brief Stages the live match for a scripted scene: replaces the team scores and, with
///   `clock_left_s > 0`, sets the live clock to end `clock_left_s` seconds from now.
/// \pre Between ticks.
/// \detail Returns false and changes nothing when the phase is not `MatchPhase::k_live`, when
///   `clock_left_s < 0`, or when `clock_left_s > 0` and either `modeRules().time_limit_s == 0`
///   (no live clock) or `clock_left_s > modeRules().time_limit_s`. Otherwise:
///   `match().team_scores == team_scores`; with `clock_left_s > 0`, `match().phase_start_tick`
///   becomes `state().tick - (time_limit_s - clock_left_s) s`, so `phaseEndsNs() ==
///   toNanos(state().tick) + clock_left_s * 1e9`; with `clock_left_s == 0` the clock is untouched.
///   Returns true. Scores are not checked against `score_limit`: a staged score at the limit ends
///   the match on the next tick, as a scored one would. No match event, no chat line, no world
///   change.
bool stageLiveMatch(std::array<std::int64_t, k_max_teams + 1> const& team_scores,
                    std::int64_t clock_left_s);

/// \brief Stages a carried flag: the first flag in `state().flags` order with `spawn.team_id ==
///   flag_team` and `live.phase == k_home` becomes carried by the body `agent_id`, with the field
///   writes of a grab.
/// \pre Between ticks.
/// \detail Returns false and changes nothing when `agent_id` has no body, when a flag already has
///   `live.holder == agent_id` and phase `k_carried` (`flagIndexHeldBy`), or when no flag of
///   `flag_team` is at home. Otherwise the agent's `live.arm` gets `item = k_flag`, `items_ready =
///   1`, `refill_remaining_ns = 0`, `charge_ns = 0`, `cooldown_remaining = 0`, and the flag gets
///   `live.phase = k_carried`, `holder = agent_id`, `position = the agent's live.body.position`,
///   `velocity = 0`, `return_remaining_ns = 0` (physics/flag_step.cpp's grab). Returns true. No
///   FlagEvent, no match event. A carrier of its own team's flag is not refused here (callers
///   decide); the flag rules then treat it as they treat any carried flag.
bool stageFlagCarry(std::uint8_t flag_team, std::uint64_t agent_id);
```

```cpp
// src/unbound/server/game_host.hpp (class GameHost, public, after placeAgent)

/// \brief GameServer::stageLiveMatch; when it returns true, one k_match_state with the staged
///   values is broadcast and fed to the record feed at once (not at the next cadence). Returns
///   what the server returned.
/// \pre Between ticks.
bool stageLiveMatch(std::array<std::int64_t, k_max_teams + 1> const& team_scores,
                    std::int64_t clock_left_s);

/// \brief GameServer::stageFlagCarry, forwarded. The change reaches clients and recordings with
///   the next snapshot.
/// \pre Between ticks.
bool stageFlagCarry(std::uint8_t flag_team, std::uint64_t agent_id);
```

The implementation is the probe's (`generated/probe/scene-staging-1/probe.patch`), plus the refusals the probe did not have: a negative clock, a clock with no live clock or past it, and a body that already holds a flag.

### Blast radius

| Changed file | Target | Dependents (`rdeps(//..., target)`) |
|---|---|---|
| `src/unbound/server/game_server.hpp/.cpp` | `//src/unbound/server:game_server` | 102 |
| `src/unbound/server/game_host.hpp/.cpp` | `//src/unbound/server:game_host` | 55 |

Additive members only, so the dependents rebuild once and nothing changes behaviour. Size: 4 files (plus the tester's), one module, about 20 to 40 coder turns.

### Derived data

None. No serialized field, snapshot version or replay format changes. k_match_state already carries scores and `phase_ends_ns`.

## Acceptance criteria

- `GameServer` and `GameHost` have `stageLiveMatch` and `stageFlagCarry` with the Doxygen above. `bazel build //...` and `tools/run_tests.sh` pass.
- In a live ctf `GameServer`, `stageLiveMatch({0, 4, 4, 0, 0}, 20)` returns true; `teamScores()` reads 4 and 4, and `phaseEndsNs()` equals `toNanos(state().tick) + 20 s`.
- During warmup `stageLiveMatch` returns false and the match is unchanged.
- `stageFlagCarry(2, id)` on a live ctf server with team 2's flag at home returns true. Team 2's flag is then `k_carried` with holder `id`, and the body's arm item is `k_flag`.
- After one `GameHost::tick()` with the record feed on, the feed holds a k_match_state whose scores and `phase_ends_ns` are the staged ones.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests live in `src/unbound/server/`. They use a ctf `GameServer` on a fixture map with two flag stands, built as `src/unbound/server/flag_catch_smoke_test.cc` `ctfCavern()` builds one: `verticalSideCavern()` from `src/unbound/testing/map_fixtures.hpp`, plus two `MapObjective{k_flag_stand}` entries.

- **`stageLiveMatch`:**
  - **Rejected, nothing changes:** a warmup phase; `clock_left_s = -1`; `clock_left_s = time_limit_s + 1`; any `clock_left_s > 0` under rules with `time_limit_s == 0` (roam).
  - **Accepted:** `clock_left_s = 1` and `clock_left_s = time_limit_s` (the edges); `clock_left_s = 0` leaves `phaseEndsNs()` as before and still sets the scores.
  - **Score at the limit:** a staged ctf score equal to `score_limit` ends the live phase on the next `tick()`.
  - **No noise:** staging emits no match event (the next `tick()`'s match events contain none from staging).
- **`stageFlagCarry`:**
  - **Rejected, nothing changes:** an id without a body; a flag team with no flag; a flag team whose flag is not at home (already carried by another agent); an agent that already carries a flag.
  - **Accepted:** the grab's field writes on the agent and the flag, and no FlagEvent at staging.
  - **After a tick:** the flag's position follows the carrier on the next `tick()`.
- **`GameHost::stageLiveMatch`:** an accepted call puts exactly one k_match_state with the staged values into the record feed before the next tick's feed (`takeRecordFeed`); a refused call puts none.
- **Smoke:** a live ctf host with scores staged at {4, 4} and team 2's flag staged on a team-1 body placed beside team 1's home stand, moved into it over a few ticks. The capture happens, team 1's score becomes 5, and the phase leaves live.
- **Do not test:** preset values (limits, clocks) as literals; read them from `modeRules()`.

## Playtest steps

None of its own; PLAN-scene-staging's demo exercises it.

## Sequencing

1. Both `GameServer` members (header and cpp). Builds alone.
2. Both `GameHost` forwards (header and cpp). Builds alone.

This plan can run in parallel with any plan that does not touch `src/unbound/server/game_server.*` or `game_host.*`. PLAN-scene-staging waits for it.

## Open questions

None.

## Out of scope / follow-ups

- A `/stage` admin chat command (not needed for scenes).
- Staging `agent_kills` for ffa scenes.
