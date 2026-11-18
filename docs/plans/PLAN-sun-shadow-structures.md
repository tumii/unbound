# PLAN-sun-shadow-structures: structures cast and take the sun's shadow

Status: ready
Pair: low
Requires: `PLAN-sun-shadow-terrain` merged (`ShadowMap`, `ShadowBinding`, `depth_only.frag`, the backend's shadow members).
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-31, stage 1, of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 26)
Concept sources: none (render-only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Towers, bases, bridges and pipes throw shadows on the ground and on each other, and stand in the shadow of hills.
After `PLAN-sun-shadow-terrain` only terrain casts and receives, so a base on a sunlit plain has no shadow and a roofed floor is still lit through its roof.

## Scope

- In:
  - Structures and styled region walls are drawn into the map's shadow map; the map is fitted to terrain and structures together.
  - `structure.frag` multiplies its key term by the shadow lookup, exactly as `terrain.frag` does.
- Out (non-goals and follow-ups): entities, the contact shadow, the graphics key, local lights; any change to `terrain.frag`, `shadow_fit` or `shadow_map`.

## Current state

Read at `947a6d7`; `TerrainRenderer`, `ShadowMap`, `ShadowBinding`, `terrain.frag` and the backend as `PLAN-sun-shadow-terrain` leaves them.

- `render/structure_renderer.cpp`: one vertex and one index buffer for the structure mesh and the styled region walls (`buildStructureMesh`, `buildStyledRegionWallMesh`; vertices `StructureVertex`, positions in world mm; draws `m_draws` and `m_wall_draws`, each a `StructureBatch {first_index, index_count, style}`); two pipelines (both sides; walls with the back side culled) from `structure.vert` (`VertParams { mat4 mvp; }`, four vertex attributes) and `structure.frag`; the fragment shader is created with 3 uniform buffers and no sampler; `render` pushes rubber and local lights at slots 1 and 2 after each bind in its `draw_runs` lambda and slot 0 per batch through `makeStructureFragUniforms` (eight `vec4`, 128 bytes).
- `structure.frag` computes `light` as `terrain.frag` does and has `v_world_pos`, `v_normal`, `u.light_dir`.
- `structure_renderer_test.cc` line 14 pins `sizeof(StructureFragUniforms)` at 128 and calls `makeStructureFragUniforms` with seven arguments.

## Design

Module `render`. No new target. New target edges, each needing its line in `scripts/dependency_rules.txt`: `render:structure_renderer -> render:shadow_fit`, `render:structure_renderer -> render:shadow_map`, `render:structure_renderer -> render:depth_only_frag`.

Everything mirrors the terrain plan; where this plan says "as terrain's", copy the terrain renderer's code of the same name.

- `StructureRenderer`:
  - a third pipeline `m_pipeline_shadow`: `structure.vert` with `depth_only.frag`, the same four-attribute vertex layout, no colour target, cull none, depth test and write on with `k_depth_compare_op`, depth format `k_depth_format`;
  - `renderDepth(cmd, pass, matrix)`: pushes `matrix` as the vertex block and draws every batch of `m_draws` and `m_wall_draws` through it;
  - `boundsMm()`: the box of every uploaded vertex position, empty for an empty renderer;
  - the fragment shader is created with 1 sampler; `render` takes a last parameter `ShadowBinding const& shadow`, binds texture and sampler at fragment sampler slot 0 after each bind in `draw_runs` and passes `shadow.uniforms` to `makeStructureFragUniforms`.
- `structure.frag`: the `shadow_map` sampler at `set = 2, binding = 0`, `mat4 shadow_matrix` and `vec4 shadow_params` after `light_ambient`, the three constants and `sunShadow` copied from `terrain.frag` character for character, and the key term `k_diffuse * lambert * sunShadow(v_world_pos, n, u.light_dir.xyz) * u.light_key.rgb`.
- `renderer3d_impl.cpp`: the fit becomes `shadowFit(render::unionBounds(m_terrain->boundsMm(), m_structure->boundsMm()), ...)` (skipped only when that union is empty); the draw callback also calls `m_structure->renderDepth(cmd, pass, fit.matrix.data())`; the frame's binding is also passed to `m_structure->render`.

### Public API sketch

`structure_renderer.hpp`:

```cpp
/// \brief The structure fragment uniform block, std140-trivial (thirteen vec4, 208 bytes): the
///   eight members documented above, then `shadow` (render/shadow_fit.hpp ShadowFragUniforms).
struct StructureFragUniforms {
    // ... the eight existing members ...
    render::ShadowFragUniforms shadow;
};
static_assert(sizeof(StructureFragUniforms) == 208);

/// (existing text kept) ... and `shadow` copied unchanged, whatever `overview` is.
[[nodiscard]] StructureFragUniforms makeStructureFragUniforms(
    float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview,
    HeightRangeMm const& range, StructureStyle const& style, render::SceneLight const& light,
    render::ShadowFragUniforms const& shadow);

    /// \brief The box of every vertex this renderer draws (structures and styled region walls),
    ///   world mm; empty (`min > max`) for an empty renderer.
    [[nodiscard]] render::ShadowBounds boundsMm() const;

    /// \brief Records every structure and styled region wall into `pass` as depth only,
    ///   transformed by `matrix` (16 floats, column-major, world mm to clip).
    /// \pre `pass` has a depth target of `k_depth_format` and no colour target.
    /// \detail No culling and no depth bias. A no-op for an empty renderer.
    void renderDepth(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const matrix[16]);
```

`render` gains the last parameter `ShadowBinding const& shadow`, documented as terrain's.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:structure_renderer` | 15 | block, `make`, `render` signature, two added members |
| `//src/unbound/render:backend_3d` | 12 | `renderer3d_impl.cpp` |

Size: 5 source files (one an existing test file, call-site and size fixes only), one regenerated `.spv`, `BUILD.bazel`, three rule lines; about 60 coder turns.

### Derived data

- `shaders/structure.frag.spv`: regenerated; `tools/shaders/recompile.sh --check` must pass.
- The shadow map of a map whose structures rise above or reach beyond its terrain grows (the fit takes the union), so its texel may be coarser than after the terrain plan.
- Scene pictures with structures on maps with a disc change.

## Acceptance criteria

- `structure.frag`'s `sunShadow`, its three constants and the two added `FragParams` members are identical to `terrain.frag`'s; `main` differs from before only in the key term.
- `sizeof(StructureFragUniforms) == 208` is asserted; the structure fragment shader is created with 3 uniform buffers and 1 sampler; `render` binds the shadow texture and sampler after each pipeline bind.
- `renderer3d_impl.cpp` fits the shadow map to the union of both renderers' bounds and draws both into it.
- `scripts/dependency_rules.txt` holds the three new lines and no other.
- `terrain.frag` and its `.spv` are unchanged.
- `tools/shaders/recompile.sh --check`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `structure_renderer.hpp` and `shadow_fit.hpp` only.

- `makeStructureFragUniforms`: `shadow` equals the argument member by member, for `overview` false and true, for `noShadow()` and for `packShadow` of a fit; every member documented before is unchanged by it (the overview outline substitution included).
- `sizeof(StructureFragUniforms)` equals the eight `vec4` plus `sizeof(ShadowFragUniforms)`.
- Not to test: the shader text, GPU output, `boundsMm` and `renderDepth` (need a device).

## Playtest steps

**P-REN-116 Structures cast and take shadows.**
Settings: 3D view, default graphics config, 1280x720. Maps: `drydock_ta` and `katabatic_ta` (sun, bases and towers), `skatepark` (moon, two floors), `rolling_hills` (none).
- Correct: every tower and base has a shadow on the ground pointing away from the sun disc, about as long as the structure is tall divided by the tangent of the sun's height (a 20 m tower under a 40 degree sun: about 24 m); a structure behind a hill, seen from the sun, is as dark as the hill's shadow. On `skatepark` the lower floor and its pipes are dark except in the moonlit patches under the entrances, and the upper floor's stadium walls shade the floor beside them. `rolling_hills` is unchanged.
- Wrong: a structure's own sunlit faces striped or speckled; a lit seam where a wall meets the ground on the shadow side; a tower's shadow detached from its base by more than about a metre; structure and terrain disagreeing about where a shadow's edge is.
- Over-corrected: not applicable.

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green.

1. `structure_renderer.hpp/.cpp`: `boundsMm`, the shadow pipeline, `renderDepth`; BUILD deps and the three rule lines.
2. One commit: `structure.frag` and its `.spv`; `StructureFragUniforms`, `makeStructureFragUniforms`, the sampler count and binds, `render`'s parameter; the call-site and size fixes in `structure_renderer_test.cc`; `renderer3d_impl.cpp` passing the frame's binding to `m_structure->render`. Structures now take the terrain's shadows.
3. `renderer3d_impl.cpp`: the union fit and `m_structure->renderDepth` in the draw callback. Structures now cast.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none new).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No probe beyond `sun-shadow-1` (cited in `PLAN-sun-shadow-fit`).
- [x] Playtest and issue IDs are free or exist (P-REN-116); no "with tests" in coder steps.
- [x] The three new edges are inside `render` and named; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: anything that needs a GPU; the bias on thin structures (a plate thinner than the bias plus a texel may leak light on its shaded side) and on curved pipes; how much the union of bounds coarsens the texel on maps with tall structures (the probe measured terrain height only; skatepark's 286 m range already includes its two floors).
