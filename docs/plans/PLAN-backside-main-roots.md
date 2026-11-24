# PLAN-backside-main-roots: main thruster roots in the ridge's foot (CORE and DEEP)

Status: ready
Pair: high (recommended: a geometry rewrite of the ridge foot and the main root rule, many relation tests with thin measured margins; the developer decides)
Backlog source: docs/backlog/final-backside-redesign.md (series step 6 of 9, part a; part b is `PLAN-backside-merc-fall`): "the main thrusters tubes come from the lower end of the ridge, on next to each other (ridge has the width to have tho main thruster roots next to each other). For the medium, the two extra come from the corner of the ridge root 45 degree to the side, then turning down and outwards. For the heavy, the two additional main thruster roots are added, in two stacked lines, see sketch."; "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float."
Concept sources: `guidance/unbound - numbers - armors.csv` row "#thrusters,2,4,8" and `guidance/deviation-thruster-orb-pairs.md` (two orbs per CSV thruster: light 1, medium 2, heavy 4 main pairs). No deviation or under-playtest file touches the ridge or the roots.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The main thruster trunks of CORE and DEEP grow out of the spine ridge's lower end, so they read as part of the spine and nothing floats.
- Light: one pair side by side.
- Medium: that pair plus a pair leaving the foot's corners at 45° to the side.
- Heavy: two such rows, one behind the other.

The trunks lose their knee and run in one smooth curve to their orb, which removes the crease of ISSUE 26-11-16-01 (d) on the light and the medium. DEEP's ridge returns to the stow plane below its chevrons, so its small-slot tube roots disappear into the ridge as on CORE.

## Decided with the developer

- Root patterns:
  - Light: one main pair rooted side by side at the ridge's lower end.
  - Medium: that pair plus a pair from the lower end's corners, leaving 45° to the side, then turning down and outward.
  - Heavy (assignment H1, main-roots planning session): two rows across the foot, one behind the other, a front row toward the body and a rear row behind it.
    - Front row: `k_main_lower` inner, `k_main_lower_outer` at the corner.
    - Rear row: `k_main_rear` inner, `k_main_upper` at the corner.
- Corner roots leave at exactly 45° to the side; inner roots lean toward their nozzle (developer, after probe round 2).
- Split: this plan covers the spine ridge (`render/pack_ridge`) and the roots (`render/thruster_root`). MERC's pack panel fall is `PLAN-backside-merc-fall` (next).
- MERC interim accepted: `thrusterRoots` has no faction, so MERC's main stilts move to the new roots in this plan. Measured:
  - light and medium: the roots sit 6–12 mm below the panel's underside, so the radius-16 root spheres touch it;
  - heavy: the front row lies inside the body, the rear row 6 mm under the panel.
  Nothing floats; merc-fall reshapes the panel around them.
- Orbs keep today's centres (`derivedThrusterLayout`); the cluster-plane tilt and any orb optimisation belong to `PLAN-backside-thruster-fields`.
- Trunk bends: ISSUE 26-11-16-01 (d) closes for the light and the medium (least bend radius at least one trunk radius at idle). The heavy's corner and rear trunks stay about as tight as today (0.52–1.23 at idle), because the arrival cap that keeps the heavy `main_upper` out of the small stows bends them; the heavy part stays in the issue for the fields plan.
- DEEP: the rear inset stays only where the chevrons lie, down to their lowest point `0.75 (T - F)` below `T`, then returns to the stow plane like CORE.
  - The inset is 0 on the light: DEEP's light has no abdomen chevrons, `spineRidgeInsetMm` in `render/suit_mesh.cpp`. So this changes the medium (28 mm) and the heavy (31 mm) only.
  - The medium-slot tube roots lie within the chevrons and stay in ISSUE 26-11-24-11.
- Reviewer nit folded in: `k_ridge_root_up_mm`'s `\brief` names the small right tube's lower edge `T.base.up - T.radius`. The constant stays for the heavy's waist until `PLAN-backside-shoulder-waist-roots`.
- The knee is retired: after this plan no pod has one, so `ThrusterRoot::knee`, `thrusterDropSpan`, `thrusterKneeAntenna` and the knee branches in `entity_effects` go (last sequencing step).

## Scope

- In:
  1. The ridge's foot: a widened solid in the fall below the stow floor, united with the spine ridge in `spineRidgeOutsideMm`, so CORE's skin and DEEP's ridge mesh grow it.
  2. DEEP's inset returns to the stow plane below the chevrons (`spineRidgeRearMm`).
  3. The main root rule of `thrusterRoots`: knee-less roots on the foot's underside and corners, rows as decided.
  4. `thrusterStalk` gains an arrival reach cap; main trunks use it, carried by `ThrusterRoot` and `ThrusterPodPose`.
  5. The knee retired from `ThrusterRoot`, `ThrusterPodPose`, `thruster_stalk` and `addThrusters`.
  6. Doc updates of every touched header.
- Out (follow-ups):
  - MERC's panel fall (`PLAN-backside-merc-fall`).
  - The heavy's waist and shoulder roots (`PLAN-backside-shoulder-waist-roots`; the waist keeps today's root).
  - The heavy's tight bends and the cluster tilt (`PLAN-backside-thruster-fields`).
  - Tubes against trunks on the switch paths and a public trunk-geometry accessor (ISSUE 26-11-23-08; re-measured by `PLAN-backside-handover`).
  - DEEP's medium-slot tube roots (ISSUE 26-11-24-11).
  - Moving any orb.

## Current state

Cited from the code at 9f34a57 and probes main-roots-1..3.

- `src/unbound/render/pack_ridge.hpp` / `.cpp`:
  - `spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm)` is a half-ellipse section.
    - Half width `spineRidgeHalfWidthMm` (`W_t (1 - x/2)`, `W_t/2` at and below `F`).
    - Rear `spineRidgeRearMm`: the plane `P + inset` down to `F`, then a smoothstep fall over `H = k_spine_ridge_fall_share (b_F - P)` to the core back `b_F`.
    - Flat front `k_spine_ridge_sink_mm` inside the back, cut at `B = spineRidgeBottomMm = F - H` by `smax_{2t}`, carved by the firable columns plus one cell.
  - The private `SpineModel` holds `floor_up`, `top_up`, `back_at_floor`, `rear`, `fall_height`.
  - `spineRidgeBounds` x is `±(W_t + 2t)`, low up `B - 2t`.
  - `spineRidgeRearSeat` walks from behind in 2 mm steps.
  - Measured landmarks:

    | suit | `F` | `B` | `P` | `b_F` | `W_F` | `W_t` |
    |---|---|---|---|---|---|---|
    | light | 1010 | 981 | -139 | -81 | 32.38 | 64.75 |
    | medium | 1131 | 1094 | -169 | -95 | 41.12 | 82.25 |
    | heavy | 1211 | 1163 | -213 | -117 | 50.75 | 101.5 |

    The drawn back at `F` on the mirror plane: light -91, medium -116, heavy -147 (main-roots-1).
- `src/unbound/render/suit_mesh.cpp`:
  - `spineRidgeInsetMm(layout)` = `k_plate_seat_gap + 3 thickness` with abdomen chevrons, else 0: DEEP light 0, medium 28, heavy 31.
  - `spineChevrons` puts the stack's lowest point at `T - k_spine_chevron_length_share (T - F)` (file-local constant 0.75), seated by `spineRidgeRearSeat(·, inset)`.
- `src/unbound/render/core_muscle.cpp`: CORE's chest skin unites `spineRidgeOutsideMm(suit, ·, 0)` within `spineRidgeBounds`, so the foot appears on CORE without a change there.
- `src/unbound/render/thruster_root.hpp` / `.cpp`, `thrusterRoots`:
  - Ridge pods (mains and the waist) are cast on the chest beside the ridge at `k_ridge_root_up_mm` {1027, 1146, 1238}, in lanes by rank. Odd ranks on a stacked side are lifted `k_root_layer_mm`.
  - Every main has a knee below the floor (`k_root_knee_drop_mm`, `k_root_lower_knee_drop_mm`, `k_root_knee_stand_mm`, `k_root_lean`). `k_root_pack_sink_max_mm` lets upper-layer trunks enter MERC's panel.
  - Today's heavy waist root is `(150, -117, 1231)` (rank 4 of 5 on its side, lower layer).
  - Measured today:
    - least bend radius at idle over the trunk radius: light 0.66, medium 1.03 / 0.25, heavy 0.88 / 0.34 / 0.88 / 0.58;
    - the heavy `main_rear` trunk passes 8.5 mm into the `main_lower` orb (no test asserts orbs).
- `src/unbound/render/thruster_stalk.hpp` / `.cpp`:
  - `thrusterStalk` uses handle `s L` at both ends (`s = k_thruster_stiffness` 0.35), the bell back at `center + (outlet_depth - 25) axis`.
  - `thrusterDropSpan` and `thrusterKneeAntenna` serve the knee only.
- `src/unbound/render/entity_effects.hpp` / `.cpp`:
  - `ThrusterPodPose` carries `knee_mm` / `knee_tangent`, set from `R.knee`.
  - `thrusterPodStalk` and `thrusterStalkPath` branch on the knee.
  - In `addThrusters`, `k_orb` (MERC) draws a knee sphere and frustum, and `k_antenna_stalk` (DEEP) uses `thrusterKneeAntenna`.
- Right-twin main orbs (radius 40, unchanged):
  - light `main_lower` (50, -170, 939);
  - medium `main_lower` (50, -200, 1021), `main_upper` (120, -200, 1091);
  - heavy `main_lower` (50, -245, 1101), `main_lower_outer` (150, -245, 1101), `main_upper` (220, -245, 1171), `main_rear` (100, -350, 1161).
- Small-slot right tubes (`k_tube_rows`): light (15, -116, 1096) r 14, medium (15, -142, 1215) r 16, heavy (25, -177, 1293) r 18. The lowest stow bottoms are 1015 / 1136 / 1216.
- Issues touched:
  - ISSUE 26-11-16-01 (trunk transition): (b) closes, (d) closes for light and medium; code link today at `k_root_pitch_mm`.
  - ISSUE 26-11-24-11 (DEEP tube roots): the small rows are fixed, the medium-slot row stays.
  - ISSUE 26-11-23-08 (tubes through trunks): untouched, code link in `animation/tube_switch.hpp`.

## Design

All files lie in `src/unbound/render/` (module `render`); no new dependency edge, no BUILD change (`thruster_root` already depends on `pack_ridge`; `entity_effects` on `thruster_root` and `thruster_stalk`). No threads, no sim, no wire or map format.

### Measured rule (probes)

| Probe | BASE | What it decided |
|---|---|---|
| main-roots-1 | 9f34a57 | geometry, first candidates, DEEP transition |
| main-roots-2 | febf793 | tangent and cap variants |
| main-roots-3 | febf793 | final rule with rounded roots |

The paths are `generated/probe/main-roots-<n>/`. The implementation is the probe's rule (`main-roots-3`, variant `M35`). Its sanity lines reproduced today's trunks exactly and earlier rounds' numbers.

Root points as measured (right twin, whole mm), for the coder to check, not for tests:

| suit | role | point |
|---|---|---|
| light | `main_lower` | (27, -107, 1005) |
| medium | `main_lower` | (27, -129, 1122) |
| medium | `main_upper` | (60, -130, 1119) |
| heavy | `main_lower` | (27, -137, 1188) |
| heavy | `main_lower_outer` | (60, -138, 1185) |
| heavy | `main_rear` | (27, -185, 1205) |
| heavy | `main_upper` | (60, -186, 1202) |

Margins of the trunk relations (worst over every main trunk, idle and every allowed jet; `M35`):

| relation | worst value | where |
|---|---|---|
| sample to stow solid, less trunk radius | 0.19 mm | medium `main_upper` |
| | 2.57 mm | heavy `main_rear` |
| | 3.07 mm | heavy `main_upper` |
| sample to another pod's centre, less (orb radius + trunk radius) | 4.87 mm | heavy `main_rear`, against `main_lower` |
| MERC panel value along trunks | ≥ 6.06 | |
| body depth (`suitBody`) | ≥ 26.1 mm spare | |
| seat depth | ≥ 31.8 mm spare | |
| ahead of root | ≥ 7.76 | |
| same-side pair overlap below merge height | ≤ -22.77 | |

- Every trunk's samples from index 3 on lie outside the ridge with the foot: ridge exit at sample 1–2, least value after exit +0.01.
- Least bend radius at idle over the trunk radius:
  - light 2.95;
  - medium 3.45 / 1.14;
  - heavy `main_lower` 2.45, `main_upper` 0.52, `main_lower_outer` 1.23, `main_rear` 0.70.
- Foot solid (new inside points only) to every stow solid: light 6.40, medium 8.06, heavy 7.07 mm (≥ `k_stow_gap - 1` = 4). To every orb surface: ≥ 37.5 mm.
- DEEP small tube, how far its surface stands behind the ridge's rear at the tube's inner end (`x = base.x`):
  - today: medium 19.8, heavy 20.2 mm;
  - with the return below: -3.40 and -7.12 (buried, as on CORE).

The two clips added to the probe's composition below (`B - u` and the plane clip) only remove solid, so the root values stay and every trunk and foot clearance above can only grow.

### Numbers

| constant | header | value | source |
|---|---|---|---|
| `k_spine_foot_half_width_mm` | `pack_ridge.hpp` | {52, 67, 67} (light, medium, heavy) | Engineering. Light: the inner pair, `k_root_inner_x_mm + k_thruster_stalk_radius_mm` = 27 + 25. Medium and heavy: 15 mm wider for the corner roots (probe main-roots-2: 52 failed the medium `main_upper` stow). Each lies between `W_F` and `W_t`. |
| `k_spine_ridge_inset_share` | `pack_ridge.hpp` | 0.75 | Moved from `suit_mesh.cpp`'s `k_spine_chevron_length_share`, which it replaces: the chevron stack's length as a share of `T - F`, and the height share above which DEEP's inset holds. |
| `k_root_inner_x_mm` | `thruster_root.hpp` | 27.0 | Engineering: the inner pair's centres 2 r + 4 mm apart, a 4 mm gap at the mirror plane. |
| `k_root_row_offset_mm` | `thruster_root.hpp` | 24.0 | Engineering: a two-row side's rows sit this far in front of and behind the fall's middle (rows 48 mm apart, 2 mm under one trunk diameter). |
| `k_root_arrival_reach_mm` | `thruster_root.hpp` | 35.0 | Probe main-roots-3: the largest cap tried (25 / 30 / 35) under which every main trunk passes every relation. 30 leaves the medium `main_upper` bend at 0.98 r; uncapped trunks enter the heavy small stows by 10.8 mm. |

Deleted from `thruster_root.hpp`: `k_root_knee_drop_mm`, `k_root_knee_stand_mm`, `k_root_lean`, `k_root_layer_mm`, `k_root_lower_knee_drop_mm`, `k_root_pack_sink_max_mm`. Kept: `k_root_sink_mm`, `k_root_shoulder_share`, `k_ridge_root_up_mm`, `k_root_flank_gap_mm`, `k_root_pitch_mm` (the waist's lane), `k_root_merge_drop_mm`, `k_root_pair_overlap_max_mm`.

### The foot (`pack_ridge.cpp`)

1. Rename today's whole body of `spineRidgeOutsideMm` (section, crown or boss, bottom cut, carve) to a private `sectionOutsideMm(model, suit, r, f, u, rear_inset_mm)`, unchanged.
2. `spineRidgeOutsideMm` returns the probe's composition (`candRidge` in `generated/probe/main-roots-3/probe.patch`) plus two hard clips. With `t = k_pack_shell_mm`, `c = k_pack_cell_mm`, `a = |r|`, `W = k_spine_foot_half_width_mm[suit]`, `rear(u) = spineRear(model, u, 0)`, `rp = rear(u + 0.5) - rear(u - 0.5)`, `front = b_F + k_spine_ridge_sink_mm`:

```
foot   = smax_{2t}(a - W, (rear(u) - f) / sqrt(1 + rp²))
foot   = smax_t(foot, u - F)
foot   = max(foot, B - u, f - front)
if foot < 2c: foot = smax_{2t}(foot, exhaustCarveMm(rays, (a, f, u)) + c)
value  = smin_{2t}(sectionOutsideMm(...), foot)
value  = max(value, B - u, min(P - f, F + 2t - u))
```

   The last line keeps every point below `B` outside, and keeps the region behind the rear plane below `F + 2t` outside, which the `smin` blend would otherwise fill. Above `F + 2t` the second term is negative wherever the first is, so the zero set there is unchanged.
3. `spineRear(model, u, inset)`: the plane becomes `P + I(u)`, with
   - `I(u) = inset s(τ)`, `τ = clamp((u - (u_c - D)) / D, 0, 1)`, `s(τ) = τ²(3 - 2τ)`;
   - `u_c = T - k_spine_ridge_inset_share (T - F)`, `D = k_spine_ridge_fall_share inset`;
   - `I ≡ 0` when `inset == 0`.

   `u_c - D > F` on DEEP's medium (1226.75) and heavy (1322.75), so below `F` the inset plays no part and the fall is unchanged.
4. `suit_mesh.cpp`: `spineChevrons` reads `k_spine_ridge_inset_share` instead of the deleted file-local constant (same value, so the chevrons do not move).

### The roots (`thruster_root.cpp`)

1. Main pods: no cast. Computed on the right, mirrored with `onSideOf`. With `rear(u) = spineRidgeRearMm(suit, u, 0)`, `F`, `B = spineRidgeBottomMm(suit)`, `f_mid = (rear(F) + rear(B)) / 2`:
   1. Rows. A side with a `k_main_rear` pod has two rows: the rear row holds `k_main_rear` and `k_main_upper`, the front row the others. Every other side has one.

      `f_row` is `f_mid` on a one-row side, `f_mid + k_root_row_offset_mm` on the front row and `f_mid - k_root_row_offset_mm` on the rear row.
   2. Slots. Inner: `k_main_lower`, `k_main_rear`. Corner: `k_main_upper`, `k_main_lower_outer`.
   3. `u_row`: bisection on `[B, F]` for `rear(u) = f_row`, 60 halvings, `lo = B`, `hi = F`, `(rear(mid) > f_row ? lo : hi) = mid`, result the midpoint (the probe's `rowHeight`).
   4. `n = unit(0, -1, rear(u_row + 0.5) - rear(u_row - 0.5))`, the fall's outward normal (back and down).
   5. Inner slot: `s = (k_root_inner_x_mm, f_row, u_row)`, `ν = n`. Corner slot: `s = (W, f_row, u_row)`, `ν = unit((1, 0, 0) + n)`.
   6. `point = roundedMm(s - k_root_sink_mm ν)`.
   7. Tangent: on a corner slot `ν`; on an inner slot `kneelessTangent(pod, ν, point, center)`, i.e. `unit(ν + w)` toward the rest nozzle when `ν · w >= 0`, else `ν`.
   8. `bone = k_chest`, `arrival_reach_mm = k_root_arrival_reach_mm`.
2. The waist (heavy): today's rule without the layers. Ranks still count every ridge pod (mains and waist) of its side, `x = x_0 + k k_root_pitch_mm / 2`, cast at `k_ridge_root_up_mm`, with the knee-less tangent. Its root stays `(150, -117, 1231)`.
3. Shoulder and heel rules unchanged; their `arrival_reach_mm` stays infinite.

### Trunks and drawing

- `thrusterStalk(..., arrival_reach_max_mm = +inf)`: arrival control point `bell - min(s L, arrival_reach_max_mm) a`; the root handle stays `s L`.
- `thrusterPodPoses` copies `R.arrival_reach_mm` into `ThrusterPodPose::arrival_reach_mm`; `thrusterPodStalk` passes it.
- Knee removal:
  - `ThrusterPodPose` loses `knee_mm` / `knee_tangent`.
  - `thrusterStalkPath` keeps only the one-span branch.
  - `k_orb` draws the root sphere and one frustum root → centre.
  - `k_antenna_stalk` always uses `thrusterAntenna`.
  - `thrusterDropSpan` and `thrusterKneeAntenna` are deleted, and `ThrusterRoot::knee` with them.

### Public API sketch

`src/unbound/render/pack_ridge.hpp` (new or changed):

```cpp
/// \brief The half width (mm) of the spine ridge's foot per suit, indexed by `suit::SuitType`
///   (light, medium, heavy): the light's carries the inner main pair side by side
///   (`k_root_inner_x_mm + k_thruster_stalk_radius_mm`), the medium's and heavy's 15 mm more for
///   the corner roots (engineering, measured). Each lies strictly between
///   `spineRidgeHalfWidthMm(suit, F)` and `spineRidgeHalfWidthMm(suit, T)`.
inline constexpr std::array<double, 3> k_spine_foot_half_width_mm{52.0, 67.0, 67.0};

/// \brief The share of `T - F` (from `T` down) the DEEP spine chevrons cover and the rear inset
///   holds over: the chevron stack's lowest point and the top of the inset's return lie at `u_c =
///   T - k_spine_ridge_inset_share (T - F)`.
inline constexpr double k_spine_ridge_inset_share = 0.75;

/// \brief The forward (mm) of the spine ridge's section rear on the mirror plane at height `up`.
/// \pre `suit` valid; `0 <= rear_inset_mm < min(-torsoHalfForwardAt(p, T), b_F) +
///   k_spine_ridge_sink_mm - L.backpack_rear` (as before).
/// \detail The plane is `Q(up) = L.backpack_rear + I(up)`, `I(up) = rear_inset_mm s(τ)`, `τ =
///   clamp((up - (u_c - D)) / D, 0, 1)`, `s(τ) = τ² (3 - 2 τ)`, `u_c = T - k_spine_ridge_inset_share
///   (T - F)`, `D = k_spine_ridge_fall_share rear_inset_mm`; `I ≡ 0` at inset 0. For `up >= F` the
///   rear is `Q(up)`; below `F`, `Q(F) + (b_F - Q(F)) s((F - up) / H)` clamped as before, with `F`,
///   `b_F`, `H`, `T`, `p`, `L` as before. Consequences: the full inset at and above `u_c`; the
///   plain plane `L.backpack_rear` at and below `u_c - D`; between, `I` falls monotonically with
///   `up`; with inset 0 the rule is today's (rear never decreases as `up` falls, never behind the
///   plane); `b_F` at and below `F - H` at every inset; on every shipped suit and legal inset `u_c
///   - D > F`, so the fall does not depend on the inset. Pure.
[[nodiscard]] double spineRidgeRearMm(suit::SuitType suit, double up, double rear_inset_mm = 0.0);

/// \brief Signed value of the spine ridge of `suit` at body-frame point `(r, f, u)` (mm): negative
///   inside; a bound, not an exact distance: do not hand it to `surfaceHit`.
/// \pre as `spineRidgeRearMm`.
/// \detail The section (half-ellipse, crown or boss, cut at `spineRidgeBottomMm`, carved; as
///   before, with the rear of `spineRidgeRearMm`), united by `smin_{2t}` with the foot, then
///   clipped: `max(·, B - u, min(L.backpack_rear - f, F + 2t - u))`. The foot, with `W =
///   k_spine_foot_half_width_mm[suit]`, `a = |r|`, `ρ(u) = spineRidgeRearMm(suit, u, 0)`, `ρ' =
///   ρ(u + 0.5) - ρ(u - 0.5)`, `front = b_F + k_spine_ridge_sink_mm`: `smax_{2t}(a - W, (ρ(u) - f) /
///   sqrt(1 + ρ'²))`, then `smax_t(·, u - F)`, then `max(·, B - u, f - front)`, carved by every
///   firable column plus one cell as the section. So the foot is the fall below the stow floor
///   widened to `W`, its underside the fall's rear curve, its lower outer edges rounded, its top at
///   `F` blended into the narrower stem above. Consequences, `t = k_pack_shell_mm`:
///   - `value(r) == value(-r)` exactly; every point below `spineRidgeBottomMm(suit)` is outside;
///   - every point with `|r| >= W_t + t` is outside; for `u <= F` every point with `|r| >= W + t`
///     is outside;
///   - every point behind `L.backpack_rear` and below `T - 3 t` is outside;
///   - every point with `exhaustCarveMm(...) > -k_pack_cell_mm` is outside;
///   - the foot's underside is solid: for every `u` in `[B + t, F - t]` and `|r| <= W - 2 t`, the
///     point `(r, ρ(u) + 1, u)` is inside unless a firable column's carve reaches it
///     (`exhaustCarveMm > -k_pack_cell_mm` there);
///   - the mirror-plane seat clause and the core-back clause hold as before, the seat clause now
///     for `F + 2 t <= u <= T - 3 t` (below, the foot's blend moves the rear by a few mm, unbounded
///     here); the socket cup clauses as before;
///   - with `rear_inset_mm`: every clause with the rear plane read as `L.backpack_rear + I(u)`.
///   Pure, deterministic.
[[nodiscard]] double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                                         double rear_inset_mm = 0.0);

/// \brief (buildSpineRidgeMesh, changed clause only) within the envelope tolerance every vertex
///   has `|right| <= W_t + k_pack_shell_mm`; below `T - 3 k_pack_shell_mm` `forward >=
///   L.backpack_rear`, and at heights at or above `u_c + k_pack_cell_mm` `forward >=
///   L.backpack_rear + rear_inset_mm`; every other clause (closed, outward, cell bound, stow gap,
///   firable columns, vertex maximum) as before.

/// \brief (spineRidgeRearSeat, changed clause only) nullopt where the line misses the ridge:
///   below `T - 3 k_pack_shell_mm` with `|r|` past the larger of `spineRidgeHalfWidthMm(suit, u)`
///   and, for `u <= F`, `k_spine_foot_half_width_mm[suit]`, plus `k_pack_shell_mm`; below
///   `spineRidgeBottomMm(suit)`; above its top (as before).
```

`src/unbound/render/thruster_stalk.hpp` (changed; `thrusterDropSpan` and `thrusterKneeAntenna` deleted):

```cpp
/// \brief The trunk from `root_mm`, leaving along `root_tangent`, to the back of the nozzle bell
///   of the pod at `center_mm` with exhaust `axis`.
/// \pre `root_tangent` and `axis` unit; `outlet_depth_mm >= 0`; `radius_mm > 0`;
///   `arrival_reach_max_mm > 0`; every input finite but `arrival_reach_max_mm`, which may be
///   `+inf`. A root on the bell's back gives a curve of four equal points.
/// \detail As before, except the arrival control point: `curve = (root_mm, root_mm + s L
///   root_tangent, bell_mm - min(s L, arrival_reach_max_mm) a, bell_mm)`. So with the default (or
///   any `arrival_reach_max_mm >= s L`) the curve is today's; with a smaller one the last handle
///   is exactly `arrival_reach_max_mm` long along the same `a`, so the curve still ends on the
///   bell's back moving along `a`, and the root's handle is unchanged. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(Vec3<double> const& root_mm,
                                          Vec3<double> const& root_tangent,
                                          Vec3<double> const& center_mm, Vec3<double> const& axis,
                                          double outlet_depth_mm, double radius_mm,
                                          double arrival_reach_max_mm =
                                              std::numeric_limits<double>::infinity());
```

`src/unbound/render/thruster_root.hpp` (changed):

```cpp
/// \brief The `|right|` (mm) of an inner main root: two trunks of `k_thruster_stalk_radius_mm`
///   side by side across the mirror plane with a 4 mm gap (engineering).
inline constexpr double k_root_inner_x_mm = 27.0;
/// \brief How far (mm) the two rows of a side with a `k_main_rear` pod sit in front of and
///   behind the fall's middle (engineering).
inline constexpr double k_root_row_offset_mm = 24.0;
/// \brief The longest arrival handle (mm) of a main trunk's curve (`thrusterStalk`'s
///   `arrival_reach_max_mm`): short enough that every main trunk stays out of the small stows
///   (measured).
/// \todo ISSUE 26-11-16-01 Main thruster roots: closer spacing and a smooth trunk-to-thruster
/// transition
inline constexpr double k_root_arrival_reach_mm = 35.0;
/// \brief The height (mm, body frame) the waist roots are cast at, indexed by `suit::SuitType`:
///   between the stow floor and the small right tube's lower edge `T.base.up - T.radius`, `T` the
///   right tube of `k_tube_rows[suit].slots[StowSlot::k_small]` (engineering; only a suit with a
///   waist pod, the heavy, reads it).
inline constexpr std::array<double, 3> k_ridge_root_up_mm{1027.0, 1146.0, 1238.0};

/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest,
///   the unit direction it leaves along as components `(right, forward, up)` of the bone's axes
///   (at rest also the body frame's), and the longest arrival handle of its trunk's curve (mm;
///   `+inf` but on a main pod).
struct ThrusterRoot {
    Bone bone = Bone::k_pelvis;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
    double arrival_reach_mm = std::numeric_limits<double>::infinity();
};

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit, whatever the faction. `c` the pod's centre (right twin `|c.right|`),
///   `F = stow_floor_up`, `B = spineRidgeBottomMm(suit)`, `ρ(u) = spineRidgeRearMm(suit, u, 0)`,
///   `W = k_spine_foot_half_width_mm[suit]`, `nozzle = c + k_pod_outlet_depth_share radius
///   k_thruster_idle_axis`. Rules:
///   - main pods (`isMainThruster(role)`): no cast; `bone == k_chest`, `arrival_reach_mm ==
///     k_root_arrival_reach_mm`. Built on the right, mirrored to the pod's side. Rows: a side with
///     a `k_main_rear` pod has a rear row (`k_main_rear`, `k_main_upper`) and a front row (the
///     others), every other side one row; `f_mid = (ρ(F) + ρ(B)) / 2`, `f_row = f_mid` on a
///     one-row side, `f_mid + k_root_row_offset_mm` on a front row, `f_mid -
///     k_root_row_offset_mm` on a rear row. `u_row` the height in `[B, F]` with `ρ(u_row) = f_row`
///     (60 bisections; `ρ` is monotone there). `n = unit(0, -1, ρ(u_row + 0.5) - ρ(u_row - 0.5))`.
///     Inner slot (`k_main_lower`, `k_main_rear`): `s = (k_root_inner_x_mm, f_row, u_row)`, `ν =
///     n`; corner slot (`k_main_upper`, `k_main_lower_outer`): `s = (W, f_row, u_row)`, `ν =
///     unit((1, 0, 0) + n)`. `point = round(s - k_root_sink_mm ν)` (whole mm). `tangent = ν` on a
///     corner slot (45° to the side: `|tangent.right| = cos 45°`); on an inner slot `unit(ν + w)`
///     with `w = unit(nozzle - point)` when `ν · w >= 0`, else `ν`. Consequences: every main root
///     lies inside the spine ridge (`spineRidgeOutsideMm(suit, point, 0) < 0`) and `B < point.up <
///     F`; an inner root has `|point.right| == k_root_inner_x_mm`; a corner root's `|point.right|`
///     is within 0.5 of `W - k_root_sink_mm / sqrt 2`; on a two-row side each rear-row root lies
///     behind and above the front-row root of its slot;
///   - the waist (`k_waist`, heavy): `bone == k_chest`; with `u_r = k_ridge_root_up_mm[suit]`,
///     `x_0 = spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm` and `k` the pod's rank by
///     `|c.right|` (ties by index) among the ridge pods (`isRidgeThruster`) of its side: cast from
///     behind along `+forward` at `(x_0 + k k_root_pitch_mm / 2, ·, u_r)` onto the drawn chest,
///     abdomen, pelvis, yoke and hip joints and the seat form; `point` the hit moved
///     `k_root_sink_mm` inward along its normal, rounded; tangent by the knee-less rule below. On
///     the shipped heavy `F < point.up < T.base.up - T.radius`, as found;
///   - `k_shoulder`, heel pods, the knee-less rule, the mirror: as before (`arrival_reach_mm`
///     `+inf`).
///   The trunk of a pod is `sampleTube` over `{thrusterStalk(point, tangent, c, e, depth, r,
///   arrival_reach_mm).curve}`, `k_thruster_stalk_samples` pieces, radius
///   `k_thruster_stalk_radius_mm`. At rest, for every pod but a heel pod and every jet direction
///   `e` allowed by `thrusterForbiddenMask` and for `k_thruster_idle_axis`:
///   - every sample past the first stays ahead of the root, `(p - point) · tangent > 0`;
///   - no sample lies deeper inside `suitBody(suit)` (the `k_backpack` landmark included), nor on a
///     ridge pod's trunk inside the seat form, than its radius plus `k_root_sink_mm`;
///   - no sample's centre lies inside the pack panel (`packRidgeOutsideMm`); on every trunk but a
///     main's no sample's centre lies inside the spine ridge, and on a main's every sample from
///     index 3 on lies outside it (its root lies inside);
///   - on a ridge pod's trunk no sample's surface lies inside a stow solid of
///     `armLayoutStowsAt(suit, F)`;
///   - on a main pod's trunk every sample's centre lies at least `k_thruster_stalk_radius_mm` plus
///     the other pod's radius from every other pod's centre (no trunk through another orb);
///   - two ridge trunks of one side at `k_thruster_idle_axis`, `u` the higher `point.up` less
///     `k_root_merge_drop_mm`: samples both at or below `u` overlap by at most
///     `k_root_pair_overlap_max_mm`;
///   - on the light and the medium every main trunk at `k_thruster_idle_axis` has a least radius
///     of curvature of at least `k_thruster_stalk_radius_mm` (as found; not on the heavy).
///   The rest pose only. A cast that misses is a programming error on a shipped suit: the first
///   call throws `std::bad_optional_access`. Thread safe, deterministic.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);
```

`src/unbound/render/entity_effects.hpp` (changed):

```cpp
/// \brief One pod as drawn: centre, axis, firing, idle axis (as before), the root (mm, world) and
///   its unit tangent (world), and the longest arrival handle of its trunk (mm, the root's
///   `arrival_reach_mm`, `+inf` but on a main pod).
struct ThrusterPodPose {
    unbound::Vec3<double> center_mm;
    unbound::Vec3<double> axis;
    bool firing = false;
    unbound::Vec3<double> idle_axis;
    unbound::Vec3<double> root_mm;
    unbound::Vec3<double> root_tangent;
    double arrival_reach_mm = std::numeric_limits<double>::infinity();
};
// thrusterPodPoses: `arrival_reach_mm = R.arrival_reach_mm`; the knee sentences go.
// addThrusters: a trunk is `thrusterStalk(root_mm, root_tangent, center_mm, axis, outlet_depth,
// k_thruster_stalk_radius_mm, arrival_reach_mm)`, one span; MERC's stilt one frustum root to
// centre; DEEP's antenna `thrusterAntenna` of the path.
```

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 47 |
| `thruster_stalk.hpp` | `//src/unbound/render:thruster_stalk` | 26 |
| `thruster_root.hpp` | `//src/unbound/render:thruster_root` | 25 |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |

`suit_mesh.cpp` changes only its source (`//src/unbound/render:suit_mesh`, 40 rdeps relink).

All targets sit in `render`; none is a header most of the tree includes. Each header changes in its own sequencing step with a default-preserving or additive signature where possible.

Size: 9 source files plus 4 test files (`pack_ridge_test`, `thruster_root_test`, `thruster_stalk_test`, `entity_effects_test`), one module, about 100 to 130 coder turns. This is slightly over a dozen files, but all lie in one subtree and the four tests are the tester's.

### Derived data

- Startup-built meshes (CORE chest skin, DEEP spine ridge) change shape at the foot; nothing is baked to disk.
- No hold table, map, kernel hash, snapshot version or STATUS version block.
- Relation tests whose margins the new numbers set (measured, `M35`):
  - trunk to stow: medium `main_upper` 0.19 mm (thin: the coder reproduces the rule exactly as written, no re-derivation), heavy `main_rear` 2.57, heavy `main_upper` 3.07;
  - trunk to other orb: heavy `main_rear` 4.87;
  - trunk to MERC panel: ≥ 6.06;
  - foot to stows: ≥ 6.40 (need ≥ 4); foot to orbs: ≥ 37.5;
  - pairs below merge height: ≤ -22.77 (need ≤ 6);
  - bend: light and medium ≥ 1.14 r (need ≥ 1).
- The tube-root rows (`k_tube_rows`) are measured on the ridge above `F`, which this plan does not move; `EveryTubeRootLiesInsideTheRidgeOneRadiusInFromItsFlank` stays valid.
- ISSUE 26-11-23-08's measured clearances are stale after this plan; re-measuring them is `PLAN-backside-handover`'s job.

## Acceptance criteria

The ridge (`src/unbound/render/pack_ridge.{hpp,cpp}`, `suit_mesh.cpp`):
1. `pack_ridge.hpp` declares `k_spine_foot_half_width_mm` {52, 67, 67} and `k_spine_ridge_inset_share` 0.75. `suit_mesh.cpp` has no `k_spine_chevron_length_share` and reads `k_spine_ridge_inset_share`.
2. `spineRidgeOutsideMm` is the composition of Design "The foot" (section, foot, `smin_{2t}`, both clips); `sectionOutsideMm` is today's body unchanged.
3. `spineRidgeRearMm` applies `I(up)` as documented; at inset 0 its values equal today's for every `up`.

The roots (`thruster_root.{hpp,cpp}`):

4. Every main root on every suit has `knee` gone, `bone == k_chest` and `arrival_reach_mm == k_root_arrival_reach_mm`. Its point is computed by the row, slot and tangent rule above, with no surface cast.
5. The heavy's waist root is unchanged against `9f34a57`: point `(±150, -117, 1231)`, same tangent (the waist is the only remaining lane-ranked ridge pod).
6. The six knee and layer constants are deleted. `k_ridge_root_up_mm`'s `\brief` names `T.base.up - T.radius`.

Drawing and the knee:

7. `thrusterStalk` caps only the arrival handle; with the default argument every existing caller's curve is bit-identical.
8. `ThrusterPodPose` has `arrival_reach_mm` and no knee fields. No symbol `thrusterDropSpan`, `thrusterKneeAntenna`, `knee_mm` or `ThrusterRoot::knee` remains (`grep -rn` empty under `src/`).

Tests:

9. `thruster_root_test` asserts every trunk clause of the `thrusterRoots` Doxygen on every suit, with the margins listed under Derived data all non-negative. This includes:
   - the new orb clause;
   - the main trunk's ridge exit from sample 3;
   - the light and medium bend clause.
10. `pack_ridge_test` asserts the foot consequences and the inset return on DEEP's legal insets (in particular 28 and 31) and at inset 0.

Gates and issues:

11. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
12. The `ISSUE 26-11-16-01` code link now sits on `k_root_arrival_reach_mm`.

## Test contract

`spineRidgeRearMm(suit, up, inset)`, every suit:
- Inset 0: equal to today's rule at every height (plane down to `F`, smoothstep fall, `b_F` at and below `F - H`). Monotone non-decreasing as `up` falls.
- Inset `I > 0` (use 28 and 31 and one smaller legal value such as 10):
  - at `u_c` and above the rear is `L.backpack_rear + I`;
  - at `u_c - D` and below down to `F` it is `L.backpack_rear`;
  - strictly between, it lies strictly between those two and decreases as `up` falls;
  - one millimetre above `u_c` and one below `u_c - D` sit on the respective plane.
  - At and below `F` the value equals inset 0's.
- `u_c - D > F` on every suit for every inset the precondition allows (relation test).
- Precondition violations: negative inset or one at the bound is undefined (not tested).

`spineRidgeOutsideMm`, every suit, inset 0 and DEEP's insets:
- Mirror exact. Deterministic.
- Outside:
  - every point below `spineRidgeBottomMm`;
  - every point with `|r| >= W_t + t`;
  - for `u <= F`, every point with `|r| >= W + t`;
  - every point behind `L.backpack_rear` below `T - 3t`;
  - every point in a carved column.
- The underside clause: grid of `u` in `[B + t, F - t]` and `|r| <= W - 2t` at `(r, ρ(u) + 1, u)`, inside unless carved.
- Just above the foot's top, at `u = F + 2t + 1`, the value equals the section alone (`sectionOutsideMm` is private, so compare with inset-0 values against today's documented section consequences, e.g. the half width): every point with `|r| > spineRidgeHalfWidthMm(suit, u) + t` is outside there.
- The mirror-plane seat clause from `F + 2t` up to `T - 3t`; the core-back clause and cup clauses as before.
- Relations: `k_spine_foot_half_width_mm[s]` lies strictly between `spineRidgeHalfWidthMm(s, F)` and `spineRidgeHalfWidthMm(s, T)`; `k_root_inner_x_mm + k_thruster_stalk_radius_mm <= k_spine_foot_half_width_mm[s]`.

`buildSpineRidgeMesh` and the CORE chest skin:
- Every existing mesh clause, with the rear-plane clause as changed.
- The stow-gap clause (every vertex at least `k_stow_gap - 1 mm` from every stow solid and its mirror) must keep holding with the foot.
- Some vertex lies below `F - t` with `|right| > spineRidgeHalfWidthMm(suit, F) + t`: the foot is drawn.

`spineRidgeRearSeat`: nullopt clauses as changed (a line at `|r| = W + t + 1` below `F` misses; at `|r| = W - 2t` with `u` in `[B + t, F - t]` it hits and its point lies within one shell wall of `ρ(u)`); mirror; on the zero set.

`thrusterStalk`:
- Default reach and any reach `>= s L`: control points equal today's formula.
- Reach `< s L`: `|p3 - p2| == reach` (1e-9), `p3 - p2` parallel to today's arrival `a`, `p1` unchanged, the bell and nozzle unchanged.
- `L == 0`: four equal points.
- Precondition `reach > 0`; zero or negative undefined.
- Must not test: `k_thruster_stiffness`'s value.

`thrusterRoots`, every suit:
- Count and order as before; mirror exact; tangents unit.
- Main pods:
  - no knee member, `arrival_reach_mm == k_root_arrival_reach_mm`;
  - point equal to the rule recomputed from the public `spineRidgeRearMm`, `spineRidgeBottomMm`, `k_spine_foot_half_width_mm`, `suitThrusters` and the constants, within 0.5 mm per axis;
  - inside the spine ridge; `B < up < F`;
  - inner `|right| == k_root_inner_x_mm`; corner `|tangent.right| == cos 45°` (1e-9) and `tangent.up < 0`;
  - on a two-row side, rear-row roots behind and above the same-slot front-row root.
- Other pods: `arrival_reach_mm` infinite.
- The waist: band clause and lane clause as before (rank counts mains).
- Every trunk clause of the Doxygen over idle and every allowed jet, with `thrusterStalk(..., root.arrival_reach_mm)`:
  - ahead;
  - body;
  - seat;
  - pack panel;
  - spine ridge (non-main fully outside, main from sample 3);
  - stow;
  - other-orb;
  - pairs;
  - the light and medium idle bend (curvature computed from the cubic's control points by central formulas or dense sampling).
- Must not test:
  - the root points' literal coordinates, the constants' values, the tangent's numeric components (beyond the 45° relation), today's knee clauses (deleted);
  - any bend on the heavy;
  - tube clearances (ISSUE 26-11-23-08).

`thrusterPodPoses`: every pod's `arrival_reach_mm` equals its root's; root and tangent as before.

Smoke: for every suit at rest, `thrusterPodPoses` of a spawned player gives every main pod `arrival_reach_mm == k_root_arrival_reach_mm`. The trunk `thrusterStalk(root_mm, root_tangent, center_mm, idle_axis, depth, r, arrival_reach_mm)` starts on the root, ends on the bell's back, and arrives along the axis when the axis does not point back at the root.

## Playtest steps

P-REN-124 `./play`, team CORE, then DEEP, then MERC, each suit, full loadout (both stows filled), third person at 1280x720 and 1920x1080: from behind at 3 m, from the exact side at 3 m, a quarter view from below at 2 m; idle, then jet down, back and to each side.
- Correct:
  - light: the two main trunks leave the ridge's lower end side by side, from a foot a little wider than the ridge, and curve down to their orbs;
  - medium: the same pair, plus a pair leaving the foot's corners 45° to the side and turning down and out to the upper orbs;
  - heavy: two such rows, the rear row slightly higher up the fall;
  - no trunk starts in the air;
  - no trunk through a stowed gun, a glute or another orb;
  - DEEP's ridge below the chevrons lies on the stow plane like CORE's, and the small-slot tube roots disappear into it.
- MERC (accepted interim): the stilts hang from the pack panel's underside (light, medium) or start in the back (heavy front row).
- Wrong:
  - a trunk standing off the ridge or the back;
  - a gap between trunk and foot;
  - a kink or crease on a light or medium trunk;
  - the foot touching an orb or a stowed gun;
  - a step at DEEP's chevron end that shows from the side.
- Over-corrected: a foot that reads as a separate block or backpack, or one that reaches down between the orbs.
- Say whether the heavy's corner and rear trunks read as too tightly bent: that part of ISSUE 26-11-16-01 (d) stays open.

## Sequencing

1. `thruster_stalk.{hpp,cpp}`: add `arrival_reach_max_mm` with default `+inf` (include `<limits>`). Builds; nothing changes.
2. `pack_ridge.{hpp,cpp}`, `suit_mesh.cpp`, in one commit:
   - the constants;
   - the inset return in `spineRear`;
   - `sectionOutsideMm` and the foot composition;
   - the Doxygen of `spineRidgeRearMm`, `spineRidgeOutsideMm`, `buildSpineRidgeMesh`, `spineRidgeRearSeat`;
   - `suit_mesh.cpp` switched to `k_spine_ridge_inset_share`.
   Builds. `thruster_root_test`'s ridge clauses may fail against today's knee roots until step 3; steps 2 and 3 land together.
3. `thruster_root.{hpp,cpp}`:
   - `ThrusterRoot::arrival_reach_mm`;
   - the main rule (private helpers for rows, `u_row` and `n` as written);
   - the waist without layers;
   - delete the knee and layer constants and the knee code;
   - move the ISSUE link;
   - the Doxygen.
   Keep the `knee` member for this step only if step 4 is not done in the same session: it must be absent at the end.
4. `entity_effects.{hpp,cpp}`, `thruster_stalk.{hpp,cpp}`, `thruster_root.hpp`, together:
   - `ThrusterPodPose::arrival_reach_mm`, set in `thrusterPodPoses`, passed in `thrusterPodStalk`;
   - remove the knee fields and branches;
   - delete `thrusterDropSpan`, `thrusterKneeAntenna` and `ThrusterRoot::knee`;
   - update the Doxygen.
   Builds.
5. Run the scene viewer or `./play` for a look at each faction; hand-off.

Coder steps do not touch tests (the tester's), do not merge. Disjoint from plans outside `render/pack_ridge`, `thruster_root`, `thruster_stalk`, `entity_effects`, `suit_mesh.cpp`; it must not run in parallel with `PLAN-backside-merc-fall` or `PLAN-backside-anvil` (both edit `pack_ridge`).

On landing, the orchestrator:
- rewrites ISSUE 26-11-16-01: (b) closed, (d) the heavy only, (c) unchanged;
- narrows ISSUE 26-11-24-11 to the medium-slot rows;
- adds P-REN-124;
- updates `docs/status/presentation.md`'s trunk sentence (roots in the ridge's foot, no knee).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (main-roots-1..3, BASE 9f34a57 / febf793, sanity passed); derived data listed.
- [x] Playtest ID P-REN-124 is free; issue IDs exist; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; one module; slightly over a dozen files, of which four are tests.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
