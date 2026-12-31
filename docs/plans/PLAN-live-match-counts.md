# PLAN-live-match-counts: the match-end counts reach every client during play

Status: ready
Pair: normal
Backlog source: docs/plans/PLAN-RUNWAY-spectating.md "The large scoreboard during the game"
Concept sources: none (no CSV row covers the scoreboard)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans, in this order: this one, `PLAN-large-scoreboard-view.md`, `PLAN-large-scoreboard-key.md`.

## Goal

The large scoreboard during play shows every column of the match-end table. Six of those numbers (assists, capture assists, grabs, carrier kills, carrier assists, spotted) and the midairs reach a client today only when the match ends. This plan sends them with the stats rows the server already broadcasts. Nothing on screen changes yet.

Developer decision (2026-12-31): all columns of the mode, no weapon accuracy and no awards before the end.

## Scope

- In: a small data struct with the seven counts; both stats encodings carry it; every path that fills scoreboard rows fills it (joined client, listen host, local play, replay, delayed batches through the recorded `k_stats`).
- Out: any drawing; weapon accuracy; awards; highlights; a change of the stats cadence; a change of `scoreboardScore`.

## Current state

- `src/unbound/net/messages.hpp` `ScoreEntryData` is one stats row; `encodeStats` / `decodeStats` write it fixed-width (`k_stats`, the recorded form and the delay feed), `src/unbound/net/row_batches.hpp` `encodeStatsBatches` / `decodeStatsBatch` write it as varints (`k_stats_batch`, the form peers get). `k_stats_row_max_bytes` = 9 varints + 4 + name.
- `src/unbound/server/record_feed.cpp` `scoreEntries(GameServer const&)` builds the rows from `server.stats()`; `GameHost::scores()` returns it.
- `src/unbound/session/local_session.cpp` `scoresFromServer` builds `PlayerScore` rows from the same server fields a second time.
- `src/unbound/session/session_feed.cpp` `toPlayerScore(ScoreEntryData)` is the wire row as `PlayerScore` (`src/unbound/render/session_types.hpp`); `client_session.cpp`, `host_session.cpp` and `session_feed.cpp` all go through it.
- `src/unbound/ui/session_derivations.cpp` `scoreRowsFrom` turns `PlayerScore` into `ScoreRow` (`src/unbound/render/view_state.hpp`).
- `GameServer::stats()` (kills, deaths, midairs, ...) is set to zeros when a live phase begins from `k_warmup`; `GameServer::matchStats().match` is emptied at that same moment, `matchStats().map` only after a map summary was built. The match table folds only in `k_live` and never in roam.
- All these initialise by position with trailing defaulted members.

## Design

- New leaf header `unbound/state/match_counts.hpp`, target `//unbound/state:match_counts`, no deps.
- `ScoreEntryData`, `PlayerScore` and `ScoreRow` each get a last member `MatchCounts counts;`. Last, so every positional initialiser still compiles.
- `scoreEntries` fills it: `midairs` from the row's `stats()` entry; the other six from `server.matchStats().match.rows` at the same agent id, 0 without a row. **The match table, not the map table**: it empties together with `stats()`, so all numbers of a row cover the same time.
- `scoresFromServer` in `local_session.cpp` becomes `toPlayerScore` over `scoreEntries(server)`, so there is one place that builds rows. Names are already at most `k_max_player_name_bytes`; the byte cut in `scoreEntries` changes nothing for them. New dep of `//src/unbound/session:local_session`: `//src/unbound/server:record_feed` (the edge session to server exists; `local_record` uses it).
- `toPlayerScore` and `scoreRowsFrom` copy `counts`.
- Wire, both encodings: the seven counts follow `score` and precede `team_id`, in the struct's declaration order. `k_stats`: i64 little-endian each, like its neighbours. `k_stats_batch`: zigzag varint each, like its neighbours.
- `k_stats_row_max_bytes` becomes `16 * k_max_varint_bytes + 4 + k_max_player_name_bytes` (196 bytes; `k_max_whole_payload_bytes` still holds at least one row).
- Cost: seven counts below 64 take one byte each, so 32 players add about 224 bytes every 2 s per client.
- Old recordings: no reader for the old form (GUIDELINES: no backward compatibility). The replay header refuses files of another game version once the version is cut.

### Public API sketch

```cpp
// unbound/state/match_counts.hpp
/// \brief A player's counts that the match-end table shows beside kills, deaths, damage, captures,
///   returns and score.
/// \detail Each covers the time since the match last went live from warmup. midairs is
///   PlayerStats::midairs; the others are the MatchStatsRow fields of the same name, which count
///   in the live phase only and never in roam.
struct MatchCounts {
    std::int64_t midairs = 0;
    std::int64_t assists = 0;
    std::int64_t capture_assists = 0;
    std::int64_t grabs = 0;
    std::int64_t carrier_kills = 0;
    std::int64_t carrier_assists = 0;
    std::int64_t spotted_carriers = 0;
    [[nodiscard]] bool operator==(MatchCounts const&) const = default;
};
```

Doxygen to extend, same sentences in the header:

- `encodeStats`: "each row is its numeric fields (the `counts` in MatchCounts' declaration order after `score`), then team_id, `role` (u8), ...". `decodeStats`: truncation anywhere, inside the counts included, throws `std::runtime_error`; every i64 value decodes.
- `encodeStatsBatches`: the zigzag varints continue "..., returns, score, midairs, assists, capture_assists, grabs, carrier_kills, carrier_assists, spotted_carriers, then `u8 team_id`...".
- `k_stats_row_max_bytes`: "a 10-byte agent id varint, fifteen 10-byte zigzag varints, team, role, present, name length and k_max_player_name_bytes".
- `scoreEntries`: "counts.midairs = the stats entry's midairs; the other counts = matchStats().match.rows of the id, 0 without a row".
- `scoreRowsFrom`: "`ScoreRow::counts` is `PlayerScore::counts`".

### Blast radius

`bazel query 'rdeps(//..., X)'`, counted 2026-12-31:

| Header | Target | Dependents |
|---|---|---|
| `messages.hpp` | `//src/unbound/net:messages` | 323 |
| `session_types.hpp`, `view_state.hpp` | `//src/unbound/render:api` | 335 |
| `row_batches.hpp` | `//src/unbound/net:row_batches` | 124 |
| `record_feed.hpp` | `//src/unbound/server:record_feed` | 123 |
| `session_derivations.hpp` | `//src/unbound/ui:session_derivations` | 28 |

The two shared headers get one member each, in one step. Size: about 16 files with BUILD files, most of them one to ten lines; about 60 coder turns.

### Derived data

- Game version: the wire and the recorded `k_stats` change, so the series needs a version cut when it ends (the orchestrator's cut, after the third plan).
- Snapshot format version, kernel hash, maps, layouts: untouched.
- No recording is checked in.

## Acceptance criteria

- A `ScoreEntryData` with seven different counts survives `decodeStats(encodeStats(...))` and `decodeStatsBatch(encodeStatsBatches(...))` unchanged.
- `scoreEntries` reports for each row the match table's counts of that id and the stats entry's midairs.
- `local_session.cpp` builds no `PlayerScore` from `GameServer` fields except `tutorScoreRow()`.
- `scoreRowsFrom` output carries the counts of its input row, also after sorting.
- `k_stats_row_max_bytes` is an upper bound of a row whose every value has the longest varint.
- `docs/status/network.md` is the orchestrator's; the coder names the two changed messages in the commit message.

## Test contract

- `encodeStats` / `decodeStats`: each count different from its neighbours (catches a swapped order); 0; negative; `INT64_MAX` and `INT64_MIN`; a datagram cut inside the counts throws `std::runtime_error`.
- `encodeStatsBatches` / `decodeStatsBatch`: the same value classes; a cut inside the counts throws; a row of all-maximal values with the longest name stays within `k_stats_row_max_bytes`.
- `scoreEntries`: a server that played a live match in which at least one assist or spot and one midair happened: the row equals `matchStats().match.rows` and `stats()`; an agent without a match row has six zeros; after the match goes live again from warmup every count is zero.
- `scoreRowsFrom`: two rows whose sorting reverses their order keep their own counts.
- Smoke: a host and a joined client over the loopback link; after a stats broadcast the client's `SessionView::stats` rows carry the counts of `GameHost::scores()`.
- Not to test: byte offsets beyond the documented order, the cadence, the exact batch count.

## Playtest steps

None: nothing on screen changes.

## Sequencing

1. `unbound/state/match_counts.hpp` and its target.
2. `counts` as last member of `ScoreEntryData`, `PlayerScore`, `ScoreRow`; BUILD deps of `net:messages` and `render:api`.
3. Both encodings and `k_stats_row_max_bytes`, with their Doxygen.
4. `scoreEntries`; `toPlayerScore`; `scoreRowsFrom`.
5. `scoresFromServer` over `scoreEntries`.

Every step builds. Not in parallel with another plan that edits `messages.hpp` or `row_batches.*` (`PLAN-net-key-relay.md` names `messages.hpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data is listed.
- [x] No playtest step needed.
- [x] No new dependency edge between modules; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own.
- [x] Simulation invariants hold: nothing in the step function changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
