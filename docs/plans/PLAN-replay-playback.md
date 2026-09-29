# PLAN-replay-playback: watch a replay file (R2 of the replay series)

Status: ready
High pair: yes (new playback engine, a fourth session thread main, audio change, main.cpp mode)
Backlog source: docs/backlog/add-replay-capabilities.md:
> the replay shall be able to reproduce the players view as exactly as possible
> since we have the snapshots, the play shall also be fast-fowardable, slowable, pausable, reversable and jumpable.
> [...]
> - spectator hud also has a speed dial, allowing to set virtual tick rate slower/faster [...] and also set the tick rate to reverse to spool back, look at a scene forward/backwards
> - default keys:
>   - as single-player tick rate changes, but allowing for negative tick rates

Concept sources: `csvs/unbound - spectating.csv` "watched how?: external demo player [...] (including fast forward, rewind etc.)"; "demos, format: [...] with snapshots (for faster jumping back&forth)".
Depends on: **PLAN-replay-recording (R1) landed** (file format, `replay:codec`, `ChainDecoder`, `replay_format.hpp`). Uses its API as written there.
Owner of the plan: planner + developer.

## Goal

`./play --replay FILE` opens a recorded file and plays it in the game window. You can play, pause, change speed from −400 % to 400 % in 5 % steps, and jump. The existing spectator cameras show it, and following the recording's viewer in first person shows that player's own view. Slow motion stays smooth for 20 Hz files, and sound follows the playback like a tape. This is the first watchable replay, and the engine R4 (HUD timeline) and R6 (live spooling) drive.

## Decisions taken with the developer (2026-09-29)

- Low-fidelity files are **interpolated** to a smooth world between recorded worlds. Positions, velocities, look and aim move continuously. Discrete state (health, weapon, flag holder, phase) switches at the recorded world.
- **Tape-like sound:** one-shots play at any speed, with pitch and duration scaled by |speed| (clamped 0.25×–4×), reversed in reverse. Silent while paused and on a jump. Loops follow the world with pitch × |speed|.
- **Keys:** speed on the keypad as the dev time scale (+/− 5 % of normal, `*` resets to 100 % playing, `/` toggles pause). Minus continues through zero into reverse down to −400 %, and 0 % is skipped. Jumps: Left/Right ∓5 s, with Shift ∓30 s; Home to start; End to end. All are rebindable and read only while a replay plays.

## Scope

- In:
  1. `replay:playback`: `ReplayReader` (indexes a decoded file; world at any time, convergent state at a time, one-shots between two times, viewer at a time), `interpolateWorld`, `PlaybackClock`.
  2. `audio`: `SoundEvent::playback_rate`, `LoopSource::rate`, pure `retimeTone`, applied on the sound thread.
  3. `app:session_feed`: the view helpers now private to `session.cpp` (chat ring, match-event ring, match view, loops, sound point, map path) moved to a shared file, plus `applyViewMessage` for the view-only messages.
  4. `app:replay_thread`: `runReplayThread` publishes a `SessionView` every 10 ms of wall time from the reader and the clock, with sounds and loops.
  5. `main.cpp`: `--replay FILE` (`NetMode::k_replay`), map from the header, the spectator setup (bodiless watcher, follow the viewer in first person with its recorded look), playback keys, and the playback label.
  6. Bindings `bind_replay_back` (Left), `bind_replay_forward` (Right), `bind_replay_start` (Home), `bind_replay_end` (End). `docs/KEYS.md` rows.
- Out:
  - New cameras, fly-to, top view, the free cursor (R3); the HUD timeline and buttons (R4); the browser list (R5); live spectators (R6).
  - Projectile trails while playing in reverse. The renderer's trail history is forward-only, so trails are cleared in reverse and after a jump. This is logged as a follow-up.
  - Melee-swing and mine beep sounds in playback (the client derives those from state edges; follow-up).
  - Opening a replay from the in-game menu; leaving a replay into another mode (Esc menu → Quit ends the process as today).
  - A replay of a map whose file is missing: the launch fails with a message.

## Current state

- R1 (landed before this plan): `src/unbound/replay/` `replay_format.hpp` (`Header`, `Record`, `RecordKind`, `k_low_period_ticks`, `k_keyframe_period_ticks`), `replay_codec.hpp` (`decodeReplay`, `DecodedReplay`, `ChainDecoder`), `stream_memory.hpp` (`isConvergentMessage`). World records are `serializeWorldState(world, k_full | k_loadouts)`; server files hold the authoritative world, client files the presented world. Both carry `k_message` datagrams and `k_viewer`.
- Session threads: `app/session.hpp/.cpp` (`runPhysicsThread`, `runHostThread`, `runClientThread`), each publishing `SessionView` through `SessionViewBuilder` (`app/session_view.hpp`). The view helpers `publishChatLine` (650), `pushMatchEvent` (663), `makeMatchView` (678), `collectLoops` (772), `toSoundVec3` (732), `nowNs` (641), `mapPathForStem` (253), and the roster/stats/spawn-marker conversions in `runClientThread`'s switch (2445–2480) are file-local.
- Spectating: `ui/spectate.hpp` (`SpectateState`, `nextSpectateTarget`, `followedAgent`, `listenerPose`), `ui/join_flow.hpp` `usesSpectatorCameras(has_body, BodilessKind::k_watching)`. `main.cpp` F6 follow↔fly, F7 next, Z view cycle (`spectate_view`); the 3D renderer's `integrateFly` (`renderer3d_impl.cpp:523`).
- Time scale: `app/time_scale.hpp` (dev, local only, 5..400 %, pause), keys `bind_time_*` (keypad), label `drawTimeScaleLabel` (`main.cpp:243`).
- Audio: `audio/sound.hpp` `SoundEvent`, `renderTone`, `SoundMixer`, `LoopSource`, `LoopVoice` (pitch via `loopPitchScale`); `audio/sound_player.cpp` renders each drained event with `renderTone(synthesize(event))`.
- Interpolation helper: `core/interp.hpp` (lerp to the nearest mm).
- CLI: `app/cli_args.hpp` `NetMode {k_local, k_host, k_client, k_serve}`, `parseNetConfig`.

## Design

### Modules and dependency direction

| Target | Files | Deps |
|---|---|---|
| `//src/unbound/replay:playback` | `interpolate.hpp/.cpp`, `reader.hpp/.cpp`, `playback_clock.hpp/.cpp` | `:format`, `:codec`, `:recorder` (for `isConvergentMessage`), `//src/unbound/sync:serialization`, `//src/unbound/net:messages`, `//src/unbound/physics:types`, `//src/unbound/core` (interp) |
| `//src/unbound/audio` (existing) | `sound.hpp/.cpp`, `sound_player.cpp` | unchanged |
| `//src/unbound/app:session_feed` | `session_feed.hpp/.cpp` | `app:session` view types, `net:messages`, `audio`, `ui` (as `session.cpp` today) |
| `//src/unbound/app:replay_thread` | `replay_thread.hpp/.cpp` | `:session_feed`, `replay:playback`, `audio`, `app:session` (SessionViewBuilder) |

New rule: `replay -> core`. The `app -> *` rule covers the app side. `replay:playback` never depends on app, render or audio.

### Reading

`ReplayReader` owns the `DecodedReplay` (the whole file in memory: at most ~120 MB for a 20-minute high file; accepted) and indexes it once:
- **World index:** each world record's position and time. A segment is a key and the deltas up to the next key.
- **Segment cache:** decoding a segment runs a `ChainDecoder` from its key and deserializes every world in it. The reader keeps the decoded worlds of the **one** segment it last touched, plus the one before (reverse play crosses segments backward). That is at most 2 × `k_keyframe_period_ticks` worlds (≈ 10 MB at 8 players, high).
- **World at t:** find the recorded worlds a (time ≤ t) and b (the next one). Return `interpolateWorld(a, b, (t − a.time) / (b.time − a.time))`, or a exactly when t equals a's time or b does not exist. Times before the first world give the first world.
- **Convergent state at t:** for each convergent type, the latest `k_message` with time ≤ t. The index keeps a per-type sorted time list.
- **One-shots:** every other `k_message` in time order. `oneShotsBetween(from, to)` returns those with time in (from, to] when from < to, and those in [to, from) newest first when to < from.
- **Viewer at t:** the latest `k_viewer` with time ≤ t.

### Interpolation (`interpolateWorld(a, b, f)`, pure)

- The result is `a` with, for `0 < f < 1`:
  - **Tick:** `a.tick + f·(b.tick − a.tick)` in ns (rounded) when b.tick > a.tick; otherwise `a.tick` (a world reset lies between them).
  - **Agents** present in both (matched by `agent_id`): `body.position` and `body.velocity` interpolated linearly (positions via `core/interp.hpp`); `look.view_yaw` along the shorter arc of the `u16` circle; `look.view_pitch` linearly; `look.aim_target` linearly when both have one, else a's. Agents only in `a` stay; agents only in `b` do not appear.
  - **Projectiles** by `id`: `position` and `velocity` linearly. Flags by index: `position` linearly when both are not carried.
  - **Everything else is a's.** `prev_position` is left as in a; the playback thread sets it (see the thread).
- **Boundaries:** `f <= 0` returns a exactly; `f >= 1` returns b exactly.

### Clock (`PlaybackClock`, pure)

- **Speed state:** `percent` ∈ {−400 … −5, 5 … 400} in steps of 5 (0 never occurs), and `paused`.
- **Speed keys:**
  - `faster()` adds 5, and −5 goes to +5.
  - `slower()` subtracts 5, and +5 goes to −5.
  - Both clamp at ±400.
  - `reset()` sets 100 and unpauses.
  - `togglePause()` flips pause, except that unpausing at the end with a positive speed restarts at the start, and unpausing at the start with a negative speed restarts at the end.
- **Advance:** `advance(wall_ns)` moves the position by `wall_ns × percent / 100` when not paused, clamped to [start, end]. Reaching end (forward) or start (reverse) pauses.
- **Jumps:** `jumpBy(delta)` and `jumpTo(t)` clamp, keep the pause state, and increment `jumps()`.

### Playback thread (`runReplayThread`)

Every 10 ms of wall time (`k_physics_tick_ns`; the loop paces like the other thread mains):
1. **Commands:** drain the new `PlaybackCommand`s (request-id edge) and apply them to the clock. Then `advance` by the real elapsed wall time since the last iteration.
2. **World:** `world = reader.worldAt(position)`. For every agent and projectile that was in the previously published world under the same id, and when no jump happened since, `prev_position` is set to its previously published position. Otherwise `prev_position = position`. This lets the renderer's sub-tick blend run between consecutive publishes.
3. **View:** `SessionViewBuilder::setWorld(world, k_unspawned_agent_id, {0,0,0}, BodilessKind::k_watching, k_spectator_team)`. Then rebuild the view from `reader.convergentAt(position)` through `applyViewMessage`: roster, spawn markers, stats, session info, match state (with the match view's `world_ns` = `world.tick`).
4. **One-shot history:** the chat ring and match-event ring are rebuilt every iteration from `oneShotsBetween(position − k_one_shot_window, position)` forward. Each is stamped `now_ns − (position − record time)`, so the event log shows the last 30 s of scene time at the right age whatever the speed or direction.
5. **Sounds:** when not paused and no jump happened this iteration, for each `k_game_events` message in `oneShotsBetween(previous position, position)` and each fire or explosion event in it, push a `SoundEvent` (`k_remote`; `k_local` when its owner is the viewer at position) with `playback_rate = percent / 100`. Loops: `collectLoops(world.agents)` each with `rate = percent / 100`; while paused, publish an empty loop set.
6. **Trails:** when a jump happened this iteration, or the speed is negative, call `resetRounds()` (trails cleared; see Out). Otherwise `observeRounds(world)`.
7. **Status:** `SessionView::replay_playback` = {`active` true, file name, start, end, position, percent, paused, viewer at position}. Then `publish`.

### Sound (tape-like)

- `retimeTone(pcm, rate)` (pure) resamples a mono tone for playback at `rate`:
  - With `r = clamp(|rate|, 0.25, 4)`, the output has `round(n / r)` samples, sample i taken by linear interpolation at `i × r`.
  - The output is reversed when `rate < 0`.
  - `rate == 0` is a precondition violation.
- The sound thread calls it on every event whose `playback_rate != 1.0` after `renderTone`.
- `LoopVoice` multiplies its pitch by `clamp(|rate|, 0.25, 4)` of its source.

### main.cpp

- **Launch:** `--replay FILE` → `NetMode::k_replay`, `NetConfig::replay_path` (and `explicit_mode`). Before the window opens, the file is read and decoded (`replay::decodeReplay` over the file bytes, then `ReplayReader`). On failure it prints `replay: <file>: <reason>` and exits 1. The map loads from `mapPathForStem(header.map_stem)` through `resolveRuntimePath`; a missing map prints `replay: map '<stem>' not found` and exits 1.
- **Screen:** the app starts in `k_playing` as a bodiless watcher, so the existing spectator cameras apply. On the first frame with a viewer it follows the viewer in first person (`spectate = {true, viewer}`, first-person view). F7 cycles as today and F6 switches to free fly.
- **First-person follow in replay:** while following in first person, the camera's `look_heading_yaw` and `look_view_pitch` come from the followed agent's recorded `look.view_yaw`/`view_pitch` (converted through the existing helpers), not from the mouse. Third person keeps today's mouse orbit.
- **Inert in replay:** movement, fire, weapon, respawn, team, map-screen, chat-send keys, F9/F10 and the loadout screen. Chat display, Tab scoreboard, screenshot, window-mode, view cycle, F5/F6/F7 and the config menu keep working.
- **Keys:** the four `bind_time_*` bindings send `PlaybackCommand{faster|slower|reset|toggle_pause}`. `bind_replay_back`/`forward` send `jump_by(∓5 s)`, or ∓30 s while either Shift is held. `bind_replay_start`/`end` send `jump_to(start|end)`.
- **Label:** `playbackLabel(view.replay_playback)` is drawn centred at the time-scale label position (`k_time_scale_label_top_px`) in the time-scale amber, replacing the dev time-scale label in this mode.

### Numbers

| Constant | Value | Lives in | Source |
|---|---|---|---|
| speed step | 5 % | `playback_clock.hpp` `k_speed_step_percent` | draft: "as single-player tick rate changes" (dev time scale's 5 %) |
| speed range | ±400 % | `k_speed_max_percent` | draft + dev time scale's 400 % |
| jump | 5 s, 30 s with Shift | `replay_thread.hpp` `k_jump_short_ns`, `k_jump_long_ns` | developer (2026-09-29) |
| sound rate clamp | 0.25 … 4 | `audio/sound.hpp` `k_playback_rate_min`/`max` | developer: tape-like, clamped 0.25×–4× |
| one-shot window | 30 s | `replay_thread.hpp` `k_one_shot_window_ns` | engineering: longer than the event log's and chat's on-screen life |
| segment cache | 2 segments | `reader.cpp` | engineering: reverse play crosses one boundary at a time |

### Public API sketch

```cpp
// src/unbound/replay/interpolate.hpp  (//src/unbound/replay:playback)
namespace unbound::replay {
/// \brief The world between two recorded worlds `a` and `b` at fraction `f`.
/// \detail `f <= 0` returns `a`, `f >= 1` returns `b`, both exactly. Otherwise `a` with: `tick` =
///   a.tick + f*(b.tick - a.tick) rounded to the ns when b.tick > a.tick, else a.tick; for every
///   agent id in both, `body.position` and `body.velocity` linear (positions rounded to the mm),
///   `look.view_yaw` along the shorter arc of its u16 circle, `look.view_pitch` linear,
///   `look.aim_target` linear when both are set (else a's); for every projectile id in both,
///   `position` and `velocity` linear; for every flag index present in both where neither is
///   carried, `position` linear. Agents and projectiles only in `a` are kept unchanged; those only
///   in `b` are absent. Every other field is a's.
[[nodiscard]] WorldState interpolateWorld(WorldState const& a, WorldState const& b, double f);
}
```

```cpp
// src/unbound/replay/reader.hpp  (//src/unbound/replay:playback)
namespace unbound::replay {

/// \brief One recorded datagram and its recording time.
struct TimedMessage {
    NanosecondI64 time{};
    std::vector<std::byte> datagram;
};

/// \brief Random access over one decoded replay: worlds at any recording time, the convergent
///   state and one-shot messages around it, and the viewer.
class ReplayReader {
   public:
    /// \brief Indexes `replay`.
    /// \throws std::runtime_error "replay has no world" when no world record rebuilds (no key, or
    ///   only orphan deltas).
    explicit ReplayReader(DecodedReplay replay);
    [[nodiscard]] Header const& header() const;
    /// \brief The time of the first and the last rebuildable world record.
    [[nodiscard]] NanosecondI64 start() const;
    [[nodiscard]] NanosecondI64 end() const;
    /// \brief The world at `t` (clamped to [start, end]): the recorded world when `t` is a record
    ///   time, else `interpolateWorld` of the records around `t`.
    /// \throws std::runtime_error when a segment's chain or a world fails to decode.
    [[nodiscard]] WorldState worldAt(NanosecondI64 t);
    /// \brief For each convergent type, the latest `k_message` of it with time <= t, in ascending
    ///   MessageType order; types never seen by `t` are absent.
    [[nodiscard]] std::vector<std::vector<std::byte>> convergentAt(NanosecondI64 t) const;
    /// \brief The non-convergent `k_message`s with time in (from, to] in time order when
    ///   from < to; with time in [to, from) newest first when to < from; none when equal. Equal
    ///   times keep file order (reversed in the second case).
    [[nodiscard]] std::vector<TimedMessage> oneShotsBetween(NanosecondI64 from,
                                                            NanosecondI64 to) const;
    /// \brief The agent id of the latest `k_viewer` with time <= t, if any.
    [[nodiscard]] std::optional<std::uint64_t> viewerAt(NanosecondI64 t) const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/playback_clock.hpp  (//src/unbound/replay:playback)
namespace unbound::replay {

inline constexpr int k_speed_step_percent = 5;
inline constexpr int k_speed_max_percent = 400;

/// \brief Playback position and speed over [start, end].
/// \detail Speed is a percent in {-k_speed_max_percent .. -k_speed_step_percent,
///   k_speed_step_percent .. k_speed_max_percent} in steps of k_speed_step_percent; 0 never occurs.
///   Starts at `start`, 100 %, not paused.
class PlaybackClock {
   public:
    /// \pre start <= end.
    PlaybackClock(NanosecondI64 start, NanosecondI64 end);
    /// \brief +step; -step becomes +step; clamped at +max.
    void faster();
    /// \brief -step; +step becomes -step; clamped at -max.
    void slower();
    /// \brief 100 %, not paused.
    void reset();
    /// \brief Flips pause. Unpausing at `end` with a positive speed jumps to `start` first;
    ///   unpausing at `start` with a negative speed jumps to `end` first (each counts as a jump).
    void togglePause();
    /// \brief Unless paused: position += wall * percent / 100 (rounded to the ns), clamped to
    ///   [start, end]; reaching `end` while the speed is positive, or `start` while negative,
    ///   pauses.
    /// \pre wall >= 0.
    void advance(NanosecondI64 wall);
    /// \brief Position += delta, clamped; pause state unchanged; `jumps()` + 1.
    void jumpBy(NanosecondI64 delta);
    /// \brief Position = t, clamped; pause state unchanged; `jumps()` + 1.
    void jumpTo(NanosecondI64 t);
    [[nodiscard]] NanosecondI64 position() const;
    [[nodiscard]] int percent() const;
    [[nodiscard]] bool paused() const;
    /// \brief How many jumps happened so far (a caller compares it to know one happened).
    [[nodiscard]] std::uint64_t jumps() const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/audio/sound.hpp  (additions)
inline constexpr double k_playback_rate_min = 0.25;
inline constexpr double k_playback_rate_max = 4.0;
// SoundEvent gains:
    /// \brief Replay playback speed (speed percent / 100); 1.0 for live play. Its magnitude
    ///   scales pitch and duration (clamped to [k_playback_rate_min, k_playback_rate_max]); a
    ///   negative value plays the tone reversed. Never 0.
    double playback_rate = 1.0;
// LoopSource gains:
    /// \brief Replay playback speed; the voice's pitch is multiplied by its clamped magnitude.
    double rate = 1.0;
/// \brief `pcm` played at `rate`: with r = clamp(|rate|, k_playback_rate_min,
///   k_playback_rate_max), round(pcm.size() / r) samples, sample i the linear interpolation of
///   `pcm` at position i*r (the last sample repeats past the end); reversed when rate < 0. Empty
///   in, empty out. Pure.
/// \pre rate != 0.
[[nodiscard]] std::vector<float> retimeTone(std::vector<float> const& pcm, double rate);
```

```cpp
// src/unbound/app/session_feed.hpp  (//src/unbound/app:session_feed) -- moved from session.cpp,
// signatures unchanged: nowNs, mapPathForStem, publishChatLine, pushMatchEvent, makeMatchView,
// toSoundVec3, collectLoops (and carveWork). New:

/// \brief The view state a message stream builds up besides the builder itself.
struct StreamViewState {
    std::deque<ChatLineTag> chat_ring;
    std::deque<MatchEventTag> match_event_ring;
    std::optional<MatchStateData> match_state;
};

/// \brief Applies one view-only datagram to `view`: k_roster -> setRoster (PlayerTag per row),
///   k_spawn_markers -> setSpawnMarkers, k_stats -> setStats (PlayerScore per row), k_match_state
///   -> `state->match_state` and setSession(current session, its team_count), k_session_info ->
///   setSession(SessionInfo from it, current team_count), k_chat_line -> publishChatLine at
///   `stamp_ns`, k_match_event -> pushMatchEvent at `stamp_ns`. Any other type, and a datagram
///   its decoder rejects, changes nothing and does not throw.
void applyViewMessage(std::vector<std::byte> const& datagram, std::int64_t stamp_ns,
                      StreamViewState* state, SessionViewBuilder* view);
```

```cpp
// src/unbound/app/replay_thread.hpp  (//src/unbound/app:replay_thread)
enum class PlaybackCommandKind : std::uint8_t {
    k_faster, k_slower, k_reset, k_toggle_pause, k_jump_by, k_jump_to,
};
/// \brief One playback key press; acted on once per new request_id (0 = none).
struct PlaybackCommand {
    std::uint64_t request_id = 0;
    PlaybackCommandKind kind = PlaybackCommandKind::k_toggle_pause;
    std::int64_t ns = 0;  ///< k_jump_by: delta; k_jump_to: recording time
};
inline constexpr std::int64_t k_jump_short_ns = 5'000'000'000;
inline constexpr std::int64_t k_jump_long_ns = 30'000'000'000;
inline constexpr std::int64_t k_one_shot_window_ns = 30'000'000'000;

/// \brief The replay thread main: publishes one SessionView per 10 ms of wall time from `reader`
///   under a PlaybackClock driven by `commands` (see PLAN-replay-playback "Playback thread").
/// \pre The pointers are non-null and outlive the call; runs until stop is requested.
void runReplayThread(std::stop_token stop_token, replay::ReplayReader reader,
                     std::string file_name, SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<PlaybackCommand> const* commands, SoundQueue* sound_queue,
                     LoopQueue* loop_queue);

// src/unbound/app/session_view.hpp (addition)
/// \brief A replay's playback state for the label and (R4) the HUD; `active` false outside replays.
struct PlaybackView {
    bool active = false;
    std::string file_name;
    std::int64_t start_ns = 0, end_ns = 0, position_ns = 0;
    int percent = 100;
    bool paused = false;
    std::optional<std::uint64_t> viewer;
};
// SessionView gains `PlaybackView replay_playback;`, SessionViewBuilder `setReplayPlayback`.

/// \brief "REPLAY m:ss / m:ss  <percent> %" (position and end relative to start, minutes
///   unpadded, seconds two digits, percent signed only when negative), plus "  PAUSED" when paused;
///   "" when !active. Pure. (app/replay_label.hpp, next to R1's replayLabel.)
[[nodiscard]] std::string playbackLabel(PlaybackView const& view);
```

## Acceptance criteria

1. Build, `tools/run_tests.sh`, `unused_deps.py --check` and `dependency-graph.sh --check` green (no new violation).
2. `./play --replay F` plays both server and client files, at both fidelities, recorded by R1. A missing file, a corrupt file or a missing map ends with the stated message and exit code 1.
3. At 100 % the position advances by the wall time (±1 tick per second of play). At p %, by p/100 of it. Paused, not at all. It stops (pauses) at the ends.
4. The speed sequence obeys the clock's contract, including the skip over 0, the clamps and `reset`. Unpausing at an end restarts from the other end in the direction of travel.
5. Left/Right/Shift/Home/End jump by the stated amounts, clamped, and keep the pause state.
6. In a low file played at 5 %, agent and projectile motion is continuous: no agent moves more than its recorded speed × one wall frame between consecutive published worlds, except across a jump or a world reset.
7. Following the viewer of a client file in first person shows the recorded look direction frame by frame (the camera yaw and pitch equal the followed agent's recorded look).
8. Sounds: one-shots crossed by forward play sound at pitch × |rate|. In reverse they sound reversed. Paused and on a jump they are silent. Loops stop while paused.
9. The chat overlay and the event log show exactly the one-shots of the last 30 s of scene time, after any jump in either direction.
10. The playback label matches `playbackLabel` at 720p and 1080p and overlaps nothing else. The dev time-scale label never shows in replay mode.
11. Live play is unchanged: `playback_rate`/`rate` default to 1.0, and `retimeTone` is not applied at 1.0.

## Test contract

- **`interpolateWorld`**: f ≤ 0 and f ≥ 1 return a and b exactly (serialize-equal). At f = ½:
  - positions are the rounded midpoint;
  - yaw across the wrap takes the short arc (e.g. from near the top of the u16 range to near 0);
  - an agent only in a is unchanged and an agent only in b is absent;
  - the same holds for projectiles;
  - a carried flag keeps a's position;
  - a tick reset (b.tick < a.tick) keeps a.tick;
  - discrete fields (armor, current slot, team, phase) are a's.
- **`ReplayReader`** (build files with R1's `Recorder` + `encodeHeader`/`encodeRecord` over hand-built worlds with known positions):
  - `start`/`end` are the first and last world times.
  - `worldAt` at a record time equals that world. Between two records it equals `interpolateWorld` of them. Before start and after end it clamps.
  - This holds across segment boundaries, both when queried forward and when queried backward; a backward sweep over three segments returns the same worlds as a forward sweep.
  - `convergentAt`: before a type's first appearance it is absent; the latest wins; ordering by type.
  - `oneShotsBetween`: open/closed ends as stated; equal arguments → empty; reverse order newest first; convergent types never appear.
  - `viewerAt`.
  - A file with only orphan deltas throws "replay has no world". A corrupt delta makes `worldAt` throw.
- **`PlaybackClock`**: every rule in its Doxygen, including:
  - `faster` from −5 → 5 and `slower` from 5 → −5;
  - clamps at ±max;
  - `advance` with a negative speed moves backward;
  - pausing at the ends in each direction;
  - unpause-at-end restarts (and counts a jump);
  - `jumpBy` clamps and keeps pause;
  - `jumps()` counts.
  - Use `k_speed_step_percent` and `k_speed_max_percent`, never the literals.
- **`retimeTone`**:
  - rate 1 → identity;
  - rate 2 → half as many samples (rounded), and sample i equals pcm[2i];
  - rate −1 → the exact reverse;
  - the clamp (rate 10 behaves as `k_playback_rate_max`, 0.01 as `k_playback_rate_min`);
  - empty in → empty out.
  - Rate 0 is undefined: do not test.
- **`applyViewMessage`**: each handled type lands in the builder's published view (roster names, stats rows, spawn markers, match state and team_count, session map name, a chat line stamped `stamp_ns`, a match event); unhandled types and garbage change nothing and do not throw.
- **`playbackLabel`**: inactive → "", the minute/second format across 60 s and 10 min, the negative percent, PAUSED.
- **Smoke (`app/replay_thread_smoke_test`)**: write a low server file with R1's `RecordingSession` from a `GameHost` with two bots running `3 × k_keyframe_period_ticks` ticks. Run `runReplayThread` on a `ReplayReader` of it with a stop token and a command buffer:
  - after ~200 ms of wall time at 100 % the published `replay_playback.position_ns` advanced;
  - `k_toggle_pause` stops it;
  - `k_jump_to(end)` then `k_slower` until the published percent is negative (from 100 that is `100 / k_speed_step_percent` presses), then `k_toggle_pause`, runs it backward;
  - published worlds' agents match `reader.worldAt(position)` positions.
  - Keep wall-time assertions loose (ordering and direction, not amounts).
- **Do not test:** sound output of the device, label pixel position, exact wall timing, the renderer.

## Playtest steps

1. Record 2 minutes on `./play --host` with 4 bots (R1 defaults; low). Then `./play --replay replays/<file>`. Expect: your own first-person view replays with your recorded look; bots move smoothly; the label reads "REPLAY 0:00 / 2:0x  100 %".
2. Keypad − repeatedly down to 5 %: motion stays smooth (no 20 Hz stepping); sounds get lower and longer. Keep pressing: after 5 % comes −5 %, and the scene runs backward with reversed sounds. Keypad / pauses: silence, frozen. Keypad * returns to 100 % playing.
3. Right ×3, Shift+Left, Home, End: the position jumps as labelled; the event log and chat show what happened in the last 30 s of the new position.
4. F6 (free fly), F7 (next agent), Z (view cycle): as for a live spectator. Following someone other than the viewer in first person uses their recorded look.
5. A client file (`client_record_replays = true` on a joiner): its first person shows your predicted view including your own shots and the reconstructed remote rounds.
6. A high file: slow motion at 5 % shows every tick exactly (compare a ski bounce with the low file).
7. `./play --replay missing.ubreplay` and a file renamed from a missing map: the message and exit code.

## Sequencing

1. `audio`: `retimeTone`, `playback_rate`, `LoopSource::rate`, sound thread applies them, + tests (independent of the rest; can run in parallel with any plan not touching `audio/`).
2. `replay:playback`: `interpolateWorld` + tests; rule `replay -> core`.
3. `PlaybackClock` + tests.
4. `ReplayReader` + tests.
5. `app:session_feed`: move the helpers out of `session.cpp` unchanged (`session.cpp` includes the new header; behaviour identical), add `applyViewMessage` + tests.
6. `PlaybackView` in `session_view.hpp`, `playbackLabel` + tests; `app:replay_thread` + smoke test.
7. `cli_args`: `--replay`, `NetMode::k_replay`, `replay_path` + `cli_args_test` cases; bindings (config fields) + `docs/KEYS.md`.
8. `main.cpp`: replay launch, spectator setup, first-person look from the followed agent, key routing, label.

Steps 5–8 touch `app/session.*`, `app/main.cpp` and config, so they must not run in parallel with R1 steps 6–10 or R3.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source.
- [x] New edge `replay -> core` only; no cycle.
- [x] Simulation untouched (no `stepWorld` change; playback reads recorded worlds).
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
