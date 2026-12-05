# PLAN-track-chase-pov: bullet cam and any agent's first-person view in camera tracks

Status: ready
Pair: normal
Backlog source: docs/backlog/short-videos.md:
- "first person and then "bullet cam" (camera following the disc a bit above and behind it, stopping for a good perspective on the hit)";
- "a short pov of from the heavy";
- videos 3 and 5 show the defender's view.

Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A `.track` camera script can show a replay from any agent's own eyes and can ride behind a round in flight.
The advent videos need both: the midair shot in video 2 is seen first-person and then from behind the disc, and the defender bots in videos 3 to 5 are not the recorded viewer.
Part 3 of the series (`PLAN-unbound-alphabet.md`, follow-ups).

## Scope

- In:
  - `pov @<ms> [<id>]`: with an id, the replay camera follows that agent in first person from the key on.
  - A new key `chase @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov <deg>]`: the camera rides in the frame of the newest round agent `<id>` had fired by the key's time.
  - The parser, the evaluator (`cameraTrackShot` takes the rounds and the displayed tick), the new pure `trackPovAgent`, the shell wiring, and one example track.
- Out:
  - HUD changes for a followed agent (the `pov` HUD preset shows what spectating that agent shows today);
  - a key that stops on the round's last position (the "stop" is authored as a following `pose` key with a blend);
  - per-viewer enemy knowledge in the POV (part 4, `PLAN-replay-pov-knowledge`).

## Current state

- `src/unbound/shell/camera_track.hpp` / `.cpp` (566 lines, target `//src/unbound/shell:camera_track`):
  - `TrackRig {k_pose, k_follow, k_orbit, k_look_at, k_pov}`;
  - `CameraKey` (`agent_id`, `eye_mm`, `at_mm` as (right, forward, up) for follow, ...);
  - `parseCameraTrack` grammar as in its `\detail`: today `pov @<ms>` takes no further token ("unexpected '<token>'"), and "a blend cannot start from pov";
  - `cameraTrackShot(track, recording_ns, agents, agent_frac, default_fov_deg)`: the anchor is `lerpPoint(prev_position, position, agent_frac)`, follow uses `render::bodyFramePoint(anchor, yaw, rfu)`, `k_pov` yields nothing, blends fall back to the one rig that exists, then `lookAtCameraPose(eye, target)`.
- `src/unbound/shell/shell.cpp:800-822`, after `assembleFrame`: in a replay with a track that is not released, the shot sets `camera_override`, `fly_active`, `follow_first_person = false`, look yaw and pitch, the FOV, and the speed command. `stepSpectatorCamera` runs earlier in the frame (`shell.cpp:754`). With no shot (pov, or before the first key), the normal replay camera draws.
- The normal replay camera is the spectator camera (`ui/spectator_camera.hpp`):
  - `followInstant(agent_id, FollowView)` puts it in `k_follow` on that agent at once;
  - `mode()`, `target()` and `followView()` read it back;
  - the kill-cam enters its viewer the same way (`shell/cameras.cpp` `updateWatching`, `followInstant(request.killcam_viewer, ui::FollowView::k_first)`).
  - A replay's first spectating frame follows the recorded viewer once per session (`cameras.hpp` `updateWatching` `\detail`).
- Release: user camera, view, speed or HUD-follow input sets `camera_track.released` (`shell.hpp:265-270`).
- Rounds: `SessionView::projectiles` holds them (`session/session_view.hpp:40`). `ProjectileSpawn` has `id = (owner << 32) | per-owner counter` (so a later round of one owner has a larger id), `owner`, and `spawn_timestamp` (a `TickPoint`). `ProjectileLive` has `position`, `prev_position` and `velocity` (exact mm, mm/s; `unbound/state/projectile.hpp`).
- `LocalPlayerView::world_tick` is the displayed world's tick and drives the render clock (STATUS network).
- Examples: `tools/capture/examples/demo_b.track`, `demo_b_slowmo.track`. Demo scene `tools/scene_replay/scenes/demo_a_crossfire.sh`: Alpha (id 0, chaingun S) fires at Bravo from 50 ms on; Bravo is the second scripted agent.

## Design

Module `shell` only, plus a new dep `//src/unbound/shell:camera_track -> //unbound/state:projectile` (state is below shell, as `//unbound/state:agent` already is).

### pov with an agent

- Grammar: `pov @<ms> [<id>]`. The optional token is a decimal `std::uint64_t` ("invalid agent id '<token>'" otherwise, so a blend word after pov now gives that message). Any further token gives "unexpected '<token>'". `CameraKey::pov_agent_id` (`std::optional<std::uint64_t>`) holds it.
- `trackPovAgent(track, recording_ns)`: the active key (the last with `at_ns <= recording_ns`) is a pov key with an agent → that id; otherwise nullopt.
- Shell: in the track block's conditions (replay, track, not released, playback active), the shell compares `trackPovAgent` at `displayedRecordingNs(...)` with the spectator camera before `stepSpectatorCamera` runs (step 5, after the sub-tick advance). If it gives X and the camera is not already `mode() == k_follow && target() == X && followView() == k_first`, the shell calls `followInstant(X, FollowView::k_first)`. So the first frame of the key already shows X's view. The call is not a release.
- A bare `pov` keeps today's meaning: no shot, the spectator camera as it stands. After an earlier `pov <X>` that is still X's view.

### chase

- Grammar: `chase @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov <deg>]`, the same tokens, errors and order as `follow`. `TrackRig::k_chase` is appended after `k_pov`.
- Round selection (pure):
  - key tick = `world_tick − floor((recording_ns − key.at_ns) / k_physics_tick_ns)` ticks;
  - the round is the one with the largest `spawn.id` among `projectiles` with `spawn.owner == key.agent_id` and `spawn.spawn_timestamp <= key tick`;
  - none → the rig yields nothing, like an absent agent.

  This locks onto the round fired at or before the key's time: a later shot of the same agent does not steal the camera, and once the round is gone the rig yields nothing.
- Frame:
  - anchor = `lerpPoint(prev_position, position, agent_frac)` in mm;
  - forward = the velocity's direction when its speed is at least `k_chase_min_speed_mm_s` = 1000 mm/s (engineering: below that a stuck or resting round has no direction worth riding). Otherwise forward is the direction from `prev_position` to `position` when they are at least 1 mm apart; otherwise the rig yields nothing;
  - right = normalise(forward × (0, 0, 1)), or (1, 0, 0) when that cross product is shorter than 1e-6;
  - up = right × forward (RH z-up, `render/camera3d.hpp`);
  - eye = anchor + eye.r·right + eye.f·forward + eye.u·up, and the target likewise from `at`. FOV as for the other rigs.
- Blends work as for any rig. A chase key followed by a `pose` key with `smooth 300` gives the backlog's "stopping for a good perspective on the hit".

### Shell call

`cameraTrackShot` gains `std::vector<ProjectileState> const& projectiles` and `TickPoint world_tick`. `shell.cpp` passes `*m_view.projectiles` and `m_view.local.world_tick`.

### Example

`tools/capture/examples/demo_a_chase.track`:
```
# demo_a: Bravo's own view, then riding a chaingun round of Alpha, then a still look at Bravo.
pov     @0      1
chase   @4500   0 eye 0,-800,200 at 0,4000,0 fov 70
pose    @4700 smooth 200 eye 3000,-3000,2500 at 6000,0,1000
```
The `pov` agent id (1 = Bravo) and the pose coordinates are checked against the demo's roster and map by the coder when it runs the capture (see Playtest). If Bravo's id differs, the coder fixes the example and says so in the commit message.

### Public API sketch

```cpp
/// \brief A camera key's rig: where its eye and target come from.
enum class TrackRig : std::uint8_t { k_pose, k_follow, k_orbit, k_look_at, k_pov, k_chase };

struct CameraKey {
    // ... existing fields; agent_id now also for chase
    std::optional<std::uint64_t> pov_agent_id;  ///< pov only: the agent whose first-person view
                                                ///< the replay camera takes; nullopt: bare pov
};

/// \brief Below this speed a chased round's frame comes from its last tick's move (mm/s).
inline constexpr double k_chase_min_speed_mm_s = 1000.0;

/// \brief Parses a .track file.
/// \detail <existing text>, with:
///     pov     @<ms> [<id>]
///     chase   @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov <deg>]
///   pov's optional token is an agent id ("invalid agent id '<token>'"); a token after it is
///   "unexpected '<token>'". chase follows follow's rules and messages with "chase" as <key>.
[[nodiscard]] CameraTrackParse parseCameraTrack(std::string_view text);

/// \brief The shot `track` draws at recording time `recording_ns`.
/// \detail <existing text>, plus:
///   - k_chase: key tick = world_tick - floor((recording_ns - at_ns) / k_physics_tick_ns); the
///     round is the projectile with the largest spawn.id among those with spawn.owner ==
///     agent_id and spawn.spawn_timestamp <= key tick (none: nothing). anchor =
///     lerpPoint(live.prev_position, live.position, agent_frac) in mm; forward = unit velocity
///     when |velocity| >= k_chase_min_speed_mm_s, else unit (position - prev_position) when
///     that is >= 1 mm long, else nothing; right = unit(forward x (0,0,1)), or (1,0,0) when that
///     cross product is shorter than 1e-6; up = right x forward; eye = anchor + eye_mm.x right +
///     eye_mm.y forward + eye_mm.z up, target likewise from at_mm.
/// \pre track came from parseCameraTrack; 0 <= agent_frac <= 1; default_fov_deg is finite;
///   recording_ns >= the active key's at_ns implies world_tick is the tick shown at recording_ns.
[[nodiscard]] std::optional<CameraTrackShot> cameraTrackShot(
    CameraTrack const& track, std::int64_t recording_ns, std::vector<PlayerState> const& agents,
    std::vector<ProjectileState> const& projectiles, TickPoint world_tick, double agent_frac,
    double default_fov_deg);

/// \brief The agent whose first-person view the track asks for at `recording_ns`: the
///   pov_agent_id of the last key with at_ns <= recording_ns when that key is a pov key with an
///   agent; nullopt otherwise (no key yet, a bare pov, any other rig). Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] std::optional<std::uint64_t> trackPovAgent(CameraTrack const& track,
                                                         std::int64_t recording_ns);
```

`shell.hpp`'s `stepShell` `\detail` step 5 gains one sentence: in a replay with a track that is not released and active playback, before `stepSpectatorCamera`, a `trackPovAgent` X at the displayed recording time puts the spectator camera in `followInstant(X, k_first)` unless it already follows X in first person; this is not a release.

### Blast radius

- `src/unbound/shell/camera_track.hpp`: target `//src/unbound/shell:camera_track`, `rdeps` = 19. Not a header the tree includes broadly; the signature change touches its one caller, `shell.cpp`.
- `src/unbound/shell/shell.cpp` / `shell.hpp` (`//src/unbound/shell:shell`, `rdeps` = 10): a doc sentence and the wiring.
- Files: `camera_track.hpp`, `camera_track.cpp`, `shell.cpp`, `shell.hpp`, `src/unbound/shell/BUILD.bazel` (dep), `tools/capture/examples/demo_a_chase.track`; 6 files, 1 module plus the example, about 60 coder turns.

### Derived data

None: no state, wire, snapshot, replay or kernel change. Existing `.track` files stay valid. The only behaviour change for them is the message for a blend word after `pov` ("invalid agent id" instead of "unexpected").

## Acceptance criteria

- `parseCameraTrack` accepts `pov @0 7`, `pov @0` and `chase @100 smooth 200 3 eye 0,-800,200 at 0,4000,0 fov 70`, and refuses `pov @0 x`, `pov @0 7 8` and `chase @0 3 eye 0,0,0` (missing `at`) with the documented messages (pinned by `//src/unbound/shell:camera_track_test`).
- `cameraTrackShot` on a chase key picks the documented round; a later round of the same owner, a round of another owner and a round spawned after the key tick are ignored; the round's absence gives the blend fallback (pinned by `camera_track_test`).
- `trackPovAgent` follows the active-key rule (pinned by `camera_track_test`).
- `tools/capture/examples/demo_a_chase.track` parses (a test loads every file in `tools/capture/examples/*.track` and expects no error).
- The capture in P-REP-28 runs and exits 0; the coder's commit message names the command and the frame range it checked.

## Test contract

- `parseCameraTrack`:
  - pov with and without an id, an id of `UINT64_MAX`, an id with a sign or letters, a blend word after pov, a token after the id;
  - chase with every follow form (blend kinds, fov), each missing keyword, a bad point;
  - order rules unchanged (times, blends; "a blend cannot start from pov" still holds when the previous pov key has an id).
- `cameraTrackShot` with `k_chase` (world built in the test from `ProjectileState`s):
  - Selection classes: one round; two rounds of the owner, the newer spawned before the key tick (it is chosen) and after it (the older is chosen); a round of another owner with a larger id (ignored); none (nothing).
  - Key tick boundary: a round spawned exactly at the key tick is chosen; one spawned a tick later is not.
  - Frame classes: velocity along +y (eye `0,-1000,0` lies 1000 mm behind on −y); vertical velocity (right falls back to (1,0,0)); speed one unit below `k_chase_min_speed_mm_s` with a moved round (frame from the move); not moved (nothing).
  - Blends: chase → pose blend mid-way with the round present, and with it absent (pose alone).
  - Assert relations (eye − anchor along forward equals eye.f, and so on), not literal poses.
- `trackPovAgent`: before the first key, on a pov-with-id key, on a bare pov, on a later non-pov key, exactly at a key's `at_ns`.
- Example files: all of `tools/capture/examples/*.track` parse.
- Smoke: the P-REP-28 capture through `./play --replay ... --capture ... --capture-track tools/capture/examples/demo_a_chase.track` (a GPU run, not in `bazel test`).
- Do not test: `k_chase_min_speed_mm_s`'s value, exact pose numbers from the example, the shell's frame order beyond what `trackPovAgent` and `stepShell`'s documented sentence state.

## Playtest steps

- P-REP-28 Bullet cam and agent POV. Run these, then join the frames with `python3 tools/capture/mux.py generated/capture/chase generated/capture/chase.mp4`:
  1. `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`
  2. `tools/scene_replay/scenes/demo_a_crossfire.sh`
  3. `./play --replay generated/scene_replay/demo_a_crossfire.ubreplay --capture generated/capture/chase --capture-track tools/capture/examples/demo_a_chase.track`, outside the sandbox as a lone command.

  Correct: the clip opens in Bravo's own first-person view (Alpha in front, firing); at 4.5 s the camera sits a little behind and above one chaingun round and rides it toward Bravo without jumping to the next round; at 4.7 s it glides to a still wide shot. Wrong: the first frames show Alpha's view or a third-person view, or the camera jumps from round to round. Over-corrected: the camera stays on the round after it is gone (it should glide to the pose).

## Sequencing

1. `camera_track.hpp`/`.cpp`: `k_chase`, `pov_agent_id`, `k_chase_min_speed_mm_s`, the parser forms, `trackPovAgent`, the new `cameraTrackShot` parameters and the chase rig; `BUILD.bazel` dep on `//unbound/state:projectile`; update the one call in `shell.cpp` to pass `*m_view.projectiles` and `m_view.local.world_tick` in the same commit, so the tree builds.
2. `shell.cpp`/`shell.hpp`: the pov follow before `stepSpectatorCamera`, and the doc sentence.
3. `tools/capture/examples/demo_a_chase.track`; run P-REP-28's capture and fix the example's ids or poses if the run shows them wrong.

Disjoint from `PLAN-unbound-alphabet`, `PLAN-clip-edit-cards` and `PLAN-scene-replay-route-agent`. It touches `shell.cpp`, like `PLAN-replay-pov-knowledge`, which must start after this plan merges.

## Out of scope / follow-ups

- A chase that keeps the round's last frame after it is gone (authored with a `pose` key for now).
- Choosing a round by id in a track (no use yet).
- The followed agent's HUD in a POV capture.
- Next parts: see `PLAN-unbound-alphabet.md` "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: the frame rule is a pure formula pinned by unit tests; the capture premise (a round present in a replay's `projectiles`) is checked in P-REP-28 and, for client recordings, by the video 2 plan's probe.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
