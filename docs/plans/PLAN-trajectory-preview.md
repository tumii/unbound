# PLAN-trajectory-preview: the 2 s trajectory tube (C) and the marker laser (V)

Status: ready
High pair: no (a pure preview package over `step()`, two render primitives and shell wiring; no sim or wire change)
Backlog source: `docs/backlog/add-predictors-views.md`, verbatim:
```
Add the following feature:
  * drawer that shows a players trajectory if they do not change their key pressed.
    * default to C
    * shown as transparent capsule tube
    * trajectory length: 2s
  * marker laserpointer added
    * fires from left-hand fireposition, no "gun" or anything else there, just the beam in player effect color
    * if the beam hits a player, its forward trajectory is shown (the one implemented above)

  * Note: the drawer may be used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)
```
Concept sources: `csvs/unbound - armors - public summary.csv` row `,targeting laser,"wrist mounted on left arm, thus also available at any time, even when holding any weapon (they are stabilized by the utility arms anyhow)"`; `csvs/unbound - gunplay.csv` rows `,targeting-laser,"also always available, lot of uses, see below"` and `,idea,"marking enemies helps your team in positioning, focus fire etc. (marked enemies are visible on minimap for like 2[s])"`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player can see where the current keys will carry them in the next 2 s. They can also point a wrist laser at another player and see where that player is heading. This makes movement readable, which matters in a skiing/jetting game where a route is committed seconds ahead. It is also a physics debugging instrument: the scene viewer can show a scripted agent's predicted path from any camera and compare it with the path the sim really takes. The laser is the first, local-only step of the CSV's targeting laser.

## Decisions taken with the developer (2026-09-28)

- **The laser is local only.** Only the lasering player sees the beam and the target's path; nothing goes over the wire. The CSV's team marking and "bearer visible" are a later sim feature.
- **The lasered player's held keys are inferred from their state**, because a client does not know remote inputs:
  - jet held ⇔ `body.jetting`;
  - ski held ⇔ `body.skiing`;
  - attach held ⇔ `structure_supported || wall_supported`;
  - no direction keys, `thrust_z` 0, view from `look`.

  The path is wrong whenever the target strafes or thrusts; that is accepted.
- **Both keys hold by default**: C (`bind_trajectory_preview`) shows the own path while held, and V (`bind_marker_laser`) shines the laser while held. Two input booleans, `trajectory_preview_toggle` and `marker_laser_toggle` (default `false`), turn each into a press-to-toggle.
- The draft's scene-viewer note is in scope: it is how the art critic and the developer see the feature, and it is the debugging use the draft names.

## Scope

- In:
  1. `predictTrajectory`: steps one agent with fixed held controls for 2 s through the real `step()` against the map and deployable solids.
  2. `inferHeldControls`: the held controls of an agent whose input is unknown.
  3. `castMarkerLaser`: the first agent capsule or solid along the eye ray, within range.
  4. `markerLaserOrigin`: the laser's origin, the right-hand firing position mirrored to the left hand.
  5. In play, while C is active and the ego has a body, the ego's path draws as a translucent tube of the suit's capsule radius along its capsule centre. The held controls are the frame's own sampled controls.
  6. In play, while V is active and the ego has a body, a beam in the ego's effect colour runs from the left-hand origin to the laser's end point. If it ends on an agent, that agent's inferred path draws as a tube.
  7. Two bindings and two toggle booleans (input domain), default config, browser panel and in-game config menu, through the existing field table.
  8. Scene viewer: `--predict <i>` draws agent i's path from its scripted controls every frame, and `--laser` turns the ego's laser on for the whole run.
- Out (non-goals, follow-ups; do not add):
  - Networking the laser, marking on the minimap, team visibility of marks, aim assist.
  - Drawing in the 2D backend (it ignores both new `FrameScene` fields).
  - Paths for spectators or the follow camera.
  - Any change to remote-agent prediction in `GameClient`.
  - The laser stopping at deployables (it passes through them).
  - A ghost capsule at the path's end.
  - Tutorial key-picker entries for the two keys.
  - Projectile trajectory preview (CSV `training` row).

## Current state

- `src/unbound/physics/physics_world.hpp` `step(prev, AgentInput, now, map, constraint, solids, mines)` is pure. It is the kernel `stepWorld` runs per agent. `AgentInput(PlayerControls, …)` with `PlayerIntents{}` decides with no edges.
- `src/unbound/physics/deployable_step.hpp` `worldSolids(map, deployables)` gives map structures followed by deployable solids (`:sim`).
- `src/unbound/physics/suit.hpp` `suitCapsule(t)` gives `Capsule{radius, height − 2·radius}`. `suit::describe(t).height` is the capsule height. `body.position` is the feet.
- `src/unbound/physics/weapon_pose.hpp` (`:types`, header-only):
  - `eyePoint(state)`, `aimDirFromViewAngles(state)`, `firingPoint(state, aim_dir, mount)`.
  - `detail::aimBasis`.
  - `FiringMount::k_hand` is the right-hand position (`unbound/modelling/suit/suit_geometry.hpp`).
  - `mirroredAcrossRight` is in `unbound/modelling/frame_offset.hpp`.
- `src/unbound/world/jet_clearance.hpp` `clearanceAlong(map, start, dir, range, step, probe)` marches to the first solid sample (terrain, regions, structures).
- `src/unbound/physics/state.hpp`: `AgentBody::jetting`, `skiing`, `structure_supported`, `wall_supported`; `AgentLook{view_yaw, view_pitch}`.
- `src/unbound/render/entity_renderer.hpp`: `addTranslucentOrientedCylinder`, `addTranslucentSphere`, `addOrientedCylinder`. `render/entity_effects.hpp` `addGrappleLine` has the screen-space-width cylinder rule (`k_grapple_line_target_px`, min camera distance).
- `src/unbound/render/renderer_api.hpp` `FrameScene`: `ego`, `ego_has_body`, `ego_effect_color`, `agents`. `main.cpp`-owned overlays such as `spawn_markers` and `course_markers` are set after `buildFrameScene`.
- `src/unbound/input/keymap.hpp` `InputAction` holds the actions. Shell-only hold keys follow `k_fov_hold_in` (`config/game_config.hpp` `Binding`, `game_config_fields.cpp` `BindingField`, `main.cpp` `resolveAction`, `app/fov_input.hpp`).
- The keys C and V are unused by every binding and hard-coded key. The only overlap is the F5 debug fly camera, which reads C as "down" (`renderer3d_impl.cpp`). That is accepted, because the fly camera is a debug mode.
- `tools/scene_viewer/scene_script.hpp` `parseSceneArgs`, `SceneScript`, `inputForTick`/`sceneInputsForTick`; `scene_runner.hpp` steps the world.

## Design

### New package `src/unbound/preview` (target `:preview`)

It depends on `physics` (`:sim` and `:types`), `world`, `core` and `//unbound/common`. It is headless and pure, and SDL-free.
- `preview/trajectory.hpp`: `predictTrajectory`, `inferHeldControls` and their constants.
- `preview/marker_laser.hpp`: `castMarkerLaser` and its constants.

New allowed edges in `scripts/dependency_rules.txt`: `preview -> common`, `preview -> core`, `preview -> physics`, `preview -> world`, `tools/scene_viewer -> preview`. `app -> *` already covers the app. Nothing in `render` depends on `preview`. MAP.md gets a `### preview` section (orchestrator).

### Physics addition (`:types`, header-only)

`physics/weapon_pose.hpp` gains `markerLaserOrigin(state, aim_dir)`: the `firingPoint` construction with the offset `mirroredAcrossRight(firingOffset(state.suit_type, FiringMount::k_hand))`. The CSV places the laser on the left wrist; the hand position is the right hand, so its mirror is the left. No firing-table change.

### Render contract (`render:api`, `renderer_api.hpp`)

```cpp
/// \brief A predicted path drawn as a translucent tube: consecutive centres (mm, world) joined
///   by cylinders of `radius_mm`, both ends capped by spheres, in `color` (alpha is used).
struct TrajectoryTube { std::vector<Vec3d> centers_mm; double radius_mm = 0.0; RenderColor color; };
/// \brief The marker laser: a straight beam from `start_mm` to `end_mm` in `color`.
struct MarkerBeam { Vec3d start_mm; Vec3d end_mm; RenderColor color; };
```
`FrameScene` gains `std::vector<TrajectoryTube> trajectory_tubes;` and `std::optional<MarkerBeam> marker_beam;`. `main.cpp` and the scene viewer set them; `buildFrameScene` leaves them empty.

### 3D drawing (`render:entity_effects`, `renderer3d_impl.cpp`)

- **`addTrajectoryTube`.** One `addTranslucentOrientedCylinder` per consecutive centre pair; a pair closer than 1 mm is skipped and the rest of the polyline is still drawn. One `addTranslucentSphere` at the first centre and one at the last. It draws nothing for fewer than 2 centres.
- **`addMarkerBeam`.** One cylinder from start to end, with `addGrappleLine`'s screen-space rule:
  - the near end is pushed out to `k_grapple_line_min_camera_distance_mm`;
  - the radius gives `k_marker_beam_target_px` on screen, floored at `k_grapple_line_min_radius_mm`;
  - the beam is opaque (`addOrientedCylinder`).
- The 3D backend draws both in its entity pass whenever the frame's world is drawn (`frameDrawsWorld`). The 2D backend ignores them.

### Shell (`app`)

- **`app/hold_or_toggle.hpp`** (new `:hold_or_toggle`, no deps): `HoldOrToggle` and `updateHoldOrToggle`, the key's active state from its level and its toggle flag. It is used for C and V.
- **`app/preview_overlays.hpp`** (new `:preview_overlays`, deps `preview`, `physics`, `render:api`, `core`): `buildPreviewOverlays(PreviewOverlayInputs) -> PreviewOverlays`. This is the one place that decides what to preview and converts typed mm to render doubles; `main.cpp` and the scene viewer both call it.
- **`main.cpp`**, per frame while `app_mode == k_playing`:
  1. Update the two `HoldOrToggle`s from the frame's `ActionLevels`. The levels are already zero while chat, the menu or the loadout screen owns the keyboard, as for every gameplay key.
  2. Call `buildPreviewOverlays` with the published world, the active map, the ego's state, the controls of this frame's sampled `PlayerInputState` (KeyMapper output), and `ego_effect_color`.
  3. Assign the result to the frame scene.
- **Cache.** `main.cpp` recomputes only when the world tick, the held controls, the two active flags or the laser's hit agent change. At most one `predictTrajectory` per shown path per world tick.
- **Constraint.** The one `stepWorld` uses for the world. If `stepWorld`'s rebinding of `world.constraint` to `world.slice` is not already a public function, add `effectiveConstraint(WorldState const&)` to `physics/world_state.hpp` (`:types`), make `stepWorld` call it, and use it here.
- **Solids.** `worldSolids(map, world.deployables)`.

### Config (input domain)

| Field | Kind | Default | Source |
|---|---|---|---|
| `bind_trajectory_preview` | Binding | C | draft |
| `bind_marker_laser` | Binding | V | developer 2026-09-28 |
| `trajectory_preview_toggle` | Bool | false | developer 2026-09-28 |
| `marker_laser_toggle` | Bool | false | developer 2026-09-28 |

`configs/default.input.cfg` gets the four lines (pinned complete by `default_config_files_test`). `InputAction` gains `k_trajectory_preview` and `k_marker_laser`. KEYS.md gets two rebindable rows and the toggle note (orchestrator).

### Scene viewer

`SceneScript` gains `std::optional<int> predict_agent` (`--predict <i>`) and `bool laser` (`--laser`, no value).
- **Each frame**, `buildPreviewOverlays` runs with the ego as agent 0. The own path is replaced by agent `predict_agent`'s path, using the controls of `sceneInputsForTick` for that agent at the current tick. So the tube shows "if these keys stay held from now", which is the draft's debugging mode. `laser` sets the laser active for agent 0 all run.
- **Parse errors**, each naming the flag:
  - `--predict` without an integer;
  - an index naming no agent by the end of parsing;
  - a repeated `--predict`.

### Threads

Everything runs on the main (render) thread from the published `SessionView` world. `predictTrajectory` copies its start state, so it never touches the session thread's world. No sim, wire or snapshot change.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_trajectory_preview_ticks` | 200 (2 s at 100 Hz) | draft "trajectory length: 2s" | `preview/trajectory.hpp` |
| `k_trajectory_sample_ticks` | 5 | engineering (41 centres, smooth at ski speeds, 40 draws) | `preview/trajectory.hpp` |
| tube radius | `suitCapsule(suit).radius` | draft "capsule tube" | computed |
| tube centre height | feet + `describe(suit).height / 2` | draft "capsule tube" | computed |
| `k_marker_laser_range_mm` | 500 000 (500 m) | engineering (CSV "certain range", no number; covers the longest T2 sight lines) | `preview/marker_laser.hpp` |
| `k_marker_laser_solid_step_mm` | 250 | engineering (end within 25 cm of a surface; 2000 samples at full range) | `preview/marker_laser.hpp` |
| `k_trajectory_tube_alpha` | 0.25 | engineering, art-critic adjustable | `render/entity_visual_tuning.hpp` |
| `k_marker_beam_target_px` | 2.0 | engineering, art-critic adjustable | `render/entity_visual_tuning.hpp` |

### Public API sketch

`src/unbound/physics/weapon_pose.hpp`:
```cpp
/// \brief Where the marker laser leaves the suit: the left wrist, i.e. firingPoint's
///   construction with the offset mirroredAcrossRight(firingOffset(state.suit_type,
///   FiringMount::k_hand)).
/// \pre `aim_dir` is a unit vector; `state.suit_type` valid.
/// \detail Rigid in the aim frame like firingPoint: |result - eyePoint(state)| equals
///   |firingOffset(suit, k_hand)|. For a level aim along world +x the result is
///   eye + (o.forward, +o.right, o.up) with o the hand offset (firingPoint(k_hand) gives
///   eye + (o.forward, -o.right, o.up)): the mirror of the right-hand firing point across the
///   vertical plane through the eye along the aim.
[[nodiscard]] inline Vec3<Length> markerLaserOrigin(PlayerState const& state,
                                                    Vec3<double> const& aim_dir);
```

`src/unbound/preview/trajectory.hpp`:
```cpp
inline constexpr int k_trajectory_preview_ticks = 200;
inline constexpr int k_trajectory_sample_ticks = 5;

/// \brief A predicted path: capsule centres (mm, world) at the sampled ticks, and the capsule
///   radius of the agent's suit.
struct TrajectoryPreview {
    std::vector<Vec3<Length>> centers;
    Length radius;
};

/// \brief The path `start` takes over `ticks` ticks if it keeps `held` pressed and does nothing
///   else, through the real step() against `map`, `constraint` and `solids`.
/// \pre `ticks >= 1`; `sample_every >= 1`; `start.suit_type` valid.
/// \detail Step k (1..ticks) calls step(state_{k-1}, AgentInput(held_k, PlayerIntents{}),
///   start_tick + k ticks, map, constraint, solids) where held_k is `held` with its `tick` set to
///   start_tick + k ticks; state_0 = start. No other agent, projectile, explosion or flag exists
///   for the prediction; the agent is never removed (a lethal impact still yields a path).
///   `centers` holds the capsule centre (feet + describe(suit).height / 2 up) of state_k for
///   k = 0, sample_every, 2*sample_every, ... and always for k = ticks, in that order, without
///   repeating k = ticks: ceil(ticks / sample_every) + 1 entries. `radius` is
///   suitCapsule(start.suit_type).radius. Pure: equal inputs give equal outputs.
[[nodiscard]] TrajectoryPreview predictTrajectory(PlayerState const& start,
                                                  PlayerControls const& held, TickPoint start_tick,
                                                  GameMap const& map,
                                                  MovementConstraint const& constraint,
                                                  std::span<StructurePrimitive const> solids,
                                                  int ticks, int sample_every);

/// \brief The controls an agent is assumed to hold when its input is unknown (a remote agent):
///   jet_held = body.jetting, ski_held = body.skiing, attach_held = body.structure_supported ||
///   body.wall_supported, view_yaw / view_pitch = look, every move key false, thrust_z 0, tick 0.
/// \detail Direction keys are not observable in the state, so a strafing or thrusting target's
///   path is wrong by design (developer 2026-09-28). `skiing` is false while airborne, so an
///   airborne skier is predicted to land without ski held.
[[nodiscard]] PlayerControls inferHeldControls(PlayerState const& state);
```

`src/unbound/preview/marker_laser.hpp`:
```cpp
inline constexpr double k_marker_laser_range_mm = 500'000.0;
inline constexpr double k_marker_laser_solid_step_mm = 250.0;

/// \brief Where the laser's eye ray ends and which agent, if any, it ends on.
struct MarkerLaserHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
};

/// \brief Casts the ray eye + t * aim_dir, 0 < t <= range_mm, and returns its first hit.
/// \pre `aim_dir` is a unit vector; `range_mm > 0`.
/// \detail Candidates:
///   (a) every agent in `world.agents` except `shooter_id`, as its capsule
///   (suitCapsule(suit) standing on body.position, the volume the projectile hit test uses);
///   the hit is the ray's entry point, and a ray starting inside a capsule is not a hit on it;
///   (b) the first solid sample of clearanceAlong(map, eye, aim_dir, range_mm,
///   k_marker_laser_solid_step_mm, k_marker_laser_solid_step_mm): terrain, regions and map
///   structures; deployables are not solid for the laser.
///   The nearer of (a)'s nearest entry and (b) wins; an agent hit and a solid at equal distance
///   gives the agent. `end` is that point with `agent_id` set for (a); for (b) `end` is the solid
///   sample and `agent_id` empty; with neither, `end = eye + aim_dir * range_mm` and `agent_id`
///   empty. Pure.
[[nodiscard]] MarkerLaserHit castMarkerLaser(WorldState const& world, GameMap const& map,
                                             std::uint64_t shooter_id, Vec3<Length> const& eye,
                                             Vec3<double> const& aim_dir, double range_mm);
```

`src/unbound/app/hold_or_toggle.hpp`:
```cpp
/// \brief A shell key that is either held or toggled: `active` is what the frame uses.
struct HoldOrToggle {
    bool active = false;
    bool previous_level = false;
};

/// \brief Advances `key` by one frame with the key's current `level`.
/// \detail Hold mode (`toggle == false`): active = level. Toggle mode: active flips on a rising
///   edge (level true, previous_level false) and is otherwise kept. previous_level = level
///   afterwards in both modes. Switching modes keeps the stored `active` until the next update,
///   whose mode rule then applies. Returns the new `active`.
bool updateHoldOrToggle(HoldOrToggle* key, bool level, bool toggle);
```

`src/unbound/app/preview_overlays.hpp`:
```cpp
struct PreviewOverlayInputs {
    WorldState const* world = nullptr;
    GameMap const* map = nullptr;
    MovementConstraint constraint;
    bool ego_has_body = false;
    PlayerState ego;
    /// The controls the ego (or, in the scene viewer, the predicted agent) holds this frame.
    PlayerControls held;
    /// The agent whose path the own-path tube shows: the ego in play, `--predict`'s agent in
    /// the scene viewer.
    std::optional<PlayerState> path_subject;
    bool show_path = false;
    bool laser_on = false;
    RenderColor effect_color;
};

struct PreviewOverlays {
    std::vector<TrajectoryTube> tubes;
    std::optional<MarkerBeam> beam;
    /// The agent the laser ends on, if any (for the caller's cache key).
    std::optional<std::uint64_t> lasered_agent;
};

/// \brief What the frame previews.
/// \pre `world` and `map` are non-null.
/// \detail Tubes, in this order:
///   (1) when show_path and path_subject is set, predictTrajectory(*path_subject, held,
///   world->tick, *map, constraint, worldSolids(*map, world->deployables),
///   k_trajectory_preview_ticks, k_trajectory_sample_ticks);
///   (2) when laser_on, ego_has_body and castMarkerLaser(*world, *map, ego.agent_id,
///   eyePoint(ego), aimDirFromViewAngles(ego), k_marker_laser_range_mm) ends on an agent that
///   is in world->agents, that agent's predictTrajectory with inferHeldControls(agent), same
///   ticks and sampling.
///   Every tube uses effect_color with alpha k_trajectory_tube_alpha and radius and centres
///   converted to mm doubles. `beam` is set exactly when laser_on and ego_has_body: from
///   markerLaserOrigin(ego, aimDirFromViewAngles(ego)) to the cast's `end`, in effect_color at
///   full alpha. With laser_on false or no body: no beam, no second tube, lasered_agent empty.
///   A lasered agent equal to path_subject's id still gets its own tube.
[[nodiscard]] PreviewOverlays buildPreviewOverlays(PreviewOverlayInputs const& inputs);
```

`src/unbound/render/entity_effects.hpp`:
```cpp
/// \brief Draws `tube`: a translucent cylinder per consecutive centre pair farther apart than
///   1 mm, a translucent sphere of the same radius at the first and last centre; nothing for
///   fewer than 2 centres.
void addTrajectoryTube(unbound::render3d::EntityRenderer& entity_renderer,
                       TrajectoryTube const& tube);

/// \brief Draws `beam` as one opaque cylinder with addGrappleLine's screen-space width rule
///   (near end pushed to k_grapple_line_min_camera_distance_mm from the camera, radius for
///   k_marker_beam_target_px, floored at k_grapple_line_min_radius_mm); nothing when start and
///   end coincide.
/// \pre `viewport_px_per_radian > 0`.
void addMarkerBeam(unbound::render3d::EntityRenderer& entity_renderer, MarkerBeam const& beam,
                   Vec3 const& camera_pos_mm, double viewport_px_per_radian);
```

`tools/scene_viewer/scene_script.hpp`: `SceneScript::predict_agent` (`std::optional<int>`) and `SceneScript::laser` (`bool`). `parseSceneArgs` documents the two flags and the three errors above.

## Acceptance criteria

1. Holding C in play (3D, first and third person, clamped and free-heading sessions) shows a translucent tube from the ego's capsule centre along the next 2 s. Releasing C hides it. With `trajectory_preview_toggle = true`, one press shows it until the next press.
2. For each suit (light, medium, heavy), the tube's radius equals that suit's capsule radius. The tube starts at the capsule centre. Standing idle, it collapses to a sphere around the capsule's middle.
3. Skiing downhill with C held: the ego's actual path over the next 2 s stays inside the drawn tube while no key changes (the prediction uses `step()` itself; the only divergence sources are other agents and explosions).
4. Holding V shows a beam in the ego's effect colour from the left-hand side to where the crosshair's eye ray meets a surface or an agent, for each suit and in first and third person. It is visible at 1280×720 and 1920×1080, with no gun or model at the origin. With `marker_laser_toggle = true`, V toggles.
5. When the beam ends on another agent, that agent's inferred path draws as a tube while the beam stays on it. It disappears the frame the beam leaves it.
6. No beam or tube draws while the ego has no body (spectating, picker, dead). The 2D backend draws neither.
7. The four config fields appear in the browser panel and the in-game settings menu, rebinding works live, and `configs/default.input.cfg` carries the defaults.
8. `scene_viewer --predict 1` draws agent 1's scripted-controls path. `--laser` draws the ego's beam, and the lasered agent's tube when it hits one.
9. `predictTrajectory` runs at most once per shown path per world tick.
10. No file under `src/unbound/physics` changes except `weapon_pose.hpp`, and `world_state.hpp` plus `physics_world.cpp` if `effectiveConstraint` has to be extracted. `stepWorld`'s behaviour is unchanged (`replay_test` green). No wire change.
11. `bazel test //...` and `scripts/dependency-graph.sh --check` pass after every sequencing step.

## Test contract

From public headers only. Never pin tuning values: sample count, range, step, alpha and px.

- **`markerLaserOrigin`**, for each suit:
  - For a level aim along +x, the result equals `eyePoint + (o.forward, +o.right, o.up)` (o = `firingOffset(suit, k_hand)`) and is the mirror of `firingPoint(k_hand)` across the aim's vertical plane.
  - `|result − eye| == |o|` for several orthonormal-basis aims (level, 30° up, 30° down, diagonal yaw).
  - Translating the body translates the result.
- **`predictTrajectory`:**
  - Size: `ceil(ticks / sample_every) + 1` for (1, 1), (200, 5), (7, 3) and (5, 10), i.e. divisible, non-divisible and `sample_every > ticks`.
  - `centers.front()` is the start's capsule centre and `centers.back()` is that of the final state.
  - **Oracle:** the centres equal the capsule centres of the states obtained by calling `step()` in a loop with the documented input and ticks. Cover:
    - grounded idle;
    - jet held;
    - ski held on a slope fixture (`testing/map_fixtures.hpp`);
    - a clamped constraint (every centre on the slice line);
    - a solid from `solids` that the path hits.
  - **Relations:**
    - `radius == suitCapsule(suit).radius` for all three suits.
    - Jet held from standing ends higher than no keys.
    - Purity: two calls are equal.
    - The start state passed in is unchanged.
  - A spawn-held start (`spawn_hold_remaining_ns > 0`) gives a first sample equal to the start.
- **`inferHeldControls`:**
  - Each flag maps independently: `jetting`, `skiing`, `structure_supported`, `wall_supported` (attach from either).
  - The move keys are false and `thrust_z` is 0 whatever the velocity.
  - The view equals `look`.
- **`castMarkerLaser`:**
  - Empty world over flat ground, aimed down: ends on the ground within one solid step, no agent.
  - Aimed at the sky: `end == eye + dir·range`, no agent.
  - One agent ahead: its id, and `end` on its capsule surface (distance to the axis == radius within 1 mm).
  - Two agents in line: the nearer.
  - An agent behind a structure: the structure (no agent).
  - An agent beyond range: not hit.
  - The shooter's own capsule around the eye: ignored.
  - A ray starting inside another agent's capsule: not a hit on it.
  - Purity.
- **`updateHoldOrToggle`:**
  - Hold follows the level.
  - Toggle flips on the rising edge only: held level stays; release keeps; the next press flips back.
  - Switching modes mid-hold follows the documented rule.
- **`buildPreviewOverlays`:**
  - `show_path` false and `laser_on` false give nothing.
  - `show_path` gives one tube whose centres equal `predictTrajectory`'s (converted).
  - The laser without a body gives no beam.
  - The laser at an agent gives a beam from `markerLaserOrigin`, a second tube and `lasered_agent` set.
  - The laser at the ground gives a beam and no second tube.
  - Tube alpha < 1 and beam alpha == 1, as relations to `effect_color`'s RGB (the RGB is equal).
- **`parseSceneArgs`:**
  - `--predict 1` with one `--agent` is accepted; `--predict 2` with one `--agent` is an error.
  - `--predict x` is an error; a repeated `--predict` is an error.
  - `--laser` sets `laser`.
  - Defaults are unchanged without the flags.
- **Config:** the four fields parse, serialize and default as stated. `default_config_files_test` stays green.
- **Must not be tested:** the exact number of draw calls, colours beyond the alpha relation, and the screen width in px.
- **Smoke (scene runner, no GPU):** flat map, agent 0 at the origin, agent 1 at x = 5000 facing the ego with `jet` held from tick 0.
  1. Step 50 ticks.
  2. Call `buildPreviewOverlays` with `laser_on` and the ego aimed at agent 1.
  3. Assert the beam ends on agent 1 and a tube for agent 1 exists.
  4. Step 100 more ticks with agent 1's script unchanged; its real centre at tick 150 lies within the tube's radius of the polyline through the predicted centres. It is jetting, so `inferHeldControls` holds jet.

## Playtest steps

Setup: `bazel build //...`, `./play` (local) with `render_mode = 3d`, `bots = 3`, `game_mode = roam`, `map_path = maps/rolling_hills_1600x1600.fpsmap`.

1. Hold C standing still: a faint sphere at your middle. Ski down a slope holding C: the tube runs ahead along the valley. Keep keys unchanged for 2 s: you travel inside it.
   - Wrong: the tube starts at your feet or head, or lags a tick behind your body.
   - Over-corrected: an opaque tube that hides the terrain.
2. Jet up holding C: the tube curves up. Release jet: it bends down within one frame.
3. Hold V: a thin beam in your effect colour from your left side to the crosshair's point. Check first person (Z) and third person, and each suit (loadouts 1–3), at 1280×720 and 1920×1080.
   - Wrong: the beam from the right hand, a beam wider than the crosshair lines, or a beam not reaching the crosshair.
4. Put the beam on a bot: its path tube appears; move off it and the tube vanishes.
5. Set `trajectory_preview_toggle = true` and `marker_laser_toggle = true` in the settings menu: C and V now toggle.
6. Open chat (Y) and type "c v": no tube or beam flickers.
7. Scene viewer for the wall debugging case the draft names:
   ```
   bazel run //tools/scene_viewer -- --out $TMPDIR/predict --map $PWD/bazel-bin/maps/rolling_hills_1600x1600.fpsmap --camera side --agent suit=heavy,x=4000,y=0 --predict 1 --do 1:ski:2000@0,1:move:f:2000@0 --at 0,500,1000
   ```
   Compare the tube in `0.png` with the agent's position in `1000.png`. Repeat with `--camera top` and `--camera front`.
8. Scene viewer laser:
   ```
   bazel run //tools/scene_viewer -- --out $TMPDIR/laser --camera third --agent suit=medium,x=5000,y=0 --laser --do look:0,0@0,1:jet:1500@0 --at 500
   ```
   The beam runs from the ego's left side to the medium suit, and the medium's rising path is drawn.

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. **Sim-side reads.**
   - `physics/weapon_pose.hpp` `markerLaserOrigin` with tests.
   - If needed, the `effectiveConstraint` extraction (`stepWorld` calls it; `replay_test` must stay green).
2. **Preview package.**
   - `src/unbound/preview/{BUILD.bazel, trajectory.*, marker_laser.*}` with tests.
   - The dependency rules for `preview`.
3. **Render contract.**
   - `TrajectoryTube`, `MarkerBeam` and the `FrameScene` fields.
   - `addTrajectoryTube` and `addMarkerBeam` with their tuning constants.
   - The 3D backend draws them; they are empty everywhere at this step.
4. **Config and input.** The four fields, the `InputAction`s, `resolveAction` wiring and the default config.
5. **Shell.** `app:hold_or_toggle` and `app:preview_overlays` with tests; `main.cpp` wiring and cache.
6. **Scene viewer.** `--predict`/`--laser` parsing with tests, the viewer's per-frame call, the `tools/scene_viewer -> preview` rule and the smoke test.

Steps 1–3 touch files disjoint from PLAN-server-commands. Steps 5–6 share `app/main.cpp` with it (different blocks); if both are in flight, rebase whichever merges second.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (new package `preview` → `physics`, `world`, `core`, `common`; `tools/scene_viewer → preview`; nothing in `render` reaches it).
- [x] Simulation invariants hold: `stepWorld` untouched; `predictTrajectory` runs `step()` on a copy, off the sim thread; fixed-point state; ticks affine.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
