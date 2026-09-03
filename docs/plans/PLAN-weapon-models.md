# PLAN-weapon-models: box mockups held and holstered, and a scene viewer for agents

Status: in-progress (Phase A coder live since 2026-09-03 from main `c49a45e`, alongside PLAN-hud-layout; A.1 main.cpp factor-out ordered last. Phase B after PLAN-inventory-system merges)
Backlog source: docs/backlog/add-weapon-model-mockups.md
Concept sources: `csvs/unbound - armors - public summary.csv` rows "arm array — in pairs of two, orthogonal to spine ... the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it and pull the trigger", "side arm — is attached to right arm with some mechanic that can snap it into the right hand at any time"; `csvs/unbound - hud.csv` row "colors — weapons can be shown emitting their 'size' (s/m/l) or their carriers etc."; `docs/GUIDELINES.md` "Use the game's built-in screenshot key ... to capture visual state for review"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two things. **Phase A** gives every later visual plan an eye: a `scene_viewer` binary that boots the 3D renderer on a scripted scene (one suit on a plane, a chosen camera), fires scripted inputs at scripted times, and writes screenshots at scripted times — so an agent can look at what it built without a human at the keyboard. **Phase B** uses it to add the first weapon models: one coloured box per weapon, held in front of and below the eye when in hand (so it shows in first person too), stacked on the back when holstered, and — the part that matters for feel — **projectiles leave the held box's muzzle**, in the sim.

## Scope

- In (A): `//tools/scene_viewer` — CLI, scene script, deterministic stepping of one agent through `stepWorld` with scripted commands, the same frame-scene build the app uses, PNG output through the existing screenshot path; a `FrameScene` builder factored out of `main.cpp` if it is not already a leaf.
- In (B): `physics/weapon_pose.hpp` (held/holstered box pose + muzzle point, trig-free, from the suit's capsule and the aim); `spawnFiredProjectile` (and the thrown/pellet paths) spawning at the muzzle; `EntityRenderer::addOrientedBox` (a rotated-instance path); `render/visuals.hpp` `weaponColor(WeaponType)`; the boxes drawn in 3D (held + holstered, first and third person) and in 2D (a rectangle at the held pose, holstered ones on the back); the melee slot's box too (when PLAN-melee-slot lands, it just is a box on the back / in hand).
- Out: real meshes, animation (the switch is instantaneous: the box is either at the held pose or the back pose; a tween is a follow-up), the arm's grenade box (the arm is the "hand"; no box), reload animation, muzzle flash, the 2D path's holster stacking beyond a row of small rectangles.

## Current state

- `render3d/entity_renderer.hpp`: `addCapsule(suit_index, feet_pos, color)`, `addTranslucentCapsule`, `addSphere`, `addTranslucentSphere`, `addGhostShell` — **uniform-scale instances only** (ISSUES "EntityRenderer is uniform-scale only (normals)"); `render3d/primitives.hpp` mesh builders (sphere, capsule, `buildBillboardQuad` unused); `render3d/structure_mesh` builds static boxes for map structures (not instanced per frame). `render3d/camera3d.hpp` conventions (y-up NDC, etc.); `app/view_cameras.hpp` `firstPersonEyeHeightMm(suit)` (capsule height − `k_first_eye_offset_mm`), first/third-person cameras; `app/suit_render.hpp` capsule colours/sizes; `app/entity_effects.hpp` per-agent effects (plume, ski glow).
- `render/renderer.cpp` (2D): `drawCapsule`, `drawPlayer`, `drawBottomCapGlow`.
- `render/visuals.hpp`: `teamColor`, per-`ProjectileKind` colours (chaingun round, disc, grenade, mortar, test ball) — the one palette.
- `physics/projectile.cpp` `spawnFiredProjectile`: direction from `aim_target − capsule centre`, spawn point from `capsuleSurfacePointFromCenter` (the capsule surface along the aim), `launch_velocity = velocity + dir * launch_speed`; after PLAN-inventory-system: `pellet_index`, `weaponSpec`, `currentWeapon(state)`; PLAN-arm-weapon's `spawnThrownProjectile` shares the helper.
- `physics/state.hpp` `PlayerState{position (feet), velocity, suit_type, weapons[5], current_slot, ...}`; `PlayerInputState{aim_target, view_yaw, view_pitch, ...}`; the sim never reads camera state.
- `render_api/renderer.hpp`: abstract `Renderer` (`beginFrame`, `drawFrame(FrameScene, HudState)`, ...); `FrameScene` is built in `main.cpp` from the published world/view each frame; `render_api/screenshot.hpp` `ScreenshotPixels` read back by the backend; `app/screenshot_writer.hpp` `saveScreenshot(pixels, dir)` writes PNG; `render3d/gpu_context.hpp` `GpuContext(SDL_Window*)` needs a real window.
- `app/cli_args.hpp` parses the client/server argv (dependency-free); `app:session` holds `makeSpawnState`, `publishWorld`, `LocalPlayerView`.
- Bazel: `//src/unbound/app:main` links both backends via the `backend` flag; `tools/` holds host tools (`shaders/embed`, `map_compile` under `world`).

## Design

### Phase A — `//tools/scene_viewer`

A `cc_binary` under `tools/scene_viewer/` depending on `app:session` (world/step/spawn), `app` leaves (`view_cameras`, `suit_render`, `entity_effects`, the frame-scene builder), `render3d:renderer3d`, `render_api`, `app:screenshot_writer`, `platform:paths`, `physics`, `world`, `config`. It never links the net or serve packages.

CLI (all optional but `--out`):
```
scene_viewer --out <dir> [--map <name>|flat] [--suit light|medium|heavy] [--loadout <1..9>|default]
             [--camera front|side|back|top|first|third] [--distance <mm>] [--size <w>x<h>]
             [--at <ms>[,<ms>...]] [--do <action>@<ms>[,<action>@<ms>...]]
actions: fire | fire_hold:<ms> | switch:<slot> | throw | throw_hold:<ms> | jet:<ms> | jump | ski:<ms> | move:<f|b|l|r>:<ms> | look:<yaw_deg>,<pitch_deg>
```
- `flat` map = the test fixture plane (`testing/map_fixtures.hpp`), else `maps/<name>.fpsmap` via `resolveRuntimePath`.
- The tool builds one agent with `makeSpawnState` at the origin (or the map's first spawn point), then runs `stepWorld` at 100 Hz from `t = 0` to the last `--at`/`--do` time, translating actions into `PlayerInputState` commands on the ticks they cover (edges on the first tick), rendering a frame after **every** tick whose time is listed in `--at` and writing `<out>/<ms>.png` via `saveScreenshot`. Camera: `front`/`side`/`back`/`top` orbit the agent at `--distance` (default 4000 mm) using the third-person camera math with a fixed yaw; `first`/`third` use the app's own cameras. Window: a real SDL window of `--size` (default 1280×720), shown (SDL_GPU needs a swapchain; hidden windows are not relied on), closed after the last shot. Exit code 0; 2 on a bad argument (message names it); 3 on a GPU/window failure.
- The frame-scene build: if `main.cpp` builds `FrameScene` inline, factor it into `app/frame_scene.hpp` `buildFrameScene(world, view, config, ...)` (a pure-ish leaf; `main.cpp` calls it — this also serves GUIDELINES "the main loop shall be only minimal orchestration"). The tool calls the same function, so what it renders is what the game renders.
- Determinism: fixed `--at` times, fixed tick stepping, no wall clock in the scene (the frame's time is the tick's), so two runs give identical PNGs — the test contract pins that.

### Phase B — the boxes

**Poses** (`physics/weapon_pose.hpp`, `physics:types`; no trig, no render types):
```cpp
struct WeaponBoxPose { Vec3<Length> center; Vec3<double> forward, right, up; Vec3<Length> half_extents; };
/// \brief Box half extents per slot category: s (60,60,200), m (70,70,260), l (80,80,320), sidearm (40,40,120),
///   melee (30,30,300) mm -- (half_width, half_height, half_length); loose seeds.
[[nodiscard]] constexpr Vec3<Length> weaponBoxHalfExtents(SlotCategory slot);
/// \brief The held pose: the box in front of and below the eye, to the right, aligned with the aim.
/// \pre `aim_dir` is a unit vector (the sim's launch direction). \detail eye = feet + eyeHeightMm(suit);
///   right = normalize(aim_dir x world_up) (world x when aim_dir is vertical); up = right x aim_dir;
///   center = eye + aim_dir * k_held_forward_mm + right * k_held_right_mm - up * k_held_down_mm + aim_dir * half_length.
///   Pure; the same numbers for every caller (sim and both renderers).
[[nodiscard]] WeaponBoxPose heldWeaponPose(PlayerState const& state, Vec3<double> const& aim_dir);
/// \brief The muzzle: the held box's front-face centre (center + forward * half_length). This is where a fired
///   round spawns. Pure.
[[nodiscard]] Vec3<Length> muzzlePoint(PlayerState const& state, Vec3<double> const& aim_dir);
/// \brief The holstered pose of inventory slot `slot` on the back: vertical boxes side by side behind the capsule
///   (yaw from `heading_dir`, the horizontal part of the aim), slot order left to right, k_none draws nothing.
[[nodiscard]] WeaponBoxPose holsteredWeaponPose(PlayerState const& state, Vec3<double> const& heading_dir, InventorySlot slot);
```
`eyeHeightMm(SuitType)` moves from `app/view_cameras.hpp` into `physics/suit.hpp` (`k_first_eye_offset_mm` with it); `view_cameras` calls the suit's (one source). Numbers: `k_held_forward_mm = 300`, `k_held_right_mm = 220`, `k_held_down_mm = 260` (below the eye so the box is in the lower-right of the first-person view; seeds), back offset `radius + 60 mm`, holster spacing 100 mm.

**Sim**: `spawnFiredProjectile` (and the shared helper the thrown/pellet paths use) spawns at `muzzlePoint(state, dir)` instead of `capsuleSurfacePointFromCenter` for every weapon **except the arm** (thrown from the capsule surface as today: it is the hand). The owner-collision grace already prevents the round from hitting its firer at the muzzle. The aim direction itself is unchanged (still `aim_target − capsule centre`), so where you aim is where the round goes; only the start point moves. `FireEvent.position` therefore reports the muzzle, which is what remote reconstruction and sounds want.

**Render**: `EntityRenderer::addOrientedBox(center_mm, half_extents_mm, forward, right, up, color)` — the box mesh from `primitives.hpp` (add `buildBoxMesh` if none is instanceable) instanced with a full 3×3 basis in the per-instance transform (today's path passes position + uniform scale; the instance struct gains the basis, the vertex shader applies it and its inverse-transpose to normals — the "uniform-scale only" limitation is lifted for this one primitive; capsules/spheres keep the cheap path). `render/visuals.hpp` gains `weaponColor(WeaponType)`: chaingun s/m/l yellow (three brightness steps), disc launcher s/m/l blue, grenade launcher s/m/l green, mortar dark red, pistol grey, shotgun brown, thumper olive, melee white, test ball red (data table; the hud CSV's "emit their size" is the brightness step). 3D: for every agent with a body: the held box (`heldWeaponPose` with the agent's aim direction — the ego's from its input, a remote agent's from its `view_yaw/pitch` in the view) and one holstered box per occupied non-current slot; drawn in first person too (the held box sits inside the frustum by construction). 2D: the held box as a rotated rectangle in the slice plane at the held pose's projection; holstered ones as small stacked rectangles behind the capsule.

### Public API sketch (beyond the above)

```cpp
// render3d/entity_renderer.hpp
/// \brief An oriented box instance: `forward/right/up` an orthonormal basis (pre: unit, right-handed), half extents
///   along (right, up, forward). Lit like the capsules; opaque.
void addOrientedBox(Vec3 const& center_mm, Vec3 const& half_extents_mm, Vec3 const& forward, Vec3 const& right, Vec3 const& up, SDL_FColor const& color);

// render/visuals.hpp
[[nodiscard]] constexpr RenderColor weaponColor(WeaponType type);

// tools/scene_viewer/scene_script.hpp (pure, tested)
struct SceneAction { enum class Kind { k_fire, k_fire_hold, k_switch, k_throw, k_throw_hold, k_jet, k_jump, k_ski, k_move, k_look } kind; std::int64_t at_ms; std::int64_t duration_ms; int slot; char move_dir; double yaw_deg, pitch_deg; };
struct SceneScript { std::vector<std::int64_t> shots_ms; std::vector<SceneAction> actions; /* + the scene options */ };
/// \brief Parses argv into a script; returns an error string naming the bad argument otherwise.
[[nodiscard]] std::variant<SceneScript, std::string> parseSceneArgs(std::vector<std::string_view> const& args);
/// \brief The PlayerInputState for tick `tick` under the script (edges on an action's first tick, levels for its
///   duration, look angles latest-wins). Pure.
[[nodiscard]] PlayerInputState inputForTick(SceneScript const& script, std::int64_t tick);
```

### Numbers

| item | value | source |
|---|---|---|
| box half extents s/m/l/sa/melee | see `weaponBoxHalfExtents` | seeds |
| held forward/right/down | 300 / 220 / 260 mm | seeds (first-person lower-right) |
| holster back offset / spacing | radius + 60 / 100 mm | seeds |
| viewer defaults | 1280×720, 4000 mm | engineering |
| colours | `weaponColor` table | hud CSV "emit their size" |

## Acceptance criteria

- A: `bazel run //tools/scene_viewer -- --out $TMPDIR/s --suit light --camera front --at 0,500 --do fire@100` writes `0.png` and `500.png`; `parseSceneArgs` / `inputForTick` are pure and tested; the frame-scene build is a leaf shared with `main.cpp`; two runs of the same script produce byte-identical PNGs.
- B: `weapon_pose.hpp` as sketched; `eyeHeightMm` lives in `suit.hpp`; every non-arm spawn uses `muzzlePoint`; `addOrientedBox` renders a lit box with correct normals under rotation; `weaponColor` table; both backends draw held + holstered boxes; first person shows the held box.
- `bazel test //...` green; `replay_test` green (spawn positions changed deterministically — the replay fixture's expected values are regenerated once, called out in the commit); no inline comments; Doxygen on every new declaration.

## Test contract

Must not be tested: pixel colours, the seeds, ImGui.

- **`parseSceneArgs`**: the example above parses (2 shots, 1 action at 100 ms); `--at` unsorted → sorted ascending; `--do fire_hold:300@100` → duration 300; `--do switch:9@0` → error naming `switch`; `--camera sideways` → error; missing `--out` → error; `--size 0x0` → error.
- **`inputForTick`**: `fire@100` → `fire_pressed` on tick 10 only, `fire_held` on tick 10 only; `fire_hold:300@100` → `fire_held` ticks 10..39, `fire_pressed` tick 10; `jet:200@50` → `jet_held` ticks 5..24; `look:90,0@0` → `view_yaw == 16384` from tick 0 onward; `switch:2@0` → `desired_slot == 2` from tick 0.
- **`weaponBoxHalfExtents`**: monotonic s < m < l in every component.
- **`heldWeaponPose` / `muzzlePoint`** (Light at origin, aim +x): `right == (0,-1,0)`, `up == (0,0,1)`; centre x = 300 + half_length, y = −220, z = eye − 260; muzzle = centre + (half_length, 0, 0); aim −x mirrors y; vertical aim (0,0,1) uses world x as right and does not NaN; muzzle is outside the capsule (distance from the capsule axis > radius) for every suit and the six axis-aligned aims.
- **`holsteredWeaponPose`**: slots 1..4 have distinct centres behind the capsule (`dot(centre − capsule_centre, heading) < 0`), all with `forward == world_up`.
- **spawn**: `spawnFiredProjectile` position `== muzzlePoint(state, dir)` (within 1 mm) for a disc; a shotgun's six pellets all start at the muzzle; the arm's throw still starts on the capsule surface; direction unchanged versus before (assert the launch velocity direction equals `normalize(aim_target − capsule centre)`).
- **`addOrientedBox`**: a `renderer_test`-style check that adding one box produces one instance with the given basis (or, if instances are opaque, that the frame renders without a validation error under the existing GPU test harness — coder states which).
- **replay**: `replay_test` passes with regenerated expectations; determinism of a fired round's spawn across two runs.
- **smoke**: `scene_viewer` run from a test (`sh_test` with a `data` dep on the binary) on `--at 0` writes `0.png` with a non-zero size — skipped with a message when no GPU/display is available (`SDL_Init` video failure → exit 3 → the test marks itself skipped, not failed).

## Playtest steps

1. `bazel run //tools/scene_viewer -- --out /tmp/s --suit heavy --camera front --at 0,250,600 --do switch:4@0,fire@200`: `0.png` shows a Heavy holding the mortar box (dark red) with the other boxes on its back; `250.png` shows a mortar shell just in front of the box; `600.png` shows it in flight. Repeat with `--camera first`: the held box sits in the lower right of the frame.
2. In game, first person: the held box is visible lower-right; switch slots: the boxes swap instantly (held ↔ back). Third person: the same on your own back.
3. Fire every weapon: the round starts at the box's front, not the chest. Chaingun tracers begin at the box. The arm's grenade still leaves from the body.
4. Two machines: the joiner sees your held box pointing where you look, and your rounds leaving it.
5. 2D backend (X): a rotated rectangle at the hand, small rectangles behind the capsule.

## Sequencing

1. A: `tools/scene_viewer/scene_script.hpp/.cpp` + tests; factor `buildFrameScene` out of `main.cpp` (behaviour-neutral, `./play` unchanged). Build + test.
2. A: `scene_viewer.cpp` (window, GPU, loop, screenshots); `sh_test` smoke. `bazel run` check.
3. B: `weapon_pose.hpp` + `eyeHeightMm` move + tests. Build.
4. B: spawn at the muzzle; regenerate `replay_test` expectations; test.
5. B: `addOrientedBox` (instance basis + shader); `weaponColor`; 3D held/holstered draw; 2D draw. Use the viewer from step 2 to check (`--at 0 --camera front/first`). `bazel test //...`.
6. Tester finishes the contract.

Phase A is disjoint from every other plan except `main.cpp` (one factor-out; do it first, small commit). Phase B touches `physics/projectile.cpp`, `suit.hpp`, `render3d`, `render`, `visuals.hpp`: after PLAN-inventory-system merges; not alongside PLAN-melee-slot (2D/3D effect files) — either order; parallel with PLAN-hud-layout except the `main.cpp` factor-out (do A.1 before hud-layout starts, or after it merges).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (seeds marked).
- [x] No new dependency edge violates MAP.md; no include cycle (`weapon_pose.hpp` in `physics:types` depends on `suit.hpp`, `loadout.hpp`, `core`; the tool depends on `app` + `render3d`, like `main`).
- [x] Simulation invariants in GUIDELINES.md hold (the muzzle is a pure function of state + aim; no camera state enters the sim — the eye height is a suit constant).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not verifiable by the planner: whether SDL_GPU on this box renders into a window that is created and destroyed within a second without a visible flash (cosmetic); whether the per-instance transform is a struct the shader can grow by a basis without a layout change elsewhere (the coder reads `entity_renderer.cpp` and the entity shaders; a separate `box_instance` pipeline is the fallback).
