# PLAN-buckler-capsule-shell: the raised buckler is drawn as the half of the capsule it guards

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("buckler shield should cover the capsule, not the full round form (you can shoot through the huge shield without effect which is confusing)"). Developer, 2026-11-14: fix the drawing, not the hit rule. Others and third person see the front half of the slightly inflated capsule. The first-person view dome stays as it is. The 2D slice view changes in this plan too.
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler, no dmg, but absorbs frontal dmg at cost of energy"; guidance/unbound - weapons - public summary.csv row "buckler, energy-based shield that can absorb some frontal damage at the cost of energy". No deviation touches the buckler.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The raised buckler is drawn as a dome of radius `H/2 · 1.1` around the capsule centre (990 mm for a light whose hit capsule is 300 mm wide), but it blocks only hits that land on the capsule's front half. Shots crossing the dome's outer part pass through it untouched, which reads as a broken shield. After this plan, others and the 2D view see the front half of the hit capsule, slightly inflated, cut by the same plane the block uses. What is drawn is then what blocks.

## Scope

- In: a fragment half-space clip for entity draws (`EntityFragUniforms::clip`); `EntityRenderer::addTranslucentHalfCapsule`; `addBucklerDome` (others, own third person, the break flash) draws the half capsule; the 2D buckler draws the half of the capsule's slice; the scene script's expected-picture text.
- Out: the hit rule (`bucklerCovers`, `bucklerBlocking`, `applyFrontalDamage`, unchanged); the first-person view dome (`addBucklerViewDome`, unchanged, still sized by `bucklerDomeRadius`); the projector half-orb at the fist (unchanged); ISSUE 26-11-07-03 (the unused per-tone hemisphere path; still unused after this plan, stays open).

## Current state (code at `ca9018e`)

- Block rule: `unbound/kinematics/buckler.hpp:41-69`. `bucklerCentreMm(state)` = feet + `heightMm()/2` (the capsule centre); `bucklerCovers(state, t)` = `|t| >= 1 && dot(aimDirFromViewAngles(state), t) > 0`, `t` from that centre toward the hit's source. Projectiles hit the capsule (`physics/buckler_block.hpp` `applyFrontalDamage` from `resolveProjectileCollisions`, shockwave parts, splash).
- Drawn dome: `src/unbound/animation/buckler_pose.hpp:32` `k_buckler_dome_margin_scale = 1.1`; `bucklerDomeRadius(suit) = H/2 · 1.1`; `bucklerDomeShell(state, now)` / `bucklerFullDomeShell(state)` give `BucklerShell{center = bucklerCentreMm, pole = aimDirFromViewAngles, radius, open}`.
- 3D: `src/unbound/render/entity_effects.cpp:740-757` `addBucklerDome` draws `addBucklerShell` (a hemisphere through `EntityRenderer::addTranslucentHemisphere`, ghost-shell list, cull none) with `bucklerDomePalette(effect, open, flash)` (four equal colours), `bucklerDomeGlow`, `k_glow_buckler_rim_exponent`; with the buckler down and `bucklerBreakFlash > 0`, `bucklerFullDomeShell` with `bucklerBreakPalette`/`bucklerBreakGlow`. Call sites `renderer3d_impl.cpp:1646` (other agents) and `:1712` (own body, not first person); first person `addBucklerViewDome` at `:1589` and `:1724`.
- Shield shell: `EntityRenderer::addTranslucentCapsule(suit_index, feet, inflate, color, glow, rim)` (`entity_renderer.hpp:173-186`): the per-suit capsule mesh, origin at the capsule centre, model matrix `translation(feet + half height) * uniformScale(inflate)` (no rotation, so model axes are world axes). `k_shield_shell_inflate_scale = 1.08` (`entity_visual_tuning.hpp:34`). The ghost-shell list draws cull-none, alpha-blended, depth-sorted by centre (`entity_renderer.hpp:44-56`).
- Shader: `src/unbound/render/shaders/entity.frag`; `v_model_position` is model-space mm (line 69). Uniform block `FragParams` = 4 + 5 vec4 = `EntityFragUniforms` (`entity_shader_uniforms.hpp:108-116`, `static_assert(sizeof == 144)`). The `.spv` files are committed and rebuilt by hand with `tools/shaders/recompile.sh` (`/usr/bin/glslc` is present); `glsl_shader` only embeds them.
- 2D: `src/unbound/render/renderer.cpp:1681-1735` `drawBucklerShell` fills a half disc of the dome radius (`bucklerSliceArc`, `appendArcFan`), clipped at `z >= feet`; `drawBuckler` does the same for the break flash at `k_buckler_break_dome_2d_alpha · b`, then draws the projector's half disc.
- Camera inside a suit: `renderer3d_impl.cpp:1701` `hide_body = cameraInsideAgent(...)` skips the body and the shield and overcharge shells.
- Capsules (`unbound/common/suit/suits.hpp`): light H 1800 r 300, medium 2000 / 500, heavy 2200 / 700.
- Scene script `tools/scene_viewer/scenes/buckler_b_dome.sh` (shots 50, 200, 400, 800 ms; first, third, front, side, 2d; look ±60 degrees).

## Design

The clip is one half-space test in the entity fragment shader:
- `EntityFragUniforms` gains `float clip[4]` (std140 vec4, size 160). `clip.w > 0.5` discards a fragment with `dot(v_model_position, clip.xyz) < 0`. Every existing draw pushes zeros (no clip), so it is unchanged.
- The C++ statement of the branch is the new pure `halfSpaceKeeps(model_position_mm, clip)` in `entity_shader_uniforms.hpp`, like `entityLitColor` for the lighting.

`EntityRenderer::addTranslucentHalfCapsule(suit_index, feet, inflate, pole, color, glow, rim_exponent)`: the capsule mesh and model matrix of `addTranslucentCapsule`, in the ghost-shell list (cull none, so the cut opening shows its inside), with `clip = (pole, 1)`. The mesh's model origin is the capsule centre, which is `bucklerCentreMm`, and a uniform scale keeps a plane through the origin. So the drawn half is exactly the block's half-space, inflated.

`k_buckler_shell_inflate_scale = 1.12` (`entity_visual_tuning.hpp`). It sits outside the shield shell's 1.08, so the two never share a surface when both show: the gap is 4 % of the radius, light 12 mm, heavy 28 mm. Drawn size: light radius 336 mm, half height 1008 mm; heavy 784 / 1232 mm (the dome was 990 / 1210 mm in every direction).

`addBucklerDome` (same name and arguments): with `D = bucklerDomeShell(state, now)` it draws `addTranslucentHalfCapsule(suitMeshIndex(suit), feet, k_buckler_shell_inflate_scale, D.pole, bucklerDomePalette(effect, D.open, f)[0], bucklerDomeGlow(D.open, f), k_glow_buckler_rim_exponent)`. The break flash does the same with `bucklerFullDomeShell(state).pole` and the break palette and glow. `D.radius` is no longer read here. Both 3D call sites (`:1646`, `:1712`) skip it under the same `hide_body` gate as the shield shell.

2D: new pure leaf `src/unbound/render/buckler_slice.hpp/.cpp` (target `//src/unbound/render:buckler_slice`, no deps beyond `<vector>`/`<array>`) builds the polygon `bucklerSliceHalfStadium`. `drawBuckler` fills it as a triangle fan from its vertex centroid (it is convex), in place of the dome's half disc, for the raised dome and the break flash, with the same alphas and the same feet clip. The projector keeps `drawBucklerShell`. Inputs: centre `(sliceCoordinate(slice, centre), centre z)`, core half `segment_length/2 · 1.12`, radius `r · 1.12`, cut normal `(dot(pole_xy, slice.direction), pole.z)`.

No sim, wire, map, config or key change. Threads: render only.

### Public API sketch

```cpp
// src/unbound/render/entity_shader_uniforms.hpp
struct EntityFragUniforms {
    float palette[16];
    float glow[4];
    float tone_glow[4];
    float light[4];
    float tone_specular[4];
    float view[4];
    float clip[4];  ///< xyz: model-space half-space normal; w > 0.5: discard where dot < 0
};
static_assert(sizeof(EntityFragUniforms) == 160);

/// \brief Whether entity.frag keeps a fragment at model-space `model_position_mm` under `clip`
///   (the written definition of the shader's half-space branch): true when `clip[3] <= 0.5`;
///   otherwise true iff `dot(model_position_mm, (clip[0], clip[1], clip[2])) >= 0`. The
///   boundary plane is kept. Pure, constexpr.
[[nodiscard]] constexpr bool halfSpaceKeeps(std::array<float, 3> const& model_position_mm,
                                            float const clip[4]);
```

```cpp
// src/unbound/render/entity_renderer.hpp
/// \brief Submits the half of a TRANSLUCENT capsule shell on the `pole` side: the mesh, anchor
///   and `inflate_scale` of addTranslucentCapsule, keeping exactly the fragments whose
///   model-space position (relative to the capsule centre, feet + half height, before the
///   scale) has `dot(position, pole) >= 0` (EntityFragUniforms::clip). Drawn cull-none in the
///   ghost-shell list like addTranslucentHemisphere, so the cut opening shows the inside and a
///   camera inside the shell sees it. `glow` and `rim_exponent` as for addTranslucentCapsule.
/// \pre `pole` unit.
/// \detail `suit_index` out of range or `color.a <= 0` draws nothing.
void addTranslucentHalfCapsule(int suit_index, Vec3 const& feet_pos_mm, double inflate_scale,
                               Vec3 const& pole, SDL_FColor const& color, float glow = 0.0f,
                               float rim_exponent = 0.0f);
```

```cpp
// src/unbound/render/entity_visual_tuning.hpp
/// \brief The buckler shell's scale about the capsule centre: outside the shield shell
///   (k_shield_shell_inflate_scale), so the two never share a surface.
inline constexpr double k_buckler_shell_inflate_scale = 1.12;
static_assert(k_buckler_shell_inflate_scale > k_shield_shell_inflate_scale);
```

```cpp
// src/unbound/render/entity_effects.hpp, addBucklerDome's new \brief and \detail
/// \brief `state`'s buckler as others see it: the half of its capsule it guards. With
///   `D = bucklerDomeShell(state, now)`, `f = bucklerFlash(presentation, now)` and
///   `b = bucklerBreakFlash(presentation, now)`:
///   - when `D` is set: `addTranslucentHalfCapsule(suitMeshIndex(suit), feet,
///     k_buckler_shell_inflate_scale, D.pole, bucklerDomePalette(effect_color, D.open, f)[0],
///     bucklerDomeGlow(D.open, f), k_glow_buckler_rim_exponent)`;
///   - when `D` is `nullopt` and `b > 0`: the same with `bucklerFullDomeShell(state).pole`,
///     `bucklerBreakPalette(effect_color, b)[0]` and `bucklerBreakGlow(b)`;
///   - otherwise nothing.
/// \detail The drawn half is the block's: the capsule centre is `bucklerCentreMm` and the pole
///   `aimDirFromViewAngles` (committed look; the ego is passed on the frame's look).
```

```cpp
// src/unbound/render/buckler_slice.hpp
namespace unbound::render {

/// \brief The front half of an upright stadium (the slice of an upright capsule through its
///   axis) as a convex polygon in the slice plane's (s, z) millimetres: the stadium of centre
///   (`centre_s_mm`, `centre_z_mm`), vertical core from `centre_z_mm - core_half_mm` to
///   `centre_z_mm + core_half_mm` and radius `radius_mm`, intersected with
///   `{p : dot(p - centre, (cut_s, cut_z)) >= 0}` and with `{p : p.z >= min_z_mm}`.
/// \pre `core_half_mm >= 0`, `radius_mm > 0`, `arc_segments >= 2`.
/// \detail Empty when `hypot(cut_s, cut_z) < 1e-6` (the cut normal across the slice) or when
///   the intersection has no area. Otherwise counter-clockwise in (s, z), no repeated vertex;
///   each half circle of the stadium is approximated by `arc_segments` chords whose vertices
///   lie on the circle; the cut and the floor add their crossing points exactly. Every vertex
///   lies in both half-planes (to 1e-9 mm) and within `radius_mm` (+1e-9) of the core; the
///   stadium point farthest along the cut normal is a vertex or lies on an edge. With
///   `min_z_mm` at or below the stadium's lowest point the polygon's area is half the
///   chord-approximated stadium's (central symmetry). Pure.
[[nodiscard]] std::vector<std::array<double, 2>> bucklerSliceHalfStadium(
    double centre_s_mm, double centre_z_mm, double core_half_mm, double radius_mm, double cut_s,
    double cut_z, double min_z_mm, int arc_segments);

}  // namespace unbound::render
```

`renderer.cpp` `drawBuckler`'s doc: "its half stadium (`bucklerSliceHalfStadium` of the capsule's slice scaled by `k_buckler_shell_inflate_scale` about its centre, cut normal `(dot(pole_xy, slice.direction), pole.z)`, floor at the feet)" in place of "its half disc".

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/entity_shader_uniforms.hpp` (one field, one function) | `:entity_shader_uniforms` | 32 |
| `render/entity_renderer.hpp` (one method) | `:entity_renderer` | 27 |
| `render/entity_effects.hpp` (doc only) | `:entity_effects` | 21 |
| `render/entity_visual_tuning.hpp` (one constant) | its target | small |
| `render/buckler_slice.hpp` (new) | `:buckler_slice` | 0 today |
| `shaders/entity.frag` + `.spv` | `:entity_frag` | via the renderer |
| `renderer.cpp`, `renderer3d_impl.cpp`, `entity_renderer.cpp`, `entity_effects.cpp` | cpp | — |
| `tools/scene_viewer/scenes/buckler_b_dome.sh` | comment | — |

12 files, 2 modules (render, tools comment), about 90 coder turns. No header the whole tree includes.

### Derived data

- `entity.frag.spv` must be regenerated (`tools/shaders/recompile.sh`); `recompile.sh --check` must pass.
- Scene shots `generated/sv/buckler-5b-dome/` are stale; the art-critic re-judges from the updated script.
- No kernel hash, snapshot, map or hold table.

## Acceptance criteria

- `sizeof(EntityFragUniforms) == 160`; `entity.frag` declares the matching `vec4 clip` last in `FragParams` and discards exactly as `halfSpaceKeeps`; every draw but `addTranslucentHalfCapsule` pushes a zero clip.
- `addBucklerDome` calls `addTranslucentHalfCapsule` with the scale, pole, colour and glow its doc names; no hemisphere is drawn for the outside dome any more; `addBucklerViewDome` and the projector are unchanged.
- The 2D buckler's dome is the `bucklerSliceHalfStadium` polygon; the projector half disc is unchanged.
- In the updated scene shots at 400 ms, for each suit from front, side and third: the shell hugs the body (its outline within the capsule's silhouette grown by 12 %), on the look side only, turning with ±60 degrees of pitch; in 2D a half stadium on the facing side.
- `tools/run_tests.sh`, `tools/shaders/recompile.sh --check`, the dependency and unused-deps checks pass.

## Test contract

- `halfSpaceKeeps`: `clip.w` 0 and 0.5 -> always true; `w` 0.51 or 1: a point on the normal's side true, opposite false, on the plane true; points at `±1e-3` mm off the plane on each side.
- `bucklerSliceHalfStadium`: classes
  - cut normal straight up (0, 1): the upper half (core top and upper semicircle), area half; straight forward (1, 0): the front half-stadium; diagonal (1, 1) normalised or not (the length does not matter);
  - `core_half_mm == 0` (a circle): a half disc;
  - floor: `min_z_mm` below the lowest point (no effect), at the centre (with an upward cut: unchanged area; with a forward cut: a quarter of the stadium), above the top (empty);
  - degenerate: normal (0, 0) and `hypot < 1e-6` -> empty;
  - for each class: convex and counter-clockwise, every vertex in both half-planes and within the stadium, the farthest stadium point along the normal reached.
  Boundaries at `hypot` exactly `1e-6` ± one unit are not required (float noise); the documented `< 1e-6` is.
- `EntityRenderer::addTranslucentHalfCapsule` and `addBucklerDome` are GPU-bound: covered by the scene shots and the acceptance criteria. Smoke: the scene script `buckler_b_dome.sh` run by the orchestrator for the art-critic.
- Must not test: 1.12, the alphas, glow numbers, the chord count.

## Playtest steps

- P-WPN-79 Buckler shell (`./play --host` with a buckler in your melee slot, plus a second client `./play --connect 127.0.0.1` watching you; `/force bot spawn 0 1` to shoot at you).
  - Correct (third person, F5, and on a second client watching you): the raised buckler is a translucent half capsule, slightly larger than the suit, on the side you look to, tilting with the look up and down; shots that pass beside it visibly miss it, shots into it flash it. In first person: the same faint view dome as before. In 2D: a half stadium on the facing side.
  - Wrong: the old big half sphere; the half capsule on the back; flicker between the shell and the shield shell when hit from behind while blocking.
  - Over-corrected: the shell invisible when it covers the body; the cut edge drawn as a hard line.

## Sequencing

1. `entity_shader_uniforms.hpp` (field, `halfSpaceKeeps`), `entity.frag` branch, `recompile.sh`; existing draws push zero. Builds and renders as before.
2. `EntityRenderer::addTranslucentHalfCapsule` (+ `.cpp`), `k_buckler_shell_inflate_scale`.
3. `addBucklerDome` (+ doc), the `hide_body` gate at both call sites in `renderer3d_impl.cpp`.
4. `buckler_slice.hpp/.cpp` and its target; `drawBuckler` in `renderer.cpp`.
5. `buckler_b_dome.sh` expected-picture text (half capsule, half stadium).

Disjoint from `PLAN-melee-crosshair`, `PLAN-host-map-load-box`, `PLAN-melee-line-of-sight`, `PLAN-boom-blaster-push`; `PLAN-depth-precision` also edits `entity_renderer.cpp` (its pipeline compare op): run them one after the other.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, `\pre` where real.
- [x] Every number has a source (1.12: engineering, above the shield's 1.08; sizes recomputed from the suit table).
- [x] Every "Current state" claim cited from code at `ca9018e`.
- [x] Geometric premise: the shell's half-space equals the block's by construction (same centre, same pole, uniform scale about the centre); no probe needed. Derived data listed (.spv, scene shots).
- [x] P-WPN-79 free (P-WPN-77/78 claimed by the boom blaster and melee plans); ISSUE 26-11-07-03 exists.
- [x] No new dependency edge kind.
- [x] Blast radius filled; no tree-wide header.
- [x] No sim change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.

Not established: how the half capsule reads against the held weapon and arms that stick out of the hit capsule (they show through the translucent shell); the art-critic judges it on the shots.
