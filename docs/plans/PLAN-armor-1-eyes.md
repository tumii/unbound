# PLAN-armor-1-eyes: insect optics in two falling lines, 3 / 4 / 5 per side

Status: ready
Pair: low (constexpr modelling layout and its tests; presentation only, no sim, wire or threading change; every number and order is written down)
Backlog source: docs/backlog/consolidate-armor-chapter.md, §3 P-REN-04 and the developer's goal list for the armour chapter: "the insectile eyes (falling lines with 3/4/5 eyes, 5th is forming downwards triangle with lower two of each line) got lost somewhere in the plans, re-add them". Settled in planning, with the developer's words on the heavy's fifth optic: "5th is to the right and above the 4th, but to the left and below the 3rd, forming a flat triangle (distance 4-5, 3-5 same)".
Concept sources:
- `guidance/unbound - armors - public summary.csv` row `,differences,"silhouette of light/medium/heavy armor is distinct, notable difference in size. ..."`: the optic count grows with the class.
- `docs/art/deep-core-armor-design-language.md` §3.4: "A cluster of about 6–8 small round yellow optics that reads as compound or spider eyes." The heavy's 10 is the developer's extension of that range.
- No `guidance/deviation-*.md` touches the helmet.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Replace the level row of 6 / 8 / 8 helmet optics with the Deep's insect cluster.
Each side has a line that falls from the outer top toward the centre, so the two lines form a V.
The light has 3 optics per side and the medium 4; the heavy has the medium's 4 plus a fifth, set below its line's lower two.
That gives 6 / 8 / 10 optics.
The cluster is the helmet's recognition feature (design doc §3.4), and the count tells the classes apart up close.

## Scope

- In:
  - `buildEyeOrbs` (modelling) lays the new cluster; `ArmorLayout::helmet_optics` (an even total) becomes `eyes_per_side` (3 / 4 / 5).
  - `k_eye_orb_max` grows from 8 to 10; `k_eye_spread_percent` is deleted.
  - The spacing static_asserts check every pair, not only neighbours.
  - New `detail::armorLayoutExtends` predicate in `armor.hpp`: a heavier suit's layout extends a lighter one's. The series' later plans add their fields to it. It replaces the static_assert that the heavy's layout equals the medium's except `plate_thickness`.
  - Both seats (mid model `eyes`, mesh model `optics`) use the new layout.
- Out:
  - Optic radius, glow and colour (`k_eye_orb_radius`, `eyeOrbColor`, `k_glow_suit_optics`) do not change.
  - Helmet shape, the chin guard and the heavy's chin plates: the chin plates are PLAN-armor-9-heavy-head.
  - `eyeRestPoint`, `eye_up` and every sim-visible eye: the sim eye stays where it is, so the kernel hash must not change.

## Current state

- `unbound/modelling/suit/body.hpp`:
  - `EyeOrb`, `k_eye_orb_max = 8`, `k_eye_orb_radius = 10 mm`, `k_eye_spread_percent = 70`, `k_eye_forward_percent`, `eyeRestPoint`, `EyeOrbs`.
  - `buildEyeOrbs(p, count, seat_inflation)` (l.568-599) lays `count` optics in one row at `up == eye_up` across 70 % of the seat ellipsoid's right semi-axis, left to right. The left half is laid out and the right half mirrored (`orbs[count - 1 - i]`).
- `unbound/modelling/suit/armor.hpp`: `ArmorLayout::helmet_optics` (6 / 8 / 8). `detail::armorLayoutValid` requires it even and in [6, 8]. Static_asserts:
  - medium optics > light optics;
  - `withPlateThickness(heavy, medium.plate_thickness) == medium` (the heavy equals the medium but for plate thickness).
- `unbound/modelling/suit/suit_geometry.hpp`:
  - `SuitGeometry::eyes = buildEyeOrbs(p, helmet_optics, p.inflation)` (the mid model's drawn helmet) and `optics = buildEyeOrbs(p, helmet_optics, p.inflation - plate_thickness)` (the mesh helmet shell), l.361-365.
  - `suitEyeOrbs`, `suitHelmetOptics` (l.866-890).
  - `detail::opticsSpaced` (neighbours at least `2 * k_eye_orb_radius` apart and `right` strictly increasing), static_asserted for both seats of every suit (l.913-924).
- `src/unbound/animation/body_pose.hpp`: `EyeOrbPoses` holds `k_eye_orb_max` entries; `eyeOrbPosesOn` places them through the head bone. `render/entity_effects.hpp` l.779 draws `placed.count` spheres. Neither depends on the count or the order. `addSuitBody`'s Doxygen (`entity_effects.hpp` l.781) names "`armorLayout(suit).helmet_optics` optics"; it becomes "`2 * armorLayout(suit).eyes_per_side` optics".
- Tests pinning the old row:
  - `unbound/modelling/suit/body_test.cc` l.687-1010 (`BuildEyeOrbsTest`, `SuitEyeOrbsTest`, `SuitHelmetOpticsTest`);
  - `unbound/modelling/suit/armor_test.cc` l.50-97 (the `helmet_optics` clauses);
  - `unbound/modelling/suit/anatomy_test.cc` l.255 (seated on the helmet shell);
  - `src/unbound/app/body_pose_test.cc` l.626-670;
  - `tests/render_sim/mannequin_step_world_test.cc` (one reference).
- STATUS.md: the 3D section's mesh-mode bullet ("helmet ... optics"). PLAYTEST P-REN-04 (joints and eyes).

## Design

All in `unbound/modelling/suit/` (constexpr, integer mm); no new file, no new dependency edge.

Layout in the helmet's front view (`right`, `up`), left side (`right < 0`) stated; the right side is its mirror. With `n = eyes_per_side`, `m = min(n, 4)` (optics on the line), `s = k_eye_line_step`:
- The line's lowest (inner) optic `q` sits at `right = -k_eye_inner_right` and `up = u_0 = p.eye_up - ((m - 1) * s) / 2 + k_eye_cluster_lift` (the line centred on the eye height).
- Line optic `j` (`j = 0 .. m - 1`, 0 at the top) sits at `right = -(k_eye_inner_right + (m - 1 - j) s)` and `up = u_0 + (m - 1 - j) s`. Each step up the line goes `s` outward and `s` up (45 degrees), so the line falls from the outer top to the inner bottom.
- With `n == 5`, the fifth (corner) optic sits at `right = -(k_eye_inner_right + k_eye_corner_out)`, `up = u_0 + k_eye_corner_up`.
  - With `k_eye_corner_out + k_eye_corner_up == s` and `0 < k_eye_corner_up < k_eye_corner_out < s`, it lies outward of and above the inner optic, inward of and below the one above it, at equal distance from both: a flat triangle pointing down.
- Seat: every optic `(r, u)` sits on the seat ellipsoid (semi-axes `A = helmet_half.right + seat_inflation`, `B = helmet_half.forward + seat_inflation`, `C = helmet_half.up + seat_inflation`, centre `(0, helmet_forward, h)` with `h = bodyLandmarks(p).head_center.up`), half a radius in: `forward = helmet_forward + B * isqrt(A^2 C^2 - r^2 C^2 - (u - h)^2 A^2) / (A C) - k_eye_orb_radius / 2` (integer, `isqrt` = `detail::isqrtFloor`).
- Order: indices `0 .. n - 1` are the left side: the line top to bottom, then the corner optic. Indices `n .. 2n - 1` mirror them: `orbs[2n - 1 - i] = mirroredAcrossRight(orbs[i])`.

Numbers (all engineering choices; sources in brackets):
- `k_eye_line_step = 23 mm`: neighbours on a line are `23 sqrt(2) = 32.5 mm` apart, above the `2 * k_eye_orb_radius = 20 mm` minimum.
- `k_eye_inner_right = 16 mm`: the two inner optics are 32 mm apart, one line step.
- `k_eye_corner_out = 21 mm`, `k_eye_corner_up = 2 mm`: they sum to the step (the developer's relations), and each distance is `sqrt(21^2 + 2^2) = 21.1 mm >= 20 mm`.
- `k_eye_cluster_lift = 0 mm`: see Sequencing step 1 for the one rule that may change it.
- `eyes_per_side`: light 3, medium 4, heavy 5 (developer).
- `k_eye_orb_max = 10` (2 x 5).

Extents (checked by hand): the outer top optic sits at `right` 62 mm (light) or 85 mm (medium, heavy), against mesh-seat right semi-axes of about 92 / 111 / 133 mm. The cluster spans 46 / 69 / 69 mm in height, centred on `eye_up`.

Seat check: the static_asserts and tests below must hold for both seats. If the helmet-shell seating band (`suitHelmetOptics`' clause) fails for any optic, raise `k_eye_cluster_lift` in 5 mm steps to the smallest value for which every clause holds. Record the value in its Doxygen as "the smallest multiple of 5 mm that seats every optic on the shell". Do not change any other number.

`detail::armorLayoutExtends(lighter, heavier)`: true iff
- `heavier.plate_thickness >= lighter.plate_thickness`;
- `!lighter.scale_mail || heavier.scale_mail`;
- each of `chest_chevrons`, `abdomen_chevrons`, `shoulder_chevrons`, `shin_chevrons` and `eyes_per_side` of `heavier` is at least `lighter`'s.

`strap_band_rows` and the span and overlap percentages are not compared.

### Public API sketch

```cpp
// unbound/modelling/suit/body.hpp

/// \brief The most helmet optics a suit has: 2 x the largest `ArmorLayout::eyes_per_side`.
inline constexpr std::size_t k_eye_orb_max = 10;

/// \brief One step along an optic line (mm), the same outward and up: a line falls at 45 degrees
///   from its outer top optic to its inner bottom one, neighbours `k_eye_line_step * sqrt(2)` apart.
inline constexpr MilliMeterI32 k_eye_line_step = 23 * mm;

/// \brief How far (mm) each line's inner bottom optic lies from the mirror plane.
inline constexpr MilliMeterI32 k_eye_inner_right = 16 * mm;

/// \brief Where (mm) the fifth optic of a side lies from that side's inner bottom optic: this far
///   outward and `k_eye_corner_up` up. The two sum to `k_eye_line_step`, so the fifth lies outward
///   of and above the inner bottom optic, inward of and below the optic above it, and equally far
///   from both (static_asserted with `k_eye_corner_up < k_eye_corner_out`).
inline constexpr MilliMeterI32 k_eye_corner_out = 21 * mm;
inline constexpr MilliMeterI32 k_eye_corner_up = 2 * mm;

/// \brief How far (mm) the cluster's centre height lies above `eye_up`.
inline constexpr MilliMeterI32 k_eye_cluster_lift = 0 * mm;

/// \brief The helmet optics of `p` for `eyes_per_side` optics on each side, seated on the helmet
///   ellipsoid grown by `seat_inflation`.
/// \pre `3 <= eyes_per_side <= 5`; `0 <= seat_inflation`. Otherwise the result has `count == 0`
///   and every entry value-initialised.
/// \detail With `n = eyes_per_side`, `m = min(n, 4)`, `s = k_eye_line_step` and `u_0 = p.eye_up -
///   ((m - 1) * s) / 2 + k_eye_cluster_lift`, `count = 2n`, and the left side (`right < 0`) is
///   laid out as follows:
///   - entries `j = 0 .. m - 1` lie on the line: `right = -(k_eye_inner_right + (m - 1 - j) s)`,
///     `up = u_0 + (m - 1 - j) s`. Entry 0 is the outer top optic and entry `m - 1` the inner
///     bottom one;
///   - with `n == 5`, entry 4 is the corner optic: `right = -(k_eye_inner_right +
///     k_eye_corner_out)`, `up = u_0 + k_eye_corner_up`.
///   Entry `2n - 1 - i` is entry `i` mirrored (`mirroredAcrossRight`). Every optic `(r, u)` has
///   radius `k_eye_orb_radius` and `forward = p.helmet_forward + B * isqrt(A^2 C^2 - r^2 C^2 -
///   (u - h)^2 A^2) / (A C) - k_eye_orb_radius / 2` with `A, B, C = helmet_half.{right, forward,
///   up} + seat_inflation` and `h = bodyLandmarks(p).head_center.up`: on the seat ellipsoid,
///   half a radius in. Entries at and past `count` are value-initialised. Consequences:
///   - the two inner bottom optics are `2 k_eye_inner_right` apart;
///   - every pair of optics is at least `2 * k_eye_orb_radius` apart;
///   - a larger `seat_inflation` moves every optic forward and keeps its `right` and `up`.
///   Pure, constexpr, integer arithmetic (`/` truncates toward zero).
[[nodiscard]] constexpr EyeOrbs buildEyeOrbs(BodyProportions const& p, std::size_t eyes_per_side,
                                             MilliMeterI32 seat_inflation);

// unbound/modelling/suit/armor.hpp (ArmorLayout)

///   `eyes_per_side`: helmet optics on each side (`buildEyeOrbs`); the suit has twice as many.
    U8 eyes_per_side;  // light 3, medium 4, heavy 5; replaces helmet_optics

// armorLayout's \detail: "`helmet_optics` even and in [6, 8]" becomes "`eyes_per_side` in
// [3, 5]"; the across-suits sentence becomes: "the light has no `scale_mail`, no chest or abdomen
// chevrons and fewer shoulder chevrons than the medium; the medium has `scale_mail`, more shin
// chevrons and more eyes per side than the light; every heavier suit's layout extends every
// lighter one's (`detail::armorLayoutExtends`)."

namespace detail {
/// \brief Whether `heavier` extends `lighter`: `heavier` is at least as thick
///   (`plate_thickness`), has scale mail when `lighter` has, and at least as many chest, abdomen,
///   shoulder and shin chevrons and eyes per side. `strap_band_rows`, spans and overlaps are not
///   compared. Pure.
[[nodiscard]] constexpr bool armorLayoutExtends(ArmorLayout const& lighter,
                                                ArmorLayout const& heavier);
}  // namespace detail

// static_asserts: armorLayoutExtends(light, medium), armorLayoutExtends(medium, heavy).
// Deleted: the heavy == medium-but-plate_thickness assert and detail::withPlateThickness.

// unbound/modelling/suit/suit_geometry.hpp

/// \brief Whether `row` holds `count` optics, every two of whose centres are at least `2 *
///   k_eye_orb_radius` apart (Euclidean, integer).
[[nodiscard]] constexpr bool opticsSpaced(EyeOrbs const& row, std::size_t count);  // detail

// SuitGeometry::eyes = buildEyeOrbs(p, eyes_per_side, p.inflation);
// SuitGeometry::optics = buildEyeOrbs(p, eyes_per_side, p.inflation - plate_thickness).
// suitEyeOrbs: "`2 * armorLayout(t).eyes_per_side` optics ...; every two centres at least
//   `2 * k_eye_orb_radius` apart (static_asserted)"; the seating band clause stays.
// suitHelmetOptics: "the same count and the same `right` and `up` per index as `suitEyeOrbs(t)`,
//   seated on the helmet shell ...; every two centres at least `2 * k_eye_orb_radius` apart
//   (static_asserted)"; the seating band clause stays.
```

## Acceptance criteria

1. The light draws 6 optics, the medium 8 and the heavy 10, in both the `mesh` and the `body` model.
2. On each side the line optics share one 45-degree line: consecutive line optics differ by exactly `k_eye_line_step` in both `right` and `up`, and the outer optic is the highest.
3. The heavy's two corner optics each lie outward of and above their side's inner bottom optic, inward of and below the optic above it, and equally far from both.
4. Every two optics of every suit and seat are at least `2 * k_eye_orb_radius` apart (static_asserted).
5. Every mesh optic satisfies `suitHelmetOptics`' seating band and every mid optic `suitEyeOrbs`' band, for every suit.
6. `detail::armorLayoutExtends(light, medium)` and `(medium, heavy)` are static_asserted; the heavy-equals-medium assert is gone.
7. The kernel identity hash is unchanged (`kernel_identity_test` passes without edit).
8. All gates are green (tests, smoke, unused deps, dependency graph, docs refs).

## Test contract

`buildEyeOrbs` (body_test; replace the row tests):
- Input classes: `eyes_per_side` 3, 4, 5 on each shipped row's proportions, with `seat_inflation` 0, `p.inflation` and `p.inflation - plate_thickness`.
- Count is `2 * eyes_per_side`; entries past it are value-initialised.
- Mirror: entry `2n - 1 - i` equals entry `i` mirrored.
- The line relation (criterion 2) per side; the inner bottom pair is `2 * k_eye_inner_right` apart.
- `n == 5`: the corner relations (criterion 3); `n < 5`: no corner optic, every left optic on the line.
- Every pair at least `2 * k_eye_orb_radius` apart.
- The line's mid height is `eye_up + k_eye_cluster_lift` within integer truncation (`(m - 1) s / 2`).
- Seat: each optic's forward equals the documented formula (it is the contract); a larger `seat_inflation` moves every optic forward and keeps `right` and `up`.
- Boundaries: `eyes_per_side` 2 and 6 give `count == 0`.
- Do not pin `k_eye_line_step`, `k_eye_inner_right` or the corner offsets as literals; use the named constants.

`suitEyeOrbs` / `suitHelmetOptics`:
- the count is `2 * armorLayout(t).eyes_per_side`;
- the same `right` and `up` per index across the two seats;
- the seating bands (existing tests, re-pointed);
- for every two suits, the heavier suit has more optics than the lighter one.

`armorLayoutExtends`:
- true for light→medium and medium→heavy;
- false when any one compared field of `heavier` is decreased below `lighter`'s (one case per field);
- true when only `strap_band_rows` or a span differs.

`eyeOrbPosesOn` (body_pose_test): the existing rest-pose and default-seat tests run unchanged over the new counts.

Smoke: `tests/render_sim/mannequin_step_world_test.cc` keeps stepping the three suits; every posed optic stays finite and the count matches `suitEyeOrbs`.

Do not test: optic colour or glow, the exact millimetre positions as literals, or the look.

## Playtest steps

P-REN-04 (replaces its eye sub-step). Shots: `bazel-bin/tools/scene_viewer/scene_viewer --suit <light|medium|heavy> --suit-model mesh --weapons melee,none,none,none,none,none --camera front --distance 1200 --at 100 --size 1280x720 --out /tmp/unbound_sv/eyes/<suit>`. Then the same with `--size 1920x1080`, with `--suit-model body`, and with `--distance 5000`.
- Correct: two lines of optics fall from the outer top toward the centre in a V. The light has 3 per side, the medium 4. The heavy has 4 per side plus one tucked below each line's lowest two. The cluster sits where the eyes would be and reads as insect eyes at 1.2 m.
- Wrong: a level row; lines rising toward the centre; optics touching or merging; optics floating off or buried in the shell; the heavy's fifth optic above the line.
- Over-corrected: the cluster covering the helmet's whole front, or reading as a grille.

## Sequencing

1. `body.hpp`: the new constants, `k_eye_orb_max = 10`, the new `buildEyeOrbs`; delete `k_eye_spread_percent`.
   `armor.hpp`: `helmet_optics` becomes `eyes_per_side` (3 / 4 / 5), the validity clause, `armorLayoutExtends` and its static_asserts; delete the heavy-equals-medium assert and `withPlateThickness`.
   `suit_geometry.hpp`: both calls, `opticsSpaced` over every pair, the two briefs. `entity_effects.hpp`: the `addSuitBody` sentence on the optic count.
   Update every test that pins the old row (Current state) to the Test contract.
   Build and run `tools/run_tests.sh`. If only a seating-band clause fails, apply the `k_eye_cluster_lift` rule (Design) and re-run.
   This step builds on its own; it is one commit.
2. Tests for the new contract (the tester; the coder's step 1 keeps the suite green).

It can run in parallel with PLAN-armor-0-cleanup (disjoint files). It must merge before PLAN-armor-2-mail-shader, which also edits `armor.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (optics are presentation; `eyeRestPoint` unchanged; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
