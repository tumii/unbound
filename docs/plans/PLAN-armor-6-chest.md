# PLAN-armor-6-chest: one breastplate with shoulder straps into the pack on every suit, the medium's chevron cascades on it, the heavy's chest shell on top

Status: ready
Pair: normal (the torso armour rebuilt on one seating rule; one new public helper; the harness, surface chevrons and strap fields deleted; the seam glow lowered; presentation only)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md: D3 and D5, which the developer settled during planning:
  - the light wears a breastplate instead of the harness;
  - under "always extending", the medium's chevron cascade lies on that breastplate, which shows at its edges, and the heavy's chest shell lies on the cascade.
- Also §3 issues 26-10-11-00, 26-10-03-00 (a)(b) and 26-10-01-03 (a).
- The developer's goals: "for DEEP, again, the armor should be logically built from S to M to L, always extending"; "thrusters/pack/arms are embedded into the mesh armor".
Concept sources:
- `docs/art/deep-core-armor-design-language.md`:
  - §3.7: "Undersuit dominant, with scale plates only at the thruster locations and on the breastplate"; §1 classes table, Light: "a breastplate that anchors the backpack".
  - §3.3: "Chest: a cascade of downward-pointing chevron plates running from sternum to abdomen. This is the key recognition feature."
  - §3.6: "Shell coverage: Chest: over the chevrons, which stay visible at the edges"; §4: "Shell plates need about 2–3× the thickness of scale plates, plus a visible offset gap."
- `guidance/unbound - armors - public summary.csv` rows `,differences,"silhouette of light/medium/heavy armor is distinct, ..."` and `,commonalities,"... furthermore all armors have a fair amount of emissive highlights."`.
- No `guidance/deviation-*.md` touches the suit look.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The torso reads light < medium < heavy by addition.
- **Every suit:** a breastplate on the chest front, with two shoulder straps over the trapezius that end on the pack, so the pack is anchored to the armour.
- **Medium (and so heavy):** the 5-chevron cascade lies on the breastplate and a 4-chevron cascade on the abdomen.
- **Heavy:** a double-layer shell plate on standoffs over the cascade's middle, chevrons visible around it.

Every torso plate is seated by casting onto the body's own surface, so nothing is buried at the sides (the T-slits) or stands off as a shelf (26-10-11-00).
The chevron lips glow as thin lines below the bloom threshold, so they no longer read as bright stripes or glitter at range.

## Scope

- In:
  - `surfaceHit` (public, `render/suit_mesh.hpp`): sphere tracing onto a set of core parts.
  - `k_chest` armour: breastplate; with `chest_chevrons > 0` the chest cascade on it; with `chest_shell` the chest shell plate.
  - `k_yoke` armour: the two shoulder straps (today always empty).
  - `k_abdomen` armour: with `abdomen_chevrons > 0` the abdomen cascade.
  - All of these are `buildShellPlate` grids (PLAN-armor-4), single-layer except the shell.
  - `ArmorLayout` gains `chest_shell` (heavy) and loses `strap_band_rows`, `scale_width`, `scale_length`, `scale_overlap_percent`. The validity clause that tied the band to the chevrons goes.
  - New `k_chest_shell_layer`.
  - `armorReach` for `k_chest`, `k_abdomen`, `k_yoke`.
  - `armorLayoutExtends` compares `chest_shell`.
  - Deleted:
    - `strapMesh`, the breast band and belt wraps, `torsoArmourMesh`'s strap path, the pack-buried test helper;
    - `SurfaceChevron`, `buildSurfaceChevron`, `k_surface_chevron_point_share`, `k_run_chevron_point_share`;
    - `ScaleMailShape` leftovers if any.
  - Seam glow: `k_glow_suit_seam` (a `GlowLevel`) becomes `k_glow_peak_suit_seam` (a peak below the bloom threshold), used by the suit and arm mesh draws.
- Out:
  - Pauldrons, upper arms, forearms (PLAN-armor-7, which still uses `buildChevron` and `chevronCascade` for the pauldron).
  - Pelvis and thighs (PLAN-armor-8); the helmet and the heavy's chin (PLAN-armor-9).
  - The pack shell (PLAN-armor-5) and the shoulder wings.
  - Deleting `S` / `scale_thickness` (PLAN-armor-7, the last plate user).
  - Hazard stripes (void).
  - Emissive colour roles (`docs/backlog/add-advanced-customizable-color-handling.md`).

## Current state

- `src/unbound/render/suit_mesh.cpp`:
  - `torsoArmourMesh` (l.603):
    - the chest's straps and band (`strapMesh` l.505, surface chevrons; the light's harness);
    - the chest or abdomen cascade `chevronCascade` (l.380) of `buildChevron`s in a virtual box grown by `S_c`.
  - `buildChevron` seats each wing on the ellipse inscribed in the box, which lies inside the rounded torso box at its sides, so wing ends sink into the body (the "comb of T-slits", 26-10-03-00 (a)(1)).
  - The box keeps the chest's top depth all the way down, so the cascade stands off as a shelf over the tapered lower chest (26-10-11-00).
  - Pitch rule: `pitch = (top - bottom - last_drop) / (count + overlap + ...)`, `height = pitch (1 + overlap)`; chest from `t` below the top face to `3t` above the bottom face, abdomen from `13/20` of the half height above the centre to `t` above the bottom face; spans from `ArmorLayout`; each point `k_chevron_drop_slope * span * half.x` below its ends; every lip but the first `k_emissive`.
- `buildSuitMeshes`' `k_chest`, `k_abdomen` clauses (`suit_mesh.hpp` l.380-430). The `k_yoke` armour is always empty.
- `src/unbound/render/plate_mesh.hpp`: `SurfaceChevron`, `buildSurfaceChevron`, the point shares; `buildShellPlate` (PLAN-armor-4, with `double_layer`, `lip_tone`, `lip_share`).
- `unbound/modelling/suit/armor.hpp`:
  - `ArmorLayout`: `strap_band_rows` 3/0/0, `chest_chevrons` 0/5/5, `abdomen_chevrons` 0/4/4, spans and overlap, `scale_*`, `shin_shell`, `boot_shell`;
  - `armorReach(k_chest) = S + 5t`.
- `unbound/modelling/suit/body_solid.hpp`: `bodyPartOutsideMm` (a lower bound on the Euclidean distance for every shape: safe for sphere tracing).
- The core parts are the undersuit's hosts (`anatomyHost` never exceeds the core part), so a point on a core part's surface is on or outside the undersuit.
- Medium figures, for scale: chest top half width 215, bottom 165, half depth 125 to 109, rounding 45, `chest_joint_up` 1290 to `shoulder_up` 1610. The yoke is top half width 95, bottom 215, half depth 75 centred 50 mm back, from 1570 to 1670 high. The pack top is at the yoke's bottom.
- `src/unbound/render/glow_tuning.hpp`: `k_glow_suit_seam = GlowLevel::k_faint` (peak 1.25, over the bloom threshold 1.0). `entity_effects` passes `glowForAlpha(k_glow_suit_seam, 1)` to every mesh-mode suit draw and to the utility-arm mesh draws (`entity_effects.hpp` l.436, l.772).
- Issues:
  - 26-10-11-00 (closed here);
  - 26-10-03-00 (a)(1) T-slits, (a)(2) strap whiskers, (a)(4) collar spikes, (b) dotted lips: closed here. (a)(3) knee horns and (a)(5) elbow slivers stay for PLAN-armor-4's and -7's art round;
  - 26-10-01-03 (a): closed here;
  - 26-10-01-01 (c) strap and band tests: void with the harness;
  - 26-10-01-02 (a) "the stepped chest reads slightly as ribs": judged in this plan's playtest.

## Design

### Seating: `surfaceHit`

`surfaceHit(parts, origin, direction, max_mm)` sphere-traces `F(p) = min over parts of bodyPartOutsideMm(part, p)` from `origin` along unit `direction`:
- step `0.9 F` while `F > 0.01 mm`, at most `max_mm` travelled and at most 512 steps;
- returns the point, and the normal as the unit central-difference gradient of `F` (half step 0.5 mm);
- returns nothing on a miss.

Casts are made in the body frame `(right, forward, up)` on the core parts of `suitCoreBody(suit)`, which is the frame `bodyPartOutsideMm` reads. Each hit point and normal is then moved into the part's bone rest frame like every suit mesh vertex: minus the rest joint, axes `(x, y, z) = (right, up, forward)`. Below, `x`, `y`, `z` mean right, up and forward, relative to the part's centre.

Every plate below is a `buildShellPlate` grid whose inner points are `hit.point + o * hit.normal` for an offset `o`, with normals `hit.normal`. A missed cast is a construction error; on the shipped suits every cast hits. The tests assert it.

With `t = plate_thickness`, `g_s = k_plate_seat_gap_mm = 1` (engineering: the plate's inner face just clear of the undersuit's surface-nets error), and `C` the core chest part (centre `c`, top half sizes `hx, hy, hz`, bottom half width and depth `hx_b, hz_b`, rounding `ρ`). Half width at height `y` (relative to `c`): `hx(y) = hx_b + (hx - hx_b)(y + hy) / (2 hy)`.
A front cast at `(x, y)` is from `(x, y, c.z + 1000)` along `-z` onto `{C}`.

### Breastplate (every suit, `k_chest` armour)

Grid of 6 rows x 7 columns:
- row `i` at `y_i = (-hy + ρ) + ((hy - ρ / 4) - (-hy + ρ)) i / 5` (from just above the bottom rounding up onto the top rounding); row 0 is the top, so the lip strip is the top edge;
- column `j` at `x = (-1 + 2j / 6) k_breastplate_span hx(y_i)`;
- front casts, offset `g_s`;
- `thickness t`, `double_layer false`, `standoff 0`, `tone k_primary`, `lip_tone k_primary`.

`k_breastplate_span = 0.85` (engineering: the plate wraps onto the chest's side roundings).

### Shoulder straps (every suit, `k_yoke` armour)

Per side `σ`, at `x_s = σ (r_neck + |a.right|) / 2` (today's strap line; `r_neck` the core neck radius, `a` the right shoulder joint's centre), a grid of 7 rows x 2 columns:
- columns at `x_s ± k_strap_half_width_mm`;
- row `i` at angle `θ_i = 30° i` (0 front, 90 over the top, 180 back), cast from `P + 600 (0, sin θ_i, cos θ_i)` toward `P` (direction `-(0, sin θ_i, cos θ_i)`) onto `{C, Y, K}`, the core chest, yoke and pack parts;
- `P = (x, c.y + hy, Y.centre.z)`: the chest's top-face height, the yoke's depth centre, and the column's `x`;
- offset `g_s`, `thickness t`, single layer, no standoff, `k_primary`.

So each strap starts on the chest's top-front edge where the breastplate's top row ends, runs over the trapezius slope and ends on the yoke's back face at the pack's top.

`k_strap_half_width_mm = 25` (the old strap width, 50 mm).

### Chest cascade (`chest_chevrons > 0`, on the breastplate)

The existing pitch rule, counts, spans, drop slope and lap, over `[top, bottom] = [hy - t, -hy + 3t]` relative to `c`. Chevron `k` (ends at `y_e`, point drop `d_k = k_chevron_drop_slope * span_k * hx(y_e)`, height `h`) is a grid of 2 rows x `2K + 1` columns (`K = k_chevron_facets`):
- column `j` at `x_j = span_k hx(y_e) (j - K) / K`;
- row 0 (top edge) at `y = y_e - d_k (1 - |x_j| / (span_k hx(y_e)))`, offset `g_s + t + 2t` (on the breastplate, lifted `2t`);
- row 1 (lower edge) at that `y - h`, offset `g_s + t`;
- front casts;
- `thickness t`, single layer, no standoff, `tone k_primary`, `lip_tone` `k_emissive` for `k > 0` and `k_primary` for `k = 0`, `lip_share = k_chevron_lip_share`.

The lower chevron's row 0 lies `2t` out and over the upper one's row 1, so each lower chevron laps outside, as today.

`k_chevron_lip_share = 0.3` (engineering: a thin glowing line on the lower chevron's top edge, the issue's "thinner lips").

### Abdomen cascade (`abdomen_chevrons > 0`)

The same rule on the core abdomen part `A_b`, in the abdomen bone's frame:
- over `[top, bottom] = [13/20 hy_A, -hy_A + t]`, spans linear from `abdomen_top_span_percent` to `abdomen_bottom_span_percent` as today;
- row offsets `g_s + 2t` and `g_s` (no breastplate under it);
- front casts onto `{A_b}`.

### Heavy chest shell (`chest_shell`, `k_chest` armour, after the cascade)

Grid of 4 rows x 5 columns:
- rows at `y` from `0.55 hy` down to `-0.35 hy`;
- columns at `x = (-1 + j / 2) 0.6 hx(y)`;
- front casts, offset `g_s + 4t + k_shell_gap`;
- `thickness = k_chest_shell_layer`, `layer_gap = k_shell_layer_gap`, double layer, `inset k_shell_outer_inset`;
- `standoff = 3t + k_shell_gap` (down to the breastplate), `standoff_half = k_shell_standoff_half_share t`;
- `tone k_primary`, `standoff_tone k_undersuit`.

The neck chevron above, the lowest chevrons below and the wing ends at the sides stay visible.

`k_chest_shell_layer = 6 mm`: with the heavy's `t = 10` and inflation 60, the shell's outer face lies at `1 + 40 + 4 + 6 + 3 + 6 = 60 mm`, exactly the full-inflation envelope. Arm, held-gun and stow clearances are proven against that envelope, so the shell may not pass it. It is static_asserted in `suit_geometry.hpp` for every suit with `chest_shell`: `g_s + 4t + k_shell_gap + k_shell_layer_gap + 2 k_chest_shell_layer <= inflation`.

### Layout, reach and numbers

- `ArmorLayout`: `+ chest_shell` (false / false / true); `- strap_band_rows, scale_width, scale_length, scale_overlap_percent`. The validity clause `(strap_band_rows > 0) == (chest_chevrons == 0)` goes; `chest_chevrons > 0` or `== 0` are both valid. `armorLayoutExtends` adds `!lighter.chest_shell || heavier.chest_shell`.
- `armor.hpp`: `k_plate_seat_gap = 1 mm`, `k_chest_shell_layer = 6 mm`.
- `armorReach`:
  - `k_chest = g_s + t + (chest_chevrons > 0 ? 3t : 0) + (chest_shell ? k_shell_gap + k_shell_layer_gap + 2 k_chest_shell_layer : 0)`;
  - `k_abdomen = abdomen_chevrons > 0 ? g_s + 3t : 0`;
  - `k_yoke = g_s + t`.
  - The scale layer no longer applies to these kinds.
- `buildSuitMeshes`' envelope clause: `k_yoke`'s armour is measured against the union of the core chest, yoke and pack parts (the straps run over all three), the others against their own part. The `[measured]` exceedances of `k_chest` and `k_abdomen` are removed: both become asserted.
- Seam glow: `k_glow_peak_suit_seam = 0.6f` (engineering: below `k_bloom_threshold`, so lips self-light without a halo and do not glitter at 50 m). `entity_effects` passes it where it passed `glowForAlpha(k_glow_suit_seam, 1)`. `k_glow_suit_seam` is deleted.

### Clearances (contract, tested)

At rest, every vertex of the `k_chest`, `k_yoke` and `k_abdomen` armour, moved to the body frame:
- lies outside every firable column (`exhaustCarveMm(suitExhaustRays(suit), v) <= 0`);
- lies at least `k_stow_gap - 1 mm` from every stow solid of `armLayoutStows(suit)` (`weaponBoxOutsideMm`);
- lies outside every orb's cavity.

By the numbers the straps' outer faces lie 15-25 mm in front of the stows' pack-side faces. A violation is a plan defect: stop and report, do not tune.

### Public API sketch

```cpp
// src/unbound/render/suit_mesh.hpp

/// \brief Where a cast hit a set of parts: the point and the unit outward normal there.
struct SurfaceHit {
    std::array<double, 3> point{};
    std::array<double, 3> normal{};
};

/// \brief The first point where the ray from `origin` along `direction` meets the union of
///   `parts` (all in one frame, mm, axes `(right, forward, up)` as `bodyPartOutsideMm` reads
///   them), by sphere tracing `F = min over parts of bodyPartOutsideMm`: steps of `0.9 F` while
///   `F > 0.01`, at most `max_mm` along the ray and 512 steps; the normal is the unit
///   central-difference gradient of `F` with half step 0.5 mm. Nothing on a miss, or when
///   `origin` is inside the union.
/// \pre `direction` unit; `max_mm > 0`; `parts` non-empty and well formed.
/// \detail Safe because `bodyPartOutsideMm` never exceeds the Euclidean distance: no step passes
///   through the surface. The returned point has `|F| <= 0.01 mm`. Pure, deterministic.
[[nodiscard]] std::optional<SurfaceHit> surfaceHit(std::span<BodyPart const> parts,
                                                   std::array<double, 3> const& origin,
                                                   std::array<double, 3> const& direction,
                                                   double max_mm);

// buildSuitMeshes' \detail, `k_chest`, `k_yoke`, `k_abdomen` clauses replaced by this plan's
//   Design (each grid, cast, offset and shape), stated in the header with the constants named.
//   The armour-empty list loses `k_yoke` (the straps) and `k_abdomen` stays empty exactly when
//   `abdomen_chevrons == 0`. The clearance clause of Design is stated for these kinds.

// src/unbound/render/plate_mesh.hpp: SurfaceChevron, buildSurfaceChevron,
//   k_surface_chevron_point_share, k_run_chevron_point_share deleted.

// src/unbound/render/glow_tuning.hpp

/// \brief The emissive peak of the suit meshes' glowing lips (`k_emissive` tone of the
///   mesh-mode suit and utility-arm draws): below `k_bloom_threshold`, so a lip is a self-lit
///   line with no halo and does not glitter at range.
inline constexpr float k_glow_peak_suit_seam = 0.6f;
// k_glow_suit_seam deleted; entity_effects.hpp's addSuitBody and the utility-arm draw briefs
//   name k_glow_peak_suit_seam.

// unbound/modelling/suit/armor.hpp

///   `chest_shell`: the double-layer shell plate over the chest cascade.
//    ArmorLayout: + bool chest_shell (light false, medium false, heavy true);
//                 - strap_band_rows, scale_width, scale_length, scale_overlap_percent.

/// \brief The gap (mm) between the undersuit and a torso plate's inner face (engineering).
inline constexpr MilliMeterI32 k_plate_seat_gap = 1 * mm;
/// \brief The thickness (mm) of each layer of the chest shell plate: as thick as the heavy's
///   full-inflation room allows (static_asserted in suit_geometry.hpp).
inline constexpr MilliMeterI32 k_chest_shell_layer = 6 * mm;

// armorReach: k_chest, k_abdomen, k_yoke as Design; armorLayoutExtends: + chest_shell.

// unbound/modelling/suit/suit_geometry.hpp
/// \brief Whether the chest shell of `type` (when its layout has `chest_shell`) stays inside the
///   full-inflation envelope: `k_plate_seat_gap + 4 t + k_shell_gap + k_shell_layer_gap + 2
///   k_chest_shell_layer <= inflation`. Static_asserted for every suit. Pure.
[[nodiscard]] constexpr bool chestShellFits(suit::SuitType type);  // detail
```

## Acceptance criteria

1. Every suit has a breastplate and two straps. Each strap starts at the breastplate's top edge, runs over the shoulder slope and ends on the yoke's back at the pack's top; seen from the side there is no gap between the strap and the pack.
2. The medium and heavy carry 5 chest chevrons on the breastplate (its edges visible around them) and 4 abdomen chevrons; the light carries none.
3. The heavy alone has the chest shell: two layers, four dark standoffs, chevrons visible above, below and at the sides.
4. Every cast hits on every suit. Every plate's inner face lies within `[g_s - 0.5, g_s + 0.5] mm` of its part's core surface at its grid points (offset `g_s` rows) or at the documented offset (cascade, shell rows).
5. `k_chest` and `k_abdomen` armour lie within their `armorReach` envelope with no `[measured]` exception (26-10-11-00 closed); `k_yoke` within its union envelope.
6. The Design's clearance clause holds for every suit.
7. The chest shell is inside the full-inflation envelope (static_asserted).
8. No suit draw passes a glow at or above `k_bloom_threshold` for the lips.
9. `strapMesh`, `SurfaceChevron` and the deleted `ArmorLayout` fields no longer exist; `armorLayoutExtends` holds for both pairs.
10. Kernel hash unchanged; all gates green.

## Test contract

`surfaceHit`:
- a box, a capsule and an ellipsoid hit head-on: the point lies on the analytic surface within 0.01 mm and the normal is the analytic normal within 1 degree;
- a miss returns nothing;
- an origin inside returns nothing;
- the union of two parts returns the nearer;
- `max_mm` shorter than the distance returns nothing;
- determinism.

`buildSuitMeshes` (rewrite the torso tests):
- per suit, the presence and count of breastplate, straps, chevrons and shell by the layout fields (piece counts from vertex counts per piece: `buildShellPlate`'s formula);
- criteria 4-6;
- the lower chevron's top edge outside the upper one's lower edge where they lap (lap relation);
- every lip `k_emissive` except chevron 0's, the breastplate's and the straps';
- left = mirrored right (the straps: the left strap mirrors the right);
- determinism;
- the vertex cap.
- Delete the strap, band, belt-wrap and buried-in-pack tests that pin the harness, and the old cascade's virtual-box tests.

`armorReach` / `armorLayoutExtends` / validity: the new formulas, `chest_shell`'s implication and a false case; the removed band clause no longer rejects a layout with both band rows and chevrons, since the field is gone.

`chestShellFits`: true on shipped data; false when the layer is made thicker than the room in a test copy of the inputs (constexpr helper over explicit arguments, if the coder exposes one, else the static_assert alone).

Smoke: `scene_viewer_smoke_test` mesh shots; `tests/render_sim/suit_mesh_step_world_test.cc`'s posed envelope with the new `armorReach`.

Do not test: grid shares, spans and the glow value as literals; the look.

## Playtest steps

P-REN-05 (plates; torso sub-step replaced). `tools/scene_viewer/scenes/deep_plates_g_chest_closeup.sh` and `deep_plates_b_lineup.sh` (both existing), plus the issue's +89 look: `bazel-bin/tools/scene_viewer/scene_viewer --suit heavy --suit-model mesh --camera front --weapons melee,none,none,none,none,none --do "look:0,89@0" --at 600 --size 1280x720 --out /tmp/unbound_sv/chest/heavy_up`.
- Correct:
  - the light has a smooth breastplate and two straps over the shoulders into the pack;
  - the medium's chevrons cascade over the breastplate, which shows at their sides, and the abdomen carries smaller chevrons;
  - the heavy's chest wears a thick two-layer plate on dark posts, chevrons framing it;
  - lips are thin glowing lines; no shelf over the abdomen and no stepped bands at +89;
  - at 50 m the three torsos differ and nothing glitters.
- Wrong: wing ends sunk into the body; plates floating off the chest; a strap through the helmet, the neck or a stowed gun; the shell touching the chevrons.
- Over-corrected: the heavy's shell hiding the whole cascade; lips invisible at 3 m.

## Sequencing

1. `surfaceHit` in `suit_mesh` (with tests). Builds alone, unused. One commit.
2. `armor.hpp` and `suit_geometry.hpp`:
   - the new field and constants, `armorReach`, `armorLayoutExtends`, `chestShellFits` and its static_assert;
   - the deleted fields stay for one more step, kept only for the old strap code.
   One commit.
3. `suit_mesh`:
   - the torso armour rebuilt (breastplate, straps in `k_yoke`, cascades, shell);
   - the harness code deleted;
   - the deleted `ArmorLayout` fields removed with their last reader;
   - `plate_mesh`'s surface chevron deleted;
   - Doxygen and the suit_mesh tests.
   One commit; the visible change.
4. `glow_tuning` and `entity_effects`: `k_glow_peak_suit_seam`. One commit.
5. Tester pass.

It runs after PLAN-armor-5-pack. It must merge before PLAN-armor-7-arms (shared `suit_mesh.*`, `armor.hpp`).

Hand-over notes for the orchestrator:
- 26-10-11-00 closed;
- 26-10-03-00 keeps (a)(3) and (a)(5) only;
- 26-10-01-03 (a) closed (with PLAN-armor-4 the file goes);
- 26-10-01-01 (c) strap and band part void;
- P-REN-05's torso text replaced.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (today's pitch, span and strap line; design doc for the shell; the envelope for the shell layer; engineering shares named).
- [x] No new dependency edge violates MAP.md; no include cycle (`suit_mesh` already reads modelling and animation).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
