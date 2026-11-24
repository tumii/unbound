# PLAN-backside-ridge: the deep back ridge the stows lie on

Status: ready
Pair: low (one rule in one leaf file plus doc contracts; every number and every Doxygen sentence is written below; no sim, wire or threading change)
Backlog source: docs/backlog/final-backside-redesign.md (series step 3 of 9): "The back-ridge shall be increased in depth (i.e., go further towards the backside) so that the back-stow slots lie directly ontop of it (a few mm overlap are accepted in edge cases)"; "The ridge ends at the lower stow bottom, going steeply but smoothly back to zero depth."
Concept sources: `guidance/unbound - armors - public summary.csv` row "general,build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The stowed guns of CORE and DEEP suits lie on the spine ridge along their whole height instead of hanging off their tubes with air behind them. Today the ridge's rear leaves the stow plane below the top 35 % of its height, so the small stows float 50 to 70 mm behind it. The ridge now keeps its rear on the stow plane down to the stow floor and then ends in a short, steep, smooth fall into the back. It becomes the bed the backside redesign builds on: tube roots, main roots and shoulder arms are embedded in it by the later plans.

## Scope

- In:
  - The spine ridge's rear (`render/pack_ridge`): on the pack's rear plane (`L.backpack_rear`, plus DEEP's inset) from its top down to the stow floor `F`, then a smoothstep fall to the core back at `F` over `H = (back_F - L.backpack_rear) / 2` below `F`; the ridge ends at `F - H` instead of `F`.
  - Every consumer's bounds and contract follow: CORE's chest skin (`render/core_muscle`), DEEP's slot (`render/suit_mesh` `k_backpack` clause), the seat walk.
  - Closing ISSUE 26-11-02-18 as accepted (developer decision: with the stows lying on it, the ridge reads as the stow bed).
- Out (decided with the developer; each has its own plan):
  - The ridge's outline (plan-view width): the light and medium foot for two main trunks and the medium's goblet corners go to `PLAN-backside-main-roots`; the heavy's anvil to `PLAN-backside-anvil`; the shoulder ridge arms to `PLAN-backside-shoulder-waist-roots`. `spineRidgeHalfWidthMm` does not change here.
  - MERC: its pack panel's rear already lies on the stow plane down to `F` (the pack box's rear face is `L.backpack_rear`, `unbound/modelling/suit/body_proportions.hpp:208`); its lower-end fall goes to `PLAN-backside-main-roots`. `buildPackRidgeMesh` and `packRidgeOutsideMm` do not change.
  - Moving any root, tube or orb; the stow rule (`unbound/modelling/suit/tube_arms.hpp`); the stow floor (`suitGeometry(suit).stow_floor_up`).

## Current state

- `src/unbound/render/pack_ridge.hpp/.cpp` (target `//src/unbound/render:pack_ridge`):
  - `spineRidgeRearMm(suit, up, rear_inset_mm)`: `L.backpack_rear + inset` for `x <= k_spine_ridge_knee_share` (0.35), then eased by `τ² (3 - 2τ)` to the core back `-torsoHalfForwardAt(p, F)` at `x = 1`, with `x = clamp((T - up) / (T - F), 0, 1)`. In the `.cpp`: `spineRear(model, x, inset)`, `SpineModel{floor_up, top_up, top_half_width, back_at_top, back_at_floor, rear, pedestal_half_width, rays}`.
  - `spineRidgeOutsideMm`: half-ellipse section (half width `spineRidgeHalfWidthMm`, rear `spineRear`, flat front `k_spine_ridge_sink_mm` = 18 inside the back line), then `smoothMax(solid, floor_up - u, 2t)` (the cut at `F`), then the column carve. Below `F`, `x` clamps to 1, so the half width is `W_t / 2` and the front is `back_at_floor + 18`.
  - `buildSpineRidgeMesh` sets the surface-net bounds' low `up` to `F - 2 k_pack_cell_mm` (`pack_ridge.cpp:187`).
  - `spineRidgeRearSeat` walks from behind; nullopt below the floor.
  - `\todo ISSUE 26-11-02-18` on `buildSpineRidgeMesh` (`pack_ridge.hpp:150`), the only code link of that issue.
- `src/unbound/render/core_muscle.cpp:383-391`: on the ridge-carrying chest part the bounds' low `up` is `stow_floor_up - 2 cell`; `core_muscle.hpp:433` states it.
- `src/unbound/render/suit_mesh.hpp:403-405` (`k_backpack` clause): "No vertex of the slot, ridge or socket, lies below `suitGeometry(suit).stow_floor_up` less `k_pack_cell_mm` in the body frame."
- `src/unbound/render/suit_mesh.cpp:2876`: DEEP (`k_scale_plates`) draws `buildSpineRidgeMesh(suit, chest_joint, I)` with `I = k_plate_seat_gap + 3 * plate_thickness` when `abdomen_chevrons > 0`, else 0; CORE unions `spineRidgeOutsideMm` into its chest skin (`core_muscle.cpp:206`); MERC draws `buildPackRidgeMesh`.
- Stows (`tube_arms.hpp` `tubeStowKey`): every stow's most forward corner lies `k_stow_gap` (5 mm) behind `L.backpack_rear`; the small slot's lowest corner `k_stow_gap` above `F`; `stow_right` 0, so every stow lies across the ridge.
- Landmarks (probe backside-ridge-1, BASE 1027cbe, unchanged by this plan):

| suit | T (`L.backpack_top`) | F (`stow_floor_up`) | rear plane | core back at F | ridge half width at F / T |
|---|---|---|---|---|---|
| light | 1420 | 1010 | -139 | -81 | 32.4 / 64.8 |
| medium | 1570 | 1131 | -169 | -95 | 41.1 / 82.3 |
| heavy | 1720 | 1211 | -213 | -117 | 50.8 / 101.5 |

- `docs/issues/low-26-11-02-18-decide-ridge-unfindable-light-medium.md`: closed by this plan. ISSUE 26-10-20-07 and 26-11-02-14 stay open (MERC panel and shading; not touched).

## Design

One module subtree (`src/unbound/render`), no new dependency edge, no new file.

### The rule

With `F = suitGeometry(suit).stow_floor_up`, `P = L.backpack_rear + rear_inset_mm`, `b_F = -torsoHalfForwardAt(p, F)` (the core back at `F`), `D = b_F - L.backpack_rear` and `H = k_spine_ridge_fall_share * D`, `k_spine_ridge_fall_share = 0.5`:

- `rear(u) = P` for `u >= F`;
- `rear(u) = P + (b_F - P) s(τ)`, `τ = clamp((F - u) / H, 0, 1)`, `s(τ) = τ² (3 - 2τ)`, for `u < F`; so `rear = b_F` at and below `F - H`;
- the ridge's solid is cut at `F - H` (the `smoothMax(solid, (F - H) - u, 2t)` that replaces the cut at `F`), so every point below `F - H` is outside;
- half width, front line, crown, socket boss, column carve: unchanged.

`H` does not depend on the inset, so DEEP's ridge ends at the same height as the plain one. Source of `k_spine_ridge_fall_share`: the backlog's "steeply but smoothly", engineering. Over the fall the rear moves forward `2H` while it drops `H` (smoothstep mean slope 2, steepest 3), so the ridge's underside faces the main orbs below it.

Numbers (probe backside-ridge-1, phase B):

| suit | D | H | ridge bottom `F - H` | lowest mesh vertex | rear meets the drawn back |
|---|---|---|---|---|---|
| light | 58 | 29 | 981 | F - 26.8 | between F - 20 and F - 25 |
| medium | 74 | 37 | 1094 | F - 34.8 | between F - 20 and F - 25 |
| heavy | 96 | 48 | 1163 | F - 45.7 | between F - 30 and F - 35 |

Below the height where the rear meets the drawn back (`-(torsoHalfForwardAt + inflation / 2)`), the rest of the fall lies inside the drawn body.

### Constants

- New in `pack_ridge.hpp`: `inline constexpr double k_spine_ridge_fall_share = 0.5;`
- Deleted: `k_spine_ridge_knee_share` (no other user: `grep -rn k_spine_ridge_knee_share src unbound tools tests` names only `pack_ridge.*` and `pack_ridge_test.cc`).

### Code changes

- `pack_ridge.cpp`: add `double fall_height` to `SpineModel` (set in `buildSpineModel` to `k_spine_ridge_fall_share * (back_at_floor - rear)`); `spineRear(model, up, inset)` takes the height, not the share (body as the rule above); `spineRidgeRearMm` and `spineRidgeOutsideMm` pass `u`; the cut becomes `(floor_up - fall_height) - u`; new `spineRidgeBottomMm`; `buildSpineRidgeMesh`'s low `up` becomes `spineRidgeBottomMm(suit) - 2 k_pack_cell_mm`; `spineRidgeBounds`' low `up` becomes `min(packShellBounds low, spineRidgeBottomMm(suit) - 2 k_pack_shell_mm)`. The probe patch `generated/probe/backside-ridge-1/probe.patch` (BASE 1027cbe) holds this rule, without the `spineRidgeBounds` line and the constant.
- `core_muscle.cpp:383-391`: the ridge bounds' low `up` is `spineRidgeBottomMm(suit) - 2 cell`.
- `buildPackRidgeMesh`, `packRidgeOutsideMm`: unchanged (MERC).

### Public API sketch

`src/unbound/render/pack_ridge.hpp` (only the changed and new declarations; the rest keeps its Doxygen):

```cpp
/// \brief The share of the spine ridge's depth at the stow floor, from the pack's rear plane to
///   the core back, over which its rear falls back to the core back below the floor
///   (engineering: a steep, smooth end).
inline constexpr double k_spine_ridge_fall_share = 0.5;

/// \brief The forward (mm) of the spine ridge's section rear on the mirror plane at height `up`:
///   `P = L.backpack_rear + rear_inset_mm` for `up >= F`; below `F`, `P + (b_F - P) s(τ)`, `s(τ) =
///   τ² (3 - 2 τ)`, `τ = clamp((F - up) / H, 0, 1)`, with `F = stow_floor_up`, `b_F =
///   -torsoHalfForwardAt(p, F)` the core back at `F`, `H = k_spine_ridge_fall_share (b_F -
///   L.backpack_rear)` (independent of the inset), `p` the suit's body proportions, `L =
///   bodyLandmarks(p)`. So the rear lies on the moved plane from above the top down to `F`, is
///   `b_F` at and below `F - H`, never decreases as `up` falls, and never lies behind the moved
///   plane. Above `c` on a suit without a socket on the ridge the crown scales the section's
///   depth (`spineRidgeOutsideMm`). Inset 0 is the plain ridge. Pure.
/// \pre `suit` valid; `0 <= rear_inset_mm < min(-torsoHalfForwardAt(p, T), b_F) +
///   k_spine_ridge_sink_mm - L.backpack_rear`, `T = L.backpack_top`, so the section keeps a
///   depth at the top and at `F`.
[[nodiscard]] double spineRidgeRearMm(suit::SuitType suit, double up, double rear_inset_mm = 0.0);

/// \brief The height (mm, body frame) the spine ridge of `suit` ends at: `F - H`, `F` and `H`
///   as `spineRidgeRearMm`. Strictly below `F`; every point below it is outside
///   `spineRidgeOutsideMm` at every inset. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeBottomMm(suit::SuitType suit);
```

`spineRidgeOutsideMm` keeps its `\brief`, `\pre` and `\detail` paragraph with these edits:
- "cut at the stow floor" becomes "cut at `spineRidgeBottomMm`".
- The consequence "every point below `F` is outside" becomes "every point below `spineRidgeBottomMm(suit)` is outside".
- The consequence "`(0, spineRidgeRearMm(suit, u) + 1, u)` is inside for `F + 3 t <= u <= T - 3 t` (...) except within a column's rounded rim (...)" is replaced by: "on the mirror plane the ridge's actual rear stays within one shell wall of the rule: for `F - H / 2 <= u <= T - 3 t` (on a suit without a socket on the ridge up to `min(T - 3 t, c)`) and every legal inset, `spineRidgeRearSeat(suit, 0, u, rear_inset_mm)` exists and its `point[1]` lies in `[spineRidgeRearMm(suit, u, rear_inset_mm) - 0.01, spineRidgeRearMm(suit, u, rear_inset_mm) + k_pack_shell_mm]`. The lower bound holds by construction (the smooth cuts only remove solid); the upper bound is measured: the exhaust columns that rise just behind the pack's rear plane (the main orbs' upward clearance rays) carve the ridge to within one cell of that plane, and their rounded rim moves the rear forward by up to 6.4 mm at inset 0 and 0.02 mm at DEEP's inset."
- Why the old clause goes: on the medium and heavy every height of the old band lies within a column rim (`exhaustCarveMm > -(k_pack_cell_mm + 2 t)`), on the light 190 of 363, so the clause checked nothing there (probe backside-ridge-2).
- The core-back consequence becomes: "`(0, -torsoHalfForwardAt(p, u) + 1, u)`, one millimetre inside the core back, is inside for `F - H / 2 <= u <= T - 3 t`, with the same exception: no gap between the ridge and the back (on every suit, crown included)". The parenthesis about the eased rear below `F + 4 t` passing the point by under 1 mm is deleted.
- The inset paragraph keeps its wording.

`spineRidgeBounds`: add "and its low `up` is at most `spineRidgeBottomMm(suit) - 2 k_pack_shell_mm`".

`buildSpineRidgeMesh`: "with its low `up` set to the stow floor less two `k_pack_cell_mm`" becomes "set to `spineRidgeBottomMm(suit)` less two `k_pack_cell_mm`"; "no vertex below the floor less `k_pack_cell_mm`" becomes "no vertex below `spineRidgeBottomMm(suit)` less `k_pack_cell_mm`". The stow-gap, column and envelope clauses stay. Delete the line `/// \todo ISSUE 26-11-02-18 ...`.

`spineRidgeRearSeat`: "below the floor" becomes "below `spineRidgeBottomMm(suit)`".

`spineRidgeHalfWidthMm`, `spineRidgeWholeSectionTopMm`, `packRidgeOutsideMm`, `buildPackRidgeMesh`: unchanged.

`src/unbound/render/core_muscle.hpp` (`buildCoreSkinPartMesh`): "on `k_chest` the bounds also hold `spineRidgeBounds(suit)` with its low `up` set to the stow floor less two cells" becomes "(...) set to `spineRidgeBottomMm(suit)` less two cells". The mirror-plane sentence ("On `k_chest` the mesh reaches the ridge's rear on the mirror plane: within one cell of `spineRidgeRearMm` at each height, outside a column's rounded rim, the ridge's own clause holds it inside.") becomes: "On `k_chest` the mesh reaches the ridge's rear on the mirror plane: for every height `u` with `F + 3 k_pack_shell_mm <= u <= spineRidgeWholeSectionTopMm(suit)` some vertex lies within one cell in each axis of `spineRidgeRearSeat(suit, 0, u, 0)`'s point (there the ridge stands more than `k_core_muscle_union_mm` behind the undersuit, so the skin's surface is the ridge's)."

`src/unbound/render/suit_mesh.hpp` `k_backpack` clause: "No vertex of the slot, ridge or socket, lies below `suitGeometry(suit).stow_floor_up` less `k_pack_cell_mm` in the body frame." becomes "No vertex of the slot lies below `suitGeometry(suit).stow_floor_up` less `k_pack_cell_mm` in the body frame, except the spine ridge's (`k_scale_plates`), none of which lies below `spineRidgeBottomMm(suit)` less `k_pack_cell_mm`."

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 47 |
| `render/core_muscle.hpp` (doc only) | `//src/unbound/render:core_muscle` | 44 |
| `render/suit_mesh.hpp` (doc only) | `//src/unbound/render:suit_mesh` | 40 |

No whole-tree header. Size: 5 source files (`pack_ridge.{hpp,cpp}`, `core_muscle.{hpp,cpp}`, `suit_mesh.hpp`) plus one issue file deleted, 1 module, about 25 coder turns. Tests that depend on the ridge (round 1 ran all 25): `//src/unbound/render:pack_ridge_test` (tagged manual and smoke: name it explicitly) and `:core_muscle_test` change; the other 23 passed on the probe patch unchanged.

### Derived data

- Relation margins (probe backside-ridge-1, phase A today, phase B this rule; light / medium / heavy):
  - stow gap, least distance from a ridge mesh vertex to a stow solid (promise `>= k_stow_gap - 1` = 4): 12.55 / 7.16 / 8.41 today, 6.41 / 7.03 / 6.97 after;
  - main and waist trunk centres outside the spine ridge (least `spineRidgeOutsideMm` over the rest trunk samples, promise `>= 0`, `render/thruster_root.hpp`): 15.17 / 21.29 / 27.89 today, 19.75 / 20.91 / 21.77 after;
  - ridge mesh to orbs (least vertex distance less the orb radius, main and waist): 86.9 / 111.2 / 138.4 today, 47.2 / 74.1 / 76.4 after;
  - firable columns (largest `exhaustCarveMm` at a ridge vertex, promise `<= 0`): -8.51 / -8.46 / -9.99 after;
  - mirror-plane rear against the rule (promise `[rear - 0.01, rear + k_pack_shell_mm]`, probe backside-ridge-3, BASE 1027cbe): seat less rear at most 6.19 / 6.35 / 5.75 at inset 0 (CORE), at most 0.02 / 0.00 / 0.00 at DEEP's inset (19 / 28 / 31 mm), never below 0, seat present at every height of the band. So on the centre line a stowed gun's forward corner lies 5 mm (`k_stow_gap`) plus up to 6.4 mm off a CORE ridge; the least vertex-to-stow distance above (6.4 / 7.0 / 7.0) is that gap;
  - ridge vertex count (max `k_suit_mesh_vertex_max` = 32000): 3716 / 4986 / 6478 today, 4310 / 5828 / 7826 after;
  - the small tube bases (`k_tube_rows`, beside the flank) sit closer to the deeper ridge: `spineRidgeOutsideMm` at the base centre 31.6 / 42.2 / 52.1 today, 9.9 / 12.6 / 13.3 after, still outside; the tube radius (14 / 16 / 18) now lets the tube's start touch the ridge's flank. That is the embedding `PLAN-backside-tube-roots` finishes; nothing asserts tube against ridge here. The medium-row bases are unchanged (their height lies on the plane today already).
- Kernel hash, snapshot version, hold tables, arm layouts, baked maps, `k_tube_rows` figures: none (presentation only; the stow rule and the floor do not change).
- Docs at merge (orchestrator): `docs/status/presentation.md` (the ridge sentence); `docs/PLAYTEST.md` P-REN-58 ("fading out above the thruster roots", "The low stow hangs from its tubes with air behind it", the "Known" clause naming ISSUE 26-11-02-18) and P-REN-61 (its "Known" clause naming ISSUE 26-11-02-18) are superseded by P-REN-123 below; MAP's `pack_ridge` line stays.

## Acceptance criteria

- `spineRidgeRearMm(suit, u) == L.backpack_rear` for every `u >= F` on every suit (`pack_ridge_test`).
- `spineRidgeRearMm(suit, u) == b_F` within 1e-9 for every `u <= spineRidgeBottomMm(suit)`, and `spineRidgeBottomMm(suit) == F - (b_F - L.backpack_rear) / 2` within 1e-9, on every suit.
- Every point below `spineRidgeBottomMm(suit)` is outside the spine ridge, and some point below `F` is inside, on every suit and every legal inset.
- `buildSpineRidgeMesh`: no vertex below `spineRidgeBottomMm(suit) - k_pack_cell_mm`; every vertex at least `k_stow_gap - 1` from every stow solid and its mirror; every vertex outside every firable column; closed; at most `k_suit_mesh_vertex_max`, on every suit (`pack_ridge_test`).
- `thrusterRoots`' trunk clauses (`thruster_root_test`, unchanged) pass: no trunk centre inside the spine ridge on any suit.
- DEEP's `k_backpack` slot has no vertex below `spineRidgeBottomMm(suit) - k_pack_cell_mm`; MERC's none below `F - k_pack_cell_mm` (`pack_ridge_test` `DrawnPackTest`).
- `k_spine_ridge_knee_share` no longer exists; `k_spine_ridge_fall_share == 0.5` is declared in `pack_ridge.hpp`.
- `docs/issues/low-26-11-02-18-decide-ridge-unfindable-light-medium.md` and the `ISSUE 26-11-02-18` line in `pack_ridge.hpp` are deleted; `python3 scripts/check_docs_refs.py --check` passes.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

Tester: `src/unbound/render/pack_ridge_test.cc` and `core_muscle_test.cc`, from the headers above. Do not pin `H`, `D`, `F` or vertex counts as literals; derive them from `bodyLandmarks`, `torsoHalfForwardAt` and `suitGeometry` as the Doxygen does.

`spineRidgeRearMm(suit, u, inset)`, for every suit, inset 0 and each legal inset (`legalInsets`):
- above the top, at `T`, between `T` and `F`, at `F`: exactly `L.backpack_rear + inset`;
- just below `F` (`F - 1`): strictly greater (further forward) than the plane, and less than `b_F`;
- at `F - H/2`: the smoothstep's midpoint, `(P + b_F) / 2` within 1e-9;
- at `F - H` and `F - H - 50`: `b_F` within 1e-9, the same for every inset;
- monotone: never decreases as `u` falls (1 mm steps from `T + 20` to `F - H - 20`), never behind the moved plane.

`spineRidgeBottomMm(suit)`: equals `F - k_spine_ridge_fall_share (b_F - L.backpack_rear)` within 1e-9; strictly below `F`.

`spineRidgeOutsideMm`:
- below the bottom: every grid point with `u < spineRidgeBottomMm(suit)` outside, and at `spineRidgeBottomMm - 0.01` across the bounds, at every inset;
- between the bottom and `F`: some point inside on the mirror plane (the fall exists);
- the plane clause (behind `L.backpack_rear + inset` and below `T - 3t`: outside) holds at every height, the fall included;
- mirror-plane rear: for every suit, inset 0 and each legal inset, every 1 mm from `ceil(F - H/2)` to `T - 3t` (heavy: to `min(T - 3t, c)`), the seat exists and `rear - 0.01 <= seat.point[1] <= rear + k_pack_shell_mm`; one height outside the band on each side is not asserted. This replaces `OneMillimetreInsideTheRearIsInsideBetweenTheBoundaryHeights` and `OnTheMirrorPlaneTheSeatIsTheRearOnTheZeroSet`'s 1 mm closeness (their rim skip checked nothing on the medium and heavy);
- just below the crown (heavy, `u = floor(c) - 1`): every point at `|r| = spineRidgeHalfWidthMm(suit, u) + 1` outside, and the mirror-plane seat within the band above (replaces the inside-at-`rear + 1` half of `JustBelowTheCrownTheSolidHasTheSectionsWidthAndRear`, whose search for a height outside every rim runs down to `F` on the heavy);
- core-back point inside for `F - H/2 <= u <= T - 3t` outside a column rim, with `checked > 0`;
- mirror symmetry, determinism, the wall past `W_t + t`, the carve, the bounds, the crown and socket clauses: as today;
- the inset grid test (`TheInsetRidgeKeepsThePlainConsequencesOnEveryGridPoint`): its "below the floor" check becomes "below `spineRidgeBottomMm`".

`buildSpineRidgeMesh` (inset 0 and the legal insets): no vertex below `spineRidgeBottomMm - k_pack_cell_mm` (replaces "a cell below the floor"); every other mesh clause as today.

`spineRidgeRearSeat`: nullopt at `spineRidgeBottomMm - 1` (replaces `floor - 1`); at `F - 1` on the mirror plane it has a value.

Delete the tests that pin the old profile: the knee test (`TheRearStaysOnThePacksRearPlaneFromTheTopDownToTheKnee`), `TheRearReachesTheCoreBackAtTheFloor` (replaced by the bottom case above), `TheInsetMovesTheTopPlaneAndLeavesTheFloorsValue` (now: the inset moves the rear down to `F`, leaves the value at and below the bottom), `BelowTheNoGapBandThePointInsideTheBackMissesTheRearByUnderAMillimetre`.

`DrawnPackTest.ThePackSlotHoldsItsStylesRidgeThenTheSocketsAndNothingBelowTheFloor`: the floor bound per faction as the `k_backpack` clause states (DEEP: the ridge bottom; MERC and CORE's sockets: `F`).

`core_muscle_test` `TheChestMeshReachesTheRidgesRearOnTheMirrorPlane`: every 2 mm from `F + 3 k_pack_shell_mm` to `spineRidgeWholeSectionTopMm(suit)`, some chest skin vertex within `coreSkinCellMm` in each axis of the inset-0 mirror-plane seat's point; no column-rim skip; every suit.

Must not be tested: the value of `k_spine_ridge_fall_share`, the literal heights or depths in the tables above, vertex counts other than the maximum, the margins in "Derived data".

Smoke: `//src/unbound/render:suit_mesh_test` and `//tests/render_sim:suit_mesh_step_world_test` build every faction and suit with the new ridge (they pass unchanged on the probe patch).

## Playtest steps

- P-REN-123 `./play`, team CORE then DEEP, each suit, full loadout (both stows filled), third person, 1280x720: from behind at 3 m, from the exact side at 3 m, and a quarter view from below at 2 m. Correct: both stowed guns lie on the ridge along their whole height; below the low stow the ridge ends in a short steep rounded fall into the back, above the main thrusters; no air between a stowed gun and the ridge from the side. Wrong: a gun floating off the ridge, the ridge poking through a gun, a ledge or step at the fall, the ridge's end touching an orb. Over-corrected: a slab that reads as a backpack, or the fall reaching down between the main orbs.

## Sequencing

1. `pack_ridge.{hpp,cpp}`: the constant swap, `SpineModel::fall_height`, `spineRear` by height, the cut at the bottom, `spineRidgeBottomMm`, the bounds' low and the mesh bounds; the Doxygen of the API sketch; delete the ISSUE 26-11-02-18 `\todo` line and `docs/issues/low-26-11-02-18-decide-ridge-unfindable-light-medium.md`. The tree builds; `pack_ridge_test` and `core_muscle_test` fail only in the tests the test contract replaces or deletes (the tester's); every other test passes (probe backside-ridge-1 ran all 25 dependents).
2. `core_muscle.cpp` bounds and `core_muscle.hpp` sentence; `suit_mesh.hpp` `k_backpack` sentence. Green build.

Disjoint from every plan not touching `render/pack_ridge`, `render/core_muscle` or `render/suit_mesh.hpp`; `PLAN-backside-anvil` and `PLAN-backside-main-roots` come after it.

## Out of scope / follow-ups

- `PLAN-backside-anvil` (next), `PLAN-backside-tube-roots`, `PLAN-backside-main-roots` (foot, MERC fall), `PLAN-backside-shoulder-waist-roots`, `PLAN-backside-thruster-fields`, `PLAN-backside-handover`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe results with passed sanity lines: `generated/probe/backside-ridge-1/` (rule, margins, the 25 dependent tests), `-2/` (column rims on the mirror plane), `-3/` (seat offset), all BASE 1027cbe; sanity: landmarks equal probe backside-1, today's rear reaches the core back at `F`, today's stow margin >= 4, rounds 2 and 3 reproduce round 1's margins. Fixes made by the prober: includes and one BUILD dep in the probe test only; none moves a number.
- [x] Playtest ID P-REN-123 is the next free; issue 26-11-02-18 exists; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no whole-tree header; fits the size limit.
- [x] Simulation invariants hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
