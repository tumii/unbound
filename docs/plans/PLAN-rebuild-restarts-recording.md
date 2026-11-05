# PLAN-rebuild-restarts-recording: a world rebuild on the same map starts a new recording and live buffer

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-04.md: "duel: no highlights to click in final score screen (longest midair etc.)" and "arena: ... highlights did not work (but was after vote map switch on same map with different mode ...)". Developer, planning session: on both machines, only after a mode change on the same map; before it highlights worked.
Concept sources: guidance/unbound - spectating.csv rows "saved where?,server side and client side ..." and "watched how?,... (including fast forward, rewind etc.)". No CSV row names highlights; no deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The match summary's highlight awards replay from the in-memory live buffer, matched by world tick. A world rebuild restarts the world tick near 0: `/force restart`, `/force mode`, or a map vote or `/force map` of the current map, possibly with a new mode. The recording only restarts when the map name changes, though, so after such a rebuild the buffer mixes two worlds and every new highlight lies "before" its first tick. This plan makes every world rebuild begin a new map recording on the host, the dedicated server and every joiner. Highlights then work after any mode change, and a recorded file never spans two worlds.

## Scope

- In: `replay::RecordingSession::restartMap` (begin anew, the same stem included) and `liveClears()`.
- In: `session/host_commands` restarts the recording after every rebuild (map change, restart, mode change).
- In: the joining client restarts its recording on an adopted map-change Welcome whose map name did not change.
- In: the live spool's cached first tick is refreshed whenever the live buffer was emptied.
- Out: local play has no `RecordingSession` (`session/local_session.cpp`), nothing to change. Highlights from replay files (issue 26-10-29-21 (b)). The arena score box (developer's follow-up, see the end).

## Current state

- `src/unbound/replay/recording_session.cpp` `beginMap` (line 101): `if (m_map_stem && *m_map_stem == map_stem) return;`. Documented in the header as "the same stem again changes nothing". A later call with a different stem closes the open file, clears the ring and the live buffer (`clearLive`), and opens a new file when wanted.
- `src/unbound/session/session_replay.hpp` `beginReplayMap(replay, stem, log_tag)`: `replay.beginMap(stem, nowUnixSeconds())`; a throw is logged as "[<log_tag>] recording failed: <what>".
- `src/unbound/session/host_commands.cpp` `executeHostCommand`: `ChangeMapCommand` ends with `beginReplayMap(target.replay, command.stem, target.log_tag)`, a no-op for the current stem. `RestartCommand` and `SetModeCommand` call `rebuildOnActiveMap` (`host.changeMap(map_stem, ...)`) and no replay function. `GameServer::resetWorld` sets `m_world = initial` (`botsOnlyWorld`), so the world tick restarts at the initial world's tick.
- `src/unbound/session/client_session.cpp`: `begin_replay_map` (line 159) begins a map only when the announced `SessionInfo::map_name` differs from `replay_map_name`, and is called from `adopt_session_info`. The `k_welcome` case (line 576) learns `was_map_change` from `adoptWelcome` (a new map generation or an awaited map Welcome) and only calls `replay.clearLive()` on `was_reconnect`.
- `src/unbound/session/live_spool.cpp` (line 125): `spool->first_tick` caches `{reader->start(), reader->worldAt(start).tick}` and re-reads only when the start differs. A buffer emptied by `clearLive` restarts at recording time 0, which can equal the old start, so the old world's first tick can survive a clear.
- Highlights: `shell/shell.cpp` line 813 `highlights_allowed = !replay_mode && phase != k_live`; `ui::awardReplayable` needs `rewind_first_tick <= moment_tick`; `session/session_feed.cpp` `startHighlight` returns nullopt for a tick below `reader.worldAt(start).tick` and searches the buffer by world tick. A buffer holding two worlds, whose ticks both start low, fails both.
- Rebuilds raise `GameHost::mapGeneration()`; the client's `JoinerLink` adopts the new generation (`session/joiner_link.hpp`).

## Design

Modules `replay` (one header, one source) and `session` (four files); no new dependency edge, no wire, snapshot or replay format change.

- `RecordingSession::restartMap(stem, now_unix_s)`: before any map, exactly `beginMap`. After one: it ends the current map as `beginMap`'s stem change does (closes the open file without counting a save, clears the ring, clears the live buffer), sets the stem and its start stamp, and opens a new file when wanted. The same stem included.
- `RecordingSession::liveClears()`: how many times the live buffer was emptied since construction (every `clearLive` that ran with `settings.live_buffer` on, including the ones inside `beginMap` and `restartMap`); 0 with the live buffer off.
- `session_replay`: `restartReplayMap(replay, stem, log_tag)` = `replay.restartMap(stem, nowUnixSeconds())` with `beginReplayMap`'s logging.
- `host_commands.cpp`: `ChangeMapCommand`'s success path calls `restartReplayMap` instead of `beginReplayMap`. `RestartCommand` and `SetModeCommand` call `restartReplayMap(target.replay, target.map_stem, target.log_tag)` after their rebuild. `host_commands.hpp` Doxygen states it per command.
- `client_session.cpp`: a local `bool replay_map_begun_since_welcome` is set by `begin_replay_map` whenever it actually begins a map, and cleared by every Welcome adoption (main loop and handshake). In the `k_welcome` case, when the adoption has `was_map_change`, `replay_map_begun_since_welcome` is false and `replay_map_name` is set, it calls `restartReplayMap(replay, stemOfMapPath(*replay_map_name), "replay")` before clearing the flag. A map change with a new name is begun once (by `adopt_session_info`); a same-name rebuild is restarted once (by the Welcome). In the rare order where a new-name Welcome is processed before its SessionInfo, the client restarts under the old stem and then begins the new stem when the SessionInfo arrives; that short segment is the same world and costs at most an extra file when recording is wanted. Accepted.
- `client_session.hpp` Doxygen ("Replay recording" paragraph) gains: "an adopted map-change Welcome (a new map generation) under an unchanged map name restarts the recording (RecordingSession::restartMap): a new file when recording, an empty ring and live buffer".
- `live_spool`: `LiveSpool::first_tick` also remembers the `liveClears()` value it was read at (a small struct `{std::uint64_t clears; NanosecondI64 start; TickPoint tick;}`) and is re-read when the start or the clears count differs. `publishLiveOrSpooled`'s Doxygen: "decoded once per start and live clear".

### Public API sketch

```cpp
// src/unbound/replay/recording_session.hpp, class RecordingSession
    /// \brief Begins `map_stem` anew, the same stem included: a world rebuilt on the same map
    ///   (restart, mode change) is a new map recording.
    /// \detail Before any map has begun it is exactly beginMap. After one, it ends the current map
    ///   as beginMap's change of stem does (the open file is closed, not counted as a save; the
    ///   ring is cleared; the live buffer is cleared as clearLive, so liveReader() is nullptr until
    ///   the next world key), sets the stem and its start stamp (`now_unix_s`, the live reader's
    ///   header), and opens a new file when recording is wanted.
    /// \throws std::runtime_error when the file it opens cannot be created; wanted is then false.
    void restartMap(std::string const& map_stem, std::int64_t now_unix_s);

    /// \brief How many times the live buffer was emptied since construction: each clearLive call,
    ///   including the ones beginMap (on a change of stem) and restartMap (after the first map)
    ///   make. Always 0 when `settings.live_buffer` is off.
    [[nodiscard]] std::uint64_t liveClears() const;

// src/unbound/session/session_replay.hpp
/// \brief `replay.restartMap(stem, nowUnixSeconds())`, logging a file that cannot be created as
///   "[<log_tag>] recording failed: <what>" instead of throwing.
/// \pre log_tag is a non-null, NUL-terminated string.
void restartReplayMap(replay::RecordingSession& replay, std::string const& stem,
                      char const* log_tag);

// src/unbound/session/host_commands.hpp, executeHostCommand \detail, per command:
//   - ChangeMapCommand success: ... then `restartReplayMap(replay, stem, log_tag)` (a new map
//     recording even when the stem is the current one).
//   - RestartCommand: rebuild; then `restartReplayMap(replay, map_stem, log_tag)`; `world_rebuilt`.
//   - SetModeCommand{kind}: `mode_rules` and `setModeRules`, rebuild, `resetTeamsForNewMode()`,
//     then `restartReplayMap(replay, map_stem, log_tag)`; `world_rebuilt` and `mode_changed`.

// src/unbound/session/live_spool.hpp, LiveSpool
    /// The live reader's start, the tick of its world there and the liveClears() value it was read
    /// at; re-read when the start or the clears count changes.
    std::optional<FirstTick> first_tick;
```

### Blast radius

- `//src/unbound/replay:recording_session`: 24 dependents (header: two declarations).
- `//src/unbound/session:session_replay`: 13; `//src/unbound/session:host_commands`: 11 (Doxygen only); `//src/unbound/session:live_spool`: 9; `//src/unbound/session:client_session`: 5 (Doxygen only).
- Size: about 9 files (`recording_session.hpp/.cpp`, `session_replay.hpp/.cpp`, `host_commands.hpp/.cpp`, `client_session.hpp/.cpp`, `live_spool.hpp/.cpp`), 2 modules, about 60 coder turns.

### Derived data

None. The replay file format is unchanged; files simply split at a rebuild. `docs/PLAYTEST.md` P-HUD-32 (duel summary) stays valid.

## Acceptance criteria

- `RecordingSession::restartMap` with the current stem clears the ring and the live buffer (`liveReader()` nullptr until the next world key, `liveClears()` raised by 1 with the live buffer on), and with recording wanted opens a new file. With a different stem it behaves as `beginMap`; before any map it is `beginMap`.
- `beginMap` keeps its contract (the same stem again changes nothing).
- After `executeHostCommand` runs `RestartCommand`, `SetModeCommand` or a `ChangeMapCommand` naming the current stem, the target's live buffer is empty and refills from the rebuilt world. Once it holds a world again, the world at its start has a tick at or after the rebuilt world's initial tick and at or before the host's current tick.
- A joining client whose host rebuilds on the same map name, once its live buffer holds a world again, publishes a `SessionView::rewind_first_tick` at or after the map-change Welcome's world tick and at or before the client's current world tick.
- A joining client following a map change to a new name begins exactly one new map recording for it (one file when `client_record_replays` is on).
- The live spool re-reads `rewind_first_tick` after every live clear, also when the new buffer's start equals the old one.
- `bazel test //src/unbound/replay/... //src/unbound/session/...` passes.

## Test contract

- `restartMap`: before any map (equals `beginMap`: stem set, no clear counted); same stem after a map (live buffer emptied, `liveClears` +1, ring emptied, new file when recording was started, the old file closed and `status().saves` unchanged); different stem (as `beginMap`); live buffer off (`liveClears` stays 0). A file that cannot be created throws and leaves wanted false (as `beginMap`).
- `liveClears`: counts `clearLive`, `beginMap`'s stem change and `restartMap`; `beginMap` with the same stem and the first `beginMap` do not count.
- `restartReplayMap`: a failing file creation is logged, not thrown (as the `beginReplayMap` test does).
- `executeHostCommand`: for `RestartCommand`, `SetModeCommand` and `ChangeMapCommand` of the current stem, the target's `RecordingSession` (server role, live buffer on, fed a few `serverTick`s before) has `liveClears()` raised by one after the call; a failed map load leaves it unchanged.
- `publishLiveOrSpooled`: with a buffer read, then `clearLive` and a refill whose start equals the old start, the published `rewind_first_tick` is the new buffer's first world tick.

Smoke (session package, like `highlight_smoke_test`): a `GameHost` with the ego feeding a server-role `RecordingSession` with the live buffer. Run some ticks, run `executeHostCommand(RestartCommand)`, run more ticks, then `startHighlight(*replay.liveReader(), head, k_ego_agent_id, <a tick of the rebuilt world in the buffer>)` returns a kill-cam state, and `ui::awardReplayable` for an award at that tick with the published `rewind_first_tick` is true.

Do not test: file names, the exact first tick (only the bounds in the acceptance criteria), log text beyond what the helpers' Doxygen states.

## Playtest steps

P-HUD-35 Highlights after a rebuild (`./play --host` + `./play --connect <ip>`, `game_mode = duel`, `score_limit = 1`; 1280x720 and 1920x1080): play one set and confirm an award highlight plays on both machines. Then `/force mode tdm` and `/force mode duel` (or `/vote drop arena` on drop), play a set (an arena match to its limit): on both machines the awards with a moment are clickable and replay the right moment. Also after `/force restart`. Wrong: an award not clickable, or a highlight showing the world from before the rebuild.

## Sequencing

1. `replay`: `restartMap` and `liveClears` (header and source; builds and passes).
2. `session_replay`: `restartReplayMap`.
3. `live_spool`: the first-tick cache keyed on `liveClears`.
4. `host_commands`: the three commands call `restartReplayMap`; Doxygen.
5. `client_session`: the same-name map-change restart; Doxygen.

Each step builds on its own. Disjoint from the other plans of this series.

## Out of scope / follow-ups

- Arena score box: the developer wants the top score box in a teamless mode to show the own kills against the leader's toward the limit (today `render/hud.cpp` `drawScoreElement` shows team scores, so arena reads a plain 0). It is a HUD feature for a backlog draft of its own (developer-owned `docs/backlog/`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (none apply)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
