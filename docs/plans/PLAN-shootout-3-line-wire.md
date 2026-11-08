# PLAN-shootout-3-line-wire: every client learns the shootout line

Status: ready (blocked by PLAN-shootout-2-server: start only after it has landed on `main`; both edit `src/unbound/rules/match.cpp` and `src/unbound/server/game_server.*`)
Pair: low. About 12 small edits along one data path (rules → server → wire → session view), every one specified below; no sim or threading change. The wire change is one appended field with a replay version bump, as every past message change did.
Backlog source: none. The developer decided in the planning session (recorded with D1–D9 in `docs/plans/PLAN-shootout-1-rules.md`):
- D10: "players should know who's up next".
- D11: both teams' lines are shown to everyone.
- D12: they are shown in the scoreboard, and in the HUD match strip during intermissions. That display is PLAN-shootout-4-line-hud; this plan only delivers the data.

Concept sources: `guidance/unbound - gametypes.csv` row `shootout (team-duel-mode)`: "like above, only that the survivor respawns at his last hitpoints, the looser is replaced by his next-in-line team-mate". No deviation or under-playtest file touches it.

## Goal

Clients know nothing of the line today: it lives in the server's `MatchState`, which never reaches the wire. This plan puts, per team, the line players should see into `k_match_state` and into the client's `MatchViewState`. That is the current round's remaining line while live, and the next round's line during an intermission. Plan 4 can then draw it with no server work.

D12 shows the line during the intermission, before the next round's order is applied. The order is therefore defined by one rules function. The round start uses it, and the server sends what it returns, so the shown line is the line that plays.

## Scope

In:
- `rules/shootout.hpp`:
  - `shootoutMembers` and `shootoutNextLine` become public;
  - new `shootoutShownLine`;
  - `match.cpp`'s round start uses `shootoutNextLine`, so it is one rule, not two.
- `GameServer::shootoutShownLines()`; `matchStateData()` fills the new field from it.
- `MatchStateData::shootout_lines` and its codec.
- `GameHost` sends `k_match_state` at once when the shown lines change, without waiting for the 2 s cadence.
- `k_replay_format_version` 5 → 6.
- `MatchViewState::shootout_lines`, copied by `makeMatchView`.

Out:
- Any drawing: the scoreboard column and the match strip are PLAN-shootout-4-line-hud.
- Waiting-player view: PLAN-shootout-5-waiting-view.
- Sending `k_match_state` at once on a phase change in general. That is ISSUE 26-11-03-15; only a change of the shown lines triggers the extra send here.

## Current state

Read on `main` after PLAN-shootout-1-rules, and as PLAN-shootout-2-server leaves it.

Rules:
- `src/unbound/rules/shootout.hpp` declares `k_shootout_drain_percent_per_s`, `shootoutDraw`, `shootoutLineOrder(members, StatsTable const&, draw)`, `shootoutDrainStep`, `shootoutLine(match, team)`, `shootoutFighter` and `shootoutBodyAllowed`.
- `src/unbound/rules/match.cpp:394` `MatchCall::shootoutMembers()` is private: queue entrants whose `teamOf` is 1 or 2, in queue order.
- `match.cpp:432` `beginShootoutRound`: `round_index == 0` draws; otherwise `shootoutLineOrder(members, ctx.match_stats or an empty table, shootout_draw)`.

Server:
- `GameServer::matchStateData()` is documented at `game_server.hpp:692`.
- After plan 2, `matchContext()` passes `&m_match_stats.match.base`. That table is folded only while the phase is live (`game_server.cpp:838`) and reset at warmup → live.
- `GameHost` sends `k_match_state`:
  - on the `k_roster_rebroadcast_ticks` (200 ticks = 2 s) cadence (`game_host.cpp:1481–1493`);
  - to a joiner at Hello (`game_host.cpp:826`);
  - into the record feed (`game_host.cpp:1266`).
- A phase flip between cadences sends only `k_sim_rules` (`game_host.cpp:1495–1500`).

Wire and replay:
- `src/unbound/net/messages.hpp:224` `MatchStateData`; codec at `messages.cpp:902` (`encodeMatchState`) and `messages.cpp:930` (`decodeMatchState`).
- The last field is `team_population` (`k_max_teams + 1` bytes).
- Truncation throws `std::runtime_error` (the `u8` lambda, and `getU64le` at `messages.cpp:411`).
- Messages carry no version. The record feed writes `k_match_state` into replays, and `src/unbound/replay/replay_format.hpp:56` `k_replay_format_version = 5` rejects files of other versions. Every past message format change bumped it (git log: format 3, 4, 5).

Client view:
- `src/unbound/render/session_types.hpp:86` `MatchViewState` (target `//src/unbound/render:api`, 181 rdeps).
- `src/unbound/session/session_feed.cpp:205` `makeMatchView` copies `MatchStateData` into it. All four producers use it: client, host and local sessions, and replay (`session_feed.cpp:338`).

## Design

Modules: rules, server, net, replay (one constant), render (`:api`, one field) and session (one line). The plan is about 11 files, each edit a few lines, along one data path. It exceeds the 3-module guideline only because a wire field crosses those layers; there is no logic outside rules and the host's send check.

No threads, config keys, bindings or map format. The wire changes as described below, and the replay format goes to 6. No snapshot change: `MatchStateData` is not a snapshot.

Numbers: none new.
- Each line on the wire is capped at 255 ids, like `queue` and `zone_owners`. It is a count byte, and a shootout team is far below it.
- Wire size per `k_match_state`: `k_max_teams` count bytes plus 8 bytes per listed id. That is 4 + 8·(players on teams 1 and 2), for example 4 + 80 for 5v5.

### Rules

```cpp
/// \brief The shootout members: every ladder entrant (match.queue, in ladder order) whose team
///   record (match.teams) is 1 or 2. Read whatever the mode. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutMembers(MatchState const& match);

/// \brief The line the next round of the current shootout match starts with, as of now:
///   shootoutLineOrder(shootoutMembers(match), stats, match.shootout_draw).
/// \detail Every round after a match's first starts with exactly this line (rules/match.hpp
///   round start), read at that tick. Stats change only while live, so during an intermission it
///   is the next round's line for as long as the members stay the same. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutNextLine(MatchState const& match,
                                                          StatsTable const& stats);

/// \brief The line players are shown for `team` now, front first: the k_match_state field.
/// \detail Empty unless match.rules.kind == k_shootout and team is 1 or 2. Then by phase:
///   - live: shootoutLine(match, team), i.e. the fighter first, then the teammates still to
///     come, with eliminated and departed members dropped;
///   - intermission with !match.match_over: the ids of shootoutNextLine(match, stats) whose
///     team record is `team`, in that order (the next round's line);
///   - warmup, and an intermission that ends the match: empty (a match's first line is drawn at
///     its go-live).
///   Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutShownLine(MatchState const& match,
                                                           StatsTable const& stats,
                                                           std::uint8_t team);
```

`match.cpp`:
- Delete the private `MatchCall::shootoutMembers()`. Its callers (`shootoutTeamsPresent`, `beginShootoutRound`, and any other) call `shootoutMembers(m_out.next)`.
- In `beginShootoutRound`, the `round_index != 0` branch sets `m.shootout_line = shootoutNextLine(m, stats)`, with `stats` chosen as now. Behaviour is unchanged.

### Server

```cpp
/// \brief shootoutShownLine(match(), the current match's stats table, t) for every team id t;
///   index = team id, so index 0 and every team past 2 are always empty. Pure query.
[[nodiscard]] std::array<std::vector<std::uint64_t>, k_max_teams + 1> shootoutShownLines() const;
```

`matchStateData()` sets `data.shootout_lines = shootoutShownLines()`, and its doc names the field.

`GameHost`:
- New member `std::array<std::vector<std::uint64_t>, k_max_teams + 1> m_last_broadcast_lines{}`.
- Every cadence broadcast of `k_match_state` stores the lines it sent there.
- After the cadence block in `tick()`, when `m_server.shootoutShownLines() != m_last_broadcast_lines`: `broadcastAndFeed(encodeMatchState(matchState()))` and store the lines. That is at most one extra send per tick, and only on a change.
- Since every mode but shootout always has empty lines, nothing changes outside shootout.
- `tick()`'s `\detail` gets one sentence on this send.

### Wire

`MatchStateData` gains, after `team_population`:

```cpp
    /// k_shootout only (GameServer::shootoutShownLines): per team id the line players are
    /// shown, front first; empty for every other team id and mode. Encoded after
    /// team_population as, for t = 1..k_max_teams in order, one count byte (lines longer than 255
    /// are cut to their first 255 ids) and then that many u64le agent ids. Index 0 is never
    /// encoded and decodes empty. A datagram that ends inside this field throws like any
    /// truncated match state.
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> shootout_lines{};
```

`src/unbound/replay/replay_format.hpp`: `k_replay_format_version = 6`. Recordings of earlier builds are rejected as for every bump, and STATUS's version line follows (orchestrator).

### Client view

`MatchViewState` gains `std::array<std::vector<std::uint64_t>, k_max_teams + 1> shootout_lines{};`, with the comment "as announced (MatchStateData::shootout_lines): per team id the shootout line players are shown, front first; empty outside shootout and before the first announcement". `makeMatchView` copies it, and its doc in `session_feed.hpp` gains the field.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/session_types.hpp` | `//src/unbound/render:api` | 181 |
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 129 |
| `src/unbound/rules/shootout.hpp` | `//src/unbound/rules:shootout` | 80 |
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 70 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 37 |
| `src/unbound/session/session_feed.hpp` | `//src/unbound/session:session_feed` | 25 (doc only) |
| `src/unbound/replay/replay_format.hpp` | one constant | (not counted; its readers rebuild) |

The two widest headers (`render:api`, `net:messages`) each get one data field and nothing else. They form step 1, so later steps rebuild only their own subtrees. Expected size: about 11 files, 6 modules, 40–60 coder turns.

### Derived data

- Replay format → 6. Every replay under `replays/` from earlier builds becomes unreadable, as for every bump.
- No snapshot version, kernel hash, maps or layouts.

## Acceptance criteria

1. `shootoutMembers`, `shootoutNextLine` and `shootoutShownLine` are declared in `rules/shootout.hpp` with the sketched contracts. `MatchCall` has no private member copy of the members rule.
2. A shootout round after the first starts with the `shootout_line` that `shootoutNextLine` returned for the same members and stats during the intermission before it.
3. `GameServer::matchStateData().shootout_lines == shootoutShownLines()`.
4. `encodeMatchState` then `decodeMatchState` gives back `shootout_lines` for lines of 0, 1 and several ids on teams 1 and 2. A 300-id line comes back as its first 255 ids. A datagram cut inside the field throws `std::runtime_error`. Every other field round-trips as before.
5. In a hosted shootout, a joiner receives a `k_match_state` with the new line within the tick a fighter's death changes it, not only on the 2 s cadence. Outside shootout no extra `k_match_state` is sent.
6. `k_replay_format_version` is 6.
7. `makeMatchView(state, …).shootout_lines == state.shootout_lines`.
8. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Do not pin: ids from a seed's draw (read them from `MatchState`), the replay version number (only that old-version headers are rejected, as existing tests do), or byte offsets other than through the codec round trip.

`shootoutMembers`:
- Queue order is kept.
- Excluded: team-0 records, `k_spectator_team`, teams 3–4 records (fabricate them in `MatchState::teams`), and agents with a team record that are not in `queue`.
- Empty queue gives empty.

`shootoutNextLine`: equals `shootoutLineOrder(shootoutMembers(m), stats, m.shootout_draw)` for a populated state; with an empty stats table it equals the members ordered by draw rank.

`shootoutShownLine` (states built through `stepMatch`/`applyMatchAction` as `match_test.cc` does):
- Live: equals `shootoutLine(m, t)`, and its first entry is `shootoutFighter(m, t)`.
- Intermission, not match over:
  - equals `shootoutNextLine` filtered to team t;
  - contains a member eliminated in the round just played;
  - a member who joins team t during the intermission appears in it.
- Intermission ending the match: empty.
- Warmup: empty.
- Duel: empty.
- Teams 0 and 3: empty.

Relation test (criterion 2): step to an intermission, record `shootoutShownLine` for teams 1 and 2, step past `intermission_s` with the same stats table, and check that each team's part of `shootout_line` equals what was recorded.

Codec (`net` tests): round trip as in criterion 4, plus default `MatchStateData{}` round trip.

`GameServer` (`game_server_test.cc`): `matchStateData().shootout_lines` equals `shootoutShownLines()` in live and intermission. In duel it is all empty.

`GameHost` (`game_host_test.cc`): shootout with a joiner on each team.
- Kill a fighter. Within the next tick, before 200 ticks have passed since the last cadence send, the joiner's stream holds a `k_match_state` whose `shootout_lines` reflects the replacement as the front of that team.
- In tdm, no `k_match_state` arrives between cadence sends.

`makeMatchView`: copies the field.

Smoke: the `GameHost` test above doubles as the end-to-end path (rules → server → wire → decode).

## Playtest steps

No human-only check. The line is not drawn until PLAN-shootout-4-line-hud, whose playtest covers it.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. **Data fields.** `MatchStateData::shootout_lines` (`net/messages.hpp`, with its codec in `messages.cpp`), `MatchViewState::shootout_lines` (`render/session_types.hpp`), the copy in `makeMatchView` and its doc, and `k_replay_format_version = 6`. Nothing fills the field yet; it is always empty.
2. **Rules.** `shootoutMembers`, `shootoutNextLine` and `shootoutShownLine` in `rules/shootout.hpp|.cpp`. `match.cpp` drops its private members helper and uses `shootoutNextLine` at the round start.
3. **Server.** `GameServer::shootoutShownLines`, `matchStateData` filling the field, and `GameHost`'s send on change.

Runs after PLAN-shootout-2-server (shared files). It can run in parallel with plans that touch none of `rules/`, `server/`, `net/messages.*`, `replay/replay_format.hpp`, `render/session_types.hpp` or `session/session_feed.*`.

## Out of scope / follow-ups

- PLAN-shootout-4-line-hud: the scoreboard LINE column and the intermission strip.
- PLAN-shootout-5-waiting-view: the waiting player's spectator view and spawn-screen edits.
- ISSUE 26-11-03-15: an immediate `k_match_state` on every phase change. This plan's send-on-change covers only the shootout lines.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real (none are).
- [x] No new numbers except the 255 cap, which follows the existing list fields.
- [x] Current state cited from code read for this plan (file:line).
- [x] No geometry; derived data: replay format 6.
- [x] No playtest step (nothing visible); no scene shots; no "with tests" in steps.
- [x] No new dependency edge (`server -> rules`, `session -> net`, `session -> render:api` exist).
- [x] Blast radius filled in; the two widest headers get one field each in step 1.
- [x] Simulation invariants untouched (no sim change).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
