# PLAN-audio-events-and-thread: kill, death and swing sounds everywhere; sound-thread fixes; hum from physics

Status: ready
Pair: normal
Backlog source: docs/backlog/FIX2-fix-audio-events-and-thread.md
Concept sources: no `guidance/` CSV row covers audio; no `guidance/deviation-*.md` touches it. The design anchors are TARGET.md feature 2: "a separate sound thread plays events with a local (predicted) vs remote (server-confirmed) origin distinction. *(... kill/death sounds and richer sound design remain ...)*" and GUIDELINES.md: "Keep game **events** flowing through the sim, not buried in render code — the event stream is what stats and sounds will consume."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every kill, death and melee swing is heard on every machine (local, listen host, joined client, replay). The sound thread's four known bugs are fixed. The attach hum is driven by a physics-published metric, so the same ride sounds the same everywhere. A joined client leads deterministic remote explosions instead of hearing them a round trip late. One playtest then judges the whole mix (P-AUD-01..11, P-WIN-01 plus the new steps below), which TARGET feature 2 still lists as open.

## Scope

- In:
  1. Deaths and kills: two new one-shots, `k_death` (positional at the victim) and `k_kill` (feedback for the killer). Both are produced from the reliable `k_kill` match event on every path. No new wire kind for deaths.
  2. Melee swings: a new `NetEventKind::k_melee_swing` on `k_game_events` (sent to joiners and recorded). `PredictedTick::melee_swings` carries the joiner's own swing. Replays play swings.
  3. `MeleeSwingEvent` gains `pitch` (sim event only, never on the wire).
  4. Melee hit-volume boundary tests (issue 26-09-20-18 (a)).
  5. Hum from physics: `AgentBody::attach_work_mm_s`, snapshot version 65, new kernel identity hash. `carveWork` is deleted.
  6. Joiner loop scene: remote agents' loop fields come from the newest applied snapshot (`GameClient::lastSnapshot`), because prediction runs them with empty controls.
  7. Joiner explosion lead: `RemoteProjectileReconstructor::detonations()` plus a `LedExplosions` dedupe.
  8. Sound-thread bugs: the live mute timing (`LiveSoundGate`), the reversed-event race (`SoundEvent::reversed`), the k_spin candidate rule, and the listener during the death zoom-out.
  9. Test gaps: `applySoundPoll` (the sound thread's poll as a pure step), `deducedBounceDatagrams` (the client-role bounce recording), the time-scale test without fixed waits, and two tuning-pinned tests rewritten to derive from constants.
  10. Nits: the mine armed/alert tones move off the ball launcher's fire tone, and the `ui -> audio` rule comment is corrected.
- Out (non-goals and follow-ups):
  - Issue 26-07-09-03 (asset samples, occlusion) stays open with its `\todo` in `spatial.hpp`. The draft lists it, but the developer kept it out of this plan.
  - The event rework in `docs/backlog/LATER-revisit-event-handling.md` (client-authoritative shots, events as acked data). This plan adds one event kind in the current scheme only.
  - No direction (yaw/pitch) travels with `k_melee_swing`. The wedge visual reads `AgentMelee` from state; sound needs only the position.
  - No new volume config key; `k_kill` rides `hit_confirm_sound_percent`.
  - No change to the mine alert colour (decision below).
  - Own melee swings in a client-role recording (the client records received events; its own swing is not among them). This becomes a follow-up issue if the playtest misses it.

## Current state

- Audio (`src/unbound/audio/`, MAP "audio"; STATUS "Audio"): `sound_types.hpp` (`SoundKind`, `SoundEvent`, `LoopSource`, `TapeState`, `ListenerPose`), `sound_cues.hpp` (`cueRecipe`, `isPositional`, `voiceClass`), `sound_mixer.hpp` (`SoundMixer`), `voice_budget.hpp`, `sound_player.hpp` (`runSoundThread`, the only SDL file).
- Feed (`src/unbound/app/sound_feed.hpp`, target `//src/unbound/app:sound_feed`):
  - `collectSoundScene(world, tape, stamp_ns, prev_velocity*)` feeds `carveWork` from consecutive velocities. This is the app-side guess.
  - `authoritativeEventSounds` turns `MeleeSwingEvent`s into `k_melee_swing` on the local/host paths only.
  - `liveNetEventSounds` covers fire and explosion only.
  - `playbackSoundEvents` covers fire, explosion and bounce, plus flag cues from `k_match_event` through `flagCueFor`.
  - Nothing produces a death or kill sound.
- Match events: `MatchEventKind::k_kill` (`unbound/game/match_event.hpp`): subject = victim, other = killer (equal on a suicide). It is reliable to every joiner, recorded on every role, and already reaches all three sound producers:
  - `pushAuthoritativeFeedback` in `src/unbound/app/session.cpp`, which receives the tick's match events;
  - the joiner's `k_match_event` case in `runClientThread`;
  - `playbackSoundEvents`.
- Net: `src/unbound/net/game_events.hpp`.
  - `NetEventKind` runs 0..4 (`k_bounce` is record-only).
  - `toNetEvents` emits fires -> attaches -> explosions -> despawns.
  - `decodeGameEvents` rejects a kind byte past `k_bounce`.
  - `GameHost` (`server/game_host.cpp`, near the `toNetEvents(m_server.events())` call) sends `toNetEvents` to joiners and records it.
  - The wire has no protocol version (STATUS "Current versions").
- Sim:
  - `MeleeSwingEvent{tick, owner, position, yaw}` (`unbound/state/events.hpp`) is built in `physics/world_step.cpp`.
  - `AgentMelee::swing_pitch` already exists in `unbound/state/agent.hpp`.
  - `AgentBody` (same file) holds `ski_locked`.
  - The attach velocity terms live in `step()` in `src/unbound/physics/physics_world.cpp`: `applySkiEdge`, the ski-layer `movement_accel`, the lock assist, and `removed_speed_squared` from `resolve_wall`/`resolve_impact`.
  - Serialization: `putBody`/`getBody` in `src/unbound/sync/serialization.cpp`; `k_snapshot_format_version` = 64.
- Client:
  - `GameClient` (`client/game_client.hpp`) predicts every remote agent with `PlayerControls{}` (`buildInput`), so a remote agent's `jetting`/`skiing`/`ski_locked`/spin in `state()` are the prediction's, not the server's. The joiner feeds `collectSoundScene(render_world = client->state() ...)`.
  - `PredictedTick` has no swings, so a joiner hears neither its own swing nor anyone else's.
  - `RemoteProjectileReconstructor` ends a round at its own solid contact (ahead of the server's event) and reports `bounces()`.
- Spooling: `LiveSpool::liveSounds()` in `session.cpp` picks the sink from the *previous* iteration's state, and `publishLiveOrSpooled` steps the state at the end of the iteration. That is the off-by-one in both directions.
- Mixer: `SoundMixer::push` reverses a cue when the *current* tape rate is negative. A same-epoch pause scene between push and drain flips that decision. `setScene` keeps a k_spin source at level 0 as a candidate while it has a voice.
- Listener: `shell::updateListener` (`src/unbound/shell/cameras.hpp`) ignores the death zoom-out. `assembleFrame` computes the zoom camera as `ui::deathZoomPose(death_zoom->start, top_view_pose, now - started_ns)`.
- Issues this plan closes. The coder deletes each file and every `ISSUE <id>` / `\todo ISSUE <id>` link (`grep -rn 'ISSUE <id>'`):
  - 26-07-09-02 remote-kill-melee-sounds;
  - 26-09-20-18 melee-volume-and-swing-pitch;
  - 26-07-19-05 client-sound-determinism;
  - 26-09-30-38 sound-thread-bugs;
  - 26-10-03-08 audio-test-gaps;
  - 26-09-19-13 audio-nits.
- Decisions recorded with the developer (the reviewer checks they are reflected, not re-opened):
  - Death sounds ride `k_kill`; swings get a wire kind.
  - 26-09-19-13 (a): the alert red stays. P-COLOR-05 accepts it; the blink, not the hue, tells the mine apart. The 2D mine colour gets a playtest screenshot (P-COLOR-09).
  - 26-09-19-13 (b): `SvfFilter` (a member type of `voice.hpp`'s voices), `toSoundVelocity` (used by `main.cpp` and the feed) and `OneShotVoice::stopping()` (used by the mixer) are all used, so they stay public.
  - 26-10-03-08 (a): the replay smoke keeps its synthetic tape (the only way to pin cue timing and direction). The recorded server-file path already exists (`recordLowServerFile`), and the client role is covered by `deducedBounceDatagrams`.

## Design

### Modules, files, edges

| Package | Files | Change |
|---|---|---|
| `//unbound/state` | `events.hpp`, `agent.hpp` | `MeleeSwingEvent::pitch`; `AgentBody::attach_work_mm_s` |
| `physics` | `world_step.cpp`, `physics_world.cpp`, `physics_world.hpp` (doc), `kernel_identity_test.cc` | fill both; new hash |
| `sync` | `serialization.{hpp,cpp}` | v65: `attach_work_mm_s` after `ski_locked` |
| `net` | `game_events.{hpp,cpp}` | `k_melee_swing = 5` |
| `client` | `game_client.{hpp,cpp}`, `remote_projectile_reconstructor.{hpp,cpp}` | `PredictedTick::melee_swings`, `lastSnapshot()`, `detonations()` |
| `audio` | `sound_types.hpp`, `sound_cues.{hpp,cpp}`, `sound_mixer.{hpp,cpp}`, `sound_player.{hpp,cpp}` | new kinds, `reversed`, spin rule, `applySoundPoll` |
| `app` | `sound_feed.{hpp,cpp}`, `session_feed.{hpp,cpp}`, `session.cpp`, `session.hpp` (doc), `replay_thread.hpp` (doc) | producers and wiring |
| `shell` | `cameras.{hpp,cpp}`, `shell.cpp` | zoom listener |
| scripts | `scripts/dependency_rules.txt` | comment only |

No new dependency edge.
- `app:sound_feed` already depends on `state:events`, `state:world`, `net:game_events` and `audio`.
- `client:remote_projectile_reconstructor` already reaches `physics` (it calls `stepProjectile`); `yieldPropertiesForWeapon` is in `common:weapon` (`projectile_properties.hpp`).
- `shell:cameras` gains `ui/death_zoom.hpp` and `render/camera_pose.hpp` only if not already reachable. `shell:frame_assembly` already uses both, so the coder adds the BUILD dep to `shell:cameras` if missing; this is an existing package edge `shell -> ui` / `shell -> render`.

### Threads

- Only the live-thread sound sink changes: `LiveSoundGate` is owned by the session thread (single writer).
- `SoundQueue` stays the one cross-thread one-shot channel.
- The sound thread's poll order stays drain -> listener -> scene -> volumes -> push. It moves into `applySoundPoll` so it can be tested.

### Wire, snapshot and replay formats

- `NetEventKind::k_melee_swing = 5`. Decode rejects kind bytes > 5. No protocol version exists, so an old peer receiving kind 5 fails to decode; that is accepted (no back-compat).
- `k_snapshot_format_version` 64 -> 65, with the Doxygen version list in `serialization.hpp` extended: "65: `AgentBody::attach_work_mm_s` (u16) after `ski_locked`". Old snapshots and replays are rejected through the stored snapshot version. `k_replay_format_version` stays 2.
- `k_kernel_identity_hash`: the coder sets it to the value `physics/kernel_identity_test` reports after step 1. The only cause is the new body bytes; no sim behaviour changes.

### Numbers (each is an engineering choice unless a source is named; all live where stated)

| Constant | Value | Lives in | Note |
|---|---|---|---|
| `k_attach_work_reference_mm_s` | 1'500.0 | `app/sound_feed.hpp` | Work at which the hum's carve level reaches 1. A 40 m/s carve turning 2 deg/tick changes velocity by ~1.4 m/s per tick. Tuned in P-AUD-08. |
| `attach_work_mm_s` saturation | 65'535 | field type `std::uint16_t` | Saturating. |
| `k_led_explosion_retention_ns` | 2'000'000'000 | `app/sound_feed.hpp` | Equals `RemoteExplosionFeed`'s 2 s retention. |
| `k_led_explosion_match_mm` | 2'000.0 | `app/sound_feed.hpp` | A server blast farther than this from the led one is a different outcome and plays. |
| `k_mine_armed` tone | 740 Hz (alert 1.5x = 1110 Hz) | `sound_cues.cpp` | Was 880 Hz, equal to the ball launcher's fire tone. |
| `k_kill` recipe | sine 1320 Hz, delay 0, decay 90 ms, gain 1; sine 1760 Hz, delay 80 ms, decay 160 ms, gain 0.8; recipe gain 0.22, nominal 1320 | `sound_cues.cpp` | 0.75 x the pling's 1760 Hz (a fourth: consonant with a simultaneous confirm). |
| `k_death` recipe | triangle 300 -> 90 Hz, sweep 450 ms, decay 500 ms, gain 1; low-passed noise 400 Hz, decay 250 ms, gain 0.3; recipe gain 0.35, nominal 300 | `sound_cues.cpp` | A falling, heavy cue. |

### Hum metric (physics)

In `step()` (`physics_world.cpp`), using the function's own locals:
- `edge_dv` = |velocity after `applySkiEdge` − velocity before it|; 0 when `ski_steered` is false.
- `layer_dv` = |`movement_accel`| × tick duration when `effective_skiing`; 0 otherwise.
- `impact_dv` = sqrt(max(0, `removed_speed_squared`)), the speed removed by this tick's wall and impact resolution.
- The lock assist is excluded: it is jet work added to the body, not dissipated.

Then `out.live.body.attach_work_mm_s = ski_locked_out ? min(65535, llround(edge_dv + layer_dv + impact_dv in mm/s)) : 0`. `step()` never reads the field. Every path that zeroes `ski_locked` (the held/dead branch near the second `ski_locked = false`) also zeroes it.

### Kill and death cues

- `killSoundEvents` runs on each `k_kill`: on the authoritative paths inside `pushAuthoritativeFeedback` (local agent `k_ego_agent_id`), in the joiner's `k_match_event` case (local agent `local_id`, nullopt while `k_unspawned_agent_id`), and in `playbackSoundEvents` (the viewer).
- Victim positions come from a `std::map<std::uint64_t, SoundVec3>` each producer keeps through `observeAgentPositions`. It is observed after the iteration's sounds, so a victim pruned this tick is still found. The map is cleared on a map change (authoritative, joiner) and on `SpoolPublisher::reset` or a jump (playback).

### Joiner wiring (in `runClientThread`)

- `k_game_events`: `liveNetEventSounds(..., &led_explosions)` now also yields remote `k_melee_swing`.
- After every `remote_reconstructor.step(...)`, the joiner does three things for each `detonations()` element:
  - pushes one `SoundEvent{k_explosion, k_remote, weapon, source_id owner, position, play_at now}`;
  - calls `led_explosions.lead(id, position, now)`;
  - calls `led_explosions.prune(now)` once per iteration.
- Every predicted tick pushes `meleeSwingSounds(predicted.melee_swings, ..., k_local, ...)`.
- `led_explosions.clear()` and the positions map's `clear()` run wherever `remote_reconstructor.reset()` runs.
- The loop scene: `collectSoundScene(withSnapshotLoopFields(render_world, client->lastSnapshot(), local_id), ...)`.

### Spooling

- `LiveSpool::muted_sounds` is replaced by `LiveSoundGate gate`.
- `liveSounds()` always returns `gate.sink()`; the parameter is kept for the callers' shape or removed, whichever is fewer edits.
- `publishLiveOrSpooled` calls `gate.settle(!spool->state.clock.has_value(), spool->live_epoch_ns, sound_queue)`. It goes *after* the state step and after `live_epoch_ns` is renewed on a return to live, replacing the `(void)spool->muted_sounds.drain()` at its top. The doc's "The muted sound sink is drained every call" becomes "the iteration's held sounds are settled after the step".

### Listener

`stepShell` passes the zoom camera to `updateListener`. The camera is `ui::deathZoomPose(death.death_zoom->start, top_view_pose, in.now_ns - death.death_zoom->started_ns)` while `death.death_zoom` is set after `updateDeath`, nullopt otherwise; `top_view_pose` is the same value `assembleFrame` gets. If `top_view_pose` is computed after `updateListener` today (`shell.cpp`, the `top_view_pose` local), move its computation earlier; it depends only on the map and display.

### Public API sketch

`unbound/state/events.hpp`
```cpp
/// \brief A melee swing was committed this tick.
/// \detail `owner` is the attacker's stable agent id, `position` its own position at the commit
///   tick (the sound origin), and `yaw`/`pitch` the same quantized view angles step() wrote to
///   AgentLive::melee.swing_yaw/swing_pitch (pitch clamped to +/-pi/2, same quantum as
///   PlayerInputState::view_pitch). One per commit. Consumers that need the wedge's direction
///   decode it with meleeSwingDirection/meleeSwingNormal (kinematics/weapon_pose.hpp).
struct MeleeSwingEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    Vec3Point<ExactLength> position;
    std::uint16_t yaw = 0;
    std::int16_t pitch = 0;
};
```

`unbound/state/agent.hpp` (in `AgentBody`)
```cpp
/// The attachment's work this tick, mm/s: on a tick that ends `ski_locked`, the speed the ski
///   field's edge hold, its layer acceleration and this tick's wall/impact resolution changed
///   (the lock assist excluded), rounded and saturated at 65535; 0 on every other tick. Written by
///   step(), never read by it; drives the attach hum on every machine (snapshot-carried).
std::uint16_t attach_work_mm_s = 0;
```

`src/unbound/net/game_events.hpp`
```cpp
/// \detail `k_bounce` is RECORD-ONLY (as before). `k_melee_swing`: one per MeleeSwingEvent;
///   tick, owner and position (the swinger's) are the event's; weapon k_none, projectile_id 0,
///   velocity, attached_agent and attach_offset zero. Its direction is not carried.
enum class NetEventKind : std::uint8_t {
    k_fire = 0, k_explosion = 1, k_despawn = 2, k_attach = 3, k_bounce = 4, k_melee_swing = 5,
};

/// \brief Convert a WorldStepEvents to a flat vector of NetGameEvents, in fires -> attaches ->
///   explosions -> despawns -> melee swings order (one k_melee_swing per MeleeSwingEvent, fields
///   as NetEventKind documents).
[[nodiscard]] std::vector<NetGameEvent> toNetEvents(WorldStepEvents const& events);

/// \brief Decodes k_game_events. Throws std::runtime_error on ... a kind byte past
///   `k_melee_swing` ... (rest unchanged).
[[nodiscard]] std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);
```

`src/unbound/client/game_client.hpp`
```cpp
struct PredictedTick {
    PlayerControls controls;
    std::vector<AgentAction> actions;
    bool local_hit = false;
    std::vector<BounceEvent> bounces;
    /// The predicted step's MeleeSwingEvents whose owner is the local agent, in event order.
    std::vector<MeleeSwingEvent> melee_swings;
};

/// \brief The world of the newest applySnapshot call as passed in (before the reconciliation
///   replay), or nullptr before the first. Valid until the next applySnapshot.
[[nodiscard]] WorldState const* lastSnapshot() const;
```
`predict()`'s doc gains: "`melee_swings` = the step's `WorldStepEvents::melee_swings` with owner == the local agent id. Reconciliation replays inside applySnapshot report none."

`src/unbound/client/remote_projectile_reconstructor.hpp`
```cpp
/// \brief The detonations of the last step() call: one ExplosionEvent (tick = the stepped tick,
///   owner, projectile_id, weapon, position after that stepProjectile call) per stepProjectile
///   call in that step() whose result set `should_despawn` and whose weapon has
///   yieldPropertiesForWeapon(weapon).has_explosion, catch-up ticks included, in tracked order
///   then tick order. A round removed by a lifetime expiry or by ingest() (the server's
///   k_explosion/k_despawn) is not a detonation. Empty before the first step(), after reset(), and
///   after a step() without one. ingest() does not change it.
[[nodiscard]] std::vector<ExplosionEvent> const& detonations() const;
```

`src/unbound/audio/sound_types.hpp`
```cpp
enum class SoundKind : std::uint8_t {
    k_fire, k_explosion, k_melee_swing, k_mine_armed, k_mine_alert, k_bounce, k_hit_local,
    k_hit_confirmed, k_hit_midair, k_hurt, k_crash, k_flag_grab, k_flag_drop, k_flag_capture,
    k_death,  ///< an agent died: placed at the victim, centred when the listener is the victim
    k_kill,   ///< the listener's agent killed another agent (never on a self-kill)
};

/// \detail `hit_local` scales k_hit_local, `hit_confirmed` k_hit_confirmed, k_hit_midair and
///   k_kill, `hurt` k_hurt. Every other kind plays at 1.
struct SoundKindVolumes { /* unchanged fields */ };

/// \detail (SoundEvent, added) `reversed`: the cue plays backwards. Set by the producer from the
///   tape it was produced under (playback at a negative rate); false for every live producer. The
///   mixer reads this, never the tape rate at push time.
struct SoundEvent {
    /* existing fields */
    bool reversed = false;
};
```

`src/unbound/audio/sound_cues.hpp` (doc changes, same signatures)
```cpp
/// cueRecipe additions:
///   - k_kill: differs from k_hit_local, k_hit_confirmed and k_hit_midair; nominal_hz = 0.75 x the
///     k_hit_confirmed nominal_hz; at least one layer with delay_ms == 0 and at least one with
///     delay_ms > 0 whose start_hz is above every delay-0 layer's start_hz (a rising two-note);
///     recipeDurationNs <= 500 ms.
///   - k_death: differs from every other kind's recipe; every layer's end_hz <= its start_hz and
///     at least one layer's end_hz < its start_hz (falling); origin ignored.
///   - k_mine_armed, k_mine_alert: fixed; alert nominal_hz = 1.5 x armed; neither equals the
///     nominal_hz of any k_fire recipe (every weapon, either origin).
///   (origin k_remote list unchanged: k_fire, k_explosion, k_melee_swing, k_bounce.)
/// isPositional: false for k_hit_local, k_hit_confirmed, k_hit_midair, k_hurt, k_crash, the flag
///   cues and k_kill; false for k_fire, k_melee_swing and k_death whose source_id equals
///   `listener_agent`; false for k_death without a source_id; true otherwise.
/// voiceClass: ... k_death -> k_alert; k_kill -> k_feedback.
```

`src/unbound/audio/sound_mixer.hpp`
```cpp
/// setScene \detail change: "... minus k_spin sources whose spin levels are all 0 (whether or not
///   they have a voice: such a voice is not picked and sustains its grace, then releases) ..."
/// push \detail change: "... reversed when event.reversed ..." (replaces "when the current tape
///   rate is negative").

/// \brief One sound-thread poll on `mixer`, in this order: setListener(listener),
///   setScene(scene), setKindVolumes(volumes), then push(e) for every element of `events` in
///   order. So an event produced under a scene's new epoch is never dropped as older than the
///   mixer's epoch, and every event is placed against `listener`.
/// \pre mixer is non-null.
void applySoundPoll(SoundMixer* mixer, std::vector<SoundEvent> const& events,
                    ListenerPose const& listener, SoundScene scene, SoundKindVolumes volumes);
```
`runSoundThread`'s doc: "drains `queue`, reads listener, scene and volumes, calls applySoundPoll, then renders ...". The parenthetical about reversed events is dropped, because `SoundEvent::reversed` now carries the direction.

`src/unbound/app/sound_feed.hpp`
```cpp
/// \brief Where the attach hum's carve level reaches 1 (engineering; tuned in playtest).
inline constexpr double k_attach_work_reference_mm_s = 1'500.0;

/// \brief min(1, attach_work_mm_s / k_attach_work_reference_mm_s): 0 at 0, non-decreasing,
///   1 at and above the reference. Pure.
[[nodiscard]] double attachCarveLevel(std::uint16_t attach_work_mm_s);

/// \brief This iteration's scene of `world`.
/// \detail As before, except k_attach's carve_work = attachCarveLevel(body.attach_work_mm_s).
///   No state is carried between calls.
[[nodiscard]] SoundScene collectSoundScene(WorldState const& world, TapeState tape,
                                           std::int64_t stamp_ns);

/// \brief `world` with every remote agent's loop inputs from `snapshot`.
/// \detail For each agent of `world` whose agent_id != local_agent and that `snapshot` holds
///   under the same agent_id: body.jetting, body.skiing, body.ski_locked, body.attach_work_mm_s,
///   vitals.overcharge_remaining_ns, slots.current and slots.spin_ns become the snapshot agent's;
///   every other field stays `world`'s. The local agent and agents absent from `snapshot` are
///   unchanged; a null `snapshot` returns `world` unchanged. Pure.
[[nodiscard]] WorldState withSnapshotLoopFields(WorldState world, WorldState const* snapshot,
                                                std::uint64_t local_agent);

/// \brief Writes toSoundVec3(body.position) of every agent in `agents` into `positions` under its
///   agent_id (overwriting); ids not in `agents` keep their entry.
/// \pre positions is non-null.
void observeAgentPositions(std::vector<PlayerState> const& agents,
                           std::map<std::uint64_t, SoundVec3>* positions);

/// \brief The cues of one match event, all play_at `play_at_ns`, epoch `epoch_ns`, reversed false.
/// \detail Empty unless event.kind == k_kill. Then, in order:
///   1. k_death, origin k_local, weapon k_none: when `last_positions` holds event.subject_agent (the
///      victim), source_id = the victim and source_position = that position; otherwise no
///      source_id and a zero position (isPositional then centres it).
///   2. k_kill, origin k_local, no source_id, zero position: only when `local_agent` is set,
///      event.other_agent == *local_agent and event.other_agent != event.subject_agent.
///   Pure.
[[nodiscard]] std::vector<SoundEvent> killSoundEvents(
    MatchEventData const& event, std::optional<std::uint64_t> local_agent,
    std::map<std::uint64_t, SoundVec3> const& last_positions, std::int64_t play_at_ns,
    std::int64_t epoch_ns);

/// \brief One k_melee_swing per element of `swings`: origin `origin`, weapon k_none, source_id
///   owner, source_position the event's, source_velocity ownerVelocity(agents, owner), play_at
///   now_ns, epoch `epoch_ns`. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> meleeSwingSounds(std::vector<MeleeSwingEvent> const& swings,
                                                       std::vector<PlayerState> const& agents,
                                                       SoundOrigin origin, std::int64_t now_ns,
                                                       std::int64_t epoch_ns);

inline constexpr std::int64_t k_led_explosion_retention_ns = 2'000'000'000;
inline constexpr double k_led_explosion_match_mm = 2'000.0;

/// \brief The remote explosions a joined client already played ahead of the server's event.
class LedExplosions {
   public:
    /// \brief Holds `projectile_id` as led at `position` (mm) at `now_ns`; a second lead of the
    ///   same id replaces the first.
    void lead(std::uint64_t projectile_id, SoundVec3 const& position, std::int64_t now_ns);
    /// \brief Whether the server's explosion of `projectile_id` at `position` was already played:
    ///   true when the id is held and the distance from its led position is <=
    ///   k_led_explosion_match_mm. A held id is forgotten by either outcome; an unheld id gives
    ///   false.
    [[nodiscard]] bool consume(std::uint64_t projectile_id, SoundVec3 const& position);
    /// \brief Forgets every lead with now_ns - its lead time > k_led_explosion_retention_ns.
    void prune(std::int64_t now_ns);
    /// \brief Forgets every lead.
    void clear();
    /// \brief How many leads are held.
    [[nodiscard]] std::size_t size() const;
};

/// \brief A joined client's one-shots of one delivered k_game_events batch, origin k_remote.
/// \detail k_fire (one per (owner, tick) for a shockwave weapon), k_explosion and k_melee_swing
///   whose owner != local_agent; a k_explosion for which led->consume(projectile_id, position)
///   is true yields nothing. Every other kind yields nothing. play_at = now_ns + min(tick - the
///   earliest tick of any event in `events`, k_max_remote_spread_ns). Source rules as
///   authoritativeEventSounds (k_melee_swing as meleeSwingSounds); epoch `epoch_ns`.
/// \pre led is non-null.
[[nodiscard]] std::vector<SoundEvent> liveNetEventSounds(std::vector<NetGameEvent> const& events,
                                                         std::uint64_t local_agent,
                                                         std::vector<PlayerState> const& agents,
                                                         std::int64_t now_ns, std::int64_t epoch_ns,
                                                         LedExplosions* led);

/// \brief The playback one-shots due while the tape moved from `from` to `to`.
/// \detail As before, plus: each k_game_events datagram's k_melee_swing (origin k_local when its
///   owner == viewer, else k_remote; source rules as meleeSwingSounds); each k_match_event
///   datagram's killSoundEvents(event, viewer, last_positions, ...) after its flag cue. Every
///   produced event has reversed = (tape.rate < 0). Timing rule unchanged.
[[nodiscard]] std::vector<SoundEvent> playbackSoundEvents(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::optional<std::uint64_t> viewer, std::vector<PlayerState> const& agents,
    std::map<std::uint64_t, SoundVec3> const& last_positions, TapeState tape,
    std::int64_t now_ns);
```
Deleted: `carveWork` and its `k_carve_work_reference_mm_s`. `authoritativeEventSounds` keeps its contract; it may build its swings through `meleeSwingSounds`.

`src/unbound/app/session_feed.hpp`
```cpp
/// \brief Holds a live thread's sounds of one iteration until that iteration's spool state is
///   known, so entering spooling mutes the iteration it happens in and returning to live plays
///   the iteration it happens in.
class LiveSoundGate {
   public:
    /// \brief The queue the live code pushes this iteration's sounds to.
    [[nodiscard]] SoundQueue* sink();
    /// \brief Empties the held sounds: when `live`, pushes each to `out` in push order with
    ///   tape_epoch_ns = live_epoch_ns (every other field unchanged); otherwise discards them.
    /// \pre out is non-null when live.
    void settle(bool live, std::int64_t live_epoch_ns, SoundQueue* out);
};

/// \brief The client role's record-only bounce datagrams: k_game_events datagrams of
///   map_generation `generation` carrying bounceNetEvents(own) then bounceNetEvents(remote), at
///   most k_max_game_events_per_message events each, in order; empty when both are empty.
[[nodiscard]] std::vector<std::vector<std::byte>> deducedBounceDatagrams(
    std::vector<BounceEvent> const& own, std::vector<BounceEvent> const& remote,
    std::uint32_t generation);
```
`SpoolPublisher::publish` step 3: `playbackSoundEvents(..., world.agents, m_last_positions, tape, now_ns)`, then `observeAgentPositions(world.agents, &m_last_positions)`, and `collectSoundScene(world, tape, now_ns)`. `m_loop_prev_velocity` is replaced by `m_last_positions`, which `reset()` and a jump clear. `recordDeducedBounces` in `session.cpp` becomes a loop over `deducedBounceDatagrams`.

`src/unbound/shell/cameras.hpp`
```cpp
/// \brief Applies the death module's zoom request, tracks the ego's last live pose and returns the
///   sound listener.
/// \pre `in.view` is non-null.
/// \detail (existing rules first) ... When `death_zoom_camera` is set, the returned listener is
///   instead {position = its position_mm, velocity zero, facing_yaw = its yaw_rad, agent_id
///   nullopt}, whatever else holds; the zoom request and the ego pose tracking still apply.
[[nodiscard]] ListenerPose updateListener(CameraState& state, FrameInputs const& in,
                                          CameraRequest const& request, Slice const& active_slice,
                                          SoundVec3 const& ego_velocity,
                                          std::optional<CameraPose> const& death_zoom_camera);
```
`stepShell`'s doc step 4 names it: "updateListener (with updateDeath's request and, while death.death_zoom is set, the zoom-out camera ui::deathZoomPose(start, top view, now - started_ns))".

`scripts/dependency_rules.txt`: the `ui -> audio` comment becomes "ui:spectate reads `ListenerPose` from audio/sound_types.hpp, a data-only header; no audio algorithm is reached".

## Acceptance criteria

1. On a local `./play` and on `--host`, every `k_kill` produces one `k_death` and, when the ego is the killer of another agent, one `k_kill`. A self-kill produces `k_death` only.
2. On a joined client, the same holds for every `k_kill` received, with the joiner's `local_id` as the local agent. Nothing plays while the joiner is unspawned except `k_death`.
3. In replay playback, every `k_kill` in the played window gives `k_death` (and `k_kill` when the viewer is the killer), and plays reversed at negative speed.
4. A joined client plays a `k_melee_swing` for its own swing at the predicted tick (origin local) and for every other agent's swing from `k_game_events` (origin remote). Replay playback plays recorded swings. Each holds for every suit and both melee weapons (blade, shock lance).
5. `toNetEvents` emits one `k_melee_swing` per `MeleeSwingEvent`; `encodeGameEvents`/`decodeGameEvents` round-trip it; kind byte 6 is rejected.
6. `MeleeSwingEvent::pitch` equals the swinger's `AgentMelee::swing_pitch` after the commit, for zero, positive and negative pitch.
7. `AgentBody::attach_work_mm_s` is 0 on every tick that does not end ski-locked, positive on a ski-locked carve whose edge hold changes the velocity, and survives a snapshot round-trip. `k_snapshot_format_version` is 65 and `k_kernel_identity_hash` matches `kernel_identity_test`.
8. `carveWork` no longer exists. The attach hum's carve level comes from `attach_work_mm_s` for every agent on every path, and on a joiner remote agents' loop fields come from `lastSnapshot()`.
9. A joined client plays a remote round's terrain or structure detonation when the reconstructor reaches it. The server's later `k_explosion` for that id within `k_led_explosion_match_mm` plays nothing; one farther away still plays.
10. Live sounds pushed in the iteration that enters spooling are not heard; those pushed in the iteration that returns to live are heard, with the new live epoch.
11. A cue produced reversed plays reversed even when a same-epoch pause scene is adopted before it is pushed.
12. With more than `loopCap(k_spin)` chaingun holders, a far spinning chaingun gets a voice once the near idle ones' grace and release are over. This holds for each chaingun size.
13. During the death zoom-out the listener follows the zoom camera (position and yaw, no agent id). After the zoom-out ends or the player respawns, the listener follows the normal rules.
14. The mine armed and alert tones differ from every fire tone.
15. Each of the six issue files in "Current state" is deleted, with every link; 26-07-09-03 and its link remain.
16. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Name relations, never catalogue literals. Never pin `k_attach_work_reference_mm_s`, `k_led_explosion_*`, recipe Hz/ms values, `loopCap` numbers or the kernel hash; use the constants by name where a relation needs them.

- **`resolveMeleeHits` volume (26-09-20-18 a)**: at pitch 0, for every (attacker suit, target suit) pair:
  - A target vertically offset by exactly `suitCapsule(target).heightMm() / 2 + attacker radius` is hit; one more mm misses.
  - The same at the 3D reach boundary: the target exactly at reach is hit, one mm beyond misses.
  - Derive every boundary from the documented formula.
- **`MeleeSwingEvent`**: `pitch` and `yaw` equal `AgentMelee::swing_pitch/swing_yaw` after a commit through `stepWorld`, for pitch 0, up and down; no event on a tick without a commit.
- **`attach_work_mm_s`** (through `stepWorld`): 0 on the ground, airborne and skiing unlocked; > 0 on a locked tick that carves (heading turning against the velocity); 0 again on the tick the lock ends. A serialize/deserialize round-trip keeps a non-zero value. Do not test magnitudes.
- **`toNetEvents` / codec**:
  - Swings come last, one per event, with fields as documented (weapon k_none, ids and velocity zero).
  - The codec round-trips `k_melee_swing`; kind byte 6 throws.
  - `RemoteProjectileReconstructor::ingest` and `RemoteExplosionFeed` ignore a `k_melee_swing` (tracked rounds unchanged).
- **`PredictedTick::melee_swings`**: the local agent's committed swing appears once on its predicted tick; a remote agent's never; a reconciliation (`applySnapshot`) replay reports none.
- **`GameClient::lastSnapshot`**: nullptr before the first `applySnapshot`; afterwards its agents equal the passed world's (lean and full).
- **`detonations()`**:
  - Include: an explosive round flown into terrain gives exactly one, at the step it ends; an explosive round with a catch-up gives it in the catch-up step.
  - Exclude: a non-explosive round hitting terrain gives none; a lifetime expiry gives none; an `ingest`-ended round gives none.
  - Lifecycle: empty after `reset()` and after a step without one.
- **`SoundKind` recipes, `isPositional`, `voiceClass`**: every relation in the sound_cues Doxygen above (k_kill vs the hit trio, the 0.75 ratio, rising two-note, duration bound; k_death falling and distinct; mine tones vs every fire recipe of every weapon and both origins); the `isPositional` table for every listed kind; `voiceClass` of `k_death` and `k_kill`.
- **`SoundKindVolumes`**: `hit_confirmed` scales a `k_kill`'s output (render one with volume 0.5 vs 1 and compare peak ratios); `k_death` ignores every volume.
- **`SoundMixer`**:
  - `reversed`: a `reversed` event plays reversed at a rate-0 scene of the same epoch (compare against the same cue pushed reversed=false: the sample order differs).
  - Spin rule (the crowd case), for each chaingun size: `loopCap(k_spin)` near holders at level 0 that held voices plus one far holder spinning; after enough scenes to cover `k_loop_grace_ns` plus the release, `loopVoices()` holds the far one. An all-zero k_spin source without a voice still gets none (existing test stays).
- **`applySoundPoll`**:
  - Epoch: an event stamped with the scene's newer epoch is admitted on a mixer whose epoch was older; an event stamped older than the scene's epoch is dropped.
  - Listener: an event's `audible_gain` reflects the listener passed in the same call.
- **`attachCarveLevel`**: 0 -> 0; `k_attach_work_reference_mm_s` -> 1; above it -> 1; non-decreasing across a sweep.
- **`collectSoundScene`**: `k_attach.carve_work == attachCarveLevel(body.attach_work_mm_s)`; two calls with the same world give the same scene (no carried state).
- **`withSnapshotLoopFields`**: the listed fields are copied for a remote agent present in both; position and velocity kept; the local agent unchanged; an agent missing from the snapshot unchanged; null snapshot is the identity.
- **`observeAgentPositions`**: inserts and overwrites; keeps absent ids.
- **`killSoundEvents`**:
  - Kinds: non-`k_kill` -> empty.
  - Victims: another agent killed by the local agent -> {k_death at the victim, k_kill}; the local agent killed -> {k_death with source_id = local} (centred by `isPositional`); a suicide by the local agent -> {k_death} only; a kill between two others -> {k_death}.
  - Positions and arguments: an unknown victim position -> k_death without source_id; `local_agent` nullopt -> never k_kill.
- **`meleeSwingSounds`**: fields per element; empty in, empty out.
- **`LedExplosions`**: lead+consume at the same position -> true then false (forgotten); consume beyond `k_led_explosion_match_mm` -> false and forgotten; unheld -> false; prune strictly past retention forgets, at exactly retention keeps; a second lead replaces the first; `clear`, `size`.
- **`liveNetEventSounds`**: swing kinds for remote owners only; a led explosion yields nothing; an unled one plays; the existing classes stay.
- **`playbackSoundEvents`**:
  - New cues: swings with viewer-dependent origin; kill cues from `k_match_event` `k_kill`.
  - Direction: `reversed` true for every event at a negative rate, false at a positive one.
- **`LiveSoundGate`**: settle live forwards in order with the epoch rewritten; settle not live discards; held events never leak into a later settle.
- **`deducedBounceDatagrams`**: empty/empty -> none; ordering own then remote; splits at `k_max_game_events_per_message` (use the constant: n = 2 x max + 1 gives 3 datagrams); every datagram decodes with the given generation and only `k_bounce` events.
- **`updateListener`**: with a zoom camera, the listener equals the camera pose (yaw, position, zero velocity, no agent) in every view and spectating state; without one, the existing behaviour is unchanged.
- **Existing tests to fix (26-10-03-08)**:
  - `BounceEventTest.ARestingGrenadeReportsNone`: derive the run length and drop from the weapon's `Fuse` and the restitution constants, so the rest phase ends before the fuse by construction.
  - `ChaingunSpinLevelsTest.ContinuousFireSpinsUpEveryClusterTheSizeHas`: the "below 1 at half spin-up" check becomes "strictly below 1 at every tick before `weaponSpinup(w)` elapses" (derived from the sim's own spin-up).
  - `RunPhysicsThreadTimeScaleTest`: replace the fixed waits with deadline polling (5 s cap): wait until the tick is stable across two reads 20 ms apart for "paused", until it exceeds the paused tick for "resumed". The 100 ms freeze check stays a sleep, since it can only miss, never flake.
- **Smoke**: extend `ReplayThreadSmokeTest`'s synthetic tape with a `k_melee_swing` at 1.5 s and a `k_kill` (victim present in the world) at 3.5 s. Forward at rate 1 they give one `k_melee_swing` and one `k_death`. Backward, both arrive with `reversed` true.
- **Do not test**: recipe numbers, `k_attach_work_reference_mm_s`'s value, the kernel hash value, exact play_at offsets beyond the documented rule, or private `SoundMixer` state.

## Playtest steps

Run P-AUD-01..11 and P-WIN-01 as written (headphones, default `master_volume_percent`, 3D). The orchestrator adds these steps:

- P-AUD-12 Kill and death: `bots = 6`, `game_mode = tdm`, `--host`. Kill a bot, die to a bot, press K, crater from a height.
  - Correct: on your kill, a short rising two-note plus the bot's falling death sound from where it died; on your own deaths, the death sound centred (K and crater too, without the kill note). Bot-on-bot deaths are heard faint from their place.
  - Repeat as a joiner (`--connect 127.0.0.1`) at 50-150 ms ping: same cues, one round trip later.
  - Over: the death sound masks fire and explosions, or the kill note is louder than the hit pling.
  - Note: the kill-cam replays your death, so the death sound plays once live and once at the replayed moment; that is expected.
- P-AUD-13 Swings: as a joiner, swing the blade and the lance (light and heavy) near a host bot that swings at you. Your swing is instant; the bot's is audible from its side when its wedge shows. Replay the recording and hear both. Wrong: silent remote swings.
- P-AUD-14 Joiner explosion lead: joiner at 100-150 ms ping, host fires discs and mortars into terrain near you. Correct: the blast sounds when the round visibly hits the ground, not a beat later, and is never doubled. Shots that hit an agent still sound at the server's word.
- P-AUD-15 Zoom listener: crater from a height (or K). During the 4 s zoom-out, sounds follow the camera upward: nearby fights fade and pan with the camera's yaw. Wrong: sound stuck at the spectator's previous pose.
- P-AUD-08 (extend): also as a joiner, watch the host ride an attach face for 10 s. Hum present and steady, rising with harder carves the same way it does on the host. Tune `k_attach_work_reference_mm_s` if it is pinned at the top (over) or barely moves (under).
- P-AUD-10 (extend): live spool. Rewind while a fight goes on: no live sound in the frame you rewind; End: live sounds resume on the first frame back.
- P-COLOR-09 2D mine: `--//src/unbound/render:backend=2d`, place a mine as heavy and let a bot trigger the alert; take a screenshot (PrintScreen) of the armed and the alerting mine for the art critic. The alert red stays by decision.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own; commit after each.

1. **State and sim**:
   - `MeleeSwingEvent::pitch` (fill it in `world_step.cpp`).
   - `AgentBody::attach_work_mm_s` (fill it in `physics_world.cpp` as in "Hum metric").
   - `putBody`/`getBody` and version 65 with its Doxygen line.
   - Run `kernel_identity_test`, then set the new hash.
   - Doc updates in `events.hpp` and `physics_world.hpp`; delete the 26-09-20-18 links there.
2. **Net**: `k_melee_swing` in `game_events.{hpp,cpp}` (enum, `toNetEvents`, decode range); check every `switch` over `NetEventKind` (the reconstructor, `sound_feed.cpp`) compiles and ignores it.
3. **Client**: `PredictedTick::melee_swings`, `GameClient::lastSnapshot()`, `RemoteProjectileReconstructor::detonations()`. No caller yet.
4. **Audio**:
   - `SoundKind::k_death/k_kill` with recipes, `isPositional`, `voiceClass`, the volumes (the mixer applies `hit_confirmed` to `k_kill`).
   - `SoundEvent::reversed` and the mixer's use of it.
   - The k_spin candidate rule; the mine tones.
   - `applySoundPoll`, with `runSoundThread` calling it.
   - Fix every exhaustive `switch` over `SoundKind` in the same commit.
5. **Feed functions and their callers, mechanically**:
   - In `sound_feed`: `attachCarveLevel`; the new `collectSoundScene` signature (delete `carveWork` and every `prev_velocity` map at the call sites in `session.cpp` and `session_feed.cpp`); `withSnapshotLoopFields`; `observeAgentPositions`; `killSoundEvents`; `meleeSwingSounds`; `LedExplosions`.
   - The new `liveNetEventSounds` and `playbackSoundEvents` signatures, with their callers passing a real `LedExplosions` and positions map (wiring of new cues follows in 6).
   - In `session_feed`: `LiveSoundGate` and `deducedBounceDatagrams` (with `recordDeducedBounces` using it).
6. **Session wiring** (`session.cpp`):
   - `killSoundEvents` in `pushAuthoritativeFeedback` and in the joiner's `k_match_event` case, with each loop's positions map observed after its sounds.
   - The joiner's own swings, detonation leads with `LedExplosions`, and `withSnapshotLoopFields`.
   - `LiveSpool` on `LiveSoundGate` (settle in `publishLiveOrSpooled`).
   - Delete the 26-07-09-02, 26-07-19-05 and 26-09-30-38 links in `session.{hpp,cpp}` and `sound_feed.hpp`.
7. **Shell**: `updateListener`'s zoom camera and the `stepShell` call, with `top_view_pose` moved earlier if needed; delete the 26-09-30-38 link in `cameras.hpp`.
8. **Close-out**:
   - The `dependency_rules.txt` comment; delete the 26-09-19-13 link in `sound_types.hpp` and the 26-10-03-08 links in `session.cpp` and `sound_player.hpp`.
   - Delete the six issue files.
   - Run the four merge-gate commands.

Steps 1-4 touch disjoint packages and could be done in any order after 1. Steps 5-8 are sequential. Parallel plans: this plan conflicts with any plan touching `app/session.cpp`, `app/sound_feed.*`, `shell/cameras.*` or `sync/serialization.*` (snapshot version). `PLAN-hud-scale-and-overlaps` touches HUD/render only and can run alongside, provided it does not edit `shell/shell.cpp`'s step 4 (if it does, merge this first).

STATUS.md (Audio, Current versions, Netcode) and PLAYTEST.md updates are the orchestrator's when the plan lands. The values to record: snapshot 65, the new kernel hash, `k_melee_swing`, and the kill/death cues.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time): `attach_work_mm_s` is integer state, written by `step()`, never read by it.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
