# PLAN-ego-view-polish: three third-person view ports, a ski dish, crosshairs for every projectile

Status: ready
High pair: no
Backlog source: docs/backlog/misc-smaller-improvements.md, items "third-person view improvements", "improve skiing visualization", "crosshairs for all bullet types" (quoted in each part below)
Concept sources: csvs/unbound - hud.csv row ",crosshair,\"by default this changes by weapon (all weapons' crosshairs can ofc. be modified ), ...\""; csvs/unbound - movement.csv rows ",on ground: only ski,\"omnidirectional friciton minimization, not as effiecient as directional\"" and ",on ground: direction + ski,\"cancel friction in certain direction, i.e. you can steer at the cost of speed\""; csvs/unbound - armors - public summary.csv row ",commonalities,\"... all armors share ... thrusters, 'skiing'-boots ...\""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three presentation fixes, all to what the player sees of themselves while aiming:

- **Third person.** Today's third person puts the ego's own body in the middle of the screen. In a game this vertical, that body blocks the shot. The default camera moves closer and above the head, and two over-the-shoulder ports join it, cycled with Z.
- **Skiing.** Today skiing shows as an opaque ball at the feet. It becomes a translucent dish under the feet: round for omnidirectional skiing, a long ellipse along the steer axis for directional skiing. Other players can then read both *whether* and *which way* someone skis.
- **Crosshairs.** Every projectile family gets its own default crosshair (hud CSV: "by default this changes by weapon").

The three share the scene-viewer photo pass and the ego drawing code, so one coder and one art-critic round cover them.

## Scope

- In:
  1. **Third-person view ports** (draft: "change default position to be closer, but still centrally overhead … add two additional 3rd person view ports, defaulting to over the left and right shoulder with ego slightly to the side. These shall be configurable in the menu and all 3 shall be en-able-able. The key press shall then toggle between the up-to-3 and first person. Add additional keys for switch to first person view and switches to the 3 3rd person views, but they are not set by default.")
     - Three ports, each with enabled / distance / height above head top / side offset in the `graphics` config, editable in the settings menu.
     - Defaults: port 1 centre 3.0 m back, 0.6 m above head. Ports 2 and 3 over the left and right shoulder, 2.5 m back, 0.2 m below head top, 1.0 m to the side. All three enabled (developer 2026-09-28).
     - Z cycles first → enabled ports in order → first.
     - Four new bindings, unbound by default: first person and ports 1–3. Direct keys select a port even when it is disabled in the cycle (developer 2026-09-28).
     - Spectator follow cycles the same way.
     - The scene viewer can photograph each port.
  2. **Ski dish** (draft: "for omni-skiing: shall be a dish, centered between the models feet, round, maybe twice the models radius and maybe 20cm high; modelled as lowest cut of a ball shape; for directional skiing -> use ellipsis with similar parameters, where the longer axis is in skiing direction (radius maybe 3x model radius) and the shorter axis is exactly model-capsules radius.")
     - A translucent spherical-cap dish in the effect colour replaces the skiing glow in 3D and 2D.
     - It is tilted to the ground under the feet (terrain normal, or `attach_normal` on a structure or wall).
     - Its long axis is the sim's actual steer axis, carried as a new presentation field of `AgentBody` on the wire (developer 2026-09-28: "bundle as proposed").
  3. **Crosshairs** (draft: "gren launcher/thumper need longer trail down; mortar is similar to gren, but larger still; shuriken are similar to disc but with a 2x2 pixel dot in the middle; impaler is like disc but vertical, non-ex-tip has a vertical line in the middle").
     - New and changed default groups in `defaultCrosshairLines`, `defaultCrosshairFileText` and `configs/default.crosshair.cfg`.
- Out (non-goals and follow-ups):
  - The ego's nameplate over its own head in third person (ISSUES "Trajectory-preview leftovers" (h)).
  - Fading or hiding the ego body when the camera is close.
  - Camera collision smoothing, and a per-port FOV.
  - Adding the new bindings to the tutorial key-setup walkthrough.
  - A crosshair for the grapple or thrown arm items. Migrating players' personal `*.crosshair.cfg` files (a personal file keeps its own groups).
  - The crosshair legibility items in ISSUES "Crosshair legibility" (halo, pixel snapping).
  - A ski dish for bots' prediction tubes, and any sim behaviour change of skiing.

## Current state

- Third person:
  - `src/unbound/render/view_cameras.hpp` `updateThirdPersonCamera(camera, ego_pos, heading_yaw, view_pitch, position_pitch_rad, dolly_distance_mm, map)` puts the camera behind at the dolly distance, lifted `k_third_height_mm` (1.4 m above the feet, `render/view_tuning.hpp`), behind a spring arm (`render/camera_arm.hpp`).
  - `renderer3d_impl.cpp` ~345 calls it with `m_third_distance` (default `k_third_distance_default_mm` 5 m; the wheel in `onMouseWheel(k_third)` dollies it within `k_chase_distance_min_mm`..`k_chase_distance_max_mm`, step `k_chase_dolly_step`).
  - `FrameScene` (`render/renderer_api.hpp`) has `third_person_camera_yaw` / `_pitch` (scene-viewer only).
  - `ViewMode { k_side, k_third, k_first }`.
  - `app/main.cpp` ~990–1020, ~1870–1900: `view_mode`, `last_mouselook`, the Z handler (`bind_toggle_view`), `switch_mouselook`, `enter_mouselook`, `leave_mouselook`, the spectator's `spectate.first_person` flip, launch `config.view_mode` ~1300.
  - The scene viewer's front/side/back/top cameras all render through `ViewMode::k_third` with the legacy placement (`tools/scene_viewer/scene_viewer.cpp` ~184–240), and `--camera third` is the game camera.
  - Config fields: `src/unbound/config/game_config_fields.cpp` (`BoolField`, `DoubleField`, `BindingField` exist); the settings menu (`app/config_menu.cpp`) draws every field generically.
  - Bindings: `configs/default.input.cfg`, `docs/KEYS.md` row "First ↔ third person | `bind_toggle_view` | Z".
- Skiing:
  - `AgentBody::skiing` (`physics/state.hpp`) is set in `physics_world.cpp` `step()` (~2128 `out.body.skiing = effective_skiing`; reset ~2209). The ski branch ~1048–1075 picks `slice_dir` (clamped), `wall_line` (attached face with a movement key), `normalized(walk_direction)` (walking), or omnidirectional.
  - `attach_normal` is quantized with `k_attach_normal_scale` (`physics/constants.hpp`; lambda in `physics_world.cpp` ~59; wire as 3 × i16 in `sync/serialization.cpp` ~350).
  - 3D glow: `render/entity_effects.hpp` `addSkiingGlow` (opaque sphere, `k_skiing_glow_inflate_scale` in `render/entity_visual_tuning.hpp`), called in `renderer3d_impl.cpp` ~1201 (remote) and ~1239 (ego).
  - 2D glow: `render/renderer.cpp` `drawBottomCapGlow` (~1100, used ~1484; `k_effect_glow_alpha` in `render/visuals.hpp`).
  - `world/map_data.hpp` `sampleGround(map, x, y)` gives layer-0 height and normal.
  - Wire format `k_snapshot_format_version = 49` (`sync/serialization.hpp`).
- Crosshairs:
  - `render/hud_layout.hpp` `defaultCrosshairLines`: `default` cross, `kind:disc` (8 bracket lines, box 24×14), `kind:grenade` (shaft 0,−4→0,16 + 3 ticks), `weapon:railgun` ring + dot.
  - Mirrored in `config` `defaultCrosshairFileText` and `configs/default.crosshair.cfg`.
  - `crosshairCandidates(w)` order: `weapon:` → `family:` → `kind:<projectile>` → `default`.
  - Projectiles: disc and shuriken launchers → `k_disc`; impaler and impaler_ex → `k_bolt`; grenade launchers and thumper → `k_grenade`; mortar → `k_mortar_shell`.
  - Families: `shuriken_launcher`, `impaler`, `impaler_ex`.
  - `drawLineElement` (`render/hud.cpp` ~991) is ImGui `AddLine`, which offsets both ends by +0.5 px.
- ISSUES touched:
  - "Crosshair legibility" (c): the centred crosshair on the own visor in third person. Improved by the overhead default, not closed.
  - "Trajectory-preview leftovers" (h): "an opaque cyan ski glow at the feet wider than the body". Closed by part 2.

## Design

### Part 1: third-person view ports

Data (render:api, `renderer_api.hpp`):

```cpp
/// \brief Where a third-person camera sits relative to the body it frames.
struct ThirdPersonRig {
    double distance_mm = 3000.0;        ///< back along the heading
    double height_above_head_mm = 600.0; ///< above the framed suit's head top (suit height)
    double side_mm = 0.0;               ///< + to the body's right, − to its left
};
// FrameScene:
/// The third-person placement this frame (every third-person camera, ego or spectator follow);
/// nullopt = the legacy placement (k_third_height_mm above the feet, no side offset, the wheel's
/// own distance) that tools/scene_viewer's front/side/back/top cameras use.
std::optional<ThirdPersonRig> third_person_rig;
```

Camera (`view_cameras.hpp`): `updateThirdPersonCamera` gains `double height_mm` (camera height above the feet before the offset) and `double side_mm`, after `dolly_distance_mm`.

- Placement:
  - `pivot = ego_pos + (0,0,height_mm)`.
  - `desired = pivot − forward(heading_yaw, position_pitch_rad) · distance + right(heading_yaw) · side_mm`, with `right(yaw) = (sin yaw, −cos yaw, 0)` (the convention of `addThrusters`).
  - The spring arm is resolved from `pivot` to `desired` exactly as today.
  - The orientation stays `(heading_yaw, view_pitch)`.
- Legacy callers pass `k_third_height_mm, 0.0`.
- The renderer, when `s.third_person_rig` is set, passes:
  - `height_mm = suit::describe(framed.suit_type).height (mm) + rig.height_above_head_mm`, where `framed` is `s.ego` or `s.follow_state`;
  - `distance = rig.distance_mm × m_third_dolly_scale`;
  - `side_mm = rig.side_mm`.
- Each wheel notch in `k_third` updates both `m_third_distance` (legacy, as today) and `m_third_dolly_scale` (×/÷ `k_chase_dolly_step`, clamped to `[k_third_dolly_scale_min, k_third_dolly_scale_max]`).

View cycle, a pure leaf `src/unbound/app/view_cycle.hpp`, target `//src/unbound/app:view_cycle`, no deps. A *mouselook view* is an `int`: 0 = first person, 1..3 = third-person port 1..3.

main.cpp:

- `last_mouselook` becomes an int `last_mouselook_view`, seeded from `launchThirdPort(enabled)` when `config.view_mode == "third"`, from 0 when `"first"`, else from `launchThirdPort(enabled)`.
- A `mouselook_view` int drives:
  - `view_mode` (0 → `k_first`, else `k_third`);
  - `FrameScene::third_person_rig` (the port's config values converted to mm; nullopt in first person and side).
- Z in a mouselook view calls `nextMouselookView(current, enabled)`. If the result equals the current view, nothing happens. Otherwise `switch_mouselook` to it.
- Z from side enters `last_mouselook_view`.
- New handlers `bind_view_first`, `bind_view_third_1..3` set the view directly, under the same guards as Z (menu, picker and loadout closed; key-down; tutorial `view_toggle` gate). From side they enter mouselook under the same gates as Z's side entry (`mouselook_blocked`, 2D → 3D swap, free-heading session).
- A following spectator uses its own `spectate_view` int the same way: `spectate.first_person` is derived from `spectate_view == 0`, and the rig comes from `spectate_view`'s port.
- `TutorialViewKind::k_third` covers every port.

Config (`graphics` section, fields in `game_config_fields.cpp`, defaults in `game_config.hpp`; the settings menu shows them automatically):

| key | kind, range | port 1 | port 2 | port 3 |
|---|---|---|---|---|
| `third_<n>_enabled` | BoolField | 1 | 1 | 1 |
| `third_<n>_distance_m` | DoubleField 0.5..20 | 3.0 | 2.5 | 2.5 |
| `third_<n>_height_m` | DoubleField −2..5 (above head top) | 0.6 | −0.2 | −0.2 |
| `third_<n>_side_m` | DoubleField −5..5 (+ right) | 0.0 | −1.0 | 1.0 |

Bindings (`input` section, `BindingField`, default empty in `GameConfig` and `configs/default.input.cfg`): `bind_view_first`, `bind_view_third_1`, `bind_view_third_2`, `bind_view_third_3`. KEYS.md gains four rows (orchestrator write-back), and the Z row reads "cycles first person and the enabled third-person ports".

Scene viewer:

- New flag `--third-port <1|2|3>`, valid only with `--camera third`. It sets `FrameScene::third_person_rig` from `GameConfig{}`'s defaults for that port.
- `--camera third` without it uses port 1 (the game's default camera). front/side/back/top keep nullopt (legacy framing, existing scripts unchanged).
- Errors: `"--third-port must be 1, 2 or 3"`, `"--third-port needs --camera third"`.

### Part 2: ski dish

Sim (presentation field, `physics/state.hpp` `AgentBody`):

```cpp
/// Presentation: the unit axis directional skiing steers along this tick, quantized like
/// attach_normal (k_attach_normal_scale); the zero vector while not skiing or while skiing
/// omnidirectionally. Set by step() from values it already computes; never an input and never
/// read by the sim.
Vec3<double> ski_axis{};
```

- In `step()`, where `out.body.skiing` is set: `ski_axis` = quantized `slice_dir` when clamped and skiing; quantized `steer_axis` when `steering_ski` (walking, or an attached face with a movement key); zero otherwise, and zero wherever `skiing` is reset to false.
- The wire adds `ski_axis` as 3 × i16 beside `skiing` (same codec as `attach_normal`, same decode checks).
- `k_snapshot_format_version` + 1 relative to main at merge.

Pose, a pure leaf `src/unbound/render/ski_dish.hpp` / `.cpp`, target `//src/unbound/render:ski_dish`. Deps: `physics:types`, `world` (`map_data`), `//unbound/common:suit`. This is render → physics:types, the allowed direction.

Mesh:

- `primitives.hpp` gains `buildSphericalCapMesh`. It is the lowest cut of a sphere: lowest point at the origin, rim a circle of radius 1 at `z = k_ski_dish_mesh_height`, sphere radius `R = (1 + h²) / (2h)`, curved surface only (no lid).
- `EntityRenderer::addTranslucentDish` draws it scaled by `(long_radius, short_radius, height / k_ski_dish_mesh_height)` along `(long_axis, cross(up, long_axis), up)`. It uses the cull-none translucent path that `addGhostShell` uses.
- `entity_effects`: `addSkiingGlow` is replaced by `addSkiDish(entity_renderer, state, map, effect_color)`, which draws `skiDishPose` at `k_ski_dish_alpha`. Both call sites in `renderer3d_impl.cpp` switch to it. The ego's own dish stays hidden in first person, because the ego block is skipped there, as today.
- 2D: `drawBottomCapGlow` is replaced by a dish profile. `renderer.cpp` fills the polygon between the cap meridian and its rim chord. The meridian is `x ∈ [−1,1]`, `z = R − sqrt(R² − x²)` of the unit cap, scaled by `(profile.half_width_mm, height_mm / k_ski_dish_mesh_height)`, rotated so its axis is `profile.up` in the slice's (along, z) plane, and anchored at the feet. It uses `k_ski_dish_alpha` and the effect colour.
- `k_skiing_glow_inflate_scale` is deleted. Docs that say "skiing glow" (`renderer_api.hpp` `FrameScene::suit_model`, `renderer.hpp` ~191/207/226, `entity_effects.hpp` header comment) now say "ski dish".

### Part 3: crosshairs

Every line is `anchor=center offset=0,0 color=#EBEBEBDC`, thickness 1.5 unless stated. Coordinates are px, +y down.

| group | lines |
|---|---|
| `kind:grenade` (replaces today's 4) | `grenade_shaft` 0,−4 → 0,28; `grenade_tick_1..5` at y = 4, 10, 16, 22, 28 with half-widths 4, 4, 3, 3, 2 (`from=−hw,y to=hw,y`) |
| `kind:mortar_shell` (new) | `mortar_shaft` 0,−6 → 0,46 thickness 2; `mortar_tick_1..6` at y = 6, 14, 22, 30, 38, 46 with half-widths 7, 6, 6, 5, 5, 4, thickness 2 |
| `kind:bolt` (new; the impaler_ex family lands here) | four L-brackets of a 14 × 24 box: for sx, sy ∈ {−1, +1}: `bolt_<corner>_h` (sx·7, sy·12) → (sx·2, sy·12) and `bolt_<corner>_v` (sx·7, sy·12) → (sx·7, sy·7); corner names `top_left`, `top_right`, `bottom_left`, `bottom_right` as the disc group uses |
| `family:impaler` (new) | the 8 `kind:bolt` lines renamed `impaler_<corner>_h/_v`, plus `impaler_center` 0,−5 → 0,5 |
| `family:shuriken_launcher` (new) | the 8 `kind:disc` lines renamed `shuriken_<corner>_h/_v`, plus `shuriken_dot`: a 2 × 2 px solid block centred on the aim point, written as `from=-1.5,-0.5 to=0.5,-0.5 thickness=2` (after `AddLine`'s +0.5 offset this covers x, y ∈ [−1, 1]). The coder confirms it on a zoomed 1280×720 and 1920×1080 screenshot and adjusts the coordinates only if the block is not solid 2 × 2. |

- Groups do not combine (`resolveCrosshairGroup` draws the single most specific group), hence the duplicated bracket lines.
- `default`, `kind:disc` and `weapon:railgun` are unchanged.
- Order in the file: default, disc, shuriken, bolt, impaler, grenade, mortar, railgun, each with a `#` comment line in the `.cfg`.
- Update `defaultCrosshairLines`' `\brief` to this table.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| port 1 distance / height above head / side | 3.0 m / 0.6 m / 0 | `GameConfig` defaults | draft "closer, still centrally overhead"; 0.6 m makes the centre ray at pitch 0 clear the head top on every suit (engineering) |
| ports 2/3 distance / height / side | 2.5 m / −0.2 m / ∓1.0 m | `GameConfig` defaults | draft "over the left and right shoulder with ego slightly to the side"; 1.0 m > the heavy's 0.7 m capsule radius (suits table) so the centre ray clears every suit (engineering) |
| all ports enabled | 1 | `GameConfig` | developer 2026-09-28 |
| `k_third_dolly_scale_min` / `_max` | `k_chase_distance_min_mm / k_third_distance_default_mm` (0.4) / `k_chase_distance_max_mm / k_third_distance_default_mm` (4.0) | `view_tuning.hpp` | derived: the legacy wheel range |
| `k_ski_dish_omni_radius_scale` | 2.0 × suit radius | `render/ski_dish.hpp` | draft "maybe twice the models radius" |
| `k_ski_dish_long_radius_scale` / `_short_` | 3.0 / 1.0 × suit radius | same | draft "radius maybe 3x", "exactly model-capsules radius" |
| `k_ski_dish_height_mm` | 200 | same | draft "maybe 20cm high" |
| `k_ski_dish_mesh_height` | 0.25 (unit-cap rim height) | same | engineering: a shallow unit cap, scaled per axis |
| `k_ski_dish_alpha` | 0.45 | same | engineering: translucent, the body and ground read through |
| `k_ski_dish_ground_tolerance_mm` | 500 | same | engineering: beyond this the layer-0 sample is not the surface under the feet (caves, slabs) |
| crosshair coordinates | table above | `hud_layout.cpp`, config, `.cfg` | draft wording; sizes chosen to match the existing 11–12 px scale |

### Public API sketch

```cpp
// src/unbound/render/view_cameras.hpp
/// \brief Positions the third-person mouselook camera. The pivot is `ego_pos` lifted `height_mm`.
///   The desired eye is the pivot moved back `dolly_distance_mm` along the negative
///   (heading_yaw, position_pitch_rad) direction and `side_mm` along the heading's right
///   (sin heading_yaw, −cos heading_yaw, 0), resolved by the spring arm from the pivot. Oriented
///   (heading_yaw, view_pitch).
/// \detail `position_pitch_rad` is the arm's own elevation (0 in play). `side_mm` > 0 puts the
///   camera to the body's right, so the body appears left of the screen centre. On an open map
///   (no solid within the arm) the eye is exactly the desired point. Legacy callers pass
///   `k_third_height_mm` and 0. Leaves `camera->vertical_fov` untouched.
void updateThirdPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double heading_yaw,
                             double view_pitch, double position_pitch_rad, double dolly_distance_mm,
                             double height_mm, double side_mm, unbound::GameMap const& map);

// src/unbound/app/view_cycle.hpp
/// \brief Number of third-person ports.
inline constexpr int k_third_person_port_count = 3;

/// \brief The mouselook view Z moves to from `current` (0 = first person, 1..3 = third-person
///   port): from 0 the lowest enabled port; from port p the lowest enabled port above p; when
///   there is none, 0. With no port enabled, 0 stays 0 (Z does nothing).
/// \pre 0 <= current <= k_third_person_port_count.
/// \detail `current` itself may be a disabled port (reached by its direct key); the cycle
///   continues from its position. Pure.
[[nodiscard]] int nextMouselookView(int current,
                                    std::array<bool, k_third_person_port_count> const& enabled);

/// \brief The port `view_mode = third` and a first entry from side use: the lowest enabled
///   port, or 1 when none is enabled. Pure.
[[nodiscard]] int launchThirdPort(std::array<bool, k_third_person_port_count> const& enabled);

// src/unbound/physics/state.hpp -- AgentBody::ski_axis, doc as in Design.

// src/unbound/render/ski_dish.hpp
/// \brief A ski dish in world mm: the cap's lowest point, its axis, and its ellipse.
struct SkiDishPose {
    Vec3d bottom_mm;          ///< the feet (body.position)
    Vec3d up;                 ///< unit, the dish axis
    Vec3d long_axis;          ///< unit, perpendicular to `up`
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
    double height_mm = 0.0;
};
/// \brief The dish drawn under a skiing agent, or nullopt when `state.body.skiing` is false.
/// \detail r = suit::describe(state.suit_type).radius in mm.
///   - `up`: normalize(attach_normal) when structure_supported or wall_supported and attach_normal
///     is non-zero. Otherwise the normalized sampleGround(map, x, y).normal at the feet, when that
///     sample's height is within k_ski_dish_ground_tolerance_mm of the feet z and the normal is
///     non-zero. Otherwise (0, 0, 1).
///   - Directional (ski_axis minus its component along `up` has length > 1e-6): long_axis = that
///     projection normalized, long_radius = k_ski_dish_long_radius_scale · r, short_radius =
///     k_ski_dish_short_radius_scale · r.
///   - Omnidirectional (otherwise): long = short = k_ski_dish_omni_radius_scale · r, and long_axis
///     is world +x projected into the plane perpendicular to `up` and normalized (world +y if that
///     is degenerate).
///   - height_mm = k_ski_dish_height_mm.
///   Pure.
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map);

/// \brief The dish's cut through a 2D slice: half-width along the slice, height, and axis.
struct SkiDishProfile {
    double half_width_mm = 0.0;
    double height_mm = 0.0;
    double up_along = 0.0;  ///< the axis in the slice plane: component along slice_dir
    double up_z = 1.0;      ///< and along world z; (up_along, up_z) is unit
};
/// \brief The profile of `pose` in the vertical plane through the feet along `slice_dir`.
/// \pre `slice_dir` is a unit vector with z = 0.
/// \detail d = slice_dir minus its component along pose.up, normalized. With θ the angle of d
///   from long_axis in the dish plane, half_width = 1 / sqrt(cos²θ / long² + sin²θ / short²), so
///   it is long_radius along the long axis and short_radius across it. If d is degenerate, it is
///   short_radius. (up_along, up_z) = (dot(up, slice_dir), up.z) normalized, or (0, 1) if that is
///   degenerate. height_mm = pose.height_mm. Pure.
[[nodiscard]] SkiDishProfile skiDishSliceProfile(SkiDishPose const& pose, Vec3d const& slice_dir);

// src/unbound/render/primitives.hpp
/// \brief The unit spherical cap: the lowest cut of a sphere, lowest point at the origin, rim a
///   circle of radius 1 at z = `rim_height`, curved surface only (no lid), outward normals,
///   `segments` around and `rings` from the pole to the rim.
/// \pre 0 < rim_height <= 1; segments >= 3; rings >= 1.
/// \detail Every vertex lies on the sphere through the rim with centre (0, 0, R),
///   R = (1 + rim_height²) / (2 · rim_height), with 0 <= z <= rim_height. Pure.
[[nodiscard]] MeshData buildSphericalCapMesh(float rim_height, int segments, int rings);

// src/unbound/render/entity_renderer.hpp
/// \brief Submits a TRANSLUCENT dish: the spherical-cap mesh scaled by (long_radius_mm,
///   short_radius_mm, height_mm / k_ski_dish_mesh_height) along (long_axis, cross(up, long_axis),
///   up), lowest point at `bottom_mm`, drawn cull-none in the translucent pass like addGhostShell.
void addTranslucentDish(Vec3 const& bottom_mm, Vec3 const& up, Vec3 const& long_axis,
                        double long_radius_mm, double short_radius_mm, double height_mm,
                        SDL_FColor const& color);

// src/unbound/render/entity_effects.hpp
/// \brief The ski dish of `state` (skiDishPose) in `effect_color` at k_ski_dish_alpha; nothing
///   when it is not skiing.
void addSkiDish(unbound::render3d::EntityRenderer& entity_renderer,
                unbound::PlayerState const& state, unbound::GameMap const& map,
                SDL_FColor effect_color);

// src/unbound/render/hud_layout.hpp -- defaultCrosshairLines: \brief lists every group of the
// Part 3 table, in file order, with its coordinates.
```

(`MeshData` is `primitives.hpp`'s existing mesh struct; the tolerance for "on the sphere" is float precision, 1e-5 relative. `Vec3d` is `unbound::Vec3d` from `core/types.hpp`.)

## Acceptance criteria

1. With default config, Z from first person cycles port 1 → 2 → 3 → first person. With port 2 disabled: first → 1 → 3 → first. With all three disabled, Z in first person does nothing.
2. Each of `bind_view_first`, `bind_view_third_1..3`, when bound, switches to its view from any mouselook view and from side, including a disabled port. Unbound by default: `configs/default.input.cfg` carries the four keys with empty values.
3. For every suit (light, medium, heavy) and each default port, on an open flat map, the camera's centre ray at view pitch 0 and at +45° misses the framed agent's capsule. The body is below the screen centre for port 1, left of it for port 3 and right of it for port 2.
4. The twelve `third_<n>_*` keys appear in the settings menu (graphics) and the browser config, and round-trip through `configs/<you>.graphics.cfg`. An edit applies on the next frame without restart.
5. The wheel still dollies third person (all ports, one shared scale); the scene viewer's front/side/back/top pictures are unchanged from main.
6. A spectator following an agent cycles first → enabled ports → first with Z, framed by the port rigs.
7. For every suit, skiing without a direction key shows a round translucent dish of diameter 4 × the suit radius under the feet. Skiing with a direction key shows an ellipse 6 × by 2 × the suit radius, long along the steer axis. Both in the effect colour, in 3D for the ego (third person) and for remote agents.
8. On a terrain slope the dish lies on the slope. On a structure face ridden with ski (`structure_supported`/`wall_supported`) it lies on that face. Standing on a slab above the terrain it lies level.
9. The 2D slice view draws the dish's profile under a skiing agent, wider when the long axis runs along the slice.
10. No opaque ski sphere remains in either backend; `k_skiing_glow_inflate_scale` and `addSkiingGlow` are gone.
11. `ski_axis` round-trips on the wire. A joined client sees remote agents' ellipses along their steer axes. `k_snapshot_format_version` is one above main's at merge.
12. The default crosshair file resolves:
    - disc S/M/L → `kind:disc`;
    - shuriken S/M/L → `family:shuriken_launcher`;
    - impaler S/M/L → `family:impaler`;
    - impaler_ex S/M/L → `kind:bolt`;
    - grenade launcher S/M/L and thumper → `kind:grenade`;
    - mortar → `kind:mortar_shell`;
    - railgun → `weapon:railgun`;
    - pistol, shotgun, chaingun S/M/L and ball launcher → `default`.
13. `defaultCrosshairLines()`, `defaultCrosshairFileText()` and `configs/default.crosshair.cfg` carry the same lines; the file parses with zero errors.
14. The shuriken dot is a solid 2 × 2 px block on the aim point at 1280×720 and 1920×1080 (zoomed screenshot).
15. No new red edge in `scripts/dependency-graph.sh` output; `bazel test //...` green.

## Test contract

- `nextMouselookView`: from 0 with all enabled, some enabled, none enabled; from each port with the next enabled, the next disabled, and the last port; from a disabled current port. Precondition: `current` outside 0..3 is undefined (not tested). `launchThirdPort`: all, only port 3, none → 1.
- `updateThirdPersonCamera` on a flat open map fixture (`testing/map_fixtures.hpp`):
  - the eye is `height_mm` above the feet;
  - its offset is `dolly_distance_mm` behind along the heading and `side_mm` along the right (sign convention);
  - the orientation is `(heading_yaw, view_pitch)`;
  - `side_mm = 0` with `k_third_height_mm` reproduces the legacy placement (compare against the pre-change expectation computed from the doc, not a literal);
  - criterion 3 for each suit × each default port × pitch {0, +45°}, using `suit::describe` for the capsule and the `GameConfig{}` port defaults. The relation to assert is "ray misses capsule", never an eye coordinate literal.
- Config: the twelve port keys and four bindings parse, serialize, reject out-of-range values like every field, and default as the table says (assert the defaults through `GameConfig{}` versus the parsed `default.*.cfg`, not re-typed numbers).
- Scene script: `--third-port 2 --camera third` parses; the two error strings; `--camera third` alone yields port 1.
- `step()` `ski_axis`:
  - not skiing → zero;
  - omni ski (no direction key, grounded, fast) → zero;
  - directional ski with a direction key → parallel to the held walk direction (unit, dot > 0.999);
  - clamped (slice) ski → parallel to the slice direction;
  - quantized: `round(c · k_attach_normal_scale)` is an integer for each component.
- Serialization: `ski_axis` round-trips.
- `skiDishPose`: every class of its `\detail`:
  - not skiing → nullopt;
  - omni → equal radii = 2r;
  - directional → 3r / r along the projected axis;
  - a ski_axis parallel to `up` → treated as omni;
  - `up` from attach_normal when supported, from a sloped fixture's ground normal when near it, (0,0,1) when the ground sample is beyond tolerance (feet on a raised slab fixture).
  Use relations to the suit radius, never mm literals.
- `skiDishSliceProfile`: along the long axis → long radius; across → short; 45° → between them, by the formula; a slice direction parallel to `up` → short radius; a level dish → axis (0, 1).
- `buildSphericalCapMesh`: every vertex on the documented sphere (float tolerance, 1e-5 relative) with 0 ≤ z ≤ rim_height; the rim vertices at radius 1; a vertex at the origin.
- Crosshairs:
  - criterion 12 for every weapon listed;
  - criterion 13;
  - relations: the shuriken group minus `shuriken_dot` has the disc group's geometry;
  - the impaler group minus `impaler_center` has the bolt group's geometry;
  - the bolt group is the disc group with x and y swapped;
  - the mortar shaft is longer than the grenade shaft and both run downward from above the aim point;
  - every tick lies on its shaft.
  Do not pin individual coordinates beyond these relations.
- Smoke: `scene_trace` or a physics test runs a directional ski for 100 ticks on `testbed` and sees `ski_axis` non-zero and constant while the key is held. The scene viewer renders `--camera third --third-port 3` with a skiing agent without error (art critic judges the picture).
- Must not be tested: the default distances, the alpha, the dish height, crosshair coordinates as literals, pixel output.

## Playtest steps

`./play`, a 3D map (`raindance_t2`), third person (Z).

1. Default port 1: the body sits in the lower middle of the screen. Aiming at a hill ahead, the crosshair is above the head, not on the visor. Wrong: the visor under the crosshair, or the camera inside terrain.
2. Z → port 2: the body is right of centre, the camera over its left shoulder. Z → port 3: mirrored. Z → first person. Heavy suit: the shoulder ports still leave the centre clear.
3. Settings → graphics: set `third_2_enabled` off. Z now skips port 2. Bind `bind_view_third_2` to a key (settings → input): it still enters port 2.
4. Spectate (`/spec`) and follow a bot: Z cycles the same views.
5. Ski down a slope without a direction key: a round translucent dish lies on the slope under the feet. Hold forward + ski: an ellipse, long axis along the travel line. Ride a pipe wall with ski: the dish lies on the wall. Over-corrected: a dish so opaque it hides the feet, or one that stays after the ski key is released.
6. 2D (X twice): the dish shows as a shallow cup under the feet while skiing.
7. Cycle weapons: disc (horizontal box), shuriken (box + dot), impaler (vertical box + centre line), impaler EX (vertical box), grenade launcher / thumper (long ladder), mortar (longer, thicker ladder), railgun (ring + dot), chaingun (default cross). At 1080p, zoom a screenshot on the shuriken dot: a solid 2 × 2 block.

## Sequencing

1. `app:view_cycle` leaf + BUILD. Builds alone.
2. `ThirdPersonRig` + `FrameScene::third_person_rig`; `updateThirdPersonCamera` signature (legacy callers pass `k_third_height_mm, 0.0`); renderer rig use and dolly scale; `view_tuning` constants. Builds alone, and the scene viewer is unchanged.
3. Config keys (ports + bindings) and `configs/default.*.cfg`; `main.cpp` view state, Z cycle, direct keys, spectator, launch; scene-viewer `--third-port`.
4. `AgentBody::ski_axis`, `step()` assignment, serialization + version bump. Builds alone; nothing draws it yet.
5. `buildSphericalCapMesh`, `addTranslucentDish`, `render:ski_dish` leaf; `addSkiDish` replaces `addSkiingGlow` at both call sites; 2D profile replaces `drawBottomCapGlow`; delete the old constant.
6. Crosshair groups in `hud_layout.cpp`, `defaultCrosshairFileText`, `configs/default.crosshair.cfg`.
Each step builds on its own.

- Parallel with PLAN-ctf-overtime (shared: `app/main.cpp` in different blocks, `game_config*` rows).
- Not in parallel with PLAN-arm-aim-aids: both bump `k_snapshot_format_version`, and both edit `renderer3d_impl.cpp`'s entity block and `sync/serialization.cpp`. Run this one first, since arm-aim-aids takes the next version.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`render:ski_dish → physics:types, world, common:suit`; `app:view_cycle` has no deps).
- [x] Simulation invariants in GUIDELINES.md hold (`ski_axis` is deterministic presentation state set by `step()`, quantized, never read by the sim; everything else is render/shell).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
