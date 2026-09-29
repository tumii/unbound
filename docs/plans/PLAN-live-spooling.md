# PLAN-live-spooling: pause, rewind and catch up while spectating a live match (R6 of the replay series)

Status: ready
High pair: yes (touches the client and host thread mains' publishing path and the shared playback engine)
Backlog source: docs/backlog/add-replay-capabilities.md:
> - spectator hud also has play/pause buttons, a timeline where one can click to jump to that point in time (for live spectating this is a bonus to work, for offline replay review a must)
> - spectator hud also has a speed dial, allowing to set virtual tick rate slower/faster (faster only if behind current server now) and also set the tick rate to reverse to spool back, look at a scene forward/backwards
> [...] judge the size of a replay and feasibility of the live stopping, spooling on client side as spectator.

Concept sources: `csvs/unbound - spectating.csv` "in-game: connect with usual client [...] just fly around as "ghost"; e.g. for admins"; "out-of-game: use demo player to access server-side stream, has certain delay [...] e.g. for casters".
Depends on: **R1** (`RecordingSession`, `Recorder`), **R2** (`ReplayReader`, `PlaybackClock`, `runReplayThread` publishing, tape-like sound), **R4** (timeline, transport and speed dial elements; they draw as soon as a live spectator publishes an active `PlaybackView`).
Owner of the plan: planner + developer.

## Goal

A spectator watching a live match can:
- pause it, rewind it and replay a moment in slow motion or backwards;
- then catch up faster than real time back to live.

This uses the same keys and HUD as a replay, because the client already keeps the match in memory (R1's recorder writing into a growing in-memory replay). It is the feasibility question the draft asked; R1 judged it feasible (about 2 MB/min).

## Decisions (developer 2026-09-29; planner where marked)

- **Buffer length: the whole match.** It is cleared on a map change and on a reconnect, and never written to disk unless recording.
- Planner decision: the buffer runs for **every joined client and listen host** (a player who switches to spectating mid-match can rewind the whole match). Player-domain setting `spectator_rewind_buffer` (default true) turns it off to save memory.
- Planner decision: spooling controls work **only while watching** (`BodilessKind::k_watching`). Joining a team or spawning returns to live and disables them.
- "Faster only if behind" (draft): speeds above 100 % are allowed only while not live. Reaching the live head while playing forward returns to live at 100 %.
- The buffer is low fidelity (20 Hz, interpolated like R2), whatever the file recording's fidelity.

## Scope

- In:
  1. `replay::Settings::live_buffer` and `RecordingSession::liveReader()`: a low recorder whose records are appended to a growing in-memory `ReplayReader`, cleared on a map roll and by `clearLive()`.
  2. `ReplayReader::append(std::vector<Record>)` (incremental indexing) and `PlaybackClock::setEnd`.
  3. `app:session_feed`: the reader-to-`SessionView` publishing of R2's thread, extracted as `SpoolPublisher` and used by both `runReplayThread` (unchanged behaviour) and the live threads.
  4. `runClientThread` and `runHostThread`:
     - a live/spool state: live publishes as today;
     - spooled publishes from the live reader through `SpoolPublisher` under a clock whose end follows the buffer head;
     - playback commands accepted while watching;
     - `PlaybackView` published with `live`/`at_live`.
  5. `main.cpp`: the playback keys (R2) and R4's spectator HUD playback elements active for a live watcher. End means "go live". The label shows "LIVE" or the delay behind live.
  6. Player config `spectator_rewind_buffer`.
- Out:
  - Rewinding as a player with a body (the sim is live; this is spectating only).
  - A caster delay mode (a fixed delay behind live, from the CSV's out-of-game spectating; follow-up).
  - Saving the live buffer to a file (R1's F10 ring already covers the last minute).
  - Dedicated server–side spooling.

## Current state

- R1: `replay::RecordingSession` (server and client roles; `serverTick`, `clientTick`/`clientWorld`/`clientMessage`/`clientViewer`/`clientOwnTick`; `beginMap` rolls; `StreamMemory` keyframe groups), `Recorder`, `Record`.
- R2:
  - `ReplayReader(DecodedReplay)` (indexes once: world index, segment cache, convergent and one-shot index, viewer);
  - `PlaybackClock(start, end)` (speed, pause, jumps; pauses at the ends);
  - `runReplayThread` (per-iteration publish steps 1–7);
  - `PlaybackView{active, file_name, start_ns, end_ns, position_ns, percent, paused, viewer}` (moved to `render/view_state.hpp` by R4);
  - `PlaybackCommand` and the key routing in `main.cpp` (replay mode only);
  - `playbackLabel`.
- R4: `timeline`/`transport`/`speed_dial` draw while `HudState::playback` is active; `spectatorHudHit` → `PlaybackCommand`s.
- Live threads: `runClientThread` composes `render_world` and publishes it (`session.cpp` ~2812–2856); `runHostThread` publishes `host.state()`. The watching state: `current_bodiless_kind()` in the client thread; `usesSpectatorCameras` in `main.cpp`.

## Design

### Buffer

- **Enabling:** `Settings::live_buffer = true` makes the session keep, in addition to any file and ring, a `Recorder(role, k_low)`. After every feed call its records are appended to an owned `ReplayReader` (created on the first world key). The file header's fields are the reader's `header()` (`started_unix_s` = the `beginMap` time).
- **Clearing:**
  - `beginMap` with a new stem clears it (a fresh recorder and reader);
  - `clearLive()` clears it explicitly; the client thread calls it on a reconnect Welcome;
  - there is no size limit.
- **Indexing:** `ReplayReader::append` indexes the new records exactly as the constructor would have, had they been in the file. Querying a time at or beyond the last world returns the last world. The segment cache stays valid for segments that are complete.

### Live and spooled

Per thread, the state is `live` (the default) or `spooled`, with a `PlaybackClock` whose end is kept equal to the live reader's `end()` every iteration (`setEnd`).

| Event (watching only) | From live | From spooled |
|---|---|---|
| `k_toggle_pause` | spooled, paused, position = head | toggle pause (clock rule) |
| `k_slower` | spooled at head, percent = 95, playing | clock `slower` |
| `k_faster` | ignored (already live) | clock `faster` |
| `k_reset` | ignored | percent 100, playing (stays spooled until the head) |
| `k_jump_by(d)` | d < 0: spooled at head + d, playing at 100; d ≥ 0 ignored | clock `jumpBy`; landing on the head → live |
| `k_jump_to(t)` | t < head: spooled at t, playing at 100; else ignored | t ≥ head → live; else clock `jumpTo` |
| End key / `k_jump_to(end)` | ignored | live |
| forward play reaches the head | – | live |
| the viewer leaves watching (spawns or joins a team) | – | live; commands ignored until watching again |

- **Spooled publishing:** `SpoolPublisher::publish(reader, clock, …)` gives the world, the view messages, the event/chat window, the tape-like sounds, the loops, and trail resets, exactly as R2's thread does. The live reception keeps running underneath (predicting, reconciling, recording); only its publish, its sounds and its loops are suppressed.
- **Live publishing:** unchanged, plus `PlaybackView{active = watching && buffer present, live = true, at_live = true, start = reader start, end = head, position = head, percent = 100, paused = false}`.
- **Spooled `PlaybackView`:** `live = true`, `at_live = false`, the clock's position, percent and pause.
- **Returning to live** re-publishes the live world at once, and calls `resetRounds()` (trails from the spooled time must not persist).

### Thread parameters

`runClientThread` and `runHostThread` gain `SnapshotBuffer<PlaybackCommand> const* playback_commands` (request-id edge, like R2's). Their `replay::Settings` get `live_buffer = config.spectator_rewind_buffer`.

### main.cpp

- The playback keys of R2 and R4's HUD actions are routed to the live thread's `PlaybackCommand` buffer while the local player is watching (live client or listen host), exactly as in replay mode.
- End sends `k_jump_to(INT64_MAX)` (clamped: live).
- The label is `playbackLabel`, extended:
  - at live: "LIVE";
  - spooled: "LIVE −m:ss  <percent> %" (the delay behind the head), plus "  PAUSED".
- R4's transport ⏭ button (+30 s) past the head goes live.

### Numbers

| Constant | Value | Source |
|---|---|---|
| step from live on slower | 95 % | clock rule: one `k_speed_step_percent` below 100 |
| buffer fidelity | low (`k_low_period_ticks`) | developer: whole match at ≈ 2 MB/min |
| buffer length | whole map | developer |

### Public API sketch

```cpp
// src/unbound/replay/recording_session.hpp  (additions)
struct Settings {
    // ... R1 fields ...
    bool live_buffer = false;  ///< keep the whole map in memory as a readable low replay
};
class RecordingSession {
    // ... R1 ...
    /// \brief The live buffer's reader: nullptr when `live_buffer` is off or no world key has been
    ///   recorded since the last clear; otherwise every record fed since then, readable up to the
    ///   latest world.
    [[nodiscard]] ReplayReader const* liveReader() const;
    [[nodiscard]] ReplayReader* liveReader();
    /// \brief Empties the live buffer (the next feed starts a new one at recording time 0).
    void clearLive();
};
// beginMap's \brief gains: "a new stem also clears the live buffer".
```

```cpp
// src/unbound/replay/reader.hpp  (additions)
    /// \brief Constructs an empty reader for `header` (no world yet: `hasWorld()` false; `start`,
    ///   `end`, `worldAt` are then preconditions violated).
    explicit ReplayReader(Header header);
    [[nodiscard]] bool hasWorld() const;
    /// \brief Indexes `records` as if they had followed the existing ones in the file.
    /// \pre Their times are >= the last existing record's time.
    void append(std::vector<Record> records);
```

```cpp
// src/unbound/replay/playback_clock.hpp  (addition)
    /// \brief Moves the end to `end` (>= start); the position is clamped to the new range; the
    ///   pause state is unchanged.
    void setEnd(NanosecondI64 end);
```

```cpp
// src/unbound/app/session_feed.hpp  (addition)
/// \brief R2's per-iteration publish-from-a-reader (world with prev_position continuity, view
///   messages from `convergentAt`, one-shot window, tape-like sounds, loops, trail reset, the
///   PlaybackView), shared by runReplayThread and the live threads' spooled state.
class SpoolPublisher {
   public:
    /// \brief Publishes the frame for `clock`'s position into `view` and pushes its sounds and
    ///   loops; `jumped` is whether a jump happened since the previous call; `live` and `at_live`
    ///   land on the PlaybackView unchanged.
    void publish(replay::ReplayReader& reader, replay::PlaybackClock const& clock, bool jumped,
                 bool live, bool at_live, std::string const& file_name, std::int64_t now_ns,
                 SessionViewBuilder* view, SoundQueue* sound_queue, LoopQueue* loop_queue);
    /// \brief Forgets the previously published world (the next publish has no prev_position
    ///   continuity).
    void reset();
};
// render/view_state.hpp PlaybackView gains:
    bool live = false;     ///< the playback runs over a live match's buffer
    bool at_live = false;  ///< showing the live world itself (position == head)
// playbackLabel gains: live && at_live -> "LIVE"; live && !at_live -> "LIVE -m:ss  <percent> %"
//   (+ "  PAUSED"), the delay being end - position.
```

## Acceptance criteria

1. Build, tests, `unused_deps.py --check`, `dependency-graph.sh --check` green; no new rule.
2. As a live spectator (joined client and listen host), each row of the state table holds.
3. Rewinding shows the match as it happened: the published world at a buffer time equals `reader.worldAt` of that time, for server-role (host) and client-role (client) buffers.
4. Faster than 100 % is only possible while behind. Reaching the head while playing forward returns to live without a visible jump (the last spooled world is the head world).
5. Spawning or joining a team while spooled returns to live, and the controls stop working.
6. A map change and a reconnect clear the buffer; the timeline restarts.
7. `spectator_rewind_buffer = false`: no buffer, and the playback controls and HUD elements stay hidden for live spectators.
8. `runReplayThread` behaves as before (R2's tests still pass through `SpoolPublisher`).
9. Memory: after 20 minutes of an 8-player match the buffer holds under 60 MB (measured in the playtest; the bound is 1.5 × R1's ≈ 40 MB estimate, a margin for the decoded segment cache and the index).

## Test contract

- **`ReplayReader::append`**:
  - a reader built from a file's first k records plus `append` of the rest answers `worldAt`, `convergentAt`, `oneShotsBetween`, `viewerAt`, `start` and `end` exactly like a reader built from the whole file, for several split points (inside a segment, at a key, before the first key);
  - empty reader: `hasWorld()` false until a key arrives.
- **`PlaybackClock::setEnd`**: growth keeps the position; shrinking below the position clamps it; the pause state is kept; `advance` stops at the new end.
- **`RecordingSession` live buffer**:
  - off → `liveReader()` null;
  - on → null until the first world key, then a reader whose `end` follows the feeds;
  - `beginMap` with a new stem and `clearLive` empty it;
  - a file recording and a ring running at the same time are unaffected (their files are identical to a session without the buffer).
- **Live/spool state machine**: implement it as a pure function in `app:session_feed` (`nextSpoolState(state, command, watching, head) -> state`) and test every table row, including "reaching the head" through `advance`, and leaving watching.
- **`playbackLabel`**: "LIVE", the delay format, PAUSED.
- **Smoke (`app/live_spooling_smoke_test`)**: a `GameHost` with bots and one client-role `RecordingSession` with `live_buffer`, fed from a `GameClient`-free loop (client role fed with the host world as the presented world). Drive `SpoolPublisher` with a clock:
  - pause at the head;
  - jump back 10 s;
  - the published position is 10 s behind;
  - faster to 200 %, and it reaches the head and reports live.
- **Do not test:** memory figures, wall-clock precision, rendering.

## Playtest steps

1. Join a bot match, press F8 to watch. The label reads "LIVE"; the timeline shows the match so far.
2. Keypad /: frozen, label "LIVE −0:0x PAUSED" counting up. Keypad −: plays at 95 %; further down into reverse. Left ×3: 15 s back. Keypad + to 200 %: it catches up and shows "LIVE" again.
3. Click on the timeline halfway: that moment of the match; End: straight back to live.
4. While rewound, join a team (F1 or the team keys): back to live, the controls stop.
5. `/map` another map: the timeline starts over.
6. After 20 minutes with 8 players, note the client's memory (task manager) for STATUS.
7. `spectator_rewind_buffer = false`: no timeline, no controls while watching.

## Sequencing

1. `ReplayReader(Header)`, `hasWorld`, `append` + tests; `PlaybackClock::setEnd` + tests.
2. `Settings::live_buffer`, `liveReader`, `clearLive` + tests.
3. Extract `SpoolPublisher` from `runReplayThread` (R2's smoke test must stay green; behaviour identical) + the pure `nextSpoolState` + tests.
4. `PlaybackView::live/at_live`, `playbackLabel` extension + tests.
5. `runClientThread` and `runHostThread` live/spool wiring; config `spectator_rewind_buffer`.
6. `main.cpp` key and HUD routing for live watchers + smoke test.

Steps 5–6 touch `app/session.cpp` and `app/main.cpp`, so they must not run in parallel with any other plan editing them.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source.
- [x] No new dependency edge; no cycle.
- [x] Simulation untouched (the live client keeps predicting; only publishing switches).
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
