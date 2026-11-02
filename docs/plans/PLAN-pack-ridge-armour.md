# PLAN-pack-ridge-armour: the ridge grows out of CORE's skin and wears DEEP's plates

Status: draft (held by the developer: the ridge's width and profile change first, ISSUE 26-11-02-14, then this plan is redone on that shape)
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, CORE armor: "backpack is still a slab and not part of the armor ... Integrate into armor mesh."; DEEP armors: "same backpack and thruster antenae findings". Planning session: DEEP's ridge wears plate mail with spine chevrons.
Concept sources: `docs/background/suit.md` "Pack: A ridge along the upper spine, deeply integrated. No separate box, no jetpack."; `docs/background/core.md` "armour merges seamlessly into the suit"; `docs/background/deep.md` "Chest. A cascade of downward-pointing chevron plates"; `guidance/unbound - armors - public summary.csv` row `general,"build into armor, no big backpack jetpack; ..."`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Depends on `PLAN-pack-ridge-cut` (the ridge) and `PLAN-deep-plate-seams` (the lit bevel). Second of two.

## Goal

The ridge must stop reading as something strapped on. On CORE it is grown skin, one solid with the chest and its rough pattern. On DEEP it wears the plate mail with a short chevron cascade down the spine. MERC keeps the plain ridge.

## Scope

- In: CORE's chest skin includes the ridge and the `k_backpack` slot draws only the arm sockets. DEEP's ridge carries the suit's skin; medium and heavy add three spine chevrons. DEEP's ridge moves forward to make room under the stows, and its straps follow.
- Out: MERC; the CORE muscle table; any stow, tube or landmark data; a CORE dome on the back (ISSUE 26-11-02-08 (d)).

## Current state

After `PLAN-pack-ridge-cut`:

- `render/pack_ridge.hpp` `packRidgeOutsideMm`, `buildPackRidgeMesh`.
- `render/suit_mesh.cpp`: `k_backpack` slot = ridge + sockets, every style.

Today:

- `render/core_muscle.hpp` `coreSkinOutsideMm`: `smin(U, M, k_core_muscle_blend_mm)`, `buildCoreSkinPartMesh` over the part and its muscles' bounds, `k_core_skin_suit_triangle_max = 72000`.
- `suit_mesh.hpp` skin clause: `mailTone(k_undersuit, axis)`, `bakeSkinRing`; `skinOnSuit(style.skin, A.scale_mail)` true for CORE on every suit, for DEEP on medium and heavy; the chain `k_neck` to `k_pelvis` joined by `joinSkinChain`.
- `render/suit_mesh.cpp` `seatedChevron(seat_at, height, thickness, base, lit, ...)`, `seat`, `seatedCascade`; `k_stow_gap` is 5 mm; stows lie `k_stow_gap` behind `L.backpack_rear`.
- Straps: `k_yoke` armour, row 7 cast onto core part `K` (the pack), `strap_parts[2]`.
- `render/suit_mesh.hpp`: "every skin vertex lies within `coreMuscleReachMm(suit, kind) + coreSkinCellMm(suit, i)` outside the drawn part".

## Design

Module touched: `render`. New edge `:core_muscle -> :pack_ridge`; no cycle, because `pack_ridge` reads only animation and modelling.

CORE:
- In `coreSkinOutsideMm`, for `kind == k_chest`, `U` becomes `smin(U, packRidgeOutsideMm(suit, ·), k_core_muscle_union_mm)` before the muscles fold in. The chest's skin then carries the ridge, with no seam and the rough pattern. A left-right mirror is not needed: the chest is a centre part and the ridge is symmetric.
- `buildCoreSkinPartMesh`'s bounds gain `packShellBounds(suit)` for `k_chest`, the low `up` raised to the floor less two cells.
- The ridge rides the chest bone, as the chest does, so it moves as one piece.
- `k_backpack` slot for `k_grown_muscle`: the sockets alone.
- `k_core_skin_suit_triangle_max`: the ridge's triangles enter the budget. If the heavy exceeds it, raise the constant to the next multiple of 2000 above the measured total and say so in the commit; do not coarsen the skin.
- The clearance clause holds by the ridge: it is carved by the same cuts, so "every skin vertex with `U > 1 mm`" stays out of every firable column. The stow clause holds because the ridge lies inside the landmark rear.

DEEP:
- `packRidgeOutsideMm` gains `rear_inset_mm`: a third term `(L.backpack_rear + rear_inset_mm) - f` under the same `smax_{2t}`. MERC and CORE pass 0. DEEP passes `3 t + g_s`, `t = A.plate_thickness`, `g_s = k_plate_seat_gap`, so a chevron stacked `g_s + 3 t` off the ridge ends on the landmark's rear, keeping the stow gap of `k_stow_gap`.
- Base: `buildPackRidgeMesh`, then with `skinOnSuit(style.skin, A.scale_mail)` every vertex `mailTone(k_undersuit, k_neg_y)`, `bakeSkinRing(base, k_neg_y)`. The slot joins no skin chain: the ridge is a separate solid from the chest and its rows need not meet them. The light stays `k_primary`, and the sockets are appended after the bake, so they keep their tones.
- Armour with `A.abdomen_chevrons > 0`, medium and heavy: `k_spine_chevrons = 3` down-pointing `seatedChevron`s on the ridge's rear, in the chest bone's frame, lit for `k > 0`, unlit for the first, base offset `g_s`. Span: columns at `x_j = reach (j - K) / K`, `reach = k_spine_chevron_span W(u)`, `W` the ridge's half width at the chevron's ends' height, read from `integratedPackPart`'s taper. Heights: from `top = stow top` to `floor`, placed as the abdomen cascade places them (`cascadeChevron`, overlap `A.chevron_overlap_percent`). Casts from `(x, -1000, y)` along `+forward` onto the one part `packRidgePart(suit, I)` through the existing `seat`: the part is an exact box, a valid lower bound for `surfaceHit`, where `packRidgeOutsideMm` is not, and it spans the ridge's whole height on every suit. A left-right mirror comes from the columns; the ridge is a centre part.
- `stow top`: `L.backpack_top - t`.
- Straps: with `style.armour == k_scale_plates` the strap's cast part `K` is the landmark pack with its rear moved forward by the inset (`packRidgePart`), so row 7 lands on the ridge. MERC and CORE keep `K`. The light has `A.abdomen_chevrons == 0`, so no chevrons, but it still gets the inset and the moved `K`, so its strap ends stay on the ridge.

Numbers (engineering): `k_spine_chevrons = 3`, `k_spine_chevron_span = 0.8`.

### Public API sketch

```cpp
// src/unbound/render/pack_ridge.hpp
/// \brief Signed value of the drawn pack ridge of `suit` with its rear face `rear_inset_mm` forward
///   of `L.backpack_rear`, at body-frame point `(r, f, u)` (mm): negative inside; a bound.
/// \pre `suit` valid; `rear_inset_mm >= 0`.
/// \detail `smax_{2 t}(smax_{2 t}(packBodyOutsideMm(suit, r, f, u), floor - u), (L.backpack_rear +
///   rear_inset_mm) - f)`; `rear_inset_mm == 0` drops the third term. Consequences as before, and
///   every point behind the moved rear face is outside. Pure, deterministic.
[[nodiscard]] double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                                        double rear_inset_mm = 0.0);

/// \brief The landmark pack part of `suit` with its rear face moved forward by `rear_inset_mm`:
///   `integratedPackPart(suit)` with `half_extents.forward` less half of it and `a.forward` plus
///   half of it, rounded to whole mm; every other field unchanged. So its front face holds and its
///   rear face lies `rear_inset_mm` forward, within 1 mm.
/// \pre `suit` valid; `0 <= rear_inset_mm < 2 half_extents.forward`.
[[nodiscard]] BodyPart packRidgePart(suit::SuitType suit, double rear_inset_mm);

/// \brief The ridge mesh; `rear_inset_mm` as `packRidgeOutsideMm`.
[[nodiscard]] EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint,
                                                double rear_inset_mm = 0.0);

// src/unbound/render/core_muscle.hpp
/// \brief `coreSkinOutsideMm`, as today but: on the `k_chest` part `U` is `smin(undersuitOutsideMm(
///   suit, part_index, ·), packRidgeOutsideMm(suit, ·), k_core_muscle_union_mm)`. Every point inside
///   the plain undersuit or the ridge is inside. On `k_chest` the value is a lower bound of the
///   Euclidean distance only away from the ridge's cut, by the ridge's own bound; the chest dome's
///   spokes lie on the front, where it holds. Other parts are unchanged.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                       double forward, double up);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract:
//  `k_backpack`, `style.armour == k_grown_muscle`: base the arm sockets alone (`buildArmSocketMesh`
//    of every `armSockets(suit)` entry), armour empty: the ridge is the chest skin's.
//  `k_backpack`, `style.armour == k_scale_plates`: `I = 3 t + g_s`. Base `buildPackRidgeMesh(suit,
//    chest_joint, I)`, with `skinOnSuit(style.skin, A.scale_mail)` every vertex
//    `mailTone(k_undersuit, k_neg_y)` with `bakeSkinRing(·, k_neg_y)`, then the sockets. Armour
//    with `A.abdomen_chevrons > 0`: `k_spine_chevrons` seated chevrons down the ridge's rear, lit
//    but the first, cast onto `packRidgePart(suit, I)`.
//  `k_backpack`, `style.armour == k_faceted_plates`: base `buildPackRidgeMesh(suit, chest_joint)`
//    and the sockets, armour empty.
//  `k_grown_muscle` skin envelope: every `k_chest` skin vertex lies within the stated reach of the
//    drawn part or within `coreSkinCellMm` of the ridge.
//  `k_yoke`: strap row 7 casts onto `packRidgePart(suit, I)` in place of `K` with `k_scale_plates`.
//  Clearance: every `k_backpack` armour vertex lies outside every firable column, at least
//    `k_stow_gap - 1 mm` from every stow solid and outside every orb's cavity.
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | about 25 |
| `render/core_muscle.hpp` | `//src/unbound/render:core_muscle` | 26 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 24 |

All in the render subtree. Expected size: `pack_ridge.{hpp,cpp}` and test, `core_muscle.{hpp,cpp}` and test, `suit_mesh.{hpp,cpp}` and test, `render/BUILD.bazel`, one scene comment: 11 files; one module; about 90 coder turns.

## Acceptance criteria

- CORE, every suit: the `k_backpack` base holds exactly the sockets' vertices; the chest skin reaches the ridge's rear; a sample at the ridge's centre lies inside `coreSkinOutsideMm`.
- CORE, every suit: the bases' triangle total stays within `k_core_skin_suit_triangle_max`.
- DEEP medium and heavy: every ridge vertex has the mail tone, three spine chevrons exist, the first unlit.
- DEEP light: no spine chevron, the ridge `k_primary`.
- Every `k_backpack` armour vertex keeps the stow, column and orb clauses, on every suit.
- Every strap's last row lies on the ridge in DEEP, on the landmark's top face elsewhere.
- MERC meshes are unchanged from `PLAN-pack-ridge-cut`, vertex for vertex.

## Test contract

- `packRidgeOutsideMm` with an inset: every point behind the moved rear face outside; inset 0 equals the two-term form exactly; a point in front of the rear equals the two-term value where the rear term is far. Boundary: inset 0 passes; a negative inset is a violated precondition, undefined, not tested.
- `packRidgePart`: front face held, rear moved by the inset within 1 mm; other fields equal; a violating inset is not tested.
- `coreSkinOutsideMm`: chest: inside the ridge and inside the undersuit, outside at the ridge's rear plus a clear margin; a non-chest part's value equal to before; mirror on the left, as today.
- `buildSuitMeshes` per style and suit: the `k_backpack` clauses; DEEP's tone and ring; the spine chevrons' count, lit lips and clearance; the MERC meshes' equality to the ridge plan's; the skin envelope clause.
- Smoke: `tools/scene_viewer/scenes/armour_core_a_views.sh generated/sv/pack-ridge-armour/core`, `tools/scene_viewer/scenes/deep_plates_a_standing.sh generated/sv/pack-ridge-armour/deep`.
- Do not test: the two engineering constants' values, the triangle count's exact figure.

## Playtest steps

- P-REN-58 `./play`, team CORE, each suit, from behind at 1.5 m and 5 m, no guns then full loadout. Correct: the ridge rises out of the back as one muscle mass with no seam, wearing the same rough skin. Wrong: a straight seam, a smooth slab, a pattern pinch along the ridge. Over-corrected: a hump breaking the silhouette from the front.
- P-REN-59 Team DEEP, each suit, from behind at 1.5 m and 5 m. Correct: plate mail on the ridge; on medium and heavy three chevrons down the spine with one lit seam each below the first; straps ending on the ridge; a stowed gun resting clear of the plates. Wrong: a smooth slab, a gun through a chevron, a floating strap end. Over-corrected: a plate stack as busy as the chest.

## Sequencing

1. `pack_ridge`: `rear_inset_mm`, `packRidgePart`, tests. Builds alone.
2. `core_muscle`: the ridge term, bounds, tests, new BUILD dep; `suit_mesh`: CORE's slot, contract. One commit: without the slot change the ridge draws twice.
3. `suit_mesh`: DEEP's inset, tones, straps, contract, tests.
4. `suit_mesh`: spine chevrons, contract, tests.

Runs after `PLAN-pack-ridge-cut` and `PLAN-deep-plate-seams`. Serial with `PLAN-deep-heavy-shells` and `PLAN-core-domes-and-feet` on `suit_mesh.*`. Disjoint from `PLAN-funnel-panel-polish` and `PLAN-deep-optic-line`.

## Out of scope / follow-ups

- The deletion of the unused pack and housing code, named in `PLAN-pack-ridge-cut`.
- A dome on the CORE heavy's back (ISSUE 26-11-02-08 (d)).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
