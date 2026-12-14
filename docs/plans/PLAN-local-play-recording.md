# PLAN-local-play-recording: record demos in local play

Status: ready
Pair: normal
Backlog source: none; `docs/issues/low-26-09-30-43-replay-record-gaps.md` item (a), developer request
Concept sources: guidance/unbound - spectating.csv row ",saved where?,"server side and client side => server-side demos can be ""enriched"" by client-side more dense input data""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Local play (`./play` without `--host` or `--connect`) records replays: F9, F10 and `/record` work there as on a listen host. Today F9 and F10 do nothing and `/record start` answers "local play does not record", so a solo demo needs `--host`.

## Scope

- In: a server-role recording of the local session (file and ring); F9, F10, `/record`; the REC and SAVED label; a new file per world rebuild (`/map`, `/restart`, mode change); auto-record from the player settings `client_record_replays`, `client_replay_fidelity`, `replay_ring` (developer decision: local play follows the player settings, not `record_replays`).
- Out: the spectator rewind buffer and kill-cam in local play; recording the tutorial; recording the simulated-ping client's predicted view; moving local play onto `GameHost`; any replay format or playback change.

## Current state

- `src/unbound/session/local_session.cpp` `runPhysicsThread` drives a bare `GameServer`, holds no `replay::RecordingSession` and takes no `ReplayRequest` buffer (`ISSUE 26-09-30-43` above it).
- `src/unbound/app/main.cpp` publishes `requests.replay` to `replay_buffer` in every net mode, but only `runHostThread` and `runClientThread` receive the buffer (comment at its declaration: "local play has no reader").
- `session/local_commands.cpp` `localCommandReply` replaces a `RecordCommand` with "local play does not record".
- The host records with `replay.serverTick(world, lastAppliedInput, takeRecordFeed(), presentation)` (`host_session.cpp`). The messages come from `GameHost` (`setRecordFeed`, `feedConvergent`, `tick`), which local play does not use. `isRecordedMessage(k_server, ...)` (`replay/stream_memory.cpp`) keeps: roster, spawn markers, stats, session info, match state, sim rules (the convergent group), chat line, match event, match summary, agent loadouts, game events.
- The host executes `RecordCommand` inline in `session/host_commands.cpp`.
- `RecordingSession` (`replay/recording_session.hpp`) needs nothing from the network; `StreamMemory` keeps the latest convergent messages and rewrites them after every world key, so a file started by F9 mid-session is complete.

## Design

- `server/record_feed.{hpp,cpp}` (new, target `//src/unbound/server:record_feed`): the two builders both sessions need, moved out of `GameHost`. `GameHost::scores()` and the game-event block of `GameHost::tick` call them; `game_host.hpp` does not change.
- `session/local_record.{hpp,cpp}` (new, target `//src/unbound/session:local_record`): `LocalRecordFeed` builds one tick's record messages from a `GameServer`.
- `session/session_replay`: `runRecordCommand`, moved out of `host_commands.cpp` and used by both (new dep `//src/unbound/server:server_command`).
- `local_session.cpp`, when `replay_settings` is set:
  - Before the first publish: `RecordingSession(Role::k_server, *replay_settings)`, `setServerViewer(k_ego_agent_id)`, `beginReplayMap(rec, stemOfMapPath(loaded_map_name), "local")`, `session_view.setReplayStatus`.
  - Requests: a new `ReplayRequest` (own `RequestCursor`) is run with `runReplayRequest` and its line published through `local_server_line`.
  - Pending commands: a `RecordCommand` goes to `runRecordCommand` (empty result: no line), never to `executeLocalCommand`. `CommandContext::recording` = `rec.status().recording`, `replay_fidelity` = `replay_settings->fidelity`; pass `records = true` to `localCommandReply`.
  - `refresh_after_rebuild`: `restartReplayMap(rec, stemOfMapPath(loaded_map_name), "local")` and `feed.reset()`.
  - After the server tick, on both ping paths, in a `session.record` profile scope: `rec.serverTick(server.state(), &server.history().newest().input, feed.afterTick(server, facts, chat), server.presentation())`, then clear `chat`. `chat` holds this iteration's posted `ChatLine` from `handleChatOrCommand` and every `server.spotLines()` entry (all, not only the ego-visible ones).
  - `facts`: the roster tags `publish_local_tag` builds (keep them in a local), `SessionInfoData{server.state().rules.constraint, respawn_delay_s, 0.0, loaded_map_name, true}`, `mode_changes`.
  - Each published iteration: `session_view.setReplayStatus(rec.status())`.
- Without `replay_settings`: a replay key press publishes the server line "local play does not record"; `/record` behaves as today.
- `main.cpp`: `local_replay_settings = client_replay_settings` with `live_buffer = false`; pass `&replay_buffer` and `tutorial_active ? std::nullopt : std::optional{local_replay_settings}` to `runPhysicsThread`. `ring` is already `config.replay_ring`.
- Behaviour that follows and is accepted: recording time counts sim ticks, so a slow-motion session plays back at 1x and a pause leaves no gap; a key or `/record` sent while paused is handled on resume; the simulated-ping path records the server's authoritative world, not the prediction.
- No new config key, binding, wire or file format change. `session -> server` and `session -> replay` are already allowed edges.

### Public API sketch

```cpp
// server/record_feed.hpp
/// \brief One scoreboard row per entry of `server.stats()`, in its order.
/// \detail score = scoreboardScore, team = teamOf, role = agentRole or k_flex, name = nameOf cut
///   byte-wise to k_max_player_name_bytes, present = isPresent.
[[nodiscard]] std::vector<ScoreEntryData> scoreEntries(GameServer const& server);

/// \brief The k_game_events datagrams a recording gets for one tick: toNetEvents(events) followed
///   by bounceNetEvents(events.bounces), in runs of at most k_max_game_events_per_message, each
///   stamped with `map_generation`; empty for a tick with neither.
[[nodiscard]] std::vector<std::vector<std::byte>> recordedGameEventDatagrams(
    WorldStepEvents const& events, std::uint32_t map_generation);

// session/local_record.hpp
/// \brief What a local recording states that its GameServer does not know.
struct LocalRecordFacts {
    std::vector<AgentIdentity> roster;  ///< the named players, as published to the view
    SessionInfoData session;            ///< constraint, respawn delay, map
    std::uint32_t mode_changes = 0;     ///< `/mode` commands run so far
};

/// \brief Local play's record feed: the server-role messages a GameHost would queue
///   (GameHost::setRecordFeed), built from an in-process GameServer.
class LocalRecordFeed {
   public:
    /// \brief The datagrams of the tick `server` just ran, in this order: k_agent_loadouts of
    ///   loadoutChanges() (at most 255 rows each); one k_match_event per matchEvents(); one
    ///   k_match_summary per matchSummaries(); recordedGameEventDatagrams(events(), 0); one
    ///   k_chat_line per `chat` entry; then convergent messages.
    /// \detail Convergent group, in order: roster, spawn markers (always empty), stats
    ///   (scoreEntries), session info, match state (matchStateData() with facts.mode_changes), sim
    ///   rules (match().phase, state().rules.friendly_fire). The first call after construction or
    ///   reset(), and every k_roster_rebroadcast_ticks-th call counted from it, emits all six.
    ///   Any other call emits only those of roster, session info, match state and sim rules whose
    ///   bytes differ from the ones last emitted.
    /// \pre `server.tick()` has run at least once.
    [[nodiscard]] std::vector<std::vector<std::byte>> afterTick(GameServer const& server,
                                                                LocalRecordFacts const& facts,
                                                                std::span<ChatLine const> chat);
    /// \brief Makes the next afterTick a first call (a new map recording).
    void reset();
};

// session/session_replay.hpp
/// \brief Runs one accepted `/record` command and returns the line reporting it.
/// \detail k_start: start(command.fidelity) -> "recording to <name>", or
///   "recording failed: <what>". k_stop: stop() -> "saved <name>", or "" when nothing was
///   recording. Chat-sanitized like runReplayRequest.
/// \pre `replay.beginMap` was called.
[[nodiscard]] std::string runRecordCommand(replay::RecordingSession& replay,
                                           RecordCommand const& command);

// session/local_commands.hpp: changed signature
/// \detail `records`: whether this session records. With it a RecordCommand reply is returned
///   unchanged; without it, as before, its lines become "local play does not record" and the
///   command is dropped.
[[nodiscard]] CommandReply localCommandReply(CommandReply reply, bool records = false);

// session/local_session.hpp: two trailing parameters
/// \detail `replay_buffer` (nullable: no replay keys) carries F9/F10 presses. `replay_settings`
///   (nullopt: this session does not record, no file is touched) records the session as
///   Role::k_server with k_ego_agent_id as the viewer: a file per world (begun at start and on
///   every rebuild), `record_on_start` and `ring` honoured, replies as server chat lines,
///   SessionView::replay_status kept current. A key press without settings is answered
///   "local play does not record". While paused neither is handled.
void runPhysicsThread(/* existing parameters */,
                      SnapshotBuffer<ReplayRequest>* replay_buffer = nullptr,
                      std::optional<replay::Settings> replay_settings = std::nullopt);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `local_session.hpp` | `//src/unbound/session:local_session` | 11 |
| `local_commands.hpp` | `//src/unbound/session:local_commands` | 14 |
| `session_replay.hpp` | `//src/unbound/session:session_replay` | 31 |
| `game_config.hpp` (comments only) | `//src/unbound/config:config` | 139 |

`game_host.cpp` (target 82 rdeps) changes without its header. About 18 files, over the dozen: the excess is two small new leaf pairs, the call-site updates and comment or doc lines, so it stays one plan. Modules: server, session, app. About 80 coder turns.

### Derived data

None: no format, snapshot, hold table or map changes.

## Acceptance criteria

- In local play F9 starts a recording and F9 again saves it; F10 saves the ring with `replay_ring = true` and reports "replay ring is off" without it; each answer is a server chat line.
- `/record`, `/record start [low|high]` and `/record stop` give the host's lines in local play.
- With `client_record_replays = true` a local session writes a `-server-<fidelity>.replay.ubd` file from its start; with it false nothing is written until F9 or `/record start`.
- `record_replays` has no effect on local play.
- `/map`, `/restart` and a mode change while recording close the file and open one for the new world.
- The tutorial writes no file, whatever the settings.
- `./play --replay` on a local recording shows the recorded ego's view, its name, the match HUD, the scoreboard, the kill feed and effects.
- `GameHost` uses `scoreEntries` and `recordedGameEventDatagrams`; no second copy of either rule exists.
- The same ticks are simulated with and without recording.
- `docs/issues/low-26-09-30-43-replay-record-gaps.md` and both `ISSUE 26-09-30-43` comments (`local_session.cpp`, `server/chat_commands.cpp`) are gone.

## Test contract

- `scoreEntries`: one row per stats entry; an over-long name is cut to `k_max_player_name_bytes`; a server without stats gives an empty list.
- `recordedGameEventDatagrams`: no events and no bounces give nothing; bounces alone give a message; one event over the per-message maximum gives two; decoding yields events then bounces and the given generation.
- `LocalRecordFeed::afterTick`: first call emits the six convergent messages in order; an unchanged next call emits none of them; a roster or match-phase change emits that message only; the cadence call emits all six; `reset()` makes the next call a first call; chat lines and match events pass through, decodable.
- `runRecordCommand`: start while idle and while recording, stop while recording and while idle, an uncreatable directory.
- `localCommandReply`: a RecordCommand with `records` false (today's answer) and true (unchanged); other commands unaffected by `records`.
- Smoke, through `runPhysicsThread` with a temporary directory:
  - `record_on_start`, bots, an ego spawned: after stopping the thread, one file decodes through `replay::ReplayReader` with worlds, the ego as viewer, and roster, stats and match state among the convergent messages.
  - `record_on_start` false, a replay toggle, then another: exactly one file, and `SessionView::replay_status` shows recording then a save.
  - `/restart` while recording: two files.
  - `replay_settings` nullopt: no file; a replay key and `/record start` are answered "local play does not record".
- Not to be tested: file name timestamps, byte sizes, the cadence's numeric value, tick counts per wall time.

## Playtest steps

- P-REP-93 Local-play demo (`./play`, player config `client_record_replays = false`, `replay_ring = true`, `bots = 4`, 3D, 1280x720): spawn, press F9, fight for a minute with disc and chaingun, die once, press F10, press F9; then `./play --replay replays/<file>` on both files. Correct: "REC low" while recording, "SAVED <name>" after each save; playback shows your view, your own name, projectiles, explosions, kill feed and scoreboard, and runs at the speed you played. Wrong: no file, a free camera instead of your view, missing effects or names, or a replay that will not open.
- Supersedes: the "Local play `/record start`" bullet of P-REP-01 (delete the bullet, keep the step).

## Sequencing

Each step builds on its own.

1. `server/record_feed` and `GameHost` using it.
2. `runRecordCommand` in `session_replay`, `host_commands.cpp` using it.
3. `session/local_record`.
4. `localCommandReply(reply, records)`.
5. `runPhysicsThread` parameters and wiring; the 14 calls in `local_session_test.cc` get `nullptr, std::nullopt` appended (`std::jthread` does not apply default arguments); `main.cpp` passes the real values. Update the `local_session.hpp` Doxygen ("Local play does not record replays ..." paragraph and the profile scope list), the `local_commands.hpp` Doxygen and the `replay_buffer` comment in `main.cpp`. Delete the issue file and its two code comments.
6. Comments and docs: `game_config.hpp` (`client_record_replays` / `replay_ring` comment: local play too; `bind_replay_record`: drop "inert in local play"), `docs/KEYS.md` (the F9 row and the `/record` paragraph). Leave `docs/status/network.md`, `STATUS.md` and `PLAYTEST.md` to the orchestrator.

`PLAN-stress-host-profile.md` also edits `game_host.cpp`, in `tick`'s joiner part; whichever lands second merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (`main` at c76b531 or shortly before).
- [x] No geometric, manoeuvre or search premise, so no probe. That a feed built from `GameServer` plays back correctly is covered by the smoke test and P-REP-93, not established yet.
- [x] Playtest steps hold only what a human must see and name what they supersede.
- [x] P-REP-93 is free; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in.
- [x] Simulation invariants hold: recording only reads the server.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
