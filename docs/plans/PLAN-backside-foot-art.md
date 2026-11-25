# PLAN-backside-foot-art: the spine ridge's foot as the trunks' base, DEEP's foot scaled, no trunk slivers

Status: ready
Pair: art-ultra (the developer's choice of item and the plan's result are judged mainly by how they look; the hard limits are existing contracts)
Order: the next backside plan. It is sub-plan (c) of `PLAN-backside-thruster-fields`. It may run after or beside `PLAN-backside-shoulder-waist-fields`; the only shared file is `entity_effects.hpp`, and this plan touches it only if the sliver fix lands there, so run them one after the other. After it: the heavy main rows (a normal plan, to be planned), then `PLAN-backside-handover`.
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9), and the art critic's findings on the main roots (ISSUE 26-11-24-16, -17, -19).
Concept sources: `docs/background/core.md`, `docs/background/deep.md` (faction looks: CORE grown muscle, DEEP scale mail). No guidance CSV row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

From behind, CORE's main trunks look pressed onto the glutes beside a narrow bulb, not grown out of the spine. DEEP's foot is a smooth glossy wedge with two horn tips on a scale-mail suit. Thin cyan slivers run along CORE trunk outlines at grazing angles.

The developer decided:
- **CORE (and the shared foot):** the foot flares to at least the root pair's width, and each main trunk blends into it through a soft fillet;
- **DEEP:** the foot continues the spine's scale pattern and loses its tips;
- **slivers:** gone.

The heavy's crossing rows (ISSUE 26-11-24-18) are a separate plan.

## Scope

- In:
  1. **Flare.** The spine foot's half width grows linearly from `W = k_spine_foot_half_width_mm[suit]` at the stow floor `F` to `W + D` at the ridge's bottom `B`.
     - `D = k_spine_foot_flare_mm[suit]` (new), art-tuned in `[25, 45]` mm. 25 makes the bottom at least as wide as the outermost root plus the stalk radius on medium and heavy (67 + 25 = 92 mm); 45 is the probed cap.
     - Spine only: MERC's pack fall keeps today's shape.
  2. **No tips.** The spine foot's lower outer edge is rounded: its bottom term goes through `smax_{2t}` instead of a hard `max`, spine only.
  3. **Fillets.** The drawn foot (CORE's chest skin and DEEP's ridge mesh) unites, by a smooth union, a short capsule along each main trunk's root tangent. Each trunk then leaves the foot through a fillet. `spineRidgeOutsideMm` itself does not change, so every trunk clause stays.
  4. **DEEP pattern.** The DEEP ridge mesh's vertices below `F` take a mail axis across the body, with their own skin-ring bake, so the scale pattern does not fade to plain on the down-facing foot.
  5. **Slivers.** No stripe shows along a trunk's outline from any camera (ISSUE 26-11-24-19).
  6. ISSUE 26-11-24-16, -17 and -19 close.
- Out:
  - Moving any root. The corner roots read `W`, and the slide table's anchors equal the main roots (`MainSlideAnchorsEqualTheRightTwinRoots`), so `W`, `k_root_inner_x_mm` and the row rule stay.
  - The heavy rows and tight bends (ISSUE 26-11-24-18, 26-11-16-01 (d)).
  - MERC's pack.
  - The trunk-to-orb end (bells, collars).

## Current state

Cited from the code at eb186d6.

- `src/unbound/render/pack_ridge.cpp`:
  - `fallOutsideMm(model, half_width, r, f, u)` (line 302):
    ```cpp
    double foot = smoothMax(side - half_width, behind, 2.0 * t);
    foot = smoothMax(foot, u - model.floor_up, t);
    foot = std::max({foot, (model.floor_up - model.fall_height) - u, f - front});
    ```
    then the column carve.
  - Two callers:
    - MERC's pack fall: `packRidgeOutsideMm` path, line 331, `fallOutsideMm(model, model.panel_half_width, ...)`;
    - the spine foot: `spineRidgeOutsideMm`, line 476, `fallOutsideMm(model, k_spine_foot_half_width_mm[suit], ...)`, followed by a hard `max` with `B - u`.
  - The hard `max` with the bottom plane makes the foot's lower outer edges sharp: the "horn tips" (DEEP) and "pointed foot corners" (CORE medium).
  - `buildSpineRidgeMesh` (line 503) meshes `spineRidgeOutsideMm` in `spineRidgeBounds(suit)` with the bottom lowered; `spineRidgeBounds` sets `bounds.low/high[0] = ±(model.top_half_width + 2t)`.
- `src/unbound/render/pack_ridge.hpp`:
  - line 94: `k_spine_foot_half_width_mm{52.0, 67.0, 67.0}`, with `\todo ISSUE 26-11-24-16` and `-17` at lines 86–88;
  - the foot sentence of `spineRidgeOutsideMm`'s Doxygen (lines 170–176);
  - the foot clauses (line ~206 "the foot's underside is solid: for every `u` in `[B + t, F - t]` and `|r| <= W - 2 t` (...)", lines 330–345 for bounds and the foot).
- Readers of `k_spine_foot_half_width_mm`: `thruster_root.cpp:178` (corner roots' `right`), `pack_ridge.cpp:476`, and Doxygen in `thruster_root.hpp:64`, `core_muscle.hpp:446` (an existence clause: some foot vertex lies at `|right| <= W`; still true with a flare).
- CORE draws no separate ridge mesh: `core_muscle.cpp:206` (`musclesOutsideMm`) unites `spineRidgeOutsideMm` into the chest skin with `smoothMin(..., k_core_muscle_union_mm)` when `solid.carries_ridge`.
- DEEP and other non-grown, non-faceted styles (`suit_mesh.cpp:2876–2880`): `slot = buildSpineRidgeMesh(...)`, then every vertex gets `mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y)` and `bakeSkinRing(slot, MeshAxis::k_neg_y)`.
  - The mesh axis `k_neg_y` points down (mesh `y` is up).
  - `entity.frag` lines 381–389 fade a mail fragment's pattern to plain where `|dot(n, mail_axis)|` exceeds `k_skin_cap_fade_start` 0.5 (fully plain at 0.85): the end-cap fade.
  - The foot's underside faces down and back, nearly along that axis, so it draws plain primary with its highlight: the glossy wedge.
- Dependencies: `thruster_root` depends on `pack_ridge`. Neither `thruster_root` nor `mount_mesh` reaches `core_muscle` or `suit_mesh` (`bazel query somepath` empty), so a new leaf depending on `thruster_root` may be used by `core_muscle` and `suit_mesh` without a cycle.
- `addStripedTube` (`entity_effects.hpp:297-317`): stripes are sides of the one skinned tube (`EntityRenderer::addSkinnedTube`), glowing `stripe_glow`. The sliver's cause is not established (see Design §5).
- Probe ff-1 (`generated/probe/ff-1/`, BASE eb186d6) flared `fallOutsideMm` linearly from `half_width` at `F` to `half_width + D` at `B`, for both callers, at D = 0, 10, 20, 30, 45.
  - Sanity: D = 0 ran 147 of 147 render and render_sim tests green.
  - At every D > 0, the only failure was MERC's pack-fall wall clause (`PackRidgeFallTest.AWallBelowTheFloor…`): the probe also flared MERC's fall, which this plan does not.
  - No spine-ridge, trunk, CORE-skin, suit-mesh or render_sim clause failed up to D = 45.

## Design

All in `src/unbound/render/` (plus the shader if §5 needs it).

### 1. Flare and rounded edge (`pack_ridge.{hpp,cpp}`)

- New constant beside `k_spine_foot_half_width_mm`:

  ```cpp
  /// \brief How much wider (mm) the spine ridge's foot is at its bottom `B` than at the stow floor
  ///   `F`, per suit (light, medium, heavy): the foot's half width grows linearly from
  ///   `k_spine_foot_half_width_mm[suit]` at `F` to that plus this at `B`, so the main trunks
  ///   leave a flared base (art, at least `k_thruster_stalk_radius_mm`, at most 45).
  inline constexpr std::array<double, 3> k_spine_foot_flare_mm{30.0, 30.0, 30.0};
  ```

  30 is the start value. The art coder tunes each entry within `[25, 45]`. The constant must not reference `thruster_stalk.hpp` if that adds a dependency; the bound is enforced by the tester through the public constants.
- `fallOutsideMm` gains a `FootShape{double flare_mm; bool rounded_bottom;}` argument (file-local). MERC's call passes `{0.0, false}`, which is exactly today's arithmetic. The spine call passes `{k_spine_foot_flare_mm[suit], true}`. Then:
  - `half = half_width + flare_mm * clamp((F - u) / fall_height, 0, 1)` replaces `half_width` in the first `smoothMax`;
  - when `rounded_bottom`, the bottom term leaves the hard `max` and becomes `foot = smoothMax(foot, (F - fall_height) - u, 2t)`; the front term `f - front` stays hard (it lies inside the body).

  Check: at `u = B + t`, `|r| <= W - 2t`, the side term is at most `-2t` and the bottom term is `-t`. Their smooth max is at most `-t + t/8 < 0`, so "the foot's underside is solid" still holds.
- `spineRidgeBounds`: `bounds.low/high[0] = ±(max(model.top_half_width, W + D) + 2t)`, so the flared foot is never clipped by the meshing box. Its Doxygen bound sentence (line ~331) names `W + D`.
- `spineRidgeOutsideMm`'s foot sentence (lines 170–176) is rewritten to the new half width and the rounded lower outer edge. The final hard clip at `B` stays.
- `W` and every root stay as they are.

### 2. Fillets (new leaf `src/unbound/render/spine_foot.{hpp,cpp}`, target `//src/unbound/render:spine_foot`)

- Deps:
  - `:pack_ridge`, `:thruster_root`, `:mount_mesh` (`buildPackSurfaceMesh`);
  - `//src/unbound/animation:thruster_firing` (`suitExhaustRays`), `//src/unbound/animation:thruster_housing` (`exhaustCarveMm`);
  - `//unbound/modelling:thruster_layout` (`isMainThruster`), and common as needed.
- No cycle (Current state).

```cpp
/// \brief The spine ridge as drawn (mm, body frame; negative inside): `spineRidgeOutsideMm(suit,
///   r, f, u, rear_inset_mm)` united by `smin_k` (`k = k_spine_foot_fillet_blend_mm`) with one
///   capsule per main pod (`isMainThruster`) of `thrusterRoots(suit)`, the segment from the
///   root's `point` to `point + k_spine_foot_fillet_length_mm * tangent`, radius
///   `k_spine_foot_fillet_radius_mm`, then carved as the foot: `smax_{2 k_pack_shell_mm}(value,
///   exhaustCarveMm(suitExhaustRays(suit), (r, f, u)) + k_pack_cell_mm)`. So every main trunk
///   leaves the foot through a fillet. Never less than `spineRidgeOutsideMm` by more than the
///   capsules and the blend allow; equal to it farther than `k_spine_foot_fillet_length_mm +
///   k_spine_foot_fillet_radius_mm + k_spine_foot_fillet_blend_mm` from every main root. Mirror
///   symmetric in `r`. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeDrawnOutsideMm(suit::SuitType suit, double r, double f, double u,
                                              double rear_inset_mm = 0.0);

/// \brief `buildSpineRidgeMesh`'s mesh of `spineRidgeDrawnOutsideMm` instead of
///   `spineRidgeOutsideMm`, in the same bounds (`spineRidgeBounds(suit)`, bottom lowered by
///   `2 k_pack_cell_mm`), relative to `chest_joint`. Closed, non-empty, deterministic.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildDrawnSpineRidgeMesh(suit::SuitType suit,
                                                      FrameOffsetMm chest_joint,
                                                      double rear_inset_mm);
```

Constants, in `spine_foot.hpp`, art-tuned within the stated bounds:
- `k_spine_foot_fillet_length_mm`, start 40, in `[20, 60]`;
- `k_spine_foot_fillet_radius_mm`, start `k_thruster_stalk_radius_mm - 3`, at most `k_thruster_stalk_radius_mm - 2`, so the capsule stays inside the drawn trunk over its first stretch;
- `k_spine_foot_fillet_blend_mm`, start 20, in `[10, 30]`.

Users:
- CORE: `core_muscle.cpp:206` calls `spineRidgeDrawnOutsideMm` in place of `spineRidgeOutsideMm`; `core_muscle` gains the `:spine_foot` dep.
- DEEP and the plain styles: `suit_mesh.cpp:2878` calls `buildDrawnSpineRidgeMesh`; `suit_mesh` gains the dep.
- Every contract that names `spineRidgeOutsideMm` (the trunk clauses, the arm and helmet clauses, the root walks) keeps it. The fillet is drawn only.

### 3. DEEP foot pattern (`suit_mesh.cpp`, the non-grown ridge branch)

- After the whole-mesh `mailTone(k_undersuit, k_neg_y)` and `bakeSkinRing(slot, k_neg_y)`, the vertices whose body-frame `up` (vertex `y` plus `chest_joint.up`) is below `F` take `mailTone(MeshTone::k_undersuit, MeshAxis::k_pos_x)`.
- Their own skin ring comes from a bake over those vertices alone, around `k_pos_x`: copy them into a scratch mesh, `bakeSkinRing(scratch, k_pos_x)`, and copy `skin_ring`, `skin_girth_mm`, `skin_t_mm` back.
- So the foot's scale rows run across the body, and its down-facing surface is no longer an end cap.
- The seam at `F` may be moved down into `[F - 2 k_pack_shell_mm, F]` if the critic sees a hard line; the rule ("below the boundary, axis `k_pos_x`") stays.
- No shader change.

### 4. Not a design point: MERC

MERC's pack and stilts are untouched (`fallOutsideMm` with `{0, false}`).

### 5. Slivers (ISSUE 26-11-24-19)

1. The art coder first reproduces the slivers (the shots below) and establishes their cause in one sentence for the hand-off. Candidates: stripe sides at grazing angles adding glow past the outline in bloom; far-side stripe fragments.
2. It then fixes the cause at the narrowest place: `addStripedTube`, `EntityRenderer::addSkinnedTube`, or the emissive term in `entity.frag`.
3. The fix must not change the look of the other striped tubes (tube arms, CORE beard) except to remove the same sliver.
4. If the cause cannot be fixed without that, the coder leaves the issue open with the cause recorded in it, and the plan's other items still land.

### Shots (for the coder and the critic)

`generated/sv/backside-main-roots-3/extra.sh` produced the critic's shots: `f1_*_foot`, `f1_*_under`, `f1_*_profile`, `e1_*_back1080`, `e1_*_quarter` (CORE), `e2_*_back1080`, `e2_*_quarter` (DEEP). Re-run it for before/after, CORE and DEEP, light, medium and heavy, at 1080p.

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `pack_ridge.hpp` (one constant, Doxygen) | `//src/unbound/render:pack_ridge` | 50 of 1628 |
| `spine_foot.hpp` (new) | `//src/unbound/render:spine_foot` | 0 |
| `core_muscle.hpp` (Doxygen only, if the skin clause mentions the ridge function) | `//src/unbound/render:core_muscle` | 45 |
| `suit_mesh.cpp` (no header change) | `//src/unbound/render:suit_mesh` | 41 |
| `entity_effects.hpp` or `entity_renderer` / `entity.frag` (§5, if touched) | `//src/unbound/render:entity_effects` | 23 |

- Files: about 9–11: `pack_ridge.{hpp,cpp}`, `spine_foot.{hpp,cpp}`, `src/unbound/render/BUILD.bazel`, `core_muscle.cpp`, `suit_mesh.cpp`, the §5 file(s), and the issue files.
- Module: `render` only.
- About 80–140 art-coder turns, including shot rounds.

### Derived data

None baked: the ridge, the CORE skin and the trunk meshes are built at start-up.
- Main roots and slide anchors are unchanged.
- No playtest step of earlier plans is invalidated. P-REN-124 (main roots look) is superseded for the foot items by this plan's step.

## Acceptance criteria

1. `k_spine_foot_flare_mm` exists, each entry in `[25, 45]`. The spine foot flares and its lower outer edge is rounded as Design §1. MERC's call to `fallOutsideMm` computes exactly today's value (`{0, false}`).
2. `thrusterRoots` is unchanged on every suit (`MainSlideAnchorsEqualTheRightTwinRoots` and the root-rule tests green, unedited).
3. `spine_foot.hpp` declares `spineRidgeDrawnOutsideMm` and `buildDrawnSpineRidgeMesh` with the sketch's Doxygen and the three fillet constants within their bounds. `core_muscle.cpp` and `suit_mesh.cpp` use them as Design §2.
4. DEEP's foot vertices below the boundary carry `mailTone(k_undersuit, k_pos_x)` and their own ring bake (Design §3).
5. Either the slivers are gone and ISSUE 26-11-24-19 is closed, or the issue file records the established cause (Design §5).
6. ISSUE 26-11-24-16 and -17 are closed: files and their `\todo` links in `pack_ridge.hpp` are deleted.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`k_spine_foot_flare_mm`: each entry at least `k_thruster_stalk_radius_mm` and at most 45 (the documented bounds), as relations to public constants.

`spineRidgeOutsideMm`, every suit:
- at `u = B + t` and `F - t`, the foot's half width (the `|r|` where the value crosses zero at the rear-curve depth) is larger at `B + t` than at `F - t`;
- at `B + t` it reaches at least `W + k_thruster_stalk_radius_mm - 2t`.

  (A relation to the flare: at `B` the half width is `W + D` less the rounding.)
- The rounded edge: along a 45° line outward-down from the foot's bottom corner `(W + D, ρ(B), B)`, the zero crossing lies inside the square corner, by at least 1 mm.
- The existing foot clauses (underside solid, bounds, below-`B` outside) stay green.

`packRidgeOutsideMm` (MERC): unchanged values at a sample of points in its fall (compare with today's arithmetic re-derived from the public functions, or pin that the MERC wall clause stays green).

`spineRidgeDrawnOutsideMm`, every suit:
- at most `spineRidgeOutsideMm` everywhere sampled, except inside a carved column;
- equal to it beyond the stated distance from every main root;
- negative at every main root's `point + (L/2) tangent`;
- mirror symmetric in `r`;
- never negative inside a firable column (the carve).

`buildDrawnSpineRidgeMesh`: closed, non-empty, deterministic; every vertex within one cell of the zero set of `spineRidgeDrawnOutsideMm`.

CORE skin (`core_muscle_test`): the existing clauses stay green with the drawn function.

DEEP (`suit_mesh_test`): on the DEEP style, every ridge vertex below the boundary has mail axis `k_pos_x` and a non-zero `skin_girth_mm`; above it, `k_neg_y`.

Smoke: `buildSuitMeshes` for CORE and DEEP on every suit builds, and the chest skin (CORE) or ridge mesh (DEEP) has a vertex below `F` at `|right| > W` (the flare drawn).

Must not test the art constants' exact values, shapes beyond the stated relations, or the shader's look.

## Playtest steps

P-REN-132 (the orchestrator files it; next after `PLAN-backside-shoulder-waist-fields`'s P-REN-131):
1. CORE light, medium, heavy, from behind and from the quarter, close.
   - Correct: the main trunks rise out of one flared spine base through soft fillets; no pointed foot corners.
   - Wrong: trunks pressed beside a narrow bulb, or a flare so wide it reads as a skirt or hides the glutes.
2. DEEP medium and heavy, same views.
   - Correct: the foot carries the scale rows like the spine above it, matte like the suit, no horn tips.
   - Wrong: a glossy blade, a hard seam line at the stow floor, or scales stretched into streaks.
3. CORE, orbit a suit at rest and while jetting.
   - Correct: no thin cyan line along any trunk outline.
4. MERC: the pack and stilts look exactly as before.

## Sequencing

1. `pack_ridge.{hpp,cpp}`: `k_spine_foot_flare_mm`, `FootShape`, the two calls, `spineRidgeBounds`, Doxygen. Builds. Shots of CORE and DEEP, then tune `D`.
2. `spine_foot.{hpp,cpp}` and its BUILD target; `core_muscle.cpp` and `suit_mesh.cpp` switch to the drawn function and mesh. Builds. Shots, then tune the fillet constants.
3. `suit_mesh.cpp`: DEEP foot axis and bake. Builds. Shots.
4. §5: reproduce, establish the cause, fix. Builds. Shots of trunks, tube arms and CORE beard.
5. Delete the closed issue files and links. Run the merge-gate scripts; hand off with the before/after shot paths and the sliver's cause.

Each step leaves a green tree, except tests the tester owns that pin replaced behaviour (none expected; ff-1 found no spine clause failing). No coder step touches tests or merges. Do not run in parallel with another plan that edits `pack_ridge`, `core_muscle`, `suit_mesh.cpp` or the files of §5.

On landing, the orchestrator updates `docs/status/presentation.md`'s ridge sentence: the foot flares to its bottom with rounded edges; the main trunks leave it through drawn fillets; DEEP's foot carries the scale rows.

## Out of scope / follow-ups

- The heavy main rows and bends (ISSUE 26-11-24-18, 26-11-16-01 (d)): next backside plan, `normal`, probe-measured.
- ISSUE 26-11-16-01 (c) taste points (medium corner elbows, DEEP bell collars, MERC waist stilt): for the developer after this plan's shots.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function has `\brief` and `\pre`; constants carry their bounds.
- [x] Every number has a source: ff-1 (flare cap 45, BASE eb186d6, sanity green); 25 = stalk radius (root pair plus stalk); the rounding check is computed in Design §1.
- [x] Every "Current state" claim is cited from code read for this plan (eb186d6).
- [x] The geometric premise (a spine-only flare breaks no clause up to 45) carries ff-1. The fillets do not enter `spineRidgeOutsideMm`, so no trunk clause can move.
- [x] P-REN-132 follows P-REN-131; issue IDs exist; no scene-script times written; no "with tests" in coder steps.
- [x] New edges inside `render` only (`spine_foot -> thruster_root, pack_ridge, mount_mesh`; `core_muscle, suit_mesh -> spine_foot`), no cycle (checked).
- [x] Blast radius filled in; one module.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
