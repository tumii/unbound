# PLAN-review-cameras: a placed look-at camera and per-agent look and colours in the scene viewer, 720p shots, and F5 as a local debug spectate on the spectator camera set and HUD

Status: ready
High pair: no
Backlog source: docs/backlog/intervention.md, first two bullets ("improve the scene viewer so the agents can determine where an external camera is, relative to the model ... current view vector of the model ... update guidelines to shoot in 720p only (only HUD-related items are to be additionally shot in 1080p)"; "improve the F5 debugging cam to use the spectator hud by default (allowing to attach to player and use different views on them, also the free cam, so tester can judge the model from all sides during all animations in game)"). The configure-page model viewer from the same bullet is PLAN-model-viewer.
Concept sources: `guidance/unbound - spectating.csv` (the spectator camera set this plan reuses; no row is changed); no `guidance/deviation-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Plan 1 of 4 of the modelling intervention, in this order: PLAN-review-cameras, PLAN-model-viewer, PLAN-hold-aim-fire, PLAN-core-tube-arms. The later three are reviewed with the tools this one adds.

## Goal

Reviewers (the art critic, the orchestrator, the developer) cannot today place a camera where they want relative to a model or pose a model's view freely: the scene viewer's cameras all orbit the ego at fixed yaws and ignore scripted looks, and F5 in game is a single free-fly camera with the player HUD. This plan gives the scene viewer a camera placed by position and look-at target in the model's own frame, per-agent look and colours, makes 1280x720 the one shot size, and turns F5 into a local spectate on the full spectator camera set and HUD while the player keeps playing. Modelling work can then be judged from every side and at every pitch, in pictures and in game.

## Scope

- In:
  - Scene viewer `--camera free` with `--camera-at`, `--look-at`, `--camera-frame body|world` and `--camera-agent <i>`.
  - Scene viewer per-agent colours: `--body-color`, `--effect-color` for the ego; `body=`, `effect=` keys in `--agent`.
  - `--agent pitch=` (the starting view pitch of a non-ego agent; the ego's look stays scripted with `look:` actions, which the free camera now honours).
  - A shared pure look-at helper in `render:api`.
  - F5 in game = local debug spectate: the spectator camera set (follow first/third/freelook, free fly, top view, team stepping, F7 cycling, fly-to) and the spectator HUD, with the ego in the target list; the body keeps receiving input by the routing rule below. Replaces the old F5 free fly.
  - The 720p shot rule in the agent instructions (exact text below; the orchestrator applies it).
- Out (non-goals and follow-ups):
  - The configure-page model viewer and the client's headless shot mode (PLAN-model-viewer).
  - Changing the existing `front|side|back|top|first|third` cameras or any of the 159 canned scenes; issue 26-09-03-14's real side/profile cameras stay open (a free camera covers the need).
  - A rebindable F5 (`bind_*`), the 2D backend (F5 stays 3D-only, as today), the live rewind spool in debug spectate (it needs the server's watching state; not offered).
  - Per-agent `--suit-model`.

## Current state

- `tools/scene_viewer/scene_script.hpp`: `enum class SceneCamera { k_front, k_side, k_back, k_top, k_first, k_third }`; `SceneAgentSpec` (suit, loadout, weapons, arm item, grenade, x/y/z, team, `yaw_deg`, `flag_team`); `SceneScript` (camera, `distance_mm`, `fov_deg`, `suit_model`, `width` 1280, `height` 720, ...). `parseSceneArgs` in `scene_script.cpp` (flag chain ~l.346-644; `--camera` at ~l.410; `--agent` keys at ~l.545; errors are returned as strings).
- `tools/scene_viewer/scene_viewer.cpp`: `cameraPlanFor` (~l.298) maps each camera to a `CameraPlan` (view mode, `scripted_look`, fixed yaw/pitch, third-person camera yaw/pitch); `render_tick` (~l.649) fills `app::FrameSceneInput` (`look_heading_yaw`, `look_view_pitch`, `third_person_camera_yaw`, `ego_body_color` = white, `ego_effect_color` = cyan hard-coded ~l.700, `bots` from `world.agents[1..]`, no `roster`, so every bot draws in the bot default tint).
- `FrameSceneInput::camera_override` (`app/frame_scene.hpp:46`) and `FrameScene::camera_override` (`render/renderer_api.hpp:256`) already take a `CameraPose`; the renderer prefers it over every follow or view-mode camera (`renderer3d_impl.cpp` ~l.438). `CameraPose` (`render/camera_pose.hpp`): `position_mm`, `yaw_rad` (0 along +x, positive toward +y), `pitch_rad` (positive up); `k_camera_pitch_limit_rad` 1.5533.
- `tools/scene_viewer/scene_runner.hpp`: `buildSceneSetup` applies `SceneAgentSpec` (`yaw_deg` -> starting `view_yaw`, ~`scene_runner.cpp` l.175); `sceneInputsForTick` resolves scripted `look`/`aim_at`.
- F5 (`app/main.cpp` ~l.2895): hard-coded `SDL_SCANCODE_F5` toggles `fly_active` (gates: no key picker/config menu/loadout screen, `renderer->supportsMouselook()`, `!spectating`, `app_mode == k_playing`); `ui::FreeFly free_fly`, `fly_pose` (~l.1427-1440), stepped ~l.3298-3326, handed to the scene as `camera_override` ~l.4664; mouselook is skipped while flying (~l.3283), so the body's aim freezes, but movement keys still drive the body (`app/sim_input_gate.hpp` `simInputLive` ignores the fly). HUD stays the player HUD.
- Spectator cameras: `ui::SpectatorCamera` (`ui/spectator_camera.hpp`: `followInstant`, `flyToAgent`, `topView`, `flyToTop`, `freeFly`, `setFollowView`, `cycleNext`, `followLook`, `step`, `mode`, `target`, `followView`); key handling ~main.cpp l.2905-2937 (gated on `spectating`), commands applied ~l.3653-3726, stepped ~l.4353-4392, follow pose `app::followCameraPose`, into the scene ~l.4677-4693. `spectating` comes only from `server_watching` (~l.3599: `ui::usesSpectatorCameras(has_body, bodiless_kind) || killcam_on || death_zoom`); entering it resets `spectate`, calls `spectator_camera.freeFly()`, sets `fly_active = false`. Spectator HUD selection ~l.3440 (`spectator_hud_active`); rows ~l.4568-4580 (`ui/spectator_rows.*`, the ego is added there); `bots` (`view->others`) excludes the ego.
- Shot size rules: `.claude/agents/orchestrator.md` l.43 ("every suit, 720p and 1080p"), `.claude/agents/art-critic.md` l.43 ("default window size (1280x768) and would still be at 1920x1080"), `.claude/agents/planner.md` l.63 ("720p and 1080p"). The game's and the viewer's default is 1280x720.
- Issues this plan closes or trims (the orchestrator trims the files at merge; the coder removes the matching `ISSUE` links where an item closes): 26-09-03-15 items (b) free placement, (h) target offset, (i) look-at; 26-09-16-09 item (e) `--camera-at`; 26-09-03-17 the ego and bot colour items. 26-09-30-07 (spectator camera fixes) stays open.

## Design

### A. Shared look-at helper (`render:api`)

New header `src/unbound/render/look_at.hpp`, added to the existing `//src/unbound/render:api` target (header-only, pure double math; deps unchanged: `core:types`). No new dependency edge: `tools/scene_viewer -> render:api` and `app -> *` are allowed.

### B. Scene viewer free camera

- `SceneCamera::k_free` (`--camera free`). Needs `--camera-at <a>,<b>,<c>` and `--look-at <a>,<b>,<c>` (mm, doubles); both are errors without `--camera free`, and `--camera free` without both is an error.
- `--camera-frame body|world` (default `body`): `body` reads both points in the frame of agent `--camera-agent <i>` (default 0, the ego) at each rendered tick: origin = the agent's `position` (feet, mm), axes (right, forward, up) from the agent's current view heading (`yawFromQuantum(look.view_yaw)`): forward = (cos y, sin y, 0), right = (sin y, -cos y, 0), up = (0, 0, 1) — the (right, forward, up) order `firingOffset` uses. The camera therefore travels and turns with the model. `world` reads both as world mm and ignores the agent.
- `--camera-agent <i>` must name an existing agent index (0..agents-1); it is only valid with `--camera-frame body` (error otherwise is not needed: it is simply ignored with `world`; say so in the Doxygen).
- Per rendered tick the viewer builds `lookAtCameraPose(eye, target)`; when the two coincide (degenerate) the shot is skipped with a stderr line and the run exits 2 at the end (bad argument), like an unreachable shot time.
- The free camera honours scripted `look`/`aim_at` for every agent (it is a `scripted_look` plan): `look_heading_yaw`/`look_view_pitch` come from the ego's controls as for `k_first`/`k_third`. View mode passed to the scene: `k_third` (the ego's body is drawn), with `camera_override` set and `fly_active` false so the aim HUD stays as in third person.
- `SceneAgentSpec::pitch_deg` (`--agent pitch=<deg>`, -89..89, default 0): the agent's starting `view_pitch`, like `yaw=` sets `view_yaw`.
- The model's own view vector is set with the existing grammar: the ego by `--do look:<yaw>,<pitch>@<ms>` (or `aim_at`), others by `yaw=`/`pitch=` plus their own `<i>:look:` actions. The Doxygen of `SceneCamera` and `SceneAgentSpec` says so.

### C. Scene viewer colours

- `--body-color <hex>`, `--effect-color <hex>` (ego); `--agent` keys `body=<hex>`, `effect=<hex>`. `<hex>` is `RRGGBB` or `#RRGGBB`, case-insensitive. Defaults: ego body FFFFFF, effect 00FFFF (today's); a non-ego agent without either key keeps the bot default tint (no roster entry, as today).
- A non-ego agent with a colour key gets a `PlayerTag` in `FrameSceneInput::roster` (`agent_id`, the bot display name for its suit, the two colours; the missing one of the pair takes the bot default for that role).
- One pure parser `parseHexColor` in `scene_script.hpp` (namespace `unbound::tools`); `SceneColor {int r, g, b}`.

### D. F5 debug spectate (`app`)

- New pure leaf `src/unbound/app/debug_spectate.hpp` (target `//src/unbound/app:debug_spectate`, deps `//src/unbound/ui:spectator_camera` for `SpectatorMode`/`FollowView`): the body-input routing rule and the "which cameras/HUD are active" rule, unit-tested without SDL.
- main.cpp:
  - F5 (same gates as today except `!spectating`, which stays) toggles `debug_spectate` instead of `fly_active`. Turning it on: `spectator_camera.followInstant(local_agent_id, FollowView::k_third)`. Turning it off: back to the player's own camera (the `view_mode` it had; spectator camera state is discarded). `server_watching` turning true (kill-cam, death zoom, watching) forces `debug_spectate` off, as it forces the fly off today. The old F5 fly path (`fly_active` set by F5, `free_fly`, `fly_pose` stepping) is removed; `FrameSceneInput::fly_active` is set from the debug spectate frame (true when the spectator frame is not a follow frame, so the aim HUD hides as it does for the spectator free fly).
  - Spectator keys (`bind_spec_*`, F6, F7, Shift fly-to, the view keys on the followed agent) are accepted while `spectating || debug_spectate` (`spectatorCamerasActive`).
  - The spectator camera is stepped while `spectatorCamerasActive`, with the ego included in the agent list it receives (ego `PlayerState` appended to `view->others` for `step`, `cycleNext`, `nextInTeam` and the follow pose).
  - The HUD uses the spectator layout while `debug_spectate` (`spectator_hud_active ||= debug_spectate`); the spectator rows include the ego as they already do.
  - Body input is routed by `debugSpectateBodyRoute(mode, view)`: `k_full` (keys and mouse drive the body exactly as in play; the follow camera is anchored on its target), `k_keys` (keys drive the body; the mouse turns the spectator freelook orbit; the body's view yaw/pitch hold their last values), `k_none` (the body gets a neutral input: no movement, jet, ski, fire, throw, switch or jump; view yaw/pitch held; the keys and mouse drive the spectator camera). Mapping: follow + `k_first` or `k_third` -> `k_full`; follow + `k_freelook` -> `k_keys`; free fly, top view, flying to anything -> `k_none`. This holds whoever the target is (the ego or another agent).
  - The mouse stays captured (relative mode) in debug spectate; the spectator HUD's click-pick is not available there (keys pick). `wantsRelativeMouse` is unchanged.
  - Leaving debug spectate restores the body's normal input on the next frame; held keys are not replayed.
- No sim, wire, snapshot or config change. KEYS.md: F5 in game now reads "debug spectate: spectator cameras and HUD on your own match; your body keeps playing (see docs/KEYS.md)"; the orchestrator updates the F5 rows at merge.

### E. 720p shot rule (orchestrator applies at merge; the coder does not touch `.claude/` or `docs/`)

- `.claude/agents/orchestrator.md` l.43: replace "every suit, 720p and 1080p" with "every suit, at 1280x720; add 1920x1080 shots only of HUD and menu elements".
- `.claude/agents/art-critic.md` l.43: replace "Text and HUD elements are legible at the default window size (1280x768) and would still be at 1920x1080" with "Scenes are judged at 1280x720; text and HUD elements must be legible there and in the 1920x1080 HUD shots".
- `.claude/agents/planner.md` l.63: replace "720p and 1080p" with "720p, and 1080p for HUD and menu elements".
- `docs/ORCHESTRATION.md`, art critic paragraph: add "Shots are 1280x720; HUD and menu elements are also shot at 1920x1080."

### Numbers

- 1280x720: the game's and the viewer's existing default (`config/game_config.hpp` l.28-29, `SceneScript::width/height`). 1920x1080: the HUD's reference viewport (`k_hud_ref_w/h`, `serve/config_server.cpp` l.376).
- Pitch range -89..89 for `pitch=`: `k_camera_pitch_limit_rad` (1.5533 rad = 89 deg).
- The free camera's pitch is clamped to ±`k_camera_pitch_limit_rad` (straight up/down would flip the forward vector).

### Public API sketch

```cpp
// src/unbound/render/look_at.hpp  (in //src/unbound/render:api)
namespace unbound::render {

/// \brief The point `offset` expressed in a body frame: origin `origin_mm`, heading `yaw_rad`
///   (CameraPose's convention: 0 along +x, positive toward +y).
/// \detail offset.x is along right = (sin yaw, -cos yaw, 0), offset.y along forward =
///   (cos yaw, sin yaw, 0), offset.z along world up (0, 0, 1); the result is
///   origin + right*x + forward*y + up*z. Exact for any finite input; yaw is not normalised.
[[nodiscard]] Vec3d bodyFramePoint(Vec3d origin_mm, double yaw_rad, Vec3d offset_rfu_mm);

/// \brief The CameraPose at `eye_mm` that looks at `target_mm`.
/// \detail yaw = atan2(dy, dx), pitch = atan2(dz, hypot(dx, dy)) of d = target - eye, the pitch
///   clamped to ±k_camera_pitch_limit_rad. Straight up or down (dx = dy = 0, dz != 0) gives yaw 0
///   and the clamped pitch. Returns nullopt when |d| < 1 mm (no direction).
[[nodiscard]] std::optional<CameraPose> lookAtCameraPose(Vec3d eye_mm, Vec3d target_mm);

}  // namespace unbound::render
```

```cpp
// tools/scene_viewer/scene_script.hpp
/// \brief An sRGB colour, each channel 0..255.
struct SceneColor { int r = 0; int g = 0; int b = 0; };

/// \brief Parses "RRGGBB" or "#RRGGBB" (hex digits, either case).
/// \detail Returns nullopt for any other length, a non-hex digit, an empty string or a '#' with
///   no six digits after it.
[[nodiscard]] std::optional<SceneColor> parseHexColor(std::string_view text);

/// \brief ... (existing doc) ... `k_free` places the camera at `SceneScript::camera_at` looking at
///   `SceneScript::look_at`, both read in `camera_frame` (see SceneCameraFrame); it follows the
///   scripted `look`/`aim_at` actions of every agent like `k_first`/`k_third`, and draws the
///   ego's body.
enum class SceneCamera { k_front, k_side, k_back, k_top, k_first, k_third, k_free };

/// \brief How `--camera free`'s two points are read.
/// \detail `k_body`: (right, forward, up) mm in the frame of agent `camera_agent` at the rendered
///   tick (render::bodyFramePoint with its position and its current view yaw), so the camera moves
///   and turns with that agent; `k_world`: world mm, `camera_agent` ignored.
enum class SceneCameraFrame { k_body, k_world };

struct SceneAgentSpec {
    // ... existing fields ...
    /// `pitch=<deg>`: the starting view pitch, in [-89, 89] (else "invalid --agent pitch '<v>'").
    double pitch_deg = 0.0;
    /// `body=<hex>` / `effect=<hex>` (parseHexColor; else "invalid --agent body '<v>'" /
    ///   "invalid --agent effect '<v>'"). Unset = the bot default tint for that role (ego:
    ///   the `--body-color`/`--effect-color` defaults FFFFFF / 00FFFF).
    std::optional<SceneColor> body_color;
    std::optional<SceneColor> effect_color;
};

struct SceneScript {
    // ... existing fields ...
    /// `--camera-at a,b,c` / `--look-at a,b,c`: three comma-separated finite doubles, mm. Only
    ///   valid with `--camera free` ("--camera-at needs --camera free", "--look-at needs --camera
    ///   free"); `--camera free` without both fails with "--camera free needs --camera-at and
    ///   --look-at"; a malformed triple fails with "invalid --camera-at '<v>'" / "invalid
    ///   --look-at '<v>'".
    std::optional<Vec3d> camera_at;
    std::optional<Vec3d> look_at;
    /// `--camera-frame body|world` (default body; "unknown --camera-frame '<v>'").
    SceneCameraFrame camera_frame = SceneCameraFrame::k_body;
    /// `--camera-agent <i>`: an agent index in [0, agents.size()) ("invalid --camera-agent '<v>'");
    ///   default 0. Ignored with k_world.
    int camera_agent = 0;
};
```

```cpp
// tools/scene_viewer/scene_runner.hpp
/// \brief The free camera's pose for `world` (the state being rendered).
/// \detail For `script.camera != k_free` returns nullopt. Otherwise the eye and target are
///   `script.camera_at`/`look_at`, mapped through render::bodyFramePoint with the position and
///   current view yaw of the agent at index `camera_agent` of `script.agents` (looked up in
///   `world.agents` by agent id) for k_body, or taken as world mm for k_world, then
///   render::lookAtCameraPose. Returns nullopt when that agent is absent from `world` or the two
///   points coincide.
/// \pre `script` came from parseSceneArgs (so k_free has both points).
[[nodiscard]] std::optional<CameraPose> sceneFreeCameraPose(SceneScript const& script,
                                                            WorldState const& world);
```

```cpp
// src/unbound/app/debug_spectate.hpp  (//src/unbound/app:debug_spectate)
namespace unbound::app {

/// \brief What the local body receives while F5's debug spectate is on.
/// \detail k_full: keys and mouse drive the body as in play. k_keys: keys drive the body, the mouse
///   turns the spectator freelook orbit, the body's view yaw/pitch hold. k_none: a neutral input
///   (no movement, jet, ski, fire, throw, switch, jump, reload; view yaw/pitch held).
enum class BodyInputRoute { k_full, k_keys, k_none };

/// \brief The body-input route for a debug-spectate frame in `mode` with follow view `view`.
/// \detail k_follow + k_first or k_third -> k_full; k_follow + k_freelook -> k_keys; k_free_fly,
///   k_top and k_flying_to (to an agent or the top view) -> k_none, whatever `view` is. The target
///   (the ego or another agent) does not matter. Pure.
[[nodiscard]] constexpr BodyInputRoute debugSpectateBodyRoute(ui::SpectatorMode mode,
                                                              ui::FollowView view);

/// \brief Whether the spectator camera set (keys, stepping, scene override) is active: the
///   server says the player is watching (`server_watching`) or F5's debug spectate is on. Pure.
[[nodiscard]] constexpr bool spectatorCamerasActive(bool server_watching, bool debug_spectate);

/// \brief The PlayerControls a body gets this frame under `route`.
/// \detail k_full returns `live` unchanged. k_keys returns `live` with view_yaw/view_pitch (and
///   aim_target) replaced by `held`'s. k_none returns `held`'s view_yaw/view_pitch/aim_target with
///   every other field at its PlayerControls{} default. Pure.
[[nodiscard]] PlayerControls routedBodyControls(BodyInputRoute route, PlayerControls const& live,
                                                PlayerControls const& held);

}  // namespace unbound::app
```

(`debug_spectate.hpp` also needs `PlayerControls`; its target depends on `//src/unbound/physics:types` — `app -> physics` is allowed.)

## Acceptance criteria

1. `scene_viewer --camera free --camera-at 0,3000,1500 --look-at 0,0,1000 --out ...` renders the ego seen from the front at 3 m, 1.5 m up, for each suit and each `--suit-model`; with `--do look:90,0@0` the camera turns with the body (the body still faces the camera).
2. `--camera-frame world` places the camera at fixed world coordinates; a moving ego (`--do move:f:1000@0`) walks away from it.
3. `--camera-agent 1` with a second `--agent` frames that agent in its own frame.
4. Every parse error listed in the API sketch is returned with its exact message; the existing cameras and all canned scenes render unchanged (same PNG bytes as before for a sample of 5 canned scenes, including `--menu` and `--hud` ones).
5. `--body-color`, `--effect-color` and the `--agent` `body=`/`effect=` keys change the drawn colours; an agent without them keeps the bot tint.
6. `--agent pitch=-60` starts that agent looking 60 deg down (its held gun follows, as for a scripted look).
7. In game (3D, local, host and joined client), F5 enters debug spectate following the ego in third person with the spectator HUD; F5 again returns to the player camera and HUD. Kill-cam, death zoom or watching ends it.
8. In debug spectate, F7, the team keys, top view, F6 free fly, first/third/freelook and Shift fly-to work on every agent including the ego.
9. Following any agent in first or third person, the player's keys and mouse drive the player's body; in freelook the keys drive the body and the mouse turns the orbit; in free fly, top view and flights the body gets no input and its aim holds.
10. The old F5 free fly no longer exists (no `fly_active` toggle by F5, no `fly_pose` stepping); nothing else that read `fly_active` changes behaviour outside debug spectate.
11. `python3 scripts/check_docs_refs.py --check`, `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- `render::bodyFramePoint`: at yaw 0 the offsets (1,0,0), (0,1,0), (0,0,1) map to origin + (0,-1,0), (1,0,0), (0,0,1) (right of a +x-facing body is -y); at yaw pi/2 to origin + (1,0,0), (0,1,0), (0,0,1); a general yaw keeps right and forward orthonormal; up never depends on yaw; a zero offset returns the origin.
- `render::lookAtCameraPose`: target straight ahead along +x (yaw 0, pitch 0), along +y (yaw pi/2), behind (yaw ±pi), above-ahead (pitch atan2), straight up and straight down (yaw 0, pitch clamped to ±k_camera_pitch_limit_rad), coincident within 1 mm (nullopt), exactly 1 mm apart (a pose).
- `parseHexColor`: "FF8000", "#ff8000", "#Ff8000" accepted with the same value; "", "#", "FF80", "FF80000", "GG0000", "#FF80 0" rejected.
- `parseSceneArgs`: each new flag's valid form, its error messages verbatim (API sketch), `--camera-agent` out of range after all `--agent`s are parsed, `pitch=` at ±89 accepted and ±90 rejected, `--camera-at` without `--camera free` rejected, `--camera free` with only one point rejected, the existing cameras' parsing unchanged.
- `sceneFreeCameraPose`: nullopt for every non-free camera; k_world equals lookAtCameraPose of the raw points; k_body follows the agent's position and view yaw (two worlds differing only in the agent's yaw give poses whose yaw differs by the same amount); absent agent -> nullopt; coincident points -> nullopt.
- `debugSpectateBodyRoute`: all four modes x three views (12 cases) per the mapping.
- `spectatorCamerasActive`: the 4 combinations.
- `routedBodyControls`: k_full identity; k_keys keeps every live field except the view angles and aim target; k_none keeps only the held view angles and aim target, every other field default.
- Smoke (sandbox-runnable, no GPU): a `scene_runner` test that parses a `--camera free` script, builds the setup, steps 50 ticks with a scripted `look`, and checks `sceneFreeCameraPose` stays at the scripted body-frame offset from the moving agent.
- Do not test: the exact PNG pixels of the free camera, main.cpp wiring (playtest), the spectator camera internals (already covered).

## Playtest steps

- P-HUD: `./play`, local, 3D, any map. Press F5: the view jumps to a third-person follow of yourself with the spectator HUD. Run, jet and fire: you see yourself do it. Press KP6 (freelook) and move the mouse: the camera orbits you while WASD still moves you. Press F6: free fly; WASD flies the camera, your body stands still and keeps its aim. Press F7: cycles through bots and yourself. Press F5: back to your normal view and HUD. Wrong: the body stops responding in follow, or moves in free fly. Over-corrected: the mouse turns your body while in freelook.
- P-HUD: `./play --host` with a joined client: F5 on either side works the same; dying while in debug spectate shows the kill-cam and leaves debug spectate.

## Sequencing

1. `render/look_at.hpp` + tests (render:api). Builds alone.
2. `SceneColor`, `parseHexColor`, the new `SceneScript`/`SceneAgentSpec` fields and parsing + tests (scene_script).
3. `sceneFreeCameraPose` + smoke test (scene_runner); colour roster and `pitch=` application in `buildSceneSetup`.
4. `scene_viewer.cpp`: `cameraPlanFor(k_free)`, `camera_override` per tick, colours into `ego_*_color` and `roster`; degenerate-shot exit 2.
5. `app/debug_spectate.hpp` + target + tests.
6. main.cpp F5 rewiring (gate, camera stepping with the ego, HUD selection, input routing); remove the old F5 fly.
Steps 1-4 and 5-6 touch disjoint files and may run in parallel with each other; this plan's steps 4 and 6 conflict with nothing in PLAN-model-viewer except that both edit `tools/scene_viewer/BUILD.bazel` if PLAN-model-viewer extracts the shared offscreen helper (it runs after this plan).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (render:api gains a header with no new deps; app:debug_spectate -> ui:spectator_camera, physics:types under `app -> *`).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
