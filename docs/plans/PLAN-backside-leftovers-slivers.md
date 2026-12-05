# PLAN-backside-leftovers-slivers: no stripe sliver along a tube's outline

Status: blocked (revision 3 failed the art check; revision 4 to plan with the developer, see docs/reports/2026-12-05-backside-leftovers.md O2)
Pair: normal (two shader rules with their CPU statements, fully specified; the art critic judges the shots after the reviewer)
Backlog source: docs/backlog/final-backside-redesign.md (the series' art direction); umbrella docs/plans/PLAN-backside-leftovers.md, L2.
Concept sources: none (render look).
Closes: ISSUE 26-11-24-19 (cyan slivers on trunk outlines). Closes as by design: ISSUE 26-11-29-02, 26-11-16-18 and 26-11-17-02 (only the chest blob (b) is left of it; see Current state, "the heavy's blobs").
Order: independent of every other open plan in the series. Never in parallel with another plan that edits `render/shaders/entity.frag`.
Branch: the kept branch is now `worktree-agent-aafc13d737f5f62bc` (worktree `.claude/worktrees/agent-aafc13d737f5f62bc`): the earlier rounds (e8be061, ef8dccd, c960b4b), `main` merged in twice, revision 3's facing fade (c2101ef, abf897d) and its tests (4ee6531). It already carries the per-fragment width fade (below, "On the branch"). Merging `main` in is the orchestrator's job.

## Revision 3 (developer decision, 2026-12-05)

On the regenerated SPIR-V, the branch's width rule leaves 1 px and dashed lines at orbit range (`generated/sv/backside-slivers/after3/o_medium_jet_q/400.png`, `core_arms_close/200.png`, `o_heavy_rest_back/200.png`). Cause: `tubeStripeWidthPx` turns one facet's angle rate into the width of a whole two-side stripe. Where only one side of the stripe faces the camera, the band on screen is that one facet, half the estimate, so a facet 0.75 px wide counts as 1.5 px and draws in full.

The developer chose a second per-fragment fade by the facing of the facet itself, estimated from the screen derivatives of the model position. Not chosen: an exact facing from a camera position passed to `tube.vert` (a new varying that `entity.vert` would have to write too), fading by one side's width (stripes would fade out at the default 5 m third-person camera at 720p), and accepting 1 px lines (the dashed ones would still fail).

The close 2 to 3 px bands on the outermost side, accepted in revision 2, go too: the outermost visible facet always faces under sin 15°.

## Goal

CORE's striped tubes (trunks, tube arms, beard) show thin bright lines along their outlines. After this plan, no stripe band narrower than about a pixel and no broken line draws along any tube's outline, close or far. Face-on stripes keep their look at every distance.

## Scope

- In:
  - `render/tube_skin.hpp`: `tubeFacetFacing`, `tubeStripeFacingWeight` and their two constants;
  - `render/shaders/entity.frag`: the facing estimate from `dFdx`/`dFdy` of `v_model_position`, in uniform control flow, and the stripe weight becomes width weight times facing weight; the two constants and two functions mirrored;
  - `render/shaders/entity.frag.spv`, regenerated with `tools/shaders/recompile.sh`;
  - the contract text in `entity_renderer.hpp` (`addSkinnedTube`), `entity_shader_uniforms.hpp` (the `k_tube_stripe` paragraph), `entity_effects.hpp` (`addStripedTube`), and the `entity.frag` header comment.
- On the branch already, unchanged (part of this plan's merge): `tubeStripeWidthPx`, `tubeStripeEdgeWeight` (width fade 0.75 to 1.5 px), `tube.vert` passing the grid ring, the three issue-link removals, the shader mirror test of the three width constants.
- Out:
  - an exact facing from a camera input (see Revision 3); near the screen's side edges the estimate errs by up to 0.34 (Probes), which this plan accepts;
  - the CORE heavy's dome shells (the "blobs"): by design, no change;
  - the per-draw view direction of the highlight (`view.xyz`): unchanged;
  - stripe geometry (`buildTubeSkinMesh`) and the tube detail levels (`render/detail_level.hpp`);
  - the small grey blob at the heavy trunk's cyan-trim end: a follow-up for the art critic, only if visible in this plan's shots;
  - ISSUE 26-12-01-07 (MERC heavy pack bars), ISSUE 26-12-01-16 (stale SPIR-V not gated): separate.

## Current state

On the kept branch (`git show worktree-agent-a2868d2398732e328:<path>`):

- `render/tube_skin.hpp`: `k_tube_skin_sides` 24, `k_tube_skin_stripe_sides` 2, `k_tube_stripe_width_rad` = `2π · 2 / 24` (π/6), `k_tube_stripe_fade_start_px` 0.75, `_end_px` 1.5. `tubeStripeWidthPx(footprint) = k_tube_stripe_width_rad / footprint` (+infinity for `footprint <= 0`). `tubeStripeEdgeWeight(stripe_px)` is the smoothstep of the linear share between the two pixel ends. `tube_skin.cpp` exists (target `//src/unbound/render:tube_skin`, deps `:camera3d`, `:entity_vertex`).
- `render/shaders/entity.frag`:
  - `main()` starts with `u = inst[v_instance].frag;`, then computes `ring_dx`, `ring_dy` and `stripe_footprint` before any branch;
  - the stripe branch (around line 413) is `float stripe_edge = 1.0; if (skin_pattern == k_skin_tube_stripe && tone == 3u) { stripe_edge = tubeStripeEdgeWeight(tubeStripeWidthPx(stripe_footprint)); color = mix(u.palette[0], color, stripe_edge); }`, and `emissive_scale = ember * stripe_edge` follows;
  - constants around line 146, the GLSL functions around line 331, the header comment's tube-stripe paragraph at lines 61-67.
- `render/shaders/tube.vert`: `v_model_position = local`, with `local = center[ring] + across[ring] * x + normal[ring] * y` in model millimetres, the same scale on every axis. Each tube side is a flat quad, so `v_model_position` is affine over a triangle and its screen derivatives span the facet's plane.
- `tube_skin_test.cc` `TubeStripeEdgeWeightTest.TheShaderMirrorsTheFadeConstants` reads `entity.frag` from runfiles and compares the three width constants.
- SPIR-V: the build embeds the checked-in `.spv` (`tools/shaders/shader.bzl`) and never compiles GLSL. `tools/shaders/recompile.sh` regenerates the files, and `--check` reports stale ones (ISSUE 26-12-01-16).
- The heavy's blobs (ISSUE 26-11-29-02, 26-11-16-18, 26-11-17-02 (b)) are the CORE heavy's dome shells (`suit_mesh.hpp` CORE `k_heavy` shells on chest, shoulder joints, shins, feet; `k_milk_shell`, "a milky body of the palette's player colour"). They show white in the scene viewer's default palette and orange with an orange palette (`generated/sv/core-domes-feet/r2/shells_orange/100.png`). Every suit draws with the same `k_suit_lighting`. `docs/background/core.md`: "Heavy. Grows translucent shells over the muscle-like armour"; P-REN-46. The open look questions belong to ISSUE 26-11-02-08.

## Probes

`generated/probe/backside-leftovers-slivers-{1,2}/` (BASE 71a687c). A CPU raster of a 24-side striped tube of radius 25 mm (the trunk's `k_thruster_stalk_radius_mm`). Setup:
- pinhole camera, 1280x720, 90° horizontal;
- 2x2-quad fine derivatives taken on the hit facet's plane, as the GPU's helper lanes do;
- sweep: distance 0.5 to 14 m, screen angle 0 to 80°, axis tilt toward the camera 0 to 70°, screen offset centre / 320 px / 600 px / corner, and 32 stripe phases over 120°.

"Band" is the exact projected width of the visible part of the stripe at the fragment, "drawn" is weight ≥ 0.5, and the face-on ratio is over fragments with exact facing ≥ 0.7.

Sanity: the face-on stripe centre at radius 2.87 px gives `stripe_px` 1.486 (the plan's 1.5) and facing 0.991 (cos 7.5°).

| rule | drawn, band < 0.75 px | drawn, band 0.75-1 px | max weight, band < 0.75 | face-on ratio, min | range mean vs branch |
|---|---|---|---|---|---|
| branch (width only) | 4121 | 14901 | 1.000 | 1.000 | equal |
| width × facing(est), 0 at 0.2588, 1 at 0.5 (**chosen**) | 0 | 285 | 0.246 | 0.954 | equal at every distance |
| width × facing(est), 0.40-0.70 | 0 | 0 | 0.069 | 0.134 | -0.015 |
| width × facing(exact), 0.2588-0.5 | 0 | 234 | 0.137 | 1.000 | equal |
| partner-weighted width, 0.2588-0.5 | 0 | 157 | 0.137 | 0.677 | equal |

The facing estimate's largest error is 0.005 at the screen centre, 0.149 at 320 px off centre, 0.292 at 600 px and 0.342 in the corner.

The decision rule, fixed before the run: no drawn band under 0.75 px, face-on ratio ≥ 0.9 and range within 0.02. Of the rules computable per fragment, only the chosen one passes.

The probe's facing is `sqrt(λmin / λmax)` of the Gram matrix of `dFdx(P)` and `dFdy(P)`. The shipped formula below is the same quantity: `λmin λmax = det = |dx × dy|²`.

## Design

All in `src/unbound/render`; no new dependency edge; no wire, sim or config change.

1. `tube_skin.hpp`: the API below, after `tubeStripeEdgeWeight`. `tubeFacetFacing` is defined in `tube_skin.cpp` (it uses `std::sqrt`). `tubeStripeFacingWeight` is `constexpr` in the header, written like `tubeStripeEdgeWeight`.
2. `entity.frag`:
   - constants after `k_tube_stripe_fade_end_px`, each commented "source: render/tube_skin.hpp. Keep the two in sync.": `const float k_tube_stripe_facing_start = 0.2588190;` and `const float k_tube_stripe_facing_end = 0.5;`;
   - GLSL functions after `tubeStripeEdgeWeight`, each commented with its C++ name:
     ```glsl
     float tubeFacetFacing(vec3 dx, vec3 dy) {
         float a = dot(dx, dx);
         float b = dot(dx, dy);
         float c = dot(dy, dy);
         float l_max = 0.5 * (a + c) + sqrt(max(0.25 * (a - c) * (a - c) + b * b, 0.0));
         return l_max > 0.0 ? clamp(length(cross(dx, dy)) / l_max, 0.0, 1.0) : 1.0;
     }
     float tubeStripeFacingWeight(float facing) {
         float share = clamp((facing - k_tube_stripe_facing_start) /
                                 (k_tube_stripe_facing_end - k_tube_stripe_facing_start),
                             0.0, 1.0);
         return share * share * (3.0 - 2.0 * share);
     }
     ```
   - in `main()`, directly after `stripe_footprint`, still before every branch (derivatives need uniform control flow): `float stripe_facing = tubeFacetFacing(dFdx(v_model_position), dFdy(v_model_position));`;
   - the stripe branch becomes `stripe_edge = tubeStripeEdgeWeight(tubeStripeWidthPx(stripe_footprint)) * tubeStripeFacingWeight(stripe_facing);`. The `mix` and `emissive_scale = ember * stripe_edge` stay;
   - the header comment's tube-stripe paragraph says: the weight is the width weight times `tubeStripeFacingWeight(tubeFacetFacing(dFdx(p), dFdy(p)))`, `p` the model position, so a facet that faces the camera by less than `k_tube_stripe_facing_start` draws no stripe; view.xyz plays no part.
3. Regenerate the SPIR-V: `tools/shaders/recompile.sh`. Only `entity.frag.spv` may change (`tube.vert` is untouched in this revision); `tools/shaders/recompile.sh --check` reports nothing stale.
4. Contract text:
   - `addSkinnedTube` (`entity_renderer.hpp`): the branch's sentence "a stripe fragment takes the body colour mixed to the stripe colour by `w = tubeStripeEdgeWeight(tubeStripeWidthPx(f))` …" becomes `w = tubeStripeEdgeWeight(tubeStripeWidthPx(f)) * tubeStripeFacingWeight(tubeFacetFacing(dx, dy))`, `dx`, `dy` the fragment's screen derivatives of its model position. Then "so no stripe narrower than a pixel and none on a facet seen nearly edge-on draws along the tube's outline";
   - the same rule in `EntityFragUniforms`' `k_tube_stripe` paragraph (`entity_shader_uniforms.hpp`);
   - `addStripedTube` (`entity_effects.hpp`): "… where its projected width falls under `k_tube_stripe_fade_end_px` or its facet faces the camera by less than `k_tube_stripe_facing_end` (`tubeStripeEdgeWeight`, `tubeStripeFacingWeight`) …".

Numbers (`tube_skin.hpp`):
- `k_tube_stripe_facing_start` = sin(2π / `k_tube_skin_sides`) = sin 15° ≈ 0.2588190: the outermost front-facing facet of the 24-side tube faces the camera by less than this, so its stripe never draws.
- `k_tube_stripe_facing_end` = sin(4π / `k_tube_skin_sides`) = sin 30° = 0.5: a facet facing more draws its stripe by the width rule alone.
- Written as literals (`std::sin` is not `constexpr` under C++20); the relation to `k_tube_skin_sides` is the test's.
- Consequences (probe -2):
  - a face-on stripe (exact facing ≥ 0.7) keeps at least 0.954 of its width weight, the dip coming from the estimate's off-centre error;
  - the mean over face-on fragments equals the branch's at every distance from 0.5 to 14 m, so the range fade (full to about 4 m, gone at 14 m for a 25 mm trunk at 720p) is unchanged.

### Public API sketch

`src/unbound/render/tube_skin.hpp`, after `tubeStripeEdgeWeight`:

```cpp
/// \brief The facing below which a facet draws no stripe: sin(2π / k_tube_skin_sides) (sin 15°),
///   the most the outermost front-facing side of the tube can face the camera.
inline constexpr double k_tube_stripe_facing_start = 0.25881904510252074;
/// \brief The facing from which a facet draws its stripe by the width rule alone:
///   sin(4π / k_tube_skin_sides) (sin 30°).
inline constexpr double k_tube_stripe_facing_end = 0.5;

/// \brief How squarely a flat surface faces the camera, from the screen-space derivatives `dx`,
///   `dy` of its position (mm per pixel along screen x and y): `|dx × dy| / λmax`, `λmax` the
///   larger eigenvalue of the Gram matrix `[[dx·dx, dx·dy], [dx·dy, dy·dy]]` (that is
///   `sqrt(λmin / λmax)`); 1 when `λmax` is 0 (both zero). In [0, 1].
/// \pre Every component finite.
/// \detail Under a locally orthographic view a plane facing the camera by `c` stretches one
///   pixel's footprint by `1 / c` along its tilt only, so the result is `c`: orthogonal `dx`, `dy`
///   of equal length give 1, `|dy| = |dx| / c` orthogonal to `dx` gives `c`, parallel or one zero
///   gives 0. Symmetric in `dx` and `dy`, invariant under a common rotation, a common non-zero
///   scale and the negation of either. `shaders/entity.frag` applies it per fragment to
///   `dFdx`/`dFdy` of the model position. Pure.
[[nodiscard]] double tubeFacetFacing(std::array<double, 3> const& dx,
                                     std::array<double, 3> const& dy);

/// \brief How much of a stripe shows on a facet facing the camera by `facing`: 0 at and below
///   `k_tube_stripe_facing_start`, 1 at and above `k_tube_stripe_facing_end`, between them the
///   smoothstep `t² (3 - 2 t)` of the linear share `t`; monotone non-decreasing.
/// \pre `facing` not NaN.
/// \detail `shaders/entity.frag` weights every stripe fragment (palette index 3) of a
///   `k_tube_stripe` draw by `tubeStripeEdgeWeight(tubeStripeWidthPx(f)) *
///   tubeStripeFacingWeight(tubeFacetFacing(dFdx(p), dFdy(p)))`, `f` the change of skin angle per
///   pixel and `p` the model position: colour `mix(palette[0], stripe colour, weight)`, emissive
///   term times the weight. So no stripe draws on a facet seen nearly edge-on, and face-on stripes
///   keep the width rule's weight. Pure.
[[nodiscard]] constexpr double tubeStripeFacingWeight(double facing);
```

`tube_skin.hpp` gains `#include <array>` if the branch's header lacks it.

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `render/tube_skin.hpp`, `tube_skin.cpp` | `//src/unbound/render:tube_skin` | 35 |
| `render/shaders/entity.frag`, `.spv` | `:entity_frag` | 35 |
| `render/entity_renderer.hpp` (doc) | `:entity_renderer` | 33 |
| `render/entity_shader_uniforms.hpp` (doc) | `:entity_shader_uniforms` | 43 |
| `render/entity_effects.hpp` (doc) | `:entity_effects` | 26 |

(rdeps counted for revision 1; no BUILD edge has changed since.) Seven files in one module, plus the branch's 13. About 30 coder turns.

### Derived data

`entity.frag.spv` (regenerated in Design 3). Nothing else: no mesh, table, hash, snapshot or wire value depends on the fade.

## Acceptance criteria

1. `tube_skin.hpp` declares `k_tube_stripe_facing_start`, `k_tube_stripe_facing_end`, `tubeFacetFacing` and `tubeStripeFacingWeight` with the Doxygen above. The branch's width API is unchanged.
2. `entity.frag`:
   - mirrors both facing constants under the same names;
   - computes `stripe_facing` from `dFdx`/`dFdy(v_model_position)` before every branch;
   - its stripe branch multiplies the width weight by `tubeStripeFacingWeight(stripe_facing)` and reads neither `u.view` nor `n`.
3. `tools/shaders/recompile.sh --check` reports no stale `.spv`, and `entity.frag.spv` differs from the branch's c960b4b (`git diff --stat c960b4b -- src/unbound/render/shaders/entity.frag.spv` is non-empty).
4. After the merge, `grep -rn 'ISSUE 26-11-24-19\|ISSUE 26-11-29-02\|ISSUE 26-11-16-18\|ISSUE 26-11-17-02' src tools` is empty.
5. Shots (Sequencing step 3) under `generated/sv/backside-slivers/after4/`, judged by the art critic against `generated/sv/backside-slivers/before2/` (a `main` build) and `after3/` (the branch before this revision):
   - first, the after4 set differs from after3 along tube outlines in `o_medium_jet_q`, `core_arms_close` and `o_heavy_rest_back` (a pixel-identical set means the shader did not reach the screen: stop and report);
   - no cyan or pale-grey line hugging a tube's outline, continuous or dashed, at any width, in `o_*_rest_back`, `o_*_jet_q`, `o_heavy_far*`, `core_arms_close`, `core_beard_close` and `core_override_back`;
   - stripes still show face-on on the trunks and tube arms wherever before2 shows them, at both 1280x720 and 1920x1080 (`o_medium_rest_back_1080`, `o_heavy_far_1080`);
   - accepted: a faint line (weight under about a quarter) on tubes near the left and right screen edges, the facing estimate's error there.
6. `bazel build //...`, `tools/run_tests.sh` and the four merge gates of CLAUDE.md pass.

## Test contract

- `tubeFacetFacing`:
  - orthogonal `dx`, `dy` of equal length: 1 (within 1e-12);
  - `dx` orthogonal to `dy`, `|dy| = |dx| / c`, for `c` in {0.1, 0.2588, 0.5, 0.9}: `c` (within 1e-9). Also with the roles of `dx` and `dy` swapped;
  - parallel or anti-parallel `dx`, `dy`, and one of them zero with the other non-zero: 0;
  - both zero: 1;
  - result in [0, 1] over a sweep of random-direction pairs;
  - unchanged by swapping `dx` and `dy`, negating either, a common rotation and a common scale (e.g. 1e-3 and 1e3), within 1e-9;
  - non-finite input is undefined (not tested).
- `k_tube_stripe_facing_start` equals `std::sin(2π / k_tube_skin_sides)` and `k_tube_stripe_facing_end` equals `std::sin(4π / k_tube_skin_sides)`, within 1e-12 (relations, not literals).
- `tubeStripeFacingWeight`:
  - 0 at 0, at the start and just below it;
  - 1 at the end, above it and at 1;
  - strictly between 0 and 1 one `std::nextafter` step inside each end;
  - equal to the smoothstep of the linear share between the ends;
  - monotone non-decreasing over 0..1;
  - `0 < start < end < 1`.
- Composition (the per-fragment rule): for a fragment whose facing is at most the start, the stripe weight is 0 whatever `tubeStripeWidthPx` gives. At facing ≥ the end, the weight equals `tubeStripeEdgeWeight(tubeStripeWidthPx(f))`.
- Shader mirror: `entity.frag` defines `k_tube_stripe_facing_start` and `k_tube_stripe_facing_end` equal (as float) to the header's, next to the three width constants the branch's mirror test already checks. Extend `TheShaderMirrorsTheFadeConstants` or add a sibling.
- Do not test: GPU output, the constants' literal values, `addSkinnedTube` records.
- Smoke: the shots of Sequencing step 3 (no automated GPU test exists for entity draws).

## Playtest steps

P-REN-142 Tube stripes without outline slivers (stills `generated/sv/backside-slivers/after4/`, before `before2/`). `./play`, team CORE, each suit (light, medium, heavy), `suit_model = mesh`, flat map, third person at 1280x720 and at 1920x1080. Orbit the suit at rest and while jetting up and back, at 2 m, at the default 5 m and at 8 m. Then first person with a tube-arm weapon in view, and once with an effect colour override from the colour menu.
- Correct: stripes run on the tubes' faces and narrow as a tube turns. They end before the outline, leaving a strip of body colour, and at 8 m they dim into the body. No flicker along a tube's length in motion.
- Wrong: a hair-thin, 1 px or dashed cyan or pale line hugging a tube's outline; stripes flickering as broken dashes.
- Over-corrected: stripes gone from trunks facing the camera at 2 m or 5 m; stripes visibly dimmer than on `main` while facing the camera.

## Sequencing

1. `tube_skin.hpp`/`.cpp`: the two constants and two functions (unused by C++ code). Builds green on its own.
2. `entity.frag` (Design 2), `tools/shaders/recompile.sh` (Design 3), and the contract text (Design 4). One commit; `TheShaderMirrorsTheFadeConstants` still passes, because the width constants are unchanged.
3. Shots: from a build of this branch, outside the sandbox, copy `generated/sv/backside-slivers/shots.sh` to `generated/sv/backside-slivers/after4.sh`, set `O=/ai/unbound/generated/sv/backside-slivers/after4` (the only edit), and run it. Times 200 and 400 are 10 ms multiples. The before set `before2/` is from `main` (7914ba46) and is not re-shot.
4. Orchestrator, with the merge:
   - delete `docs/issues/nit-26-11-24-19-*`, `low-26-11-29-02-*`, `nit-26-11-16-18-*` and `nit-26-11-17-02-*`. The merge of `tools/scene_viewer/scenes/tubes_a_switch.sh` line 2 conflicts: resolve it by deleting the line;
   - add to `low-26-11-02-08-*`: "(m) In the scene viewer's default palette the heavy's shells read as white specular blotches to the art critic (three reports); judged at P-REN-46";
   - `docs/status/presentation.md`: "striped tubes fade a stripe into the body colour where the skin turns edge-on (ISSUE 26-11-24-19)" becomes "striped tubes fade a stripe into the body colour where it projects narrower than about a pixel or its facet faces the camera by less than sin 15° (`render/tube_skin.hpp`)";
   - `docs/PLAYTEST.md`: drop the ISSUE 26-11-24-19 mentions (`grep -n 26-11-24-19`), add P-REN-142.

## Out of scope / follow-ups

- An exact per-fragment facing (camera position through `TubeParams.ring_count.yzw` and a new varying) if the faint edge-of-screen lines bother in play (P-REN-142).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: sin 15° and sin 30° from the 24-side grid; 0.954, 0.246, 285 and 4121 from probe -2; the range equality from probe -2's RANGE rows.
- [x] Current state cited from the kept branch's `tube_skin.hpp`, `entity.frag`, `tube.vert`, `tube_skin_test.cc`, and from `tools/shaders/`, ISSUE 26-12-01-16 and the art critic's notes in `docs/reports/2026-11-30-unattended.md` (D21, O9).
- [x] Probe results with passed sanity lines: `generated/probe/backside-leftovers-slivers-{1,2}/`, BASE 71a687c. Not established: the GPU picture (the prober has no GPU), so criterion 5 opens with a before/after difference check.
- [x] P-REN-142 free (PLAYTEST ends at P-REN-141); issue IDs exist.
- [x] No new dependency edge; no simulation change.
- [x] Blast radius filled in; no header the whole tree includes.
- [x] Every In line has a criterion.
- [x] Open questions empty.
