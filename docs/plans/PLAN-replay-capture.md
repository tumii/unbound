# PLAN-replay-capture: `./play --replay FILE --capture DIR` renders a replay to frames, sound and mp4

Status: ready (starts after PLAN-replay-capture-core has merged)
Pair: normal
Depends on: PLAN-replay-capture-core. It provides `CaptureRun`, `CaptureOptions`, `parseCaptureOptions`, `captureDirError`, `applyCaptureHud` and `NetConfig::capture_args`.
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"). Runway part 3b of 5, after PLAN-scene-replay; PLAN-replay-camera-track follows.
Concept sources: guidance/unbound - spectating.csv row "watched how?: external demo player ... (including fast forward, rewind etc.)".
Owner of the plan: planner + developer.

## Goal

An authoring agent (or Benjamin) turns a `.ubreplay` into a 1080p60 mp4 with the game's own sound: frames paced exactly by a virtual clock, slow motion with pitched sound, and one HUD preset per shot. It uses one command plus one mux call, with no screen recorder and no visible window. This plan wires PLAN-replay-capture-core's `CaptureRun` into the client's frame loop and adds two shell hooks, three HUD presets and the mux script.

## Scope

- In:
  - **Shell hooks:**
    - `FrameInputs::sub_tick_override`: the frame draws at that fraction;
    - `ShellSession::replay_follow_third`: a replay's camera starts on its viewer in third person.
  - **`app/main.cpp` capture mode**, entered by `--replay FILE --capture DIR [flags]`:
    - a hidden window of exactly the capture size;
    - no replay thread and no sound thread;
    - each frame driven by `CaptureRun`;
    - none of the app's own labels, no build stamp, no follow announcement;
    - no sleeping;
    - exit when done.
  - **HUD presets:** `configs/no.hud.cfg`, `configs/video.hud.cfg`, `configs/pov.hud.cfg`.
  - **Mux:** `tools/capture/mux.py DIR OUT.mp4 [--fps N]` (stdlib Python, ffmpeg) and its BUILD.
- Out:
  - **Plan 4:** camera tracks, a free-fly start pose, speed ramps.
  - **Plan 5:** cutting and titles.
  - **Not planned:** capturing live play.
  - **Packaging:** shipping the presets in the dist zip (`//configs:default_cfgs` stays unchanged; the presets are a dev-tree feature read from the config directory).
  - **Not planned:** a writer thread or a raw-pipe encoder.

## Current state

- **Frame clock.** `app/main.cpp`'s frame loop (~lines 1160-2042) reads frame time in two places:
  - `now_ns` = steady clock since `start_time` (~1164-1171);
  - `frame.epoch_now_ns` (~1359).

  Everything downstream takes them as parameters (`pumpFrame`, `FrameInputs`, the HUD ages, the hit marker). The other clock reads are the profiler, the tutorial uptime (~1332, tutorial only) and the frame sleep (~2034-2041).
- **Replay mode.** It swaps only the session thread: `runReplayThread(...)` at ~1014. The sound thread starts at ~926: `std::jthread sound_thread(runSoundThread, …)`. At exit both threads are joined unconditionally (~2044-2045 and ~2060-2061). `replay_mode` forces `render3d = true` (~608-617).
- **Window.** It is created at ~764 with `SDL_CreateWindow("unbound poc", window_width, window_height, 0)`.
  - `applyWindowMode` runs at ~772-791 and again in the loop (~1211-1274).
  - Relative mouse is applied at ~1471-1475.
  - Vsync follows `config.vsync` (~1521-1524).
- **Hidden windows.** `app/offscreen_renderer.cpp` (~line 25) creates its window with `SDL_WINDOW_HIDDEN`. Its header (~lines 18-24) says the GPU path renders offscreen while hidden, and that showing a window under XWayland with the x11-only SDL build blocks forever.
- **Screenshot readback.** It is synchronous within `drawFrame`: `renderer3d_impl.cpp` ~2127-2171 fills `m_screenshot_result` in the same `renderFrame`. `Renderer::requestScreenshot` / `takeScreenshot` are in `render/renderer_api.hpp` ~595-599.
- **App labels drawn in replay mode,** outside the HUD layout (~1996-2025): `drawTimeScaleLabel(playbackLabel(...))` always runs when `replay_mode`. `render/hud.cpp` `drawHudLayout` (~2769-2775) always draws `drawFollowAnnouncement` and `drawBuildStamp`, whatever the layout; main fills `hud_state.build_stamp/build_map/build_note` at ~1911-1916.
- **Layout and gates.** A replay always draws the spectator layout: `shell/frame_assembly.cpp` ~122-124 sets `spectator_hud_active` whenever `session.replay_mode`. `HudState::snapshot` is the followed agent while following (`shell/hud_state.cpp` ~105-106). The scene gates (`render/renderer3d_impl.cpp` ~706-712, `render/hud.cpp` `hudElementSceneGateOk` ~2393-2433):
  - `gameplay_hud` = playing and (the ego has a body or follow is active), so status bars, weapons, speed bars and `announce` draw for a followed agent in any layout;
  - `crosshair_hud` includes the first-person follow;
  - `score` draws with `world_hud` in the spectator layout;
  - `eventlog` and `minimap` draw with `world_hud`;
  - `keymap` needs `aim_hud` (an own body), so it never draws in a replay.

  `configs/default.hud.cfg`'s spectator lines 1-13 are the replay player's: score, two player lists, eventlog, chat, minimap, three bars, speed dial, transport, timeline, crosshair.
- **Replay start camera.** `shell/cameras.cpp` ~491-498 follows the replay's recorded viewer with `followInstant(viewer, ui::FollowView::k_first)` in the first frame the viewer is in `view.others`. It is inside `updateWatching`, which sets `spectating` at its top (~444-455), so frame 0 already follows.
- **Sub-tick.** `shell/shell.cpp` ~677-679 computes `sub_tick_frac = advanceSubTick(assembly, snapshot_ns, now_ns, tick_wall_ns)`. That value goes to `context.sub_tick_frac` (~730), which becomes `scene.agent_frac = scene.pose_frac` (`frame_assembly.hpp` ~305), and into the follow camera pose (~704).
- **Shell structs.** `shell/frame_inputs.hpp` holds `ShellSession` (~171-185) and `FrameInputs` (~194-251).
- **Config dir.** `--config-dir` > `UNBOUND_CONFIG_DIR` > `resolveRuntimePath("configs")` (`main.cpp` ~400-406). From the repo root that is `configs/`.
- **ffmpeg** n9.0.2 with libx264 and aac is on the dev machine. The clip-edit tool (`tools/clip_edit/`) is the stdlib-Python and py_test precedent. Its smoke test is tagged `manual` and `smoke` and skips without ffmpeg.

## Design

### Shell hooks (`shell/frame_inputs.hpp`, `shell/shell.cpp`, `shell/cameras.cpp`)

- `ShellSession` gains `bool replay_follow_third = false;`. At `cameras.cpp` ~495 the start follow uses `k_third` when it is set, else `k_first` as today.
- `FrameInputs` gains `std::optional<double> sub_tick_override;`. At `shell.cpp` ~678: when it is set, `sub_tick_frac = std::clamp(*override, 0.0, 1.0)` and `advanceSubTick` is not called. When it is unset, the code is unchanged.

### Capture mode in `main.cpp` (minimal orchestration; all logic is in `CaptureRun`)

1. **Parse, after the replay reader loads** (~617), when `!net.capture_args.empty()`. Each failure prints the message on its own line and exits, before the window opens. In order:
   - not `replay_mode`: print `--capture needs --replay FILE` and return 2;
   - `parseCaptureOptions(net.capture_args, reader start ns, reader end ns)` failing: print its error, return 2;
   - `captureDirError(options.dir)`: print it, return 2;
   - `applyCaptureHud(config_dir, options.hud_set, &config)`: print it, return 2;
   - `std::filesystem::create_directories(options.dir)` failing: print `capture: cannot create <dir>`, return 1.
2. **Window.** In capture mode it is `SDL_CreateWindow("unbound capture", W, H, SDL_WINDOW_HIDDEN)` with `window_width = W`, `window_height = H`. The startup `applyWindowMode` block and the loop's window-mode block are skipped, as are the relative-mouse calls. Right after the first renderer exists the code calls `renderer->setVsync(false)` once, and the loop's vsync sync is skipped.
3. **Threads.** The sound thread is not started. In the `k_replay` case `capture_run.emplace(options, std::move(*replay_reader), file name, voice_samples, kind_volumes_of(config), volume_gain(config.master_volume_percent))` replaces the replay thread. Both joins at exit are guarded by `joinable()`.
4. **Shell session.** `shell_session.replay_follow_third = options.third_person`.
5. **Frame top** (before `view = session_view_buffer.readShared()`): `CaptureFrame cf = capture_run->beginFrame(&session_view_buffer, &sound_queue, &scene_queue, listener_buffer.read())`. Then `now_ns = cf.now_ns`, and after `pumpFrame`, `frame.epoch_now_ns = cf.epoch_now_ns` and `frame.sub_tick_override = cf.sub_tick`. Outside capture these stay as today, and the override stays unset.
6. **Draw.** In capture mode:
   - the app labels block (~1996-2025) is skipped;
   - `hud_state.build_stamp`, `build_map` and `build_note` stay empty;
   - `hud_state.follow_announcement` is reset;
   - `renderer->requestScreenshot()` is called before `drawFrame`.

   After `drawFrame`, `capture_run->endFrame(renderer->takeScreenshot().get(), &session_view_buffer, &sound_queue, &scene_queue, listener_buffer.read())` replaces the screenshot save:
   - `false`: print `error()`, `exit_code = 1`, `running = false`;
   - else if `done()`: print `summary()`, `running = false`.

   The frame sleep is skipped.
7. **Exit.** `main` returns `exit_code` (0 unless a capture write failed).

Frame times, audio and file layout are PLAN-replay-capture-core's. A capture of N frames writes `frame_000000.png` … `frame_<N−1>.png` and `audio.wav` (48 kHz 16-bit stereo, exactly N / fps s). Frame f shows recording time `from + floor(v(f) × speed / 100)` exactly.

### HUD presets (planner decision; changes the developer's "player view can use default")

Each preset lists all 64 `hud_element_N` and all 64 `spectator_element_N` keys, as `configs/default.hud.cfg` does. Keys a file omits take the schema default, which is the default HUD (`applyCaptureHud`'s rule).

A replay always draws the spectator layout. `--capture-hud default` would therefore show the replay player's timeline, transport, speed dial and player lists, not the player's view. The POV preset is `pov`: the default player HUD moved into the spectator lines. `default` still works as a set name.

| Set | `spectator_element_1..` (in order; the rest empty) | `hud_element_1..` (the rest empty) |
|---|---|---|
| `no` | none | none |
| `video` | default.hud.cfg's `spectator_element_1` (score), `spectator_element_4` (eventlog), and `hud_element_18` (announce), verbatim | default's `hud_element_16` (score), `_18` (announce), `_19` (eventlog), verbatim |
| `pov` | default.hud.cfg's `hud_element_3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 16, 17, 18, 19` verbatim (status panel, shield, health, energy, speed bars, weapons panel, weapons, chat, crosshair, minimap, score, compass, announce, eventlog) | default's `hud_element_1..64` verbatim |

`pov` leaves out `ping` and `fps` (meaningless in a video), `keymap` (it shows local keys and never draws in a replay), `voice_menu` and `debug_vectors`.

The default `--capture-hud` is `video` (PLAN-replay-capture-core). The `hud_element` lines make each set usable as a normal HUD choice too: `no` is clean live screenshots, `video` is a minimal HUD.

### Mux (`tools/capture/mux.py`)

```python
def build_command(capture_dir: str, out_path: str, fps: int) -> list[str]:
    """The ffmpeg argv that muxes a capture directory into an mp4:
    ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
     "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png",
     "-i", f"{capture_dir}/audio.wav",
     "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
     "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", out_path]"""

def main(argv: list[str]) -> int:
    """mux.py DIR OUT.mp4 [--fps N] (default 60). Exit codes and stderr lines:
    2 "mux: --fps must be a whole number in 1..240" for a bad --fps (argparse usage errors also exit 2);
    2 "mux: <DIR> holds no capture (frame_000000.png and audio.wav)" when either file is missing;
    3 "mux: ffmpeg not found" when shutil.which("ffmpeg") is None;
    else ffmpeg's own exit code."""
```

`tools/capture/BUILD.bazel` holds `py_library(name = "mux", srcs = ["mux.py"], imports = ["."])`, as `tools/clip_edit/BUILD.bazel` does. The tester adds `mux_test` and `mux_smoke_test` (the latter tagged `manual` and `smoke`).

### Blast radius

| Header / file | Target | Dependents |
|---|---|---|
| `shell/frame_inputs.hpp` (two fields) | `//src/unbound/shell:frame_inputs` | 28 |
| `shell/shell.cpp` | `//src/unbound/shell:shell` | 9 (no header change) |
| `shell/cameras.cpp` | `//src/unbound/shell:cameras` | 19 (no header change) |
| `app/main.cpp` | `//src/unbound/app:main` | the binary |

- **Files:** 10 (`frame_inputs.hpp`, `shell.cpp`, `cameras.cpp`, `main.cpp`, `src/unbound/app/BUILD.bazel` (main gains `:capture_run`, `:replay_capture`), three `.hud.cfg` files, `tools/capture/mux.py`, `tools/capture/BUILD.bazel`).
- **Modules:** shell and app, plus config data and a tool script.
- **Coder turns:** about 60-90.
- **First step:** the `frame_inputs.hpp` edit is API-stable (defaults keep today's behaviour) and is step 1 on its own.

### Derived data

None. No snapshot, wire, map or schema change, and `//configs:default_cfgs` is unchanged. `docs/status/network.md` gains the capture (orchestrator).

## Acceptance criteria

1. `bazel build //...` and `tools/run_tests.sh` are green, as are the merge-gate scripts (`unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`).
2. Shell, sub-tick override: with `FrameInputs::sub_tick_override` set to x, the frame's assembled scene has `agent_frac == pose_frac == clamp(x, 0, 1)`, for x = 0, 0.37, 1 and the out-of-range -0.5 and 1.5. With it unset, the fractions are those of the same frames without the field (today's behaviour).
3. Shell, replay start camera: with a replay `ShellSession` and a view whose `replay_playback.viewer` is in `others`, the first `stepShell` leaves the spectator camera following that viewer. The view is `k_first` by default and `k_third` with `replay_follow_third`.
4. `configs/no.hud.cfg`, `video.hud.cfg` and `pov.hud.cfg` each go through `applyCaptureHud` without error. Their parsed spectator layouts hold exactly the element types of the table (`no`: none; `video`: score, eventlog, announce; `pov`: the 15 listed), and none holds `timeline`, `transport`, `speed_dial` or `player_list`.
5. `mux.py`'s `build_command` returns exactly the documented argv, and `main` returns each documented exit code with its message.
6. Main, error exits:
   - `./play --capture x` without `--replay` exits 2 with `--capture needs --replay FILE`;
   - a bad capture flag exits 2 with `parseCaptureOptions`' message;
   - a non-empty `--capture` dir exits 2 with `captureDirError`'s message;
   - all three happen before any window opens.

   These are checked by a reviewer reading the code path and by the playtest; they are not automated, because main is a GPU binary.
7. P-REP-22 passes.

## Test contract

- **`sub_tick_override`, through `stepShell` and `buildAssembledScene`.** Use criterion 2's values. Must not be tested: `advanceSubTick`'s internals.
- **`replay_follow_third`, through `stepShell`.** Criterion 3: the camera's mode is follow, its target is the viewer, and `followView()` is `k_first` or `k_third` per the flag. Also a replay whose viewer is absent from the view: no follow starts.
- **HUD presets.** A test with `configs/{no,video,pov}.hud.cfg` as data runs each through `applyCaptureHud` and `render::parseHudLayout` of the spectator lines. Assert the element-type sets of criterion 4, and that the parse has no errors. Must not be tested: offsets and sizes.
- **`mux.py`.**
  - `mux_test`: `build_command` argv; the missing-files exit for each file alone; a bad `--fps` (0, 241, "x"); "ffmpeg not found" with `PATH` set to an empty temp dir.
  - `mux_smoke_test` (skips without ffmpeg/ffprobe): generate 6 frames `frame_000000.png`… (64x36, ffmpeg `testsrc`) and a 0.1 s 48 kHz stereo `audio.wav` (`anullsrc`), mux at fps 60. ffprobe then reports one h264 stream of 6 frames at 60 fps and one aac stream.
- **Must not be tested:** the PNG content, render output, and frame times beyond what PLAN-replay-capture-core's tests cover.

## Playtest steps

P-REP-22. Outside the sandbox (GPU): run `bazel build //src/unbound/app:main //tools/scene_replay:scene_replay`, then `tools/scene_replay/scenes/demo_b_clutch_capture.sh`.

1. **Video preset:** run `./play --replay generated/scene_replay/demo_b_clutch_capture.ubreplay --capture generated/capture/demo_b_video`, then `python3 tools/capture/mux.py generated/capture/demo_b_video generated/capture/demo_b_video.mp4`.
   - Correct:
     - no window appears;
     - the terminal ends with `capture: 241 frames at 60 fps (4016 ms of video) and audio.wav in generated/capture/demo_b_video`; the frame count follows the replay's length, and 241 frames is a 4000 ms recording;
     - the mp4 is 1920x1080 and opens on Alpha's first-person view, with the score at 4:4;
     - Alpha captures and the score turns 5:4 with the banner;
     - the kill feed and score are the only HUD;
     - motion is smooth without a periodic stutter;
     - the capture sound lands on the capture frame.
   - Wrong:
     - a timeline, transport, player lists, a crosshair, a minimap, a "100 %" label, a build stamp or a "following Alpha" name;
     - a visible window;
     - motion that steps every few frames;
     - sound drifting from the picture by the end.
2. **POV preset at 25 %:** run `./play --replay generated/scene_replay/demo_b_clutch_capture.ubreplay --capture generated/capture/demo_b_pov --capture-hud pov --capture-from 0 --capture-to 2000 --capture-speed 25`, then mux it.
   - Correct:
     - 481 frames (8.0 s);
     - status bars, weapons, speed bars, compass, crosshair, minimap, score and kill feed of Alpha;
     - slow motion as smooth as step 1;
     - sounds slowed and pitched down.
   - Wrong:
     - judder;
     - normal-pitch sound;
     - a timeline or player lists.
3. **Clean third person:** add `--capture-hud no --capture-view third` to step 1's command, with a new directory.
   - Correct: a third-person follow of Alpha with no HUD element at all.
   - Wrong: any HUD element, or a first-person view.

## Sequencing

1. `shell/frame_inputs.hpp` (two fields with their Doxygen), `shell/shell.cpp`, `shell/cameras.cpp`. With the defaults, behaviour is unchanged and the tree is green.
2. `configs/no.hud.cfg`, `configs/video.hud.cfg`, `configs/pov.hud.cfg`.
3. `tools/capture/mux.py` and `tools/capture/BUILD.bazel`.
4. `app/main.cpp` capture mode and the `main` deps in `src/unbound/app/BUILD.bazel`.

Steps 2 and 3 do not depend on step 1. Step 4 needs PLAN-replay-capture-core merged.

## Open questions

None.

## Out of scope / follow-ups

- **Plan 4:** PLAN-replay-camera-track (camera keys, free-fly poses, speed ramps).
- **The `announce` element in free fly.** It hides outside a follow, because it needs `gameplay_hud`. A free-fly shot in plan 4 that needs banners must widen that gate.
- **Capture speed.** It is unmeasured. If 1080p PNG encoding makes a 30 s capture too slow, add a writer thread or a raw-pipe encoder.
- **Shipping the presets** in `//configs:default_cfgs`, if players should get `no` and `video` as HUD choices.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (shell fields and the mux functions documented; the rest is PLAN-replay-capture-core's).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers:
  - **Step 1:** 241 = floor(4000 ms × 60 / 1000) + 1, and `captureVideoNs(241, 60) / 1e6` = 4016 ms.
  - **Step 2:** 481 = floor(2000 × 100 / 25 × 60 / 1000) + 1.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise. Derived data: none.
- [x] P-REP-22 is the next free ID (`docs/PLAYTEST.md` ends at P-REP-21). No "with tests" in coder steps.
- [x] No new dependency edge (`app -> *`); no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 1 on its own; 10 files.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
