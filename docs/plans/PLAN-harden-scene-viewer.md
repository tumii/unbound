# PLAN-harden-scene-viewer: the viewer as the art critic's manual camera

Status: ready
Pair: normal
Backlog source: docs/backlog/FIX4-harden-scene-viewer.md
Concept sources: none. A developer tool; no `guidance/` row or deviation is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Draft: "The art critic and the orchestrator can photograph every state a plan changes (teamless ego, laser on a mover, clamped top camera, ...) without a human playtest step."
Today a plan's visual checks fall back to a human because the viewer cannot reach those states, or silently ignores what a script asks for.
This plan closes those gaps so reviews stop waiting on playtests.

**Decided (the draft's "Decide first"):** the viewer is the art critic's manual camera, not a regression oracle.
No pixel comparison enters the test suite: `scene_viewer` exits 3 without a GPU, so such tests would skip in the sandboxed merge gate, goldens would tie to one GPU and driver, and every art change would re-bless them.
Tests pin only the pure parts (grammar, runner, camera poses, fixtures) and world state through the runner.

## Scope

In:
- Orbit cameras (`front|side|back|top`) as real poses around the subject, unclamped.
- World: spawn on structures, exact ego z, spawn slot, teamless ego, multi-structure staging, a 400 m `--map flat`, off-view aim, grammar strictness.
- Loop: render every tick, a round ledger, `--trace` honoured.
- UI states: scoreboard, connect time, advanced tick, `--weapons` on the loadout screen, death prompt, kill-cam label, Player Debug tab, Profile window.
- `--backend 2d`: slice-view and 2D bird's-eye pictures.
- Viewer no longer touches user configs.
- Scene-script pass, and four new scenes for the draft's P-steps.

Out (decided with the developer):
- Pixel goldens or any image diff.
- A second client: the viewer never links `net`. A joined client's blast stays unphotographed; a grey scoreboard row comes from the fixture.
- The real death state machine. The zoom-out, the nag and the drag arrow stay human; the K/M prompt and kill-cam label are HUD fixtures.
- Art and colour work. Taste items close instead of being worked: see the disposition table.
- `--spawn-zone`: `--spawn-xy` already reaches any zone.

Follow-ups (do not do here): a test that parses every `scenes/*.sh` through the grammar; promoting `--deployables` into `world.deployables` (issue 26-09-07-17 (b)).

## Current state

- `tools/scene_viewer/`: `scene_script.hpp` (pure grammar), `scene_runner.hpp` (world, stepping, trace; no SDL), `scene_map.hpp`, `scene_viewer.cpp` (pixels), `scene_trace.cpp` (sandbox-runnable), `scenes/*.sh` (162). STATUS line "Scene viewer" and MAP "Tests and tools" describe them.
- `front|side|back|top` render through `ViewMode::k_third` with a held yaw, a wheel dolly clamped to `k_chase_distance_max_mm` (20 m) and `FrameScene::third_person_camera_yaw|pitch`, whose only caller is the viewer. `--camera free` already gives an exact pose through `FrameScene::camera_override`, with the far plane at `k_free_camera_far_mm`.
- The coder's sandbox has no display: only `scene_trace` runs there. Pictures come from the orchestrator, outside the sandbox.

Reproduced with `scene_trace` while planning:

| Claim | Result |
|---|---|
| `jet:<ms>` alone does not lift | True for every suit, and correct: thrust needs `thrust_z:u:` or `move:`. A doc gap, not a defect. |
| Bare `dash@ms` does nothing | True and correct: a dash needs a held direction. Doc gap. |
| `spawnOnSurface` ignores structures | True: on the stage the ego starts at z 650, inside the 1000 mm pillar. |
| `--ego-team 0` | Rejected. |
| `--agent arm=marker` | Rejected. |
| Unknown `grenade=` or `--grenade` tokens | Silently become bouncy:explosive (`armThrowFromNames` contract). |
| `--trace` in `scene_viewer` | Parsed, never read; `--verify-determinism` likewise. That is the cause of issue 26-09-03-13 (f). |
| Rail beam never photographed | Two causes. The renderer caches a beam only from a frame drawn while the slug lives, and the viewer renders only at shots. And three scripts fire before the arm is ready, so nothing fires at all: `color_a_rail_vs_mortar.sh` (`switch:5@110,fire@300`: the pouch stays 5), `arm_b_railgun_fire_third_person.sh` and `arm_i_railgun_beam_hold_then_fade_side.sh` (`switch:5@0,fire@200`: no fire). `switch:5@0,fire@600` fires: `event fire ... rail_slug`, pouch 4 to 3. |
| Thrown flag is re-grabbed | Stale: `--map flat --flags --do throw@100` flies and stays `dropped`, no grab event. |

Read from the code: `aim_at` faces the target from the eye (tested for every suit pair at 6 m and 150 m), so the "laser passes over the head" half of 26-10-20-02 is already fixed; off-tick `--at` renders inside its tick; `--spawn-xy` and `--camera free` exist; the default map is the 1 km stage, not the 16 m floor; `FrameSceneInput::roster` is `AgentIdentity`, so the `int` to `RenderColor` note is stale. `--menu-focus arm` works once an arm card exists, which needs `--weapons` to reach the screen.

### Issue disposition

The orchestrator deletes issue files; the coder removes their code links in the same merge (`check_docs_refs.py` fails otherwise). Links to remove are at `scene_script.hpp`, `scene_runner.hpp`, `scene_map.hpp`, `scene_viewer.cpp:87`, `view_tuning.hpp:28`, `viewer_stage.hpp:30`, and the `scenes/*.sh` headers (`grep -rn 'ISSUE <id>'`).

| Issue | Outcome |
|---|---|
| 26-09-03-13 | (b), (c), (e), (f) fixed. (b)'s roster note is stale. (d) yellow grid line: art-critic check below. Closes. |
| 26-09-03-14 | (a), (c), (d) orbit poses; (b) `--backend 2d`; (e) waist bend is taste, `--distance` half fixed. Closes. |
| 26-09-03-15 | All by orbit poses; (g) names a scene that no longer exists. Closes. |
| 26-09-03-16 | Closes as stale and taste; no work. |
| 26-09-03-17 | (a) closed by `--spawn-xy`; (b) `--slot`; (c) surface fix; (d) `--ego-team 0`. Closes. |
| 26-09-03-18 | Stale; new scene proves it. Closes. |
| 26-09-08-02 | (a) 400 m flat; (b), (e) `--structure` and the skatepark pipe; (c) art-critic check below; (d) script pass. Closes. |
| 26-09-15-12 | (a) `--scoreboard`; (b) `--connect-seconds`; (c) by `--weapons`; (d) `--menu-advanced`; (e) prompt and label. **Stays open, narrowed** to the second-client rows and blast, zoom-out, nag, drag arrow. Keep its link on `SceneScript::menu`. |
| 26-09-16-07 | Script pass. Closes. |
| 26-09-16-08 | All fixed. Closes. |
| 26-09-16-09 | (a), (b) strict tokens and one ego path; (c) documented; (d) `aim_point`; (e) `arm=marker`. Closes. |
| 26-09-19-12 | (a) every tick, jet documented; (b) `--weapons`; (c) orbit poses. Closes. |
| 26-10-19-11 | **Closes unworked** as taste, by the developer's word (armour and colours keep evolving; a style blocker will surface in playtests). |
| 26-10-19-12 | (a), (b) `--map flat`; (c) tester removes the inline comment in `scene_map_test.cc`. Closes. |
| 26-10-20-02 | `--ego-team 0`, laser proved by test and scene. The `--body-color` note closes as taste. Closes. |
| 26-10-21-02 | `--debug-tab`, `--profile-fixture`. Closes. |

Side effects, not absorbed: the orchestrator ticks 26-10-18-13 (b)'s off-tick and 50 m items, and 26-09-07-17 (a), and keeps both issues open; the `ISSUE 26-10-18-13` link at `scene_viewer.cpp:86` stays.

**Art-critic check.** 26-09-03-13 (d) and 26-09-08-02 (c) are pixel defects nobody can reproduce from a sandbox. The orchestrator's batch includes `--camera front --size 1920x1080 --box 3000 --at 100`. If the yellow line or the triangle still shows, the orchestrator files a fresh issue with the shot; neither blocks this plan.

## Design

### Orbit cameras

`front|side|back|top` become placed cameras: a pure pose from `sceneOrbitCameraPose`, passed through `camera_override` exactly as `k_free` is. All four read scripted looks like `k_free`, so `look:` and `aim_at` turn the suit and the camera stays on the same side of it: a profile stays a profile. Removes the `--distance` clamp and makes framing testable without a GPU.

- Pivot: `agentCapsuleCentre` of the agent with id `camera_agent`. Yaw: that agent's current view yaw. `--camera-agent` now applies to these four too.
- Eye offset in the body frame (right, forward, up), with `d = distance_mm`: front `(0, d, 0)`; back `(0, -d, 0)`; side `(d, 0, 0)`; top `(0, -d / tan(k_camera_pitch_limit_rad), d)`. Top's small back-off keeps `lookAtCameraPose` from clamping off the pivot, so the subject stays centred with its forward pointing up the frame.
- The viewer keeps the last pose: when the subject dies and leaves the world, the shot uses the last valid pose.
- `--camera third` keeps its port rig and ignores `--distance`, as today.
- Then delete the dead path: `third_person_camera_yaw|pitch` from `FrameScene` and `FrameSceneInput`, `position_pitch_rad` from `view_cameras`, and `CameraPlan`'s fixed fields.

### World and grammar

- `spawnOnSurface` snaps through `spawnSurfaceHeight`, like the game. Its highest-surface rule means a spot under a roof lands on the roof, so `--spawn-xy x,y,z` gives the ego the exact z that `--agent z=` already gives others.
- Ego loadout: one path. `SceneAgentSpec::grenade` becomes `std::optional`; `parseSceneArgs` copies `--grenade` into `agents[0].grenade`; `resolveLoadout` reads every field from `script.agents[0]` through the code path other agents use. Nullopt keeps the current ego rule (the loadout's own throwable). The top-level `weapons`, `arm_item`, `grenade` remain parse input only.
- Strict tokens: `--grenade` and `grenade=` go through `impactBehaviorFromName` and `payloadFromName` and reject anything `armThrowBehaviors()` x `armThrowPayloads()` does not hold. `armThrowFromNames` itself keeps its lenient config contract.
- `--map flat` in `resolveSceneMap` becomes a 400 m x 400 m floor. `flatGroundMap` gains a `half_cells` parameter (default 4, the 16 m floor; 2 m cells either way). Viewer value `k_scene_flat_half_cells = 100`, an engineering choice: holds a 50 m line-up and a stream of rounds. `testing::flatFloor()` and the model shot keep 16 m.

### Loop

- Every tick renders; a tick with no shot renders with no screenshot, at time `tick * k_scene_tick_ms`.
- `RoundLedger` member in `main`: `observe(world)` after every step, `scene_input.ended_rounds = ledger.ended()`.
- `--trace`: the viewer builds the trace with `appendTrace` and writes it through a `writeSceneTrace` shared with `scene_trace` (moved into `scene_runner`). `--verify-determinism` in the viewer is exit 2 before SDL starts, with `scene_viewer: --verify-determinism needs scene_trace`.

### Config

`loadSceneConfig` replaces both binaries' `resolveConfigDir` plus load. With no agent on a saved loadout it returns `GameConfig{}`. Otherwise it loads `loadGameConfigNamedSet(sceneConfigDir(), "default")`: it writes nothing, mints nothing, ignores `active.cfg`. So `--loadout 1..9` means the shipped default set's rows. `UNBOUND_CONFIG_DIR` keeps working. Exactly one script uses `--loadout N`; check it still reads as its header says.

### UI fixtures

A new pure library `//tools/scene_viewer:scene_fixtures` (`testonly`; no SDL, no ImGui, no GPU), so the tester can pin them. Applied in `scene_viewer.cpp`: `scene.show_scoreboard` and `scene.scoreboard`, `hud_state.death_prompt`, `hud_state.main_profile`. `hud_state` loses its `const`.

- `--weapons`, `--arm-item`, `--grenade` reach `--menu loadout`: when any is given, after `openLoadoutScreen` set `rows[row - 1].loadout = resolveLoadout(script, config)`, where `row` is `loadout_index` or 1. Without them the screen stays the config's, so existing shots hold.
- `--menu-advanced`: `config_menu.show_advanced = true`. `--connect-seconds`: `ConnectProgress{.seconds_waiting = s}`.
- Kill-cam label: move `drawCentredText`, `drawKillCamLabel` and the three `k_killcam_label_*` constants from `app/main.cpp` to `app/shell_panels`. Declare `drawCentredText`, `drawKillCamLabel` and `k_killcam_label_font_scale` in the header: `main.cpp`'s SPAWN NOW countdown still uses them, with its behaviour unchanged.
- Render, two `HudState` fields, each default-off so the game is unchanged: `std::optional<DebugPanelTab> debug_tab` (`hud.cpp` passes `ImGuiTabItemFlags_SetSelected` on that tab) and `bool profile_expanded` (`drawProfilePanel` skips `SetNextWindowCollapsed` when set: the window otherwise opens collapsed and shows no rows).

### Backend

`OffscreenRenderer::create` gains `OffscreenBackend backend = k_3d`, guarded by `UNBOUND_HAVE_2D|3D`; BUILD adds `render:backend_2d` to the `select` default. `scene_viewer` with `--backend 2d` renders `ViewMode::k_side`, sets no `camera_override`. The 2D backend ignores `suit_model`, FOV and camera, so `--camera` with `--backend 2d` is a parse error. `scene_trace` parses and ignores it.

### Dependencies

No package-level edge is new: tools sit above every module. `tools/scene_viewer -> shell:killcam` and `-> app:round_ledger` are new target edges; `scene_viewer` drops `render:view_tuning` if unused. `scene_map` drops `testing:map_fixtures` if unused. Run `scripts/dependency-graph.sh --check`.

No sim, wire, thread, config-key or binding change. KEYS.md is untouched.

### Public API sketch

`tools/scene_viewer/scene_script.hpp`:

```cpp
/// \brief Milliseconds per sim tick: the one definition the scene tools share.
inline constexpr std::int64_t k_scene_tick_ms = k_physics_tick_ns / 1'000'000;

/// \brief Which renderer `--backend 2d|3d` boots. Any other value is the parse error
///   `"unknown --backend '<v>'"`. Default 3D.
enum class SceneBackend { k_3d, k_2d };

/// \brief Which Player Debug tab `--debug-tab player|timing|controls` selects. Any other value is
///   the parse error `"unknown --debug-tab '<v>'"`. Needs `--debug-panel`, else
///   `"--debug-tab needs --debug-panel"`.
enum class SceneDebugTab { k_player, k_timing, k_controls };

/// \brief The structure kinds `--structure` stages.
enum class SceneStructureKind { k_box, k_wedge };

/// \brief `--death-prompt`'s value: `ready`, or hold left in ms.
struct SceneDeathPrompt {
    bool ready = false;
    std::int64_t hold_left_ms = 0;
};

/// \brief One `--structure <box|wedge>:<x>,<y>,<z>,<hx>,<hy>,<hz>[,<yaw_deg>]`: centre in world mm,
///   half extents in mm, yaw in degrees about the centre (default 0).
/// \detail Repeatable; flag order is kept. A wedge rises along its local +x. An unknown kind, a
///   wrong count, a non-finite number or a half extent <= 0 is the parse error
///   `"invalid --structure '<v>'"`.
struct SceneStructureSpec {
    SceneStructureKind kind = SceneStructureKind::k_box;
    Vec3d center_mm;
    Vec3d half_extents_mm;
    double yaw_deg = 0.0;
};

/// \brief The active `k_aim_point` of `agent_index` at `tick`, or nullopt.
/// \detail Grammar `aim_point:<x>,<y>,<z>@<ms>` (world mm, three finite numbers, else
///   `"aim_point needs x,y,z"`), with the usual `<i>:` prefix: the agent's `aim_target` is that
///   point from `at_ms` on, level and latest-wins, while the view stays what `look` says, so the
///   agent aims off its view ray. Between `aim_at` and `aim_point` of one agent the greater `at_ms`
///   wins; a tie goes to `aim_at`. Pure.
[[nodiscard]] std::optional<Vec3d> aimPointForTick(SceneScript const& script, int agent_index,
                                                   std::int64_t tick);
```

New and changed `SceneScript` and `SceneAgentSpec` fields, with their Doxygen:

```cpp
/// `--ego-team <0..4>`: the ego's team; 0 is teamless. Anything else: `"--ego-team must be 0..4"`.
int ego_team = 1;
/// `--slot <0..5>` / `--agent slot=<0..5>`: the agent's starting slot. A value out of range is
///   `"invalid --slot '<v>'"` / `"--agent: invalid slot '<v>'"`. An EMPTY slot of the resolved
///   loadout keeps `defaultSpawnSlot`. nullopt: `defaultSpawnSlot`.
std::optional<std::uint8_t> slot;  // on SceneAgentSpec; `--slot` fills agents[0]
/// `--spawn-xy <x>,<y>[,<z>]`: the ego's column in mm; a third value is its exact feet z, as
///   `--agent z=`, and wins over `--spawn`. Two or three finite numbers, else `"invalid
///   --spawn-xy '<v>'"`.
/// `--agent arm=marker`: `ArmItem::k_marker_turret`, as `--arm-item marker`.
/// `--agent grenade=` and `--grenade`: behaviour and payload must each name an arm throwable's,
///   else `"--agent: unknown grenade '<v>'"` / `"unknown --grenade '<v>'"`.
std::optional<weapon::WeaponType> grenade;  // on SceneAgentSpec; nullopt keeps the loadout's own
/// `--structure`: see SceneStructureSpec.
std::vector<SceneStructureSpec> structures;
/// `--backend`: see SceneBackend. `--camera` given together with `--backend 2d` is the parse
///   error `"--backend 2d has no --camera"`.
SceneBackend backend = SceneBackend::k_3d;
/// `--scoreboard`: the Tab board over the frame, from `sceneScoreRows`.
bool scoreboard = false;
/// `--connect-seconds <s>`: seconds waited in the connecting box, finite and >= 0, else `"invalid
///   --connect-seconds '<v>'"`. Needs `--menu connecting`, else `"--connect-seconds needs --menu
///   connecting"`.
std::optional<double> connect_seconds;
/// `--menu-advanced`: the config menu's advanced tick. Needs `--menu config`, else
///   `"--menu-advanced needs --menu config"`.
bool menu_advanced = false;
/// `--debug-tab`: see SceneDebugTab.
std::optional<SceneDebugTab> debug_tab;
/// `--profile-fixture`: feeds `sceneLiveProfile` to the Timing tab and the Profile window, the
///   window expanded. Needs `--debug-panel`, else `"--profile-fixture needs --debug-panel"`.
bool profile_fixture = false;
/// `--death-prompt <ms>|ready`: the K/M prompt, with `<ms>` of hold left (a non-negative integer)
///   or ready; anything else is `"invalid --death-prompt '<v>'"`. See SceneDeathPrompt, declared
///   in this header.
std::optional<SceneDeathPrompt> death_prompt;
/// `--death-prompt-blink`: the prompt blinks at the shot's time. Needs `--death-prompt`, else
///   `"--death-prompt-blink needs --death-prompt"`.
bool death_prompt_blink = false;
/// `--killcam-label <name>`: draws the kill-cam label naming `<name>`. Empty is `"invalid
///   --killcam-label ''"`.
std::optional<std::string> killcam_label;
```

`SceneCamera`'s `\detail` is rewritten: front, back, side and top are placed orbit poses (see `sceneOrbitCameraPose`), read scripted looks, follow `--distance` with no upper limit, and draw through `camera_override`. `camera_agent`'s Doxygen says it applies to them and to `k_free`.

`SceneAction`'s Doxygen gains two sentences. `k_jet`: "`jet:<ms>` burns energy but pushes nowhere alone; add `thrust_z:u:<ms>` to climb or `move:<dir>:<ms>` to thrust along the ground." `k_dash`: "a dash needs a held direction: `move:f:60@480,dash@500`, and a bare `dash@ms` does nothing, as in the game."

`tools/scene_viewer/scene_runner.hpp`:

```cpp
/// \brief The directory scene tools read config from: `UNBOUND_CONFIG_DIR` when set and non-empty,
///   else the runtime `configs/`.
[[nodiscard]] std::string sceneConfigDir();

/// \brief The config a scene runs with; never writes a file and never mints a player uid.
/// \detail `GameConfig{}` when every agent has `loadout_index == 0`, with no file read. Otherwise
///   the `default` set of `sceneConfigDir()` via `loadGameConfigNamedSet`, so `active.cfg` and
///   personal sets are ignored. A missing domain file falls to schema defaults.
[[nodiscard]] GameConfig loadSceneConfig(SceneScript const& script);

/// \brief The loadout agent 0 spawns with: `script.agents[0]` read like any other agent's spec.
/// \detail `weapons`, then `arm_item`, then `grenade` replace the base loadout, then
///   `sanitizeLoadout`. `grenade` nullopt keeps the base loadout's own throwable.
/// \pre `script.agents` is non-empty.
[[nodiscard]] Loadout resolveLoadout(SceneScript const& script, GameConfig const& config);

/// \brief `state` with its feet on the highest surface over its xy, structures included
///   (`spawnSurfaceHeight`), rounded to whole mm. Never fails to place `state`.
[[nodiscard]] PlayerState spawnOnSurface(GameMap const& map, PlayerState state);

/// \brief The orbit camera's pose for `world`, or nullopt.
/// \detail Nullopt unless `script.camera` is front, back, side or top, or when no agent has id
///   `script.camera_agent`. The pivot is that agent's capsule centre and the yaw its current view
///   yaw. With `d = distance_mm`, the eye's (right, forward, up) offset from the pivot is: front
///   (0, d, 0); back (0, -d, 0); side (d, 0, 0); top (0, -d / tan(k_camera_pitch_limit_rad), d), so
///   top looks at the pivot at the pitch limit with the agent's forward up the frame, its eye `d`
///   above the pivot. The pose looks at the pivot (`lookAtCameraPose`). `distance_mm` has no upper
///   limit. Pure.
/// \pre `script` came from `parseSceneArgs`.
[[nodiscard]] std::optional<CameraPose> sceneOrbitCameraPose(SceneScript const& script,
                                                             WorldState const& world);

/// \brief Writes `trace` to stdout for `"-"`, else to `path`, creating parent directories. Returns
///   false, with a line on stderr naming `tag` and the path, when the file cannot be written.
[[nodiscard]] bool writeSceneTrace(std::string const& tag, std::string const& path,
                                   std::string const& trace);
```

`buildSceneSetup`'s `\detail` gains: each `script.structures` entry is appended to the map after `--pole` and `--box`, in order, in the map's own `structure_style`; `slot` applies after spawn. Its `\detail` no longer names `classifyVolumeContact`. `sceneInputsForTick`'s `\detail` changes in two places: `--laser` decides from the slot the agent holds after this tick's switch (the requested `select_slot` where one is pending), so a first-tick switch to the large carrier does not press the laser; and `aimPointForTick`, when it wins over `aim_at`, sets `aim_target` to that point rounded to whole mm, leaving `view_yaw` and `view_pitch` as `inputForTick` gave them.

`tools/scene_viewer/scene_map.hpp`: `"flat"` is `flatGroundMap(k_scene_flat_half_cells)`, the 400 m floor at z = 0 mm.

`src/unbound/world/flat_map.hpp`:

```cpp
/// \brief A flat floor at z = 0 mm: `2 * half_cells + 1` grid points a side, 2000 mm apart, centred
///   on the origin, one layer with straight-up normals, no structures, no regions, region index
///   built. The default is the 16 m floor.
/// \pre half_cells > 0.
[[nodiscard]] GameMap flatGroundMap(int half_cells = 4);
```

`tools/scene_viewer/scene_fixtures.hpp` (new):

```cpp
/// \brief The `--scoreboard` rows: one present row per agent of `world` (name by
///   `botDisplayName` of its suit, its team, the agent id as a distinct score so the rows order
///   deterministically), then one absent row per team that has agents (`present == false`),
///   so the grey row is on the board. Empty `world`: empty. Pure.
[[nodiscard]] std::vector<ScoreRow> sceneScoreRows(WorldState const& world);

/// \brief The K/M prompt on a `width` x `height` screen at `now_ns`.
/// \detail Keys from `config`'s `bind_respawn` and `bind_map` (`bindingKeyLabel`,
///   `shell/hud_weapon_keys.hpp`); timer from
///   `app::deathPromptTimerText`; `visible = app::deathPromptVisible(blink, now_ns)`; rect from
///   `app::spawnButtonRect`. Pure.
/// \pre width > 0 && height > 0.
[[nodiscard]] DeathPromptView sceneDeathPrompt(SceneDeathPrompt const& prompt, bool blink,
                                               GameConfig const& config, int width, int height,
                                               std::int64_t now_ns);

/// \brief A canned live profile named `thread_name`: fixed frames, budget, scope rows and recent
///   frame times, independent of the clock, so two runs draw byte-identical shots. Pure.
[[nodiscard]] std::shared_ptr<profile::LiveProfile const> sceneLiveProfile(
    std::string const& thread_name);
```

`src/unbound/app/preview_overlays.hpp`:

```cpp
/// The controls the path tube predicts from, when they differ from `held`: `--predict`'s agent in
/// the scene viewer. nullopt: `held`. `held` stays the ego's, which every other overlay reads.
std::optional<PlayerControls> path_held;
```

`src/unbound/app/offscreen_renderer.hpp`:

```cpp
/// \brief Which backend `OffscreenRenderer::create` boots.
enum class OffscreenBackend { k_3d, k_2d };
/// \detail ... `create` returns null, after the same stderr line, when `backend` is not in this
///   build, as for any other failed step.
[[nodiscard]] static std::unique_ptr<OffscreenRenderer> create(
    std::string const& tag, GameMap const& map, int width, int height,
    OffscreenBackend backend = OffscreenBackend::k_3d);
```

`src/unbound/app/shell_panels.hpp`:

```cpp
/// \brief The kill-cam label and countdown's font size, as a multiple of the HUD font.
inline constexpr float k_killcam_label_font_scale = 1.5f;

/// \brief Draws `text` at `font_scale` times the HUD font, centred on (`centre_x`, `centre_y`) on
///   the foreground draw list.
/// \pre An ImGui frame is open.
void drawCentredText(std::string const& text, float font_scale, float centre_x, float centre_y,
                     ImU32 color);

/// \brief The kill-cam label (`killCamLabel`), horizontally centred on the main viewport,
///   `k_killcam_label_top_fraction` of its height from the top.
/// \pre An ImGui frame is open.
void drawKillCamLabel(std::string const& label);
```

`src/unbound/render/view_state.hpp`, on `HudState`:

```cpp
/// \brief The Player Debug tabs.
enum class DebugPanelTab : std::uint8_t { k_player, k_timing, k_controls };
/// The tab Player Debug forces open each frame; nullopt (the game) leaves the choice to ImGui.
std::optional<DebugPanelTab> debug_tab;
/// The Profile window opens expanded rather than collapsed. False in the game.
bool profile_expanded = false;
```

## Acceptance criteria

Cameras:
- For each suit, `--camera front|side|back|top` at the default distance shows the whole suit in frame at 1280x720 (art-critic batch).
- `side` shows a true profile, and `--do look:90,0@0` leaves it a profile of the turned suit.
- `--camera top --distance 400000` frames a whole map from above.
- `--distance` changes the picture at every value; no 20 m limit remains.
- `third_person_camera_yaw|pitch` and `position_pitch_rad` are gone from `src/`.

World and grammar:
- On the stage the ego stands on the pillar top at tick 0.
- `--spawn-xy` onto a structure stands the suit on it; a third value sets the feet z exactly.
- `--ego-team 0` builds a teamless ego; `--knowledge` then draws teamless corners and bars (P-VIS-05).
- `--slot` starts an agent on that slot for each suit; an empty slot keeps the default slot.
- `--agent arm=marker` works; unknown grenade tokens are rejected for `--grenade` and `grenade=`.
- `agents[0].weapons`, set after parsing, reaches the ego's loadout.
- A held laser with `aim_at` keeps `laser_mark` on a running agent after the warm-up.
- `--predict 1` no longer moves the ego's grapple aim.
- `--laser` plus a tick-0 switch to the large carrier leaves its dumb-fire latch off, for a heavy.

Loop and config:
- A rail beam fired between two shots appears in the later shot.
- A round that ends between two shots appears in the later shot through `ended_rounds`.
- `--trace` in `scene_viewer` writes the same format as `scene_trace`.
- `--verify-determinism` in `scene_viewer` exits 2.
- `--loadout 1` in a directory with no `active.cfg`, and in one naming a personal set, leaves the directory's file list and contents unchanged.

UI states, each at 1280x720 and 1920x1080 (art-critic batch):
- `--scoreboard` with a grey row.
- `--menu connecting --connect-seconds 8` shows the checklist.
- `--menu config --menu-advanced`.
- `--menu loadout --menu-focus arm --arm-item weapon` highlights the arm card.
- `--menu loadout --weapons ...` shows those weapons.
- `--death-prompt 2400`, and `--death-prompt ready`.
- `--killcam-label guy`.
- `--debug-panel --debug-tab timing --profile-fixture`, with the Profile window expanded.

Backend:
- `--backend 2d` writes a slice-view PNG at both sizes.
- `--backend 2d --menu map-select` writes the 2D bird's-eye.
- Without a display both exit 3.

Scripts:
- Every script's flags parse: see the check in Sequencing step 7.
- Each arm-railgun script that fires shows `event fire ... rail_slug` in its trace.
- The four new scenes exist and show what their headers claim.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

Do not test: exact framing or pixel content; tuning values; the stage's or fixture's literal numbers; `sceneLiveProfile`'s row contents beyond stability. Name relations: "the suit's capsule centre", not a height.

- **`parseSceneArgs`.** For each new flag: one valid form; each error string in the sketch verbatim; each "needs" pairing rejected in both argv orders. `--ego-team`: 0 and 4 accepted, 5 and -1 rejected. `--slot`: 0 and 5 accepted, 6 rejected. `--spawn-xy`: two and three values accepted, one and four rejected. `--structure`: box and wedge; with and without yaw; repeated keeps order; unknown kind, five values, zero half extent rejected. `aim_point`: valid, two coordinates rejected, `<i>:` prefix. `--grenade` and `grenade=`: a real pair accepted; a bad chassis alone and a bad payload alone each rejected. `--agent arm=marker` sets the marker. `--camera side --backend 2d` is rejected in both orders; `--backend 2d` alone is accepted.
- **`aimPointForTick`.** No action: nullopt. Before `at_ms`: nullopt. After: the point. Two points: latest wins, independent of `--do` order. Other agents' actions are ignored.
- **`sceneOrbitCameraPose`.** Non-orbit cameras: nullopt. Absent `camera_agent`: nullopt. For each of the four cameras, each suit, yaw 0 and a turned yaw: the eye is at `distance_mm` from the capsule centre within rounding, except top, whose distance is at least `distance_mm`; the pose's forward ray passes through the capsule centre within 1 mm. Front and back eyes are opposite across the pivot; side is perpendicular to the agent's forward. A second agent via `--camera-agent` moves the pivot. A distance well past 20 m is honoured.
- **`spawnOnSurface`, `buildSceneSetup`.** On `viewerStageMap` the ego's feet equal `spawnSurfaceHeight` at the origin. A structure-topped column equals that height on a map fixture. `--spawn-xy` z wins over `--spawn air`. `slot` applies for each suit; an empty slot keeps `defaultSpawnSlot`. Each `structures` entry reaches `map.structures` in order with its kind, centre, half extents and yaw, after `--box`.
- **`resolveLoadout`.** `agents[0].weapons` mutated after parsing reaches the loadout. `grenade` nullopt keeps the throwable; set replaces it. Strengthen the existing two-agent test, which passes on a weak assertion.
- **`sceneInputsForTick`.** With `--laser`, a heavy, and `switch:<large>@0`: after stepping several ticks, `large_laser_off` is false; a plain slot still holds the laser. With a winning `aim_point`: `aim_target` equals the rounded point and the view equals the scripted look. `aim_at` after it wins back. Tie goes to `aim_at`.
- **Laser on a mover (smoke, through `stepScene`).** `--map flat --ego-team 1 --suit medium --laser --agent suit=light,team=2,x=20000,y=-6000 --do aim_at:1@0,1:move:l:2000@0`: past the warm-up, `laser_mark` equals agent 1 on every tick of the run.
- **Thrown flag (smoke).** `--map flat --flags --do throw@100 --until 2500`: the flag passes through `k_flying` then `k_dropped`, and no grabbed event follows.
- **`loadSceneConfig`.** All-default script: reads nothing, returns `GameConfig{}`-equal loadouts, in a directory with no files. Saved loadout: with `UNBOUND_CONFIG_DIR` at a temp dir holding `default.*` files, an `active.cfg` and a personal set: the default set's loadout is read, the personal one ignored, and the directory listing and every file's bytes are unchanged.
- **`writeSceneTrace`.** A nested path is created and holds the text; an unwritable path returns false.
- **`flatGroundMap`.** Default equals the 16 m floor. A larger `half_cells` extends by the relation `2 * half_cells * 2 m`, height 0 throughout. `resolveSceneMap("flat")` spans at least 400 m. `half_cells <= 0` is out of contract.
- **`sceneScoreRows`.** Empty world: empty. N agents on two teams: N present rows, one absent row per team, each row's team matches its agent.
- **`sceneDeathPrompt`.** Ready and timed read the `deathPromptTimerText` of those inputs. `blink` false is always visible; `blink` true differs across consecutive half periods. The rect equals `spawnButtonRect`.
- **`sceneLiveProfile`.** Two calls compare equal; the name is the argument; `drawProfilePanel`'s gate would open (non-null).
- **`PreviewOverlayInputs::path_held`.** A `path_held` with a different `aim_target` from `held` leaves `grapple_aim` that of `held`, while the tube predicts from `path_held`.
- **`scene_viewer_smoke_test`.** `--verify-determinism` exits 2 without a GPU. With a GPU, skipped otherwise: `--trace <path>` writes a file; `--backend 2d` writes a PNG; `--camera front --distance 40000` differs from `--distance 4000` byte-wise.
- **Smoke, end to end.** `--map flat --suit heavy --ego-team 0 --slot 4 --agent suit=light,team=2,x=5000 --camera top --do aim_at:1@0 --laser --knowledge --trace - --until 300` runs through `scene_trace` with exit 0.
- `scene_map_test.cc`: remove the inline comment (issue 26-10-19-12 (c)). Existing tests that pinned the 16 m `--map flat` or the old `spawnOnSurface` follow the new contract.

## Playtest steps

No game behaviour changes, so the game needs no new step. The moved kill-cam label draws as before.

Orchestrator, outside the sandbox, with the art critic. Correct, wrong and over-corrected each:
- `--backend 2d` at 1280x720: slice view with capsules and terrain. Wrong: black frame (hidden-window readback fails on the 2D backend: tell the developer; do not patch around it). Over: a 3D frame.
- A full run of `tools/scene_viewer/scenes/*.sh`: wall time. Wrong: a scene takes minutes because every tick renders. Report the slowest; the developer decides.
- Each new scene against its P-step.

When the plan lands, the orchestrator rewrites these PLAYTEST sentences: P-VIS-04 and P-VIS-05 lose "Not photographed"; P-HUD-01's "viewer has no 2D picture" and P-MAP-22's "unphotographed" notes go, for whatever the batch actually confirmed. A step the batch proves entirely is deleted.

## Sequencing

Commit per step; each step builds and passes `tools/run_tests.sh`. Steps touch `render/hud`, `render/view_state`, `render/view_cameras`, `shell/frame_scene`, `app/main`, `app/preview_overlays`: do not run beside a plan on those files.

1. **Grammar.** `scene_script.*`: `k_scene_tick_ms` replacing the three copies, new enums and fields, `--ego-team`, `--slot`, `--spawn-xy` z, `arm=marker`, strict tokens, `aim_point` parsing, `aimPointForTick`, the "needs" checks, jet and dash docs. Fields no consumer reads yet are allowed for this step.
2. **Runner.** `spawnOnSurface`; `resolveLoadout` one path; `slot`; `structures`; `aim_point` and the laser slot in `sceneInputsForTick`; `sceneOrbitCameraPose`; `sceneConfigDir`, `loadSceneConfig`, `writeSceneTrace`; `flatGroundMap` and `resolveSceneMap`; both binaries call the shared config loader.
3. **Viewer loop.** Orbit poses through `camera_override` with the last-pose hold; render every tick; `RoundLedger`; `--trace`; `--verify-determinism` refusal; `path_held` in `app/preview_overlays`.
4. **Fixtures.** `scene_fixtures` target; `HudState::debug_tab`, `profile_expanded` and `hud.cpp`; `drawKillCamLabel` move; every UI flag in `scene_viewer.cpp`; `--weapons` on the loadout screen.
5. **2D.** `OffscreenBackend`, BUILD `select`, `--backend` in the viewer.
6. **Dead path.** Delete `third_person_camera_yaw|pitch`, `position_pitch_rad`, `CameraPlan`'s fixed fields, the wheel call. `frame_scene_test.cc` and `view_cameras_test.cc` follow the API. Remove every code link of a closing issue.
7. **Scripts.** Prove a script's flags parse without a display by swapping the binary:
   `sed 's#bazel-bin/tools/scene_viewer/scene_viewer#bazel-bin/tools/scene_viewer/scene_trace#g' tools/scene_viewer/scenes/<name>.sh | bash`
   (`scene_trace` writes nothing without `--trace`; scripts that name `$V` follow the same swap.)
   - Add `--map flat` to these 29: `anatomy_a_undersuit body_a_three_suits boom_blaster_a_fire color_b_grenade_payloads color_c_overcharge color_d_mines death_debris_a_blast_kill deep_plates_b_lineup hover_mine_d_two_side_by_side hurt_ring_a_left_chaingun hurt_ring_b_shock_behind hurt_ring_c_view_turned_top hurt_ring_d_sustained_burst mannequin_a_lineup marker_fix_a_beam_rests_on_enemy shield_flash_a_t0 shield_flash_b_t200ms shield_flash_c_t700ms shield_flash_d_regen_no_shell shock_lance_a suit_mesh_a_three_suits suit_mesh_d_death suit_shading_b_flying trace_a_two_agents trace_b_shuriken_hit trace_c_impaler_burst trace_d_kinetic_conc trace_e_shock_drop trace_f_mine_alert`.
   - Retime the three arm-railgun scripts that never fire: `arm_b_railgun_fire_third_person`, `arm_i_railgun_beam_hold_then_fade_side`, `color_a_rail_vs_mortar`. Fire 600 ms after the switch, the time `arm_c`, `arm_g` and `arm_h` use, and move each `--at` list after the new fire time. Run those six through `scene_trace --trace -` and confirm `event fire ... rail_slug`. (`arm_base_b`, `arm_layout_b` and `arm_mesh_b` pose only, despite the names; leave them.)
   - Issue 26-09-16-07: `weapons_h_impaler_l_burst.sh` (camera along the spin axis, a shot with two bolts in the air, add the S silhouette); `weapons_g_shuriken_l_flight.sh` (add `look:` so the round flies level; correct its range comment against a trace); `weapons_j_chaingun_m_tracer_third.sh` and `weapons_i_chaingun_m_tracer_side.sh` (re-aim, side at 4 m, 1080p, `--map flat` for a stream).
   - Issue 26-09-08-02: `ski_board_b_wall_lock.sh` (keep the camera outside the box, frame the box in the rising shots). New `ski_board_c_rising_wall.sh` with a `--structure wedge:...` and a long `--structure box:...`. New `ski_board_d_half_pipe.sh` on `--map skatepark`, coordinates from `maps/skatepark_source/`. A chaingun L mark shot on `rolling_hills` at 600-900 m.
   - Issue 26-09-03-18: new `flag_c_thrown.sh`, `--map flat --flags --do throw@100`, shots in flight and at rest.
   - New P-step scenes, headers stating the step: `vis_a_laser_track.sh` (P-VIS-04: the smoke line above with `--hud default --knowledge`), `vis_b_teamless.sh` (P-VIS-05: `--ego-team 0 --knowledge --hud default`, team-0 agents at 5 m, 18 m and 40 m), `map_a_skatepark_towers.sh` (P-MAP-22: `--camera free` at a flag in the tunnel looking up, on the roof looking down, and a drop down the shaft with `--spawn-xy x,y,z`; coordinates from `maps/skatepark_source/`), `hud_a_minimap.sh` (P-HUD-01: minimap at `size=360,360`, `size=90,90`, `range=200`, `range=0`, through a `--hud` file the script writes under its `$out`, then `--backend 2d`).
   - Update each changed script's header where its claim changed. A `--distance` that framed through the old rig may need adjusting; the art-critic batch is the judge.

The tester works after step 7, from the headers. The orchestrator updates STATUS ("Scene viewer": `--map flat` is 400 m; new flags point at the grammar), MAP (`scene_fixtures`, 2D offscreen, `drawKillCamLabel`, `flat_map`), and PLAYTEST.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time): no sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
