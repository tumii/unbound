# PLAN-pack-ridge-armour: the spine ridge grows out of CORE's skin and wears DEEP's plates

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, CORE armor: "backpack is still a slab and not part of the armor ... Integrate into armor mesh."; DEEP armors: "same backpack and thruster antenae findings". Task: ISSUE 26-11-02-14 (b) surface.
Concept sources: `docs/background/suit.md` "Pack: A ridge along the upper spine, deeply integrated. No separate box, no jetpack."; `docs/background/core.md` "armour merges seamlessly into the suit"; `docs/background/deep.md` "Chest. A cascade of downward-pointing chevron plates"; `guidance/unbound - armors - public summary.csv` row `general,"build into armor, no big backpack jetpack; ..."`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Depends on `PLAN-pack-ridge-shape`, which must have landed: every name from `render/pack_ridge.hpp` below comes from it. Second of two.

## Goal

The ridge must stop reading as something strapped on. On CORE it is grown skin, one solid with the chest and its rough pattern. On DEEP it wears plate mail, and on the medium and heavy a short chevron cascade down the spine. MERC is untouched.

## Scope

- In:
  - CORE: the chest skin includes the spine ridge and the `k_backpack` slot draws only the arm sockets.
  - DEEP: every suit's ridge carries the mail tone and ring.
  - DEEP medium and heavy: the ridge's rear moves forward by the stack's reach, and three spine chevrons fill that room.
- Out: MERC; the CORE muscle table; any stow, tube or landmark data; a CORE dome on the back (ISSUE 26-11-02-08 (d)); DEEP's straps (done by the shape plan).

## Current state

After `PLAN-pack-ridge-shape`:

- `render/pack_ridge.hpp`: `spineRidgeHalfWidthMm`, `spineRidgeRearMm`, `spineRidgeOutsideMm`, `spineRidgeBounds`, `buildSpineRidgeMesh`.
- `render/suit_mesh.cpp`: the `k_backpack` slot is the spine ridge plus sockets for `k_grown_muscle` and `k_scale_plates`, the panel plus sockets for `k_faceted_plates`. DEEP's strap row 7 lands on the chest.

Today:

- `render/core_muscle.hpp` `coreSkinOutsideMm`: `smin(U, M, k_core_muscle_blend_mm)`; its brief says the value is never above the Euclidean distance, and `buildCoreSkinPartMesh` builds over the part's and muscles' bounds; `k_core_skin_suit_triangle_max = 72000`. `:core_muscle` has no render dep but `:anatomy_mesh`, `:entity_vertex`, `:surface_nets`.
- `suit_mesh.hpp` skin clause: "No other vertex has the mail bit, and none on a suit for which `skinOnSuit` is false". `skinOnSuit` is false for DEEP on the light (`A.scale_mail` false). The draw's pattern is per faction (`drawPatternOf`, `render/entity_effects.cpp`), not per suit, so a mail-toned vertex on the light does draw plate mail.
- `render/suit_mesh.cpp` file-local: `SeatedPoint`, `seatedChevron(seat_at, height, thickness, base, lit, ...)`, `cascadeChevron(box, top, bottom, count, overlap, span_of, k)`, `TorsoBox`, `halfWidthAt`, `k_chevron_facets`.
- `unbound/modelling/suit/armor.hpp` `armorReach`: a lapped cast layer reaches `g_s + 3 t`. `A.plate_thickness` medium and heavy is 9 and 10 mm.
- `render/suit_mesh.hpp`: "every skin vertex lies within `coreMuscleReachMm(suit, kind) + coreSkinCellMm(suit, i)` outside the drawn part".

## Design

Module touched: `render`. New edge `:core_muscle -> :pack_ridge`. No cycle: `:pack_ridge` depends on `:mount_mesh` and animation, none of which reach `:core_muscle`.

Rear inset: `spineRidgeRearMm`, `spineRidgeOutsideMm`, `buildSpineRidgeMesh` gain `rear_inset_mm` (default 0): in the rear line `L.backpack_rear` becomes `L.backpack_rear + rear_inset_mm`, eased to the same core back at `F`. Clamp: `rear_inset_mm` less than `b_F - L.backpack_rear`.

CORE:
- In `coreSkinOutsideMm`, for `kind == k_chest`, `U` becomes `smin(U, spineRidgeOutsideMm(suit, ·), k_core_muscle_union_mm)` before the muscles fold in. The chest's skin then carries the ridge, with no seam and the rough pattern. No mirror step: the chest is a centre part and the ridge is symmetric.
- `buildCoreSkinPartMesh`'s bounds for `k_chest` gain `spineRidgeBounds(suit)`, the low `up` set to the floor less two cells.
- The ridge rides the chest bone, as the chest does.
- `k_backpack` slot for `k_grown_muscle`: the sockets alone.
- `k_core_skin_suit_triangle_max`: the ridge's triangles enter the budget. If the heavy exceeds it, raise the constant to the next multiple of 2000 above the measured total and say so in the commit; do not coarsen the skin.
- The clearance clauses hold by the ridge: it is carved by the same columns and stays in front of the stows' plane.

DEEP (`style.armour == k_scale_plates`):
- `I = k_plate_seat_gap + 3 t`, `t = A.plate_thickness`, with `A.abdomen_chevrons > 0`; else `I = 0` (the light). So a chevron stack of the reach `armorReach` allows ends on the landmark's rear and keeps the stow gap.
- Base: `buildSpineRidgeMesh(suit, chest_joint, I)`, then every vertex `mailTone(k_undersuit, k_neg_y)`, `bakeSkinRing(base, k_neg_y)`, on every suit, the light included. Not gated on `skinOnSuit`. The slot joins no skin chain. The sockets are appended after the bake and keep their tones.
- Armour with `A.abdomen_chevrons > 0`: `k_spine_chevrons` down-pointing chevrons on the ridge's rear, in the chest bone's frame, lit for `k > 0`.
  - Placement: `cascadeChevron` on a `TorsoBox` of the ridge: centre height `(T + F) / 2`, half height `(T - F) / 2`, `half.x = W_t`, `bottom_half_x = W_t / 2`, so its `halfWidthAt` is `spineRidgeHalfWidthMm`. `top = half.y - t`, `bottom = half.y - k_spine_chevron_length_share (T - F)`, overlap `A.chevron_overlap_percent / 100`, span the constant `k_spine_chevron_span`.
  - Seat: `seatedChevron` with a `seat_at` that calls `spineRidgeRearSeat(suit, r, u, I)`, moves the point `offset` along the normal, and converts to mesh axes. Base offset `k_plate_seat_gap`. A nullopt seat leaves that plate empty, which the tests forbid: the span keeps every grid point on the ridge.

Why not a cast: `spineRidgeOutsideMm` is not a lower bound, so `surfaceHit` cannot march it. `spineRidgeRearSeat` solves it by bisection along `+forward`.

Numbers (engineering, `suit_mesh.cpp`): `k_spine_chevrons = 3`, `k_spine_chevron_span = 0.8`, `k_spine_chevron_length_share = 0.75`. The inset is `armorReach`'s own expression.

### Public API sketch

```cpp
// src/unbound/render/pack_ridge.hpp
/// \brief As before, with the rear line's top plane moved `rear_inset_mm` forward of
///   `L.backpack_rear`; the value at `F` is unchanged.
/// \pre `suit` valid; `0 <= rear_inset_mm < -torsoHalfForwardAt(p, F) - L.backpack_rear`.
[[nodiscard]] double spineRidgeRearMm(suit::SuitType suit, double up, double rear_inset_mm = 0.0);

/// \brief As before; with `rear_inset_mm` every consequence holds with `spineRidgeRearMm(suit, u,
///   rear_inset_mm)` for the rear and `L.backpack_rear + rear_inset_mm` for the rear plane.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                                         double rear_inset_mm = 0.0);

/// \brief The mesh; `rear_inset_mm` as `spineRidgeOutsideMm`.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] EntityMeshData buildSpineRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint,
                                                 double rear_inset_mm = 0.0);

/// \brief A point on the spine ridge's rear and the outward unit normal there, body frame
///   `(right, forward, up)`, mm.
struct SpineRidgeSeat {
    std::array<double, 3> point{};
    std::array<double, 3> normal{};
};

/// \brief Where the line `(r, ·, u)` first meets the spine ridge coming from behind, within 0.01
///   mm of the zero set; `normal` the unit gradient of `spineRidgeOutsideMm` by central
///   differences of 1 mm, so it points outward and `normal.forward < 0`. nullopt where the line misses the
///   ridge (past its flank, below the floor, above its top). Mirror: `r` and `-r` give mirrored
///   seats. Pure, deterministic.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] std::optional<SpineRidgeSeat> spineRidgeRearSeat(suit::SuitType suit, double r,
                                                               double u, double rear_inset_mm);

// src/unbound/render/core_muscle.hpp
/// \brief `coreSkinOutsideMm`, as today but: on the `k_chest` part `U` is
///   `smin(undersuitOutsideMm(suit, part_index, ·), spineRidgeOutsideMm(suit, ·),
///   k_core_muscle_union_mm)`. Every point inside the plain undersuit or the spine ridge is
///   inside. On `k_chest` the value is a lower bound of the Euclidean distance only away from the
///   ridge (the ridge's own value is a bound that its cuts raise); the chest dome's spokes lie on
///   the front, where it holds. Other parts are unchanged.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                       double forward, double up);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract:
//  `k_backpack`, `style.armour == k_grown_muscle`: base the arm sockets alone (`buildArmSocketMesh`
//    of every `armSockets(suit)` entry), armour empty: the ridge is the chest skin's.
//  `k_backpack`, `style.armour == k_scale_plates`: `I = k_plate_seat_gap + 3 t` with
//    `A.abdomen_chevrons > 0`, else 0. Base `buildSpineRidgeMesh(suit, chest_joint, I)`, every
//    vertex `mailTone(k_undersuit, k_neg_y)` with `bakeSkinRing(·, k_neg_y)`, on every suit, then
//    the sockets. Armour with `A.abdomen_chevrons > 0`: `k_spine_chevrons` seated chevrons down
//    the ridge's rear, lit but the first; empty otherwise.
//  `k_backpack`, `style.armour == k_faceted_plates`: as before, armour empty.
//  Skin clause: "No other vertex has the mail bit, and none on a suit for which `skinOnSuit` is
//    false" gains: except the `k_scale_plates` ridge, on every suit.
//  `k_grown_muscle` skin envelope: every `k_chest` skin vertex lies within the stated reach of the
//    drawn part or within `coreSkinCellMm` of the ridge.
//  Clearance: every `k_backpack` armour vertex lies outside every firable column, at least
//    `k_stow_gap - 1 mm` from every stow solid and outside every orb's cavity.
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 27 |
| `render/core_muscle.hpp` | `//src/unbound/render:core_muscle` | 27 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 25 |

All in the render subtree. Expected size: `pack_ridge.{hpp,cpp}` and test, `core_muscle.{hpp,cpp}` and test, `suit_mesh.{hpp,cpp}` and test, `render/BUILD.bazel`, `tools/scene_viewer/scenes/pack_shell_a_views.sh`: 11 files; one module; about 90 coder turns.

## Acceptance criteria

- CORE, every suit: the `k_backpack` base holds exactly the sockets' vertices, armour empty; the chest skin reaches the ridge's rear; a sample at the ridge's centre lies inside `coreSkinOutsideMm`.
- CORE, every suit: the bases' triangle total stays within `k_core_skin_suit_triangle_max`.
- DEEP, every suit: every ridge vertex has the mail tone and a baked ring; the socket vertices keep theirs.
- DEEP medium and heavy: three spine chevrons exist, the first unlit, each non-empty.
- DEEP light: `k_backpack` armour empty, no inset.
- Every `k_backpack` armour vertex keeps the stow, column and orb clauses, on every suit.
- MERC meshes are unchanged, vertex for vertex.
- `bazel build //...`, `tools/run_tests.sh` and the three merge gates pass.

## Test contract

- `spineRidgeRearMm` with an inset: the top plane moved by the inset; the value at `F` unchanged; never behind the moved plane. Boundary: inset 0 equals the shape plan's values exactly. A violating inset is undefined, not tested.
- `spineRidgeOutsideMm` with an inset: every point behind the moved rear plane and below `T - 3 t` is outside; inset 0 equal to the default call; every other consequence still holds.
- `spineRidgeRearSeat`: on the mirror plane the point's `forward` is within a tolerance of `spineRidgeRearMm`; `|value at point| <= 0.01`; unit normal with `forward < 0`; `r` and `-r` mirror; nullopt past `spineRidgeHalfWidthMm` plus the shell, below the floor and above the ridge's top.
- `coreSkinOutsideMm`: chest: inside at the ridge and inside the undersuit; outside at the ridge's rear plus a clear margin; a non-chest part's value equal to before; mirror on the left, as today.
- `buildCoreSkinPartMesh`, chest: reaches the ridge's rear on the mirror plane; closed; within one cell of its surface.
- `buildSuitMeshes` per style and suit: the `k_backpack` clauses; DEEP's tone and ring on the light too; the spine chevrons' count, lit lips and clearance; MERC's meshes equal to before; the skin envelope clause.
- Smoke: `tools/scene_viewer/scenes/armour_core_a_views.sh generated/sv/pack-ridge-armour/core`, `tools/scene_viewer/scenes/deep_plates_a_standing.sh generated/sv/pack-ridge-armour/deep`, `tools/scene_viewer/scenes/pack_shell_a_views.sh generated/sv/pack-ridge-armour/views`.
- Do not test: the three engineering constants' values, the triangle count's exact figure.

## Playtest steps

- P-REN-61 `./play`, team CORE, each suit, from behind at 1.5 m and 5 m, no guns then full loadout. Correct: the ridge rises out of the back as one muscle mass with no seam, wearing the same rough skin. Wrong: a straight seam, a smooth slab, a pattern pinch along the ridge. Over-corrected: a hump breaking the silhouette from the front.
- P-REN-62 Team DEEP, each suit, from behind at 1.5 m and 5 m. Correct: plate mail on the ridge; on the light nothing more; on medium and heavy three chevrons down the spine with one lit seam each below the first; a stowed gun clear of the plates. Wrong: a smooth slab, a gun through a chevron, a chevron wing floating off the ridge. Over-corrected: a plate stack as busy as the chest.

## Sequencing

1. `pack_ridge`: `rear_inset_mm` on the three functions, `SpineRidgeSeat`, `spineRidgeRearSeat`, tests. Builds alone.
2. `core_muscle`: the ridge term, bounds, tests, new BUILD dep; `suit_mesh`: CORE's slot, contract. One commit: without the slot change the ridge draws twice.
3. `suit_mesh`: DEEP's inset, tones and contract's skin clause, tests.
4. `suit_mesh`: spine chevrons, contract, tests. Scene comments and smoke shots.

Runs after `PLAN-pack-ridge-shape`. Serial with any plan touching `suit_mesh.*`.

## Out of scope / follow-ups

- The deletion of the unused pack and housing code, ISSUE 26-11-02-13.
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
