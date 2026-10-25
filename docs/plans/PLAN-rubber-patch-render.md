# PLAN-rubber-patch-render: drawing the rubber patch on every surface, with the blinking rim

Status: ready
Pair: normal
Backlog source: none (draft given by the developer in the planning session; second of two plans, after `PLAN-rubber-patch-sim.md`)
Concept sources: `guidance/unbound - weapons - public summary.csv` ",,(rubber),makes one patch of the environment bouncy (100% return of kinetic energy) for short time". The look is the developer's (planning session):
- "Render as pink texture (color like grapple) with glowing border."
- "Glow blinks with rising frequency and fading intensity over the last 3 s (2 blinks in the 3rd second, 4 blinks in the 4th, 8 blinks in the last second, always half brightness)". Resolved: each second's blinks are half as bright as the second before.
- The paint follows the surfaces it covers (terrain, structure floors, pipes, room corners), as the burst sphere cuts them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Requires `PLAN-rubber-patch-sim.md` merged: `RubberPatch`, `WorldState::rubber_patches`, `kinematics/rubber_patch.hpp` (`rubberPatchActive`, `rubberPatchRadius`), `k_rubber_patch_lifetime_ns`, and the `k_rubber` payload colour.

## Goal

Players see where a rubber patch is and how long it has left. The terrain and structure shaders paint exactly the surface the simulation's contact rule covers: within the burst radius of the centre, and facing the burst (`touchesRubberPatch`). So the paint follows any shape (hills, pipes, room corners) and matches where things bounce. The glowing rim is steady for 2 s, then blinks ever faster and dimmer until the patch ends. The 2D view shows the burst sphere's circle in the slice.

## Scope

- In:
  - Patches from the world into `FrameScene` (live, replay, scene viewer).
  - A pure render leaf with the blink rule, the shader uniform packing and the 2D slice circle.
  - `terrain.frag` and `structure.frag` paint and glow the patch through a second fragment uniform buffer.
  - The 2D slice circle.
  - Scene viewer flag `--rubber-patch X,Y,Z` and scene `rubber_a_patch.sh`.
- Out (non-goals and follow-ups):
  - Paint on deployables, entities, or region walls drawn by other pipelines.
  - Occlusion: a surface facing the burst behind another wall gets paint, like the sim's rule.
  - Minimap or overview marker; the map-select overview draws no patches.
  - A texture asset or pattern; the fill is a flat pink tint.
  - Any physics change.

## Current state

- World to frame:
  - `app/session_view.cpp` (~82-84) copies `world.explosions`, `deployables` and `flags` into `shell::SessionView` (`shell/session_datums.hpp` ~274-279).
  - `shell/frame_assembly.cpp` (~402-403) copies them into `FrameSceneInput` (`shell/frame_scene.hpp` ~108), which goes to `render/renderer_api.hpp` `FrameScene` (~372).
  - The scene viewer fills `scene_input.deployables` from its world (`tools/scene_viewer/scene_viewer.cpp` ~725).
  - Mirror every site that fills `deployables` (grep `deployables` under `src/unbound/app`, `src/unbound/shell`, `tools/scene_viewer`).
- `FrameScene::pose_ns` is the sub-tick time every pose and effect draws at.
- 3D:
  - `render/terrain_renderer.{hpp,cpp}` and `render/structure_renderer.{hpp,cpp}` create pipelines with `num_uniform_buffers = 1` on the fragment shader (~41/44) and push an 80-byte block at slot 0 (~287/263).
  - `renderer3d_impl.cpp` ~1671-1672 calls `m_terrain->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select)` and the same for `m_structure`.
  - The shaders `render/shaders/terrain.frag` and `structure.frag` get `v_world_pos` (mm) and `v_normal`, and end with fog. The `.spv` files are checked in, regenerated with `tools/shaders/recompile.sh` (glslc installed; `--check` verifies).
  - The scene target is HDR; emissive output above `k_bloom_threshold` (1.0) blooms (`render/glow_tuning.hpp`, `glow.hpp` `glowPeak`).
- The burst's own explosion flash is already drawn in the payload colour by both backends (`drawExplosions`).
- 2D: `render/renderer.cpp` `drawExplosions` (~1926) draws filled slice circles with `appendArcFan`. `sliceCoordinate` is in `render/renderer.hpp`; `Slice` (`origin`, `direction`) in `unbound/common/types.hpp`.
- Colour: `weapon::describe(weapon::PayloadType::k_rubber).color`.
- Scene viewer: `tools/scene_viewer/scene_script.{hpp,cpp}` (pure grammar) and `scene_runner` (world build and step, shared with `scene_trace`). Scenes are `tools/scene_viewer/scenes/*.sh` (pattern: `color_b_grenade_payloads.sh`). The viewer stage has a pillar on hills (`world/viewer_stage.hpp`); `maps/pipe_park_source` has pipes.

## Design

New leaf `src/unbound/render/rubber_patch_visual.{hpp,cpp}`:
- Target `//src/unbound/render:rubber_patch_visual`. Pure, no SDL, no GPU.
- Deps: `//unbound/state:rubber_patch`, `//unbound/kinematics:rubber_patch`, `//unbound/game:rubber_patch`, `//unbound/common:types`, `//unbound/common:weapon`, `:glow`, `:glow_tuning`.
- Used by `:backend_3d`, `:backend_2d` and the terrain/structure renderers. `:api` gains `//unbound/state:rubber_patch`.
- Every edge is render → state, kinematics, game or common (allowed by MAP.md).

Blink, in age `a = pose_ns - toNanos(spawn_tick)` against `L = k_rubber_patch_lifetime_ns` and `W = 3 s`:
- `a < 0` or `a >= L`: 0.
- `a < L - W`: 1.
- Otherwise, with `t = a - (L - W)`, `k = t / 1 s` and `P = 1 s >> (k + 1)` (500, 250, 125 ms): `1 / 2^(k+1)` while `t mod P < P / 2`, else 0.
- So: 2 blinks at 1/2, 4 at 1/4, 8 at 1/8.

Shader paint, the same code in `terrain.frag` and `structure.frag`, after lighting, grid and contours, before fog:
- For each `i < count`: `to_c = center_i - v_world_pos`, `d = length(to_c)`, `inside = d <= R_i && dot(normalize(v_normal), to_c) >= 0`.
  - Inside: `lit = mix(lit, color.rgb * light, fill_strength)`, where `light` is the fragment's own ambient + diffuse factor (1 in overview).
  - Inside and `d >= R_i - rim_width`: `emissive += color.rgb * rim_i`.
- After fog: `color = mix(fog_color, lit, fog) + emissive * fog`.
- Block at slot 1: `layout(set = 3, binding = 1) uniform RubberParams { vec4 center_radius[16]; vec4 rim[16]; vec4 color; vec4 params; } rubber;`. `rim[i].x` is the rim's emissive amount; `params` = (count, rim width mm, fill strength, 0).
- Both pipelines: `num_uniform_buffers = 2` on the fragment shader. Both `render()` calls take the packed block and push it at slot 1. The map-select overview packs count 0.
- The facing test is the sim's `dot(n, centre - p) >= 0` on the fragment, so paint and bounce cover the same surface.

2D: per active patch whose slice circle exists, a filled circle at `k_rubber_2d_fill_alpha` and a 2 px rim ring at alpha `k_rubber_2d_fill_alpha + (1 - k_rubber_2d_fill_alpha) * blink`, in the payload colour. Drawn after terrain and structures, before agents and projectiles (next to the deployables draw in `renderer2d_impl.cpp`), at `s.pose_ns`.

Numbers:
| constant | value | source | lives in |
|---|---|---|---|
| `k_max_drawn_rubber_patches` | 16 | engineering: pouch ≤ 5, refill 10 s, lifetime 5 s, so three full pouches in view; sizes the shader arrays | `rubber_patch_visual.hpp` |
| `k_rubber_rim_width_mm` | 150.0 | engineering, art-critic tunable | same |
| `k_rubber_fill_strength` | 0.6f | engineering: clearly pink, terrain shading still reads | same |
| `k_rubber_2d_fill_alpha` | 0.35f | engineering, like the translucent 2D effects | same |
| `k_rubber_blink_window_ns` | 3 s | developer ("over the last 3 s") | same |
| `k_glow_rubber_rim` | `GlowLevel::k_bright` | developer "glowing border"; projectile-head level | `render/glow_tuning.hpp` |
| radius, lifetime | `rubberPatchRadius`, `k_rubber_patch_lifetime_ns` | the sim plan | sim tables |

### Public API sketch

```cpp
// src/unbound/render/rubber_patch_visual.hpp
namespace unbound::render {

/// \brief The rim glow's brightness share for a patch of age `age_ns` (pose time minus its spawn
///   tick): 1 while steady, 1/2, 1/4, 1/8 during the on-phases of the last three seconds, 0 during
///   their off-phases and outside the patch's life.
/// \detail With L = k_rubber_patch_lifetime_ns and W = k_rubber_blink_window_ns (3 s): `age_ns < 0`
///   or `>= L` gives 0; `age_ns < L - W` gives 1. Otherwise `t = age_ns - (L - W)`, `k = t / 1 s`
///   (0, 1, 2), period `P = 1 s >> (k + 1)` (500, 250, 125 ms): `1 / 2^(k+1)` when `t mod P < P / 2`,
///   else 0. So the last three seconds hold 2, 4 and 8 on-phases. Pure.
[[nodiscard]] float rubberPatchBlink(std::int64_t age_ns);

/// \brief The fragment uniform block terrain.frag and structure.frag read at slot 1, std140-trivial
///   (34 vec4, 544 bytes).
/// \detail `center_radius[i]` = centre in world mm (xyz) and radius in mm (w); `rim[i]` = (rim
///   emissive amount, 0, 0, 0); `color` = the rubber payload colour, rgb in [0, 1], a = 1; `params` =
///   (count, k_rubber_rim_width_mm, k_rubber_fill_strength, 0). Entries at or past `count` are 0.
struct RubberPatchFragUniforms {
    float center_radius[k_max_drawn_rubber_patches][4];
    float rim[k_max_drawn_rubber_patches][4];
    float color[4];
    float params[4];
};
static_assert(sizeof(RubberPatchFragUniforms) == 544);

/// \brief Packs the patches drawn this frame.
/// \detail Keeps the patches with `0 <= now_ns - toNanos(spawn_tick) < k_rubber_patch_lifetime_ns`;
///   when more than `k_max_drawn_rubber_patches` remain, the ones whose centres are nearest
///   `camera_mm` (ties: earlier in `patches`), nearest first; otherwise in `patches` order. Per kept
///   patch: centre = `patch.center` in mm, radius = `rubberPatchRadius(patch)` in mm, rim =
///   `glowPeak(k_glow_rubber_rim) * rubberPatchBlink(age)`. `color` = `weapon::describe(k_rubber)
///   .color` / 255. `overview` packs count 0 with `color` and the other params set. Pure.
[[nodiscard]] RubberPatchFragUniforms makeRubberPatchFragUniforms(
    std::span<RubberPatch const> patches, Vec3d const& camera_mm, std::int64_t now_ns,
    bool overview);

/// \brief Where a patch's burst sphere meets the 2D slice: a circle in slice coordinates.
struct RubberSliceCircle {
    double along_mm = 0.0;  ///< the centre's signed distance along the slice from its origin
    double z_mm = 0.0;      ///< the centre's world z
    double radius_mm = 0.0;
};

/// \brief The circle in which the sphere of `rubberPatchRadius(patch)` around `patch.center` cuts
///   the vertical plane of `slice`, or nullopt when the plane misses it.
/// \detail With `u` = slice.direction's xy normalized and `q` = centre minus slice.origin (xy):
///   `along_mm = dot(q, u)`, `z_mm` = centre z, plane distance `h = |q.x * u.y - q.y * u.x|`;
///   `h >= R` gives nullopt, else `radius_mm = sqrt(R^2 - h^2)`.
/// \pre `slice.direction` has a non-zero xy part; `patch.source_weapon` has a `weapon::Explosion`.
[[nodiscard]] std::optional<RubberSliceCircle> rubberPatchSliceCircle(RubberPatch const& patch,
                                                                      Slice const& slice);

}  // namespace unbound::render

// src/unbound/render/renderer_api.hpp, in FrameScene
    /// The sim's rubber patches, copied straight through like `deployables`; each backend draws the
    /// ones alive at `pose_ns`.
    std::vector<RubberPatch> rubber_patches;

// src/unbound/shell/frame_scene.hpp, FrameSceneInput (same doc), and shell::SessionView:
//   std::shared_ptr<std::vector<RubberPatch> const> rubber_patches (empty by default), filled
//   wherever `deployables` is.

// src/unbound/render/terrain_renderer.hpp / structure_renderer.hpp (changed; existing parameters
// kept, `rubber` appended)
/// \brief ... (existing) ... `rubber` is pushed as fragment uniform slot 1 for every draw this
///   frame (the shader's `RubberParams`).
void render(/* existing parameters */, RubberPatchFragUniforms const& rubber);

// tools/scene_viewer/scene_script.hpp, in SceneScript
    /// `--rubber-patch X,Y,Z` (mm, repeatable): the scene runner adds `RubberPatch{point,
    /// k_grenade_impact_rubber, first tick}` per point to the world at the scene's first tick.
    std::vector<Vec3d> rubber_patches;
```

## Acceptance criteria

3D at 1280x720 (the world), 2D at 1280x720.

1. Terrain: a patch is a pink area of 2 m radius following the ground under the burst. Its rim glows steadily, blooming, for 2 s.
2. Rim, 2-3 s: 2 blinks at half the steady brightness. 3-4 s: 4 blinks at a quarter. 4-5 s: 8 blinks at an eighth. Off-phases show a pink rim without glow. At 5 s the patch is gone; the fill is constant until then.
3. A burst in a room corner or against the stage pillar paints the floor and the facing wall(s) inside the radius. A burst above a slab leaves its underside unpainted. A thin wall's far side stays unpainted.
4. Inside a pipe (pipe_park): the paint follows the curve.
5. A burst in mid-air farther than 2 m from everything shows only its flash, no paint.
6. Paint and bounce agree: an agent bouncing just inside the drawn rim bounces; just outside it, not.
7. `glow_percent = 0`: the rim does not bloom but is still drawn. The map-select view draws no patches.
8. 2D: a translucent pink circle where the burst sphere meets the slice, its rim brightening on the same schedule; nothing when the slice misses it.
9. Replays and joined clients show patches like the host. More than 16 live patches: the 16 nearest are drawn, nothing breaks.

## Test contract

- `rubberPatchBlink`:
  - classes: `< 0` → 0; `[0, L-W)` → 1; each of the three seconds' on and off phases; `>= L` → 0.
  - boundaries: `L-W-1 ns` → 1; `L-W` → 1/2; `L-W+250 ms-1 ns` → 1/2; `L-W+250 ms` → 0; `L-W+1 s` → 1/4; `L-W+2 s` → 1/8; `L-1 ns` → 0; `L` → 0.
  - relation: sampling every 1 ms over each of the last three seconds counts 2, 4 and 8 on-phases (the first on-phase of a second counts), and every non-zero value in second k is `1/2^(k+1)`.
  - Build times from the constants, not literal 5 s.
- `makeRubberPatchFragUniforms`:
  - empty → count 0; overview → count 0 with colour set;
  - negative age or age `>= L` excluded;
  - 3 active → count 3 in input order, each entry equal to its stated source;
  - 20 active → the nearest 16, nearest first;
  - params equal the named constants; colour equals the payload colour over 255.
- `rubberPatchSliceCircle`:
  - centre on the plane → radius R and `along_mm` equal to the 2D `sliceCoordinate` (in a backend_2d test);
  - distance R/2 → `R·sqrt(3)/2`; distance ≥ R → nullopt;
  - a non-unit `direction` gives the same result as the normalized one.
- Plumbing: a frame assembly / `buildFrameScene` test: two patches in the view arrive unchanged in `FrameScene`.
- Scene viewer: `--rubber-patch 0,2000,500` parses into `rubber_patches`; repeats accumulate; a malformed triple is an error naming the flag. A `scene_runner` test: the seeded world holds the patch with `spawn_tick` = the first tick.
- Smoke: `tools/scene_viewer/scenes/rubber_a_patch.sh` runs; the art-critic judges its frames.
- Do not test: shader pixels, GPU state, the tuning values (rim width, fill strength, 2D alpha).

## Playtest steps

- Scene (art-critic, then human): `tools/scene_viewer/scenes/rubber_a_patch.sh`.
  - Patches seeded on the viewer stage:
    - 0.5 m above open hills;
    - 0.5 m above the ground beside the pillar, touching it;
    - 0.3 m above the pillar's top.
  - Plus one inside a pipe of `--map pipe_park` (a point 0.5 m above the pipe floor, from its source JSON).
  - Frames at 1000 (steady), 2100 (on, 1/2), 2350 (off), 3050 (on, 1/4), 4030 (on, 1/8), 5100 (gone) ms, cameras side and back, 1280x720.
  - Correct: pink paint following hills and the pipe curve; the pillar side facing the beside-patch painted; rim bloom strong at 1000, weaker at 2100, dimmer at 3050 and 4030, none at 2350, nothing at 5100.
  - Wrong: a flat disc; paint on the pillar's far side; constant rim.
  - Over: paint hiding terrain shading; halo bigger than the patch.
- P-REN, rolling_hills, Impact + Rubber thrown 10 m ahead, watched 5 s:
  - steady 2 s, then 2, 4, 8 blinks per second, each second dimmer, gone at 5 s;
  - jumping onto it bounces exactly inside the pink;
  - with `glow_percent = 0`: rim visible, no halo.
- P-REN, a building's inside corner: Sticky + Rubber into the corner: floor and both walls painted near the corner.
- P-REN, 2D view: pink circle with blinking rim.
- P-REP: record, play back at 25%: patch and blink as live.

## Sequencing

Each step builds and passes `tools/run_tests.sh`.

1. `FrameScene`, `FrameSceneInput` and `SessionView` `rubber_patches`, filled wherever `deployables` is; plumbing test.
2. `render/rubber_patch_visual.{hpp,cpp}` with target and tests; `k_glow_rubber_rim`.
3. Shaders, one commit:
   - `RubberParams` and the paint code in both `.frag`, then `tools/shaders/recompile.sh` and commit the `.spv`;
   - `num_uniform_buffers = 2`, the `render()` parameter and the slot-1 push in both renderers;
   - in `renderer3d_impl.cpp`: `makeRubberPatchFragUniforms(s.rubber_patches, camera position, s.pose_ns, map_select)` once per frame, passed to both.
   - The shaders and the pipelines must change together, or the GPU path breaks at runtime though the build is green.
4. 2D slice circle in `renderer.cpp` / `renderer2d_impl.cpp`.
5. Scene viewer `--rubber-patch` grammar and seeding; `scenes/rubber_a_patch.sh` with the usual header comment (what is shown, wrong, the build note).
6. Merge gate: `tools/shaders/recompile.sh --check`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`. Code comments name no plan.

Parallel: after `PLAN-rubber-patch-sim.md` only. No other plan editing `terrain.frag` / `structure.frag` or the two renderers at the same time.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (render only; ages are tick-derived ns differences).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
