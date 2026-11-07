# PLAN-buckler-5b-dome: drawing the projector shell and the half-orb dome

Status: ready
Pair: normal
Backlog source: none. This is the second part of the buckler visuals; the request bullets and the developer's decisions are quoted in `PLAN-buckler-5a-pose.md` (Backlog source). The decision this plan applies: in first person the ego's dome is a very faint effect-colour tint, nearly clear at the centre of the view and brighter toward the edges ("Faint tint, bright rim"). Both shells are drawn in the owner's effect colour ("shield = effect color"), the colour the body shield's flash already uses.
Concept sources: guidance/unbound - weapons - public summary.csv row "buckler,energy-based shield that can absorb some frontal damage at the cost of energy". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5b of the buckler visuals: `PLAN-buckler-5a-pose` (animation; must be merged first: this plan reads its `animation/buckler_pose.hpp`) -> **5b dome** (this; render only).

## Goal

Make the raised buckler readable:

- The projector, a small half-orb that opens over the left fist during the 200 ms setup.
- The dome, a half-orb in front of the body that marks the half the block covers.

Both are drawn in 3D and 2D for every agent, in the owner's effect colour. In first person the dome is drawn around the camera, so it centres on the crosshair: clear in the middle and stronger toward the screen edges.

## Scope

- In:
  - A unit-hemisphere mesh with four tone bands.
  - `EntityRenderer::addTranslucentHemisphere`.
  - Three palette helpers and three draw functions in `entity_effects`.
  - The 3D call sites:
    - remote agents;
    - a spectator following in first person;
    - the ego in third person and side view;
    - the ego in first person.
  - The 2D half discs.
  - Tunings.
  - A scene-viewer script.
- Out:
  - Block feedback (a flash on the dome when it absorbs a hit; needs an event the sim does not raise).
  - Sounds, bots, HUD.
  - Shader changes.
  - The ego tick-look lag (ISSUE 26-11-03-12).
  - A per-fragment fresnel (would need a camera-position uniform in `entity.frag`); see follow-ups.

## Current state

- From 5a: `src/unbound/animation/buckler_pose.hpp`:
  - `bucklerOpenShare`, `BucklerShell{center, pole, radius, open}`;
  - `bucklerProjectorShell(state, left_arm, now)`, `bucklerDomeShell(state, now)`;
  - `bucklerSliceArc(pole, slice)`;
  - `bucklerDomeRadius` gives 990/1100/1210 mm (light/medium/heavy).
- `src/unbound/render/entity_renderer.hpp:17-60` and `entity_renderer.cpp`. Pipelines:
  - Opaque and translucent pipelines cull back faces.
  - The ghost-shell pipeline is translucent and culls nothing. Its list is drawn last, depth-sorted, after the ordinary translucent and outline lists.
  - `addTranslucentDish` (`entity_renderer.cpp:541-552`) already puts an open spherical cap into the ghost-shell list so that both sides show.
- Built-in meshes are appended in the constructor (`entity_renderer.cpp:176-217`) through a `MeshData` lambda that sets every tone to `k_primary`. Extra `EntityMeshData` meshes keep their tones (`:219-233`).
- `addDraw` (`:429-455`) copies one colour into all four palette entries. `addRigidDraw` (`:705-726`) shows how a draw gets a per-tone palette.
- In `shaders/entity.frag` (`main`), each fragment takes `u.palette[v_tone & 3]` (tone is `flat`), alpha included. The rim weight uses the per-draw camera direction (`u.glow.yzw`), set by `applyRimFalloff` for `addTranslucentCapsule`.
- `primitives.hpp:100-110` `buildSphericalCapMesh` has no tones, so a banded hemisphere needs its own builder.
- The precedent for tone-carrying meshes is `render/dome_shell_mesh.hpp` (a closed, thick, opaque armour shell; not reused here).
- `src/unbound/render/renderer3d_impl.cpp`:
  - `agentShieldShellColor` (`:139-156`): effect rgb at `k_shield_shell_alpha`.
  - The agents loop (`:1566-1631`): `insideFollowCamera` skips the followed agent in first-person follow (`:1567`); `addSpeedLance` at `:1605`.
  - The ego third-person block (`:1642-1680`).
  - The first-person block (`:1680-1699`).
  - The held-items block (`:1706-1745`), where the ego's lance uses `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)` outside side view (`:1713-1719`).
  - `addSpawnHoldShell` (`:1347-1360`) draws a ghost shell around a first-person camera.
- `src/unbound/render/camera3d.hpp:141-167`: `Camera3D{position, yaw, pitch, ...}` and `cameraBasis(camera).forward`.
- `src/unbound/render/renderer.cpp`:
  - `appendArcFan` (`:85-106`): angles from 0 along +s to pi/2 along +z.
  - `sliceCoordinate` (`:596`).
  - The 2D agent draw (`:1690-1757`): `drawSpeedLance` at `:1750`, `drawGrappleLine`, then `drawCapsuleStatusBars`.
  - The 2D uses zero motion (`BodyMotion{}`) for its poses.
- `src/unbound/render/entity_visual_tuning.hpp:33-34`: `k_shield_shell_alpha = 0.3f`, `k_shield_shell_inflate_scale = 1.08`.
- `src/unbound/render/glow_tuning.hpp`: `GlowLevel {k_none, k_faint, k_bright, k_flash}`, `k_glow_shield_flash = k_faint`, `k_glow_rim_exponent = 3.0f`. `glow.hpp:30` `glowForAlpha(level, nominal_alpha)`.
- FOV: `fov.hpp:9-12` gives the config's `fov_deg` in horizontal degrees; default 90 (`game_config.hpp:147`), range 20-120. At 16:9 the screen spans at most:

  | Horizontal FOV | Edge | Corner |
  |---|---|---|
  | 90 (default) | 45 | 48.9 |
  | 120 (maximum) | 60 | 63.3 |

  Degrees from the view axis.
- Why first person needs its own dome. For a level look, the eye sits 765/840/915 mm above the capsule centre (eye heights 1665/1840/2015 against centres 900/1000/1100 mm). The view ray from the eye meets the capsule-centred dome about 50 degrees from its pole: 50.6/49.8/49.1, from `atan2(dz, sqrt(R^2 - dz^2))`.
  - A capsule-centred dome would therefore put its clear centre about 40-50 degrees below the crosshair.
  - Centred on the camera, the dome's pole is the crosshair, and its rim (90 degrees) is never on screen.

## Design

All changes are in `//src/unbound/render`, plus one scene script and two lines in `scripts/dependency_rules.txt`. Presentation only.

### 1. Banded hemisphere mesh (new `src/unbound/render/hemisphere_mesh.hpp/.cpp`, target `hemisphere_mesh`)

- Namespace `unbound::render3d`; deps `:entity_vertex`.
- Rings every 5 degrees from the pole (18 rings), 32 segments.
- Tone bands end at 15, 30 and 45 degrees from the pole; every band edge is a ring.
- Vertices are duplicated at band-edge rings, so all three vertices of a triangle carry its band's tone (the tone is `flat`). The provoking vertex therefore never matters.

### 2. `EntityRenderer::addTranslucentHemisphere`

- Constructor: `m_hemisphere_mesh` appended from `buildHemisphereMesh()` through a second append path for `EntityMeshData` that keeps each vertex's tone.
- The draw:
  - goes to `m_ghost_shell` (cull none: both sides of the open shell show, and a camera inside it sees it);
  - uses the model `basisModel(e1 * R, e2 * R, pole * R, center)` with `(e1, e2)` any orthonormal pair perpendicular to `pole`; the mesh is symmetric about its axis;
  - takes that model as its normal matrix (uniform scale, as `addSphere` does);
  - fills its palette per tone, as `addRigidDraw` does;
  - gets rim falloff through `applyRimFalloff` when `rim_exponent > 0`.
- BUILD: `:entity_renderer` gains `:hemisphere_mesh`.

### 3. Tunings

`entity_visual_tuning.hpp` (engineering choices, tuned in playtest):

| Constant | Value | What |
|---|---|---|
| `k_buckler_dome_alpha` | 0.12f | the dome seen from outside |
| `k_buckler_view_dome_alphas` | `{0.02f, 0.04f, 0.07f, 0.11f}` | the first-person dome, one per tone band |
| `k_buckler_projector_alpha` | 0.45f | the projector shell |
| `k_buckler_dome_2d_alpha` | 0.18f | the dome's half disc in 2D |
| `k_buckler_projector_2d_alpha` | 0.5f | the projector's half disc in 2D |

- The view-dome alphas get `static_assert`s:
  - strictly increasing;
  - the last below `k_buckler_dome_alpha` (fainter from inside than from outside).
- `glow_tuning.hpp`: `k_glow_buckler = GlowLevel::k_faint`. The dome covers the whole body; a brighter level bleaches the suit, as for the shield flash.

### 4. Draw functions (`entity_effects.hpp/.cpp`)

- BUILD: `:entity_effects` gains `//src/unbound/animation:buckler_pose` and `:camera3d` (already present: rule 197).
- **Projector.** Opaque effect hue at 0.45, faint glow, no rim. Its unfold is its radius (5a).
- **Outside dome.** 0.12 times the share, faint glow with rim falloff, so the edge glows from every side.
- **First-person dome.**
  - Centred on the camera with its pole on the camera's forward, the radius of the agent's dome.
  - Tone-banded alphas times the share; no glow, so it never blooms over the view.

### 5. 3D call sites (`renderer3d_impl.cpp`)

- **Agents loop.** After `render::addSpeedLance(*m_entity, agent.state, color)` (`:1605`):
  - `render::addBucklerProjector(*m_entity, agent.state, agent.presentation, frame_tick, remote_aim, effect, motion)`;
  - `render::addBucklerDome(*m_entity, agent.state, frame_tick, effect)`.
- **Followed agent in first person.** The `insideFollowCamera` branch (`:1567`) draws `render::addBucklerViewDome(*m_entity, agent.state, frame_tick, cam, toFColor(agent.colors.effect))` before its `continue`.
- **Ego, third person and side view** (`!view_first && s.ego_has_body`): `render::addBucklerDome(*m_entity, D, frame_tick, player_effect_color)`, with `D = s.view_mode == ViewMode::k_side ? s.ego : stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`. That is the lance's rule, so the dome follows the frame's look like the drawn lance.
- **Ego, first person** (`view_first && s.ego_has_body`): `render::addBucklerViewDome(*m_entity, s.ego, frame_tick, cam, player_effect_color)` at every `self_view` level, `none` included. The dome is the shield's state, not part of the suit, like the spawn-hold shell drawn in first person.
- **Ego projector.** Inside `if (draw_held)` after the ego's `addSpeedLance`: `render::addBucklerProjector(*m_entity, s.ego, s.ego_presentation, frame_tick, ego_aim, player_effect_color, ego_motion)`. So it follows `held_items` and is posed on `ego_aim`, the arm's own aim.
- **Order.**
  - Every buckler draw goes to the ghost-shell list.
  - That list is drawn after the ordinary translucent pass, so a shield-flash shell (ordinary translucent) composites first, and the dome lies over it as seen from the front.
  - Seen from behind the wielder, the dome also composites over a flash or explosion that is nearer the camera. At these alphas that is accepted, and it is what the ski dish does today.

### 6. 2D (`renderer.cpp`)

- New file-local `drawBuckler(renderer, camera, slice, state, presentation, aim, now, effect_color)`, called right after `drawGrappleLine(...)` in the 2D agent draw (`:1755`). It fills two half discs with `appendArcFan` and `SDL_RenderGeometry`.
- **Dome.** For `D = bucklerDomeShell(state, now)` with `A = bucklerSliceArc(D->pole, slice)`:
  - centre `(sliceCoordinate(slice, x, y), z)` of `D->center` in mm;
  - radius `D->radius` in mm;
  - angles `A->first` to `A->second`;
  - effect rgb at `k_buckler_dome_2d_alpha * D->open`.
- **Projector.** The same for `P = bucklerProjectorShell(state, humanArmPoses(state, aim, now, BodyMotion{}, presentation).left, now)`, at `k_buckler_projector_2d_alpha`.
- Nothing is drawn when a shell or its arc is `nullopt`.

### 7. Dependency rules

Add `render:hemisphere_mesh -> render:entity_vertex` and `render:entity_renderer -> render:hemisphere_mesh` to `scripts/dependency_rules.txt`. `entity_effects`, `backend_2d` and `backend_3d` already reach `animation` (rules 616-618).

### Public API sketch

`src/unbound/render/hemisphere_mesh.hpp` (new):

```cpp
namespace unbound::render3d {

/// \brief Polar step between consecutive rings of the hemisphere mesh: 5 degrees (18 rings, the
///   last one the rim).
inline constexpr int k_hemisphere_ring_step_deg = 5;
/// \brief Points per ring: 32.
inline constexpr int k_hemisphere_segments = 32;
/// \brief Polar angles (degrees from the pole) where the tone band changes: tone 0 on [0, 15),
///   tone 1 on [15, 30), tone 2 on [30, 45), tone 3 on [45, 90]. Each is a multiple of
///   `k_hemisphere_ring_step_deg`, so every band edge is a ring.
inline constexpr std::array<int, 3> k_hemisphere_band_edges_deg{15, 30, 45};

/// \brief The tone band of polar angle `theta_deg`: how many entries of
///   `k_hemisphere_band_edges_deg` are `<= theta_deg` (0..3). Pure, constexpr.
/// \detail 0 for every angle below 15 (negative included), 3 for every angle from 45 on.
[[nodiscard]] constexpr std::uint32_t hemisphereBand(double theta_deg);

/// \brief The unit hemisphere about the origin, pole `(0, 0, 1)`, open at the rim `z = 0`: the
///   curved surface only (no lid), for `EntityRenderer::addTranslucentHemisphere`.
/// \detail Ring `k = 1 .. 18` lies at polar angle `5k` degrees, point `j = 0 .. 31` at azimuth
///   `2 pi j / 32`: `(sin t cos a, sin t sin a, cos t)`. A fan joins the pole to ring 1, and two
///   triangles per segment join ring `k` to ring `k + 1`. Each triangle's tone is
///   `hemisphereBand` of the mid angle of its ring pair (2.5 degrees for the fan), and all three of
///   its vertices carry that tone (a ring on a band edge is stored once per adjacent band). Every
///   vertex's normal equals its position (unit, outward). Every triangle is wound
///   counter-clockwise seen from outside. The skin fields are zero. `32 * (2 * 18 - 1)` triangles.
///   Deterministic.
[[nodiscard]] EntityMeshData buildHemisphereMesh();

}  // namespace unbound::render3d
```

`src/unbound/render/entity_renderer.hpp`:

```cpp
/// \brief Submits a TRANSLUCENT hemisphere (the buckler's dome and projector shell): the unit
///   hemisphere mesh (render/hemisphere_mesh.hpp) scaled uniformly by `radius_mm` about
///   `center_mm` (the full sphere's centre, on the open rim's plane), its pole at `center_mm +
///   pole * radius_mm`. Drawn cull-none in the ghost-shell list (after the ordinary translucent and
///   outline draws, depth-sorted with the other ghost shells by `center_mm`), like
///   addTranslucentDish, so both sides of the open shell show and a camera inside it sees it.
///   Each fragment takes `palette[tone]` of its band (tone 0 nearest the pole, tone 3 nearest the
///   rim), alpha included. `glow` is the emissive peak as for every add*. `rim_exponent > 0`
///   weights it by the rim falloff of addTranslucentCapsule.
/// \pre `pole` unit.
/// \detail `radius_mm <= 0`, or every palette alpha `<= 0`, draws nothing.
void addTranslucentHemisphere(Vec3 const& center_mm, Vec3 const& pole, double radius_mm,
                              std::array<SDL_FColor, 4> const& palette, float glow = 0.0f,
                              float rim_exponent = 0.0f);
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief The projector shell's palette: four copies of `effect`'s rgb at
///   `k_buckler_projector_alpha`. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerProjectorPalette(SDL_FColor effect);

/// \brief The dome's palette seen from outside: four copies of `effect`'s rgb at
///   `k_buckler_dome_alpha * open`.
/// \pre `open` in [0, 1]. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerDomePalette(SDL_FColor effect, double open);

/// \brief The first-person dome's palette: tone `i` is `effect`'s rgb at
///   `k_buckler_view_dome_alphas[i] * open`.
/// \pre `open` in [0, 1].
/// \detail For `open > 0` the alphas strictly increase with the tone (clear at the view centre,
///   strongest toward the edges), and at `open == 1` the largest stays below
///   `bucklerDomePalette(effect, 1)`'s. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerViewDomePalette(SDL_FColor effect, double open);

/// \brief `state`'s projector shell over its raised left fist: with `S =
///   bucklerProjectorShell(state, humanArmPoses(state, aim, now, motion, presentation).left,
///   now)` (animation/buckler_pose.hpp), nothing when it is `nullopt`, else
///   `addTranslucentHemisphere(S.center, S.pole, S.radius (mm), bucklerProjectorPalette(effect_color),
///   glowForAlpha(k_glow_buckler, k_buckler_projector_alpha))`. Grows over the setup with the
///   shell's radius. From state alone, so a joined client draws a remote buckler identically.
void addBucklerProjector(unbound::render3d::EntityRenderer& entity_renderer,
                         unbound::PlayerState const& state,
                         unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                         unbound::WeaponAim const& aim, SDL_FColor effect_color,
                         unbound::BodyMotion const& motion);

/// \brief `state`'s dome as others see it: with `D = bucklerDomeShell(state, now)`, nothing when
///   it is `nullopt`, else `addTranslucentHemisphere(D.center, D.pole, D.radius (mm),
///   bucklerDomePalette(effect_color, D.open), glowForAlpha(k_glow_buckler, k_buckler_dome_alpha),
///   k_glow_rim_exponent)`: the half the block covers, fading in over the setup, its edge glowing.
void addBucklerDome(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::TickPoint now,
                    SDL_FColor effect_color);

/// \brief `state`'s dome as seen from inside its own head (the ego in first person, or a spectator
///   following it in first person): with `D = bucklerDomeShell(state, now)`, nothing when it is
///   `nullopt`, else `addTranslucentHemisphere(camera.position, cameraBasis(camera).forward,
///   D.radius (mm), bucklerViewDomePalette(effect_color, D.open))`, no glow and no rim. Centred on
///   the camera, so its pole is the crosshair and its rim is never on screen at any field of view
///   the game allows.
void addBucklerViewDome(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state, unbound::TickPoint now,
                        unbound::render3d::Camera3D const& camera, SDL_FColor effect_color);
```

`src/unbound/render/entity_visual_tuning.hpp` (the constants of Design §3) and `glow_tuning.hpp` (`k_glow_buckler`), each with a one-line `\brief`.

### Blast radius

| Target | Header | Dependents |
|---|---|---|
| `//src/unbound/render:entity_visual_tuning` | `entity_visual_tuning.hpp` | 55 |
| `//src/unbound/render:glow_tuning` | `glow_tuning.hpp` | 52 |
| `//src/unbound/render:entity_renderer` | `entity_renderer.hpp` | 24 |
| `//src/unbound/render:entity_effects` | `entity_effects.hpp` | 18 |
| `//src/unbound/render:backend_2d` | `renderer.cpp` | 10 |
| `//src/unbound/render:backend_3d` | `renderer3d_impl.cpp` | 9 |
| `//src/unbound/render:hemisphere_mesh` | new | 0 |

- No widely included header is touched.
- Size: 10 changed files and 3 new: `hemisphere_mesh.hpp/.cpp`, `entity_renderer.hpp/.cpp`, `entity_visual_tuning.hpp`, `glow_tuning.hpp`, `entity_effects.hpp/.cpp`, `renderer3d_impl.cpp`, `renderer.cpp`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`, one scene script.
- One module, about 90 coder turns.
- This is at the file guide's edge. The files are one draw path that cannot land half-way (a mesh without a draw, or a draw without call sites, is dead code).

### Derived data

- Shaders: unchanged (`entity.frag` and `.spv` are not touched).
- Kernel hash, snapshot, wire, hold tables, view cover: unchanged.
- Relation margins this plan relies on (from 5a, unchanged):
  - the dome encloses the capsule by 90/100/110 mm;
  - the projector covers the fist by 13.7/15.5/16.5 mm.
- The camera near plane (`Camera3D::near_mm` 100) is below every shell's distance from its camera:
  - the first-person dome is at its radius, at least 990 mm;
  - the projector is about 0.5 m out.

## Acceptance criteria

- `src/unbound/render/hemisphere_mesh.hpp/.cpp` exist in target `//src/unbound/render:hemisphere_mesh`, with the sketch's constants, `hemisphereBand` and `buildHemisphereMesh`.
- `EntityRenderer::addTranslucentHemisphere` exists, draws into the ghost-shell list, and its doc matches the sketch.
- The five tunings and `k_glow_buckler` exist; the `static_assert`s on `k_buckler_view_dome_alphas` compile.
- `entity_effects.hpp` declares the three palettes and three draws of the sketch.
- `renderer3d_impl.cpp` calls them at the five sites of Design §5. The first-person view dome is not inside an `fp.` condition.
- `renderer.cpp` draws both half discs for every agent in the 2D agent draw.
- `shaders/entity.frag` and `entity.frag.spv` are unchanged.
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- `tools/scene_viewer/scenes/buckler_b_dome.sh` exists with the shots of Sequencing step 6.

## Test contract

**`hemisphereBand(theta_deg)`.**

| `theta_deg` | Band |
|---|---|
| -1 | 0 |
| 0 | 0 |
| `15 - 1e-9` | 0 |
| 15 | 1 |
| `30 - 1e-9` | 1 |
| 30 | 2 |
| `45 - 1e-9` | 2 |
| 45 | 3 |
| 90 | 3 |
| 180 | 3 |

**`buildHemisphereMesh()`.**
- Vertices:
  - every vertex has `|position| == 1` (1e-6) and `position.z >= -1e-6`;
  - `normal == position` (1e-6);
  - one vertex is at `(0, 0, 1)` (1e-6);
  - the vertices with `|z| <= 1e-6` lie on the unit circle, and there are at least 32 distinct ones.
- Triangles:
  - the indices come in triples and are all below the vertex count;
  - each triangle's three vertices share one tone;
  - that tone equals `hemisphereBand` of the mean of the triangle's smallest and largest vertex polar angle (`acos(z)`, degrees);
  - every triangle is wound counter-clockwise from outside: `dot(cross(b - a, c - a), a + b + c) > 0`;
  - every tone 0..3 occurs;
  - the summed triangle area lies in `[0.97 * 2 pi, 2 pi]`.
- Two calls give identical meshes.

**Palettes.** With `effect = {0.2, 0.4, 0.9, 1}`:
- every entry's rgb equals `effect`'s;
- `bucklerProjectorPalette`: four equal alphas, all > 0;
- `bucklerDomePalette(effect, s)`:
  - four equal alphas, 0 at `s = 0`;
  - linear: the alpha at `s = 0.5` is half the alpha at `s = 1` (1e-6);
- `bucklerViewDomePalette(effect, 1)`:
  - alphas strictly increasing with the tone;
  - the largest is below `bucklerDomePalette(effect, 1)[0].a`;
- `bucklerViewDomePalette(effect, 0)`: all 0.
- Undefined: `open` outside [0, 1] (do not test).

**Not unit-testable (GPU).** `addTranslucentHemisphere`, the three `addBuckler*` draws and the call sites. This sandbox has no device (`tools/scene_viewer/scene_viewer_smoke_test.cc` skips on exit code 3). They are checked by the scene batch and playtest below.

**Smoke.** The scene batch `tools/scene_viewer/scenes/buckler_b_dome.sh`, run by the orchestrator outside the sandbox and judged by the art critic: every shot listed in Sequencing step 6 shows what its header comment says.

**Must not be tested:**
- the alpha values, `k_glow_buckler`, the ring and segment counts beyond the stated relations;
- pixels.

## Playtest steps

- `P-WPN-71` Buckler look. Settings:
  - `./play`, `testbed`, `bots 1`, tdm, 1280x720; `render_mode = 3d`, then `render_mode = 2d`;
  - loadout melee Buckler, weapon 1 disc launcher; each suit;
  - hold melee (E) in first person at `self_view` none, low, med and high, then third person (C);
  - a second client (`./play --host` plus `./play --connect 127.0.0.1`, other team) watches from the front, and spectates with F5 / Keypad . (first-person follow).
  - Correct:
    - The projector, a small effect-coloured half-orb, opens over the left fist in about 0.2 s.
    - A large half-orb in the effect colour stands in front of the body, toward the view, and fades in over the same 0.2 s.
    - Its edge glows faintly from outside.
    - In first person a faint tint is nearly clear around the crosshair and a little stronger toward the screen edges, at every `self_view`.
    - The dome follows the view without lag.
    - The first-person follow view shows the same tint.
    - In 2D, a translucent half disc on the facing side of the capsule and a small one at the left fist.
  - Wrong:
    - no dome in first person at `self_view` none;
    - the dome on the back side;
    - the clear spot off the crosshair;
    - the dome tinting the crosshair area as strongly as the edges;
    - the projector not covering the fist;
    - a shell that stays after release.
  - Over-corrected:
    - the first-person tint so strong the world loses contrast, or the bands reading as hard rings at a glance;
    - the outside dome hiding the suit's colours.
  - Report:
    - whether the four bands read as a smooth gradient or as rings at 90 and 120 degrees FOV;
    - whether a blocked hit's body flash (a partial block) stays visible through the dome from the front.

## Sequencing

1. **New `src/unbound/render/hemisphere_mesh.hpp/.cpp` and its target `hemisphere_mesh`** (deps `:entity_vertex`).
   - Add `render:hemisphere_mesh -> render:entity_vertex` to `scripts/dependency_rules.txt`.
   - `bazel build //src/unbound/render:hemisphere_mesh` and `scripts/dependency-graph.sh --check` green.
2. **`entity_renderer.hpp/.cpp`.**
   - `m_hemisphere_mesh` through an `EntityMeshData` append path that keeps tones, and `addTranslucentHemisphere`.
   - `:entity_renderer` gains `:hemisphere_mesh`; add `render:entity_renderer -> render:hemisphere_mesh` to the rules.
   - `bazel build //...` green.
3. **Tunings in `entity_visual_tuning.hpp`** (with the `static_assert`s) and `k_glow_buckler` in `glow_tuning.hpp`. Build green.
4. **`entity_effects.hpp/.cpp`.**
   - The three palettes and the three draws.
   - `:entity_effects` gains `//src/unbound/animation:buckler_pose`.
   - Build green and `python3 scripts/unused_deps.py --check`.
5. **Call sites.**
   - `renderer3d_impl.cpp`: the five sites of Design §5 (add `//src/unbound/animation:buckler_pose` to `:backend_3d` only if it calls into that header directly).
   - `renderer.cpp`: `drawBuckler` (`:backend_2d` gains `//src/unbound/animation:buckler_pose`).
   - Build green, both dep checks green.
6. **New `tools/scene_viewer/scenes/buckler_b_dome.sh`**, modelled on `speed_lance_c_hold.sh`, with a header comment saying what each shot shows and what is wrong.
   - Per suit (light `buckler,pistol,disc_launcher_s --slot 2`; medium `buckler,pistol,chaingun_s,chaingun_m --slot 3`; heavy `buckler,shotgun,chaingun_s,disc_launcher_m,mortar --slot 3`) with `--do "melee_hold:600@100" --at 50,200,400,800 --size 1280x720`, one run per view:
     - `--camera first`;
     - `--camera first --self-view none`;
     - `--camera third`;
     - `--camera front`;
     - `--camera side`;
     - `--backend 2d`.
   - Per suit, `--camera front` and `--camera first` at 400 ms with `--do "look:0,60@0,melee_hold:600@100"` and `look:0,-60@0,...`.
   - Expected:
     - 50 ms: nothing.
     - 200 ms: the projector half open and the dome at half strength.
     - 400 ms: both full.
     - 800 ms: both gone.

No step can run in parallel with 5a (it reads 5a's header). Disjoint from `PLAN-small-6`/`PLAN-small-7` unless those touch `render/`.

## Out of scope / follow-ups (whole buckler series)

- **Block feedback.** A flash on the dome when it absorbs a hit; the sim raises no `DamageEvent` for a fully absorbed hit (plan 4), so this needs a presentation sample or an event field, a wire change of its own. Also a block sound, and the shooter's hit marker and damage stats for blocked hitpoints.
- **Sounds.** Deploy, hum and collapse; the swing cue plays on the deploy today, as for the lance.
- **Bots** that raise the buckler.
- **A smooth first-person fresnel.** A per-fragment camera direction in `entity.frag` (a shader and uniform change) would replace the four tone bands, if P-WPN-71 finds the bands read as rings.
- **The rested grip's readability and its pale-blue row colour.** It reads as a CORE colour on every faction (critic, plan 2). The row colour lives in `//unbound/common:weapon` (904 dependents), so the change belongs with another change there.
- **Moving `holdsToDeploy`** out of `game/speed_lance.hpp` next to `meleeWeapon` in `common/weapon/melee_table.hpp`, now that it covers two weapons (the same shared target; only alongside another change there).
- **Tuning review** of the 2 energy per hitpoint factor on the heavy (four body shields of blocking from a full pool), after P-WPN-69.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (FOV angles from the horizontal 90/120 degrees at 16:9; the eye offset from the eye heights and capsule centres).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (pipelines, palette, flat tone, rim, ghost-shell order).
- [x] Geometric premises carry a result: the first-person crosshair angle against a capsule-centred dome (about 50 degrees, so camera-centred), the rim off screen at every allowed FOV, shells beyond the near plane; the containment margins come from 5a's tests.
- [x] Playtest ID `P-WPN-71` is free; scene shot times are multiples of 10 ms; no "with tests" in coder steps.
- [x] The two new dependency edges are named and added in the step that needs them; no include cycle (`hemisphere_mesh` depends only on `entity_vertex`).
- [x] Blast radius filled in; no shared-header edit; size at the guide's edge, with the reason.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line (draws by the scene batch and playtest, as the renderer has no headless device).
- [x] Open questions empty.
