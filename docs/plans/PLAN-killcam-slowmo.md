# PLAN-killcam-slowmo: the kill-cam slows down into the fatal shot

Status: ready (developer approved 2026-10-11: K1-K3 below)
High pair: no
Backlog source: docs/backlog/improve-killcam.md
Concept sources: none (the spectating CSV has no kill-cam speed row); the backlog draft is the source:
> auto slow mo the killcam, start 1 seconds before fatal shot to slow down step by step to the moment it is fired, there we are at 25%, after it hit, rapidly speed up to normal. This is default behavior with the existing time bounds (so it is possible you do not see the whole segment with short respawn timer and direct clicking)

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A kill-cam that is not touched plays its usual window, but the replay speed eases from 100 % down to 25 % over the second before the fatal round left the killer's gun. It stays at 25 % while the round flies and speeds back up right after the hit.
The player sees how they died, and replays look better (TARGET: spectating and replays are a first impression).
The sound tape already follows the playback speed, so the audio slows with the picture at no extra cost.

## Decisions (developer, 2026-10-11)

- K1 "The moment it is fired" is found by projectile id in the live replay buffer. Take the killer's last `k_explosion`/`k_despawn` game event of the kill's weapon at or before the death, then the `k_fire` event with that projectile id. The fire message's recording time is the shot time.
  Melee, environment and ram kills, craters, a round whose fire event is not in the buffer, and no match at all use the death time as the shot time. No wire change.
- K2 After the death, the speed ramps 25 % -> 100 % over 250 ms of recording time (`k_killcam_slow_ramp_up_ns`). The rest of the existing 500 ms tail plays at 100 %.
- K3 "Existing time bounds": the recorded window (`killCamLead` before the death, `k_killcam_tail_ns` after) and the skip gate (`killCamSkipDelay`, wall time) do not change. Only the speed through the window changes, so a kill-cam now takes longer in wall time and can outlast the spawn hold. That is accepted.
  No config key: this is how every kill-cam plays. Any playback command (speed, pause, jump) marks the kill-cam interacted, as today, and from then on the player owns the speed.

## Scope

- In:
  - A pure speed curve over recording time from (shot time, death time).
  - A pure shot-time search over recorded one-shot messages.
  - `startKillCam` and the kill-cam step of `nextSpoolState` follow the curve while the kill-cam is not interacted.
  - `PendingKillCam` carries the kill's detail byte; `publishLiveOrSpooled` computes the shot time when it starts a kill-cam.
- Out:
  - Moving the window start to include a shot older than the lead.
  - A HUD "SLOW" label.
  - A config key.
  - Slow motion in ordinary replays or spectating.
  - Changing how interacted kill-cams or the skip gate behave.
  - Issues 26-09-30-36 / 26-09-30-37 (thread-level kill-cam tests) and 26-10-03-07 (main.cpp loop). Do not widen into them.

## Current state

- `src/unbound/app/killcam.hpp` (target `//src/unbound/app:killcam`, deps `:death_cause`, `//src/unbound/world:match_event`, `//unbound/common:units`) holds the pure rules: `killCamLead`, `killCamSkipDelay`, `k_killcam_tail_ns` (500 ms), the input classifier and the texts.
- `src/unbound/app/local_death.hpp` (target `:local_death`): `PendingKillCam{viewer_id, death_time, lead, cause}`, built by `pendingKillCamFor(cause, event, kill_cam, respawn_delay, head)`. Both session thread mains in `session.cpp` (around l. 2213 and l. 2856) store it in `LiveSpool::pending_killcam`.
- `src/unbound/app/session_feed.hpp` (in target `:session`, which already depends on `//src/unbound/net:game_events`, `//src/unbound/replay:playback`, `//unbound/common:playback_speed`):
  - `KillCamSpool{end, interacted}` and `SpoolState`.
  - `startKillCam(start, head, death_time, lead)`: clock at `max(start, death - lead)`, 100 %, playing.
  - `nextSpoolState`, whose kill-cam step is the anonymous `advanceKillCam` in `session_feed.cpp`: an un-interacted kill-cam unpauses if paused below the end, `advance(wall)`, and ends at `killcam->end`.
- `session.cpp` `publishLiveOrSpooled` (internal, l. ~330-470) starts the pending kill-cam with `startKillCam(reader->start(), head, death, lead)` when `killerInBuffer(...)`.
- `replay::PlaybackClock` (`src/unbound/replay/playback_clock.hpp`): speed is an int percent snapped by `snappedPlaybackPercent` (`unbound/common/playback_speed.hpp`, steps of `k_playback_speed_step_percent` = 5, never 0). `setSpeed` changes neither position nor `jumps()`, so a speed change is not a jump for `SpoolPublisher::publish` (the tape epoch only resets on a sign flip).
- `replay::ReplayReader::oneShotsBetween(from, to)` returns `TimedMessage{time, datagram}` in file order for `from < to`.
- Both roles record `k_game_events` (`replay/stream_memory.hpp` `isRecordedMessage`).
- `decodeGameEvents` (`net/game_events.hpp`) throws `std::runtime_error` on a bad datagram.
- `NetGameEvent{kind, tick, owner, projectile_id, weapon, ...}`, kinds `k_fire`, `k_explosion`, `k_despawn`, `k_attach`, `k_bounce`. A despawn is emitted for every non-expiry round end; an explosion carries the round's `projectile_id`.
- `MatchEventData::detail` of a `k_kill` is the raw `WeaponType` byte, or `k_kill_detail_melee` 250, `k_kill_detail_environment` 251, `k_kill_detail_collision` 252 (`world/match_event.hpp`).
- STATUS "Kill-cam" line (l. 123) describes the replay. PLAYTEST P-REP-09..11 cover the kill-cam flow.

## Design

Data flow: kill event -> `pendingKillCamFor` (now also copies `event.detail`) -> `publishLiveOrSpooled` start:

```
NanosecondI64 const shot = pending.cause == app::DeathCause::k_killed
    ? fatalShotTime(reader->oneShotsBetween(death - app::k_killcam_shot_search_ns, death),
                    pending.viewer_id, pending.kill_detail, death)
    : death;
spool->state = startKillCam(reader->start(), head, death, lead, shot);
```

From then on, every un-interacted kill-cam step sets the clock's speed from `app::killCamSlowMotionPercent(position, shot, death)` before and after it advances. The published `PlaybackView` percent, the sound tape rate and the spectator HUD's speed readout all follow from the clock.

Modules and files (no new dependency edge between modules; one new target dep inside `app`):

- `src/unbound/app/killcam.hpp/.cpp`: the curve, its constants and the shot search window constant.
  Add `"//unbound/common:playback_speed"` to `//src/unbound/app:killcam` deps (common is below app; allowed by MAP.md).
- `src/unbound/app/local_death.hpp/.cpp`: `PendingKillCam::kill_detail`.
- `src/unbound/app/session_feed.hpp/.cpp`:
  - `KillCamSpool::shot_time`;
  - the `startKillCam` parameter;
  - `advanceKillCam` follows the curve;
  - the new `fatalShotTime`, implemented with `messageType`, `decodeGameEvents` and a catch of `std::runtime_error` per datagram.
- `src/unbound/app/session.cpp`: the start site above. Also update the `publishLiveOrSpooled` Doxygen (the `startKillCam(...)` mention gets the shot argument).

Numbers (all in `killcam.hpp`):

| Constant | Value | Source |
|---|---|---|
| `k_killcam_slow_ramp_down_ns` | 1 s | backlog "start 1 seconds before fatal shot" |
| `k_killcam_slow_percent` | 25 | backlog "there we are at 25%" (a valid speed: multiple of 5) |
| `k_killcam_slow_ramp_up_ns` | 250 ms | developer K2 |
| `k_killcam_shot_search_ns` | 10 s | engineering: longer than any round's flight to a kill; older rounds (a mine placed long before) fall back to the death |

Threads: everything runs on the session thread that owns the spool; there is no new shared state.
Sim invariants: untouched (presentation and replay only, `stepWorld` not involved, kernel hash unchanged).

### Public API sketch

`src/unbound/app/killcam.hpp`, namespace `unbound::app`:

```cpp
/// \brief How long before the fatal shot an un-interacted kill-cam starts slowing down
///   (recording time).
inline constexpr NanosecondI64 k_killcam_slow_ramp_down_ns = 1'000'000'000 * ns;
/// \brief The kill-cam's playback speed, in percent, from the fatal shot to the death.
inline constexpr int k_killcam_slow_percent = 25;
/// \brief How long after the death (recording time) the kill-cam takes to get back to 100 %.
inline constexpr NanosecondI64 k_killcam_slow_ramp_up_ns = 250'000'000 * ns;
/// \brief How far before the death `fatalShotTime` looks for the fatal round's events.
inline constexpr NanosecondI64 k_killcam_shot_search_ns = 10'000'000'000 * ns;

/// \brief The playback speed, in percent, of an un-interacted kill-cam at recording time
///   `position`, for a fatal shot fired at `shot_time` and a death at `death_time`.
/// \detail With D = k_killcam_slow_ramp_down_ns, U = k_killcam_slow_ramp_up_ns and
///   S = k_killcam_slow_percent:
///   - `position <= shot_time - D`: 100;
///   - `shot_time - D < position < shot_time`: `snappedPlaybackPercent(lround(100 + (S - 100) * f))`
///     with `f = (position - (shot_time - D)) / D` (as double): falls from 100 toward S,
///     non-increasing in `position`;
///   - `shot_time <= position <= death_time`: S;
///   - `death_time < position < death_time + U`: `snappedPlaybackPercent(lround(S + (100 - S) * g))`
///     with `g = (position - death_time) / U`: rises from S toward 100, non-decreasing in `position`;
///   - `position >= death_time + U`: 100.
///   Every result is a valid playback speed in [S, 100] (`snappedPlaybackPercent(r) == r`).
///   `shot_time == death_time` is the normal case for melee, environment and ram kills and
///   craters: the speed reaches S exactly at the death. Pure.
/// \pre `shot_time <= death_time`.
[[nodiscard]] int killCamSlowMotionPercent(NanosecondI64 position, NanosecondI64 shot_time,
                                           NanosecondI64 death_time);
```

`src/unbound/app/local_death.hpp`, namespace `unbound::app`:

```cpp
/// \brief A kill of the local player that should start a kill-cam on the next publish: whose
///   first person replays, the recording time the kill event entered the buffer, how much before
///   it replays (> 0), the death's cause and the kill's `MatchEventData::detail` (the raw
///   `WeaponType` byte, or k_kill_detail_melee / _environment / _collision).
struct PendingKillCam {
    std::uint64_t viewer_id = 0;
    NanosecondI64 death_time{};
    NanosecondI64 lead{};
    DeathCause cause = DeathCause::k_killed;
    std::uint8_t kill_detail = 0;
};

/// (pendingKillCamFor: existing doc, with the result now
///   `{*killCamViewer(cause, event), head, killCamLead(respawn_delay), cause, event.detail}`.)
```

`src/unbound/app/session_feed.hpp`, namespace `unbound`:

```cpp
/// \brief The kill-cam part of a spooled state: where it ends on its own, when the fatal shot was
///   fired and whether the player has interacted with it.
struct KillCamSpool {
    /// The recording time the kill-cam ends at without interaction (death + k_killcam_tail_ns).
    NanosecondI64 end{};
    /// Set by the first playback command or `interactKillCam`; an interacted kill-cam never ends
    /// on its own and its speed is the player's.
    bool interacted = false;
    /// The recording time of the fatal shot (`fatalShotTime`; the death time when there is none);
    /// never after `end - k_killcam_tail_ns`.
    NanosecondI64 shot_time{};
};

/// \brief A kill-cam over the live buffer [start, head] for a death at recording time
///   `death_time` that replays `lead` before it, slowing into the shot fired at `shot_time`
///   (nullopt: the death time).
/// \detail A spooled state that replays `[max(start, death_time - lead), death_time +
///   k_killcam_tail_ns]`: its clock spans [start, head] at max(start, death_time - lead) (clamped
///   to head), playing, at `app::killCamSlowMotionPercent(that position, shot, death_time)`, with
///   `killcam = {death_time + k_killcam_tail_ns, not interacted, shot}` and `killcam_ended` false
///   (shot = `shot_time.value_or(death_time)`). Pure.
/// \pre lead > 0; start <= head; `shot_time` (when set) <= death_time.
[[nodiscard]] SpoolState startKillCam(NanosecondI64 start, NanosecondI64 head,
                                      NanosecondI64 death_time, NanosecondI64 lead,
                                      std::optional<NanosecondI64> shot_time = std::nullopt);

/// (nextSpoolState: step 3's kill-cam sentence becomes:)
///   A kill-cam not interacted with: when paused below the clock's end it plays on
///   (`togglePause`); its speed is set to `app::killCamSlowMotionPercent(position, shot, death)`
///   (death = `killcam.end - k_killcam_tail_ns`, shot = `killcam.shot_time`); then
///   `advance(wall)`; a position at or past its `killcam.end` is live with `killcam_ended`;
///   otherwise the speed is set again for the new position, so a returned un-interacted
///   kill-cam's `clock->percent()` always equals the curve at its `clock->position()`. A step
///   with a playback command marks it interacted (step 4, unchanged): from then on the speed
///   changes only by commands.

/// \brief The recording time the round that killed the local player was fired, for a kill by
///   `killer` with `MatchEventData::detail` `kill_detail` that entered the buffer at `death_time`,
///   from `one_shots` (`ReplayReader::oneShotsBetween(death_time - k_killcam_shot_search_ns,
///   death_time)`, file order).
/// \detail Only messages with `time <= death_time` whose `messageType` is `k_game_events` and that
///   decode (`decodeGameEvents`; a datagram that throws is skipped, never rethrown) count; within
///   a message, events in their order.
///   1. `kill_detail >= toUnderlying(weapon::WeaponType::k_count)` (melee, environment,
///      collision) or `kill_detail` naming `k_none` -> `death_time`.
///   2. The fatal round: of the `k_explosion` and `k_despawn` events with `owner == killer` and
///      `weapon` == the kill's weapon, the last one (latest message time, last in order on a tie).
///      None -> `death_time`.
///   3. The shot: of the `k_fire` events with `owner == killer` and the fatal round's
///      `projectile_id` in messages at or before the fatal round's message (by time), the last
///      one. Its message's time is the result; none -> `death_time`.
///   Events of other kinds (`k_attach`, `k_bounce`), other owners or other weapons never count.
///   The result is never after `death_time`. Pure.
[[nodiscard]] NanosecondI64 fatalShotTime(std::vector<replay::TimedMessage> const& one_shots,
                                          std::uint64_t killer, std::uint8_t kill_detail,
                                          NanosecondI64 death_time);
```

## Acceptance criteria

1. `killCamSlowMotionPercent` meets its Doxygen for every class, and `k_killcam_slow_percent` is a valid playback speed (a `static_assert` beside it: `snappedPlaybackPercent(k_killcam_slow_percent) == k_killcam_slow_percent`).
2. `fatalShotTime` returns the fire message's time for a direct-hit kill (despawn) and for a blast kill (explosion), and `death_time` for melee, environment and collision details, for no match, and for a fire event missing from the buffer. It never throws on garbage datagrams.
3. `startKillCam` without a shot behaves as before, except that its speed is the curve's at the start position, with the shot at the death.
4. An un-interacted kill-cam's returned clock always reads the curve's percent at its position. It still ends on its own at `end` with `killcam_ended`, never earlier in recording time.
5. With the shot at the death and a lead of `k_killcam_lead_cap_ns`, an un-interacted kill-cam stepped in 10 ms wall steps takes strictly more wall time to end than its recorded span (lead + tail).
6. An interacted kill-cam (`interactKillCam` or any playback command) keeps whatever speed commands give it. The curve never changes it again.
7. `pendingKillCamFor` copies `event.detail` into `kill_detail`, and `publishLiveOrSpooled` passes `fatalShotTime(...)` for `k_killed` and the death for `k_crater`.
8. Every suit, both backends (2D shows the same spool), host, joiner and local play: the slowdown needs nothing beyond the live buffer, which every live path has. Without a buffer there is no kill-cam, as today.
9. `bazel test //...`, `//:smoke`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` are all green. The kernel identity hash is unchanged.

## Test contract

Tests go beside the existing ones: `src/unbound/app/killcam_test.cc`, `session_feed_test.cc`, `local_death_test.cc`, `killcam_smoke_test.cc`. Build datagrams with `encodeGameEvents` (public). Name times relative to the constants (`shot - k_killcam_slow_ramp_down_ns / 2`), never as fresh literals.

- `killCamSlowMotionPercent`:
  - Classes: well before the ramp; inside the ramp-down; [shot, death]; inside the ramp-up; well after.
  - Boundaries: `shot - D` exactly (100); `shot` exactly (S); `death` exactly (S); `death + U` exactly (100); one ns inside each ramp end.
  - Relations: non-increasing over the ramp-down, non-decreasing over the ramp-up; every result in [S, 100] and a fixed point of `snappedPlaybackPercent`. The midpoint of each ramp equals the documented formula evaluated with the constants. `shot == death`: S only at the death instant, ramps on both sides.
  - The precondition `shot > death` is undefined: do not test it.
- `fatalShotTime`:
  - melee / environment / collision details -> death.
  - Despawn match -> its fire's time; explosion match -> its fire's time.
  - Two rounds of the killer: the later-ending one's fire, even when another fire is later than it.
  - Same projectile id but another owner, or another weapon -> ignored.
  - An end event after `death_time` -> ignored.
  - A matching fire only after the end event -> death.
  - No end event -> death.
  - A non-`k_game_events` datagram, an empty datagram and a truncated `k_game_events` datagram in the list -> skipped without throwing, and the other messages still count.
  - `k_bounce`/`k_attach` with the id -> ignored.
  - Result `<= death_time` in every case.
- `startKillCam`:
  - Without a shot: speed = curve at start (100 with the cap lead and shot = death).
  - With a shot inside the window: speed = the curve at start (below 100 when the start is inside the ramp, S when the start is at or past the shot).
  - `killcam->shot_time` equals the argument (or the death).
  - Window, clamping and `end` as before (the existing `StartKillCamTest`s stay valid).
- `nextSpoolState` (kill-cam):
  - Un-interacted: after each step `clock->percent() == killCamSlowMotionPercent(clock->position(), shot, death)`. It ends at `end` with `killcam_ended`. Wall time to the end exceeds the recorded span for a shot at the death.
  - Interacted, or after a command (e.g. `k_slower`): later steps leave the percent at what the command set.
  - A paused un-interacted kill-cam below the end resumes at the curve's speed.
- `pendingKillCamFor`: `kill_detail == event.detail` for `k_killed` and `k_crater`.
- Smoke (`killcam_smoke_test.cc`, new case):
  1. Encode a `k_game_events` fire of round R by killer K with a disc weapon, at time `death - 1.5 s`, then a despawn of R, then the kill at `death`, as `TimedMessage`s.
  2. Pass them to `fatalShotTime` and then to `startKillCam(start, head, death, killCamLead(3 s), shot)`.
  3. Step `nextSpoolState` in 10 ms wall steps with the head fixed past the end, until `killcam_ended`.
  4. Assert: the first step at or past the shot reads `k_killcam_slow_percent`; the percent before the shot never rises; it is 100 again from `death + k_killcam_slow_ramp_up_ns`; the kill-cam ends on its own; the wall time is greater than the recorded span.
- Must not test: the values of the four new constants (tests use them by name); `k_killcam_tail_ns`; `publishLiveOrSpooled` (internal, see issue 26-09-30-37); sound pitch.
- The existing tests in `session_feed_test.cc` (`StartKillCamTest.*`, `KillCamSpoolTest.*`) and `killcam_smoke_test.cc` that assumed 100 % throughout get adjusted by the coder in the same commit that changes the behaviour, to the new contract (shot = death by default). The tester adds the new cases.

## Playtest steps

Area REP; the orchestrator numbers them after P-REP-11. Settings: `respawn_delay_s 3`, player `kill_cam 1`, any map with bots (`bots 2`, tdm), 3D, mesh suits.

- Disc kill from ~30-40 m (let a disc bot kill you):
  - Correct: the kill-cam opens at normal speed and eases down over about a second until the disc leaves the bot's launcher. The disc flies at quarter speed; on the hit the speed comes back almost at once; the cam ends about half a second later. The sounds slow and drop in pitch with the picture.
  - Wrong: constant speed; a visible jump in speed; the slowest moment not at the shot.
  - Over-corrected: so slow the death is never reached before you click (with 3 s it should end ~1 s past "ready").
- Chaingun kill: the slowest stretch is just before the death, and the replay never stalls or stutters.
- Mortar kill at long range: the round's flight is slow the whole time and the kill-cam lasts noticeably longer.
- Crater (jet up high, fall without jetting): the replay from your own eyes slows into the impact, then the zoom-out starts.
- `respawn_delay_s 1.5` (0.5 s lead): the kill-cam starts already slowed and is short.
- In a slowed kill-cam, press a speed key: the speed changes by one step and stays there (no curve pulling it back). Pause/jump work as before.
- Skip gate: mashing keys still does nothing for ~1 s wall, then leaves (P-REP-10 unchanged).
- As a joiner (`--connect`) killed by the host's disc: same slowdown (the fire comes over the network).

## Sequencing

1. `killcam.hpp/.cpp`: the four constants, the `static_assert`, `killCamSlowMotionPercent`, and the `:killcam` BUILD dep on `//unbound/common:playback_speed`. Builds and tests green on its own.
2. `local_death.hpp/.cpp`: `PendingKillCam::kill_detail` and the `pendingKillCamFor` copy, with the doc. Green on its own (the new field defaults to 0).
3. `session_feed.hpp/.cpp`: `KillCamSpool::shot_time`, the `startKillCam` optional parameter, the curve in `advanceKillCam`, the `nextSpoolState` doc, `fatalShotTime`. Adjust the existing kill-cam tests that assumed 100 % in the same commit. Green on its own (session.cpp still calls the 4-argument form, which means shot = death).
4. `session.cpp`: compute the shot at the start site and pass it; update the `publishLiveOrSpooled` Doxygen.
5. Tester: the cases and the smoke above.

Parallel: touches only `src/unbound/app/{killcam,local_death,session_feed,session}.*` and their tests. It is disjoint from PLAN-misc-playtest-findings and from the model series (animation/modelling/render), so it can run alongside them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`app:killcam -> common:playback_speed` only).
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
