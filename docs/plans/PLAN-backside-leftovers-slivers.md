# PLAN-backside-leftovers-slivers: no stripe sliver along a tube's outline

Status: draft (parked again by the orchestrator: the first round's shots and the revision rested on a stale entity.frag.spv/tube.vert.spv, so the branch never reached the screen; with the SPIR-V regenerated (c960b4b) and main merged in (5dff4ba), the close outermost-side bands are 2 to 3 px and clean, but at orbit distance the same rule draws new 1 px lines, some dashed (B1 o_medium_jet_q, B2 core_arms_close), which criterion 5 rejects even as revised. Remedy: the deferred side-facing fade, or an explicit developer word on 1 px lines; needs a planner revision. Branch `worktree-agent-a2868d2398732e328` kept; real shots in generated/sv/backside-slivers/after3/ against before2/)
Pair: normal (a shader rule plus its CPU statement, fully specified; the art critic still judges the shots after the reviewer)
Backlog source: docs/backlog/final-backside-redesign.md (the series' art direction); umbrella docs/plans/PLAN-backside-leftovers.md, L2.
Concept sources: none (render look).
Closes: ISSUE 26-11-24-19 (cyan slivers on trunk outlines). Closes as by design: ISSUE 26-11-29-02, 26-11-16-18 and 26-11-17-02 (its item (a) closed with the paths plan; only the chest blob (b) is left) (see Current state, "the heavy's blobs").
Order: independent of PLAN-backside-leftovers-skin and -deep (disjoint files); never in parallel with another plan that edits `render/shaders/entity.frag`.

## Revision (developer decision)

The first round implemented this plan as written: the reviewer found it mergeable and the tester's suite is green. The art critic still saw lines along the outlines in the close shots and did not pass criterion 5. Why: the outermost front-facing side of the 24-side tube faces the camera by at most `sin(2π/24)` ≈ 0.26. Up close it projects about 2 to 3 px wide (`generated/sv/backside-slivers/diag/d_heavy_trunk`, `d_medium_arm`). A stripe on that side is a continuous, correctly foreshortened band, not a sub-pixel sliver, so no width threshold inside [1.25, 2.5] px removes it. The developer decided to accept such bands. Criterion 5 now only rejects lines narrower than about a pixel, broken lines and flicker. The code on the branch is unchanged and merges as is. The issue's "Done when" ("no stripe shows along a tube's outline from any camera") is closed by this decision, not met literally.

Not chosen: a second per-fragment fade by the side's own facing (from `dFdx`/`dFdy` of `v_model_position`), which would have removed the outer band. It goes to "Out of scope / follow-ups" in case the bands bother in play.

## Goal

CORE's striped tubes (trunks, tube arms, beard) show thin bright lines along their outlines from most cameras. The cause is a stripe side seen almost edge-on that projects under a pixel and rasterizes as a broken line. Today's fade works from one view direction per tube piece, so the faded band sits off the true outline. This plan fades a stripe by its own projected width in pixels, per fragment, from screen-space derivatives. Every stripe narrower than a pixel disappears wherever it is and whatever the camera, with no per-draw view direction involved.

## Scope

- In:
  - `shaders/tube.vert` passes the grid vertex's `(cos θ, sin θ)` as the skin ring;
  - `shaders/entity.frag`: the `k_tube_stripe` branch weights a stripe by `tubeStripeEdgeWeight(tubeStripeWidthPx(footprint))`, where `footprint` is the fragment's change of `θ` per pixel; the facing fade goes;
  - `render/tube_skin.hpp`: `tubeStripeWidthPx`, the new `tubeStripeEdgeWeight` (pixel width instead of facing) and the two pixel constants replacing `k_tube_stripe_edge_fade_start` and `_end`;
  - the contract text in `entity_renderer.hpp` (`addSkinnedTube`, `tubeRecord`), `entity_shader_uniforms.hpp` (the `k_tube_stripe` paragraph), `entity_effects.hpp` (`addStripedTube`);
  - removing the code links of the issues this plan closes.
- Out:
  - the CORE heavy's dome shells (the "blobs"): by design, no change; see Current state;
  - the per-draw view direction of the highlight (`view.xyz`): unchanged for every draw, tubes included;
  - stripe geometry (`buildTubeSkinMesh`: sides, tones, stripe placement) and the tube detail levels (`render/detail_level.hpp` `k_tube_near_radius_px`, `k_tube_mid_radius_px`; `addStripedTube` still switches stripes off at `k_far`);
  - the small grey blob at the heavy trunk's cyan-trim end that the art critic reported in the shoulder step: no shot path was recorded, so it is a follow-up for the art critic to locate if it is still visible in this plan's shots.
  - Follow-up, only if the accepted close-range bands bother in play (P-REN-142): a second per-fragment fade by the facing of the tube side itself. It needs no new input: `facing = sqrt(λmin / λmax)` of the Gram matrix of `dFdx(v_model_position)` and `dFdy(v_model_position)`. It would be 0 at `sin(2π/24)` and full at `sin(4π/24)`, so the outermost visible side never shows a stripe. That would be a new backlog draft.
  - ISSUE 26-12-01-07 (MERC heavy pack bars through the back plate), seen in this plan's shots: a separate defect in `merc_armour_mesh.hpp`.

## Current state

- Tube skins: `render/tube_skin.hpp` (target `//src/unbound/render:tube_skin`, pure). `buildTubeSkinMesh` gives grid vertex `(ring j, side k)` the position `(cos θ, sin θ, j)` with `θ = 2π k / k_tube_skin_sides` (24 sides). Tone `k_emissive` (palette index 3) goes on sides `k % 8 < 2`, so the three stripes cover `θ ∈ [0, 30°)`, `[120°, 150°)` and `[240°, 270°)`. `k_tube_stripe_edge_fade_start` 0.17 and `_end` 0.5 are facings. `tubeStripeEdgeWeight(facing)` is the smoothstep between them (`tube_skin.hpp:22-44`).
- `shaders/tube.vert` places the vertex and writes `v_skin_ring = in_skin_ring`, the baked value, which is zero on the tube grid. `v_model_position` is the position relative to the first ring's centre (`tube.vert:52-67`).
- `shaders/entity.frag:389-394`, `k_tube_stripe` branch: `if (skin_pattern == k_skin_tube_stripe && tone == 3u && dot(u.view.xyz, u.view.xyz) > 0.0) { stripe_edge = smoothstep(start, end, abs(dot(n, u.view.xyz))); color = mix(u.palette[0], color, stripe_edge); }`. `stripe_edge` then multiplies the emissive term (`emissive_scale = ember * stripe_edge`, line 412). The constants are mirrored at lines 146-148, and `tube_skin_test` `TheShaderMirrorsTheFadeEnds` reads them from the shader text.
- `EntityRenderer::addSkinnedTube` (`entity_renderer.cpp:940-978`) sets the record's `view.xyz` to the unit direction from the piece's mean ring centre to the camera (one per piece of up to 24 rings). `tubeRecord` writes `view.w = skinPatternSwitch(SkinPattern::k_tube_stripe)` (`entity_renderer.cpp`, after `drawRecord`). Its Doxygen in `entity_renderer.hpp` says `k_none`, which is stale.
- `addStripedTube` (`entity_effects.hpp:299-322`) draws stripes at `k_near` and `k_mid` (tube radius at least `k_tube_mid_radius_px` = 1 px; a stripe face-on is `π r / 6` wide, about half a pixel at that bound) and draws none at `k_far`. It carries the `\todo ISSUE 26-11-24-19` link.
- The heavy's blobs (ISSUE 26-11-29-02, 26-11-16-18, 26-11-17-02 (b)) are the CORE heavy's dome shells, not a specular fault. `suit_mesh.hpp:725-735`: the CORE style's `k_heavy` has a `shell` on `k_chest`, both `k_shoulder_joint`, both `k_shin` and both `k_foot`, drawn translucent with `SkinPattern::k_milk_shell` as "a milky body of the palette's player colour" (`entity_effects.cpp:1925-1931`). The blobs sit exactly at those sites, seen in `generated/sv/sidearm-reload-pose/heavy/pistol/p-70/frontleft/100.png` and `generated/sv/tube-handover-low/after/heavy/front_left/860.png`. In the scene viewer's default palette they show white; with an orange palette they show orange (`generated/sv/core-domes-feet/r2/shells_orange/100.png`). Every suit draws with the same `k_suit_lighting` (`renderer3d_impl.cpp:1499`), so the heavy's specular is the light's and the medium's. `docs/background/core.md` line 28: "Heavy. Grows translucent shells over the muscle-like armour". P-REN-46's correct look is "each a smooth milky body with soft edges, muscles faint behind it, on chest, shoulders, shins, boots and chin". The open look questions are ISSUE 26-11-02-08's.

## Design

All in `src/unbound/render`; no new dependency edge; no wire, sim or config change.

1. `tube.vert`: `v_skin_ring = in_position.xy;` (the grid vertex's `(cos θ, sin θ)`). Update the header comment's last sentence: the skin carries no mail, so the mail axis and the arc direction are zero, and the skin ring is the grid vertex's `(cos θ, sin θ)`, which `entity.frag`'s stripe fade reads.
2. `entity.frag`, before any branch that depends on the vertex tone (derivatives need uniform control flow within a quad; `skin_pattern` is per draw, `tone` is not), compute for every fragment:
   ```glsl
   vec2 ring_dx = dFdx(v_skin_ring);
   vec2 ring_dy = dFdy(v_skin_ring);
   float ring_len2 = dot(v_skin_ring, v_skin_ring);
   float stripe_footprint = ring_len2 > 1e-12
       ? (abs(v_skin_ring.x * ring_dx.y - v_skin_ring.y * ring_dx.x) +
          abs(v_skin_ring.x * ring_dy.y - v_skin_ring.y * ring_dy.x)) / ring_len2
       : 0.0;
   ```
   (`dθ = (x dy − y dx) / (x² + y²)` has no wrap at `±π`, unlike `fwidth(atan(...))`).
   The `k_tube_stripe` branch becomes: `if (skin_pattern == k_skin_tube_stripe && tone == 3u) { stripe_edge = tubeStripeEdgeWeight(tubeStripeWidthPx(stripe_footprint)); color = mix(u.palette[0], color, stripe_edge); }`, with the two GLSL functions written exactly as the C++ ones below. `emissive_scale = ember * stripe_edge` stays. The facing test and its `view.xyz` condition go. Constants: `k_tube_stripe_width_rad = 0.5235988` (π/6), `k_tube_stripe_fade_start_px = 0.75`, `k_tube_stripe_fade_end_px = 1.5`, each commented "source: render/tube_skin.hpp. Keep the two in sync." The old two constants go. The header comment's tube-stripe paragraph (lines 61-66) is rewritten to the new rule.
3. `tube_skin.hpp`: the API below replaces the two facing constants and the old `tubeStripeEdgeWeight`. The stripe width in radians is derived from the grid constants, not written twice.
4. Contract text: `addSkinnedTube`'s `\detail` says that a stripe fragment's weight is `tubeStripeEdgeWeight(tubeStripeWidthPx(f))`, `f` the fragment's change of skin angle per pixel (screen-space derivatives), and that `view.xyz` still drives the highlight. `tubeRecord`'s Doxygen says `k_tube_stripe` (the code's value). The `k_tube_stripe` paragraph of `EntityFragUniforms` in `entity_shader_uniforms.hpp` (around line 136) gets the same rule. In `addStripedTube` the sentence "A stripe fades into the body colour ... along the tube's outline" becomes "A stripe fades into the body colour, glow included, where its projected width falls under `k_tube_stripe_fade_end_px` (`EntityRenderer::addSkinnedTube`, `tubeStripeEdgeWeight`), so no stripe narrower than a pixel draws along the tube's outline", and the `\todo ISSUE 26-11-24-19` lines go.
5. Links of the issues closed as by design: delete the `\todo ISSUE 26-11-29-02` line in `entity_lighting.hpp:21` and the `# ISSUE 26-11-16-18 ...` line in `tools/scene_viewer/scenes/tubes_b_hand_back.sh:2`. In `tools/scene_viewer/scenes/tubes_a_switch.sh:2` the branch retitled the link to "barrels through the forearm", but `main` has since closed that item (paths plan) and left the line as `# ISSUE 26-11-17-02 Tube switch shots: heavy chest blob`. The merge therefore conflicts on this one line. Resolve it by deleting the line: both items are closed.

Numbers (engineering, `tube_skin.hpp`):
- `k_tube_stripe_fade_start_px = 0.75`: a band narrower than this misses most pixel centres and draws as a broken line, so it draws as body.
- `k_tube_stripe_fade_end_px = 1.5`: from here on a band covers a pixel centre in every column it crosses.
- Consequence for face-on stripes (width `π r / 6` px, `r` the tube radius in px): full from `r ≥ 2.87` px, gone at `r ≤ 1.43` px. That is inside the `k_mid` band (1 to 4 px), which fades smoothly into `k_far`'s stripe-less draw instead of popping. At `k_near` (`r ≥ 4` px, face-on width ≥ 2.09 px) a face-on stripe is always full.
- The art round may move the start within [0.5, 1.0] px and the end within [1.25, 2.5] px, start < end, if the shots ask for it. It records the values in the header.

### Public API sketch

`src/unbound/render/tube_skin.hpp` (replacing `k_tube_stripe_edge_fade_start`, `k_tube_stripe_edge_fade_end` and the facing `tubeStripeEdgeWeight`):

```cpp
/// \brief The arc one stripe covers, in radians: `2π k_tube_skin_stripe_sides /
///   k_tube_skin_sides` (π/6).
inline constexpr double k_tube_stripe_width_rad =
    2.0 * std::numbers::pi * static_cast<double>(k_tube_skin_stripe_sides) /
    static_cast<double>(k_tube_skin_sides);

/// \brief The projected stripe width, in pixels, at and below which a stripe draws as the tube's
///   body (engineering: a narrower band misses most pixel centres and rasterizes as a broken
///   bright line).
inline constexpr double k_tube_stripe_fade_start_px = 0.75;
/// \brief The projected stripe width, in pixels, at and above which a stripe draws in full
///   (engineering: a band this wide covers a pixel centre in every column it crosses).
inline constexpr double k_tube_stripe_fade_end_px = 1.5;

/// \brief The width in pixels a stripe would project to at a fragment whose skin angle changes
///   by `footprint` radians per pixel: `k_tube_stripe_width_rad / footprint`; for `footprint <=
///   0` (no change measured), `+infinity`.
/// \pre `footprint` not NaN.
/// \detail Strictly decreasing in `footprint > 0`. `shaders/entity.frag` measures `footprint` per
///   fragment as `(|x dFdx(y) - y dFdx(x)| + |x dFdy(y) - y dFdy(x)|) / (x² + y²)` of the
///   interpolated skin ring `(x, y) = (cos θ, sin θ)` (0 where `x² + y² <= 1e-12`), so it grows
///   without bound toward the tube's outline, where the skin turns edge-on, and with distance.
///   Pure.
[[nodiscard]] constexpr double tubeStripeWidthPx(double footprint);

/// \brief How much of a stripe shows at a fragment where the stripe projects `stripe_px` pixels
///   wide: 0 at and below `k_tube_stripe_fade_start_px`, 1 at and above
///   `k_tube_stripe_fade_end_px` (`+infinity` included), between them the smoothstep `t² (3 - 2 t)`
///   of the linear share `t`; monotone non-decreasing.
/// \pre `stripe_px >= 0`, not NaN.
/// \detail The fragment's colour is the body colour (`palette[0]`) mixed to the stripe colour by
///   this weight, and its emissive term is multiplied by it, so no stripe narrower than a pixel
///   draws, along the outline or at range. The CPU statement of the `k_tube_stripe` branch of
///   `shaders/entity.frag`, which applies `tubeStripeEdgeWeight(tubeStripeWidthPx(footprint))` to
///   every stripe fragment (palette index 3) of a `k_tube_stripe` draw, whatever its `view.xyz`.
///   Pure.
[[nodiscard]] constexpr double tubeStripeEdgeWeight(double stripe_px);
```

`addSkinnedTube` (`entity_renderer.hpp`), the `\detail` sentence that replaces "with `w = tubeStripeEdgeWeight(|n · v|)` ... along the tube's outline":

```cpp
///   Drawn with `SkinPattern::k_tube_stripe`: a stripe fragment takes the body colour mixed to the
///   stripe colour by `w = tubeStripeEdgeWeight(tubeStripeWidthPx(f))` (render/tube_skin.hpp),
///   `f` the fragment's change of skin angle per pixel, and its emissive term times `w`, so no
///   stripe narrower than a pixel draws along the tube's outline. The record's view direction
///   (the piece's mean ring centre to the camera) lights the highlight only.
```

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `render/tube_skin.hpp` | `//src/unbound/render:tube_skin` | 35 |
| `render/shaders/entity.frag` | `:entity_frag` (+ `data` of four tests) | 35 |
| `render/shaders/tube.vert` | `:tube_vert` | 34 |
| `render/entity_renderer.hpp` (doc) | `:entity_renderer` | 33 |
| `render/entity_shader_uniforms.hpp` (doc) | `:entity_shader_uniforms` | 43 |
| `render/entity_effects.hpp` (doc, link) | `:entity_effects` | 26 |
| `render/entity_lighting.hpp` (link) | `:entity_lighting` | 3 |

The tree has 1,731 targets, and no header here is included by most of it. 9 files (the 7 above, the two scene scripts, and `tube_skin_test.cc` rewritten). One module (`render`) plus `tools/scene_viewer/scenes`. About 40 coder turns.

### Derived data

None. No mesh, table, hash, snapshot or wire value depends on the fade. Shots under `generated/sv/backside-foot-art/` are evidence, not inputs.

## Acceptance criteria

1. `tube_skin.hpp` has no `k_tube_stripe_edge_fade_start`, `k_tube_stripe_edge_fade_end` or facing parameter. It declares `k_tube_stripe_width_rad`, `k_tube_stripe_fade_start_px`, `k_tube_stripe_fade_end_px`, `tubeStripeWidthPx` and `tubeStripeEdgeWeight(stripe_px)` with the Doxygen above.
2. `entity.frag` mirrors the three constants under the same names (a test reads them from the shader text). It computes the footprint outside every tone-dependent branch. Its stripe branch reads neither `u.view` nor `n`.
3. `tube.vert` writes `v_skin_ring = in_position.xy`.
4. After the merge, `grep -rn 'ISSUE 26-11-24-19\|ISSUE 26-11-29-02\|ISSUE 26-11-16-18\|ISSUE 26-11-17-02' src tools` is empty.
5. Shots (Playtest steps list them) saved under `generated/sv/backside-slivers/`. Checked by the art critic in `o_*_rest_back`, `o_*_jet_q`, `o_heavy_far*`, `core_arms_close` and `core_override_back`, against the before set from `main` in `generated/sv/backside-slivers/before/`:
   - no cyan or pale-grey line narrower than about a pixel, and no broken or dashed line, along any tube outline;
   - accepted (developer): a continuous band about 1.5 px or wider hugging a close tube's outline, which is the stripe on the outermost visible side;
   - stripes still show face-on on the trunks and tube arms at the same frames as the before set.
6. `bazel build //...`, `tools/run_tests.sh` and the four merge gates of CLAUDE.md pass.

## Test contract

- `tubeStripeWidthPx`:
  - for `footprint > 0` it equals `k_tube_stripe_width_rad / footprint` and is strictly decreasing (pairs such as 0.01 < 0.1 < 1);
  - at `footprint == k_tube_stripe_width_rad` it is 1;
  - `footprint == 0` and a negative footprint give `+infinity`;
  - NaN is undefined (not tested).
- `k_tube_stripe_width_rad` equals `2π k_tube_skin_stripe_sides / k_tube_skin_sides` (a relation, not the literal).
- `tubeStripeEdgeWeight`:
  - 0 at 0, at half the start and at exactly `k_tube_stripe_fade_start_px`;
  - 1 at exactly `k_tube_stripe_fade_end_px`, above it and at `+infinity`;
  - strictly between 0 and 1 one ulp-scale step inside each end (use `std::nextafter`);
  - between the ends it equals the smoothstep of the linear share;
  - monotone non-decreasing over a sweep 0..2·end;
  - `0 < start < end` holds.
- Composition (the per-fragment rule): with `footprint → 0` (face-on and near) the weight is 1. For a footprint larger than `k_tube_stripe_width_rad / k_tube_stripe_fade_start_px` (edge-on or far) it is 0.
- Shader mirror: `entity.frag` defines `k_tube_stripe_width_rad`, `k_tube_stripe_fade_start_px` and `k_tube_stripe_fade_end_px` equal (as float) to the header's, and no `k_tube_stripe_edge_fade_` name. This replaces `TheShaderMirrorsTheFadeEnds`.
- Do not test: the constants' values; GPU output; `addSkinnedTube` records (private state).
- Smoke: the scene viewer shots of step 3 (no automated GPU test exists for entity draws).
- The coder rewrites `tube_skin_test.cc`'s `TubeStripeEdgeWeightTest` suite to this contract and lists it under "Tests I rewrote or deleted".

## Playtest steps

P-REN-142 Tube stripes without outline slivers (stills `generated/sv/backside-slivers/`, before `generated/sv/backside-foot-art/`). `./play`, team CORE, each suit (light, medium, heavy), `suit_model = mesh`, flat map, third person at 1280x720 and at 1920x1080. Orbit the suit at rest and while jetting up and back, at 2 m and at 6 m. Then first person with a tube-arm weapon in view, and once with an effect colour override (`--effect-color`-style player override in the colour menu).
- Correct: stripes run on the tubes' faces. As a tube turns, a stripe narrows toward the outline and, at 6 m, dims into the body. At 2 m a narrow but solid band may stay along the outline (accepted). No flicker along a tube's length in motion.
- Wrong: a hair-thin or dashed cyan or pale line hugging a tube's outline; stripes flickering as broken dashes.
- Over-corrected: the stripes gone from trunks at 2 m, or stripes dimming visibly while still facing the camera at 2 m.

## Sequencing

1. `tube_skin.hpp`: the new constants and functions (constexpr, header-only), the old ones removed. `tube_skin_test.cc`'s fade suite is rewritten to the new contract. Builds green on its own: no other C++ uses the removed names (`grep -rn 'k_tube_stripe_edge_fade\|tubeStripeEdgeWeight' src tools` lists only `tube_skin.hpp`, `tube_skin_test.cc` and `entity.frag`).
2. Shaders (`tube.vert`, `entity.frag`) and the contract text in `entity_renderer.hpp`, `entity_shader_uniforms.hpp` and `entity_effects.hpp`, plus the three link edits of Design 5. One commit; the shader-mirror test passes again here.
3. Shots: from a worktree build, outside the sandbox, run `generated/sv/backside-foot-art/stripes.sh` with `O=/ai/unbound/generated/sv/backside-slivers` (copy the script; edit only `O`). Times 200 and 400 are 10 ms multiples. Add a 1920x1080 `o_medium_rest_back` (`--size 1920x1080`).
Steps 1 to 3 are done on branch `worktree-agent-a2868d2398732e328` (e8be061, ef8dccd; shots in `generated/sv/backside-slivers/`). No coder round is needed.

3b. Before set: from a `main` build, outside the sandbox, run the same `generated/sv/backside-slivers/shots.sh` with `O=/ai/unbound/generated/sv/backside-slivers/before` (copy the script and edit only `O`). The orchestrator assigns this to a coder resumed on the kept worktree or does it itself. It replaces the old `backside-foot-art` set, which predates the pose changes.
3c. Art critic: judges criterion 5 as revised on the existing after set against `before/`. If it passes, merge the branch as is.
4. Orchestrator, with the merge:
   - delete `docs/issues/nit-26-11-24-19-*`, `low-26-11-29-02-*` and `nit-26-11-16-18-*`;
   - resolve the `tubes_a_switch.sh` line 2 conflict by deleting the line (Design 5), and delete `nit-26-11-17-02-*`;
   - add to `low-26-11-02-08-*`: "(m) In the scene viewer's default palette the heavy's shells read as white specular blotches to the art critic (three reports); judged at P-REN-46";
   - update `docs/status/presentation.md`'s "striped tubes fade a stripe into the body colour where the skin turns edge-on (ISSUE 26-11-24-19)" to "striped tubes fade a stripe into the body colour where it projects narrower than about a pixel; up close, the stripe on a tube's outermost visible side stays as a solid band of 1.5 px or more (accepted)";
   - in `docs/PLAYTEST.md`, drop the two ISSUE 26-11-24-19 mentions (the trunk step's "Wrong" line, around line 797, and P-REN-132 (3), around line 985; `grep -n 26-11-24-19`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; the face-on consequences (2.87 px, 1.43 px, 2.09 px) recomputed from `π r / 6` and the two thresholds.
- [x] Current state cited from `tube_skin.hpp`, `tube.vert`, `entity.frag`, `entity_renderer.cpp`, `entity_effects.hpp`, `suit_mesh.hpp`, `entity_effects.cpp`, `renderer3d_impl.cpp`, `core.md`, PLAYTEST P-REN-46.
- [x] No geometric premise needs a probe: the rule is the defining property (projected width) measured by the GPU itself. Not established: how the shots look (no GPU in the prober's sandbox).
- [x] P-REN-142 free (P-REN-140 and -141 are taken by L1's plans); issue IDs exist; shot times 200, 400.
- [x] No new dependency edge.
- [x] Blast radius filled in; no header the whole tree includes.
- [x] No simulation change.
- [x] Every In line has a criterion.
- [x] Open questions empty.
