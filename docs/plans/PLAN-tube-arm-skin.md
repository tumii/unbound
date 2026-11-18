# PLAN-tube-arm-skin: striped tube arms drawn as one skinned tube

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md, through docs/plans/PLAN-mesh-lod.md piece 4 (first half: stripe chains as skinned tubes)
Concept sources: none (render-only; the tube arms' behaviour is unchanged)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In the mesh model, MERC's and CORE's auxiliary tube arms are built from about 130 primitives per tube. Each of the 16 pieces is a joint sphere plus a cylinder, and there are three glowing stripes, each a chain of 17 spheres and 16 cylinders.
That is 528 of a CORE heavy's 790 entity draws, and almost half of its CPU draw-building time. Instancing made submitting those draws cheap; building them still costs `render.agents` every frame.
This plan draws each such tube as one `addSkinnedTube`, closed by a flat root cap and a tip sphere: 3 draws per tube. The CORE tentacles and stalks are already drawn this way.

## Scope

- In:
  - `addTubeArms`, branch `SuitModel::k_mesh` with `AuxArmStyle::k_striped_tube` (MERC and CORE): one skinned tube per curve through the `tubeDrawSegments(curve, true)` joints, one elliptic root cap, one tip sphere.
  - A pure ring builder `tubeArmSkinRings`.
  - Removal of the two constants only the old stripe chains used.
- Out (non-goals and follow-ups):
  - The `k_capsule` and `k_body` tube chains (unchanged).
  - DEEP's `k_telescoping` tubes (unchanged).
  - The tube paths (`animation/tube_switch.hpp`) and every item of issue 26-10-19-03 other than (d) and (e).
  - Sub-pixel skipping of far primitive groups (PLAN-mesh-lod piece 4, second half).
  - Thinning tube-arm rings by screen size, as `addStripedTube` does.
  - Batching tube skins with each other.

## Current state

- `addTubeArms` (`src/unbound/render/entity_effects.cpp:1345-1430`, Doxygen at `entity_effects.hpp:942-966`), per `TubeCurve` of `tubeCurves(...)`, in the mesh model with `k_striped_tube`:
  - Body: for each of the `k_tube_draw_segments = 16` pieces of `tubeDrawSegments(curve, true)`, `addSphere(start, half_depth, armor_color)`. Unless the piece is shorter than 1e-6 mm, also an `addOrientedCylinder` (round piece) or an `addOrientedEllipticCylinder` (flattened piece) in `armor_color`. Then `addSphere(last end, last half_depth, armor_color)`.
  - Stripes: `k_tube_stripe_count = 3` stripes at `θ = 2πk/3`. Each is a sphere of `ρ = π r / k_tube_draw_sides` (`k_tube_draw_sides = 12`) at each of the 17 joint points `joint + across (half_width + ρ/2) cos θ + normal (half_depth + ρ/2) sin θ`, plus a cylinder of `ρ` between consecutive points, in `body_color` with glow `glowForAlpha(k_glow_tube_stripe, 1.0f)`.
  - Per tube that is 33 + 3 x 33 = 132 draws.
  - The light suit's carrier-arm row reads 267 = 2 x 132 + 3 (probe agent-draws-3). The heavy's reads 541 = 4 x 132 + 13.
- `tubeDrawSegments` (`entity_effects.hpp:927-940`): with `flatten` true, the section's width : depth is `w = f + (1 - f) min(1, i / k_tube_flatten_segments)`, with `half_width = r sqrt(w)`, `half_depth = r / sqrt(w)`.
  - From piece 4 on the section is round.
  - `across = cross(axis, normal)`, so `across x normal = -axis`.
- `EntityRenderer::addSkinnedTube(rings, palette, emissive_glow)` (`entity_renderer.hpp:510-526`):
  - Draws one closed-sided, open-ended skin through `TubeRing {center_mm, across_mm, normal_mm}` (elliptic sections allowed), lit, with smooth normals.
  - `palette[MeshTone::k_primary]` colours the sides; `palette[MeshTone::k_emissive]` colours the stripes and adds the emissive term at `emissive_glow`.
  - `\pre`: each ring's axes are perpendicular and non-zero, and `across x normal` points against the direction to the next ring.
  - At most `k_tube_skin_max_rings = 24` rings per piece; more are split into pieces.
  - Pieces outside the view are culled. The ends are open.
- The skin mesh (`tube_skin.hpp:14-45`) has `k_tube_skin_sides = 24` sides and 3 stripes of `k_tube_skin_stripe_sides = 2` sides, on sides 0-1, 8-9 and 16-17. Their centres sit at 15°, 135° and 255° from `across` toward `normal`, each 30° wide. The old stripe rods were `2ρ = 2πr/12` wide, also 30° of the circumference.
- `addStripedTube` (`entity_effects.cpp:2024-2052`) passes the palette `{body, body, body, stripe}` (index 3 = `k_emissive`) and closes its ends with two spheres.
- `entity_effects_test.cc:1814-1815` pins `k_tube_stripe_count == 3` and `k_tube_draw_sides >= 2 * k_tube_stripe_count`. Nothing else outside `addTubeArms` uses those two constants. `k_glow_tube_stripe` (`glow_tuning.hpp:100`) stays in use.
- Issue `low-26-10-19-03-*` (d): "Mesh tubes are primitives (...) about 80 per tube (...); the plan's swept 16x12 mesh and its draw-budget claim are unmeasured". (e): "The stripes cannot be observed by a test".

## Design

- **Module and files:** `render` only. `entity_effects.hpp` and `.cpp`, plus `entity_effects_test.cc`, where only the two lines naming the removed constants are deleted. No new target, no new dependency: `entity_effects` already depends on `entity_renderer` and `tube_skin`.
- **Ring builder:** `tubeArmSkinRings(segments)`, pure:
  - ring `j` for `j < n` is `{segments[j].start, segments[j].across * half_width_j, segments[j].normal * half_depth_j}`;
  - ring `n` is `{segments[n-1].end, segments[n-1].across * half_width_{n-1}, segments[n-1].normal * half_depth_{n-1}}`. These are the joints and frames the old stripe chains used.
  - With 16 pieces that is 17 rings, which is at most `k_tube_skin_max_rings`, so each tube is one skin piece.
  - Since `across x normal = -axis`, the frames meet `addSkinnedTube`'s `\pre`.
  - Zero-length pieces give coincident rings (degenerate triangles, nothing visible), as their skipped cylinders do today.
- **Drawing,** in the mesh model with `k_striped_tube`, per curve with non-empty segments:
  1. `addSkinnedTube(tubeArmSkinRings(segments), {armor_color, armor_color, armor_color, body_color}, glowForAlpha(k_glow_tube_stripe, 1.0f))`.
  2. Root cap: `addOrientedEllipticCylinder(segments[0].start - axis0 * k_tube_root_cap_half_length_mm, axis0, segments[0].across, segments[0].normal, half_width_0, half_depth_0, k_tube_root_cap_half_length_mm, armor_color)`.
     - `axis0` is piece 0's unit direction. When piece 0 is shorter than 1e-6 mm, `axis0` is `cross(normal_0, across_0)`, which is the same direction by the frame rule.
     - The cap's outer face lies on ring 0, so it closes the elliptic opening flush, like the flat end of today's first elliptic cylinder.
  3. Tip: `addSphere(segments[n-1].end, half_depth_{n-1}, armor_color)`. The tip section is round, so this closes it, as today's end sphere does.
- **Look changes** (decided by the developer 2026-11-18: smooth skin, flat stripes):
  - The tube becomes one smooth 24-sided skin instead of 12-sided pieces joined by spheres.
  - The stripes become flat glowing bands flush with the skin instead of raised rods.
  - The band centres move 15° about the tube: from 0°, 120°, 240° to 15°, 135°, 255°, measured from `across` toward `normal`.
  - The stripe colour and glow are unchanged (`body_color`, `k_glow_tube_stripe`).
- **Numbers:**
  - `k_tube_root_cap_half_length_mm = 1.0` (engineering: a disc thin enough to stay inside the pack; any value that keeps the cap behind ring 0 is equivalent). Lives in `entity_effects.hpp`.
  - Draws per striped tube: 3, down from 132.
  - Per agent (from probe agent-draws-3's rows, minus 129 per tube): CORE heavy 790 becomes 274, MERC heavy 695 becomes 179, CORE light 372 becomes 114, MERC light 350 becomes 92.
- **Removed:** `k_tube_draw_sides` and `k_tube_stripe_count`, the stripe arithmetic in `addTubeArms`, and their two test lines.
- **Doxygen:** `addTubeArms`'s Doxygen is rewritten for the `k_mesh`/`k_striped_tube` case below. The other cases keep their text.
- **Issue:** 26-10-19-03 (d) and (e) are fixed: the stripes are the skin's tones, and the rings are tested through `tubeArmSkinRings`. The orchestrator ticks them.

### Public API sketch

```cpp
// src/unbound/render/entity_effects.hpp

/// \brief Half length of the flat disc that closes a mesh-model striped tube at its root.
inline constexpr double k_tube_root_cap_half_length_mm = 1.0;

/// \brief The skin rings of a tube cut into `segments` (as `tubeDrawSegments` returns them): one
///   ring per piece start, `{start, across * half_width_mm, normal * half_depth_mm}` of that piece,
///   then one ring at the last piece's end with the last piece's frame and section. `n` pieces give
///   `n + 1` rings; no pieces give no ring. Pure.
/// \detail Ring `j`'s `across_mm x normal_mm` is `-(half_width_j * half_depth_j) * axis_j` for the
///   frames `tubeDrawSegments` builds, so the rings meet `EntityRenderer::addSkinnedTube`'s `\pre`.
[[nodiscard]] std::vector<unbound::render3d::TubeRing> tubeArmSkinRings(
    std::span<TubeDrawSegment const> segments);

/// (addTubeArms' Doxygen, `k_mesh` with `k_striped_tube`, replaces the primitive and stripe-chain
///   text:) per curve, with `S = tubeDrawSegments(curve, true)` non-empty: one
///   `addSkinnedTube(tubeArmSkinRings(S), {armor_color, armor_color, armor_color, body_color},
///   glowForAlpha(k_glow_tube_stripe, 1))` -- the skin's three emissive bands are the stripes;
///   one `addOrientedEllipticCylinder` of `S[0]`'s across, normal, half width and half depth and
///   half length `k_tube_root_cap_half_length_mm`, centred that far behind `S[0].start` along
///   piece 0's axis (its outer face on the first ring); and `addSphere(S.back().end,
///   S.back().half_depth_mm, armor_color)`. Three draws per tube.
```

### Blast radius

| changed header | target | dependents (`rdeps`) |
|---|---|---|
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |

- Size: 3 files (the header, its `.cpp`, two deleted test lines), one module, about 25 to 40 coder turns.

### Derived data

None. No mesh tables, shaders, snapshot, kernel hash or hold tables change. `tubeCurves` and `tubeDrawSegments` are unchanged.

## Acceptance criteria

- `entity_effects.hpp` declares `tubeArmSkinRings` and `k_tube_root_cap_half_length_mm` as sketched, and no longer declares `k_tube_draw_sides` or `k_tube_stripe_count`.
- In `addTubeArms`, the `k_mesh` with `k_striped_tube` branch calls exactly `addSkinnedTube`, `addOrientedEllipticCylinder` and `addSphere`, once each per curve with segments. It has no stripe loop and no per-piece `addSphere` or `addOrientedCylinder`.
- The `k_capsule`/`k_body` branch and the `k_telescoping` branch are byte-identical to before (diff).
- `addTubeArms`'s Doxygen states the three draws as in the sketch.
- `tools/run_tests.sh` is green, including the tester's `tubeArmSkinRings` tests.
- Art critic, on before/after shots (main vs branch) of `tools/scene_viewer/scenes/faction_c_tubes.sh` (at 2.5 m, and again with `--distance 5000`) and `tubes_a_switch.sh` (mesh model):
  - the MERC and CORE tubes read as continuous tubes with three glowing bands each, in the same colours as before;
  - no gap or open end at the root or the tip;
  - no band breaks at a joint;
  - DEEP's tubes and both body-model tubes unchanged.

## Test contract

`tubeArmSkinRings` (headless, gtest; build inputs with `tubeDrawSegments` of a `TubeCurve`, and by hand):
- **Sizes:** empty segments give no ring; 1 piece gives 2 rings; `k_tube_draw_segments` pieces give `k_tube_draw_segments + 1` rings.
- **Positions:** ring `j < n` has its centre at `segments[j].start`; the last ring has its centre at `segments[n-1].end`.
- **Axes:** ring `j < n` has `across_mm = across_j * half_width_j` and `normal_mm = normal_j * half_depth_j`; the last ring has the last piece's axes. Lengths equal the half width and half depth, within 1e-9 relative.
- **Pre-condition relation,** for every ring of a `tubeDrawSegments(curve, true)` input on a curved `TubeCurve`:
  - `dot(cross(across_mm, normal_mm), next_centre - centre) < 0` for every ring with a next ring at a distinct centre;
  - `dot(across_mm, normal_mm)` is within 1e-9 of 0, relative to the product of their lengths.
- **Flattened base:** for `f != 1`, ring 0's axis lengths differ (`half_width_0 != half_depth_0`), and rings from `k_tube_flatten_segments` on have equal lengths.
- **Smoke:** a medium suit's `tubeCurves` at rest. For each curve, `tubeArmSkinRings(tubeDrawSegments(curve, true))` has 17 rings. Every ring centre lies within the axis-aligned box of `curve.control_mm` (a cubic span stays inside its control points' hull).
- **Do not test:**
  - `k_tube_root_cap_half_length_mm`'s value;
  - colours, glow levels, or draws issued (no draw sink: issue 26-10-12-01);
  - the skin mesh itself (covered by `tube_skin_test`).

## Playtest steps

- P-REN-102 Tube arms as skins (target machine, 1920x1080, `suit_model = mesh`; chat `/force bot spawn 0 4 h` and `/force bot spawn 1 4 h`, MERC and CORE heavies):
  - Look at the tube arms from 2 m, 5 m and 20 m, at rest and through a weapon switch.
  - Correct: smooth tubes with three thin glowing bands in the player's body colour; the root sits closed on the pack; the tip is round; the bands stay visible at 20 m in the bloom.
  - Wrong: a dark gap or hole at the root or tip; bands missing, white, or broken at joints; tubes inside out (invisible from one side).
  - Over-corrected: bands so bright or wide that the tube reads as a light strip.
  - Then F3 facing 16 CORE heavies (`/force bot spawn 1 16 h`, about 10 m): `render.agents` lower than in P-PERF-12's post-merge figure.

## Sequencing

1. Add `k_tube_root_cap_half_length_mm` and `tubeArmSkinRings` (declaration, Doxygen, implementation). Builds green; nothing calls it yet.
2. Switch the `k_mesh`/`k_striped_tube` branch of `addTubeArms` to the three draws, and rewrite its Doxygen. Remove `k_tube_draw_sides`, `k_tube_stripe_count` and the stripe arithmetic, and delete `entity_effects_test.cc`'s two lines that name the removed constants (the tree must build; the tester owns every other test change). Builds green.

Disjoint from plans that do not edit `src/unbound/render/entity_effects.*`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (132 = 16 + 16 + 1 + 3 x (17 + 16); 267 = 2 x 132 + 3 and 541 = 4 x 132 + 13 against agent-draws-3).
- [x] Every "Current state" claim is cited from code read for this plan (`entity_effects.{hpp,cpp}`, `tube_skin.hpp`, `entity_renderer.hpp`, `entity_effects_test.cc`).
- [x] No geometry premise beyond the ring frames, which follow from `tubeDrawSegments`' stated rule (`across = cross(axis, normal)`); probe agent-draws-3 (BASE `3986fe3`) for the counts.
- [x] Playtest ID P-REN-102 is free; issue 26-10-19-03 exists; no scene shot times added; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
