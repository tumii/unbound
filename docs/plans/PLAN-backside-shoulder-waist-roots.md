# PLAN-backside-shoulder-waist-roots: shoulder roots in the ridge's top corners, the heavy's waist between the stows

Status: ready (Amendment 1, for the same coder on its branch, after the first round's smoke findings)
Pair: normal (recommended: the rules are fixed by probe and quoted; thin margins on two relations, all measured)
Backlog source: docs/backlog/final-backside-redesign.md (series step 7 of 9): "the heavy's waist thrusters originate from between the stows, closer to the front (towards the player model)"; "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float. The shoulder thrusters get an extended ridge where they can originate from"; the sketches (shoulder trunks leaving the ridge's top corners up and outward; the heavy's waist trunks leaving the ridge's flanks between the two stow rows, straight out to the side).
Concept sources: `guidance/unbound - armors - public summary.csv` row "general,build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere". No deviation or under-playtest file touches these roots.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Precondition: `PLAN-backside-anvil` has landed. The heavy's shoulder corner is the anvil's. This plan generalises the anvil's private term into the ridge's "top extension".

## Goal

The shoulder thrusters' trunks grow out of the spine ridge's top corners instead of the bare yoke:
- light and medium: a short ridge arm, a horn of trunk thickness, leads into each trunk;
- heavy: the anvil's outer rear corner.

The heavy's waist trunks leave the ridge's flanks between the small and the medium stow rows, in front of the stow plane, straight out to the side. Every thruster root then sits in the ridge, as the backlog asks ("nothing shall float"). MERC's pack gets the same top extensions, so its straight stilts root in them too.

## Decided

Developer decisions, from the draft and the main-roots and merc-fall sessions:
- Shoulder roots sit on ridge arms extended from the ridge's top corners; on the heavy, on the anvil's corners.
- Heavy waist roots sit on the ridge's flanks between the small and the medium stow rows, near the back, with the trunks heading out to the side.
- Every root is embedded in the ridge; nothing floats.
- MERC's root embedding follows the ridge's rules ("panel follows the rules").
- The anvil comes before this plan.

Planner decisions, made while the developer was unattended. Each is measured and chosen by a decision rule fixed before the probe ran:
- **Arm.** A light and medium arm is a round bar of the trunk radius (25 mm). It runs from inside the ridge's top corner toward the shoulder orb, ending at `0.75 |J.right|` (today's shoulder cast target) or where it would enter a firable column, whichever comes first.
  - Measured: the columns stop it at 9% (light) and 8% (medium) of its length, so it is a short horn.
  - A 33 mm arm left the medium's arm 3.78 mm from a stow (needs 4).
  - An unclipped arm was cut by a shoulder column, so the light's trunk re-entered it.
- **Shoulder root.** Where the line from the corner toward the orb leaves the ridge (with the arm or anvil), sunk `k_root_sink_mm`. The trunk leaves along that line.
- **Heavy shoulder corner.** The anvil's rear corner (`P + 3t` deep): at the anvil's depth middle, the trunk touched the pad by 0.49 mm.
- **Heavy waist root.** At mid-height between the small stows' top and the medium stows' bottom, one trunk radius in front of the waist orb, on the ridge's flank. The trunk leaves straight out and uses the mains' arrival reach cap (35 mm). Uncapped, it entered the disc launcher's stow by up to 15.4 mm on the forward jet, at every forward offset tried.
- **MERC.** `packRidgeOutsideMm` unites the same top extension (the arms on the light and medium, the anvil on the heavy). This extends the anvil plan's "CORE and DEEP only" to MERC, because MERC's new shoulder roots would otherwise float 35–104 mm off its pack. As a side effect, MERC's heavy sockets sit on the anvil too.

## Scope

- In:
  1. `pack_ridge`: the top extension (arms or anvil), its accessor `spineShoulderArm`, its union into `spineRidgeOutsideMm` and `packRidgeOutsideMm`, and the bounds.
  2. `thruster_root`: the shoulder rule; the waist rule with its arrival reach; removal of the cast and lane machinery.
  3. The Doxygen and trunk and stilt clauses.
- Out (follow-ups):
  - The shoulder and waist fields of fire and any firing extension: `PLAN-backside-thruster-fields`. Its trunks get re-measured there, as do the arms' column clips, which depend on today's columns.
  - Arm motion against the ridge's top (not measured; playtest).
  - The foot-look issues.

## Current state

Cited from the code at eba8daf and probes sw-1..4, re-read at 443f0d0 (`PLAN-backside-merc-fall` merged). Those probes ran on top of anvil-4's scratch anvil, which is `PLAN-backside-anvil`'s rule.

- `src/unbound/render/thruster_root.hpp` / `.cpp`:
  - `k_shoulder`: cast from the orb toward `(k_root_shoulder_share |J.right|, Y.forward, Y.up)` onto the drawn yoke and chest (`shoulderHit`, `castOnto`, `ridgeCastParts`, `render/surface_hit`). Lean tangent. Roots: light `(145, -64, 1476)`, medium `(200, -92, 1637)`, heavy `(245, -127, 1806)`. With the anvil the heavy's root lies inside it by 9.65 mm and its trunk runs through the pad.
  - `k_waist` (heavy): ranked among the ridge pods (mains included), lane `x_0 + k k_root_pitch_mm / 2`, cast at `k_ridge_root_up_mm` 1238. Root `(150, -117, 1231)`, under the small tube; its trunk comes within -20.79 mm of the small-slot tube (sw-1 TODAY; no clause covers it).
  - Constants `k_root_shoulder_share` 0.75, `k_ridge_root_up_mm`, `k_root_flank_gap_mm`, `k_root_pitch_mm`.
  - `ThrusterRoot::arrival_reach_mm` (`k_root_arrival_reach_mm` 35 on mains, `+inf` otherwise) is passed by `addThrusters` (`render/entity_effects`).
  - Trunk clauses (ahead, body, seat, ridge, stows, other orbs, pairs, light and medium bend). merc-fall dropped the trunk-against-pack-panel clause and added MERC stilt clauses for main pods only (the stilt from `point` to `c`, radius `q(s)`). MERC draws every non-heel pod as a stilt (`entity_effects.cpp` `addThrusters`, `ThrusterStyle::k_orb`), so its shoulder and waist stilts have no clause against the pack today; this plan's MERC stilt clauses cover them.
- `src/unbound/render/pack_ridge.cpp`, as landed at ab41770 (`PLAN-backside-anvil`):
  - `SpineModel::anvil`, a `std::optional<std::array<double, 3>>` (`X`, `U`, `G`);
  - `roundedBoxMm`;
  - `anvilOutsideMm`: the box `(-X, rear, top_up)`–`(X, G, U)` rounded `2t`, carved below `2 k_pack_cell_mm + 20` by columns plus a cell, and cut by the helmet sweep;
  - united by `smin_{2t}` after the plain ridge's clips.
  - The anvil's smoke check lives in `spine_anvil_test`.
- `src/unbound/render/pack_ridge.hpp` (ab41770), the landed clauses this plan's deltas below build on:
  - "every point with `|r| >= W_t + t` and `u <= T - 2 t` is outside", and on the anvil suit "`|r| >= X + t` or `u >= U + t`";
  - "every point behind `L.backpack_rear` and below `T - 3 t` is outside";
  - "every inside point at or above `T` has `helmetSweepOutsideMm >= k_neck_fillet_gap_mm`";
  - `spineRidgeRearSeat`'s anvil band `T + 2t <= u <= U - 2t`.
  - `packRidgeOutsideMm` (443f0d0): the panel `smax_{2t}(packBodyOutsideMm, F - u)` united by `smin_{2t}` with the fall (`panelFallOutsideMm`), then the hard clips `max(·, B - u, h, min(max(P - f, carve), F + 2t - u))`. Here `h = cavityDepthMm` is the largest `R + k_pack_orb_gap_mm - |p - c|` over the chest orbs, which are every pod with `thrusterBone == k_chest`: the mains, the shoulders and the waist. Above `F + 3t` the zero set equals `packBodyOutsideMm`'s outside the cavities.
- Geometry (sw-1):

  | suit | `T` | `W_t` | `P` | shoulder orb (right) | shoulder joint `|x|` | `0.75 |J.right|` |
  |---|---|---|---|---|---|---|
  | light | 1420 | 64.75 | -139 | (240, -180, 1555) | 175 | 131 |
  | medium | 1570 | 82.25 | -169 | (290, -225, 1730) | 235 | 176 |
  | heavy | 1720 | 101.5 | -213 | (360, -270, 1905) | 260 | (anvil `X` 288.35 already beyond) |

  Heavy waist orb `(290, -190, 1411)`. Heavy stows: small top 1429.8, medium bottom 1443.0.
- Issues: ISSUE 26-11-16-12's remaining half (the heavy shoulder trunk drawn through the pad) closes here; the coder deletes the file and its one remaining `\todo` link (`mount_mesh.hpp:80`, `buildArmPadMesh`; ab41770 has no link in `thruster_root.hpp`). Afterwards `grep -rn "26-11-16-12" src` prints nothing.

## Design

All in `src/unbound/render/`, plus the BUILD and dependency-rule lines named below. No sim, wire, map or thread change.
- `thruster_root` gains the BUILD dep `//src/unbound/animation:arm_layout`; the edge `render:thruster_root -> animation` is already allowed.
- `thruster_root` drops `:surface_hit` (no cast left). Delete the line `render:thruster_root -> render:surface_hit` from `scripts/dependency_rules.txt` if `scripts/dependency-graph.sh --check` reports it unused; keep it otherwise.

### Measured (probes)

| Probe | What it settled | Chosen variant |
|---|---|---|
| sw-1 | first arm, corner and waist candidates | — |
| sw-3 | arm clip, waist forward offset, MERC extension | `W2_r25_clip_f1` |
| sw-4 | waist stow contact and arrival cap | `reach=35 fwd=1.0` |

- BASE eba8daf, on top of `generated/probe/anvil-4/probe.patch`; the paths are `generated/probe/sw-<n>/`.
- Sanity:
  - today's roots and trunks reproduced (light and medium shoulder roots outside the ridge, the heavy's inside the anvil by 9.65, the waist at `(150, -117, 1231)`);
  - sw-3's `R1REPRO` equal to sw-1;
  - sw-4's uncapped waist equal to sw-3.
- sw-2 timed out on a probe bug (the arm recomputed per evaluation); sw-3 reran it with the arm memoised, every number unchanged.

Results, right twins (values of the probe's composition; points not yet rounded to whole mm):

| pod | root | tangent | exit / after | stow | orb | helmet | pad | ball | tube | bend (idle) |
|---|---|---|---|---|---|---|---|---|---|---|
| light shoulder | (77.4, -125.2, 1426.6) | (0.76, -0.26, 0.60) | 1 / +8.42 | 180.9 | 281.7 | 71.6 | 23.98 | 24.15 | 291.7 | 1.17 |
| medium shoulder | (95.0, -149.2, 1576.6) | (0.75, -0.29, 0.59) | 1 / +12.32 | 7.91 | | 87.7 | 44.18 | 42.17 | 59.69 | 1.38 |
| heavy shoulder | (277.0, -193.3, 1805.3) | (0.55, -0.51, 0.66) | 1 / +2.52 | 72.41 | | 176.1 | 16.13 | 14.53 | | 0.74 |
| heavy waist | (53.5, -165.0, 1436.4) | (1, 0, 0), reach 35 | 1 / +10.09 | 2.15 | 185.5 | | 344.7 | 350.0 | 88.35 | 0.46 |

Further values:
- Root depths inside the ridge: light -8.90, medium -9.31, heavy -8.30, waist -8.62.
- Body margins: light 40.55, medium 40.15, heavy 73.01, waist 21.54.
- Waist trunk: worst stow contact the disc launcher S (weapon 14) on the forward jet at about `(201, -192, 1424)`.
- Arms: light `K = (48.8, -115.5, 1404.0)` to `E = (66.0, -121.3, 1417.6)`, `s` 0.090 of 0.431; medium `K = (66.2, -138.0, 1554.0)` to `E = (83.7, -144.8, 1567.7)`, `s` 0.078 of 0.492.
- Arm solid, new points against stows, orbs and the helmet sweep: light 150.4 / 164.9 / 76.7, medium 8.21 / 209.6 / 93.5.
- MERC stilts (frustum root to orb centre, radius 16 to 10) against the panel plus top extension:
  - every root inside;
  - shoulder stilts leave by step 7–14 of 64, waist stilts by step 42–43 of 64;
  - every axis stays at least +12.08 outside after it leaves;
  - stows, orbs and helmet at least 15.74.

Rounding to whole mm moves a root by at most 0.87 mm. The thinnest margins it could eat are the waist's stow 2.15 and the heavy shoulder's after-exit 2.52; neither was re-measured rounded.

### The top extension (`pack_ridge.cpp`)

1. Rename the anvil's model field into a `TopExtension` variant in `SpineModel`. It holds either the anvil `(X, U, G)` (a suit with a socket off the ridge's top, as the anvil plan builds it) or an arm `(K, E)` (every other suit), plus the shoulder corner `K` in both cases.
2. The arm, built in `buildSpineModel`, with `t = k_pack_shell_mm`, `r_a = k_spine_arm_radius_mm`, `c` the right shoulder orb's centre (`suitThrusters`, `k_shoulder`, right side) and `J` the drawn right shoulder joint (`suitBody`, `k_shoulder_joint`, right):
   - `K = (W_t - 2t, (P + front_T) / 2, T - 2t)`, with `front_T = -torsoHalfForwardAt(p, T) + k_spine_ridge_sink_mm`.
   - `s_share = max(0, (k_spine_arm_reach_share |J.right| - K.right) / (c.right - K.right))`.
   - `s_clear` is the last `s` on the grid `0, 0.002, 0.004, …` (stopping before the first violation) with `exhaustCarveMm(rays, (|p.right|, p.forward, p.up)) <= -(k_pack_cell_mm + r_a)` at `p = K + s (c - K)`, for every grid `s` up to it.
   - `s = min(s_share, s_clear)`, `E = K + s (c - K)`; no arm solid when `s == 0`.
3. The heavy's corner: `K = (X - 2t, P + 3t, U - 2t)`.
4. `topExtensionOutsideMm(model, suit, r, f, u)`:
   - anvil: `anvilOutsideMm` as landed;
   - arm: capsule distance from `(|r|, f, u)` to the segment `K E` less `r_a`, then (below `2 k_pack_cell_mm + 20`) `smax_{2t}` with `exhaustCarveMm + k_pack_cell_mm` and `smax_{k_neck_fillet_cut_round_mm}` with `k_neck_fillet_gap_mm - helmetSweepOutsideMm` (the probe's `armOut`);
   - neither: `+inf`.
5. `spineRidgeOutsideMm`: `smin_{2t}(plain, topExtensionOutsideMm)` (the anvil plan's union, now for arms too).
6. `packRidgeOutsideMm`: on every suit, `value = smin_{2t}(smin_{2t}(panel, panelFallOutsideMm), topExtensionOutsideMm)`. The extension joins the smooth union before the hard clips (`cut`, `h`, the carve cap), which stay as landed. So every point within `R + k_pack_orb_gap_mm` of a chest orb's centre stays outside.
   - The probes' `mercCand` was `smin_{2t}(eba8daf's panel, extension)`, without the fall, the cavities or the carve cap. The numbers carry over to 443f0d0 unchanged:
     - every shoulder and waist root, stilt and extension point lies above `F + 3t` (lowest: the heavy waist orb at up 1411 against `F` 1211). There the panel's zero set is unchanged apart from the cavities.
     - the cavities only add outside;
     - every extension point is at least 100.81 mm from every orb's surface (anvil-4 `B3` `orb_least`; arms 164.9 and 209.6, sw-3). So no cavity and no `2t` blend reaches an extension or a root.
7. Bounds:
   - `spineRidgeBounds` covers the arm's capsule (`min/max` of `K`, `E` ± `r_a + 2t`, mirrored) as it covers the anvil;
   - `buildPackRidgeMesh`'s grid is grown to cover `spineRidgeBounds`'s extension box above `T - 2t`.

### The roots (`thruster_root.cpp`)

1. `k_shoulder`:
   - `K = spineShoulderArm(suit).corner` (right side), `a = unit(c - K)`;
   - `exit` the first point `K + s a` on the grid `s = 0, 0.25, 0.5, …` with `spineRidgeOutsideMm(suit, ·, 0) >= 0`;
   - `point = round(exit - k_root_sink_mm a)` (whole mm), `tangent = a`, `bone = k_chest`, `arrival_reach_mm = +inf`;
   - mirrored to the left twin.
2. `k_waist`:
   - `u_w` = the midpoint of `max` up over every solid of every `k_small`-carrier entry of `armLayoutStowsAt(suit, stow_floor_up)` and `min` up over every solid of every other entry (box corners);
   - `f_w = c.forward + k_thruster_stalk_radius_mm`;
   - `hit` the first point `(x, f_w, u_w)` with `spineRidgeOutsideMm < 0`, walking `x` from `c.right` down in 0.25 mm steps;
   - `point = round(hit - k_root_sink_mm (1, 0, 0))`, `tangent = (1, 0, 0)`, `bone = k_chest`, `arrival_reach_mm = k_root_arrival_reach_mm`;
   - mirrored.
3. Delete:
   - `shoulderHit`, `castOnto`, `ridgeCastParts`, `ridgeRank`, the waist branch of `ridgeRoot`;
   - the constants `k_root_shoulder_share` (moved to `pack_ridge.hpp` as `k_spine_arm_reach_share`), `k_ridge_root_up_mm`, `k_root_flank_gap_mm`, `k_root_pitch_mm`;
   - the BUILD dep `:surface_hit`.

   Keep `isRidgeThruster` (the clauses use it), `kneelessTangent` (inner main roots), heel roots.

### Public API sketch

`src/unbound/render/pack_ridge.hpp` (new):

```cpp
/// \brief A shoulder arm's reach: its end lies at `|right| = k_spine_arm_reach_share |J.right|`,
///   `J` the drawn shoulder joint, unless a firable column stops it first (engineering).
inline constexpr double k_spine_arm_reach_share = 0.75;
/// \brief A shoulder arm's radius (mm): the thruster trunk's, so the trunk leaves the arm's tip
///   at its own thickness (engineering, measured: 33 mm left a medium arm 3.78 mm off a stow).
inline constexpr double k_spine_arm_radius_mm = 25.0;

/// \brief Where a suit's right shoulder trunk leaves the ridge from: `corner` the point inside the
///   ridge's top corner the trunk's line starts at, `end` the shoulder arm's end (`end == corner`
///   without an arm: on a suit with the anvil, or when the columns leave no room).
struct SpineShoulderArm {
    std::array<double, 3> corner{};
    std::array<double, 3> end{};
};

/// \brief The right shoulder arm of `suit`, body frame at rest (the left is its mirror in `right`).
/// \pre `suit` valid.
/// \detail With `t = k_pack_shell_mm`, `W_t`, `T`, `P` as `spineRidgeHalfWidthMm`, `c` the right
///   `k_shoulder` orb's centre, `J` the drawn right shoulder joint:
///   - on a suit with the anvil (`X`, `U`, `G` as `spineRidgeOutsideMm`): `corner = (X - 2t, P +
///     3t, U - 2t)`, `end = corner`;
///   - otherwise `corner = (W_t - 2t, (P + front_T) / 2, T - 2t)`, `front_T = core back at T +
///     k_spine_ridge_sink_mm`, and `end = corner + s (c - corner)`, `s = min(s_share, s_clear)`,
///     `s_share = max(0, (k_spine_arm_reach_share |J.right| - corner.right) / (c.right -
///     corner.right))`, `s_clear` the last `s` of the grid `0, 0.002, …` up to which every grid
///     point's `exhaustCarveMm` (at `|right|`) is at most `-(k_pack_cell_mm +
///     k_spine_arm_radius_mm)`.
///   Consequences: `corner` lies inside `spineRidgeOutsideMm`; `end` lies on the segment from
///   `corner` toward `c`, no farther out than `k_spine_arm_reach_share |J.right|`; every point
///   within `k_spine_arm_radius_mm` of the segment `corner end` keeps `exhaustCarveMm <=
///   -k_pack_cell_mm`. Pure, cached per suit.
[[nodiscard]] SpineShoulderArm spineShoulderArm(suit::SuitType suit);
```

`spineRidgeOutsideMm` Doxygen, added consequences:
- On a suit without the anvil whose arm has `end != corner`, the arm (the capsule of `corner`–`end`, radius `k_spine_arm_radius_mm`, both sides) is united by `smin_{2t}`, carved like the anvil: every point on the segment `corner end` is inside.
- The landed helmet clause (every inside point at or above `T`) holds with the arms. The arm is cut by the sweep wherever it is evaluated (measured: the points the arm adds keep at least 76.7 mm from the sweep, sw-3 `ARM_SOLID`).
- The landed `|r| >= W_t + t` and `u <= T - 2t` clause holds outside the arm's capsule grown by `2t`. The arm reaches `|r| = W_t - 2t + 25` there, beyond `W_t + t`.
- The landed "behind `L.backpack_rear` and below `T - 3t`" clause holds everywhere, with no exception, through Amendment 1's hard rear cut. Without the cut, the light's capsule reaches 0.19 mm behind the rear plane at `T - 3t` (`K.forward - P = 23.5 < 25`, from `K = (48.8, -115.5, 1404.0)`, `P = -139`, `T = 1420`) and the blend fills up to `t/2` further.
- Why `2t`: `smin_{2t}` lowers a value by at most `(2t - |a - b|)² / (8t)`. With the arm term at least `2t` and the plain term `a >= 0`, that is at most `a² / (8t) <= a` for `a <= 8t`, so the point stays outside.

`packRidgeOutsideMm` Doxygen, added: the panel-and-fall union is united by `smin_{2t}` with the same top extension (anvil or arms) as `spineRidgeOutsideMm`, before the hard clips. Its consequences above `F + 3t` (equal to `packBodyOutsideMm`'s zero set) hold outside the extension's box grown by `2t`. Every other landed consequence stays: the cavity clause, below `B`, below `F + 2t` behind `P` or in a column, the fall's width and solidity.

`src/unbound/render/thruster_root.hpp`, `thrusterRoots` rules replaced for `k_shoulder` and `k_waist`:

```cpp
///   - `k_shoulder`: `bone == k_chest`, `arrival_reach_mm` `+inf`. With `A =
///     spineShoulderArm(suit)` (render/pack_ridge.hpp), `a = unit(c - A.corner)`: `point =
///     round(X - k_root_sink_mm a)`, `X` the first point `A.corner + s a`, `s = 0, 0.25, 0.5, …`
///     mm, with `spineRidgeOutsideMm(suit, X, 0) >= 0`; `tangent = a`. So the trunk leaves the
///     ridge's top corner (the arm's tip, the anvil's corner on the heavy) straight toward its orb;
///   - `k_waist` (the heavy): `bone == k_chest`, `arrival_reach_mm == k_root_arrival_reach_mm`.
///     With `u_w` midway between the highest corner of every solid of the `k_small`-carrier
///     entries of `armLayoutStowsAt(suit, F)` and the lowest corner of every solid of the other
///     entries, `f_w = c.forward + k_thruster_stalk_radius_mm`, `X` the first point `(x, f_w,
///     u_w)`, `x = c.right, c.right - 0.25, …`, with `spineRidgeOutsideMm(suit, X, 0) < 0`:
///     `point = round(X - k_root_sink_mm (1, 0, 0))`, `tangent = (1, 0, 0)` (straight out to its
///     side). So the root lies on the ridge's flank between the two stow rows, in front of the
///     stow plane;
```

Trunk clauses changed or added (every pod but a heel pod, idle and every allowed jet, with `thrusterStalk(..., arrival_reach_mm)`):
- The ridge clause as the anvil plan wrote it: root inside the ridge, then every sample from index 3 on outside. This now covers every main, every shoulder and the waist.
- New:
  - every sample's centre has `helmetSweepOutsideMm >= k_thruster_stalk_radius_mm`;
  - every sample's surface clears every arm socket's pad cone and root ball (`armSockets`, the pad profile of `buildArmPadMesh`, the ball of `joint_radius_mm` about the root);
  - on a ridge pod's or a shoulder's trunk, every sample's surface clears every resting tube arm (`tubeArm`, segment `base`–`rest_end`, radius `radius`).
- The stow clause now covers the shoulder trunks too.

MERC stilt clauses (now every pod but the heels):
- the root lies inside `packRidgeOutsideMm`;
- the stilt's surface leaves it by `s <= 1/2` on a main or shoulder pod and by `s <= 3/4` on the waist (as found: 43/64);
- its axis stays outside after;
- it clears the small stows, the other orbs and the helmet's sweep.

`k_root_arrival_reach_mm`'s `\brief`: "the longest arrival handle of a main or waist trunk (measured: the waist needs it to clear the small stows)".

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 47 |
| `thruster_root.hpp` | `//src/unbound/render:thruster_root` (deps: +`animation:arm_layout`, -`:surface_hit`) | 25 |
| `mount_mesh.hpp` (one `\todo` line removed) | `//src/unbound/render:mount_mesh` | 49 |

All in `render`. Size:
- source files: `pack_ridge.hpp`, `pack_ridge.cpp`, `thruster_root.hpp`, `thruster_root.cpp`, `mount_mesh.hpp`, `BUILD.bazel`, possibly `scripts/dependency_rules.txt`, and the issue file deleted;
- tests (the tester's): `pack_ridge_test.cc`, `thruster_root_test.cc`;
- about 80–120 coder turns.

### Derived data

- The CORE and DEEP chest meshes, the DEEP spine ridge and MERC's pack mesh grow slightly (arms) or by the anvil (MERC heavy), at start-up. Not measured for MERC's heavy pack; the vertex maximum test covers it.
- No disk data, kernel hash or snapshot.
- Margins:
  - waist stow 2.15, the waist's least bend radius 0.46 r;
  - heavy shoulder after-exit 2.52, pad 16.13, ball 14.53;
  - medium shoulder stow 7.91, arm solid stow 8.21;
  - MERC stilts ≥ 12.08 after exit, ≥ 15.74 clearances.

## Amendment 1 (after the first coder round)

For the same coder on branch `worktree-agent-a429779528da2e8f9`, on top of its commits ea64a68, 1736289 and f28efdc. Where this section and the sections above disagree, this one holds.

### Findings (orchestrator's smoke run on f28efdc)

1. `suit_mesh_test`, DEEP medium:
   - `EverySpineChevronVertexKeepsTheColumnsTheStowsAndTheOrbs`: chevron vertices 0.41 mm from a stow solid (promise 4 mm), and up to +0.97 inside a firable column;
   - `EverySpineChevronCellEnclosesAPositiveVolumeSeenFromOutside`: 4 open edges.
2. `pack_ridge_test`, MERC medium, `EveryRidgeVertexKeepsTheStowGap...`: a vertex 3.43 mm from a stow, at (-69, -170.6, 1551.5), behind `P`.
3. `pack_ridge_test`, `TheInsetMeshKeepsTheMeshClauses/0` (light, test inset): 2 vertices 0.35 mm past the moved rear plane.

### Cause

- The arm does not follow the rear plane:
  - DEEP's medium ridge is inset by `k_plate_seat_gap + 3 plate_thickness = 1 + 27 = 28` mm near the top, so its rear plane there is at `forward = -141`. The arm (`K.forward = -138`, radius 25), the shoulder root (`forward = -149.2`) and the trunk's exit (-151.9) all lie behind it, where the chevron grid's top seats ride onto the arm.
  - On MERC the `smin_{2t}` blend of the panel with the arm fills up to `t/2` behind the arm's surface, past `P` toward a stow.
- The tests excluded the arm's capsule grown by `t`. The blend reaches `2t`, the number this plan's Doxygen deltas use.

Moving the arm forward of DEEP's inset plane is impossible: the medium's flat front at the top lies at -107, so the capsule cannot sit 25 mm in front of -141.

### Decisions (probe sw-5: BASE f28efdc; the three changes below turned all four failures green and kept `suit_mesh_test`, `pack_ridge_fall_test`, `spine_anvil_test`, `thruster_root_test` and `core_muscle_test` green; the only new failure was the test pinning the old `spineRidgeWholeSectionTopMm`, which this amendment changes; `generated/probe/sw-5/`)

A1. **Hard rear cut near the arm** (`pack_ridge.cpp`). With `D(p)` the distance from `(|r|, f, u)` to the arm's segment `corner–end` and `P = L.backpack_rear` (`model.rear`, inset 0, for both functions):
- `armRearCut(p) = min(P - f, 2t - (D(p) - k_spine_arm_radius_mm))`, `-infinity` without an arm (anvil or none).
- `spineRidgeOutsideMm = max(smin_{2t}(plain, topExtension), armRearCut)`.
- `packRidgeOutsideMm`: right after its `smin_{2t}` with the top extension, `value = max(value, armRearCut)`, then the landed clips.
- So no point within `2t` of the arm's capsule lies behind `P` on any suit or faction. The cut only removes solid.
- Roots are unchanged: the shoulder exits lie in front of `P` (light -127.5 against -139, medium -151.9 against -169), so the root rule's walk never meets the cut.

A2. **The plain section ends below the arm's blend** (`spineRidgeWholeSectionTopMm`). On a suit with an arm the result is `min(old, min(corner.up, end.up) - k_spine_arm_radius_mm - 2t)`:
- light: 1396 → 1363;
- medium: 1546 → 1513;
- heavy: unchanged, 1618.5.

Effects:
- DEEP's medium chevron stack (`spineChevrons`, top `spineRidgeWholeSectionTopMm`) ends 33 mm lower, below the horn;
- the light has no chevrons;
- `core_muscle.hpp`'s mirror-plane clause checks a shorter range.

New `\brief`: "The highest height (mm, body frame) at which `suit`'s spine ridge is its plain section, so a seat's normal turns with the section alone: `T - 3 k_pack_shell_mm` on a suit with a socket on the ridge, under the boss's blend; on one without, the foot of the crown, `c = T - h` as `spineRidgeOutsideMm` defines it; on a suit with a shoulder arm (`spineShoulderArm(suit).end != .corner`) no higher than the arm's lowest point less `k_spine_arm_radius_mm + 2 k_pack_shell_mm`, under the arm's blend."

A3. **Doxygen deltas and test exclusions use `2t`** (`pack_ridge.hpp`, the tester's tests):
- the `|r| >= W_t + t` clause holds outside the arm's capsule grown by `2t`;
- the rear-plane clause (behind `P`, below `T - 3t`) now holds with no exception (A1);
- with `rear_inset_mm > 0`, every consequence stated with `spineRidgeRearMm(suit, u, rear_inset_mm)` for the rear and the moved rear plane holds outside the arm's capsule grown by `2t`. The arm does not follow the inset: on DEEP's medium it stands up to 28 mm behind the inset plane, down to `P` where A1 cuts it, above the chevrons (A2). The arm end's capsule reaches `forward = -169.8`, from `E.forward = -144.8`.
- `spineRidgeOutsideMm`'s `\detail` names the cut. `packRidgeOutsideMm`'s `\detail` names it too, among its clips.

A4. **Deviations accepted:**
- the new edges `render:thruster_root -> //unbound/kinematics:weapon_pose` (the stow solids' type for `u_w`) and `-> render:thruster_stalk` (`k_thruster_stalk_radius_mm`), with their `scripts/dependency_rules.txt` lines;
- the `TopExtension` variant (anvil | arm | none) and `topExtensionOutsideMm` in place of `anvilOutsideMm`.

### Coder steps (same branch)

1. `pack_ridge.cpp`: `armRearCut` as A1 (the probe's `armRearCutMm`, patch in `generated/probe/sw-5/probe.patch`, without its print test), applied in both functions; `spineRidgeWholeSectionTopMm` as A2. Builds.
2. `pack_ridge.hpp`: the `\brief` of A2 and the Doxygen of A1 and A3. Builds.
3. Hand off; no coder step touches tests.

### Tester (same branch)

- Arm exclusions in `pack_ridge_test` grow by `2 k_pack_shell_mm` (`nearArm`, `armBandLow`).
- `TheWholeSectionEndsUnderTheBossOrAtTheCrownWhichStillClosesWhenInset` follows A2's `\brief`. On the light and medium the top equals `min(T - 3t, armLowest - r_a - 2t)`, read from `spineShoulderArm`, not as literals.
- New: on every suit and both factions' functions, for points within `2t` of the arm's capsule and behind `L.backpack_rear`, `spineRidgeOutsideMm` (every legal inset) and `packRidgeOutsideMm` are `>= 0`.
- New: every shoulder root still lies inside both functions. That is the existing smoke; keep it.

Playtest addition to P-REN-127 (DEEP medium): the chevron stack ends below the shoulder horns; the horns stand behind the inset plate without a gap to it. Wrong: a chevron riding over a horn, or a horn cut flat with a visible slot.

## Acceptance criteria

1. `pack_ridge` holds `k_spine_arm_reach_share`, `k_spine_arm_radius_mm`, `SpineShoulderArm`, `spineShoulderArm` and the top extension as Design states. `spineRidgeOutsideMm` and `packRidgeOutsideMm` unite it; the bounds cover it.
2. `thrusterRoots` builds shoulder and waist roots by the rules in the sketch. No cast helper, lane rank or removed constant remains (`grep -rn` empty for `k_ridge_root_up_mm`, `k_root_flank_gap_mm`, `k_root_pitch_mm`, `k_root_shoulder_share`, `ridgeRank`, `shoulderHit` under `src/`).
3. The Doxygen of both headers carries the changed and new clauses. ISSUE 26-11-16-12's file and its links are gone.
4. `pack_ridge_test` and `thruster_root_test` assert every new or changed clause on every suit.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`spineShoulderArm`, every suit:
- `corner` inside `spineRidgeOutsideMm`.
- `end` on the segment `corner → c`, `end.right <= k_spine_arm_reach_share |J.right| + 1e-6`.
- Every point on the segment `corner → end` inside.
- Points within the arm radius of the segment keep `exhaustCarveMm <= -k_pack_cell_mm`.
- On the heavy, `end == corner` and `corner` equals the anvil formula.
- Mirror: none needed (right twin only); deterministic.
- Must not test `s`'s value or the arm's length.

`spineRidgeOutsideMm` and `packRidgeOutsideMm`:
- The anvil plan's clauses with the arms added.
- The helmet clause for inside points at or above `T` (grid over the extension's bounds).
- The `|r| >= W_t + t` and rear-plane clauses on a grid that skips the arm's capsule grown by `2t`. Every suit keeps `spine_anvil_test` green.
- On every suit, `spineShoulderArm(suit).corner` is inside `packRidgeOutsideMm` too (MERC's extension).
- `packRidgeOutsideMm`'s landed clauses (`pack_ridge_test`, `pack_ridge_fall_test`) still pass. The cavity clause especially: every point within `R + k_pack_orb_gap_mm` of a chest orb's centre is outside, now including grid points sampled over the extension's bounds.

`thrusterRoots`:
- Shoulder: `point` within 0.87 mm of the rule's unrounded point; `tangent` equals `unit(c - corner)`; inside the ridge.
- Waist: `tangent == (1, 0, 0)`; the root lies between the two stow rows (`u_w` as defined, within 1 mm), in front of `L.backpack_rear`, inside the ridge.
- Every trunk clause over idle and every allowed jet.
- The MERC stilt clauses for main, shoulder and waist pods.
- Must not test literal root coordinates, margins as literals, or bends.

Smoke: on every suit, every shoulder and waist root lies inside both `spineRidgeOutsideMm` and `packRidgeOutsideMm`. Its trunk, composed with its `arrival_reach_mm`, leaves the ridge by sample 3 and ends on its bell's back.

## Playtest steps

P-REN-127 `./play`, teams CORE, DEEP and MERC, each suit, full loadout, third person at 1280x720 and 1920x1080: from behind and the exact side at 3 m, from above-behind at 2 m; idle, then jet in every direction; look up and down through the full pitch; switch through every gun.
- Correct:
  - each shoulder trunk grows out of the ridge's top corner (light, medium: through a short horn; heavy: from the anvil's rear corner) and runs up and out to its orb;
  - the heavy's waist trunks leave the ridge's flanks between the stow rows and run straight out to the sides in front of the stowed guns;
  - on MERC, the stilts start in the pack;
  - no trunk through a gun, a tube, a pad or the helmet.
- Wrong:
  - a trunk standing off the ridge;
  - a horn floating;
  - the helmet cutting a horn or trunk;
  - an arm or gun passing through a horn while drawing or switching.
- Over-corrected: horns that read as spikes or as a yoke.

## Sequencing

1. `pack_ridge.{hpp,cpp}`: constants, `SpineShoulderArm`, `spineShoulderArm`, the top extension (rename the anvil term, add the arm), both unions, bounds, Doxygen. Builds. `thruster_root_test`'s shoulder clauses fail until step 2 lands.
2. `thruster_root.{hpp,cpp}` and `BUILD.bazel`: the rules, removals, deps, Doxygen. Builds.
3. Delete ISSUE 26-11-16-12's file and its link (`mount_mesh.hpp`; `grep -rn "26-11-16-12" src` prints nothing afterwards). Run `scripts/dependency-graph.sh --check` and adjust `scripts/dependency_rules.txt` only if it asks. Builds.
4. Look at all three factions and suits in `./play`; hand off.

No coder step touches tests or merges. This plan runs after `PLAN-backside-anvil` lands (it needs the anvil term), never in parallel with another `pack_ridge` plan.

On landing, the orchestrator:
- adds P-REN-127;
- updates `docs/status/presentation.md`'s thruster sentence (shoulder roots in the ridge's top corners, the heavy's waist between the stows, MERC's pack carrying the same extensions).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (sw-1, sw-3, sw-4, BASE eba8daf on anvil-4's rule, sanity passed; carried over to 443f0d0 by the argument under Design step 6); derived data listed.
- [x] Playtest step named P-REN-127; the orchestrator gives it the next free ID on filing (P-REN-125 and -126 are taken). Issue IDs exist; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge beyond an already allowed one; no cycle.
- [x] Blast radius filled in; one module.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
