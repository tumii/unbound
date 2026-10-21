# PLAN-armor-4-shins: tapered shin guards on a closed greave, the heavy's first appliqué shell plates on shin and boot

Status: ready
Pair: normal (one new pure builder, the shin and boot armour rebuilt, the tube-shell keep-out machinery deleted; presentation only)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md: D4, which the developer settled during planning as "shell plates only, no follow up, frame and hazard stripes are obsolete"; D6 ("Close the shin shell back"); §3 issues 26-10-01-03 and 26-10-18-13 (a).
- The developer's goals: "for DEEP, again, the armor should be logically built from S to M to L, always extending; the L part was held back multiple times already, time to get it its distinct large armor additional plates this time."
- Settled in planning: Deep plates are chevrons, never hexagons ("not hex plates but chevron-ones, we do not use hex plates for DEEP"); the series is split by body region, and each region plan gives light, medium and heavy at once.
Concept sources:
- `guidance/unbound - armors - public summary.csv` row `,differences,"silhouette of light/medium/heavy armor is distinct, notable difference in size. ..."`.
- `docs/art/deep-core-armor-design-language.md`:
  - §3.6: "Outer shell: a few large, clunky add-on plates bolted over the scale armor (appliqué armor). Each shell plate is double-layered. Brackets, standoffs, and clamps must be visible, and the scale plates must show at the shell edges." "Shell coverage: ... Lower legs and boots".
  - §4: "Shell plates need about 2–3× the thickness of scale plates, plus a visible offset gap."
  - §3.6's mount frame and hazard stripes are void (developer: obsolete).
- No `guidance/deviation-*.md` touches the suit look.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The lower leg tells the three classes apart and builds up from light to heavy.
- Every suit wears a closed, tapered greave with an up-pointing chevron guard on the front: 3 chevrons on the light, 4 on the medium and heavy.
- The heavy adds its first appliqué shell plates: a double-layer plate on standoffs over the shin's front and one over the boot's instep and toe. The chevrons show at its edges.

The plates follow the leg's taper, so they sit on the body rather than standing off at the ankle.
The thruster keep-outs and raise rule that left bare ankles and cracked notches go: since PLAN-armor-3 the boot orbs sit clear of the shin.

## Scope

- In:
  - New `buildShellPlate` (`render/plate_mesh.hpp`): a double-layer plate draped on a grid, with standoffs.
  - `buildSuitMeshes` `k_shin` armour:
    - a closed conic greave (`buildTubeShell`, arc 1) from below the knee to the ankle;
    - the front chevron stack, each chevron seated on the greave at its own height;
    - on suits with `shin_shell`, the shin shell plate.
  - `buildSuitMeshes` `k_foot` armour: on suits with `boot_shell`, the boot shell plate (today the foot's armour is always empty).
  - `ArmorLayout` gains `shin_shell` and `boot_shell` (light false/false, medium false/false, heavy true/true); `armorLayoutExtends` compares them.
  - `armor.hpp` gains the shell constants and extends `armorReach`.
  - Deleted:
    - `KeepOutSphere`, `podKeepOuts`, `buildTubeShell`'s `keep_out` parameter and its keep-out clauses, `k_tube_keep_out_strips`;
    - the internal `touchesKeepOut` and the shin raise loop.
  - Every shin and boot plate vertex stays out of every rest exhaust column and every orb cavity (tested, not carved).
- Out:
  - Thigh, knee and pelvis plates (PLAN-armor-8).
  - The boot shell itself (`footMesh`, PLAN-armor-3).
  - The heavy's other shells (chest PLAN-armor-6, shoulders and upper arms PLAN-armor-7, chin PLAN-armor-9).
  - Glow lips (PLAN-armor-6 changes the chevron lips for every chevron).
  - Hazard stripes and the mount frame (void).

## Current state

- `src/unbound/render/suit_mesh.cpp`:
  - `shinPlates` (l.777) and `shinChevrons` (l.743): up-pointing chevrons in one cylindrical virtual box of half width `radius` (the shin's start radius), raised until no vertex lies in a `podKeepOuts` sphere;
  - the rear tube `buildTubeShell({a + R u, b, rear, R + t, k_tube_arc 0.75, k_tube_facets 8, t, -R}, keep_out)`.
  - Constants: `k_shin_chevron_span 0.8`, `k_shin_chevron_extent_share` (3/2) and `k_shin_chevron_pitch_share` (2/3), `k_tube_arc`, `k_tube_facets`, `k_lap_lift_share 2`.
  - `armorOvershoot(suit, k_shin) = L / 6`.
  - The shin is a conic capsule (`BodyPart::radius` at the knee, `end_radius` at the ankle; medium 62 / 40 mm), but the plates use the knee radius all the way down.
- `src/unbound/render/suit_mesh.hpp`: `TubeShellShape` (with `end_radius`), `buildTubeShell(shell, keep_out)` (keep-out clauses), `KeepOutSphere`, `podKeepOuts`; `buildSuitMeshes`' `k_shin` and `k_foot` clauses.
- `src/unbound/render/plate_mesh.hpp`: `FacetedFace`, `buildFacetedSolid`, `SurfaceChevron`, `buildSurfaceChevron`, `k_chevron_facets`.
- `unbound/modelling/suit/armor.hpp`:
  - `ArmorLayout` (`shin_chevrons` 3 / 4 / 4);
  - `detail::armorLayoutExtends` (from PLAN-armor-1);
  - `armorReach(k_shin) = 4 t`, `armorReach(k_foot) = 0`.
- After PLAN-armor-3:
  - the foot orbs sit at ankle height, more than 80 mm behind or outboard of the shin axis;
  - `animation/thruster_housing.hpp` gives `suitExhaustRays` and `exhaustCarveMm`;
  - the boot is the core foot box grown by `drawnInflation(k_shin, inflation)`.
- The undersuit is the core part (`anatomyHost`), so a plate whose inner face lies at the core radius sits on the body.
- Issues:
  - `docs/issues/low-26-10-01-03-shin-chevron-plate-geometry.md` (b) teardrop at the ankle V, (c) heavy raise leaves a bare ankle, (d) pod notch cracks, (e) shin shell open with a black interior. This plan closes (b)-(e); (a) (lips) stays for PLAN-armor-6.
  - `docs/issues/low-26-10-01-01-plate-contract-and-test-gaps.md` (b): tube arc and facet literals, the untested "no chevrons" fallback. The fallback is deleted here; the literal half stays.
  - `docs/issues/low-26-10-18-13-heavy-silhouette-and-viewer-gaps.md` (a): a lone heavy reads as a large medium. Advanced here; it closes when PLAN-armor-6 and -7 have landed.

## Design

### Notation

For the right shin in its bone frame:
- `a` (knee) and `b` (ankle), `L = |b - a|`, `u = (b - a) / L`;
- `r(x) = R_a + (R_b - R_a) x / L`, the conic radius at along-coordinate `x` from `a` (`R_a = radius`, `R_b = end_radius`);
- `f` the frame's `+z` made orthogonal to `u` (front), `s = cross(u, f)` normalised (across);
- `t = plate_thickness`.

### Greave (every suit)

`buildTubeShell({start a + R_a u, end b, side -f, radius R_a + t, end_radius R_b + t, arc 1, facets k_tube_facets, thickness t, start_point -R_a, k_primary})`.
Closed all round, the knee-pit notch at the back, its inner face on the conic undersuit.
`k_tube_arc` is deleted.

### Front chevron stack (every suit)

`n = shin_chevrons` chevrons over `[top, bottom] = [-L / 6, L]` along `u`: the existing stack rule, keeping the length `l`, the pitch `2l/3`, the drop `-l / 2`, span `k_shin_chevron_span` and the lips.
The one change: chevron `k` is built in its own virtual box of half extents `(ρ_k, S / 2, ρ_k)`, `ρ_k = r(x_k) + t`, with `x_k` the along-coordinate of its mid-height `top + k (2l/3) + 3l/4`, clamped to `[0, L]`.
So each chevron sits on the greave's outer face at its height.
- No raise.
- No keep-out.
- The lowest chevron's lower edge ends at `b`, inside the boot's top (the boot's top lies above the ankle joint on every suit), so guard and boot read as one.

### Shell plate builder (`render/plate_mesh.hpp`, pure)

`buildShellPlate(shape)`, from a `rows x cols` grid of inner-face points `p_ij` with unit outward normals `n_ij`:
- Inner layer: per grid cell, one closed hexahedron.
  - Inner corners: the cell's four points.
  - Outer corners: the same plus `thickness * n`.
  - Each of the six sides is two triangles with their own vertices and flat normals, wound outward (the old draped-chevron rule).
- Outer layer: the grid re-sampled bilinearly at parameters `u, v` in `[inset, 1 - inset]` (same rows and columns), offset by `thickness + layer_gap` along the bilinearly interpolated normals, normalised; hexahedra of `thickness` as above.
- Standoffs: four boxes at the outer layer's four corner parameters `(inset, inset)`, `(inset, 1 - inset)`, `(1 - inset, inset)`, `(1 - inset, 1 - inset)` on the inner grid. Each runs from the inner face `standoff` mm inward along its normal, with square section `2 * standoff_half` (axes: the normal and the grid's row direction made orthogonal to it), tone `standoff_tone`.
- Inner and outer layer in `tone`.

The mesh lies within `standoff` inside and `2 * thickness + layer_gap` outside the inner grid surface.

### Heavy shin shell (`shin_shell`)

Grid of 4 rows x 5 columns:
- row `i` at `x_i = L (k_shin_shell_from + (k_shin_shell_to - k_shin_shell_from) i / 3)`;
- column `j` at angle `φ_j = -k_shin_shell_half_arc + 2 k_shin_shell_half_arc j / 4` from `f` toward `s`;
- `p_ij = a + x_i u + (r(x_i) + 4t + k_shell_gap_mm) (cos φ_j f + sin φ_j s)`, `n_ij` that radial direction.

Shape:
- `thickness = t`, `layer_gap = k_shell_layer_gap_mm`, `inset = k_shell_outer_inset`;
- `standoff = 3t + k_shell_gap_mm` (down to the greave's outer face);
- `standoff_half = k_shell_standoff_half_share * t`;
- `tone k_primary`, `standoff_tone k_undersuit` (the dark bracket metal).

`4t` clears the chevrons: their outer faces lie at most `t` (greave) plus `2t` (lift) plus `t` past the undersuit.

### Heavy boot shell (`boot_shell`, `k_foot` armour)

On the boot box of PLAN-armor-3 (core foot box, half sizes grown by `γ`: centre `C`, half `H`), grid of 4 rows x 5 columns:
- row `i` at foot-profile along `α_i in {0.35, 0.55, 0.75, 0.95}`. The ring there interpolates `k_foot_profile` linearly between its neighbouring rings: half width `A = H.x * width(α)`, half height `B = H.y * depth(α)`, centre `(C.x, sole + B, rear + 2 H.z α)`, as `footMesh` places its rings.
- column `j` at across share `σ_j in {-0.7, -0.35, 0, 0.35, 0.7}`;
- the ellipse point `e = (σ_j A, B sqrt(1 - σ_j^2))` relative to the ring centre in `(x, y)`; normal `n = unit(σ_j / A, sqrt(1 - σ_j^2) / B, 0)` (the ellipse's);
- `p_ij = ring centre + e + k_shell_gap_mm n`.

Shape: `thickness = t`, `layer_gap = k_shell_layer_gap_mm`, `inset = k_shell_outer_inset`, `standoff = k_shell_gap_mm`, `standoff_half` as the shin's, tones as the shin's.

The faceted boot lies inside its ellipses (chords), so the plate clears it by at least the gap.

### Layout, envelope and numbers

- `ArmorLayout`: `shin_shell`, `boot_shell` (bools); `armorLayoutExtends` adds `!lighter.shin_shell || heavier.shin_shell` and the same for `boot_shell`.
- `armor.hpp` constants (engineering):
  - `k_shell_gap_mm = 4` (the visible offset gap of §4);
  - `k_shell_layer_gap_mm = 3` (the double layer reads as two plates).
- `armorReach(k_shin) = 4t + (shin_shell ? 2t + k_shell_gap_mm + k_shell_layer_gap_mm : 0)`. The scale layer no longer applies to the shin: its plates sit on the undersuit, not on the seat offset `S`. `armorReach(k_foot)` stays 0 and the boot's envelope is the drawn foot (below).
  - The heavy's shin shell reaches `6t + 7 = 67 mm` past the core, 7 mm past the full-inflation envelope (60 mm).
  - That is accepted: nothing is cleared against the front of the shin (arm, stow and flame clearances are proven at the torso, arms and pack), and the shell must read proud.
  - The `buildSuitMeshes` envelope clause states this.
- `render` constants (engineering), next to `k_shin_chevron_span` in `suit_mesh.cpp` (internal): `k_shin_shell_from = 0.2`, `k_shin_shell_to = 0.8` (the chevrons show above and below), `k_shin_shell_half_arc = 0.3 pi`.
- `plate_mesh.hpp` (public, the later shell plans reuse them): `k_shell_outer_inset = 0.15`, `k_shell_standoff_half_share = 0.4`.
- Shell layer thickness `t`, so a double shell is `2t + 3 mm` against the chevrons' `t`: within §4's "2–3x".

### Thruster clearance (contract, tested)

With `rays = suitExhaustRays(suit)` and every orb's centre `c` and radius `R`, at rest, every vertex of the `k_shin` and `k_foot` armour (moved into the body frame) satisfies:
- `exhaustCarveMm(rays, v) <= 0` (outside every rest exhaust column);
- `|v - c| >= R + k_pack_orb_gap_mm` for every orb.

On the shipped layouts this holds by the distances (the boot orbs are at least 80 mm behind or outboard of the shin axis; the greave reaches at most `R_b + t` there).
If a test finds a violation, that is a plan defect: stop and report it, do not tune.

### Public API sketch

```cpp
// src/unbound/render/plate_mesh.hpp

/// \brief How far the outer layer of a shell plate is inset from the inner layer's edges, as a
///   share of the grid's parameter range at every edge (engineering).
inline constexpr float k_shell_outer_inset = 0.15f;
/// \brief A standoff's half section as a share of the shell layer thickness (engineering).
inline constexpr float k_shell_standoff_half_share = 0.4f;

/// \brief A double-layer appliqué plate draped on a grid: `inner` holds `rows * cols` points of
///   the inner layer's inner face, row-major (row `i`, column `j` at `i * cols + j`), `normal` the
///   unit outward normal at each.
struct ShellPlateShape {
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    int rows = 0;
    int cols = 0;
    float thickness = 0.0f;
    float layer_gap = 0.0f;
    float inset = k_shell_outer_inset;
    float standoff = 0.0f;
    float standoff_half = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone standoff_tone = MeshTone::k_undersuit;
    bool double_layer = true;  ///< false: the inner layer alone (a single draped plate)
    MeshTone lip_tone = MeshTone::k_primary;  ///< the row-0 edge strip's tone (a chevron's lip)
    float lip_share = 1.0f;  ///< how much of the row-0 edge face, from its inner edge, is the lip
};

/// \brief The two layers and four standoffs of `shape`, each a closed hard-edged piece.
/// \pre `rows >= 2`, `cols >= 2`, `inner.size() == normal.size() == rows * cols`, normals unit;
///   `thickness > 0`, `layer_gap >= 0`, `0 <= inset < 0.5`, `standoff >= 0`, `standoff_half > 0`,
///   `0 < lip_share <= 1`. Returns an empty mesh when a size, `thickness`, `standoff_half` or
///   `lip_share` condition is violated.
/// \detail Inner layer: `(rows - 1)(cols - 1)` hexahedra, cell `(i, j)` with inner corners
///   `p_ij, p_i(j+1), p_(i+1)j, p_(i+1)(j+1)` and outer corners each plus `thickness` times its
///   normal; each side two triangles of their own vertices with flat normals, wound so the
///   normal points away from the cell's corner centroid; 36 vertices per cell, `tone`. Outer
///   layer: the grid re-sampled bilinearly at `u = inset + (1 - 2 inset) i / (rows - 1)`, `v =
///   inset + (1 - 2 inset) j / (cols - 1)` (points and normals, normals renormalised), moved
///   `thickness + layer_gap` along the normal, then hexahedra as the inner layer's; `tone`.
///   Standoffs: four boxes at the inner grid's bilinear points of parameters `(inset, inset)`,
///   `(inset, 1 - inset)`, `(1 - inset, inset)`, `(1 - inset, 1 - inset)` in that order, each
///   from that point to `standoff` along minus its normal, square section of half size
///   `standoff_half` about that line (its sides along the normal-orthogonalised row direction
///   and their cross product), 36 vertices each, `standoff_tone`; none when `standoff == 0`.
///   Order: inner layer cells row by row, outer layer cells row by row, standoffs. With
///   `double_layer == false` there is no outer layer. Lip: in every inner-layer cell of row 0,
///   the side face through the row-0 edge (its inner corners `p_0j`, `p_0(j+1)` and their outer
///   corners) is split along the thickness at `lip_share` from its inner edge. The inner strip
///   has `lip_tone`, the outer strip `tone`. With `lip_share == 1` the whole face is `lip_tone`
///   and it is not split. With `lip_tone == tone` nothing is split. `vertices = 36 (rows - 1)
///   (cols - 1) L + 6 (cols - 1) [split] + 144 [standoff > 0]`, with `L = 2` for a double layer
///   and 1 otherwise. `lip_share` outside `(0, 1]` is a violated precondition (empty mesh). Every
///   vertex lies within
///   `standoff + standoff_half` inside and `2 thickness + layer_gap` (double layer) or
///   `thickness` (single) outside of the inner grid along the normals (on a grid whose normals
///   are those of a smooth surface). Deterministic.
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& shape);

// src/unbound/render/suit_mesh.hpp

// KeepOutSphere, podKeepOuts and k_tube_keep_out_strips are deleted.

/// \brief The shell's facets as separate closed, hard-edged slabs.
/// \pre `facets >= 2` and even; `0 < arc <= 1`; `0 < thickness < min(radius, end_radius')`;
///   `start != end`; `side` unit and orthogonal to the segment; `start_point > -L`. Returns an
///   empty mesh when `facets < 2`, `facets` odd, `radius <= 0`, `thickness <= 0` or `start ==
///   end`. A non-unit or non-orthogonal `side` is unspecified.
/// \detail The existing clauses for conic shells, angles, facets, the start profile, the outer
///   and inner faces and the radius bound, with every keep-out clause removed: `vertices = 24
///   facets`, `triangles = 12 facets`; mirror-symmetric in the plane through the segment and
///   `side`.
[[nodiscard]] EntityMeshData buildTubeShell(TubeShellShape const& shell);

// buildSuitMeshes' \detail, `k_shin` clause, replaced (`R_a`, `R_b`, `L`, `u`, `f`, `s`, `r(x)`
//   as this plan's Notation, `n = A.shin_chevrons`):
//   "armour the greave `buildTubeShell({a + R_a u, b, -f, R_a + t, k_tube_facets, ..., end_radius
//   R_b + t, arc 1, start_point -R_a})` (`24 k_tube_facets` vertices); then `72 K n` chevron
//   vertices: the stack of `n` up-pointing chevrons from `L / 6` above `a` to `b` (length `l = (L +
//   L / 6) / (3/2 + (n - 1) 2/3)`, chevron `k`'s point `k 2l/3` below the stack's top, `l` tall,
//   ends `l / 2` below the point, span `k_shin_chevron_span`, `lift = 2t`, thickness `t`), chevron
//   `k` in a virtual box of half extents `(ρ_k, Sp / 2, ρ_k)`, `ρ_k = r(x_k) + t` with `x_k` its
//   mid-height's along-coordinate clamped to `[0, L]`, `+y` = `-u`, `+z` = `f`; the lips of all but
//   the topmost `k_emissive`; then with `A.shin_shell` the shin shell `buildShellPlate` (grid and
//   shape as this plan's Design); no armour vertex inside any rest exhaust column or orb cavity
//   (`exhaustCarveMm(suitExhaustRays(suit), v) <= 0` and `|v - c| >= R + k_pack_orb_gap_mm`, body
//   frame). Base: the undersuit, then the foot orbs' housings (PLAN-armor-3)."
// `k_foot` clause: "base the boot (PLAN-armor-3). Armour empty unless `A.boot_shell`, then the boot
//   shell `buildShellPlate` (grid and shape as Design); every base and armour vertex inside the drawn
//   foot part of `suitBody(suit)` (`bodyPartOutsideMm <= k_suit_mesh_envelope_tolerance_mm`); the
//   clearance clause of `k_shin` holds."
// The "armour empty exactly when" list: `k_foot` only without `A.boot_shell`.
// The envelope clause: `k_shin`'s measured exceedance is re-measured (conic seats should remove
//   most of it); the heavy's shin shell's designed overshoot past the full-inflation envelope is
//   stated.

// unbound/modelling/suit/armor.hpp

///   `shin_shell`: the double-layer shell plate on the shin's front; `boot_shell`: the shell
///   plate on the boot's instep and toe.
//    ArmorLayout gains `bool shin_shell; bool boot_shell;` light false/false, medium false/false,
//    heavy true/true.

/// \brief The visible gap (mm) between a shell plate and the armour under it (engineering).
inline constexpr MilliMeterI32 k_shell_gap = 4 * mm;
/// \brief The gap (mm) between a shell plate's two layers (engineering).
inline constexpr MilliMeterI32 k_shell_layer_gap = 3 * mm;

// armorReach: "`4 * plate_thickness` for `k_shin`, plus `2 * plate_thickness + k_shell_gap +
//   k_shell_layer_gap` when `shin_shell`; ..." (the rest unchanged).
// armorLayoutExtends: "... and has every shell plate (`shin_shell`, `boot_shell`) `lighter` has."
```

## Acceptance criteria

1. Every suit's shin has a closed greave whose inner face follows the conic shin; a back view shows no open shell edge and no black interior.
2. Front chevrons: 3 (light), 4 (medium, heavy). Each sits on the greave at its own height; the lowest ends at the ankle inside the boot top.
3. The heavy alone has the shin shell and the boot shell: two layers each, four dark standoffs each, the chevrons visible above and below the shin shell.
4. For every suit, no `k_shin` or `k_foot` armour vertex lies inside a rest exhaust column or an orb cavity (the Design's clearance clause).
5. `KeepOutSphere`, `podKeepOuts`, `k_tube_keep_out_strips` and every keep-out clause are gone; `buildTubeShell` takes one argument.
6. `armorLayoutExtends(light, medium)` and `(medium, heavy)` hold with the new fields (static_asserted).
7. Every `k_foot` vertex (base and armour) lies inside the drawn foot.
8. Kernel hash unchanged; all gates green.
9. Issue 26-10-01-03 items (b)-(e) are fixed (the coder deletes the items, not the file, since (a) stays, and reports it).

## Test contract

`buildShellPlate`:
- the vertex count formula with and without standoffs, single and double layer, with and without a split lip;
- the lip strip: exactly the row-0 edge faces' inner `lip_share` carry `lip_tone`;
- violated preconditions (rows 1, a size mismatch, thickness 0, standoff_half 0) give an empty mesh;
- every piece is closed (each geometric edge has two faces) with positive volume;
- on a flat grid (normals equal) the inner layer's inner faces lie on the grid plane, the outer layer's outer faces at `2 thickness + layer_gap`, and the outer layer lies within the inset rectangle;
- standoffs end `standoff` inside;
- the tones;
- determinism.

`buildTubeShell` (no keep-out):
- the existing contract tests minus every keep-out case;
- the conic outer-vertex radius relation at both ends.

`buildSuitMeshes`:
- criteria 1-4 and 7 by relation:
  - greave vertices' distance from the shin axis lies between the conic `r(x)` and `r(x) + t` bounds (the existing radius-bound clause of `buildTubeShell`);
  - chevron counts per suit equal `shin_chevrons`;
  - each chevron's inner lower edge clears its box's ellipse;
  - shell pieces present exactly when the layout flag is set;
- the clearance clause over `suitExhaustRays` and every orb, for every suit;
- left = mirrored right;
- determinism;
- the vertex cap;
- envelope clause with the new `armorReach`.
- Delete the keep-out, raise-rule and `podKeepOuts` tests and the "no chevrons" fallback test.

`armorLayoutExtends`: the two new flags, one false case each.

`armorReach`: the shin's shell term on a layout with and without `shin_shell`.

Smoke: `tests/render_sim/suit_mesh_step_world_test.cc` keeps its posed envelope with the new `armorReach` (the heavy shell's designed overshoot is inside the new reach); `scene_viewer_smoke_test` mesh shots pass.

Do not test: the shell's grid shares or arc, the exact gap values, the look.

## Playtest steps

P-REN-25 (new, shins). Script `tools/scene_viewer/scenes/armor_shins_a_views.sh` in the existing style, each suit `--suit-model mesh --weapons melee,none,none,none,none,none --camera free --camera-frame body --at 100 --size 1280x720` with views (`right,forward,up`, mm):
- "front" `--camera-at 200,1500,500 --look-at 100,0,400`;
- "side" `--camera-at 1500,0,500 --look-at 100,0,400`;
- "back_three_quarter" `--camera-at 1100,-1100,600 --look-at 100,0,400`.
Plus the existing lineup `deep_plates_b_lineup.sh` at 5 m and 50 m.
- Correct:
  - the lower legs read light < medium < heavy;
  - the guards hug the leg down to the boot, with no bare ankle and no open shell back;
  - the heavy's shin and boot carry visibly separate, thicker, two-layer plates on dark posts, with chevrons peeking out above and below;
  - at 50 m the heavy's lower legs read bulkier.
- Wrong: plates standing off the ankle; a gap between greave and boot; the shell touching the chevrons (no visible gap); any plate in a flame at the boot orbs.
- Over-corrected: the heavy's shell hiding all chevrons; shells so thick the heavy reads as wearing stilts.

## Sequencing

1. `plate_mesh`: `buildShellPlate` and its constants. Builds alone, unused. One commit.
2. `armor.hpp`: the two flags, the two constants, `armorReach`, `armorLayoutExtends`, the static_asserts. `armor_test` updated. One commit (no render change yet; `armorReach` grows only for the heavy shin, which the envelope tests accept).
3. `suit_mesh`:
   - `buildTubeShell` without keep-outs;
   - `KeepOutSphere`, `podKeepOuts` and the raise rule deleted;
   - the greave, the conic chevron seats, the heavy shells;
   - the Doxygen and the suit_mesh tests;
   - the scene script.
   One commit; the visible change.
4. Tester pass.

It runs after PLAN-armor-3-feet. It is independent of PLAN-armor-5-pack (disjoint builders), but both edit `suit_mesh.cpp` and `armor.hpp`: run them one after the other.

Hand-over notes for the orchestrator: issue 26-10-01-03 keeps only (a); 26-10-01-01 (b) keeps only the literal half; P-REN-25 is new; P-REN-05's shin sub-step is replaced by P-REN-25.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (design doc §4 for the shell thickness and gap; engineering for grids and shares; the developer for the heavy-only shells).
- [x] No new dependency edge violates MAP.md; no include cycle (`suit_mesh` already reads `animation` and `plate_mesh`).
- [x] Simulation invariants in GUIDELINES.md hold (render and modelling data only; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
