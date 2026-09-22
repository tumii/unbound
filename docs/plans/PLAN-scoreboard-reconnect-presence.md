# PLAN-scoreboard-reconnect-presence: a restarted client's row stays grey on the scoreboard

Status: ready
High pair: yes (diagnosis first: the cause is not visible from reading the code, see "Current state")
Backlog source: docs/backlog/NOW--list-of-minor-findings.md (item "stats menu: reconnecting player is still grayed out")
Concept sources: csvs/unbound - menus.csv / csvs/unbound - hud.csv (the Tab scoreboard; no row specifies departed-row handling -- the rule below is STATUS "Stable per-player id from config" and ISSUES "Prenet-identity-and-blast leftovers")
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A player who quits the client and runs `./play --connect <host>` again with the same config is the same player on the scoreboard. They get one row, drawn normally (not grey), carrying their earlier stats. The developer saw the opposite in a playtest on 2026-09-22.

A departed-row grey that sticks to a present player makes the scoreboard lie about who is in the match. This matters for the multiplayer test sessions in TARGET.md.

## The observed defect (developer, 2026-09-22)

- Setup: a listen host, and a client that quit and restarted (`./play --connect`, same config, so the same `player_uid`).
- After the restart, the client was **spawned and playing**, and the scoreboard showed **one row for that player, drawn grey** (`PlayerScore::present == false`).
- It was not two rows, and it was not during the team/spawn funnel.

## Scope

- In:
  - Reproduce the defect in an automated test through the real join path (`GameHost` + `LoopbackLink`, and the client's `k_stats` decode).
  - Find the cause and fix it at its source.
  - Pin the invariant below with regression tests.
- Out:
  - Bounding `m_stats` (ISSUES "`GameServer::m_stats` is never pruned").
  - Splitting the `k_stats` datagram.
  - Authenticating uids.
  - Any scoreboard layout change.
  - Bots.

## Invariant to establish

For every non-zero uid, once a client carrying that uid has spawned:

- `GameHost::scores()` holds **exactly one** row belonging to that player;
- the row's `present` is **true**;
- its `agent_id` is the id the host gave that client (`encodeWelcome`'s id);
- the same holds for the rows a second client decodes from `k_stats`, and for the listen host's own `host.scores()` view.

## Current state

What the code says should happen. All of it reads correctly, which is why this is a diagnosis plan.

- `server/game_server.cpp`:
  - `addAgent(state, uid)` → `setAgentUid(id, uid)`. If the uid's previous owner is departed (`!isPresent`), its stats are folded into the new id and the old id's row, name, team, departed mark and uid entry are erased.
  - `removeAgent(id)`: if another PRESENT agent carries the same uid, fold into the lowest such id. Otherwise mark `m_departed`.
  - `isPresent(id)` = not in `m_departed`.
  - `tick()` creates `m_stats[id]` for every live agent (top speed).
- `server/game_host.cpp`:
  - The first `k_spawn_request` calls `addAgent(spawn, joiner->identity ? uid : 0)`.
  - `k_player_info` on an already-spawned joiner calls `setAgentUid`.
  - `staleUidTwin` releases another joiner with the same uid that has been silent for ≥ `k_stale_takeover_ticks` (100). The release runs after the datagram, through `releaseJoinerByPeer` → `releaseJoiner` → `removeAgent`.
  - An ordinary timeout after `k_client_timeout_ticks` (500) also ends in `releaseJoiner`.
  - `scores()` (~l.195) emits `m_server.isPresent(id)` per `m_server.stats()` row.
- Client:
  - `app/session.cpp` ~l.2176 decodes `k_stats` straight into `PlayerScore`s (no merge).
  - `ui/session_derivations.cpp` `scoreRowsFrom` drops `k_spectator_team` rows.
  - `render/hud_common.cpp` ~l.230 greys `!present`.
- Config: `player_uid` is minted once per config name and persisted (`config/game_config.cpp` ~l.812). The tutorial's WELCOME dialog installs a new per-player config set with a fresh uid (`app/main.cpp` ~l.1548).
- Existing tests:
  - `net_session_test` `StaleUidTwinFoldsAtOnceAndAnOrdinaryTimeoutLeavesADepartedRow`: the takeover case, with identity sent after the handshake spawn.
  - `TwoLiveJoinersWithTheSameUidBothKeepAccumulatingAndNeitherIsReleased`.
  - `StaleUidTakeoverAnnouncesAPlayerLeftLikeAnOrdinaryTimeout`.
  - `udp_session_test` `HostReAcceptsAReconnectingClientOnANewPort`.
  - `game_server_test` `SetAgentUid*` / `RemoveAgent*`.

## Design

### 1. Reproduce first

Add `net_session_test` cases (LoopbackLink, host + a restarting client + an observer client) for this matrix.

Rows (**when the restart lands**, measured from the old client's last datagram):

- R1: after `k_client_timeout_ticks` (the old joiner already timed out);
- R2: between `k_stale_takeover_ticks` and `k_client_timeout_ticks` (takeover);
- R3: before `k_stale_takeover_ticks` (both live for a while, then the old one times out).

Columns (**the new client's order**):

- C1: `k_player_info` before the first `k_spawn_request`, which is the real client's order (`app/session.cpp` join order; confirm by reading it);
- C2: spawn first, `k_player_info` after.

Axis (**the old agent's state at quit**):

- S1: alive;
- S2: dead (pruned from the world, waiting to respawn).

Modes: roam, plus one team mode (`tdm`) with the funnel's team pick (`k_team_request`) sent before the spawn.

- Each case asserts the invariant on `host.scores()` and on the observer's decoded `k_stats`, after enough ticks for the stats cadence (`k_roster_rebroadcast_ticks`).
- Build the cases from the existing helpers in `net_session_test.cc` (`handshakeJoiner`, `encodePlayerInfo`, the timeout loops).

### 2. If none of the in-process cases reproduces

Reproduce over real UDP with the headless tools, `server_main` plus the scripted clients in `tests/stress` (`stress_client`). Script one client to join, quit (close its socket) and rejoin with the same uid.

Also read the real client's reconnect path in `app/session.cpp` (the `connection_lost` / reconnect-Hello / Welcome-adoption code ~l.1672 and ~l.1980-2120) for anything that sends a different uid or a second Hello from the old socket.

### 3. Fix at the source

Fix at the source the failing case points to: the `GameServer` fold rules, the `GameHost` release/identity ordering, or the client. Do not paper over it:

- no client-side "un-grey rows whose name matches the local player";
- no forcing `present = true` in `scores()`.

The fix must keep every existing `SetAgentUid*` / `RemoveAgent*` / `NetSession*Uid*` test green unchanged. If one of them must change, the plan's invariant decides, and the report names the test and why.

### 4. Stop rule

If neither the in-process matrix nor the UDP script reproduces a grey row for a present player, **do not guess a fix**. Land the new tests (they pin the invariant for every covered path). Report "not reproduced", listing the paths covered and any suspicious code found. The orchestrator takes it back to the developer with a request for a log.

### Public API sketch

No public API is expected to change. If the fix needs one (e.g. a `GameServer` accessor for a uid's owner), it carries full Doxygen with `\brief` and `\pre`, and the report lists it as a deviation.

The invariant above goes into the Doxygen of `GameHost::scores()` (`game_host.hpp` ~l.211) as its contract:

```cpp
/// \brief ... Each row's `name`/`present` are `GameServer::nameOf`/`isPresent` for its id.
///   For every non-zero uid whose client has spawned, exactly one row belongs to that player,
///   under the client's current agent id, with `present == true` -- however its previous
///   connection ended (timeout, stale-uid takeover) and in whichever order the new connection's
///   identity and first spawn arrive.
[[nodiscard]] std::vector<ScoreEntryData> scores() const;
```

## Acceptance criteria

1. A test reproduces the defect: it fails on `main` before the fix. Otherwise the stop rule applies and the report says so.
2. After the fix, every cell of the R×C×S matrix above (roam and tdm) satisfies the invariant on `host.scores()` and on the observer's decoded `k_stats`.
3. The departed-row behaviour for a player who does NOT come back is unchanged: an ordinary timeout without a rejoin leaves one row with `present == false` (the existing test).
4. Two live joiners with the same uid keep both rows present (the existing test).
5. `bazel test //...` is green; `scripts/dependency-graph.sh --check` passes.

## Test contract

- `GameHost::scores()` through `net_session_test`:
  - Equivalence classes are the matrix cells (R1–R3 × C1–C2 × S1–S2, roam and tdm).
  - Boundaries: the restart exactly at `k_stale_takeover_ticks` and exactly at `k_client_timeout_ticks` + 1. Use the constants, never tick literals.
  - Assert through relations: the row count for the uid is 1; `present`; `agent_id` equals the id the new client's welcome carried; the folded stats are at least the old ones. Use the existing top-speed trick; never assert a stat value literal.
- Observer path: the same assertions on `decodeStats` rows received by a second client.
- Must not be tested: the stats broadcast cadence as a number, row order, names beyond "the row carries the announced name".
- Smoke: the R2 × C1 × S1 roam cell, end to end, is the smoke scenario. It is also the most likely real-world path, since a client restart takes longer than 1 s and less than 5 s.

## Playtest steps

1. **Restart rejoin** (two machines or two terminals: `./play --host`, and `./play --connect 127.0.0.1` with a named config).
   - The client plays, gets a kill, quits (close the window), and within about 3 s runs the same `./play --connect` again and spawns.
   - Tab on both screens. Correct: one row for that player, normal colour, with the earlier kill.
   - Repeat, waiting more than 5 s before restarting. Correct: the row is grey while they are gone, then one normal row with the kill once they spawn again.
   - Wrong: a grey row while they are playing, or two rows.

## Sequencing

1. Tests for the matrix (they may fail). Commit only if the tree stays green: mark the failing cells `DISABLED_` with a comment naming this plan, or keep them uncommitted until step 2.
2. The fix, with the failing cells enabled. Add the `scores()` Doxygen contract.
3. The report names the root cause in one paragraph, for the orchestrator's STATUS/ISSUES update.

No file overlap with the other plans of the night. Run last.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the host's own constants, referenced by name).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (server bookkeeping only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
