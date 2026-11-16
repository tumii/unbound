# PLAN-deep-straps-mail-ring: DEEP loses its shoulder straps; the plate mail wraps a part on its skin ring

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (lines 3 and 5; runway piece VF-16)
Concept sources: none. Art canon: docs/background/deep.md.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Two small faults of the DEEP suit. Draft, quoted: "minor: "armor" texture on medium side is distorted" and "minor: DEEP armor still has straps, but no backpack: screenshot_20261116_084505.png remove." The developer saw the distortion on DEEP (`screenshots/screenshot_20261116_084304.png`: smeared wedges at the medium's hip side, below the tasset).

## Scope

- In:
  - DEEP's two shoulder straps are no longer built: the `k_yoke` armour of `ArmourStyle::k_scale_plates` is empty.
  - The plate-mail pattern takes its place on a part from the baked skin ring, as the hex lattice and the rough skin do, and fades to plain on faces turned along the mail axis.
- Out:
  - The pattern's look itself (plate width, pitch, seams, distance fade): unchanged constants. ISSUE 26-10-21-16 (a) (ribs at 5 m) is not addressed.
  - CORE's rough skin and MERC's hex lattice: untouched. The developer guessed the smear also shows on CORE; CORE already uses the ring and the cap fade, so the playtest step only asks to look.
  - The side-arm link strap (`entity_effects`, `addSidearmHarness`): a different thing, untouched.

## Current state

Read at `2e15e04`:

- Straps: `src/unbound/render/suit_mesh.cpp` `shoulderStrap` and `yokeArmour` (the yoke's whole armour is the two straps), constants `k_strap_cast_distance_mm`, `k_strap_fan_rows`, `k_strap_rows`, `k_strap_half_width_mm`, context fields `strap_x` and `strap_parts`, the call at the `k_yoke` case (`.armor = yokeArmour(...)`). `suit_mesh.hpp`, scale-plates section: the `k_yoke` clause ("Armour the two shoulder straps ... ends on the back at the pack's top face height") and the torso-clearance sentence "The straps end on the back above the stow floor; their clearance from the drawn ridge ... is not promised". Tests naming them: `suit_mesh_test.cc` around lines 581, 3239 to 3304 and 4362.
- Mail pattern: `src/unbound/render/shaders/entity.frag` `mailPattern(v_model_position, axis_index)` reads `patternPoint`: `arc = length(cross_pair) * atan(cross_pair.x, cross_pair.y)`, `t = dot(p, a)`, about the mail axis through the mesh origin (the bone's rest joint). The radius varies over a part that is not a cylinder about that axis, so the columns stretch into wedges, and `atan` has a wrap line. `hexLattice()` and `roughSkin()` read `skinPlane(cell)` instead: `arc` from the baked ring (`v_skin_ring`, `v_skin_girth_mm`, `v_skin_t_mm`; `bakeSkinRing`, `suit_mesh.hpp`) with a whole number of cells (`skinRingCells`), "so the lattice closes around a part with no wrap line". The rough skin alone also fades by `1 - smoothstep(k_skin_cap_fade_start, k_skin_cap_fade_end, |dot(n, axis)|)` (the end-cap fade).
- Every mail vertex already carries the ring: `suit_mesh.hpp` ("Those vertices carry `bakeSkinRing(undersuit, axis)`'s ring"), for every skin style.
- `src/unbound/render/mail_pattern.hpp` (`//src/unbound/render:mail_pattern`): `mailPatternAt(point_mm, along, footprint)` is the written definition of the shader's plate-mail term; `hexLatticeAt(arc_mm, t_mm, ...)`; `skinRingCells(girth_mm, cell)`; `k_skin_cap_fade_start` 0.5, `k_skin_cap_fade_end` 0.85 ("Mirrored by the shader only"). `mailPatternAt` is called by `mail_pattern_test.cc` only.
- Shaders: GLSL in `render/shaders/`, the `.spv` checked in, regenerated with `tools/shaders/recompile.sh` (CLAUDE.md, MAP.md).
- Issues: `low-26-10-21-16` (b) (mail on the chest plate's top face) is touched by the cap fade; the art pair ticks it only if their shots show it gone.

The cause of the smear is read from the code, not confirmed by a picture taken for this plan: step 1 of the sequencing confirms it.

## Design

One module (`render`). No new dependency edge, no config, wire or map change.

**Straps.** Delete `shoulderStrap`, `yokeArmour`, the four strap constants and the context's `strap_x` and `strap_parts` with their set-up; the `k_yoke` case returns its base with an empty armour. `suit_mesh.hpp`: the `k_yoke` clause becomes "base as every anatomy part; armour empty"; the strap sentence of the torso-clearance clause goes.

**Mail on the ring.** With `W = k_mail_scale_width_mm`, `P = k_mail_row_pitch_mm`:

- Shader: `mailPattern()` takes `plane = skinPlane(W)`; `arc = plane.x`, `t = plane.y`; `arc_cells = arc / W`, `row_pos = t / P`; `footprint = max(plane.z, plane.w * W / P)` (`plane.z` is the arc footprint in cells per pixel, `plane.w` is `fwidth(t) / W`); the rest of the function is unchanged. `patternPoint` is deleted when nothing else reads it. The call site applies the end-cap fade to the mail sample exactly as the rough skin's branch does (shade toward 1, tilt times the fade).
- `mail_pattern.hpp`: `mailPatternAt` takes `(arc_mm, t_mm, footprint)` as `hexLatticeAt` does; `k_skin_cap_fade_*`'s `\brief` says "the rough skin's and the plate mail's fade".
- Recompile the `.spv` with `tools/shaders/recompile.sh`.

Odd rows are offset by half a plate; with a whole number `n = skinRingCells(girth, W)` of plates around, `fract(arc / W + 1/2)` is continuous across the wrap, so the pattern closes on every row.

Numbers: none new.

### Public API sketch

```cpp
/// \brief The plate-mail pattern `shaders/entity.frag` draws on a mail fragment at `arc_mm` around
///   its part and `t_mm` along its mail axis, for a fragment footprint of `footprint` cells per
///   pixel. The written definition of the shader's `k_plate_mail` term. `arc_mm` and `t_mm` are the
///   skin plane's, as `hexLatticeAt`'s with `H = k_mail_scale_width_mm`: `arc_mm = n W phi / (2
///   pi)` and `t_mm = skin_t_mm n W / girth`, `n = skinRingCells(girth, W)`, `phi` the baked ring's
///   angle.
/// \pre `footprint >= 0`; `arc_mm`, `t_mm` finite.
/// \detail With `P = k_mail_row_pitch_mm`, `W = k_mail_scale_width_mm`:
///   1. `row = floor(t_mm / P)`, `v = t_mm / P - row`;
///   2. to 6. as steps 3 to 7 of the present text, with `arc = arc_mm`.
///   Consequences: those of the present text, with the last two replaced by: away from the cell
///   edges the pattern repeats with period `2 P` in `t_mm` and with period `W` in `arc_mm` on a
///   row; `arc_mm` and `arc_mm + n W` give the same sample for every whole `n`, on every row, so
///   the pattern closes around a part with no wrap line; negating `arc_mm` gives the same sample
///   away from the cell edges. Pure, deterministic.
[[nodiscard]] MailSample mailPatternAt(float arc_mm, float t_mm, float footprint);
```

The coder writes the full `\detail` by carrying the present steps 3 to 7 and consequences over unchanged; only step 1 and the two listed consequences change.

`suit_mesh.hpp` `buildSuitMeshes`, scale-plates section: "`k_yoke`: base as every anatomy part. Armour empty (no straps)."

`entity_shader_uniforms.hpp` line 102's description of the plate-mail fragment gains "times the end-cap fade" where it lists what the fragment takes.

### Blast radius

| Target | Dependents |
|---|---|
| `//src/unbound/render:mail_pattern` | 46 (one function's signature; its only caller is its test) |
| `//src/unbound/render:suit_mesh` | 37 (comment changes in the header) |

Expected size: 7 files (`suit_mesh.hpp/.cpp`, `mail_pattern.hpp/.cpp`, `entity.frag`, its `.spv`, `entity_shader_uniforms.hpp`), one module, about 60 coder turns plus the art rounds.

### Derived data

- `entity.frag.spv` (regenerated, checked in).
- DEEP suit triangle counts fall by the straps (`2 * 36 * 7` vertices per suit).
- Tests asserting the straps and `mailPatternAt(point, axis, ...)` no longer describe the contract; the strap tests are deleted and the pattern tests rewritten by the tester.
- No table, map, hash or version.

## Acceptance criteria

For each suit (light, medium, heavy):

1. `buildSuitMeshes` with `k_scale_plates`: the `k_yoke` armour mesh is empty; every other part's meshes are vertex for vertex unchanged.
2. No strap code remains (`grep -i strap src/unbound/render/suit_mesh.cpp` finds nothing).
3. `mailPatternAt` meets its Doxygen; in particular `arc_mm` and `arc_mm + n W` agree on even and odd rows.
4. `entity.frag` has no `patternPoint`-based arc; the plate-mail branch reads `skinPlane` and applies the cap fade; the `.spv` in the commit is the recompiled one (`tools/shaders/recompile.sh` leaves the tree clean).
5. The art pair's shots under `generated/sv/` (named in the commit message): `deep_medium` and `deep_heavy`, side and back, 0.8 m from the hip and from the shoulder, before and after: after shows evenly sized plates around pelvis, abdomen and thigh, no wedges, no seam line down the part, bare shoulders.
6. If the before shot of step 1 does not show the wedges at the hip, the coder stops after the strap removal and reports; the mail change is then not merged.

Not established by the planner: that the wedges are this arc rule (read from the shader, no shot); whether ISSUE 26-10-21-16 (b) goes away with the cap fade; how the mail reads on DEEP's pelvis underside once faded to plain.

## Test contract

`mailPatternAt(arc_mm, t_mm, footprint)`:
- Classes: plate centre, lower edge, side seam; even and odd row; footprint at or below `k_mail_fade_start`, between, at or above `k_mail_fade_end`; `arc_mm` negative and positive; shifted by whole plates.
- Assert the documented ranges, the fade to `{1, 0}`, periodicity in both coordinates, closure over `n W`, the rounded lower edge relation, mirror symmetry in `arc_mm`.

`buildSuitMeshes`: `k_yoke` armour empty for `k_scale_plates` on each suit; the yoke's base still carries the mail tone and a baked ring where `skinOnSuit` holds.

Smoke: `buildSuitMeshes` for DEEP on each suit and quality builds; every mail vertex has `skin_girth_mm > 0`.

Do not test: the shader (no GPU in tests), pattern constants as literals, strap geometry.

## Playtest steps

**P-REN-91** (scene viewer `--faction deep`, medium and heavy, 720p, camera 1 m from the hip side, then from behind the shoulders; then the same on CORE):
- Correct: DEEP's mail plates are the same size all round the hips and thighs, with no stretched wedges and no vertical seam; no straps over the shoulders. CORE's skin shows no smear at the same places.
- Wrong: wedges or a seam line remain; the pelvis underside shows a swirl; a strap is still there.
- If CORE shows a smear: note where; that is a new finding, not part of this plan.

## Sequencing

1. Art coder: one before shot each of `deep_medium` hip side and shoulders (criterion 6 decides whether the mail part proceeds).
2. `suit_mesh.hpp/.cpp`: strap removal. Builds alone; the strap tests fail to hold until the tester deletes them (stated above).
3. `mail_pattern.hpp/.cpp`: the new `mailPatternAt`; `entity.frag` and its `.spv`; `entity_shader_uniforms.hpp` comment. `mail_pattern_test.cc` stops compiling until the tester's pass.

Parallel: not with `PLAN-deep-round-boot` (both edit `suit_mesh.cpp`); disjoint from the thruster, primitive-level and structure plans.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch carries `\brief` and `\pre`.
- [x] No new numbers; criteria follow from the rule.
- [x] Current state cited from code read for this plan; the unconfirmed cause is marked and gated by criterion 6.
- [x] No geometric premise needing a probe; the picture check is the art pair's first step.
- [x] Playtest ID free after P-REN-90; issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (render only).
- [x] Criteria and test contract cover both "In" lines.
- [x] Open questions empty.
