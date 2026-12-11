# PLAN-advent-07-trail: path lines drawn over a fixed overhead capture

Status: ready
Pair: normal
Backlog source: the developer's video 07 brief, recorded in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 07: skiing", scenes 1 and 3, rule "Path lines"; piece L-07-trail)
Concept sources: none (video tooling; no game rule changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 07 shows ski paths as lines: scene 1 draws the omni run's curve from above, and scene 3 draws the omni, carve and boost runs side by side in their faction colours. The game draws no trails, so the lines are drawn after capture. A C++ tool projects the scene trace's feet positions through the overhead track's camera exactly as the renderer does. A Python tool then draws each path, growing frame by frame, over the captured mp4.

## Scope

- In:
  - `tools/path_project/`: a C++ library and binary. `path_project` reads a scene trace and a one-pose track and prints every agent's feet per tick as pixels of a W × H capture.
  - `tools/capture/advent/path_overlay.py`: reads a capture mp4 and `path_project`'s output, and writes the capture with one growing polyline per chosen agent, in a given colour.
  - `tools/capture/advent/PATHS.md`: the command lines and the point format.
  - `scripts/dependency_rules.txt`: the new package's edges.
  - `tools/path_project/examples/roof_top.track.ubd`, the track of the playtest step.
- Out:
  - moving cameras: a path shot's track is one `pose` key, so every point projects the same in every frame;
  - speed keys in path shots: the frame-to-time rule below assumes 100 %;
  - fading or shortening the tail of a line;
  - markers or labels;
  - the game drawing trails;
  - the video 07 shots themselves (piece L-07-valley);
  - `docs/MAP.md` lines (the orchestrator's).

## Current state

- **Scene trace** (`tools/scene_viewer/scene_runner.cpp` `appendTrace`, written by `scene_replay --trace`):
  - Per scene tick: one line `tick <world tick ns>`, then one line per agent, `agent <id> <team> <x> <y> <z> <vx> …`, with x y z the feet in mm. Then `projectile`, `event` and `flag` lines may follow.
  - `tools/scene_replay/scene_replay_run.hpp`: the trace holds "appendTrace lines of every scene tick, tick 0 first". The recording's records run "from recording time 0 (the world after scene tick 0) to lastSceneTick × k_physics_tick_ns". So trace block k is recording time k × 10 ms. The `tick` value itself is the host's world tick (pre-roll included), so it is not the recording time.
- **Camera track** (`src/unbound/shell/camera_track.hpp`, target `//src/unbound/shell:camera_track`):
  - `parseCameraTrack(text)` returns a `CameraTrackParse` holding a `CameraTrack` (`keys`, `speed_keys`) or a line and message.
  - A `pose @<ms> eye <x,y,z> at <x,y,z> [fov <deg>]` key's shot is `render::lookAtCameraPose(eye_mm, at_mm)` with `fov_deg` (`cameraTrackShot`).
  - In a replay the shell applies it as `camera_override` with `fov_target_deg = shot->fov_deg` and `fov_transition_ms = 0.0` (`src/unbound/shell/shell.cpp` lines 818–839), so the track's FOV holds from the first frame.
- **Projection** (`src/unbound/render/`):
  - `look_at.hpp` (target `:api`) `lookAtCameraPose`: yaw = atan2(dy, dx), pitch = atan2(dz, hypot(dx, dy)), clamped to ±`k_camera_pitch_limit_rad` (1.5533 rad, about 89.0°). Straight down (dx = dy = 0) gives yaw 0 and pitch −1.5533. So a "straight-down" path camera looks along +x tilted 1° from vertical: +x is the top of the frame, and screen right is −y (`camera3d.hpp`: right = (sin yaw, −cos yaw, 0)).
  - `renderer3d_impl.cpp` lines 573–588: every perspective camera, the override included, gets `vertical_fov = render::verticalFovRad(fov_deg, m_width / m_height)`. `fov.hpp` (target `:fov`): `2 * atan(tan(h / 2) / aspect)`, so a track's `fov` is the horizontal angle.
  - `camera3d.hpp` (target `:camera3d`, standard library only) `worldToScreen(camera, w, h, point)` returns a `ScreenPoint` with pixel x and y (top-left origin, y down) and `behind`.
- **Capture timing** (`src/unbound/app/replay_capture.hpp`):
  - `captureRecordingNs(options, frame) = from_ns + floor(captureVideoNs(frame, fps) * speed_percent / 100)`, where `captureVideoNs(frame, fps) = floor(frame * 1e9 / fps)`.
  - A capture dir holds `frame_NNNNNN.png` and `audio.wav`, which `tools/capture/mux.py DIR OUT.mp4` muxes at 60 fps.
  - Captures in `tools/capture/advent/06/scene_lib.sh` use `--capture-size 1536x1080` for the split view's video area.
- **Colours:** scene scripts pass faction colours as hex (`--body-color 55CDEB`, `06/rest.sh`). `path_overlay` takes hex too; the scene plan picks the values.
- **Dependency rules:** `scripts/dependency_rules.txt` lists one edge per line (`tools/<pkg> -> <pkg>` or `-> render:<target>`), checked by `scripts/dependency-graph.sh --check`.

## Design

### Files

- `tools/path_project/BUILD.bazel`, `path_project.hpp`, `path_project.cpp`, `path_project_main.cpp` (namespace `unbound::path_project`):
  - `cc_library` `path_project_lib`: deps `//src/unbound/shell:camera_track`, `//src/unbound/render:api`, `//src/unbound/render:fov`, `//src/unbound/render:camera3d`, `//unbound/common:types`;
  - `cc_binary` `path_project`.
  Copy the `load` line and the target layout from `tools/route_replay/BUILD.bazel`.
- `scripts/dependency_rules.txt`: a comment line and `tools/path_project -> shell`, `-> render:api`, `-> render:fov`, `-> render:camera3d`, placed after the `tools/route_replay` block. `common` is already covered by `* -> common`. `tools/scene_viewer` and `tools/bench` already depend on `shell`, which `scripts/check_structural_deps.sh` assertion 14 keeps free of SDL and ImGui.
- `tools/capture/advent/path_overlay.py`; `tools/capture/advent/BUILD.bazel` gains `py_library` `path_overlay` (srcs `path_overlay.py`, `imports = ["."]`, no deps).
- `tools/capture/advent/PATHS.md`.
- `tools/path_project/examples/roof_top.track.ubd`:
  ```
  # roof_top.track.ubd: the path_project playtest camera, 40 m straight above katabatic_t2's north roof.
  pose    @0 eye -169000,-436000,153036 at -169000,-436000,113036 fov 60
  ```

### Point format (path_project's stdout, path_overlay's input)

```
size <W> <H>
p <recording_ms> <agent_id> <x_px> <y_px> <front>
```
- One `size` line first.
- Then one `p` line per trace sample, in trace order (block by block, agents in trace order within a block).
- x and y are printed with `%.2f`.
- `front` is 1 when the point is in front of the camera (`!behind`), else 0.

### Frame time

Frame f of a capture taken with `--capture-from F` at 60 fps and 100 % shows recording time `t(f) = F * 1e6 + floor(f * 1e9 / 60)` ns (`captureRecordingNs`).

### Path at a frame

For one agent, at frame time t:
- Take its points with `recording_ms * 1e6 <= t`, in order.
- If a next point exists, add the head: the point linearly interpolated between the last taken point and the next one at t. Point times are 10 ms apart, so the head moves smoothly between ticks, as the rendered body does.
- A point with `front` 0 ends the current polyline. The next front point starts a new one; an interpolated head is added only when both neighbours are front.
- A polyline of a single point is drawn as a dot of the stroke width.
- An agent with no taken point draws nothing.

### Drawing

- Per frame, one SVG of W × H with a transparent background.
- Each line is a `<polyline>` per sub-path, `fill="none"`, stroke its colour, `stroke-width` the `--width` value (default 6), `stroke-linecap="round"`, `stroke-linejoin="round"`, `stroke-opacity="0.9"`. Lines are drawn in `--line` order, so a later line is drawn on top.
- `rsvg-convert -w W -h H` renders each frame to a PNG in a temporary work directory.
- One ffmpeg call overlays the PNG sequence on the capture:
  - `[0:v][1:v]overlay=0:0:shortest=1,format=yuv420p`;
  - video `libx264` at crf 16 (`mux.py`'s), 60 fps;
  - audio copied when present (`-map 0:a?`, `-c:a copy`).
- The work directory is removed afterwards.
- Expected run time: about 20–40 s for an 8 s shot (480 frames). This is an estimate, not measured.

### Public API sketch

`tools/path_project/path_project.hpp`:

```cpp
/// \brief One agent's feet at one recording time, read from a scene trace.
struct FeetSample {
    std::int64_t recording_ms = 0;
    std::uint64_t agent_id = 0;
    Vec3d feet_mm{};
    friend bool operator==(FeetSample const&, FeetSample const&) = default;
};

/// \brief The feet samples of a `scene_replay --trace` / `scene_trace` trace, in file order.
/// \detail Lines are split on '\n'. A line beginning "tick " opens block k (0-based, counting
///   tick lines in file order), whose recording time is k * 10 ms (block k is scene tick k;
///   recording time 0 is the world after scene tick 0). A line beginning "agent " gives one
///   sample: fields separated by single spaces, field 1 the agent id (decimal uint64), fields
///   3, 4, 5 the feet x, y, z in mm (decimal int64, optional leading '-'), at least 6 fields.
///   Every other line (projectile, event, flag, empty) is ignored.
///   Errors (returned string, n the 1-based line number), first one wins:
///   "trace line <n>: agent before the first tick", "trace line <n>: bad agent line" (fewer
///   than 6 fields, or field 1, 3, 4 or 5 not a whole decimal integer of its type); then, after
///   the whole text, "trace has no tick" when no tick line was seen. Pure.
[[nodiscard]] std::variant<std::vector<FeetSample>, std::string> parseTraceFeet(
    std::string_view text);

/// \brief The renderer's camera for a path shot's track on a `width` x `height` capture.
/// \pre width > 0 and height > 0.
/// \detail parseCameraTrack(track_text); a parse error gives "track line <line>: <message>".
///   The track must then hold exactly one camera key, of rig k_pose, at_ns 0, with fov_deg set,
///   and no speed key; otherwise "the track must be one pose key at @0 with fov and no speed
///   keys". The camera: lookAtCameraPose(eye_mm, at_mm) (nullopt gives "the track's eye and at
///   are less than 1 mm apart"), its position, yaw and pitch; roll 0; vertical_fov =
///   render::verticalFovRad(*fov_deg, double(width) / height); every other Camera3D field
///   default (perspective). This is the camera the renderer uses for that track at that
///   capture size (shell.cpp's camera override, renderer3d_impl's FOV rule). Pure.
[[nodiscard]] std::variant<render3d::Camera3D, std::string> pathShotCamera(
    std::string_view track_text, int width, int height);

/// \brief The point-format text for `samples` seen by `camera` on a `width` x `height` capture.
/// \pre width > 0 and height > 0.
/// \detail "size <width> <height>\n", then per sample in order "p <recording_ms> <agent_id>
///   <x> <y> <front>\n" with (x, y) = worldToScreen(camera, width, height, feet_mm) printed
///   "%.2f", front 1 when not behind, else 0. Pure.
[[nodiscard]] std::string formatPoints(std::vector<FeetSample> const& samples,
                                       render3d::Camera3D const& camera, int width, int height);
```

`path_project_main.cpp`:
- **Usage:** `path_project --trace FILE --track FILE --size WxH`. Flags may come in any order; the last occurrence wins.
- **Exit 2** with a message on stderr:
  - `usage: path_project --trace FILE --track FILE --size WxH` for an unknown flag, a missing value or a missing flag;
  - `path_project: invalid --size '<v>'` unless W and H are decimal integers in 1..8192;
  - `path_project: cannot read <path>`;
  - `path_project: <message>` for an error from `parseTraceFeet` or `pathShotCamera`.
- **Exit 0** writes `formatPoints` to stdout.

`tools/capture/advent/path_overlay.py`:

```python
FPS = 60
DEFAULT_WIDTH = 6

class PathError(Exception):
    r"""\brief A bad argument or input; str() is the message printed after "path_overlay: "."""

def load_points(text):
    r"""\brief (width, height, {agent_id: [(recording_ms, x, y, front), ...]}) from the point
    format text, each agent's points in file order.
    \detail The first non-empty line must be "size <W> <H>" with W, H positive ints, else
    PathError("points: no size line"); each later non-empty line "p <ms> <id> <x> <y> <f>"
    with ms and id ints, x and y floats, f 0 or 1, else PathError("points line <n>: bad
    point") (n 1-based over all lines). Pure."""

def frame_ns(from_ms, frame):
    r"""\brief The recording time frame `frame` shows: from_ms * 1_000_000 +
    (frame * 1_000_000_000) // FPS. Pure."""

def paths_at(points, t_ns):
    r"""\brief The polylines of one agent at recording time t_ns: a list of lists of (x, y).
    \detail points as load_points gives one agent's. Taken: the points with ms * 1e6 <= t_ns.
    A point with front 0 ends the current polyline (and is not in any). When t_ns is strictly
    after the last taken point's time, a next point exists and both are front, the head (x, y)
    linearly interpolated at t_ns between them is appended to the last polyline. Empty polylines are
    dropped; nothing taken gives []. Pure."""

def frame_svg(width, height, lines, t_ns, stroke_px):
    r"""\brief The SVG text of one overlay frame.
    \detail lines: a list of (points, "#rrggbb") in drawing order. A width x height document,
    no background; per line, per polyline of paths_at(points, t_ns), a <polyline> with the
    points "x,y" separated by spaces (x and y with 2 decimals), fill="none", stroke the
    colour, stroke-width stroke_px, stroke-linecap="round", stroke-linejoin="round",
    stroke-opacity="0.9". Pure."""

def parse_line(text):
    r"""\brief (agent_id, "#rrggbb") from "<id>:#rrggbb" (hex digits any case, returned
    lowercase); else PathError("invalid --line '<text>'"). Pure."""

def main(argv):
    r"""\brief CLI: path_overlay.py CAPTURE.mp4 POINTS OUT.mp4 --from MS --line ID:#RRGGBB
    [--line ...] [--width PX]; returns the exit code.
    \detail --from is a decimal int (may be negative, as --capture-from); --width an int in
    1..64 (default DEFAULT_WIDTH); at least one --line; an --line whose agent has no point in
    POINTS is an error ("no points for agent <id>"). The capture must exist (exit 3,
    "path_overlay: missing <path>"), and ffprobe must report its first video stream at
    exactly the points' size and an r_frame_rate of 60/1, else exit 2 ("capture is <w>x<h> at
    <rate>, expected <W>x<H> at 60/1"). Frames: nb_read_frames of ffprobe -count_frames.
    Renders frame_<f:05d>.png per frame through rsvg-convert of frame_svg(..., frame_ns(from,
    f), width) in a temporary directory, then one ffmpeg overlay call writes OUT (H.264
    yuv420p crf 16, 60 fps, the capture's audio copied when it has one); the directory is
    removed. Exit codes: 0 done ("path_overlay: wrote <OUT> (<n> frames)"); 1 a tool failed
    ("path_overlay: <tool> failed"); 2 a bad command line (usage line), unreadable or bad
    points, a bad --line, a size or rate mismatch, no points for an agent; 3 the capture is
    missing. Messages to stdout; tools run through subprocess.run with an argv list."""
```

### Blast radius

New package `tools/path_project` (no rdeps). New `py_library` `//tools/capture/advent:path_overlay` (no rdeps). No existing header or library changes. `scripts/dependency_rules.txt` is data for the graph check only.

Size: 9 files (4 C++/BUILD, 1 rules file, 1 Python, the advent BUILD, `PATHS.md`, the example track), plus the tester's C++ test and two Python tests, in three places (`tools/path_project`, `tools/capture/advent`, `scripts`), about 60–80 coder turns.

### Derived data

None: no map, kernel, snapshot or table changes, and no checked-in video.

## Acceptance criteria

- `bazel build //tools/path_project:path_project` succeeds, and `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- `path_project --trace T --track tools/path_project/examples/roof_top.track.ubd --size 1536x1080` on a trace prints the `size 1536 1080` line and one `p` line per agent per tick block. Their recording_ms are 0, 10, 20, … in block order.
- A sample whose feet lie exactly at the track's `at` point prints at the frame centre (768.00, 540.00 at 1536 × 1080), since `at` is the point the camera looks at.
- `path_overlay.py` on a capture whose size or rate differs from the points' exits 2 with the documented message. On a matching capture it writes OUT with the capture's frame count, size and audio presence.
- `PATHS.md` holds both command lines, the point format, the frame-time rule and the path-shot limits (one `pose` key at `@0` with `fov`, no speed keys, capture at 60 fps and 100 %).
- `tools/run_tests.sh` is green.

## Test contract

- **`parseTraceFeet`:**
  - Valid: a trace of 3 tick blocks with 2 agents each gives 6 samples with recording_ms 0, 0, 10, 10, 20, 20 and the ids and feet of the agent lines.
  - `projectile`, `event`, `flag` and empty lines are ignored.
  - A `tick` value that is not 10 ms per block (e.g. `tick 5000000000`) does not change the recording times.
  - Negative coordinates parse.
  - Errors, each with the documented line number: an agent line before any tick; an agent line with 5 fields; a non-numeric x; and the no-tick error for text without a tick line.
- **`pathShotCamera`:**
  - The track errors: a parse error (message prefixed with its line); two pose keys; a `follow` key; a pose at `@100`; a pose without `fov`; a speed key next to a valid pose; eye equal to at.
  - For a valid track the camera's yaw and pitch equal `lookAtCameraPose(eye, at)`'s, and its vertical_fov equals `verticalFovRad(fov, w / h)`.
  - At 1536 × 1080 and at 1024 × 720 (different aspects), `worldToScreen` of the `at` point lies at the frame centre within 0.01 px.
- **`formatPoints`:**
  - A point straight below a straight-down camera, offset +x, projects above the centre (smaller y). Offset +y, it projects left of the centre (smaller x): yaw 0 makes +x the top and −y the right.
  - A point behind the camera prints front 0.
  - The line count is samples + 1.
- **`path_project` CLI:** the usage, size and read errors exit 2 with their messages; a valid run exits 0 with the `size` line first.
- **`load_points`:** valid text gives per-agent lists in order. A missing size line and a malformed `p` line give their messages.
- **`frame_ns`:** frame 0 is `from_ms * 1e6`. Frame 3 at from 0 is 50 000 000 ns (3 × 1e9 / 60 exactly); frame 1 is 16 666 666 (floored). A negative `from_ms` shifts the result.
- **`paths_at`:**
  - Before the first point, the result is empty.
  - Exactly at a point's time it ends on that point, with no head appended.
  - Halfway between two points the head is their midpoint.
  - After the last point, the polyline ends on the last point.
  - A front-0 point splits the path into two polylines and drops the head next to it.
- **`frame_svg`:** a width × height document with one `<polyline>` per sub-path, drawn in line order, with the documented attributes.
- **`parse_line`:** `0:#8FD6A0` gives `(0, "#8fd6a0")`. `0:8fd6a0`, `x:#8fd6a0` and `0:#8fd6a` are refused.
- **`main`:**
  - a missing capture exits 3;
  - a bad `--line` or `--width` 0 / 65 exits 2;
  - an agent without points exits 2;
  - a size mismatch on a generated 320 × 240 capture exits 2.
- **Smoke** (`path_overlay_smoke_test.py`, `manual`/`smoke`; skips without ffmpeg, ffprobe or rsvg-convert, as `lesson_smoke_test.py` does):
  - Input: a generated 1 s, 320 × 240, 60 fps test capture with audio, and a point text for 320 × 240 with one agent: 101 front points, every 10 ms from 0 to 1000 ms, moving evenly from (10, 120) to (310, 120). The run uses `--from 0 --line 0:#00ff00`.
  - The output has 60 frames at 320 × 240 and an audio stream.
  - The pixel at (160, 120) of the last frame differs from the input's in the line's colour direction (green channel up for `#00ff00`), and the pixel at (300, 120) of frame 0 does not.
- **Not tested:** rsvg's antialiasing, exact pixel colours, the encoder's output bytes, the run time.

## Playtest steps

- P-REP-72 Path line on a real capture (needs a display; run from the repo root):
  ```
  bazel build //tools/scene_replay:scene_replay //tools/path_project:path_project //src/unbound/app:main
  mkdir -p generated/path_check
  bazel-bin/tools/scene_replay/scene_replay --out generated/path_check/run.replay.ubd --trace generated/path_check/run.trace --map katabatic_t2 --mode roam --viewer 0 --suit medium --spawn-xy -172072,-439369 --until 2500 --do look:0,0@0 --do move:f:1600@0 --do look:90,0@800
  ./play --replay generated/path_check/run.replay.ubd --capture generated/path_check/cap --capture-hud no --capture-size 1536x1080 --capture-track tools/path_project/examples/roof_top.track.ubd --capture-from 0 --capture-to 2500
  python3 tools/capture/mux.py generated/path_check/cap generated/path_check/cap.mp4
  bazel-bin/tools/path_project/path_project --trace generated/path_check/run.trace --track tools/path_project/examples/roof_top.track.ubd --size 1536x1080 > generated/path_check/points.txt
  python3 tools/capture/advent/path_overlay.py generated/path_check/cap.mp4 generated/path_check/points.txt generated/path_check/out.mp4 --from 0 --line 0:#8fd6a0
  ```
  - Correct: in `out.mp4` a green line starts under the medium's feet on the roof seen from above. It grows with the medium, its head staying under the feet in every frame, and bends where the medium turns from running toward the top of the frame to running toward the left.
  - Wrong: a line offset from the feet by a constant amount or growing away from them (projection or aspect wrong), a line that leads or lags the body (time rule wrong), or a mirrored line (turning right instead of left).
  - Over-corrected: a line drawn ahead of the body, beyond where it has been.
- Supersedes nothing.

## Sequencing

1. `tools/path_project/BUILD.bazel`, `path_project.hpp` and `path_project.cpp` (`parseTraceFeet`, `pathShotCamera`, `formatPoints`); the `scripts/dependency_rules.txt` lines. This builds on its own.
2. `path_project_main.cpp` and the `cc_binary`; `examples/roof_top.track.ubd`.
3. `tools/capture/advent/path_overlay.py` and its `py_library` in `tools/capture/advent/BUILD.bazel`.
4. `tools/capture/advent/PATHS.md`.

Disjoint from L-07-map and L-07-outro (which edits `lesson.py` and `LESSON.md` only). Runs in parallel with both.

## Open questions

None.

Unverified premise, checked by P-REP-72 rather than a probe (a probe cannot capture without a display): the capture renders at `--capture-size`, so the renderer's aspect is W / H. Every other link (track to pose, FOV rule, frame time, trace time) is cited from code above.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (the capture aspect is named as unverified above).
- [x] Geometric premises: the projection is the renderer's own functions, not a derived number; the remaining premise is checked by P-REP-72.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (tools may depend on shell and render targets; the new edges are listed); no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
