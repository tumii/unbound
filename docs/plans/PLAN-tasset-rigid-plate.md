# PLAN-tasset-rigid-plate: each hip tasset chevron is one rigid plate

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md ("armor texture on medium side is distorted"), ISSUE 26-11-16-08
Concept sources: none (drawn armour only; `guidance/` has no row for plate shapes, no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The DEEP medium and heavy show a patch of light and dark triangles inside each hip tasset: the plate is draped point by point over the notch between pelvis, hip ball and thigh, so neighbouring facets differ by up to 93 degrees (medium) and 118 degrees (heavy).
Each tasset chevron becomes one rigid plate, straight down its height and one circular arc front to back, that rests on the body and laps the plate above, so it shades as one plate.
The developer accepted (runway decision 19) that such a plate stands off the pelvis side and that the heavy's reaches slightly into the waist jets' exhaust column.

## Scope

- In: the inner face of every hip tasset chevron is a rigid surface resting on the cast set; the second chevron laps outside the first.
- In: a pure leaf `render/rigid_plate` with the resting-line fit.
- In: the `buildSuitMeshes` contract for the tasset (shape, envelope, exhaust clause) restated; ISSUE 26-11-16-08 closed.
- Out: the pelvis cascade, thigh chevrons and every other plate (unchanged, byte for byte).
- Out: `armorReach` (`unbound/modelling/suit/armor.hpp`) stays as it is; the tasset gets its own bound in `suit_mesh.hpp`.
- Out: the number of chevrons, their heights, depths, grid, vertex count and vertex order.
- Out: a pelvis or hip rework, moving the waist pods, shortening the heavy's tasset.

## Current state

- `src/unbound/render/suit_mesh.cpp`: `hipTasset(frame, pelvis, layout)` builds `m = layout.hip_tasset_chevrons` chevrons (2 on the medium and heavy, 0 on the light: `unbound/modelling/suit/armor.hpp`), each through `seatedChevron(seat_at, l, t, k_plate_seat_gap, k > 0, true, k_tasset_row_gap_mm)`. `seat_at(j, drop, offset)` casts along `-x` from `box.center + (k_cast_distance_mm, y, z)` onto the core pelvis, the drawn hip ball, the core thigh and the seat join (`CastFrame{.seat_of = suit, .hip_join = true}`) and moves the hit `offset` along the hit's normal. `seatedChevron` passes the points and the hit normals to `seatedPlate` -> `buildShellPlate` (`plate_mesh.hpp`), which extrudes `thickness` along each point's normal.
- `pelvisArmour` appends the cascade, the right tasset, then `mirroredInX(right)`. Called only for `ArmourStyle::k_scale_plates` (DEEP).
- The grid: rows at drop 0, the lip band, then steps of at most 20 mm (11 rows medium, 12 heavy), `2 k_chevron_facets + 1 = 9` columns.
- Contract: `src/unbound/render/suit_mesh.hpp`, `buildSuitMeshes`, the `k_pelvis` clause (tasset from "Then with `m = A.hip_tasset_chevrons > 0`"), the envelope clause (`armorReach(A, k_pelvis)` against the union of pelvis, hip balls, thighs and seat join; posed figures 63.3 and 49.6 mm "measured, not promised"), the torso clearance clause (`exhaustCarveMm(suitExhaustRays(suit), v) <= 0`).
- `armorReach` is read by `suit_mesh` only (grep over `src`, `unbound`, `tools`).
- `docs/issues/low-26-11-16-08-hip-tasset-facet-wedges.md`; its link is the `\todo` above `buildSuitMeshes` in `suit_mesh.hpp`.
- `docs/PLAYTEST.md` P-REN-27 carries "Accepted for now: the tasset's top crinkles into small bright facets"; P-REN step at line 742 names the issue as known.

## Design

One module (`src/unbound/render`), three source files and one BUILD file.

**New leaf `src/unbound/render/rigid_plate.hpp/.cpp`** (target `:rigid_plate`, no deps beyond the standard library, `visibility = ["//visibility:public"]` as `:seat_form`): the fit. `:suit_mesh` gains the dep.

**`hipTasset`** (in `suit_mesh.cpp`) no longer calls `seatedChevron`. Per chevron `k` (top first), with the same rows, columns, heights `y_ij` and depths `z_ij` as today (the row drops of `seatedChevron`: 0, `band`, then the fewest equal steps of at most `k_tasset_row_gap_mm`):

1. `s_ij` = the `x` of `seat(frame, origin_ij, (-1, 0, 0), 0.0)` (offset 0). A missed cast makes the whole tasset mesh empty, as today.
2. `arc(d) = R - sqrt(max(R^2 - d^2, 0))`, `R = k_tasset_arc_radius_mm`.
3. Floor `f_ij = s_ij + g_s`. For `k > 0`, at every grid point whose height is at or above the previous chevron's lower-edge height in the same column (`y_ij >= y_prev(last row, j) - 1e-6`): `f_ij = max(f_ij, x_prev(y_ij, z_ij) + t + k_tasset_lap_gap_mm)`, `x_prev` the previous chevron's inner surface (step 5) evaluated at this point.
4. `(a, b) = restingLine(h, v)` with `h_ij = y_ij - y_k` (`y_k` the height of the centre column's row 0) and `v_ij = f_ij + arc(z_ij - c.z)`.
5. Inner surface `x(y, z) = a + b (y - y_k) - arc(z - c.z)`; grid point `(x(y_ij, z_ij), y_ij, z_ij)`.
6. Normal of a grid point: the unit normal of the grid there, `cross(P(i, j+1) - P(i, j-1), P(i+1, j) - P(i-1, j))` with the missing neighbour replaced by the point itself at an edge, flipped to `x > 0`.
7. The plate is `seatedPlate(points, rows, 9, t, lit ? k_emissive : k_primary, lit ? t - chevronLipRise(t) : nullopt)`, `lit = k > 0`, as `seatedChevron` builds it. No lap lift is added: the lap comes from step 3.

This is the function probe mode 6 ran (`generated/probe/tasset-rigid-1/`, BASE `27b9caa`; `tasset-rigid-2/`, BASE `24d5c62`; the tasset code and `seat_form` are unchanged on `main` since). Results with two chevrons:

| | medium, upper / lower | heavy, upper / lower |
|---|---|---|
| worst bend between neighbouring facets, plate interior (was 93.2 / 26.4 and 117.9 / 28.6 degrees) | 5.1 / 4.8 | 6.6 / 6.2 |
| facets twisted more than 10 degrees (was 46 / 18 and 63 / 32) | 0 / 0 | 0 / 0 |
| largest stand-off from the cast surface, mm | 60.4 / 72.8 | 64.9 / 75.9 |
| mean stand-off, mm | 18.4 / 35.7 | 23.8 / 28.5 |
| slope `b` | -0.221 | -0.102 |

Past `armorReach` of the pelvis union: 45.3 mm (medium), 29.7 mm (heavy). Inside a firable column: 0 (medium), 6.01 mm (heavy, 380 vertices). Stow gap and orb cavities: clear at rest on both. Three and four chevrons, other radii (flat, 300, 130 mm) and a narrower rear half were measured and are worse on stand-off or exhaust; they are not built.

Numbers (all engineering, from the probe):

| Constant | Value | Lives in |
|---|---|---|
| `k_tasset_arc_radius_mm` | 200.0 | `suit_mesh.cpp` (private) |
| `k_tasset_lap_gap_mm` | 1.0 | `suit_mesh.cpp` (private) |
| `k_tasset_overhang_mm` | 50.0f (measured 45.3) | `suit_mesh.hpp` (public, next to `k_suit_mesh_envelope_tolerance_mm`) |
| `k_tasset_column_overlap_mm` | 8.0 (measured 6.01) | `suit_mesh.hpp` (public) |

No thread, config, key, wire or map change.

### Public API sketch

`src/unbound/render/rigid_plate.hpp`:

```cpp
namespace unbound::render {

/// \brief A line `value = a + b * height`.
struct RestingLine {
    double a = 0.0;
    double b = 0.0;
};

/// \brief The line resting on the points `(heights[i], values[i])` from above with the least
///   total gap: `a + b heights[i] >= values[i] - 1e-6` for every `i`, and the sum of `a + b
///   heights[i] - values[i]` is the smallest among the candidates.
/// \pre `heights.size() == values.size()`, not empty; every entry finite.
/// \detail Candidates: the level line through the largest value (`b = 0`), and every line through
///   two of the points whose heights differ by at least 1 (the unit of `heights`) that lies on
///   or above every point (within 1e-6). A two-point candidate replaces the best so far only when
///   its total gap is strictly smaller; pairs are visited in index order (`p < q`, `p` outer), so
///   ties keep the first found and the level line wins a tie against every pair. Consequences:
///   one point, or all heights within 1 of each other, gives the level line; points on one line
///   (heights at least 1 apart at two of them) give that line with total gap 0 (to rounding);
///   the result touches at least one point (gap at most 1e-6); adding a constant to every value
///   adds it to `a` and keeps `b`. Pure, deterministic.
[[nodiscard]] RestingLine restingLine(std::span<double const> heights,
                                      std::span<double const> values);

}  // namespace unbound::render
```

`src/unbound/render/suit_mesh.hpp`, new constants:

```cpp
/// \brief How far (mm) a hip tasset vertex may lie past `armorReach(A, k_pelvis)` of the pelvis
///   union at rest: the rigid tasset stands off the pelvis side above the hip.
inline constexpr float k_tasset_overhang_mm = 50.0f;

/// \brief How deep (mm) a hip tasset vertex may lie inside a firable rest exhaust column: an
///   accepted overlap (the heavy's tassets beside its waist orbs).
inline constexpr double k_tasset_column_overlap_mm = 8.0;
```

`buildSuitMeshes` Doxygen, the three clauses that change (everything else stays word for word):

- Envelope clause, the `k_pelvis` part becomes: "for `k_pelvis` the union of the core pelvis with both sides' hip balls `B` (below) and core thighs and the seat form filled out toward the hip balls (`seatJoinOutsideMm`), at rest only, the hip tassets' vertices within `armorReach(A, k_pelvis) + k_tasset_overhang_mm + k_suit_mesh_envelope_tolerance_mm` of it; posed, the thigh swings under the tasset, which rides the pelvis bone, and nothing bounds the pelvis armour against the posed parts".
- Torso clearance clause: after "`exhaustCarveMm(suitExhaustRays(suit), v) <= 0`" add "except a hip tasset vertex, which lies at most `k_tasset_column_overlap_mm` inside one (the heavy's waist orbs fire down beside the tassets)". Stow and orb parts unchanged.
- `k_pelvis` clause, from "Then with `m = A.hip_tasset_chevrons > 0`" to the clause's end, becomes:

```
///     Then with `m = A.hip_tasset_chevrons > 0` the right tasset followed by the left (the right
///     mirrored in `x`, the same vertex order): `m` down-pointing rigid chevrons over the heights
///     `[y_0, y_1] = [c.y + hy - t, c.y - hy - 60]` (60 mm below the crotch, the pelvis' bottom
///     face, so it laps the thigh's top), `l = (y_0 - y_1) / (3/2 + (m - 1) 2/3)`, chevron `k` (0
///     at the top) with its ends at `y_0 - k 2l/3` and its point `l / 2` below them, `h = l`;
///     column `j` at depth `z_j = c.z + 0.7 hz(y) (j - K) / K` (`hz(y)` the pelvis' half depth at
///     the row's height `y` clamped to `[c.y - hy, c.y + hy]`, linear from `half_extents.forward`
///     at the top face to `taper_bottom_half_forward` at the bottom face, or the top's when 0),
///     row 0 at `y = y_0 - k 2l/3 - (l / 2)(1 - |j - K| / K)`, row 1 `b` below it, then rows in
///     the fewest equal steps of at most 20 mm down to the lower edge `l` below row 0, `36 * (R -
///     1) * 2K` vertices for `R` rows. Every inner-face grid point of chevron `k` lies on one
///     surface `x(y, z) = a_k + b_k (y - y_k) - arc(z - c.z)`, `arc(d) = 200 - sqrt(200^2 - d^2)`
///     (mm), `y_k` the height of its centre column's row 0: straight down its height, one
///     circular arc of radius 200 mm front to back, so one evenly shaded plate. `(a_k, b_k)` is
///     `restingLine` (render/rigid_plate.hpp) over the grid points, heights `y - y_k`, values
///     `f + arc(z - c.z)`, with the floor `f = s + g_s`, `s` the `x` of the cast along `-x` from
///     `(c.x + 1000, y, z)` onto `{P_v, B, T}` and the seat form filled out toward the hip balls
///     (the solid of `seatJoinOutsideMm`; `B` the drawn right hip ball, the core `k_hip_joint`
///     part with radius `⌊min(r, r_thigh)⌋` mm as the base sphere draws it, `T` the core right
///     `k_thigh`); for `k > 0` the floor of a grid point at or above chevron `k - 1`'s lower
///     edge in its column is at least `x_{k-1}(y, z) + t + 1`. So at every grid point the inner
///     face lies at least `g_s` outside the cast set along `x` (to 1e-3 mm) and touches that
///     floor at one grid point at least; chevron `k > 0` lies outside chevron `k - 1` where
///     they lap. Each grid point's normal is the grid's own (central differences, one-sided at
///     the edges, pointing outward), the outer face `t` along it; no lap lift. Lit for `k > 0`
///     (the taper and lip of every lit chevron). The plate stands off the pelvis side above the
///     hip (measured, not promised: up to 72.8 mm on the medium and 75.9 mm on the heavy at a
///     grid point); between grid points the cast set may bulge toward the inner face (not
///     bounded by the construction);
```

### Blast radius

- `src/unbound/render/suit_mesh.hpp` (`//src/unbound/render:suit_mesh`): 37 dependents. Two constants and Doxygen text; no signature changes.
- `src/unbound/render/rigid_plate.hpp`: new leaf, one dependent (`:suit_mesh`).
- Size: 5 files (`rigid_plate.hpp`, `rigid_plate.cpp`, `BUILD`, `suit_mesh.cpp`, `suit_mesh.hpp`) plus the issue file and `docs/MAP.md`'s leaf list; one module; about 40 coder turns.

### Derived data

- No hold table, layout, baked map, kernel hash or snapshot version: the tasset is drawn armour, read by nothing but the renderer and `tools/mesh_stats` (counts unchanged).
- Tests whose contract changes (the tester's): in `src/unbound/render/suit_mesh_test.cc` `EveryVertexLiesWithinTheArmourReachOfItsPartsPrimitive` (medium 45.3, heavy 29.7 mm past today's bound; new bound margin 4.7 mm), `EachPelvisAndThighPlatesInnerFaceSitsAtItsDocumentedOffset` (tasset part), `TheTassetChevronsLapByAThirdOfTheirHeightTwoPlatesOut`, `NoPelvisOrThighArmourVertexMeetsAnExhaustAStowOrAnOrb` (heavy 6.01 mm; new bound margin 2.0 mm). The other 498 tests of the target pass on the probe build.
- `docs/PLAYTEST.md` P-REN-27's "Accepted for now" sentence and the "Known, not this step" line under the mail step fall away (orchestrator).

## Acceptance criteria

- `src/unbound/render/rigid_plate.hpp/.cpp` exist with `restingLine` as sketched; `:rigid_plate` has no first-party deps.
- For the medium and the heavy, each of the four tasset chevrons (two per side): all inner-face grid points lie on one surface `a + b (y - y_k) - arc(z - c.z)` to 0.01 mm.
- For the medium and the heavy: no inner-face grid point of a tasset lies less than `g_s` outside the cast set along `x` (1e-3 mm).
- For the medium and the heavy: the pelvis armour's vertex count, the order cascade, right tasset, left tasset, the mirror rule and the lit vertices are as before.
- The light's pelvis armour stays empty.
- Tasset vertices lie within `armorReach + k_tasset_overhang_mm + k_suit_mesh_envelope_tolerance_mm` of the pelvis union at rest and at most `k_tasset_column_overlap_mm` inside a firable column, on the medium and the heavy; every other pelvis and thigh armour vertex keeps today's bounds.
- The cascade's and the thigh chevrons' vertices are unchanged (same positions as on the parent commit).
- `docs/issues/low-26-11-16-08-hip-tasset-facet-wedges.md` and its `\todo` line in `suit_mesh.hpp` are gone.
- `tools/scene_viewer/scenes/deep_plates_h_mail_hip_shoulder.sh`: `medium_hip_side` and `heavy_hip_side` show each tasset chevron as one evenly shaded plate with an unbroken lip; before and after shots are in the hand-off directory.

## Test contract

`restingLine`:
- One point: level line through it. All heights equal (or within 1): level line through the largest value.
- Points on a line with slope: that line, total gap 0 (1e-9 relative).
- A convex-up set (values of a parabola opening downward): the line lies on or above every point and touches at least one.
- A set with one point far above the others: the line passes through it.
- Shift invariance: adding a constant to all values adds it to `a`, `b` unchanged.
- Feasibility on random finite sets (fixed seed): `a + b h_i >= v_i - 1e-6` for all `i`; the total gap is not larger than the level line's.
- Precondition violations (empty, sizes differ, non-finite) are undefined: not tested.

`buildSuitMeshes` (medium and heavy, `k_scale_plates`; the light for emptiness):
- The surface relation: fit `(a, b)` from two inner grid points of a chevron with heights well apart, check every other grid point of that chevron against `a + b (y - y_k) - arc(z - c.z)`.
- Resting: per grid point, inner `x` against the `-x` cast of the documented cast set plus `g_s`; at least one grid point of each chevron within 0.01 mm of its floor (for `k > 0` the floor includes the lap term).
- Lap: at every grid point of chevron 1 at or above chevron 0's lower edge in that column, its inner `x` is at least chevron 0's surface there plus `t + 1` (1e-3).
- Envelope and exhaust bounds with the two new constants, tasset vertices told apart by the documented vertex order and counts.
- Mirror rule, vertex counts, lit vertices: as documented, unchanged.
- Smoke: `buildSuitMeshes` for every suit and style still returns non-empty meshes with unit normals and positive volume (the existing whole-mesh checks).
- Not to be tested: the measured stand-off, the slopes, the fold angles, `k_tasset_arc_radius_mm` beyond its appearance in the documented formula, the fit's internals (which pair it picked).

## Playtest steps

- P-REN-95 Tasset plates (DEEP medium and heavy, `tools/scene_viewer/scenes/deep_plates_h_mail_hip_shoulder.sh`, then in game from the side and from behind, standing, running, jetting): each hip carries two plates, each evenly shaded with a whole lit lip on the lower one; the lower plate lies outside the upper. Correct: a skirt plate standing a few centimetres off the waist above the hip. Wrong: light and dark triangles inside a plate; the lower plate cutting through the upper; a tasset inside a stowed gun. Over: the tasset standing so far out that the forearm or a held gun passes through it in the idle or aiming pose, or the heavy's waist flame visibly burning through the plate (a brush at the rear edge is accepted).

## Sequencing

1. `rigid_plate.hpp/.cpp` and the `:rigid_plate` target in `src/unbound/render/BUILD` (builds on its own). Add the leaf to `docs/MAP.md`'s `render` leaf list.
2. The two constants and the restated clauses in `suit_mesh.hpp`; `:suit_mesh` dep on `:rigid_plate`; `hipTasset` rewritten as in Design; its Doxygen in `suit_mesh.cpp` restated; `k_tasset_row_gap_mm` stays. The tasset was the only caller of `seatedChevron`'s `max_row_gap`: remove that parameter and its Doxygen sentence (the row drops are computed in `hipTasset`).
3. Delete the issue file and its `\todo` line. Run the hip scene script before (parent commit) and after for the hand-off.

Shares `suit_mesh.cpp` with any other suit-mesh plan: not in parallel with one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (drawn mesh only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: the tasset against the arms, held guns and the tube switch's guns in any pose (rest only was measured: stows and orbs clear); the look (the prober cannot render).
