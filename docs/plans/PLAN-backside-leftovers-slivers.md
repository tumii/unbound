# PLAN-backside-leftovers-slivers: no stripe sliver along a tube's outline

Status: ready (revision 4)
Pair: normal (three shaders and their CPU statements, fully specified; the art critic judges the shots after the reviewer)
Backlog source: docs/backlog/final-backside-redesign.md (the series' art direction); umbrella docs/plans/PLAN-backside-leftovers.md, L2.
Concept sources: none (render look).
Closes: ISSUE 26-11-24-19 (cyan slivers on trunk outlines). Closes as by design: ISSUE 26-11-29-02, 26-11-16-18 and 26-11-17-02 (only the chest blob (b) is left of it; see Current state, "the heavy's blobs").
Order: independent of every other open plan in the series. Never in parallel with another plan that edits `render/shaders/entity.frag`, `entity.vert` or `tube.vert`.
Branch: continue on the kept branch `worktree-agent-aafc13d737f5f62bc` (worktree `.claude/worktrees/agent-aafc13d737f5f62bc`). It holds the earlier width-fade rounds, `main` merged in twice (through ee06671), revision 3's facing fade (c2101ef, abf897d) and its tests (4ee6531). This revision replaces revision 3's per-fragment rule. Merging `main` in first is the orchestrator's job.

## Revision 4 (developer decisions, 2026-12-05)

Revision 3 failed the art check (`docs/reports/2026-12-05-backside-leftovers.md` O2; crops before2 | after3 | after4 in `generated/sv/backside-slivers/critic4/`). Two faults:
- **Blocks over bends** (`lrb2`, `ljb`, `mrt`). Revision 3's facing comes from `dFdx`/`dFdy` of the model position, so it is constant over each flat facet and the weight steps facet by facet. Probe -3 measured R3's largest weight step between neighbouring pixels at 1.000 across a facet boundary and 0.030 inside one.
- **Lines on the outline** (`hrb3`, `mrb3`, `ljq2`, `mjq2`, `hjq2`, `hjq3`, `cac`, `cbc3`) at weight 0.45 to 0.8. A facet facing more than sin 30° kept the full width weight, and the width came from one facet's angle rate. So a 1 to 2 px band next to the outline drew.

The developer decided:
- **Rule:** an exact per-fragment facing, from the smooth vertex normal and the direction to the camera, times a fade by the stripe's face-on width.
  - The camera position reaches `entity.frag` as one new flat varying.
  - Both vertex shaders work it out from their own `mvp`, so no C++ uniform or layout changes.
- **Face-on stripes about 2 px wide stay**, for example the back bars seen from behind. They are not slivers. Their colour ignoring `--body-color` is a separate issue (Sequencing 4).
- **Far range may fade out.** Under about a pixel of face-on width a stripe fades into the body. At 720p this takes the stripes off the CORE heavy at about 9 m, where `main` drew 1 px lines.
- **Accept the gaps.**
  - The facing fade runs from sin 50° to sin 65°, so a stripe draws only in the tube's middle band.
  - The three stripes sit 120° apart, so at some rotations no stripe falls in that band and the tube shows plain body colour from that side.
  - The alternatives were a fourth stripe (a change to the look) and a wider fade (the outline lines come back).

## Goal

CORE's striped tubes (trunks, tube arms, beard) showed thin bright lines along their outlines. After this plan:
- no stripe draws within a pixel of a tube's outline out to 5 m;
- no stripe narrower than 0.75 px draws at any distance;
- the fade is smooth over bends;
- face-on stripes keep their full colour out to 5 m;
- a stripe turning toward the outline fades into the body colour before it reaches it.

## Scope

- In (all in `src/unbound/render`):
  - `tube_skin.hpp`/`.cpp`:
    - the new `k_tube_stripe_face_chord`, `tubeCameraPosition`, `tubeStripeFacing` and `tubeStripeFaceOnPx`;
    - `k_tube_stripe_facing_start` and `_end` move to sin 50° and sin 65°;
    - remove `k_tube_stripe_width_rad`, `tubeStripeWidthPx` and `tubeFacetFacing`;
    - `tubeStripeEdgeWeight` and `tubeStripeFacingWeight` keep their bodies, with new Doxygen;
  - `shaders/tube.vert` and `shaders/entity.vert`: the camera position as flat output `v_camera` (location 9);
  - `shaders/entity.frag`:
    - the input `v_camera`;
    - the new stripe rule;
    - the mirrored constants and functions;
    - the header comment;
  - the three `.spv` files, regenerated;
  - contract text in `entity_renderer.hpp` (`addSkinnedTube`), `entity_shader_uniforms.hpp` (the `k_tube_stripe` paragraph), `entity_effects.hpp` (`addStripedTube`), and `mail_pattern.hpp` (`SkinPattern::k_tube_stripe`, the reviewer's nit);
  - `tube_skin_test.cc`: only the deletions the removed API forces (Sequencing 1). The tester writes the new tests.
- On the branch already and kept:
  - `tube.vert` passing the grid ring as `v_skin_ring`;
  - the three issue-link removals;
  - `k_tube_stripe_fade_start_px` and `_end_px` (0.75 and 1.5).
- Out:
  - stripe geometry (`buildTubeSkinMesh`, `k_tube_skin_stripe_count`) and the tube detail levels (`render/detail_level.hpp`);
  - the per-draw `view.xyz` (highlight, milk shell, orb): unchanged;
  - the CORE heavy's dome shells (the "blobs"): by design, no change;
  - the back bars' stripe colour ignoring `--body-color` in `core_override_back`: a separate issue (Sequencing 4);
  - ISSUE 26-12-01-07 (MERC heavy pack bars) and ISSUE 26-12-01-16 (stale SPIR-V not gated): separate;
  - the small grey blob at the heavy trunk's cyan-trim end: not visible in any shot so far, so no change.

## Current state

On the kept branch (`git show worktree-agent-aafc13d737f5f62bc:<path>`):

- **`render/tube_skin.hpp`:**
  - `k_tube_skin_sides` 24, `k_tube_skin_stripe_count` 3 (stripes start on sides 0, 8, 16), `k_tube_skin_stripe_sides` 2;
  - `k_tube_stripe_width_rad` (π/6) and `tubeStripeWidthPx(footprint)`;
  - `k_tube_stripe_fade_start_px` 0.75 and `_end_px` 1.5, with `constexpr tubeStripeEdgeWeight(stripe_px)`, the smoothstep of the linear share;
  - `k_tube_stripe_facing_start` 0.25881904510252074 and `_end` 0.5, with `tubeFacetFacing(std::array<double,3>, std::array<double,3>)` (defined in `tube_skin.cpp`) and `constexpr tubeStripeFacingWeight(facing)`, the same smoothstep;
  - `TubeRing{center_mm, across_mm, normal_mm}`;
  - `tubeVertUniforms(view_proj, rings)` builds `mvp = view_proj * translation(rings.front().center_mm)` and the ring centres relative to the first.
  - The header includes `camera3d.hpp` (`Vec3`, `Mat4`, `operator*`, `translation`, `length`, `normalized`).
- **`render/shaders/tube.vert`:**
  - `local = center[ring] + across[ring] * x + normal[ring] * y`, `gl_Position = u.mvp * vec4(local, 1.0)`, `v_model_position = local`;
  - `v_normal = a * (x / dot(a, a)) + b * (y / dot(b, b))`, unnormalized;
  - outputs use locations 0 to 8 (`v_instance` 8).
  - Every striped tube is round: `sampleTube(..., r0, r1)` in `entity_effects.cpp`, `thruster_trunk.cpp` and `core_beard.cpp`. So `|a| = |b| = r` per ring and `|v_normal| = 1 / r` at a vertex. On the interpolated normal this is within cos 7.5° (0.991) of `1 / r`.
  - A vertex's normal depends only on its `(cos θ, sin θ)`, so the interpolated normal is continuous across sides and rings.
- **`render/shaders/entity.vert`:**
  - `gl_Position = mvp * vec4(scaled_position, 1.0)`, `v_model_position = scaled_position`, with `mvp = inst[record].mvp`;
  - `v_normal = mat3(normal_matrix) * in_normal`, in world space;
  - outputs at locations 0 to 8.
- **Pipelines on `entity.frag`:** only `entity.vert` (`entity_renderer.cpp`, `spawn_zone_renderer.cpp`) and `tube.vert` (`entity_renderer.cpp`) feed it. Only `EntityRenderer::tubeRecord` sets `view.w = skinPatternSwitch(SkinPattern::k_tube_stripe)` (`entity_renderer.cpp`, around line 1018), so every stripe fragment comes from `tube.vert`. Its model frame is world axes translated to the first ring's centre: `v_normal` and `v_model_position` share axes.
- **`render/shaders/entity.frag`:**
  - `main()` starts `u = inst[v_instance].frag;`, then `ring_dx`, `ring_dy`, `ring_len2`, `stripe_footprint` and `stripe_facing = tubeFacetFacing(dFdx(v_model_position), dFdy(v_model_position));`, all before the clip discard and every branch;
  - `n = normalize(v_normal)` follows;
  - the stripe branch: `if (skin_pattern == k_skin_tube_stripe && tone == 3u) { stripe_edge = tubeStripeEdgeWeight(tubeStripeWidthPx(stripe_footprint)) * tubeStripeFacingWeight(stripe_facing); color = mix(u.palette[0], color, stripe_edge); }`, then `emissive_scale = ember * stripe_edge`;
  - constants `k_tube_stripe_width_rad`, `_fade_start_px`, `_fade_end_px`, `_facing_start`, `_facing_end` around line 151;
  - GLSL `tubeStripeWidthPx`, `tubeStripeEdgeWeight`, `tubeFacetFacing`, `tubeStripeFacingWeight` around lines 338 to 366;
  - the header comment's tube-stripe paragraph at lines 62 to 70.
- **`tube_skin_test.cc`:**
  - tests of the removed API or the old facing values:
    - `TubeStripeEdgeWeightTest.TheStripeWidthIsTheGridsStripeArc`, `.TheWidthIsTheStripeArcOverTheFootprint`, `.NoMeasuredChangeIsAnInfiniteWidth`, `.FaceOnNearShowsAndEdgeOnOrFarFades`;
    - all six `TubeFacetFacingTest.*`, with their helpers `V3`, `scaled`, `rotated`;
    - `TubeStripeFacingWeightTest.TheFacingEndsAreTheSinesOfOneAndTwoSides` and `.AnEdgeOnFacetHidesTheStripeAndAFaceOnOneKeepsTheWidthRule`;
  - `TheShaderMirrorsTheFadeConstants` reads `k_tube_stripe_width_rad` and the two facing constants from `entity.frag`;
  - `TubeVertUniforms.CameraRelativeMvpMatchesViewProjOfThePlacedPointFarFromTheOrigin` builds `view_proj = projectionMatrix(camera, 16/9) * viewMatrix(camera)` with a camera 400 km from the origin. It is the model for the `tubeCameraPosition` test.
- **SPIR-V:** the build embeds the checked-in `.spv` (`tools/shaders/shader.bzl`) and never compiles GLSL. `tools/shaders/recompile.sh` regenerates the files, and `--check` reports stale ones (ISSUE 26-12-01-16).
- **The heavy's blobs** (ISSUE 26-11-29-02, 26-11-16-18, 26-11-17-02 (b)) are the CORE heavy's dome shells (`k_milk_shell`). They show white in the scene viewer's default palette; `docs/background/core.md`: "Heavy. Grows translucent shells". P-REN-46.

## Probes

`generated/probe/backside-leftovers-slivers-{3,4}/`, BASE 14e4309. The setup is the CPU raster of rounds 1 and 2:
- a 24-side striped tube of radius 25 mm;
- a pinhole camera, 1280x720, 90° horizontal;
- 2x2-quad derivatives on the hit facet;
- a sweep over distance 0.5 to 14 m, screen angle 0 to 80°, axis tilt 0 to 70°, screen offset centre / 320 px / 600 px / corner, and 32 phases.

New in these rounds:
- the interpolated `tube.vert` normal and the per-fragment camera direction;
- the pixel distance to the tube's outline across the tube (bisection);
- neighbour weight steps across and within facets;
- coverage: rotations, in 1° steps over 120°, with no stripe fragment at weight ≥ 0.5.

Sanity lines, all passed:
- S1 reproduces rounds 1 and 2 (`stripe_px` 1.486, est 0.991, band 1.492), with face-on width 1.503 against the expected 2·sin 15°·2.87 = 1.486;
- the R3 row reproduces round 2 (`b1_drawn` 285, ratio 0.954);
- round 4 reproduces round 3's X rows.

| rule (exact facing fade × face-on width fade) | stripe weight within 1 px of the outline, ≤ 5 m | drawn (≥ 0.5) bands under 0.75 px | drawn bands of 0.75–1 px | face-on (facing ≥ 0.966) weight min, ≤ 5 m | weight step across / within a facet, ≤ 2 m | rotations with no stripe, 1 / 2 / 3 m |
|---|---|---|---|---|---|---|
| R3 (revision 3) | 1.000 | 0 | 285 | 0.509 | 1.000 / 0.030 | 0 / 0 / 0 |
| sin 40.5°–60° | 0.284 | 4 | 553 | 1.000 | 0.703 / 0.689 | 19 / 23 / 35 of 120 |
| sin 45°–60° | 0.039 | 0 | 462 | 1.000 | 0.824 / 0.825 | 19 / 23 / 35 |
| **sin 50°–65° (chosen)** | **0.000** | **0** | **212** | **1.000** | **0.789 / 0.778** | **27 / 39 / 35** |

Reading the chosen row:
- All 212 bands of 0.75–1 px are at 6 to 10 m, none within 1 px of the outline. A tube there is 3 to 5 px wide, and this is the face-on width fade taking it out, as decided.
- The weight steps the same across a facet boundary as inside one, so there are no blocks. The step of about 0.8 per pixel at 2 m is the fade's own slope: it spans 50° to 65° of the tube's turn, about 1.7 px at 2 m.
- Stripe weight within 1 px of the outline, per distance: 0.000 to 5 m, then 0.011 (6 m), 0.315 (8 m), 0.451 (10 m) and 0.322 (14 m), all in the far-fade regime.
- Mean face-on weight over all screen offsets: 1.000 to 5 m, then 0.994 (6 m), 0.865 (8 m), 0.697 (10 m) and 0.188 (14 m). R3's were 0.898, 0.531, 0.209 and 0.016. Screen-edge tubes project wider, which lifts the mean.
- At the screen centre at 720p the face-on width is 2·sin 15°·25·640/d px. That gives 1.66 px at the default 5 m (full weight) and 0.90 px at 9.2 m (weight 0.10).
- The probe used 0.766 and 0.906 for the ends, which are sin 50° and sin 65° within 5e-5.

The decision rule of round 4 also asked for zero 0.75–1 px bands within 1.5 px of the outline and full coverage at 1 to 3 m. No rule met it; the developer accepted the gaps and the far fade (Revision 4).

## Design

All in `src/unbound/render`. No new dependency edge, BUILD change, wire, sim or config change.

1. **`tube_skin.hpp`/`.cpp`**, per the API sketch:
   - `tubeCameraPosition`, `tubeStripeFacing` and `tubeStripeFaceOnPx` are defined in `tube_skin.cpp`;
   - the constants and the two weights stay `constexpr` in the header;
   - remove `k_tube_stripe_width_rad`, `tubeStripeWidthPx`, `tubeFacetFacing` (and its definition), and `#include <array>` if nothing else needs it.
2. **`tube.vert` and `entity.vert`:**
   - add `layout(location = 9) flat out vec3 v_camera;  // the camera, in v_model_position's frame`;
   - add this function, commented `// render/tube_skin.hpp tubeCameraPosition.`:
     ```glsl
     vec3 cameraPosition(mat4 m) {
         vec4 r0 = vec4(m[0][0], m[1][0], m[2][0], m[3][0]);
         vec4 r1 = vec4(m[0][1], m[1][1], m[2][1], m[3][1]);
         vec4 r3 = vec4(m[0][3], m[1][3], m[2][3], m[3][3]);
         vec3 a = cross(r1.xyz, r3.xyz);
         vec3 b = cross(r3.xyz, r0.xyz);
         vec3 c = cross(r0.xyz, r1.xyz);
         return -(a * r0.w + b * r1.w + c * r3.w) / dot(r0.xyz, a);
     }
     ```
   - `tube.vert` writes `v_camera = cameraPosition(u.mvp);`. `entity.vert` writes `v_camera = cameraPosition(mvp);`; no `entity.vert` draw reads it today.
   - Each header comment gains one sentence: v_camera is the point the draw's mvp maps to clip x = y = w = 0, the camera in the frame of v_model_position.
3. **`entity.frag`:**
   - **Input:** add `layout(location = 9) flat in vec3 v_camera;  // the camera, in v_model_position's frame`.
   - **Constants**, each commented "source: render/tube_skin.hpp. Keep the two in sync.":
     - replace `k_tube_stripe_width_rad` with `const float k_tube_stripe_face_chord = 0.5176381;`;
     - set `k_tube_stripe_facing_start = 0.7660444;` and `k_tube_stripe_facing_end = 0.9063078;`;
     - the two `_px` constants stay.
   - **Functions:** remove `tubeStripeWidthPx` and `tubeFacetFacing`. Add these after `tubeStripeEdgeWeight`, each commented with its C++ name:
     ```glsl
     float tubeStripeFacing(vec3 normal, vec3 position, vec3 camera) {
         vec3 to_camera = camera - position;
         float lengths = length(normal) * length(to_camera);
         return lengths > 0.0 ? clamp(abs(dot(normal, to_camera)) / lengths, 0.0, 1.0) : 1.0;
     }
     float tubeStripeFaceOnPx(vec3 normal, vec3 position, vec3 camera, vec3 dx, vec3 dy) {
         vec3 to_camera = camera - position;
         float to_length = length(to_camera);
         vec3 v = to_length > 0.0 ? to_camera / to_length : vec3(0.0);
         float mm_per_px = sqrt(length(dx - v * dot(dx, v)) * length(dy - v * dot(dy, v)));
         float scale = length(normal) * mm_per_px;
         return scale > 0.0 ? k_tube_stripe_face_chord / scale : uintBitsToFloat(0x7F800000u);
     }
     ```
   - **`main()`:** replace the five lines from `vec2 ring_dx` through `float stripe_facing = …` with `vec3 stripe_dx = dFdx(v_model_position);` and `vec3 stripe_dy = dFdy(v_model_position);`. They stay before the clip discard and every branch, because derivatives need uniform control flow.
   - **The stripe branch** becomes:
     ```glsl
     stripe_edge = tubeStripeEdgeWeight(tubeStripeFaceOnPx(v_normal, v_model_position, v_camera,
                                                           stripe_dx, stripe_dy)) *
                   tubeStripeFacingWeight(tubeStripeFacing(v_normal, v_model_position, v_camera));
     ```
     It passes the raw `v_normal`, not `n`: its length carries the radius. The `mix` and `emissive_scale = ember * stripe_edge` stay.
   - **Header comment**, tube-stripe paragraph: a stripe fragment's weight is `tubeStripeEdgeWeight(tubeStripeFaceOnPx(…)) * tubeStripeFacingWeight(tubeStripeFacing(…))`, from the interpolated tube normal, the model position, `v_camera` and the model position's screen derivatives. A stripe draws only where the tube faces the camera by more than `k_tube_stripe_facing_start`, so none reaches the outline, and it fades where it would be under `k_tube_stripe_fade_end_px` wide face-on. `view.xyz` plays no part in it.
4. **SPIR-V:** run `tools/shaders/recompile.sh`. `entity.frag.spv`, `entity.vert.spv` and `tube.vert.spv` change, and `tools/shaders/recompile.sh --check` reports nothing stale.
5. **Contract text:** replace the branch's rule `tubeStripeEdgeWeight(tubeStripeWidthPx(f)) * tubeStripeFacingWeight(tubeFacetFacing(dx, dy))`, with its `f` / `dx, dy` glosses, by the rule above in words: `w = tubeStripeEdgeWeight(tubeStripeFaceOnPx(n, p, c, dx, dy)) * tubeStripeFacingWeight(tubeStripeFacing(n, p, c))`, with:
   - `n` the interpolated tube normal (length 1/radius);
   - `p` the model position;
   - `c` the camera in that frame;
   - `dx`, `dy` the screen derivatives of `p`.

   Apply it in:
   - `entity_renderer.hpp` `addSkinnedTube` (around line 553);
   - `entity_shader_uniforms.hpp`, the `k_tube_stripe` paragraph (around line 138);
   - `entity_effects.hpp` `addStripedTube` (around line 317): "… fades where the tube faces the camera by less than `k_tube_stripe_facing_end` or the stripe would be narrower than `k_tube_stripe_fade_end_px` face-on (`tubeStripeFacingWeight`, `tubeStripeEdgeWeight`) …";
   - `mail_pattern.hpp` `SkinPattern::k_tube_stripe`: "… where the tube turns away from the camera or the stripe would project narrower than about a pixel face-on (`tubeStripeFacing`, `tubeStripeFaceOnPx`, render/tube_skin.hpp)".

Numbers (`tube_skin.hpp`):
- `k_tube_stripe_face_chord` = 2·sin(π `k_tube_skin_stripe_sides` / `k_tube_skin_sides`) = 2 sin 15° = 0.5176380902050415. It is the chord of one stripe over the radius, so a face-on stripe projects `k_tube_stripe_face_chord · r` mm.
- `k_tube_stripe_facing_start` = sin 50° = 0.766044443118978 and `k_tube_stripe_facing_end` = sin 65° = 0.9063077870366499 (engineering, probe -4).
- These are written as literals, because `std::sin` is not `constexpr` under C++20. The relations are the tests'.

### Public API sketch

`src/unbound/render/tube_skin.hpp`, replacing the branch's stripe-fade block (from `k_tube_stripe_width_rad` through `tubeStripeFacingWeight`):

```cpp
/// \brief A face-on stripe's projected width over the tube's radius: 2 sin(π
///   k_tube_skin_stripe_sides / k_tube_skin_sides) (2 sin 15°), the chord of its arc.
inline constexpr double k_tube_stripe_face_chord = 0.5176380902050415;

/// \brief The face-on stripe width, in pixels, at and below which a stripe draws as the tube's
///   body (engineering: a narrower band misses most pixel centres and rasterizes as a broken
///   bright line).
inline constexpr double k_tube_stripe_fade_start_px = 0.75;
/// \brief The face-on stripe width, in pixels, at and above which the width lets a stripe draw in
///   full (engineering: a band this wide covers a pixel centre in every column it crosses).
inline constexpr double k_tube_stripe_fade_end_px = 1.5;

/// \brief How much of a stripe the width rule lets show where a face-on stripe would project
///   `stripe_px` pixels wide: 0 at and below `k_tube_stripe_fade_start_px`, 1 at and above
///   `k_tube_stripe_fade_end_px` (`+infinity` included), between them the smoothstep `t² (3 - 2 t)`
///   of the linear share `t`; monotone non-decreasing.
/// \pre `stripe_px >= 0`, not NaN.
/// \detail Fades stripes out with distance. Pure.
[[nodiscard]] constexpr double tubeStripeEdgeWeight(double stripe_px);

/// \brief The facing (sin 50°) at and below which no stripe shows (engineering: a stripe facing
///   less lies within about a pixel of the tube's outline at the default camera distance).
inline constexpr double k_tube_stripe_facing_start = 0.766044443118978;
/// \brief The facing (sin 65°) at and above which the facing lets a stripe show in full.
inline constexpr double k_tube_stripe_facing_end = 0.9063077870366499;

/// \brief How much of a stripe shows where the tube faces the camera by `facing`: 0 at and below
///   `k_tube_stripe_facing_start`, 1 at and above `k_tube_stripe_facing_end`, between them the
///   smoothstep `t² (3 - 2 t)` of the linear share `t`; monotone non-decreasing.
/// \pre `facing` not NaN.
/// \detail `shaders/entity.frag` weights every stripe fragment (palette index 3) of a
///   `k_tube_stripe` draw by `tubeStripeEdgeWeight(tubeStripeFaceOnPx(n, p, c, dx, dy)) *
///   tubeStripeFacingWeight(tubeStripeFacing(n, p, c))`: colour `mix(palette[0], stripe colour,
///   weight)`, emissive term times the weight. `n` is the interpolated `shaders/tube.vert` normal,
///   `p` the model position, `c` the camera (`tubeCameraPosition` of the draw's mvp), and `dx`,
///   `dy` the screen derivatives of `p`. So a stripe turning toward the outline fades before it
///   reaches it, and the fade is continuous over the tube. Pure.
[[nodiscard]] constexpr double tubeStripeFacingWeight(double facing);

/// \brief The point `mvp` maps to clip `x = y = w = 0`, the eye of a perspective view, in the
///   frame `mvp` takes its input in: the solution `p` of `row_i(mvp) · (p, 1) = 0` for rows 0, 1
///   and 3.
/// \pre The xyz parts of rows 0, 1 and 3 of `mvp` are linearly independent (true for
///   `projectionMatrix(camera, aspect) * viewMatrix(camera)` times any invertible affine model
///   matrix).
/// \detail For `tubeVertUniforms(view_proj, rings).mvp` it is the camera position minus
///   `rings.front().center_mm`. `shaders/tube.vert` and `shaders/entity.vert` compute it per
///   vertex from their mvp (Cramer's rule over the three rows) and pass it on as `v_camera`.
///   Pure.
[[nodiscard]] Vec3 tubeCameraPosition(Mat4 const& mvp);

/// \brief How squarely a surface of normal `normal` at `position` faces a camera at `camera`:
///   `|normal · (camera - position)| / (|normal| |camera - position|)`, in [0, 1]; 1 when either
///   length is 0.
/// \pre Every component finite.
/// \detail Independent of `normal`'s length and sign. Pure.
[[nodiscard]] double tubeStripeFacing(Vec3 const& normal, Vec3 const& position,
                                      Vec3 const& camera);

/// \brief The width in pixels a stripe would project to if it faced the camera, at a fragment of
///   a round tube: `k_tube_stripe_face_chord / (|normal| · m)`, `m = sqrt(|dx⊥| |dy⊥|)`, where
///   `dx⊥`, `dy⊥` are the parts of `dx`, `dy` perpendicular to the unit direction from `position`
///   to `camera` (`dx`, `dy` themselves when `camera == position`). `+infinity` when `|normal| ·
///   m` is 0.
/// \pre Every component finite. `normal` is the interpolated tube normal, of length 1 / radius
///   (`shaders/tube.vert`: `across · x / |across|² + normal · y / |normal|²` of a round ring).
/// \detail `dx`, `dy` are the screen-space derivatives of the position (mm per pixel along screen
///   x and y). Their parts across the view ray measure the millimetres one pixel spans at the
///   fragment's distance, whatever the surface's tilt. So the result is `k_tube_stripe_face_chord
///   · radius / m`, independent of the facing and continuous over the tube. Strictly decreasing
///   in `|normal|` and in `m`. Pure.
[[nodiscard]] double tubeStripeFaceOnPx(Vec3 const& normal, Vec3 const& position,
                                        Vec3 const& camera, Vec3 const& dx, Vec3 const& dy);
```

`tubeStripeEdgeWeight` and `tubeStripeFacingWeight` keep their bodies; the constants above and their order replace the branch's block.

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `tube_skin.hpp`, `tube_skin.cpp`, `tube_skin_test.cc` | `//src/unbound/render:tube_skin` | 35 |
| `shaders/entity.frag`, `.spv` | `:entity_frag` | 35 |
| `shaders/entity.vert`, `.spv` | `:entity_vert` | 35 |
| `shaders/tube.vert`, `.spv` | `:tube_vert` | 34 |
| `entity_renderer.hpp` (doc) | `:entity_renderer` | 33 |
| `entity_shader_uniforms.hpp` (doc) | `:entity_shader_uniforms` | 43 |
| `entity_effects.hpp` (doc) | `:entity_effects` | 26 |
| `mail_pattern.hpp` (doc) | `:mail_pattern` | 56 |

(Counted on `main` at 14e4309.) There are 14 changed files, all in one module, and every target sits in the render subtree. About 40 coder turns.

### Derived data

The three `.spv` files are regenerated in Design 4. Nothing else changes: no mesh, table, hash, snapshot or wire value depends on the fade.

## Acceptance criteria

1. `tube_skin.hpp` matches the API sketch:
   - `k_tube_stripe_face_chord`, `tubeCameraPosition`, `tubeStripeFacing` and `tubeStripeFaceOnPx` are declared with its Doxygen;
   - the facing ends are sin 50° and sin 65°;
   - `grep -rn 'tubeStripeWidthPx\|tubeFacetFacing\|k_tube_stripe_width_rad' src` is empty.
2. `tube.vert` and `entity.vert` write `v_camera` at location 9 through `cameraPosition` of their mvp, and `entity.frag` reads it at location 9.
3. `entity.frag`:
   - mirrors `k_tube_stripe_face_chord`, both `_px` constants and both facing constants under the same names;
   - computes `stripe_dx` and `stripe_dy` before the clip discard;
   - its stripe branch is the Design 3 expression on `v_normal`, `v_model_position` and `v_camera`, and reads neither `u.view` nor `n`.
4. SPIR-V:
   - `tools/shaders/recompile.sh --check` reports no stale `.spv`;
   - `git diff --stat 4ee6531 -- src/unbound/render/shaders/` lists `entity.frag.spv`, `entity.vert.spv` and `tube.vert.spv`.
5. After the merge, `grep -rn 'ISSUE 26-11-24-19\|ISSUE 26-11-29-02\|ISSUE 26-11-16-18\|ISSUE 26-11-17-02' src tools` is empty.
6. Shots (Sequencing 3) under `generated/sv/backside-slivers/after5/`, judged by the art critic against `before2/` (a `main` build) and `after4/` (revision 3):
   - **Difference check first:** the after5 set differs from after4 along tube outlines in `o_heavy_rest_back` and `o_medium_jet_q`. A pixel-identical set means the shader did not reach the screen: stop and report.
   - **No outline lines:** no cyan or pale-grey line hugging a tube's outline, continuous or dashed, at any width, in `o_*_rest_back`, `o_*_rest_top`, `o_*_jet_back`, `o_*_jet_q`, `o_*_5m`, `core_arms_close`, `core_beard_close`, `o_medium_rest_back_1080` and `core_override_back`. This covers the critic's locations `hrb3`, `mrb3`, `ljq2`, `mjq2`, `hjq2`, `hjq3`, `cac` and `cbc3`.
   - **No blocks over bends:** none where a stripe fades over a bend (the `lrb2`, `ljb`, `mrt` locations in `o_light_rest_back`, `o_light_jet_back` and `o_medium_rest_top`). Each fade is a smooth ramp.
   - **Face-on stripes kept:** where a tube faces the camera with a stripe in its middle band, the stripe shows in full colour in every suit at 1280x720 and 1920x1080, including `o_*_5m` at the default distance.
   - **Accepted:**
     - a tube that shows no stripe from the shot's side (the gaps);
     - stripes faint or gone in `o_heavy_far` at 720p and dimmed in `o_heavy_far_1080`;
     - face-on stripes about 2 px wide, such as the back bars from behind, when they are not on an outline.
7. `bazel build //...`, `tools/run_tests.sh` and the four merge gates of CLAUDE.md pass.

## Test contract

All in `tube_skin_test.cc`, from the header alone.

- **`k_tube_stripe_face_chord`** equals `2 sin(π k_tube_skin_stripe_sides / k_tube_skin_sides)` within 1e-12 (a relation, not a literal).
- **`k_tube_stripe_facing_*`:**
  - equal `std::sin(50° in rad)` and `std::sin(65° in rad)` within 1e-12 (the documented contract);
  - `0 < start < end < 1`.
- **`tubeStripeFacingWeight`** and **`tubeStripeEdgeWeight`** keep the branch's cases on the new constants:
  - 0 at and below the start;
  - 1 at the end, above it and at 1 (or `+infinity` for the width);
  - strictly between 0 and 1 one `std::nextafter` step above the start, and at `end · (1 - 1e-6)` below the end. One `nextafter` below the end rounds to 1, because the smoothstep is flat there;
  - the smoothstep of the linear share in between;
  - monotone.
- **`tubeCameraPosition`:**
  - For `mvp = projectionMatrix(camera, aspect) * viewMatrix(camera)`, it returns `camera.position` within 1e-6 of its distance from the origin. Cover several cameras (yaw, pitch, aspect 16/9 and 4/3), one of them 400 km from the origin as in the existing `TubeVertUniforms` test.
  - With `view_proj * translation(t)` it returns `camera.position - t`.
  - For `tubeVertUniforms(view_proj, rings).mvp` copied back into a `Mat4` from the float array, it returns `camera.position - rings.front().center_mm` within 1 mm, at a camera 2 to 20 m from the rings.
  - With a model rotation and a uniform scale `R·s`, it returns the camera expressed in the model frame (`(R s)⁻¹ (eye - t)`) within 1e-6 relative.
  - A singular `mvp` (zero matrix) is a precondition violation: undefined, not tested.
- **`tubeStripeFacing`:**
  - normal parallel to `camera - position`: 1;
  - perpendicular: 0;
  - at an angle θ between them: |cos θ| within 1e-12, for θ in {0°, 30°, 60°, 90°, 120°};
  - unchanged by scaling `normal` by 1e-3 and 1e3 and by negating it, and by a common translation of `position` and `camera`;
  - zero `normal`, or `camera == position`: 1;
  - result in [0, 1] over random inputs.
- **`tubeStripeFaceOnPx`:**
  - with `view` the unit direction to the camera and `dx`, `dy` perpendicular to it of lengths `a` and `b`: `k_tube_stripe_face_chord / (|normal| sqrt(a b))` within 1e-12 relative;
  - adding any multiple of the view direction to `dx` or `dy` (a tilted surface) leaves it unchanged within 1e-9 relative: the facing-independence the shader relies on;
  - `|normal| = 1/r`, `a = b = d/f` (mm per pixel at distance `d`, focal `f` px) gives `k_tube_stripe_face_chord · r f / d`. For example `r` 25, `f` 640, `d` 5000 gives 2 sin 15° · 3.2;
  - doubling `|normal|` or both derivative lengths halves it;
  - `dx` or `dy` zero, or `normal` zero: `+infinity`;
  - `camera == position`: uses `dx`, `dy` whole.
- **Composition** (the per-fragment rule, through the public functions only):
  - At facing ≤ start the stripe weight is 0 for every face-on width.
  - At facing ≥ end it equals `tubeStripeEdgeWeight(px)`.
  - For a round tube of radius 25 mm whose camera lies 5 m away along the normal (with derivatives as in a 1280x720, 90° view), the weight is 1.
  - At 14 m it is 0; the face-on width there is 0.59 px, below the fade start.
  - Name the relation in the test (face-on width against the fade ends), not the literal.
- **Shader mirror:** `TheShaderMirrorsTheFadeConstants` reads `k_tube_stripe_face_chord`, both `_px` constants and both facing constants from `entity.frag` and compares them as float. It also checks that `entity.frag` contains neither `tubeFacetFacing` nor `tubeStripeWidthPx`. Optionally: `tube.vert` and `entity.vert` both contain `v_camera = cameraPosition(`.
- **Do not test:** GPU output, `addSkinnedTube` records, or the exact fade-end values beyond their documented sines.
- **Smoke:** the shots of Sequencing 3. No automated GPU test exists for entity draws.

## Playtest steps

P-REN-142 Tube stripes without outline slivers (stills `generated/sv/backside-slivers/after5/`, before `before2/`).

Setup: `./play`, team CORE, each suit (light, medium, heavy), `suit_model = mesh`, flat map, third person at 1280x720 and at 1920x1080. Orbit the suit at rest and while jetting up and back, at 2 m, at the default 5 m and at 8 m. Then first person with a tube-arm weapon in view, and once with an effect colour override from the colour menu.

- **Correct:**
  - stripes run along the middle of each tube;
  - turning toward the outline, a stripe fades smoothly into the body colour before reaching it, and from some sides a tube shows no stripe;
  - at 8 m the stripes dim into the body;
  - no steps or blocks where a tube bends, and no flicker in motion.
- **Wrong:** a thin, 1 px or dashed cyan or pale line hugging a tube's outline; a stripe fading in visible facet-wide blocks.
- **Over-corrected:** most tubes plain from most angles at 2 m; stripes dim while facing the camera at 5 m.

## Sequencing

1. **`tube_skin.hpp`/`.cpp`:** the new constants and three functions, and the removals (Design 1). In `tube_skin_test.cc`, only to keep the tree compiling and green:
   - delete the twelve tests listed in Current state, and the helpers `V3`, `scaled` and `rotated` if nothing else uses them;
   - in `TheShaderMirrorsTheFadeConstants`, delete the `k_tube_stripe_width_rad` line and the two facing-constant lines. The shader still holds the old values until step 2, and the tester restores the mirror against the new names.

   Builds green on its own.
2. **Shaders and contract text:** `tube.vert`, `entity.vert`, `entity.frag` (Design 2 and 3), then `tools/shaders/recompile.sh` (Design 4) and the contract text (Design 5). One commit, green.
3. **Shots:** from a build of this branch, outside the sandbox:
   - copy `generated/sv/backside-slivers/after4.sh` to `generated/sv/backside-slivers/after5.sh`;
   - set `O=/ai/unbound/generated/sv/backside-slivers/after5`;
   - inside the `for s in light medium heavy` loop, after the `o_${s}_jet_q` line, add `  shot o_${s}_5m --at 200 $c --camera-at 1500,-4700,2000 --look-at 0,0,1100` (a 5 m orbit, the default third-person distance);
   - run it.

   Times 200 and 400 are 10 ms multiples. The before set `before2/` is from `main` (7914ba46) and is not re-shot; it has no `o_*_5m`, so those shots are judged on their own.
4. **Orchestrator, with the merge:**
   - Delete `docs/issues/nit-26-11-24-19-*`, `low-26-11-29-02-*`, `nit-26-11-16-18-*` and `nit-26-11-17-02-*`. If the merge of `tools/scene_viewer/scenes/tubes_a_switch.sh` conflicts on line 2, resolve it by deleting the line.
   - Add to `low-26-11-02-08-*`: "(m) In the scene viewer's default palette the heavy's shells read as white specular blotches to the art critic (three reports); judged at P-REN-46".
   - File a nit issue: "CORE back bars' stripe ignores `--body-color` (pure white in `generated/sv/backside-slivers/after4/core_override_back/200.png`)".
   - `docs/status/presentation.md`: the sentence on striped tubes ("… fade a stripe into the body colour where the skin turns edge-on (ISSUE 26-11-24-19)") becomes "striped tubes draw a stripe only where the tube faces the camera by more than sin 50°, fading in to sin 65°, and fade it with distance once a face-on stripe would be under 1.5 px (`render/tube_skin.hpp`)".
   - `docs/PLAYTEST.md`: drop the ISSUE 26-11-24-19 mentions (`grep -n 26-11-24-19`), and add P-REN-142.

## Out of scope / follow-ups

- **A fourth stripe** (`k_tube_skin_stripe_count` 4, one every 90°), if the gaps read badly at P-REN-142. With the sin 50°–65° window (about 67° at weight ≥ 0.5, plus the stripe's 30°), four stripes should always leave one in the middle band; confirm with probe -4's COVER loop before planning.
- **The back bars' colour override:** the issue filed in Sequencing 4.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - 2 sin 15° from the grid;
  - sin 50° and sin 65° from probe -4;
  - the probe table from `generated/probe/backside-leftovers-slivers-{3,4}/output.txt`;
  - 1.66 px at 5 m, 0.90 px at 9.2 m and 0.59 px at 14 m recomputed from 2 sin 15° · 25 · 640 / d.
- [x] Current state cited from the kept branch's `tube_skin.hpp`, `tube_skin.cpp`, `tube_skin_test.cc`, `tube.vert`, `entity.vert` and `entity.frag`; from `entity_renderer.cpp` (`tubeRecord`, pipelines); `spawn_zone_renderer.cpp`; the `sampleTube` callers; and the report's O2.
- [x] Probe results with passed sanity lines: `generated/probe/backside-leftovers-slivers-{3,4}/`, BASE 14e4309.
- [ ] Not established:
  - the GPU picture (the prober has no GPU), so criterion 6 opens with a difference check;
  - the float precision of `cameraPosition` on the GPU. The CPU statement is tested on the float-cast tube mvp, and the tube mvp's translation is camera-local, so the numbers stay small.
- [x] P-REN-142 free (PLAYTEST ends at P-REN-141, P-REN-143); issue IDs exist.
- [x] No new dependency edge; no simulation change.
- [x] Blast radius filled in; no header the whole tree includes.
- [x] Every In line has a criterion.
- [x] Open questions empty.
