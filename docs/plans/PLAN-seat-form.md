# PLAN-seat-form: glutes on every mesh suit, with the main-thruster trunks and the pelvis plates seated on them

Status: ready
Pair: art-ultra
Requires: `PLAN-thruster-roots-ridge` merged (this plan re-seats its root and knee casts); merged after `PLAN-deep-round-boot`, `PLAN-deep-straps-mail-ring` and `PLAN-arm-pad-round-tube-base` (all edit `suit_mesh.cpp`).
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (line 2; runway piece VF-13)
Concept sources: none. Art canon: docs/background/suit.md.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Draft, quoted: "model shall be more human-like, the individual has no glutaeus, see also screenshot_20261116_084137.png => add proper modelling of the upper legs into the lower torso for all models". Seen from behind, the pelvis is a tapered box whose flat back runs straight into the thighs. Every mesh suit gets two glutes behind the hips, so the upper legs flow into the lower torso. Developer decision (runway 18): the form may reach past the suit's box envelope, drawn only; the box model is adapted after the series. So this plan also seats what would otherwise sink into the new surface: the main-thruster trunks and the pelvis plates.

## Scope

- In:
  - A leaf `render/seat_form`: per suit one glute ellipsoid per side, fixed to the pelvis.
  - The pelvis base of all three armour styles drawn as the smooth union of today's solid and the form.
  - The main-thruster root and knee casts (`thruster_root`) and the pelvis armour casts of DEEP and MERC (`suit_mesh`) take the form as part of the surface.
- Out:
  - `suitBody`, `suitCoreBody`, `BodyProportions`, stows, hold tables, orb centres, the firing rule: unchanged (the box model follows after the series).
  - The body and capsule suit models: unchanged.
  - The front of the hips and the crotch between the legs: unchanged; judged from this plan's pictures, a follow-up if needed.
  - Thigh armour: stays on the thigh (another bone); where the glute's lower edge laps a rear thigh plate is looked at, not fixed.
  - CORE's own glute and hip muscles in `k_core_muscles`: untouched (the form contains them at the back).

## Current state

Read at `2e15e04` (the probes ran on `2e15e04` and `6f28cf8`):

- Pelvis: `unbound/modelling/suit/body.hpp` builds it as a tapered box from `crotch_up` up into the abdomen (`detail::torsoBox(k_pelvis, p.pelvis, ...)`); `suit_geometry.hpp`: `pelvis.bottom_half_forward == thigh_radius.start` is static-asserted, so the pelvis's back and the thigh's back are one plane. Light: thigh radius 74, hip joint `(85, 0, 955)`; medium 86, `(98, 0, 1060)`; heavy 108, `(120, 0, 1160)`.
- Base meshes: `suit_mesh.cpp:2778` `grown ? buildCoreSkinPartMesh(suit, i) : buildUndersuitPartMesh(suit, i)`; `render/anatomy_mesh.hpp/.cpp` (surface nets of `undersuitOutsideMm` over the drawn part's bounds grown by two cells); `render/core_muscle.hpp/.cpp` (`coreSkinOutsideMm`, `coreMuscleReachMm`, `buildCoreSkinPartMesh`). `suit_mesh.hpp` promises "anatomy base: every vertex lies within `undersuitCellMm(suit, i)` of the drawn part".
- Pelvis armour: DEEP's chevron cascade on the front and the two side tassets, cast onto the core pelvis (`suit_mesh.hpp`, `k_pelvis` clause; `CastFrame { parts, joint }` in `suit_mesh.cpp:432`); MERC's `pelvis_plate` (`render/merc_armour_mesh.hpp`). The `k_pelvis` envelope clause: armour within `armorReach` of "the union of the core pelvis with both sides' hip balls and core thighs".
- Trunks: after `PLAN-thruster-roots-ridge`, `thruster_root.cpp` casts each main's root and knee along `+forward` onto the drawn chest, abdomen, pelvis, yoke and hip joints.
- Bounds for surface casts: `render/surface_hit.hpp` needs a lower bound of the distance.

Probe `generated/probe/seat-form-1/` (BASE `6f28cf8`, sanity passed: with no form it reproduces `thruster-roots-3`; no fixes). Variant B (the glute's top half a thigh radius above the stow floor, under the stowed gun) at the deepest bulge tried, 0.6 thigh radii, with the trunks seated on body plus form, at rest, every allowed jet:

| | Light | Medium | Heavy |
|---|---|---|---|
| Glute centre `(right, forward, up)` | (85, -44, 979) | (98, -52, 1091) | (120, -65, 1180) |
| Glute radii | (74, 74, 68) | (86, 86, 83) | (108, 108, 85) |
| Glute to nearest orb (mm) | 22.9 | 24.0 | 55.2 |
| Glute to nearest stowed gun (mm) | 32.8 | 44.8 | 50.8 |
| Trunk to small-slot guns (mm; 27.8 / 20.0 / 24.2 without the form) | 7.7 | 11.3 | 20.1 |
| Trunk to medium-slot guns (mm) | no slot | 122.1 | 201.7 |
| Trunk deepest in body or form beyond its radius (mm; bound 10) | -8.8 | -1.7 | -2.4 |
| Least `(p - root) · tangent` (mm) | 6.6 | 5.9 | 5.9 |
| Neighbouring trunks at idle (mm) | one per side | -1.2 | -0.2 |

0.6 was the top of the probed grid and nothing failed there, so it is a chosen depth, not a found limit. The probe used the hard union; the drawn smooth union adds at most a quarter of the blend width (5 mm) near the join.

## Design

One module (`render`), targets `seat_form` (new leaf), `anatomy_mesh`, `core_muscle`, `suit_mesh`, `thruster_root`. New edges, each a line in `scripts/dependency_rules.txt`: `render:seat_form -> modelling`, `render:seat_form -> common`, `render:anatomy_mesh -> render:seat_form`, `render:core_muscle -> render:seat_form`, `render:suit_mesh -> render:seat_form`, `render:thruster_root -> render:seat_form`. `seat_form` depends on nothing in `render`, so no cycle. Start-up mesh build only.

**The form** (body frame `(right, forward, up)`, mm; `H` the right `k_hip_joint` part's centre in `suitCoreBody(suit)`, `t = body_proportions.thigh_radius.start`, `F = stow_floor_up`):

- `fold = H.up - k_seat_fold_share t`, `top = F + k_seat_top_share t`;
- radii `(k_seat_width_share t, t, (top - fold) / 2)`;
- centre `(H.right, H.forward - k_seat_bulge_share t, (top + fold) / 2)`; the left glute mirrors in `right`.

So the apex lies `(1 + k_seat_bulge_share) t` behind the hip joint, that is `k_seat_bulge_share t` behind the back plane the pelvis and thigh share.

Constants in `seat_form.hpp` (engineering; the probe's variant B):

| Constant | Value | Meaning |
|---|---|---|
| `k_seat_bulge_share` | 0.6 | how far the apex stands behind the pelvis's back, in thigh radii (44 / 52 / 65 mm) |
| `k_seat_fold_share` | 0.6 | the lower edge below the hip joint, in thigh radii |
| `k_seat_top_share` | 0.5 | the upper edge above the stow floor, in thigh radii |
| `k_seat_width_share` | 1.0 | half width in thigh radii: the outer edge on the thigh's outer side |
| `k_seat_blend_mm` | 20.0 | smooth-union width into the pelvis |

The art coder may lower `k_seat_bulge_share` and `k_seat_width_share` (not below 0.4 and 0.8) from the pictures and the armour clearance below; raising any constant needs a new probe.

**Drawn.** `S = seatFormOutsideMm(suit, ·)`.
- Plated suits: `buildUndersuitPartMesh` for the `k_pelvis` part meshes `smin(undersuitOutsideMm, S, k_seat_blend_mm)` over the drawn part's bounds joined with `seatFormBounds(suit)`, grown by two cells as today.
- CORE: `coreSkinOutsideMm` on the `k_pelvis` part is `smin(previous value, S, k_seat_blend_mm)`; `coreMuscleReachMm(suit, k_pelvis)` grows to cover the form (the largest `undersuitOutsideMm` over the form's 26 axis and diagonal points too), so `buildCoreSkinPartMesh`'s bounds hold it.
- The pelvis keeps its tone and `bakeSkinRing` as every anatomy base.

**Seated on it.**
- `thruster_root.cpp`: the main pods' root and knee casts take `min(parts, S)` as the surface. Their promise "no sample deeper inside `suitBody(suit)` than its radius plus `k_root_sink_mm`" reads "inside `suitBody(suit)` or the seat form".
- `suit_mesh.cpp`: `CastFrame` gains an optional seat form; a cast with it takes `min(parts, S)`. Set for the `k_pelvis` armour of `k_scale_plates` (cascade and tassets) and of `k_faceted_plates` (the pelvis plate). Plates then lie on the glute where it stands past the core pelvis. The torso-clearance clause (armour outside every firable column, `k_stow_gap - 1` from every stow solid, outside every orb cavity) must still hold; where a tasset pushed out by the glute breaks it, the art coder narrows `k_seat_width_share`, not the clause.

`suit_mesh.hpp` contract changes: the anatomy-base clause excepts `k_pelvis` ("within one cell of the drawn part or of the seat form grown by `k_seat_blend_mm / 4`"); the `k_pelvis` envelope clause adds the seat form to its union.

### Public API sketch

`src/unbound/render/seat_form.hpp`:

```cpp
/// \brief One glute of a suit: an ellipsoid fixed to the pelvis, body frame `(right, forward, up)`
///   at rest, mm; the right one. The left is its mirror in `right`.
struct SeatForm {
    std::array<double, 3> center{};
    std::array<double, 3> radii{};
};

/// \brief The right glute of `suit`.
/// \pre `suit` valid.
/// \detail With `H` the centre of the right `k_hip_joint` part of `suitCoreBody(suit)`, `t =
///   thigh_radius.start` of the suit's body proportions and `F = stow_floor_up`: `fold = H.up -
///   k_seat_fold_share t`, `top = F + k_seat_top_share t`; `radii = (k_seat_width_share t, t,
///   (top - fold) / 2)`; `center = (H.right, H.forward - k_seat_bulge_share t, (top + fold) /
///   2)`. So its rearmost point lies `k_seat_bulge_share t` behind the back plane the core pelvis's
///   bottom and the thigh share, its outer side at most on the thigh's outer side, its lower edge
///   below the hip joint and its upper edge above the stow floor; every size grows from the light
///   to the heavy. At rest it stays clear of every orb of `suitThrusters(suit)` (centre distance
///   less radius) and of every stow solid of `armLayoutStowsAt(suit, F)` by at least
///   `k_seat_clear_mm`. Pure, deterministic.
[[nodiscard]] SeatForm seatForm(suit::SuitType suit);

/// \brief A lower bound of how far body-frame point `(right, forward, up)` lies outside both
///   glutes of `suit`: `(|q| - 1) min(radii)` with `q = ((|right| - c.right) / r.right, (forward -
///   c.forward) / r.forward, (up - c.up) / r.up)`. Negative inside, zero on the surface, never
///   above the Euclidean distance outside (so `surfaceHit` may take it), even in `right`. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double seatFormOutsideMm(suit::SuitType suit, double right, double forward,
                                       double up);

/// \brief The axis-aligned box both glutes lie in: `low`, `high` as `(right, forward, up)`,
///   symmetric in `right`.
struct SeatBounds {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};
[[nodiscard]] SeatBounds seatFormBounds(suit::SuitType suit);
```

`k_seat_clear_mm = 15.0` (`\brief` the least rest distance from a glute to an orb or a stowed gun (engineering; the probe measured 22.9 and 32.8 at the least)).

Changed Doxygen (signatures unchanged):
- `buildUndersuitPartMesh`: "for the `k_pelvis` part the solid is `smin(undersuitOutsideMm(suit, part_index, ·), seatFormOutsideMm(suit, ·), k_seat_blend_mm)` over the drawn part's bounds joined with `seatFormBounds(suit)`; every vertex within one cell of that solid's surface."
- `coreSkinOutsideMm`: "On the `k_pelvis` part the value is `smin` of the above with `seatFormOutsideMm(suit, ·)` by `k_seat_blend_mm`: the skin carries the glutes. Every point inside a glute is inside."
- `coreMuscleReachMm`: "for `k_pelvis` also over the seat form's 26 points."
- `thrusterRoots`: in the main-pod rule "onto the drawn chest, abdomen, pelvis, yoke and hip joints and the seat form (`seatFormOutsideMm`)", and the body-depth promise as stated above.
- `buildSuitMeshes`: the two clause changes above, and in the `k_pelvis` armour clauses "casts onto `{P_v}` and the seat form".

### Blast radius

| Target | Dependents |
|---|---|
| `//src/unbound/render:anatomy_mesh` | 48 (comment change in the header) |
| `//src/unbound/render:core_muscle` | 41 (comment change) |
| `//src/unbound/render:suit_mesh` | 37 (comment change) |
| `//src/unbound/render:thruster_root` | 24 (comment change) |

No public signature changes outside the new leaf. Expected size: 12 files (`seat_form.hpp/.cpp`, `anatomy_mesh.hpp/.cpp`, `core_muscle.hpp/.cpp`, `suit_mesh.hpp/.cpp`, `thruster_root.hpp/.cpp`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`), one module, about 130 coder turns plus the art rounds: at the size limit. It is not split, because the drawn form without the re-seated trunks buries the trunks on every faction.

### Derived data

- No table, map, hash or version: nothing outside `render` reads the form.
- `core_beard` reads `coreSkinOutsideMm` of the neck, yoke and chest only: unaffected.
- Relation tests whose margins the form touches, with the probe's values: the trunk promises of `thruster_root_test` (small-slot gun clearance falls to 7.7 / 11.3 / 20.1 mm); the undersuit and CORE skin triangle budgets (`k_undersuit_suit_triangle_max` 60,000, `k_core_skin_suit_triangle_max` 72,000; the pelvis grows by the two forms); the torso-clearance and envelope clauses of the pelvis armour; the anatomy-base containment for `k_pelvis` (re-stated).
- `PLAN-thruster-roots-ridge`'s playtest step P-REN-87 is re-run with this plan's step.

## Acceptance criteria

For each suit (light, medium, heavy):

1. `seatForm` and `seatFormOutsideMm` meet their Doxygen, including the rest clearance of `k_seat_clear_mm` to every orb and stow solid.
2. For each armour style the pelvis base mesh is closed, lies within one cell of `smin(base solid, seat form, k_seat_blend_mm)`, and has vertices at least `0.5 k_seat_bulge_share t` behind the core pelvis's back plane (the glute is there); every other part's base is vertex for vertex unchanged.
3. Every main trunk keeps the promises of `thrusterRoots` with "body or seat form" for the depth clause, over the idle axis and every allowed jet; no trunk sample's surface is inside a stow solid.
4. DEEP and MERC: no pelvis armour vertex lies deeper than `k_suit_mesh_envelope_tolerance_mm` inside the seat form; the torso-clearance clause holds.
5. The triangle budgets hold.
6. Art shots under `generated/sv/` (named in the commit message), before and after, for all nine faction and suit pairs: back and side, shaded and clay, 1.5 m, and one back view with a small-slot gun stowed. After: two rounded cheeks under the stowed gun, the trunks lying on them, no plate sunk into them.
7. `scripts/dependency-graph.sh --check` passes.

Not established by the planner: the look; any moving pose (a thigh swinging back passes into the glute's lower part, a thigh swinging forward leaves it standing; the torso bending moves the trunks' chest-fixed knees over the pelvis-fixed glutes); the DEEP tassets' clearance once seated on the form; where the glute meets rear thigh plates; the effect of the smooth union's extra 5 mm on the tightest trunk clearance (7.7 mm, light).

## Test contract

`seatForm(suit)`: per suit: radii positive; relations of the Doxygen (apex behind the back plane by `k_seat_bulge_share t`, outer side not past the thigh's, lower edge below the hip joint, upper edge above the stow floor); sizes rise light to heavy; rest clearance to orbs and stows at least `k_seat_clear_mm`.

`seatFormOutsideMm`: negative at the centre, zero on the six axis points (1e-6), positive outside; even in `right`; never above the true distance on a grid of outside points (compare against a brute-force nearest surface sample); precondition violations undefined.

`seatFormBounds`: contains every surface sample; symmetric in `right`.

`buildUndersuitPartMesh`, `buildCoreSkinPartMesh` (pelvis): criterion 2's relations; other parts unchanged in vertex count.

`coreSkinOutsideMm` (pelvis): inside at a glute's centre; equal to the previous documented value far from the form (more than `k_seat_blend_mm` outside it).

`thrusterRoots`: the trunk promises with the form; a main's knee lies outside the seat form by about its stand-off (positive, at most `k_root_knee_stand_mm` plus 1 mm).

Smoke: `buildSuitMeshes` for each style, suit and quality builds; the pelvis base is non-empty and closed.

Do not test: the five constants as literals, the probe's millimetre values, vertex coordinates.

## Playtest steps

**P-REN-93** (`./play` or scene viewer, each faction and suit, 720p, chase view from behind and from the side; then run, crouch, ski and look fully up and down):
- Correct at rest: the lower back curves out into two cheeks and into the thighs; the stowed gun lies above them on the trunks; nothing floats or cuts.
- Wrong: a box edge still shows at the pelvis's back; a trunk or plate sunk into a cheek; a cheek touching an orb.
- Over-corrected: the cheeks read as a shelf or as two balls stuck on.
- In motion: note at which poses a thigh visibly leaves or enters a cheek, and whether the trunks' bends leave the cheeks when the torso bends. Report; these feed the box-model step after the series.

## Sequencing

1. `seat_form.hpp/.cpp`, BUILD target, dependency rule lines. Builds alone.
2. `thruster_root.hpp/.cpp`: casts onto parts and form. On its own the trunks stand off the still-flat pelvis by the bulge; steps 2 to 4 land in one coder round.
3. `anatomy_mesh.hpp/.cpp`, `core_muscle.hpp/.cpp`: the pelvis unions and the reach.
4. `suit_mesh.hpp/.cpp`: `CastFrame`'s form for the pelvis armour; the two clauses.

Not parallel with any plan editing `suit_mesh.cpp`, `thruster_root.cpp` or `core_muscle.cpp`. The neck plan (VF-14) follows it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source; the table's centres and radii were recomputed from the rule and match the probe's rows.
- [x] Current state cited from code read for this plan.
- [x] Probe result with path, BASE and passed sanity line; what it did not cover is listed.
- [x] Playtest ID free after P-REN-92; no "with tests" in coder steps.
- [x] New edges named; no cycle (`seat_form` is a leaf under `modelling` and `common`).
- [x] Blast radius filled in; the plan is at the size limit and says why it is not split.
- [x] Simulation invariants hold (render only).
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
