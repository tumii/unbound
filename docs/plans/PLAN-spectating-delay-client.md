# PLAN-spectating-delay-client: a joined client plays the delayed stream

Status: ready
Branch: feature/spectating
Pair: high
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters"; guidance/unbound - core features.csv row "...being a spectator \"e-sport\": implies good observer/replay support". Runway `PLAN-RUNWAY-spectating.md` decisions D1, D2, D16, D17, D19, D21.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

After L2b the host sends a delayed joiner batches of the past instead of the live match. This plan makes the client show them: the delayed match plays smoothly with sound, HUD, chat, rewind and pause, as live spectating does today. A label says "DELAYED 60 s", and a countdown fills the wait on a young server. When the joiner turns live, the client is live again without a reconnect.

## Scope

- In:
  - `session/delayed_spool`: batches into a replay reader, and the reader into the published view;
  - `client_session`: `k_delay_batch`, `k_delay_state`, and what the live path must not do while delayed;
  - an id-less spectator counts as watching on its own client;
  - the label and countdown.
- Out:
  - Recording while delayed: the client's own replay file and ring get no worlds then (follow-up).
  - The browser overview (L4).
  - The spectator HUD's layout (H2).

## Current state (read at 4785ed181 on `feature/spectating`)

- **Playing a buffer.** `SpoolPublisher::publish(reader, clock, jumped, live, at_live, name, now_ns, view, sounds, scenes, sightings)` (`src/unbound/session/session_feed.hpp`) fills a `SessionViewBuilder` from a `replay::ReplayReader` at a clock's position: world (interpolated), rounds, chat, stats, match, session info with its map name, sounds, `PlaybackView`. It publishes the viewer as bodiless `k_watching` on `k_spectator_team`.
- **Live and rewound.** `nextSpoolState(state, command, watching, start, head, wall)` steps the rewind state machine: an empty clock is "at the head". `publishLiveOrSpooled` (`session/live_spool.cpp`) runs both for the client's own live buffer, and lists the live fields a spooled view keeps.
- **`ReplayReader::append(records)`** takes records with non-decreasing times and extends its cache. A key record's payload is what L2a's `DelayWorldDecoder::feed` returns.
- **The client loop** (`src/unbound/session/client_session.cpp`):
  - `adopt_session_info` (line 296): a new map name with a client built drops the client and sets `awaiting_map_welcome`, which re-Hellos every 500 ms.
  - Welcome adoption (line 757) merges the Welcome's world with the last snapshot or the client's state when it is neither a reconnect nor a map change (`mergeWelcomeWorld`).
  - `session_team` (line 269) is set only from stats rows and `k_team_assigned`. `watching_by_choice` (line 472) is set from the player's own request and from a forced move.
  - `sessionBodilessKind` (`session/session_agent.hpp`) gives `k_watching` only with `local_team == k_spectator_team`. A joiner without an id has neither stats row nor assignment, so it stays `k_owed` after choosing to spectate, and gets no spectator HUD.
  - `replay.clientWorld` (line 1512) feeds the client's recording and live buffer.
- **The app** loads the map named by `view.session.map_name` and, on a change, restarts the join funnel (`shell::restartFunnelForMapChange`), as for a live spectator today.
- **The label:** `app::playbackLabel(PlaybackView)` (`src/unbound/shell/replay_label.hpp`) gives "LIVE" or "LIVE -0:07  95 %"; `app/main.cpp:2552` draws it with `drawTimeScaleLabel`.
- **`SessionView`** is in `src/unbound/shell/session_datums.hpp:339`.

## Design

### The spool

`DelayedSpool` holds one map's stream: a `DelayWorldDecoder`, a `ReplayReader`, the last full world bytes, a playout head, a `SpoolState`, a `SpoolPublisher` and its view builder.

1. **`feed(batch)`** appends, at time `(first_tick + offset) * k_physics_tick_ns`:
   - the world: a `k_world_key` record for a key batch, else a `k_world_delta` (`encodeByteDelta` against the previous full bytes);
   - then each message as `k_message`.

   A batch the decoder refuses is dropped with its messages. A batch with another `map_generation` than the reader's starts a new reader: playback goes on at the new map's first world, also when the viewer had rewound, as a map change clears the live buffer today.
2. **The playout head** is where "now" is for the viewer. It stays `k_delay_playout_ns` (500 ms: ten batches) behind the newest world, so late batches do not stop the picture. The stream resends a lost batch only after about a round trip: `probes/spectating-4/` measured a 99th percentile of 140 ms at 2 % loss and 120 ms round trip, 253 ms at 5 % and 120 ms, 359 ms at 2 % and 280 ms. Half a second covers these, and next to a delay of many seconds nobody notices it. `nextPlayoutHead`, sketched below, moves it with wall time and steers gently.
3. **`publish`** steps `nextSpoolState` with the playout head as `head`. At the head, it publishes at the head with `at_live` true; rewound, at the clock's position. The clock handed to the publisher ends at the reader's end, so rounds get their lookahead. The `PlaybackView` is then set again with `end_ns` = the head, so the timeline ends where the viewer's "now" is.
4. **After the publisher,** on the delayed view:
   - as in a spooled view today: forced team moves, respawn refusals, ping, connect progress, session profile, replay status, local death;
   - chat: the stream's lines and the live view's lines, merged by `received_at_ns`, the newest `k_max_chat_backlog` kept;
   - mode changes: the larger of the last published count and the stream match state's `mode_changes` minus the client's baseline, so the funnel follows the delayed match.
5. **A viewer that is not watching** (it has not picked a team, or a mode change sent it back to the team screen; `live.local.bodiless_kind != k_watching`) gets the delayed world under its own screen. The view takes the live local player, the live match state (the redacted one the host sends a delayed joiner: true are only its mode, ladder, team count, mode changes, suit caps and populations, which count dead players too; it comes on a fixed cadence or when one of these changes, so nothing may wait for it at a kill, a score or a phase flip) and the live team count, and the `PlaybackView` is inactive. So the team screen works as today, over the delayed match.

### The client loop

6. **`k_delay_state{delayed = true}`**, every time it arrives, also when already delayed:
   - reset the `DelayedSpool`; note `delay_s` and the countdown's end;
   - replace the `GameClient`'s world by an empty one (the last tick and rules, no agents), so nothing of the live match stays on screen or is merged into a later Welcome. Clear what a map-change Welcome clears: reconstructor, explosion feed, snapshot intake, loadouts, outbox, rounds, mine edges;
   - `replay.clearLive()` and drop a pending kill-cam;
   - when the client has an agent id, or `watching_by_choice`, set `session_team = k_spectator_team`: the host delays an agent only on that team.
7. **`k_delay_batch`** goes to `DelayedSpool::feed` while delayed, else it is ignored. A malformed one is dropped like any bad datagram.
8. **While delayed:**
   - `adopt_session_info` only stores the constraint and the announced map name. It neither drops the client nor loads a map; the stream's own session info names the map to show;
   - `replay.clientWorld` is not called;
   - the iteration ends with `DelayedSpool::publish` when `hasPicture()`, else with `publishLiveOrSpooled` as today, which shows the empty world. The live sounds of an iteration that published a delayed picture are discarded (`LiveSoundGate::settle(false, ...)`).
9. **`k_delay_state{delayed = false}`** while delayed: reset the spool, `replay.clearLive()`, clear the snapshot intake, `live_view.resetRoundsAbove(<the delayed view's epoch>)`, and renew the live sound epoch. The session info and Welcome that follow on the reliable stream then take today's path. Otherwise it only updates `delay_s`.
10. **An id-less spectator watches.** When the player's spectate request goes out and the client has no agent id, set `session_team = k_spectator_team`. When a join request goes out without an id, set it to 0. So an id-less spectator gets the spectator cameras' HUD and rewind, delayed or live. This also changes live spectating with delay 0 (planner's choice, D21).

### Label and countdown

11. `SessionView::delay` (`DelayView`) carries the state; `delayLabel` makes the text; `main.cpp` draws it with `drawTimeScaleLabel` in the place of "LIVE", at the same place and size:
    - no picture yet: "match starts in 42 s";
    - at the head: "DELAYED 60 s";
    - rewound: "DELAYED 60 s  -0:07  95 %", with "  PAUSED" when paused.

    It shows only for a watching viewer.

### Public API sketch

`src/unbound/session/delayed_spool.hpp` (new, target `//src/unbound/session:delayed_spool`; deps `:session_feed`, `:session_view`, `:request_cursor`, `//src/unbound/net:delay_stream`, `//src/unbound/replay:playback`, `:codec`, `:format`, `//src/unbound/sync:byte_delta`, `//src/unbound/audio:sound_queue`, `//src/unbound/shell:playback_command`, `:session_datums`):

```cpp
/// \brief How far behind the newest delayed world the picture plays.
inline constexpr NanosecondI64 k_delay_playout_ns = 500'000'000 * ns;
/// \brief An error of the playout head above this jumps instead of steering.
inline constexpr NanosecondI64 k_delay_resync_ns = 1'000'000'000 * ns;
/// \brief The least wall time between two such jumps.
inline constexpr NanosecondI64 k_delay_resync_interval_ns = 500'000'000 * ns;

/// \brief Where the delayed viewer's "now" stands.
struct PlayoutHead {
    NanosecondI64 position{};
    NanosecondI64 since_jump{};  ///< wall time since the last jump
    bool jumped = false;         ///< the step that returned this state jumped
};

/// \brief The playout head after `wall` of wall time, for a stream whose worlds span [start, end].
/// \detail target = max(start, end - k_delay_playout_ns).
///   - |target - position| > k_delay_resync_ns and since_jump + wall >= k_delay_resync_interval_ns:
///     position = target, jumped, since_jump = 0.
///   - Otherwise position advances by `wall`, by 1.05 * wall when it is more than 50 ms behind
///     target, by 0.95 * wall when more than 50 ms ahead (rounded to the ns); then it is clamped
///     to [start, end]. since_jump grows by `wall`.
///   Position never moves backwards except by a jump. Pure.
/// \pre start <= end; wall >= 0; start <= head.position.
[[nodiscard]] PlayoutHead nextPlayoutHead(PlayoutHead head, NanosecondI64 start, NanosecondI64 end,
                                          NanosecondI64 wall);

/// \brief `streamed` and `live` as one chat list: ordered by received_at_ns (a tie keeps streamed
///   lines first, each list's own order kept), only the newest k_max_chat_backlog. Pure.
[[nodiscard]] std::vector<ChatLineTag> mergedChat(std::vector<ChatLineTag> const& streamed,
                                                  std::vector<ChatLineTag> const& live);

/// \brief A joined client's delayed match: takes the host's batches and publishes the picture.
class DelayedSpool {
   public:
    /// \brief Forgets the stream and the viewer's rewind state; the view keeps counting its round
    ///   epoch.
    void reset();

    /// \brief Takes the next batch (see the class of rules in client_session.hpp, "Delayed").
    /// \detail Appends its world and messages to the current map's reader. Dropped whole when the
    ///   DelayWorldDecoder refuses it. A key of another map generation than the reader's starts a
    ///   new reader and leaves a rewind.
    /// \throws std::runtime_error when the world does not decode; the stream is then unchanged.
    void feed(DelayBatch const& batch);

    /// \brief Whether a world has arrived since construction or the last reset().
    [[nodiscard]] bool hasPicture() const;

    /// \brief One iteration: moves the playout head by `wall`, acts on `command`, fills the view
    ///   and publishes it, its sounds and its scene.
    /// \detail `live` is the client's live view of this iteration. Watching (its local player is
    ///   bodiless k_watching): commands rewind, pause and return as nextSpoolState has them, with
    ///   the playout head as the head; the PlaybackView is active and live, at_live at the head,
    ///   end_ns the head. Not watching: commands are ignored, the view is at the head, carries
    ///   `live`'s local player, match state and team count, and its PlaybackView is inactive.
    ///   Both: chat is mergedChat(stream, live); ping, connect progress, session profile, replay
    ///   status, local death, forced team moves and respawn refusals are `live`'s; mode_changes is
    ///   the larger of the last published one and the streamed match state's mode_changes -
    ///   `mode_changes_baseline`. The session info, and so the map, is the stream's.
    /// \pre hasPicture(); the pointers are non-null; wall >= 0.
    void publish(SessionView const& live, std::optional<PlaybackCommand> const& command,
                 std::uint32_t mode_changes_baseline, NanosecondI64 wall, std::int64_t now_ns,
                 SnapshotBuffer<SessionView>* out, SoundQueue* sounds, SoundSceneQueue* scenes);

    /// \brief The view last published (its round_epoch is what a live view must exceed).
    [[nodiscard]] SessionView const& view() const;
};
```

`src/unbound/shell/session_datums.hpp`:

```cpp
/// \brief Whether this client watches the match delayed, for the label.
struct DelayView {
    bool delayed = false;
    int delay_s = 0;                     ///< the server's spectator delay
    /// While delayed without a picture: the steady_clock time (nowNs()) the first one is due.
    std::optional<std::int64_t> starts_at_ns;
    friend bool operator==(DelayView const&, DelayView const&) = default;
};
// SessionView: DelayView delay;  (default on every thread but a joined client's)
```

`SessionViewBuilder::setDelay(DelayView)` replaces it.

`src/unbound/shell/replay_label.hpp`:

```cpp
/// \brief The label of a delayed viewer; "" when `!delay.delayed`.
/// \detail With starts_at_ns: "match starts in <n> s", n the seconds left at `now_ns` rounded up,
///   at least 0. Else at the head (`!playback.active || playback.at_live`): "DELAYED <delay_s> s".
///   Else "DELAYED <delay_s> s  -<m:ss>  <percent> %" with m:ss of end_ns - position_ns
///   (render::playbackClockText), and "  PAUSED" when paused. Pure.
[[nodiscard]] std::string delayLabel(DelayView const& delay, PlaybackView const& playback,
                                     std::int64_t now_ns);
```

`runClientThread`'s Doxygen gains a paragraph "Delayed" with rules 6 to 10.

### Blast radius

`bazel query 'rdeps(//..., <target>)'` at 4785ed181:

| Changed header | Target | Dependents |
|---|---|---|
| `shell/session_datums.hpp` (one struct, one member) | `//src/unbound/shell:session_datums` | 134 |
| `session/session_view.hpp` (one setter) | `//src/unbound/session:session_view` | 66 |
| `shell/replay_label.hpp` | `//src/unbound/shell:replay_label` | 18 |
| `session/client_session.hpp` (Doxygen) | `//src/unbound/session:client_session` | 20 |
| `session/delayed_spool.hpp` (new) | new | 0 |

Files: `delayed_spool.hpp`, `.cpp`; `session/BUILD.bazel`; `client_session.hpp`, `.cpp`; `session_view.hpp`, `.cpp`; `session_datums.hpp`; `replay_label.hpp`; `app/main.cpp`. That is 10 files, about 120 coder turns.

### Derived data

None: no wire, snapshot, config or replay change.

## Acceptance criteria

1. The delayed picture shows the host's world of `delay_s` plus at most 1 s ago, moves every frame, and never runs past the newest received world.
2. Rewind, pause, speed and "back to now" work on the delayed match; "now" is the playout head.
3. A map change arrives in the picture one delay after the server's, with the new map loaded, and without a Hello.
4. Turning delayed removes the live match from the published view in the same iteration. Turning live shows the live match after the Welcome, with a strictly greater round epoch, and without any agent, round or trail of the delayed match.
5. A joiner on the team screen can pick a team, and spawns, with the delay on.
6. An id-less spectator's published local kind is `k_watching`, with delay 0 too.
7. The label texts of rule 11.
8. With `spectator_delay_s = 0` and a body, or a spectator with an id, nothing changes. `bazel test //...` is green.

## Test contract

- **`nextPlayoutHead`:** at target; 50 ms and 51 ms behind and ahead; error just inside and outside the resync bound; a second jump before and after the interval; a stream that stops growing (position stops at `end`); `start == end`; `wall` 0.
- **`mergedChat`:** empty lists, interleaving, ties, more than the backlog.
- **`DelayedSpool`:**
  - key then deltas, and the published world equals the source world at a batch's time;
  - messages reach the view at their own ticks, not at the batch's;
  - a refused batch; a corrupt one, then a good one;
  - a new map generation, at the head and while rewound;
  - watching and not watching: local player, match, team count, playback;
  - commands; the merged chat; mode changes never falling;
  - `reset`, then a stream whose times start earlier than before.
- **`delayLabel`:** each form, the countdown at 0.1 s, 0 and past due, and not delayed.
- **Client thread** (as `session/death_respawn_smoke_test.cc` runs one against a `GameHost`): criteria 3 to 6.
- **Smoke:** a `GameHost` with delay 2 s, two bots and one client thread. The client spectates without spawning; the countdown shows; then the published world follows the host's by 2 to 3 s; `/admin` turns it live; after a `forceSpectate` with an id and no admin it is delayed again.
- **Must not be tested:** the steering percentages through the client thread; exact wall timing beyond the bounds above.

Use a delay of 1 to 2 s in tests.

## Playtest steps

`P-SPEC-04`, watching delayed.
- **Settings:** `./play --serve` with `configs/competitive.server.cfg` changed to `spectator_delay_s = 15`, `bots = 6`, `bot_team = 2`, and an admin password. Two clients `./play --connect 127.0.0.1`: A plays on team 1, B presses 8 (spectate) without spawning. 1280x720.
- **Do:** start both within 10 s of the server. On B wait for the picture, follow A in first person, rewind 5 s and return, type a chat line, then `/admin <password>`.
- **Correct:**
  - B counts down on the empty map, then the match appears with "DELAYED 15 s".
  - The motion is as smooth as live spectating, and shots, jets and voice lines are heard with the picture.
  - A's chat line appears on B 15 s after A typed it.
  - After `/admin` the label changes to "LIVE" within a second, and A's movements show at once.
- **Wrong:** the picture stutters every few seconds, sounds come before their picture, a live player shows for a moment while B is delayed, or B's screen stays empty after `/admin`.

`P-SPEC-05`, joining and a map change with the delay on.
- **Settings:** as `P-SPEC-04`.
- **Do:** connect a third client C, look at the team screen for 20 s, join team 1 and spawn. Then, on A, vote or force a map change while B watches.
- **Correct:** C's team screen works, and C spawns as without a delay. B goes on watching the old map for 15 s, then the new map loads and the match continues.
- **Wrong:** C has to pick its team twice without a map change in between; B jumps to the new map at once, or reconnects.

They supersede no step.

## Sequencing

1. `DelayView`, the `SessionView` member, `setDelay` and `delayLabel`. Build `//...`: the one widely included header is done.
2. `delayed_spool`. Test `//src/unbound/session/...`.
3. `client_session`: rule 10 alone, then rules 6 to 9.
4. `app/main.cpp`: the label.
5. `bazel test //...`.

Each step builds on its own. It needs L2b merged. It shares `main.cpp` and `session_datums.hpp` with H1c and K2c.

## Out of scope / follow-ups

- The client's own recording has a gap while it watches delayed. Recording the delayed stream would need a recorder fed from `DelayedSpool`. The orchestrator files an issue at the merge.
- The delayed buffer grows for the length of a map, about 8 to 10 MB per minute with 32 players, like a live spectator's rewind buffer. Holding only the last minutes needs a reader that can drop its front.
- A spectator that picks a team within one delay after a map change sees the map switch, and the join screens start over once. That is today's rule for a map change.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function has `\brief`, and `\pre` where real.
- [x] Numbers: the batch is 50 ms (L2a), the playout ten of them (`probes/spectating-4/`); the resync bounds and 5 % steering are planner's choices; the buffer's growth is the byte-delta rate of `probes/spectating-3/` (130 to 171 KB/s).
- [x] Every "Current state" claim is cited from code read at 4785ed181; L2a and L2b from their plans.
- [x] No geometric premise; the publisher already plays 20 Hz buffers.
- [x] Playtest steps `P-SPEC-04` and `P-SPEC-05` are free on the branch.
- [x] New edges stay inside `session -> net, replay, sync, audio, shell`, all allowed.
- [x] Blast radius filled; the widely included header has its own first step.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
