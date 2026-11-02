# PLAN-pack-ridge-shape: a narrow spine ridge for CORE and DEEP, tube roots on its flanks

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, CORE armor: "backpack is still a slab and not part of the armor, remove anything below the lowest weapon stow."; DEEP armors: "same backpack and thruster antenae findings". Task: ISSUE 26-11-02-14 (a), (b) shape, (c) for CORE and DEEP. No backlog item of its own: the shape was decided in the planning session.
Concept sources: `docs/background/suit.md` "Pack: A ridge along the upper spine, deeply integrated. No separate box, no jetpack."; "Auxiliary arms: Pairs (left and right) along the sides of the spine ridge, folded at rest, larger toward the top."; "Utility arm: One large arm from the top of the pack, between the shoulders."; `guidance/unbound - armors - public summary.csv` row `general,"build into armor, no big backpack jetpack; ..."`. No `guidance/deviation-*.md` or `under-playtest-*.md` touches these.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

First of two. `PLAN-pack-ridge-armour` follows and adds the skin and plates. Serial on `suit_mesh.*`, `pack_ridge.*`.

## Goal

On CORE and DEEP the back carries a narrow rounded mass down the spine, deepest high up and fading into the back at the stow floor, with the suit's own back bare either side. The wide square panel reads as a strapped-on box, against "no separate box, no jetpack". MERC keeps its panel on the developer's word.

## Scope

- In:
  - A new spine ridge solid and mesh, drawn in the `k_backpack` slot for `k_grown_muscle` and `k_scale_plates`. It reaches into the torso, so no lower end hangs free.
  - `k_faceted_plates` keeps `buildPackRidgeMesh` vertex for vertex.
  - Every tube root (`k_tube_rows`) moves onto the back against the spine ridge's flank, for all factions; the table is per suit.
  - DEEP's straps end on the back, not on the panel's top face.
- Out:
  - Any stow, swing, hand-over or take-over key; `stow_right`; every `rest_end`; the pack landmark; thruster placement; `packBodyOutsideMm`.
  - CORE skin union, DEEP mail and chevrons: `PLAN-pack-ridge-armour`. Here the ridge stays `k_primary` and a separate solid.
  - MERC's hanging lower end and straight top ledge, ISSUE 26-11-02-14 (c) for MERC and (d): they stay open.
  - Deleting undrawn pack code, ISSUE 26-11-02-13. Keep it apart.

## Current state

- `src/unbound/render/pack_ridge.hpp`: `packRidgeOutsideMm(suit, r, f, u)` is `packBodyOutsideMm` cut at the stow floor; `buildPackRidgeMesh(suit, chest_joint)`; carries the links ISSUE 26-10-20-07 and 26-11-02-14. Its `buildPackRidgeMesh` calls `buildPackSurfaceMesh` (`render/mount_mesh.hpp`, cell `k_pack_cell_mm` = 6 mm, nine grid shifts).
- `src/unbound/render/suit_mesh.cpp` end of `buildSuitMeshes`: the `k_backpack` slot is `buildPackRidgeMesh` then `buildArmSocketMesh` of every `armSockets(suit)`, every style. `strap_parts[2]` is the `k_backpack` part, row 7 of the strap casts onto it (`yokeArmour`, `shoulderStrap`).
- `src/unbound/animation/thruster_housing.hpp` `exhaustCarveMm(rays, p)`, `src/unbound/animation/thruster_firing.hpp` `suitExhaustRays(suit)`: every firable column. `suitExhaustRays` rebuilds its table per call, so cache it.
- `unbound/modelling/suit/body_proportions.hpp`: `torsoHalfForwardAt`, `bodyLandmarks`, `bodySilhouette`. The mesh undersuit is the core layer (`anatomyHost`, `unbound/modelling/suit/anatomy.hpp`), so the drawn back in mesh mode on the mirror plane is `-torsoHalfForwardAt(p, u)`, without `inflation / 2`.
- `unbound/modelling/suit/tube_arms.hpp` `k_tube_rows`: hand-set bases on the panel's side edges, tangent `{707, -707, 0}`. Read by `animation/tube_switch.cpp` and the tube tools only; no sim, net or server library depends on the target.
- Stows: `tubeStowKeyWith` seats every stow `k_stow_gap` behind `L.backpack_rear`, across the back, centred on `right = 0`.
- Socket boss: the pack body holds a boss under the socket on the light and medium, whose utility arm root is on the mirror plane. The heavy's roots stand on the yoke and have none.
- Tests: `src/unbound/render/pack_ridge_test.cc` (`PackRidgeTest`, `DrawnPackTest`), `src/unbound/render/suit_mesh_test.cc` `ThePackBaseIsTheRidgeThenTheSockets` with the default style, which is `k_scale_plates`. `k_backpack` is outside the envelope check (`envelopeHolds`).
- Issues touched: 26-11-02-14 narrows (the coder keeps the `\todo` link on `buildPackRidgeMesh`; the orchestrator rewrites the file to (c) for MERC and (d)). 26-10-19-02 and 26-10-20-07 keep their numbers until re-measured.

Reference values, hand-computed from the rows, not contract:

| | light | medium | heavy |
|---|---|---|---|
| stow floor `F` / `T = L.backpack_top` | 1010 / 1420 | 1131 / 1570 | 1211 / 1720 |
| back at `T` / at `F` (mm off the mirror line) | 110 / 81 | 125 / 95 | 160 / 117 |
| `L.backpack_rear` | -139 | -169 | -213 |
| ridge top half width | 65 | 82 | 101 |
| peak depth off the back | 39 | 55 | 67 |
| air behind a stow at floor height | 58 | 74 | 96 |

## Design

Modules: `render` (the ridge, the slot) and `modelling` (one table). New code stays in the existing `pack_ridge` leaf. New BUILD deps of `:pack_ridge`: `//src/unbound/animation:thruster_firing`, `//src/unbound/animation:thruster_housing`, `//src/unbound/animation:thruster_mount`, `//unbound/common:vec3`. `:pack_ridge_test` gains `//unbound/modelling:tube_arms`. No new package edge: render already reads animation.

The solid. With `p = suitGeometry(suit).body_proportions`, `L = bodyLandmarks(p)`, `F = stow_floor_up`, `T = L.backpack_top`, `t = k_pack_shell_mm`, `c = k_pack_cell_mm`:

- `x(u) = clamp((T - u) / (T - F), 0, 1)`.
- Half width `W(u) = W_t (1 - x / 2)`, `W_t = k_spine_ridge_width_share * bodySilhouette(p).chest`.
- Back line `B(u) = b_T + (b_F - b_T) x`, `b_T = -torsoHalfForwardAt(p, T)`, `b_F = -torsoHalfForwardAt(p, F)`. Linear in `x`, because the integer profile would stair-step the surface.
- Rear line on the mirror plane: `τ = clamp((x - κ) / (1 - κ), 0, 1)`, `κ = k_spine_ridge_knee_share`, `R(u) = L.backpack_rear + (b_F - L.backpack_rear) τ² (3 - 2 τ)`. So the rear stays on the stows' plane down to the knee, then eases forward to the back at `F`.
- Buried front `f₀(u) = B(u) + k_spine_ridge_sink_mm`, depth `d(u) = f₀ - R`.
- Half ellipse `A = smax_t((hypot(r / W, (f₀ - f) / d) - 1) min(W, d), f - f₀)`, then the top `A' = smax_{2t}(A, u - T)`.
- Socket pedestal, only for an `armSockets(suit)` entry with `|root.right| < W_t`: `C = smax_t(packBodyOutsideMm(suit, r, f, u), max(|r| - w_b, (T - 2t) - u))`, `w_b = k_socket_radius_share[2] j + k_socket_radius_extra_mm[2] + t`, `j` the socket's joint radius. This is the body's own boss, clipped to the socket's width. Without such a socket (heavy) the term is absent.
- `V = smax_{2t}(smin_t(A', C), F - u)`.
- Final value: `V` where `V >= 2 c`; else `smax_{2t}(V, exhaustCarveMm(rays, p) + c)`. `smax` with `-infinity` is `V`. The early return keeps the CORE chest skin's finer grid affordable in the next plan.

`smin_k`, `smax_k` as `animation/pack_shell.hpp`. Evaluate at `|r|`. Cache per suit in a static array, as `cachedModel` in `pack_shell.cpp`: the rays and the row-derived values.

`spineRidgeBounds`: `packShellBounds(suit)` with `low[0] = -(W_t + 2 t)`, `high[0] = W_t + 2 t`, `high[1] = max(high[1], b_F + k_spine_ridge_sink_mm + t)`. `pack_ridge.hpp` then includes `src/unbound/animation/pack_shell.hpp` for `PackBounds`.

Tube roots. New rows, `right_tube`, every tube `base_tangent = {940, -342, 0}` (out along the back; the old `{707, -707, 0}` would drive the longer tube into the gun's pack-side face). `up`, `radius`, `base_flatten`, `rest_end` unchanged:

| suit, slot | old `base` | new `base` `(right, forward, up)` |
|---|---|---|
| light small | (127, -125, 1080) | (40, -78, 1080) |
| medium small | (136, -153, 1200) | (50, -92, 1200) |
| medium medium | (147, -153, 1475) | (75, -110, 1475) |
| heavy small | (151, -195, 1280) | (60, -115, 1280) |
| heavy medium | (204, -195, 1635) | (95, -146, 1635) |

The rule behind the table: `right` the smallest multiple of 5 at or past `W(up)`, `forward = -torsoHalfForwardAt(p, up) + 8`. On MERC the tube starts behind the panel and still leaves near the panel's side.

The slot, `buildSuitMeshes`: base `style.armour == k_faceted_plates ? buildPackRidgeMesh(suit, chest_joint) : buildSpineRidgeMesh(suit, chest_joint)`, then the sockets as today.

Straps: for `style.armour != k_faceted_plates`, set `strap_parts[2] = strap_parts[0]` before `PartContext` is built, so row 7 lands on the chest at the same height. MERC keeps `K`. CORE has no armour, so only DEEP changes.

Numbers (engineering choices, in `pack_ridge.hpp`, except the two table values):
- `k_spine_ridge_width_share = 0.35`, developer's choice.
- `k_spine_ridge_knee_share = 0.35`: the rear plane holds over the top third, so the ridge is deepest high up.
- `k_spine_ridge_sink_mm = 18.0`: three `k_pack_cell_mm`, buried past bending between chest and abdomen, thick enough for surface nets at the tip.
- `8` mm tube root sink and the tangent `{940, -342, 0}`: engineering, in `tube_arms.hpp`'s table comment.

### Public API sketch

```cpp
// src/unbound/render/pack_ridge.hpp

/// \brief The spine ridge's top half width as a share of `bodySilhouette(p).chest`.
inline constexpr double k_spine_ridge_width_share = 0.35;
/// \brief The share of the ridge's height, from the top, over which its rear stays on the pack's
///   rear plane.
inline constexpr double k_spine_ridge_knee_share = 0.35;
/// \brief How far (mm) the ridge's flat front lies inside the back.
inline constexpr double k_spine_ridge_sink_mm = 18.0;

/// \brief The half width (mm) of the spine ridge of `suit` at body-frame height `up`:
///   `W_t (1 - x / 2)`, `W_t = k_spine_ridge_width_share * bodySilhouette(p).chest`, `x =
///   clamp((T - up) / (T - F), 0, 1)`, `T = L.backpack_top`, `F = stow_floor_up`. So `W_t` at and
///   above `T`, half of it at and below `F`, linear between. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeHalfWidthMm(suit::SuitType suit, double up);

/// \brief The `forward` (mm) of the spine ridge's rear on the mirror plane at height `up`:
///   `L.backpack_rear` for `x <= k_spine_ridge_knee_share`, then eased by `τ² (3 - 2 τ)`, `τ = (x -
///   κ) / (1 - κ)`, to the core back `-torsoHalfForwardAt(p, F)` at `x = 1`. Never decreases as
///   `up` falls; never behind `L.backpack_rear`. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeRearMm(suit::SuitType suit, double up);

/// \brief Signed value of the spine ridge of `suit` at body-frame point `(r, f, u)` (mm): negative
///   inside; a bound, not an exact distance: do not hand it to `surfaceHit`.
/// \pre `suit` valid.
/// \detail A half-ellipse section down the back, width `spineRidgeHalfWidthMm`, rear
///   `spineRidgeRearMm`, flat front `k_spine_ridge_sink_mm` inside the back, joined on the light
///   and medium to the socket's boss of `packBodyOutsideMm` at the ridge's top, cut at the stow
///   floor, carved by every firable column plus one `k_pack_cell_mm`. Consequences, with `t =
///   k_pack_shell_mm`, `T`, `F` as above:
///   - `value(r) == value(-r)` exactly;
///   - every point below `F` is outside;
///   - every point with `|r| >= W_t + t` is outside (the back shows either side);
///   - every point behind `L.backpack_rear` and below `T - 3 t` is outside (the stows' plane);
///   - every point with `exhaustCarveMm(suitExhaustRays(suit), p) > -k_pack_cell_mm` is outside;
///   - `(0, spineRidgeRearMm(suit, u) + 1, u)` is inside for `F + 3 t <= u <= T - 3 t`, except
///     within a column's rounded rim (`exhaustCarveMm(...) > -(k_pack_cell_mm + 2 t)` there);
///   - `(0, -torsoHalfForwardAt(p, u) + 1, u)`, one millimetre inside the core back, is inside for
///     the same heights and exception: no gap between the ridge and the back;
///   - with a socket root on the ridge (light, medium) the socket's cup bottom `root + (0,
///     k_socket_sink_mm, -k_socket_depth_share[0] j)` is inside. Pure, deterministic.
[[nodiscard]] double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The axis-aligned box the spine ridge of `suit` lies in: no point outside it is inside
///   `spineRidgeOutsideMm`, and it is mirror symmetric (`low[0] == -high[0]`). Pure.
/// \pre `suit` valid.
[[nodiscard]] PackBounds spineRidgeBounds(suit::SuitType suit);

/// \brief The spine ridge of `suit` in the chest bone's frame (rest joint `chest_joint`):
///   `buildPackSurfaceMesh` of `spineRidgeOutsideMm` over `spineRidgeBounds(suit)` with its low
///   `up` set to the stow floor less two `k_pack_cell_mm`. Every vertex `k_primary`; closed,
///   non-empty, deterministic; outward; no vertex below the floor less `k_pack_cell_mm` in the
///   body frame; every vertex within one cell of the zero set; at most `k_suit_mesh_vertex_max`
///   vertices; at rest every vertex at least `k_stow_gap - 1 mm` from every stow solid of
///   `armLayoutStows(suit)` and each solid's mirror image in `x`, and outside every firable column.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildSpineRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

// unbound/modelling/suit/tube_arms.hpp, TubeArmGeometry
/// \detail `base` is the root on the back against the spine ridge's flank, `base_tangent` the
///   direction the tube leaves it in, ... (`radius`, `base_flatten`, `rest_end` as they are).
// k_tube_rows \detail: "The tube bases sit on the back against the spine ridge's flank at the
//   slot's stow height: `right` the smallest multiple of 5 at or past the ridge's half width
//   there, `forward` 8 mm inside the core back, leaving out along the back. The rest ends stay
//   beside the back, below and behind." The stretch figure re-measured.

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract:
//  `k_backpack`: base `buildPackRidgeMesh(suit, chest_joint)` with `style.armour ==
//    k_faceted_plates`, else `buildSpineRidgeMesh(suit, chest_joint)`; then the sockets. The floor,
//    stow and column clauses hold for either ridge.
//  `k_yoke`: with `style.armour == k_faceted_plates` strap row 7 lands on the pack part's top
//    face; else `strap_parts`' third entry is the core chest, so row 7 lands on the back at the
//    same height. Both above the stow floor.

// src/unbound/render/thruster_root.hpp, thrusterRoots: "no sample's centre lies inside the drawn
//    ridge" names `packRidgeOutsideMm` and `spineRidgeOutsideMm`.
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `unbound/modelling/suit/tube_arms.hpp` | `//unbound/modelling:tube_arms` | 124 (78 tests) of 1089 labels |
| `render/pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 27 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 25 |
| `render/thruster_root.hpp` | `//src/unbound/render:thruster_root` | 20 |

`tube_arms.hpp` is the only wide header: a data-and-comment edit, a commit of its own (step 2). Expected size: `tube_arms.hpp`; `pack_ridge.{hpp,cpp}`, `pack_ridge_test.cc`; `render/BUILD.bazel`; `suit_mesh.{hpp,cpp}`, `suit_mesh_test.cc`; `thruster_root.hpp`, `thruster_root_test.cc`; `tools/scene_viewer/scenes/pack_shell_a_views.sh`. 11 files, two modules, about 110 coder turns.

## Acceptance criteria

Each for every suit:
- CORE and DEEP: the `k_backpack` base is `buildSpineRidgeMesh` then the sockets, armour empty.
- MERC: every suit mesh is unchanged, vertex for vertex.
- The ridge's widest vertex lies within `W_t + t` of the mirror plane; no ridge vertex behind `L.backpack_rear` below `T - 3 t`.
- Every point on the mirror plane just inside the core back, over the ridge's height, is inside the ridge, so the lower end meets the back.
- The spine mesh keeps the stow, column and floor clauses of the `k_backpack` contract.
- Every `k_tube_rows` root keeps the table's rule against `spineRidgeHalfWidthMm` and the core back; the left tube stays the mirror.
- No stow, swing, hand-over, take-over key or `rest_end` differs from before.
- DEEP's straps end at the unchanged height, seated on the chest, keeping the torso clearance clause.
- `bazel build //...`, `tools/run_tests.sh` and the three merge gates pass; no tube test is relaxed.

## Test contract

- `spineRidgeHalfWidthMm`: `W_t` at and above `T`, half at and below `F`, midpoint between; strictly narrower below than above within `(F, T)`.
- `spineRidgeRearMm`: equal to `L.backpack_rear` from `T` down to the knee; monotone not decreasing as `up` falls; equal to the core back at `F`.
- `spineRidgeOutsideMm`, on a grid over `spineRidgeBounds` grown by a margin, every suit: each consequence in the Doxygen as one test. Boundary heights `F`, `F + 3 t`, `T - 3 t`, `T`. On the light and medium the socket's cup bottom is inside; the heavy's roots lie outside the ridge. No grid point outside `spineRidgeBounds` is inside.
- `spineRidgeBounds`: mirror symmetric.
- `buildSpineRidgeMesh`, every suit: closed, outward, unit normals, `k_primary`, vertex cap, two builds identical, within one cell of the zero set, floor, stow gap, firable columns (as the `PackRidgeTest` mesh tests).
- `k_tube_rows`, in `pack_ridge_test.cc`: for every suit, slot and side, `w <= |base.right| < w + 5`, `w = spineRidgeHalfWidthMm(suit, base.up)`; `base.forward` strictly in front of the core back and within 10 mm of it; left mirror holds. Rule, not literals.
- `buildSuitMeshes`: the `k_backpack` clause per faction and suit (`DrawnPackTest`, `ThePackBaseIsTheRidgeThenTheSockets`); MERC's slot equals `buildPackRidgeMesh` plus sockets; DEEP's strap row 7 seated on the chest and yoke union; every existing strap test still passes.
- `thrusterRoots`: no trunk sample's centre inside the spine ridge, every suit.
- A precondition violation (invalid `suit`) is undefined and not tested.
- Smoke: `tools/scene_viewer/scenes/pack_shell_a_views.sh generated/sv/pack-ridge-shape/views` after `bazel build //tools/scene_viewer`; `//tests/render_sim:suit_mesh_step_world_test` keeps asserting the `k_backpack` draw has more vertices than its sockets.
- Do not test: the three `k_spine_ridge_*` constants' values, the table's literal numbers, the reference table above, triangle counts.

## Playtest steps

- P-REN-58 `./play`, team CORE then DEEP, each suit, no guns then full loadout, third person from behind at 3 m, 1280x720 and 1920x1080. Correct: a narrow rounded mass down the upper spine, bare back either side, fading out above the thruster roots; tubes grow from beside it; the utility arm rises from its top on the light and medium. Wrong: a square edge, a gap between ridge and back from the exact side view, a tube root floating or buried in the ridge, a stowed gun through the ridge. Over-corrected: a thin fin, or a ridge you cannot find at 5 m. Known: the low stow hangs from its tubes with air behind it, and the ridge is still `k_primary` until the armour plan lands.
- P-REN-59 Same suits, switch weapons through every slot, watching the tubes from behind and the side. Correct: tubes run out along the back and round the gun's end. Wrong: a tube visibly crossing the ridge, or popping through the torso while swinging. Over-corrected: tubes so slack they read as hanging cables at rest.
- P-REN-60 Team MERC, each suit, from behind at 3 m, then side. Correct: panel as before, tubes leaving near its side edges. Wrong: a tube leaving through the panel's middle.

## Sequencing

1. `pack_ridge`: the three constants, `spineRidgeHalfWidthMm`, `spineRidgeRearMm`, `spineRidgeOutsideMm`, `spineRidgeBounds`, `buildSpineRidgeMesh`, BUILD deps, tests. Nothing draws it yet. Builds alone.
2. `tube_arms.hpp`: rows, comments, the rule test in `pack_ridge_test.cc`, its BUILD dep. Run `//src/unbound/animation:tube_switch_test` with `--test_output=all`, update the stretch figure in the table comment, and report the new `[measured]` tube clearances in the handoff for ISSUE 26-10-19-02. Commit alone: it invalidates 124 targets. Builds alone; MERC, CORE and DEEP all still draw the panel, tubes start behind it.
3. `suit_mesh`: the slot, the strap's third part, contract, tests. `thruster_root`: Doxygen, test. `pack_shell_a_views.sh`: its Correct and Wrong lines for ridge and panel. Shoot the smoke scenes and compare with `generated/sv/pack-ridge-cut/views/`.

Runs before `PLAN-pack-ridge-armour`. Serial with any plan touching `suit_mesh.*`. Disjoint from `PLAN-wrist-laser-reload`.

## Out of scope / follow-ups

- `PLAN-pack-ridge-armour`: CORE skin, DEEP mail, spine chevrons.
- ISSUE 26-11-02-13, deletion of undrawn pack code. Note for it: `packBodyOutsideMm` stays a flame obstacle after this plan although CORE and DEEP no longer draw most of it. Directions it blocks stay unfirable; harmless, and a candidate there.
- The `stow_seat` field comment says stows sit `k_stow_gap` behind it, while `tubeStowKeyWith` seats them behind `backpack_rear`. Stale comment, untouched here; worth an issue.
- MERC's panel: ISSUE 26-11-02-14 (c), (d) stay open.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render and presentation data only; no sim library depends on `tube_arms`).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
