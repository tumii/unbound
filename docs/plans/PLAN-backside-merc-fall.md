# PLAN-backside-merc-fall: MERC's pack panel ends in the ridge's fall, its mains rooted in it

Status: ready
Pair: normal (recommended: one function's composition quoted verbatim from the probe, plus contract and doc changes in `render`; the developer decides)
Backlog source: docs/backlog/final-backside-redesign.md (series step 6 of 9, part b): "The ridge ends at the lower stow bottom, going steeply but smoothly back to zero depth."; "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float."
Concept sources: `guidance/unbound - armors - public summary.csv` row "general,build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere". No deviation or under-playtest file touches the pack.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

MERC's pack panel stops at the stow floor in a hanging edge today, and its main thruster stilts start just under it in the air. Below the floor the panel gets the same steep, smooth fall into the back as the CORE and DEEP spine ridge, across the panel's full bottom width. The lower end then meets the back, and every MERC main root sits inside the fall, so nothing floats ("panel follows the rules"). The stilt's stow clearance gets a contract and a test again (ISSUE 26-11-24-20).

## Decided with the developer

- MERC keeps its pack panel. Its lower end follows the ridge's rules: a steep, smooth fall below the stow floor, and the main roots embed in it.
- The fall spans the panel's full bottom half width (`packSpinePart(suit)`'s bottom half width: light 140, medium 140, heavy 152 mm), not the spine foot's 52/67 mm (developer, merc-fall planning session, after probe merc-fall-1).
- The panel's front relief above the floor (26–31 mm off the drawn back up to the abdomen joint) stays. It belongs to the flame obstacle in `animation/pack_shell` and keeps a backswinging thigh clear. The fall closes the lower end from below, so from the side the relief reads as a recess, not a hanging end (developer, same session).
- MERC's main roots stay the faction-independent `thrusterRoots` points; MERC keeps the straight stilt (one frustum from the root to the orb centre).
- The foot-look findings of `PLAN-backside-main-roots` (ISSUE 26-11-24-16, -17, -18, -19) belong to `PLAN-backside-thruster-fields` (developer, same session).

## Scope

- In:
  1. `packRidgeOutsideMm` unites the panel cut at the floor with a fall below it, the spine foot's formula at the panel's bottom width, carved by the firable columns and the chest orbs' cavities, then clipped.
  2. `buildPackRidgeMesh`'s grid reaches the fall.
  3. The MERC stilt clauses in `thrusterRoots`' Doxygen (root inside the drawn pack, the stilt leaving it, clear of the small stows and of other orbs) replace the trunk-against-panel clause.
  4. The pack slot's below-the-floor clause in `suit_mesh.hpp` names MERC's ridge too.
- Out (follow-ups):
  - The panel's top ledge (ISSUE 26-11-02-14 (d)).
  - Filling the front recess.
  - The flame obstacle (`packBodyOutsideMm` stays untouched, so firing rules do not move).
  - MERC's stilt shape or radius; the foot look on CORE and DEEP (thruster-fields).
  - Tubes against the stilts on the switch paths (ISSUE 26-11-23-08).
  - Stilts against the medium-slot stows: not measured; the medium slot sits more than 300 mm above the stilts.

## Current state

Cited from the code at 4eacbc6 / 7cd4809 and probes merc-fall-1, merc-fall-2.

- `src/unbound/render/pack_ridge.hpp` / `.cpp`:
  - `packRidgeOutsideMm(suit, r, f, u) = smax_{2t}(packBodyOutsideMm(suit, r, f, u), F - u)` (`t = k_pack_shell_mm`, `F = stow_floor_up`). Its Doxygen promises:
    - value ≥ the pack body's everywhere;
    - every point below the floor outside;
    - exactly the body's value 3t above the floor.
  - `buildPackRidgeMesh` meshes it over `packShellBounds(suit)` with the low `up` at `F - 2 k_pack_cell_mm`.
  - The CORE/DEEP spine ridge's foot is the private `footOutsideMm(model, suit, r, f, u)` of the cached `SpineModel` (`floor_up`, `fall_height`, `back_at_floor`, `rear`, `rays`):

    ```
    smax_{2t}(|r| - W, behind)
    smax_t(·, u - F)
    max(·, B - u, f - front)
    then smax_{2t} with exhaustCarveMm(rays, (|r|, f, u)) + cell
    ```

    `behind = (rear(u) - f) / sqrt(1 + rear'²)`, `front = b_F + k_spine_ridge_sink_mm`, `W = k_spine_foot_half_width_mm[suit]`. `spineRidgeOutsideMm` unites it by `smin_{2t}` and clips with `max(·, B - u, min(P - f, F + 2t - u))`.
- `src/unbound/animation/pack_shell.hpp`:
  - `packSpinePart(suit)` gives the panel's spine box: rear face at `L.backpack_rear`, bottom half width `taper_bottom_half_right`, or `half_extents.right` when that is 0. Measured bottom half widths: light 140, medium 140, heavy 152.
  - Below `P.abdomen_joint_up` the panel's front stays at the pack's landmark front, behind the drawn back (`packBodyOutsideMm` Doxygen).
  - The body's cut columns have radius `ρc = k_pod_outlet_radius_share R + k_thruster_exhaust_margin + k_pack_carve_extra_mm`, the same radius `suitExhaustRays` gives every ray (`animation/thruster_firing.hpp`). The body cavity is `R + k_pack_orb_gap_mm` around every chest orb.
- Measured (merc-fall-1):

  | suit | floor `F` | panel front at `F + 3` | drawn back | panel ends at `|x|` ≈ | air gap at `F + 2` |
  |---|---|---|---|---|---|
  | light | 1010 | -110.8 | -91.5 | 130–140 | 28.5 mm |
  | medium | 1131 | -134.8 | -116.0 | 130–140 | 26.25 mm |
  | heavy | 1211 | -174.8 | -148.0 | 160 | 30.75 mm |

  ISSUE 26-11-02-14 (c) says 14 to 26. Below `F` there is no solid. The MERC main roots sit outside the panel by 6.06 to 32.81 (heavy front row inside the body). The stilts leave the panel at once: they hang under it.
- `src/unbound/render/entity_effects.cpp` (`addThrusters`, `k_orb`, mesh model): a main pod draws a sphere of `k_thruster_stilt_root_radius_mm` (16) at the root and one frustum from the root to the orb centre, radius 16 to `k_thruster_stilt_tip_radius_mm` (10) (`render/thruster_stalk.hpp`).
- `src/unbound/render/thruster_root.hpp`, `thrusterRoots` Doxygen: "no sample's centre lies inside the pack panel (`packRidgeOutsideMm`)" for every trunk. No clause covers the stilt (ISSUE 26-11-24-20).
- `src/unbound/render/suit_mesh.hpp:407`, the `k_backpack` slot: "No vertex of the slot lies below `stow_floor_up` less `k_pack_cell_mm` … except the spine ridge's (`k_scale_plates`), none of which lies below `spineRidgeBottomMm(suit)` less `k_pack_cell_mm`". Tests:
  - `pack_ridge_test.cc` `DrawnPackTest.ThePackSlotHoldsItsStylesRidgeThenTheSocketsAndNothingBelowTheFloor`;
  - `PackRidgeTest.EveryPointBelowTheFloorIsOutside`, `ThreeWallsAboveTheFloorTheRidgeIsExactlyTheBodyAndHasAnInside`, `NeverBelowTheBodysValueSoNoOutsidePointComesIn`, `NoVertexLiesACellBelowTheFloorAndTheRidgeStandsAboveIt`.
- Issues:
  - ISSUE 26-11-02-14 (c) closes: the orchestrator rewrites the issue to (d) only; the code link at `buildPackRidgeMesh` stays.
  - ISSUE 26-11-24-20 closes: the coder deletes the file and its links, if any.

## Design

All in `src/unbound/render/`. No new dependency edge: `pack_ridge` already depends on `animation:pack_shell`, `animation:thruster_firing` and `animation:thruster_housing`. No sim, wire, map or thread change; `packBodyOutsideMm` (the flame obstacle) is untouched, so firing and clearance tables do not move.

### Measured rule (probes)

| Probe | BASE | Variant chosen |
|---|---|---|
| merc-fall-1 | 1608add | `W_PANEL` |
| merc-fall-2 | 7cd4809 | `R1REPRO_W_PANEL_k2t` (the same rule, reproduced exactly) |

The paths are `generated/probe/merc-fall-<n>/`. The implementation is that rule, plus the clip below. Sanity: the shipped light root `(27,-107,1005)` and bottom 981 reproduced; today's gap 26–31 mm.

Results per main stilt, right twin (values of the probe's composition):

| suit | role | root value | surface leaves at step (of 64) | axis after exit ≥ | small-stow clearance | other-orb clearance |
|---|---|---|---|---|---|---|
| light | `main_lower` | -5.35 | 18 | +2.27 | 18.80 | 45.21 |
| medium | `main_lower` | -8.21 | 13 | | 29.52 | 36.76 |
| medium | `main_upper` | -6.87 | 27 | | 18.77 | 44.59 |
| heavy | `main_lower` | -9.82 | 12 | | 58.53 | 47.87 |
| heavy | `main_lower_outer` | -6.69 | 11 | | 59.64 | 31.31 |
| heavy | `main_rear` | -6.24 | 17 | | 4.17 | 32.66 |
| heavy | `main_upper` | -6.85 | 23 | | 13.13 | 32.33 |

- On every row but the heavy `main_upper`, the stilt's surface stays outside after it leaves (≥ +0.49).
- The heavy `main_upper` stilt's surface touches the pack again by 1.88 mm at step 26, at (125, -210, 1189). That is the concave corner between the panel's floor and the fall's rear, which today's panel already nearly touches (+0.52). Neither a softer blend nor a narrower fall removes it (merc-fall-2). Its axis stays about 11.7 outside, so the contract bounds the axis there, not the surface.
- New solid (fall points outside today's panel): to every stow solid ≥ 7.00 mm (need ≥ `k_stow_gap - 1` = 4); to every orb surface ≥ 12.97 mm (medium; need ≥ `k_pack_orb_gap_mm` = 3).
- Air gap between pack and drawn back, at `F - 5` and `F - H/2`: 0 on every suit (today: no solid there). At `F + 2` (the recess, accepted): light 31.5, medium 16.75, heavy 17.5.
- Thighs: at the glutes' `x` the fall's rear lies inside the drawn glute (light `x = 77`, `u = 980`: glute surface -110, fall rear about -94; probe main-roots-1). The fall adds no clash a backswinging thigh does not already have with the glute.

The clip added below (`max(P - f, carve)` under `F + 2t`) only raises values. So every root value and every stilt and fall clearance above can only grow, except that points inside a firable column become outside, which no root and no stilt-axis sample is (roots measured at carve ≤ -33 mm in main-roots-1).

### The composition (`pack_ridge.cpp`)

1. Generalise the private `footOutsideMm` to take its half width: `fallOutsideMm(model, half_width, r, f, u)` with today's body. `spineRidgeOutsideMm` calls it with `k_spine_foot_half_width_mm[suit]`, bit-identical to today.
2. Add the private `panelFallOutsideMm(model, suit, r, f, u)`:
   - `fallOutsideMm(model, w_b, r, f, u)`, with `w_b` the panel's bottom half width: `packSpinePart(suit).taper_bottom_half_right`, or `half_extents.right` when that is 0, in mm.
   - When that value is below `2 k_pack_cell_mm` (the branch in which the carve applied), raise it to `smax_{2t}(·, H)`, `H = max over the chest orbs (thrusterBone == k_chest, both sides) of (R_i + k_pack_orb_gap_mm - |(r, f, u) - c_i|)` with the signed `r`.

   This is the probe's `mercFall` exactly.
3. `packRidgeOutsideMm(suit, r, f, u)`:

   ```
   value = smin_{2t}(smax_{2t}(packBodyOutsideMm(suit, r, f, u), F - u),
                     panelFallOutsideMm(model, suit, r, f, u))
   value = max(value, B - u, min(max(P - f, exhaustCarveMm(rays, (|r|, f, u))), F + 2t - u))
   ```

   `B = spineRidgeBottomMm(suit)`, `P = L.backpack_rear`, `rays = suitExhaustRays(suit)` (the model's).
   - The last term keeps everything behind the rear plane and inside a firable column outside below `F + 2t`, which the union's blend could otherwise fill.
   - At and above `F + 2t` that term is at most `-t ≤` the body's value, so there the value is the union's.
4. `buildPackRidgeMesh`: the grid is `packShellBounds(suit)` with:
   - its low `up` at `B - 2 k_pack_cell_mm` (was `F - 2 k_pack_cell_mm`);
   - its high `forward` at least `b_F + k_spine_ridge_sink_mm + k_pack_shell_mm` (the fall's front; light -63 against the panel box's -93);
   - its `|right|` at least `w_b + 2 k_pack_shell_mm`.

### Public API sketch

`src/unbound/render/pack_ridge.hpp` (changed):

```cpp
/// \brief Signed value of the drawn pack ridge of `suit` (MERC's panel) at body-frame point `(r,
///   f, u)` (mm): negative inside; a bound, not an exact distance: do not hand it to `surfaceHit`.
/// \pre `suit` valid.
/// \detail With `t = k_pack_shell_mm`, `F = suitGeometry(suit).stow_floor_up`, `B =
///   spineRidgeBottomMm(suit)`, `P = L.backpack_rear`, `w_b` the bottom half width of
///   `packSpinePart(suit)` (`taper_bottom_half_right`, or `half_extents.right` when that is 0):
///   the panel `smax_{2t}(packBodyOutsideMm(suit, r, f, u), F - u)` united by `smin_{2t}` with the
///   fall, then `max(·, B - u, min(max(P - f, exhaustCarveMm(suitExhaustRays(suit), (|r|, f, u))),
///   F + 2t - u))`. The fall is the spine foot's solid (`spineRidgeOutsideMm`'s foot: under the
///   floor, rear on `spineRidgeRearMm(suit, u, 0)`, front `k_spine_ridge_sink_mm` inside the core
///   back, cut at `B`, carved by every firable column plus one `k_pack_cell_mm`) at half width
///   `w_b`, also carved by every chest orb's cavity `R + k_pack_orb_gap_mm`. So below the floor the
///   panel's lower end turns down in a steep, smooth fall into the back across its full width.
///   Consequences:
///   - `value(r) == value(-r)` exactly; deterministic;
///   - every point below `B` is outside;
///   - every point below `F + 2t` behind `P`, and every point below `F + 2t` with
///     `exhaustCarveMm(...) > 0`, is outside;
///   - for `u >= F + 3t`, the value equals `packBodyOutsideMm` wherever that is at most `u - F -
///     2t` (every inside point among them) and is positive elsewhere: above three walls over the
///     floor the drawn solid is exactly the pack body's, and each of the body's cuts and exhaust
///     clearances holds there;
///   - for `u <= F - t`, every point with `|r| >= w_b + t` is outside (at the floor itself the
///     union's blend may move the cut face of a cowl by about a millimetre);
///   - the fall is solid: for every `u` in `[B + t, F - t]` and `|r| <= w_b - 2t` the point `(r,
///     spineRidgeRearMm(suit, u, 0) + 1, u)` is inside, unless a firable column or a chest orb's
///     cavity reaches it (`exhaustCarveMm > -(k_pack_cell_mm + 2t)` or within `R + g + 2t` of a
///     chest orb's centre there);
///   - every point within `R + k_pack_orb_gap_mm` of a chest orb's centre is outside.
///   Pure.
[[nodiscard]] double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The ridge of `suit` in the chest bone's frame (rest joint `chest_joint`):
///   `buildPackSurfaceMesh` (render/mount_mesh.hpp) of `packRidgeOutsideMm` over
///   `packShellBounds(suit)` with its low `up` set to `spineRidgeBottomMm(suit)` less two
///   `k_pack_cell_mm`, its high `forward` raised to at least `b_F + k_spine_ridge_sink_mm +
///   k_pack_shell_mm` and its `|right|` to at least `w_b + 2 k_pack_shell_mm`. Every vertex
///   `k_primary`; closed, non-empty, deterministic; no vertex below `spineRidgeBottomMm(suit)` less
///   `k_pack_cell_mm` in the body frame; some vertex below `F - k_pack_shell_mm` (the fall is
///   drawn); every vertex within one cell of the zero set; at most `k_suit_mesh_vertex_max`
///   vertices; at rest every vertex at least `k_stow_gap - 1 mm` from every stow solid and its
///   mirror, and outside every firable column.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-07 Pack ridge look: shading streaks, dark on dark
/// \todo ISSUE 26-11-02-14 MERC's pack panel keeps a hanging lower end and a straight top ledge
[[nodiscard]] EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint);
```

`src/unbound/render/thruster_root.hpp`, `thrusterRoots` Doxygen. Replace the clause "no sample's centre lies inside the pack panel (`packRidgeOutsideMm`, render/pack_ridge.hpp); on every trunk but a main's …" with "on every trunk but a main's no sample's centre lies inside the spine ridge (`spineRidgeOutsideMm`), and on a main's every sample from index 3 on lies outside it (its root lies inside);", and add after the trunk clauses:

```cpp
///   The stilt of a main pod (MERC's drawing, `addThrusters` with `k_orb`) is the frustum from
///   `point` to `c`, radius `k_thruster_stilt_root_radius_mm` at `point` falling linearly to
///   `k_thruster_stilt_tip_radius_mm` at `c` (render/thruster_stalk.hpp); with `S(s) = point + s (c
///   - point)`, `ρ(s)` its radius and `v(s) = packRidgeOutsideMm(suit, S(s))`, at rest on every
///   suit:
///   - `point` lies inside the drawn pack: `v(0) < 0`;
///   - the stilt leaves it by its midpoint: some `s_e <= 1/2` has `v(s_e) >= ρ(s_e)`, and for
///     every `s >= s_e` the axis stays outside, `v(s) >= 0` (the surface may touch the pack's
///     underside again: as found, by up to 2 mm on the heavy's `k_main_upper`);
///   - its surface clears every solid of every `k_small`-carrier stow of `armLayoutStowsAt(suit,
///     F)`: box distance of `S(s)` at least `ρ(s)`;
///   - its surface clears every other pod's orb: `|S(s) - c_j| >= R_j + ρ(s)`.
```

`src/unbound/render/suit_mesh.hpp` (`k_backpack` clause, changed wording only): "No vertex of the slot lies below `suitGeometry(suit).stow_floor_up` less `k_pack_cell_mm` in the body frame, except the ridge's (`k_scale_plates`: the spine ridge; `k_faceted_plates`: the pack ridge with its fall), none of which lies below `spineRidgeBottomMm(suit)` less `k_pack_cell_mm`."

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 47 |
| `thruster_root.hpp` (Doxygen only) | `//src/unbound/render:thruster_root` | 25 |
| `suit_mesh.hpp` (Doxygen only) | `//src/unbound/render:suit_mesh` | 40 |

All in `render`; no header most of the tree includes.

Size:
- source files: `pack_ridge.hpp`, `pack_ridge.cpp`, `thruster_root.hpp`, `suit_mesh.hpp`, and the issue file deleted;
- tests (the tester's): `pack_ridge_test.cc`, `thruster_root_test.cc`;
- 4 source files, one module, about 40–60 coder turns.

### Derived data

- The MERC pack mesh is built at start-up; nothing on disk.
- No hold table, map, kernel hash or snapshot version.
- The flame clearance tables are unchanged (`packBodyOutsideMm` untouched).
- Relation margins set by the new numbers:
  - stilt against small stows: heavy `main_rear` 4.17;
  - stilt against other orbs: 31.31;
  - fall against stows: 7.00 (need 4);
  - fall against orbs: 12.97 (need 3);
  - stilt exit step: 27 of 64 (need ≤ 32, medium `main_upper`);
  - stilt axis after exit: about +11.7 at its worst (heavy `main_upper`).
- The MERC mesh's vertex count grows by the fall's surface: not measured against `k_suit_mesh_vertex_max` (32000). The existing mesh clause tests it.

## Acceptance criteria

1. `pack_ridge.cpp`:
   - `spineRidgeOutsideMm` is unchanged in value: its foot is `fallOutsideMm(model, k_spine_foot_half_width_mm[suit], ...)`, bit-identical; the existing spine ridge tests pass unchanged.
   - `packRidgeOutsideMm` is the composition of Design step 3.
   - `buildPackRidgeMesh` uses the grid of Design step 4.
2. `packRidgeOutsideMm`'s and `buildPackRidgeMesh`'s Doxygen read as the sketch; the stale "every point below the floor is outside" and "value ≥ the pack body's everywhere" are gone.
3. `thrusterRoots`' Doxygen carries the stilt clauses and no trunk-against-panel clause. `suit_mesh.hpp`'s slot clause names both ridges.
4. `thruster_root_test` asserts every stilt clause on every suit. `pack_ridge_test` asserts every `packRidgeOutsideMm` and `buildPackRidgeMesh` consequence.
5. `docs/issues/low-26-11-24-20-merc-stilt-stow-clearance-untested.md` is deleted, with no remaining link.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`packRidgeOutsideMm`, every suit (light, medium, heavy):
- Mirror exact.
- Deterministic.
- Below `B` outside (a grid over the bounds at `B - 0.5` and below).
- Behind `P` below `F + 2t` outside.
- At points on firable-column axes below `F + 2t` (the rays of `suitExhaustRays` sampled beyond the outlet), outside.
- For `u >= F + 3t` over the pack grid: where `packBodyOutsideMm <= u - F - 2t` the values are equal, else positive; at least one inside point exists.
- For `u <= F - t`, every point with `|r| >= w_b + t` is outside.
- The fall-solid clause on a grid of `u` in `[B + t, F - t]`, `|r| <= w_b - 2t`, with its carve and cavity exceptions.
- Every point within `R + k_pack_orb_gap_mm` of a chest orb's centre is outside (sampled on spheres of radius `R + g - 1`).
- Must not test:
  - the fall's exact width or `w_b`'s value (read it from `packSpinePart`);
  - the blend constants;
  - the gap numbers.

`buildPackRidgeMesh`, every suit:
- Closed, outward, unit normals, `k_primary`, at most `k_suit_mesh_vertex_max`, two builds identical.
- No vertex below `B - k_pack_cell_mm`; some vertex below `F - k_pack_shell_mm`.
- Every vertex within one cell of the zero set.
- Every vertex at least `k_stow_gap - 1 mm` from every stow solid and its mirror.
- Every vertex outside every firable column.

`thrusterRoots` stilt clauses, every main pod on every suit (both twins):
- `v(0) < 0`.
- Exit at `s_e <= 1/2` with `v(s_e) >= ρ(s_e)`; axis `v(s) >= 0` for every sampled `s >= s_e` (at least 64 steps).
- Box distance to every solid of every small-carrier stow at least `ρ(s)`.
- `|S(s) - c_j| >= R_j + ρ(s)` for every other pod `j`.
- Must not test the stilt radii's values or the measured margins as literals.

The pack slot (`DrawnPackTest`): for `k_faceted_plates`, no vertex below `spineRidgeBottomMm - k_pack_cell_mm`, and the slot is `buildPackRidgeMesh` then the sockets as before.

Smoke: for each suit, build the MERC suit meshes (`buildSuitMeshes` with the MERC faction style) and check:
- the pack slot has a vertex below the stow floor less one shell wall;
- every MERC main root lies inside `packRidgeOutsideMm`;
- each stilt's surface lies outside it at the stilt's midpoint.

## Playtest steps

P-REN-125 `./play`, team MERC, each suit, full loadout (both stows filled), third person at 1280x720 and 1920x1080: from behind at 3 m, from the exact side at 3 m, a quarter view from below at 2 m; idle, then jet down, back and to each side.
- Correct:
  - the panel's lower edge turns down in a short steep curve into the back across its whole width, with no hanging end;
  - every main stilt starts inside that curve;
  - no stilt passes through a stowed gun or another orb.
- Accepted: a recess between the panel's front and the back above the curve (side view); the heavy's outer upper stilt running close under the panel's corner.
- Wrong:
  - a stilt starting in the air or below the curve;
  - the curve touching an orb or a stowed gun;
  - a step or ledge where the panel meets the curve;
  - flames cut off or clipping the curve.
- Over-corrected: the curve reads as a second plate or a skirt, or reaches down between the main orbs.

## Sequencing

1. `pack_ridge.cpp`: rename `footOutsideMm` to `fallOutsideMm` with a half-width parameter, and make `spineRidgeOutsideMm` pass `k_spine_foot_half_width_mm[suit]`. Builds; nothing changes.
2. `pack_ridge.{hpp,cpp}`: `panelFallOutsideMm`, the new `packRidgeOutsideMm`, the mesh grid of `buildPackRidgeMesh`, and both Doxygen blocks. Builds. `pack_ridge_test`'s old below-the-floor clauses fail until the tester's round.
3. `thruster_root.hpp`: the stilt clauses replace the panel clause. `suit_mesh.hpp`: the slot clause. Delete the ISSUE 26-11-24-20 file and grep for links (there are none in code today). Builds.
4. Look at MERC in `./play` or the scene viewer on each suit; hand off.

No coder step touches tests or merges. This plan must not run in parallel with `PLAN-backside-anvil` or `PLAN-backside-shoulder-waist-roots` (both edit `pack_ridge`).

On landing, the orchestrator:
- rewrites ISSUE 26-11-02-14 to (d) only and retitles its code link;
- adds P-REN-125;
- adds MERC's fall to `docs/status/presentation.md`'s pack sentence.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (merc-fall-1 BASE 1608add, merc-fall-2 BASE 7cd4809, sanity passed); derived data listed.
- [x] Playtest ID P-REN-125 is free; issue IDs exist; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; one module; four source files.
- [x] Simulation invariants untouched (render only; the flame obstacle unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
