# PLAN-replay-camera-track: authored camera shots over a replay, rendered by the capture

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"). Runway part 4a of 5. It comes after the replay capture (merged); speed ramps and the live preview are follow-ups (see the end).
Concept sources: guidance/unbound - spectating.csv row "general: have tools available (hotkeys for players, places, flags ...)". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer.

## Goal

The authoring agent writes the shot as well as the scene. A text `.track` file says where the camera is over the replay's recording time: behind the hero, orbiting the clutch capture, a wide world shot, back to the hero's own view. `./play --replay FILE --capture DIR --capture-track SHOT.track` renders it, so a trailer shot needs no hand on a mouse and can be re-shot without re-recording.

## Scope

- In:
  - **`shell:camera_track`**, a new leaf library:
    - the `.track` grammar and its parser `parseCameraTrack`;
    - the pure evaluator `cameraTrackShot`: recording time, agents and sub-tick fraction in; camera pose and FOV out;
    - `displayedRecordingNs`, the recording time a replay frame shows.
  - **Shell hook:** `ShellSession::camera_track`. In a replay, a track shot replaces the drawn camera and FOV; the HUD, the follow state and the sound listener stay as they are.
  - **Capture:** a `--capture-track FILE` flag (`CaptureOptions::track_path`), `loadCaptureTrack`, and `main.cpp` wiring that sets the shell session's track.
  - **Example track:** `tools/capture/examples/demo_b.track` for the staged clutch-capture scene, exported for a parse test.
- Out:
  - **Speed keys and ramps** (time remap): follow-up plan 4b.
  - **`--camera-track` in the interactive replay player**, with a key that hands control back: follow-up plan 4c.
  - **Camera collision.** A track pose is drawn where the author put it, with no `clippedFlyMove`; a pose inside terrain is a shot error that the author sees in the capture.
  - **Moving the sound listener with the track** (see "Listener" below).
  - **Editing and titles** (`tools/clip_edit`, done).

## Current state

- **Capture path (merged).**
  - `app/main.cpp` ~632-660 parses `net.capture_args` with `parseCaptureOptions`, then `captureDirError`, `applyCaptureHud` and `create_directories`. Each error prints and returns 2, except the directory creation, which returns 1. All of this runs before the window opens.
  - `shell_session.replay_follow_third = capture_mode && capture_options->third_person` is at ~1156.
  - Every frame `capture_run->beginFrame` returns `CaptureFrame{index, now_ns, epoch_now_ns, sub_tick}`. Main sets `frame.sub_tick_override = capture_frame->sub_tick` (~1437).
- **Capture options.**
  - `app/replay_capture.hpp`: `CaptureOptions{dir, fps, width, height, from_ns, to_ns, speed_percent, hud_set, third_person}`.
  - `replay_capture.cpp`: `isCaptureFlag` lists eight flags (~97-101), and `applyCaptureFlag` validates each value (~50-93).
  - `NetConfig::capture_args` (`app/cli_args.hpp` ~54) already collects every `--capture-*` flag with its value, so a new flag needs no `cli_args` change.
- **Displayed recording time.** `session/replay_capture_feed.hpp` `showAt` publishes every grid point up to G(q), where q = recording_ns + tick. It returns frac = clamp((q − last) / tick, 0, 1), with `last` the published point; the view's `replay_playback.position_ns == last`.
  - Each agent's `prev_position` is its position at the previous grid point, `last − tick`.
  - The renderer draws an agent at `lerpPoint(prev_position, position, agent_frac)` (`shell/frame_scene.hpp` ~131; `shell/follow_camera_pose.hpp` ~17).
  - So the frame shows recording time last − tick + frac·tick, which is exactly `recording_ns` while frac is unclamped.
  - Interactive replays publish at off-grid wall-clock positions, so there the same formula is an approximation.
- **Shell frame** (`shell/shell.cpp`, `Frame::assemble`, ~666-750):
  - `sub_tick_frac` takes the override at ~678-682;
  - `stepSpectatorCamera` runs (~710);
  - `context.fov_target_deg = m_out.controls.fov_target_deg` (~731);
  - `m_out.frame = assembleFrame(...)` (~749).

  The members are `m_session` (`ShellSession const&`), `m_view` (`SessionView`, with `replay_playback` of type `PlaybackView`, `render/view_state.hpp` ~66) and `m_view.others` (all replay agents, which a replay publishes as non-ego `others`).
- **Assembled scene** (`shell/frame_assembly.cpp` ~346-376):
  - `scene.fov_target_deg`;
  - `scene.fov_transition_ms` = `config.fov_transition_ms`;
  - `scene.follow_active`, `scene.follow_first_person`;
  - from the spectator frame: `look_heading_yaw`, `look_view_pitch`, `camera_override`, `fly_active`.
- **Renderer** (`render/renderer3d_impl.cpp`):
  - the camera is `camera_override` when set, ahead of any follow camera (~591-596);
  - a body is skipped as "inside the follow camera" only while `follow_active && follow_first_person` (~1099-1102);
  - `crosshair_hud` needs `follow_first_person` when not `aim_hud`, and `aim_hud` needs `!fly_active` (~708-712);
  - `gameplay_hud` = playing and (ego body or `follow_active`), which gates `announce`, the bars and the weapons;
  - the FOV glides toward `fov_target_deg` over `fov_transition_ms` (`advanceFovTransition`, ~571).
- **Listener.** `shell/cameras.cpp` `updateListener` (~510-547) listens through the followed agent, or at the spectator camera's last pose. It reads `state.spectate`, not the drawn scene camera.
- **Helpers this plan uses:**
  - `render::bodyFramePoint` and `render::lookAtCameraPose` (`render/look_at.hpp`, target `//src/unbound/render:api`);
  - `lerpPoint` (`unbound/common/interp.hpp`, `//unbound/common:interp`);
  - `yawFromQuantum` (`unbound/common/angle.hpp`, `//unbound/common:angle`);
  - `suitCapsule(suit).heightMm()` (`unbound/kinematics/suit.hpp`, `//unbound/kinematics:suit`);
  - `render::k_fov_hard_min_deg = 20` and `k_fov_hard_max_deg = 120` (`render/fov.hpp`);
  - `PlayerState::live.body.{position, prev_position}`, `spawn.{agent_id, suit_type}` and `live.look.view_yaw` (`unbound/state/agent.hpp`, `//unbound/state:agent`).
- **Scene ids.** Scene-replay agents get `spawn.agent_id` = their index (`tools/scene_viewer/scene_runner.cpp` ~186). In `tools/scene_replay/scenes/demo_b_clutch_capture.sh`:
  - Alpha (id 0, light) spawns with feet at (-180553, -463373, 96036) mm, facing +x, and walks 3 m to the stand;
  - Bravo (id 1) stands at (6000, 0);
  - the recording runs from 0 to 4000 ms.
- **Issue 26-11-30-05.** `applyCaptureHud` reads a directory as an empty file. The track loader must not repeat that.

## Design

### Track grammar (`shell/camera_track.hpp`)

- **Lines.** The file is one key per line.
  - A `#` starts a comment that runs to the end of the line.
  - A trailing `\r` is dropped.
  - Tokens are separated by spaces or tabs.
  - Blank and comment-only lines are skipped.
- **Times.** They are absolute recording-time milliseconds, on the same clock as `--capture-from`. Each is written `@<ms>`, a decimal integer ≥ 0 and a multiple of 10. Keys appear in strictly increasing time order.

```
pose    @<ms> [<blend>] eye <x,y,z> at <x,y,z>                                   [fov <deg>]
follow  @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u>                              [fov <deg>]
orbit   @<ms> [<blend>] <id> radius <mm> height <mm> rate <deg/s> [phase <deg>]  [fov <deg>]
look_at @<ms> [<blend>] <id> eye <x,y,z>                                         [fov <deg>]
pov     @<ms>
<blend> := cut | linear <ms> | smooth <ms>      (default cut)
```

- **Fields:**
  - points are three comma-separated finite decimals in mm (the scene grammar's `--camera-at` form);
  - `<id>` is a replay agent id (`spawn.agent_id`);
  - `radius` is finite and > 0; `height`, `rate` and `phase` are finite;
  - `fov` is finite, within [k_fov_hard_min_deg, k_fov_hard_max_deg];
  - a blend duration is a decimal integer > 0 and a multiple of 10.
- **Blend.** A key's blend starts at its own time. Over [T, T + d] the shot moves from the previous key's rig to this key's.
  - The next key may not start before T + d.
  - A key directly after a `pov` key must be `cut`.
- **Rigs.** Each yields an eye point, a target point and an optional FOV at time t, with these quantities:
  - anchor = the agent's `lerpPoint(prev_position, position, frac)` in mm;
  - yaw = `yawFromQuantum(live.look.view_yaw)`, not interpolated, like the drawn body;
  - centre = anchor + (0, 0, `suitCapsule(suit).heightMm()` / 2).

  | Rig | Eye | Target |
  |---|---|---|
  | `pose` | `eye` | `at` (world mm) |
  | `follow` | `bodyFramePoint(anchor, yaw, eye)` | `bodyFramePoint(anchor, yaw, at)` |
  | `orbit` | centre + (r cos θ, r sin θ, height), with θ = (phase + rate · (t − T) / 1e9 ns) in degrees in world axes (0 along +x, +90 along +y) | centre |
  | `look_at` | `eye` (world) | centre |
  | `pov` | none: the frame keeps the spectator camera's own view | |

  A rig whose agent is not in `agents` yields nothing.
- **Shot at t.**
  1. Find the last key with T ≤ t; no such key means no shot.
  2. A `pov` key gives no shot.
  3. Otherwise cur is this key's rig. If the key blends and t < T + d, prev is the previous key's rig, u = (t − T) / d, and w = u (linear) or u²(3 − 2u) (smooth). Eye, target and FOV are lerped from prev to cur by w.
  4. A missing side gives the other side; both missing give no shot.
  5. The FOV of a key without `fov` is the caller's `default_fov_deg`.
  6. The pose is `lookAtCameraPose(eye, target)`; nullopt there (eye and target within 1 mm) gives no shot.

### Shell hook (`shell/frame_inputs.hpp`, `shell/shell.cpp`, `shell/shell.hpp` doc)

- **Field.** `ShellSession` gains `std::shared_ptr<CameraTrack const> camera_track;`. `frame_inputs.hpp` forward-declares `struct CameraTrack;` in `unbound::shell` and includes `<memory>`, so `:frame_inputs` gains no dependency.
- **Applying the shot.** In `Frame::assemble`, right after `m_out.frame = assembleFrame(...)`, the shot is applied when all three hold:
  - `m_session.replay_mode`;
  - `m_session.camera_track`;
  - `m_view.replay_playback.active`.

  It is computed as `cameraTrackShot(*m_session.camera_track, displayedRecordingNs(m_view.replay_playback, sub_tick_frac), *m_view.others, sub_tick_frac, m_out.controls.fov_target_deg)`. When there is a shot, `m_out.frame.scene` gets:
  - `camera_override = pose`;
  - `fly_active = true`;
  - `follow_first_person = false`, so the followed body draws and the first-person crosshair hides;
  - `look_heading_yaw = pose.yaw_rad`, `look_view_pitch = pose.pitch_rad`;
  - `fov_target_deg = fov`;
  - `fov_transition_ms = 0`, so a FOV key is exact on its frame, not glided.

  With no shot, nothing changes.
- **Unchanged:** `follow_active`, the spectator camera, `state.spectate` and the listener. So the HUD keeps the followed viewer's bars and banners (`gameplay_hud`), and the follow announcement and the `video` preset's `announce` keep working.
- **Listener (planner decision).** Sound stays heard through the followed viewer, the hero, during every track shot. A trailer keeps one sound perspective across cuts, and moving the listener would change `cameras.cpp` and the capture's listener path. That is listed as a follow-up.

### Capture (`app/replay_capture.hpp/.cpp`, `app/main.cpp`)

- **Flag.** `--capture-track FILE` is the ninth capture flag: its value must be non-empty, and it fills `CaptureOptions::track_path` (empty by default, meaning no track).
- **Loader.** `loadCaptureTrack(path)`:
  - a path that is not a regular file, or that cannot be read, gives `--capture-track: cannot read <path>`;
  - a parse error gives `--capture-track: <path>:<line>: <message>`, or `--capture-track: <path>: <message>` when the parse's line is 0;
  - otherwise the result holds the track.
- **`main.cpp`.** After `applyCaptureHud` and before `create_directories`, when `!track_path.empty()`, main calls `loadCaptureTrack`. An error prints and returns 2. Next to the `replay_follow_third` line (~1156) main sets `shell_session.camera_track = loaded track` (null without a track).

### Example (`tools/capture/examples/demo_b.track`)

```
# demo_b clutch capture: behind Alpha through the capture, orbit at the stand, a wide shot, Alpha's own view.
follow  @0                 0 eye 0,-3500,1800 at 0,3000,1000
orbit   @1000 smooth 500   0 radius 4000 height 1000 rate 45 phase 180
look_at @2500              0 eye -184553,-469373,102036 fov 70
pov     @3500
```

`tools/capture/BUILD.bazel` gains `exports_files(["examples/demo_b.track"])`.

### Public API sketch

`src/unbound/shell/camera_track.hpp`, target `//src/unbound/shell:camera_track`. Deps:
- `//src/unbound/render:api` (camera_pose, look_at, view_state);
- `//src/unbound/render:fov`;
- `//unbound/state:agent`;
- `//unbound/common:interp`;
- `//unbound/common:angle`;
- `//unbound/kinematics:suit`;
- `//unbound/common:types` (`Vec3d`);
- `//unbound/common:units`, if the mm conversion needs a direct include.

```cpp
namespace unbound::shell {

/// \brief A camera key's rig: where its eye and target come from.
enum class TrackRig : std::uint8_t { k_pose, k_follow, k_orbit, k_look_at, k_pov };
/// \brief How a key is reached from the previous key's rig.
enum class TrackBlend : std::uint8_t { k_cut, k_linear, k_smooth };

/// \brief One line of a .track file.
struct CameraKey {
    std::int64_t at_ns = 0;          ///< @<ms> in recording ns
    TrackRig rig = TrackRig::k_pose;
    TrackBlend blend = TrackBlend::k_cut;
    std::int64_t blend_ns = 0;       ///< 0 for k_cut
    std::uint64_t agent_id = 0;      ///< follow, orbit, look_at
    Vec3d eye_mm{};                  ///< pose, look_at: world mm; follow: (right, forward, up) mm
    Vec3d at_mm{};                   ///< pose: world mm; follow: (right, forward, up) mm
    double radius_mm = 0.0;          ///< orbit
    double height_mm = 0.0;          ///< orbit
    double rate_deg_s = 0.0;         ///< orbit
    double phase_deg = 0.0;          ///< orbit (default 0)
    std::optional<double> fov_deg;   ///< nullopt: the caller's default FOV
    int line = 0;                    ///< 1-based source line
};

/// \brief A parsed .track file: camera keys in strictly increasing at_ns, at least one.
struct CameraTrack {
    std::vector<CameraKey> keys;
};

/// \brief parseCameraTrack's result: a track exactly when error is empty.
struct CameraTrackParse {
    std::optional<CameraTrack> track;
    int line = 0;        ///< the 1-based line of the error; 0 for an error of the whole file
    std::string error;   ///< the message without a line prefix
};

/// \brief Parses a .track file.
/// \detail Lines: everything from '#' to the end of a line is a comment; a trailing '\r' is
///   dropped; tokens are separated by spaces and tabs; empty lines are skipped. Key lines:
///     pose    @<ms> [<blend>] eye <x,y,z> at <x,y,z> [fov <deg>]
///     follow  @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov <deg>]
///     orbit   @<ms> [<blend>] <id> radius <mm> height <mm> rate <deg/s> [phase <deg>] [fov <deg>]
///     look_at @<ms> [<blend>] <id> eye <x,y,z> [fov <deg>]
///     pov     @<ms>
///     <blend> := cut | linear <ms> | smooth <ms>   (absent: cut)
///   Value rules: <ms> after '@' and a blend duration are decimal integers (std::from_chars over
///   the whole token, no sign) that are multiples of 10, the time >= 0 and the duration > 0; a
///   point is three comma-separated finite doubles (from_chars over each whole part); <id> a
///   decimal std::uint64_t; radius finite and > 0; height, rate, phase finite; fov finite in
///   [render::k_fov_hard_min_deg, render::k_fov_hard_max_deg]. Times convert to ns by * 1'000'000.
///   The first failure, reading lines top to bottom and tokens left to right, is the error, with
///   `line` its line:
///   - "unknown key '<word>'" for a first token that is no key name;
///   - "<key> needs @<ms>" when the second token is missing or does not start with '@';
///     "invalid time '<token>'" for a bad time;
///   - "<blend> needs a duration"; "invalid <blend> duration '<token>'";
///   - "<key> needs an agent id"; "invalid agent id '<token>'";
///   - "<key> needs '<word>'" for a missing required keyword (eye, at, radius, height, rate) or
///     its missing value; "invalid point '<token>'"; "invalid <word> '<token>'" for radius,
///     height, rate, phase, fov;
///   - "unexpected '<token>'" for a token the line's form does not allow at that place (a blend
///     or fov on pov included);
///   - "time <ms> is not after the previous key's <ms>";
///   - "key at <ms> starts before the blend of line <n> ends at <ms>" (the previous key's
///     at + blend > this key's at; equal is allowed);
///   - "a blend cannot start from pov" for a linear or smooth key right after a pov key.
///   A file with no key line gives line 0, "the track has no camera key".
[[nodiscard]] CameraTrackParse parseCameraTrack(std::string_view text);

/// \brief What a track draws on one frame.
struct CameraTrackShot {
    CameraPose pose;
    double fov_deg = 90.0;
};

/// \brief The shot `track` draws at recording time `recording_ns`.
/// \detail For an agent of `agents` (found by spawn.agent_id): anchor = lerpPoint(
///   live.body.prev_position, live.body.position, agent_frac) in mm, yaw =
///   yawFromQuantum(live.look.view_yaw), centre = anchor + (0, 0, suitCapsule(spawn.suit_type)
///   .heightMm() / 2 in mm). A key's rig at t yields (eye, target, fov = key.fov_deg or
///   default_fov_deg), or nothing when its agent is absent or the rig is k_pov:
///   - k_pose: (eye_mm, at_mm);
///   - k_follow: (bodyFramePoint(anchor, yaw, eye_mm), bodyFramePoint(anchor, yaw, at_mm));
///   - k_orbit: theta = (phase_deg + rate_deg_s * (t - at_ns) / 1e9) in degrees;
///     eye = centre + (radius cos theta, radius sin theta, height_mm), target = centre;
///   - k_look_at: (eye_mm, centre).
///   The shot: k = the last key with at_ns <= recording_ns (none: nullopt). Key k of rig k_pov:
///   nullopt. cur = key k's rig; when key k's blend is linear or smooth, k > 0 and recording_ns <
///   at_ns + blend_ns: prev = key k-1's rig, u = (recording_ns - at_ns) / blend_ns, w = u
///   (linear) or u*u*(3 - 2u) (smooth), and eye, target and fov are prev + (cur - prev) * w; when
///   only one of prev and cur exists it is used alone; when neither, nullopt. Then pose =
///   lookAtCameraPose(eye, target) (nullopt from it: nullopt). Pure.
/// \pre track came from parseCameraTrack; 0 <= agent_frac <= 1; default_fov_deg is finite.
[[nodiscard]] std::optional<CameraTrackShot> cameraTrackShot(CameraTrack const& track,
                                                             std::int64_t recording_ns,
                                                             std::vector<PlayerState> const& agents,
                                                             double agent_frac,
                                                             double default_fov_deg);

/// \brief The recording time a replay frame shows: playback.position_ns - k_physics_tick_ns +
///   llround(sub_tick_frac * k_physics_tick_ns). Exact for a capture frame (its views come from
///   ReplayCaptureFeed::showAt); an approximation for interactive playback.
/// \pre 0 <= sub_tick_frac <= 1.
[[nodiscard]] std::int64_t displayedRecordingNs(PlaybackView const& playback,
                                                double sub_tick_frac);

}  // namespace unbound::shell
```

`shell/frame_inputs.hpp`:

```cpp
struct CameraTrack;  // shell/camera_track.hpp
// in ShellSession:
    /// In a replay, the authored camera track whose shot (cameraTrackShot at displayedRecordingNs)
    /// replaces the drawn camera and FOV; the follow state, HUD and listener are unchanged. Null:
    /// no track.
    std::shared_ptr<CameraTrack const> camera_track;
```

`shell/shell.hpp` `stepShell` doc, step 5, gains this sentence after assembleFrame: "then, in a replay with `session.camera_track` set, a track shot (`cameraTrackShot` at `displayedRecordingNs(view.replay_playback, sub_tick_frac)`, default FOV the controls' `fov_target_deg`) sets the scene's `camera_override`, `fly_active = true`, `follow_first_person = false`, look yaw and pitch from the pose, `fov_target_deg` and `fov_transition_ms = 0`".

`app/replay_capture.hpp`:

```cpp
// CaptureOptions gains:
    std::string track_path;         ///< --capture-track FILE; empty: no track

// parseCaptureOptions' flag list gains --capture-track, valid when non-empty (doc updated: nine
// flags).

/// \brief loadCaptureTrack's result: a track exactly when error is empty.
struct CaptureTrackLoad {
    std::shared_ptr<shell::CameraTrack const> track;
    std::string error;
};

/// \brief Reads and parses the .track file at `path`.
/// \detail "--capture-track: cannot read <path>" when `path` is not a regular file
///   (std::filesystem::is_regular_file false: missing, a directory, ...) or reading fails;
///   "--capture-track: <path>:<line>: <message>" for a parse error of a line and
///   "--capture-track: <path>: <message>" for one of line 0 (parseCameraTrack's message).
/// \pre path is non-empty.
[[nodiscard]] CaptureTrackLoad loadCaptureTrack(std::string const& path);
```

`//src/unbound/app:replay_capture` gains the dep `//src/unbound/shell:camera_track`.

### Blast radius

| Header / file | Target | Dependents |
|---|---|---|
| `shell/frame_inputs.hpp` (one field, forward declaration) | `//src/unbound/shell:frame_inputs` | 28 |
| `shell/shell.hpp` (doc only) | `//src/unbound/shell:shell` | 9 |
| `app/replay_capture.hpp` | `//src/unbound/app:replay_capture` | 11 |
| `shell/camera_track.hpp` (new) | `//src/unbound/shell:camera_track` | 0 |
| `app/main.cpp` | the binary | 1 |

- **Files:** 12. Edited: `frame_inputs.hpp`, `shell.hpp`, `shell.cpp`, `src/unbound/shell/BUILD.bazel`, `replay_capture.hpp`, `replay_capture.cpp`, `src/unbound/app/BUILD.bazel`, `main.cpp`, `tools/capture/BUILD.bazel`. New: `camera_track.hpp`, `camera_track.cpp`, `tools/capture/examples/demo_b.track`.
- **Modules:** shell and app.
- **Coder turns:** about 70-100.
- **First step:** the shared-header edit is step 1 on its own.

### Derived data

None. There is no wire, snapshot, map, config-schema or hold change, and `//configs:default_cfgs` is unchanged. No relation test reads these values. `docs/status/network.md` gains the track (orchestrator).

## Acceptance criteria

1. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.
2. `parseCameraTrack` accepts every key form of its Doxygen and returns each field as written. Every listed error message comes with its line.
3. `parseCameraTrack` accepts `tools/capture/examples/demo_b.track`, giving four keys: follow, orbit (smooth, 500 ms), look_at with fov 70, and pov.
4. `cameraTrackShot` follows its Doxygen for each rig, for the cut, linear and smooth blends, for absent agents and pov, and for the default FOV (test contract below).
5. `displayedRecordingNs` equals `position_ns − tick + llround(frac · tick)` at frac 0, 0.5 and 1.
6. Through `stepShell`, with a replay session whose `camera_track` gives a shot:
   - the scene has `camera_override` equal to the shot's pose, `fly_active`, `!follow_first_person`, `fov_target_deg` equal to the shot's FOV and `fov_transition_ms == 0`;
   - `follow_active` and the listener are those of the same frame without a track.

   With a null track, or at a time with no shot, the scene equals the trackless frame's.
7. `parseCaptureOptions` accepts `--capture-track PATH` into `track_path` and rejects an empty value with `invalid --capture-track ''`. `loadCaptureTrack` returns each documented message for a missing file, a directory and a parse error (with and without a line), and a track otherwise.
8. `main.cpp` loads the track after `applyCaptureHud` and before `create_directories`, exits 2 on a load error and sets `shell_session.camera_track`. The reviewer reads this; it is not automated, because main is a GPU binary.
9. P-REP-23 passes.

## Test contract

- **`parseCameraTrack`.**
  - Valid classes: each of the five key forms; with and without `fov`; each blend (`cut` written and absent; `linear` and `smooth` with a duration); `phase` absent (0) and present; comments, blank lines, tabs, CRLF; negative coordinates in points; `line` numbers counting skipped lines.
  - Boundaries:
    - time `@0` is accepted; `@5`, `@-10`, `@` and `@1e3` are rejected;
    - blend duration 10 is accepted; 0 and 15 are rejected;
    - fov 20 and 120 are accepted; 19.99 and 120.01 are rejected;
    - radius 0.01 is accepted; 0 and -1 are rejected;
    - a point with two or four parts, or with `nan`/`inf`, is rejected;
    - a blend ending exactly at the next key's time is accepted, and 10 ms later is rejected;
    - equal key times are rejected.
  - Errors: one case per message of the Doxygen, asserting `line` and `error`. An empty file and a comment-only file give line 0.
- **`cameraTrackShot`.** Agents are built with `prev_position` ≠ `position`. Assert relations, not literals:
  - before the first key: nullopt;
  - `pose`: the pose equals `lookAtCameraPose(eye, at)`;
  - `follow`: the eye equals `bodyFramePoint(anchor, yaw, eye)` at frac 0, 0.5 and 1 (the anchor moves with frac) and at view yaws 0 and π/2;
  - `orbit`: the eye's horizontal distance from the centre equals the radius; its height above the centre equals `height`; its angle advances by `rate · Δt` between two times; `phase` rotates the start; the target is the centre (anchor + half the suit's capsule height);
  - `look_at`: the pose looks from `eye` at the centre;
  - blends:
    - at u = 0 the shot is prev's, and from t = T + d on it is cur's;
    - linear at u = 0.5 gives the midpoint eye;
    - smooth at u = 0.5 equals linear there, and at u = 0.25 the weight is 0.15625;
    - a cut switches at T exactly (T − 1 ns is the previous key's);
  - the FOV is the key's, or the default when unset, and blends by the same weight;
  - absent agents: an absent cur agent during a blend gives prev's shot; an absent agent with no blend gives nullopt;
  - `pov` gives nullopt; eye and target under 1 mm apart give nullopt.
- **`displayedRecordingNs`:** criterion 5.
- **Shell hook:** criterion 6, through `stepShell`, with the replay-session fixtures `shell_test.cc` already uses for `replay_follow_third` and `sub_tick_override`.
- **`parseCaptureOptions` / `loadCaptureTrack`:** criterion 7, with temp files. The tester adds `//tools/capture:examples/demo_b.track` as data for criterion 3.
- **Smoke:** a test reads the example file through `loadCaptureTrack` and evaluates `cameraTrackShot` at 500, 1250, 3000 and 3600 ms over an agent 0 standing at Alpha's spawn:
  - 500 ms gives a shot behind the agent (the eye's forward offset is negative in the agent's frame);
  - 1250 ms gives a shot between the follow and orbit eyes;
  - 3000 ms gives a shot looking at the centre with fov 70;
  - 3600 ms gives nullopt (pov).
- **Must not be tested:** the example's exact coordinates beyond what the relations need, the render output, or `main.cpp`.

## Playtest steps

P-REP-23. Run it outside the sandbox (GPU):

```sh
bazel build //src/unbound/app:main //tools/scene_replay:scene_replay
tools/scene_replay/scenes/demo_b_clutch_capture.sh
```

1. Run:

   ```sh
   ./play --replay generated/scene_replay/demo_b_clutch_capture.ubreplay --capture generated/capture/demo_b_track --capture-track tools/capture/examples/demo_b.track
   python3 tools/capture/mux.py generated/capture/demo_b_track generated/capture/demo_b_track.mp4
   ```

   - Correct:
     - the terminal ends with `capture: 241 frames at 60 fps (4016 ms of video) ...`;
     - 0-1 s: a chase view from behind and above Alpha as Alpha walks in and captures, with the score turning 5:4 and the banner showing within the first half second;
     - 1-1.5 s: a smooth swing out into an orbit;
     - 1.5-2.5 s: the orbit circles Alpha at the stand;
     - at 2.5 s: a hard cut to a high wide shot looking down at Alpha with a narrower FOV;
     - at 3.5 s: a hard cut to Alpha's first-person view;
     - the score and kill feed show throughout, and the sound does not jump at the cuts.
   - Wrong:
     - the first-person view from frame 0 (the track is ignored);
     - Alpha's body missing during the chase and orbit shots;
     - a FOV that glides into the wide shot instead of cutting;
     - a pop at 1.0 s instead of a smooth swing;
     - a camera inside terrain in the wide shot (fix the example's eye and note it in the result).
2. Add `--capture-track generated/capture/nope.track` to step 1's command, with a new directory.
   - Correct: it exits at once with `--capture-track: cannot read generated/capture/nope.track`, and no window or directory is created.

## Sequencing

1. `shell/frame_inputs.hpp`: the forward declaration, `<memory>` and `ShellSession::camera_track` with its Doxygen. With the default (null), the tree is green.
2. `shell/camera_track.hpp` and `camera_track.cpp`, plus the `:camera_track` target in `src/unbound/shell/BUILD.bazel`.
3. `shell/shell.cpp` (apply the shot after `assembleFrame`), the `stepShell` doc sentence in `shell/shell.hpp`, and `:camera_track` in `:shell`'s deps.
4. `app/replay_capture.hpp` and `replay_capture.cpp` (`track_path`, the ninth flag, `loadCaptureTrack`), plus the `:replay_capture` dep.
5. `app/main.cpp` (load and set), `tools/capture/examples/demo_b.track`, and the `exports_files` line in `tools/capture/BUILD.bazel`.

Steps 1-3 touch only shell, and steps 4-5 only app and tools. No other plan in `docs/plans/` names these files.

## Open questions

None.

## Out of scope / follow-ups

- **Plan 4b, speed ramps.**
  - **Grammar:** `speed <percent> @<ms> [ramp <ms>]` lines in the same `.track` file, with a smoothstep ramp in recording time. Percent is 5..400 in steps of 5, the `--capture-speed` rule.
  - **Remap:** a pure `replay:time_remap`, with video time = ∫ 100 / s(t) dt. Constant segments use the exact integer formulas (a one-key remap equals `captureRecordingNs`); ramps use a 1 ms integration table; it maps both ways.
  - **Feed:** `ReplayCaptureFeed` takes the remap: a stamp for t is the remap's video time of t, and each publish sets the clock speed to `snappedPlaybackPercent(round(s(g)))`, so the pitch follows the ramp in 5 % steps.
  - **Capture:** `CaptureRun` and `captureFrameCount` use the remap instead of `speed_percent`.
  - **Size:** about 10 files in replay, session and app.
- **Plan 4c, live preview.** `./play --replay FILE --camera-track SHOT.track` sets the same `ShellSession::camera_track`, so the hook needs no change. It adds:
  - a camera key (to be bound in `docs/KEYS.md`) that drops the track and hands control back to the spectator camera;
  - speed keys snapped to `PlaybackClock`'s 5 % steps through `setSpeed`, as a preview.
- **Listener on the track camera.** Optionally hear a shot from its camera instead of the followed viewer. This needs `updateListener` to see the track shot, and the capture's listener path to follow.
- **`announce` banners without a follow.** Free-fly shots are already covered, because the viewer stays followed under a track.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - fov bounds from `render/fov.hpp`;
  - the 10 ms time grid from the draft and the scene-script rule;
  - smoothstep weight 0.15625 = 0.25² · (3 − 0.5);
  - 241 frames: P-REP-22's span is unchanged by a track.
- [x] Every "Current state" claim is cited from code read for this plan: main.cpp, shell.cpp, frame_assembly.cpp, renderer3d_impl.cpp, cameras.cpp, look_at.hpp, follow_camera_pose.hpp, replay_capture_feed.hpp and replay_capture.cpp at `3735a1a`.
- [x] No geometric premise needs a probe. Shot geometry is author data in the track, and the example's look is P-REP-23's to judge. The displayed-time formula follows from `showAt`'s documented fraction and per-grid publishing. Derived data: none.
- [x] P-REP-23 is the next free ID (PLAYTEST ends at P-REP-22); issue 26-11-30-05 exists; track times are multiples of 10 ms; no "with tests" in coder steps.
- [x] New edges: shell → render:api, render:fov, kinematics, state and common, all allowed in `scripts/dependency_rules.txt`; app → shell is allowed (`app -> *`). No cycle: `camera_track` depends on no shell target.
- [x] Blast radius filled in; the shared-header edit is step 1 on its own; 12 files in 2 modules.
- [x] Simulation untouched (render-side camera only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
