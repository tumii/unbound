# PLAN-thruster-orbs: free thruster orbs with per-role fields of fire, an exact firing rule, and the slim pack

Status: ready
High pair: yes (modelling, animation and render change together; housings are deleted; one sim value moves with a kernel-hash update; a demotion rule the reviewer must police)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 2: model the thrusters" (step 2 of 5 of the player-model redesign). This is plan 2a. Plan 2b, docs/plans/PLAN-thruster-layout.md, runs after it and finds the final positions.
Concept sources:
- `csvs/unbound - armors - public summary.csv` rows ",general,""build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""" and ",style,""thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail.""".
- `csvs/unbound - numbers - armors.csv` row ",#thrusters,2,4,8" (pairs per suit; unchanged: light 4, medium 8, heavy 16 orbs).
- `csvs/unbound - movement.csv` row "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions" (the grid every field of fire below is written in).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted (Step 2 only):
- "For medium detail, model the thrusters as simple orbs with spherical cut outs for the flames. (should be status quo, not sure)."
- "We position the orbs for medium detail as flying objects with fixed relative positiones to the suit; the later high will use the exact same positions."
- "Positions are always symmerical:" Light: "main: 2 thrusters behind the lower back, next to each other (left, right), can clip, but at 45 degree to the bottom-side, the open part of the inner must [be] free still"; "shoulder: positioned over and behind the shoulders such that it has a clear field to fire forward, backdward and downward. its center is approximately at chin height and its outer y-border is approx at the outer y-border of the shoulder joint; it is set some centimeter behind the back so diagonal down-sidewards thrust would be possible". Medium, as light plus "main: 2 additional thrusters slighly diagonal upwards outwards from inner" and "ankle: thrust-orb positoned at the ankle backwards-outwards for free field of fire also diagonally backwards-inwards as well as forwards". Heavy, as medium plus "main: 4 additonal thrusters, 2 diagonally upwards-sidewards from the lower 2, 2 diagonally upwards-sidwards from the upper to, forming an inverse double pyramide with cut of top"; "hip: like shoulders, but at waist height, forming a trapezoid by being a bit more inwards (to allow all fireing down at the same time), but should still be able to fire forwards"; "ankle: 2 additonal ones, mirrored on the inner side (so they can also fire in all backwards/downwards positions)".
- "they shall always aim exactly at the opposite of the current thrust direction in world coordinates (i.e., if the body is leaning etc., they shall still fire there."
- "Thrusters shall be able to fire in all directions except:" Light main "opposite side (left directly to right etc.), any upwards, any forwards"; light shoulder "opposite side, forward downward, forward inward"; medium ankle "opposite side, forwards inwards"; heavy inner ankle "not diretly to any side, not forwards own-foot-wards"; heavy hip "opposite side, forward upward, foward inward".
- "The Backpack in medium details shall be a slim trapezoid rectangle with rounded corners fitting on the back of the model, its lower edge defined by the main thrusters".
- Orchestrator brief: Steps 1 and 1b (PLAN-mannequin-skeleton, PLAN-joint-limits) are done; every position is relative to that body. Weapon and arm constraints can be ignored. Housings, yokes and backpack integration in high detail are step 4.

## Developer decisions (2026-10-05, planning session)

- D1 Heavy mains form two nested V's. The inner V is the lower pair (L) and the steep upper pair (M, "slightly diagonal upward-outward"). The outer V is H1, a flat diagonal up-out from L, and H2, a flat diagonal up-out from M. The shape is wanted but secondary: "the main goal for the main thrusters is that they WORK".
- D2 Fields are strict per pod and against everything, on the 26 jet directions. For every pod, each grid direction its role does not forbid must clear the drawn body (arms excluded), the pack and every other orb, at rest. Un-compact clusters are accepted, and the heavy may be about capsule-sized in x. Left and right clusters may serve a direction differently.
- D3 Between grid directions and under lean, a pod fires iff the direction is not forbidden, the body is clear (start-up table) and no orb is in the way (live check). Otherwise it is dark.
- D4 The fire rule is exact. A firing pod points exactly along the wanted world exhaust. A dark pod still turns its cut-out along the wanted exhaust ("dark pods follow"). With no jet demand, every pod rests at the same idle axis, down-back in its bone's frame.
- D5 Fallback, in the developer's words: "upwards backwards where the minimal set (light) has noone fireing, there we shall use the main down, shoulder forwards to generate a joined upwards backwards". Generalised in Design §Fire rule. "If the tests find any other direction on any suit that has no reasonable firing solution (none or single thrusters firing), fix it (call the developer when in doubt)". That is plan 2b's assertion.
- D6 Thruster housings (collars, yokes, the mains' pan) are removed now. In both modes the pods are free orbs until step 4.
- D7 Ankle orbs also forbid "any upward" (a 3 m flame up the leg meets the hip, torso and pods). Inner ankle orbs also forbid "any forward" (the heavy's drawn feet are about 2 cm apart).
- D8 Heavy hip orbs keep the trapezoid (inward of the shoulder orbs) and also forbid forward-down (the wide hip joints block it).
- D9 Two plans. This one delivers the mechanics and a first-pass layout whose strict field and coverage are measured, not asserted. PLAN-thruster-layout searches the positions and turns both into assertions.

Planner decisions (engineering, no developer call needed):
- P1 A named two-component forbidden direction includes its two grid corners. For example, "forward-down" is every grid direction with forward +1 and up -1, so the shoulder's forward-inward-down corner, which runs through the head and torso, is forbidden too. "Opposite side" is the single inward horizontal direction.
- P2 Runtime forbidden region: within `k_thruster_forbidden_cone` (20°) of a forbidden grid direction. Every allowed grid direction is at least 35.26° from every forbidden one, so no allowed grid direction is ever inside a cone.
- P3 Strictness is asserted on the exact grid directions, without a lean cone. The developer approved "±10°", but a 10° cone on a 3 m flame sweeps about 50 cm at the feet: a main's down flame tilted 10° forward runs through the calves. Lean is covered by plan 2b's coverage assertion instead, which tests leaning bodies. This is flagged in the hand-over.
- P4 Back orbs (mains, shoulder, hip) ride `k_chest` with the pack. Ankle orbs ride their side's shin (as the boot pods do today).
- P5 Arm parts (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`) are not thruster obstacles (steps 3 and 5 rework the arms). `k_shoulder_joint` is an obstacle. Armour reach margins are dropped (mesh mode is refit in step 4).
- P6 The pack keeps the undersuit tone and is not inflated (PLAN-mannequin-skeleton P1, P3). Its front face lies on the drawn lower back, so it sinks slightly into the chest.
- P7 The utility-arm root keeps its rule on the pack's top rear edge, so the throw release point moves with the new pack. That is a sim value, so the kernel identity hash is updated in its own commit.

## Goal

Every suit carries its draft-specified set of free-floating thruster orbs. Each orb is a ball with a spherical, glowing cut-out. Each one fires exactly against the world thrust whenever its role's field allows, and goes dark (still aimed) when it does not. A fallback composes the thrust from axis parts when fewer than two orbs can fire. The pack becomes a slim rounded slab whose lower edge sits on the inner mains. This replaces the housing-bound pods and their 60° nearest-direction fallback with the draft's rule, and it fixes the positions that the high-detail refit (step 4) will mesh around.

## Scope

- In:
  - New `ThrusterRole` set and the per-suit layout as literal right-twin positions (first pass), with draft-placement relations static_asserted.
  - The 26-direction grid and the per-role forbidden sets (data), and the forbidden-cone predicate.
  - The body-clearance rule without housings or armour, with arm parts excluded. A start-up table evaluated at the grid directions inside their cells.
  - A live orb-vs-flame check and the fire rule (exact, dark-follow, idle, fallback).
  - The strict-field violation list and the coverage measurement (logged).
  - The orb mesh with a spherical cut-out, drawn in every suit model.
  - Removal of housings.
  - The slim pack slab and its landmarks.
  - The consumer renames, the throw-origin sim change with the hash update, and demotions.
  - Scene scripts `thruster_orbs_a/b/c`.
- Out (do not add):
  - Searching or tuning positions beyond the table below; asserting strictness or coverage (PLAN-thruster-layout).
  - Housings, yokes and pack integration in mesh mode (step 4).
  - Arm roots, stows and carrier geometry beyond the mechanical renames (step 3).
  - Pod slew rate, flame length or look changes, the backfire, the 2D backend.
  - New config keys or bindings, wire or map formats.

## Current state

- `unbound/modelling/suit/thruster.hpp`: `ThrusterSide`, `ThrusterRole {k_main, k_shoulder, k_shoulder_top, k_shoulder_flank, k_boot_shin, k_boot_ankle}`, `ThrusterGeometry {center, radius, side, role}`, the outlet shares `k_pod_outlet_radius_share = 0.6` and `k_pod_outlet_depth_share = 0.55`, and the housing and yoke shares (`k_housing_*`, `k_yoke_*`).
- `unbound/modelling/suit/suit_geometry.hpp`:
  - `ThrusterLayout {main_pairs_per_set, raised_mains, shoulder_pods_per_side, boot_pods_per_side, pod_radius}`, `thrusterEntries`, `derivedThrusters(p, layout)` (positions from the pack and leg landmarks), `thrusterBone`, `k_max_thrusters = 16`.
  - `SuitGeometry::thrusters`/`thruster_entries`; the rows with pod radii 35, 40 and 45; `derivedArmRoot` and `derivedCarrierArms`, which read `backpack_half`, `backpackHalfRightAt` and the pack landmarks.
- `unbound/modelling/suit/body_proportions.hpp` (after PLAN-mannequin-skeleton): `BodyProportions::backpack_half`, `backpack_bottom_half_right` (today's literals); `BodyLandmarks::backpack_forward/bottom/top/rear` around `chest_center_up`.
- `src/unbound/animation/thruster_firing.hpp/.cpp` (target `:thruster_firing`):
  - `thrusterFlameRadiusMm`, `ThrusterAim`, `thrusterIdleAxis`, the 13-per-edge cell grid (`thrusterClearanceCell`, `thrusterClearanceCellCenter`).
  - `exhaustClearsBody` (body via `bodyPartOutsideMm` since PLAN-mannequin-skeleton, a mount exemption, armour reach, other pods, housings), `buildThrusterClearance` (clear bits plus `nearest`), and `thrusterAim` (60° `k_thruster_fire_cone` fallback).
  - `thruster_housing.hpp/.cpp` is in the same target. `thruster_clearance.hpp` (`ThrusterClearance {clear, nearest, pods}`) is a data leaf.
- `src/unbound/render/entity_effects.hpp/.cpp`: `SuitMeshTable {part_mesh, mannequin_mesh, pod_mesh, housing_mesh, clearance}`, `ThrusterDemand {exhaust, lit, exact_only}`, `thrusterDemand`, `ThrusterPodPoses`, `thrusterPodPoses` (calls `thrusterAim`), and `addThrusters`. In `k_body`/`k_capsule`, `addThrusters` draws a darkened sphere plus an outlet sphere; in `k_mesh` it draws the housing, the pod mesh and a nozzle disc. So the draft's "orb with a spherical cut-out" is not the status quo: mid detail has no cut-out, and the mesh-mode cut-out is cylindrical.
- `src/unbound/render/suit_mesh.hpp/.cpp`: `buildThrusterPod` (ball minus a cylindrical cut-out with a flat floor), `thrusterPodOutlet`, `buildThrusterHousing`, `k_housing_cell_mm`, `podKeepOuts`/`podScaleKeepOuts` (reading `thrusterIdleAxis`). `renderer3d_impl.cpp` fills the table.
- STATUS "Gimballed thruster pods" (~line 347) and the suit-model paragraph (PLAN-plate-redesign-second-pass, PLAN-thruster-housings). ISSUES: "Thruster-pods leftovers", "Thruster-housings leftovers" (a: dark shoulder pods under the yoke; b: housing build cost; d: the embed-limit overshoot; e: pan taste), "Plate-second-pass leftovers". This plan closes the housing items (b) to (e) and supersedes (a).

## Design

### Frames and the jet grid

- Body frame `(right, forward, up)`, origin at the feet (unchanged). A pod's frame is its carrying bone's frame (`thrusterBone`; at rest it equals the body frame).
- Grid direction `k` (`k_jet_directions[k]`, `k = 0..25`): integer components `(out, forward, up)` in `{-1, 0, 1}`, not all zero. The order is lexicographic in `(out, forward, up)` from `(-1, -1, -1)` to `(1, 1, 1)`, skipping `(0, 0, 0)`.
- For a pod on side `σ` (`+1` right, `-1` left), grid direction `k` in its frame is `normalized(σ * out, forward, up)` (`thrusterJetDirection`). So "out" is away from the body's mid-plane and "in" toward it.

### Forbidden grid directions per role (`thrusterForbiddenMask`; predicates on `(o, f, u)` = `(out, forward, up)`)

| Role | Forbidden iff | Count | Draft words |
|---|---|---|---|
| all four mains | `u == 1` or `f == 1` or `(o,f,u) == (-1,0,0)` | 16 | any upward, any forward, opposite side |
| `k_shoulder` | `(o,f,u) == (-1,0,0)` or (`f == 1` and `u == -1`) or (`f == 1` and `o == -1`) | 6 | opposite side, forward-down, forward-inward |
| `k_hip` | `(o,f,u) == (-1,0,0)` or (`f == 1` and (`u == 1` or `u == -1` or `o == -1`)) | 8 | opposite side, forward-up, forward-inward; forward-down (D8) |
| `k_ankle_outer` | `u == 1` or `(o,f,u) == (-1,0,0)` or (`f == 1` and `o == -1`) | 12 | opposite side, forward-inward; any upward (D7) |
| `k_ankle_inner` | `u == 1` or `f == 1` or (`f == 0` and `u == 0`) | 17 | either side, forward toward own foot; any upward, any forward (D7) |

Every role allows `(0, 0, -1)` (down) and `(0, -1, -1)` (down-back, the idle axis).

### Roles, bones, layout (first pass)

- `ThrusterRole { k_main_lower, k_main_upper, k_main_lower_outer, k_main_upper_outer, k_shoulder, k_hip, k_ankle_outer, k_ankle_inner }`.
  - L, the light's pair = `k_main_lower`. M, the medium's pair = `k_main_upper`. H1 = `k_main_lower_outer`. H2 = `k_main_upper_outer`.
- Role sets:
  - light {main_lower, shoulder};
  - medium {main_lower, main_upper, shoulder, ankle_outer};
  - heavy, all eight.
  - Table order is enum order of the present roles, each as a mirror pair (entry `2q` left, `2q + 1` right).
- `thrusterBone`: ankle roles → `k_left_shin`/`k_right_shin` by side; every other role → `k_chest`.
- `ThrusterLayout { pod_radius; right[k_max_thruster_pairs]; pair_count }` with `ThrusterPlacement { role; center }`, the right twins in the body frame. `derivedThrusters(layout)` mirrors them (left = `mirroredAcrossRight`). `k_max_thruster_pairs = 8`; `k_max_thrusters` stays 16.
- First-pass positions. They are a planner's analytic layout: `K = 1.6 r + 5` (orb radius plus the outlet flame radius `0.6 r` plus the 5 mm margin) is the distance a required flame axis keeps from another orb's centre. Steep steps are `(K + 5, 2.5 K)` and flat steps `(2.5 K, K + 5)`, rounded up to 5 mm. Plan 2b replaces them.

Right-twin centres `(right, forward, up)`, mm:

| Role | Light (r 35, K 61) | Medium (r 40, K 69) | Heavy (r 45, K 77) | Rule |
|---|---|---|---|---|
| main_lower | (50, -165, 1055) | (55, -202, 1175) | (60, -260, 1300) | right ≈ 0.75 K (the 45° inward-down flame passes the twin by K); forward = `waist_back - r - 10`; up = `abdomen_joint_up` |
| main_upper | — | (130, -237, 1350) | (140, -340, 1495) | L + steep step; medium behind the pack (`backpack_rear - r - 5`), heavy one `K + 3` behind L (the H1 plane) |
| main_lower_outer | — | — | (255, -260, 1380) | L + flat step, L's depth |
| main_upper_outer | — | — | (335, -340, 1575) | M + flat step, M's depth |
| shoulder | (215, -190, 1570) | (265, -310, 1740) | (340, -425, 1910) | outer edge = drawn shoulder joint's outer edge (`shoulder_half_width + shoulder_joint_radius + inflation - r`); up = `chin_up + 20`; light behind the pack by `r + 1`; medium/heavy also clear of the mains' planes |
| hip | — | — | (265, -360, 1355) | right ≈ shoulder.right − K (trapezoid); up = waist (`(abdomen_joint_up + chest_joint_up) / 2`); behind H1 so the balls are disjoint |
| ankle_outer | — | (240, -135, 115) | (300, -160, 140) | right = `hip_half_width + max(drawn foot half width, drawn shin start radius) + 0.6 r + 5`, rounded; forward = drawn heel − `0.6 r` − 15; up = `ankle_up` |
| ankle_inner | — | — | (70, -160, 140) | right ≈ 0.9 K (the twins' 45° flames pass each other); forward and up as ankle_outer |

### Pack (`k_backpack`, a rounded tapered box, never inflated, undersuit tone)

- `BodyProportions` loses `backpack_half`. It gains `backpack_bottom_up`, `backpack_half_forward`, `backpack_top_half_right` and `backpack_rounding`, and keeps `backpack_bottom_half_right`.
- `BodyLandmarks`:
  - new `waist_back = -(max(abdomen.half_forward, pelvis.half_forward) + inflation)`;
  - `backpack_bottom = backpack_bottom_up`;
  - `backpack_top = yoke_bottom_up`;
  - new `backpack_center_up = backpack_bottom + (backpack_top - backpack_bottom) / 2`;
  - `backpack_forward = waist_back - backpack_half_forward` (front face on the drawn lower back);
  - `backpack_rear = backpack_forward - backpack_half_forward`.
- Part: centre `(0, backpack_forward, backpack_center_up)`; half `(backpack_top_half_right, backpack_half_forward, (backpack_top - backpack_bottom) / 2)`; `taper_bottom_half_right = backpack_bottom_half_right`; `rounding = backpack_rounding`.
- `backpackHalfRightAt(p, up)`: linear from `backpack_bottom_half_right` at `backpack_bottom` to `backpack_top_half_right` at `backpack_top`, clamped to that range.
- Rows:

| Field | Light | Medium | Heavy | Source |
|---|---|---|---|---|
| `backpack_bottom_up` | 1090 | 1215 | 1345 | inner main `up + r` (the pack's lower edge sits on the mains) |
| `backpack_bottom_half_right` | 85 | 95 | 105 | inner main `right + r` (the lower edge spans the inner pair) |
| `backpack_half_forward` | 17 | 20 | 22 | `r / 2`: slim, a pod radius thick |
| `backpack_top_half_right` | 145 | 167 | 207 | mean of the core chest's top and bottom half widths |
| `backpack_rounding` | 14 | 17 | 19 | `backpack_half_forward - 3` (the box solid needs `rounding < half_forward`) |

- Consumer renames: `backpack_half.right` → `backpack_top_half_right`; `backpack_half.forward` → `backpack_half_forward`; `backpack_half.up` → `(L.backpack_top - L.backpack_bottom) / 2`. Landmark names are unchanged. Every arm, carrier, stow, hand-over and swing formula keeps its rule on the new values (D2 of PLAN-mannequin-skeleton). Failures in its family (b) are demoted (Design §Demotion).

### Placement relations (static_asserted per row; the draft's words; plan 2b must keep them)

- R1 Role set, order, mirror pairs and counts as above; `thruster_entries == 2 * describe(type).thruster_count`; every right twin has `right > 0`; every radius equals `pod_radius > 0`; any two balls are disjoint (`|c_i - c_j| >= r_i + r_j`).
- R2 Inner mains:
  - `up + r == L.backpack_bottom`;
  - `forward + r <= L.waist_back` (behind the lower back);
  - `p.backpack_bottom_half_right == right + r`.
- R3 Main shapes (right twins):
  - M: `M.right > L.right`, `M.up > L.up`, and `M.up - L.up > M.right - L.right` (steep).
  - H1: `H1.up > L.up`, `H1.right > M.right`, and `H1.right - L.right > H1.up - L.up` (flat).
  - H2: `H2.up > M.up`, `H2.right > H1.right`, and `H2.right - M.right > H2.up - M.up` (flat).
- R4 Shoulder:
  - `|right + r - (shoulder_half_width + shoulder_joint_radius + inflation)| <= r`;
  - `|up - chin_up| <= 2 r`;
  - `forward + r < -(chest.half_forward + inflation)`.
- R5 Hip:
  - `abdomen_joint_up <= up <= chest_joint_up`;
  - `right < shoulder.right`;
  - `forward + r < L.waist_back`.
- R6 Ankles:
  - outer `right > hip_half_width`; inner `0 < right < hip_half_width`;
  - both `forward < 0` and `|up - ankle_up| <= r`;
  - inner and outer share `forward` and `up`.
- R7 Pack:
  - `0 < backpack_bottom_half_right < backpack_top_half_right`;
  - `0 <= backpack_rounding < backpack_half_forward`;
  - `L.backpack_bottom < L.backpack_top`.

### Clearance (animation, rest pose, body frame)

- `isThrusterObstacle(kind)`: false for `k_upper_arm`, `k_elbow_joint`, `k_forearm` and `k_hand`; true for every other kind (pack included).
- `flameObstaclePart(parts, center, radius, exhaust, length)`:
  - Samples as today: `a_k = min(10 k, length)`, `p_k = center + exhaust * (k_pod_outlet_depth_share * r + a_k)`, `f_k = thrusterFlameRadiusMm(r, a_k, length)`.
  - Returns the lowest index of an obstacle part with `bodyPartOutsideMm(part, p_k) < f_k + k_thruster_clearance_margin_mm` for some `k`, else `nullopt`.
  - No mount exemption, no armour, no pods, no housings.
- `exhaustClearsBody(suit, i, exhaust, length) == !flameObstaclePart(suitBody(suit), pod i…).has_value()`.
- `flameClearsOrb(center, radius, axis, length, orb_center, orb_radius)`: true iff the distance from `orb_center` to the segment `[center + axis * 0.55 r, center + axis * (0.55 r + length)]` is at least `orb_radius + 0.6 r + k_thruster_clearance_margin_mm`. This is the full outlet width along the whole segment: conservative, exact and cheap.
- Table: `ThrusterClearance` loses `nearest` (and `k_thruster_no_clear_cell`). Bit `c` of `clear[i]` is `exhaustClearsBody(suit, i, thrusterClearanceCellRepresentative(c), length)`. The representative is the jet grid direction lying in cell `c` (normalised `(out, forward, up)` read as `(x, y, z)`; the grid is mirror-symmetric, so no side is involved) if there is one, else the cell centre. So at rest a grid direction's bit is its exact clearance.
- `thrusterFieldViolations(parts, pods, length)`:
  - For every pod `i` and every grid direction `k` not in `thrusterForbiddenMask(role_i)`, with `d = thrusterJetDirection(k, side_i)`, it records the obstacle part from `flameObstaclePart` (if any) and every other pod `j` with `!flameClearsOrb`.
  - The result is sorted by `(pod, direction, kind, obstacle)`.
  - `suitThrusterFieldViolations(suit, length)` is the same over `suitBody(suit)` and `suitThrusters(suit)`.
  - This is D2's strict check; plan 2b asserts it empty.

### Fire rule (`thrusterFiring`, animation; pure)

Inputs: the suit, its table, each pod's posed centre and bone axes (world), the heading forward (unit, horizontal), the wanted world exhaust `w` (unit), `lit` and the flame length.

1. `ok_i(v)` for a world direction `v`: with `b = (dot(right_i, v), dot(forward_i, v), dot(up_i, v))`, it holds iff all of:
   - `!thrusterForbidden(role_i, side_i, b)`;
   - `clearance.clear[i].test(thrusterClearanceCell(b))`;
   - `flameClearsOrb(center_i, r_i, v, length, center_j, r_j)` for every `j != i`.
2. Not `lit`: every pod `{axis = boneDirection of k_thruster_idle_axis in its frame, firing = false}`.
3. `E = {i : ok_i(w)}`. If `|E| >= k_thruster_min_firing` (2): pods in `E` get `{w, true}` and every other pod `{w, false}` (dark, following).
4. Otherwise, the fallback:
   - With `h_r = cross(heading_forward, (0,0,1))`, `h_f = heading_forward`, `h_u = (0,0,1)`, take the components `c_a = dot(w, h_a)`. The members are `M = {sign(c_a) h_a : |c_a| >= k_thruster_split_min_share}` (0.25).
   - `cov(m) = |{j : ok_j(m)}|`.
   - Pod `i` in `E`: `{w, true}`.
   - Any other pod with candidates `C_i = {m ∈ M : ok_i(m)}`: if `C_i` is empty, `{w, false}`. Otherwise it fires `{m*, true}`, where `m*` minimises `cov(m)`, then maximises `|c_a|`, then goes first in the order right, forward, up.
   - Worked case (D5), light at rest, `w = normalized(0, 1, -1)` (thrust up-back): `E` is empty. The members are forward and down; `cov(forward) = 2` (the shoulders) and `cov(down) = 4`. So the shoulders fire forward and the mains fire down.
- `thrusterPodPoses` (render) builds the inputs from `torsoSkeletonPose` (centres `restPointOn`, the bone frames) and the heading `detail::headingBasis(aim.frame).horizontal`, then calls `thrusterFiring` with `thrusterDemand`'s exhaust and lit flag. `ThrusterDemand::exact_only` is deleted (every lit pod is exact now; the steadying jets use the same rule).

### Orb (both modes, all suit models)

- The solid is the ball of radius `r` minus the cut sphere. The rim is at `z = h r`, radius `a r`, with `a = k_pod_outlet_radius_share` and `h = k_pod_rim_height_share = 0.8` (`a² + h² = 1`). The floor (deepest point) is at `(0, 0, p r)`, `p = k_pod_outlet_depth_share`.
- The cut sphere has centre `(0, 0, z_c r)` and radius `R r`, with `z_c = (1 - p²) / (2 (h - p)) = 1.395` (`k_pod_cut_center_share`) and `R = z_c - p = 0.845` (`k_pod_cut_radius_share`). Both are constexpr expressions of the two existing shares and `h`.
- `buildThrusterOrb(radius)` (replaces `buildThrusterPod`):
  - The ball rings as today from polar angle `acos(h)` to the lower pole, tone `k_undersuit`, smooth.
  - The dish: `k_pod_segments` × `k_pod_dish_rings` (4) on the cut sphere from the rim to the floor point, normals pointing toward the cut sphere's centre, tone `k_emissive`.
  - Shared rim vertices are not merged across tones (hard edge). Closed, CCW from outside, deterministic.
- `thrusterPodOutlet` (flame base `(0, 0, p r)`, radius `a r`) is unchanged.
- `addThrusters` draws, per pod, `addRigidMesh(pod_mesh[suit], centre, axis frame)` in every suit model with:
  - the mode's palette (`k_body` and `k_capsule`: `mannequinPalette(armor, body)`; `k_mesh`: `suitMeshPalette(armor, body, effect)`), its `k_emissive` entry replaced by `effect_color` (idle) or `lerpToWhite(effect_color, k_thruster_outlet_firing_whiten)` (firing);
  - `emissive_glow = glowForAlpha(k_glow_thruster_outlet_idle, 1)` or `glowForAlpha(k_glow_thruster_outlet_firing, 1)`.
  - No housing, nozzle disc or outlet sphere. Flames, dash, backfire and lighting are unchanged.
- Delete the then-unused `k_thruster_body_darken_scale`, `k_thruster_outlet_offset_scale`, `k_thruster_outlet_radius_scale` and `k_thruster_outlet_idle_alpha`.

### Deletions (D6 and the new rule)

- `src/unbound/animation/thruster_housing.hpp/.cpp` and their tests.
- `buildThrusterHousing`, `k_housing_cell_mm` and `SuitMeshTable::housing_mesh` with its fill.
- The housing and yoke shares in `thruster.hpp`.
- `thrusterAim`, `ThrusterAim`, `thrusterIdleAxis`, `k_boot_shin_back_tilt` and `k_thruster_fire_cone`.
- `ThrusterClearance::nearest`, `k_thruster_no_clear_cell` and `ThrusterDemand::exact_only`.
- `podKeepOuts` keeps its rule with `n = k_thruster_idle_axis`.

### Simulation (P7)

- `arm.root` follows the new pack landmarks, so `firing[k_throw]` (`derivedThrowOffset`) moves. That is the only sim value that changes.
- `k_kernel_identity_hash` is updated in its own commit, message "sim change: throw origin follows the slim pack (PLAN-thruster-orbs)".

### Demotion (as PLAN-mannequin-skeleton Design §Demotion, families (b) and (d) only)

- A failing utility-arm, carrier, stow, rail, hand-over or swing promise (family b) caused by the pack change is demoted: narrowed or removed, its Doxygen says "measured, not promised (PLAN-thruster-orbs, restored in step 3)", and the measured value goes in the table below.
- Mesh-mode envelope, armour and keep-out tests (family d) are demoted alike.
- Tests of pods, housings, `thrusterAim` and the old layout are rewritten to the new contract or deleted with their subject; they are not demoted.

Demoted (filled by the coder):

| Family | Test / assert | Suit | Measured |
|---|---|---|---|

### Dependency edges

- No new targets except the header `unbound/modelling/suit/thruster_field.hpp` inside `//unbound/modelling:suit`.
- `animation:thruster_firing` drops `thruster_housing.*`; it already depends on `:thruster_clearance`, `//unbound/modelling:suit` and `//unbound/modelling:body_solid`.
- No render target gains a dependency. Run `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`.

### Scene shots (`tools/scene_viewer/scenes/`; `--suit-model body` unless stated; both `--size 1280x720` and `1920x1080`; output under `/tmp/unbound_sv/thruster_orbs/<script>/<suit>_<size>_<case>/<camera>/`)

| Script | What | Settings |
|---|---|---|
| `thruster_orbs_a_fields.sh` | Fields of fire and clipping, per suit, cameras `back`, `side`, `top`, `--distance 3000` | Every action held 800 ms from 0, shot at `--at 300`: `idle` (no action, `--at 100`); `up` `jet:800@0`; `down` `jet:800@0,thrust_z:d:800@0`; `forward` `jet:800@0,move:f:800@0`; `back` `jet:800@0,move:b:800@0`; `left` `jet:800@0,move:l:800@0`; `back_up` `jet:800@0,move:b:800@0,thrust_z:u:800@0` (the D5 case); `forward_left_down` `jet:800@0,move:f:800@0,move:l:800@0,thrust_z:d:800@0`; `look_down_up` `look:0,-60@0,jet:800@0`. Leaning bodies, `--spawn air`, held 1600 ms, shot at `--at 1500`: `lean_forward` `jet:1600@0,move:f:1600@0`; `lean_left` `jet:1600@0,move:l:1600@0`; `lean_back_up` `jet:1600@0,move:b:1600@0,thrust_z:u:1600@0`. Plus `up` once with `--suit-model mesh`. |
| `thruster_orbs_b_close.sh` | The orb and its dish, idle and firing | Per suit, `--camera back --distance 1200`, cases `idle` and `up` as above |
| `thruster_orbs_c_pack.sh` | Pack slab on the back | Per suit, `--camera back` and `side`, `--distance 2000`, `--at 100`, `--weapons none,none,none,none,none,none` |

### Public API sketch

```cpp
// unbound/modelling/suit/thruster.hpp

/// \brief What a thruster orb is; it sets the orb's forbidden jet directions
///   (`thrusterForbiddenMask`) and its carrying bone (`thrusterBone`). Mains sit behind the lower
///   back: `k_main_lower` the inner pair (every suit), `k_main_upper` steep up-outward of it
///   (medium, heavy), `k_main_lower_outer` flat up-outward of the lower pair and
///   `k_main_upper_outer` flat up-outward of the upper pair (heavy). `k_shoulder` over and behind
///   the shoulders; `k_hip` at waist height inward of the shoulders (heavy); `k_ankle_outer`
///   backward-outward of the ankle (medium, heavy), `k_ankle_inner` its twin on the inner side
///   (heavy).
enum class ThrusterRole : U8 { k_main_lower, k_main_upper, k_main_lower_outer,
    k_main_upper_outer, k_shoulder, k_hip, k_ankle_outer, k_ankle_inner };

/// \brief The orb's cut-out rim height (share of the ball radius `r`): the rim circle of radius
///   `k_pod_outlet_radius_share * r` lies on the ball at `z = k_pod_rim_height_share * r`
///   (static_asserted: the two squares sum to 1 within 1e-12).
inline constexpr double k_pod_rim_height_share = 0.8;
/// \brief The cut sphere's centre height and radius (shares of `r`): the sphere through the rim
///   whose lowest point is the outlet floor `(0, 0, k_pod_outlet_depth_share * r)`;
///   `(1 - p²) / (2 (h - p))` and that minus `p`, with `p = k_pod_outlet_depth_share`,
///   `h = k_pod_rim_height_share`.
inline constexpr double k_pod_cut_center_share =
    (1.0 - k_pod_outlet_depth_share * k_pod_outlet_depth_share) /
    (2.0 * (k_pod_rim_height_share - k_pod_outlet_depth_share));
inline constexpr double k_pod_cut_radius_share = k_pod_cut_center_share - k_pod_outlet_depth_share;
// k_housing_*, k_yoke_*: deleted.

// unbound/modelling/suit/thruster_field.hpp  (in //unbound/modelling:suit; data leaf)

/// \brief One of the 26 jet directions (movement CSV): integer components in a pod's frame,
///   `out` away from the body's mid-plane, `forward`, `up`; each in {-1, 0, 1}, not all zero.
struct JetDirection { I8 out; I8 forward; I8 up;
                      constexpr bool operator==(JetDirection const&) const = default; };
inline constexpr std::size_t k_jet_direction_count = 26;
/// \brief The 26 jet directions in lexicographic order of `(out, forward, up)` from (-1,-1,-1)
///   to (1,1,1), skipping (0,0,0): index `9(o+1) + 3(f+1) + (u+1)`, minus 1 above 13.
inline constexpr std::array<JetDirection, k_jet_direction_count> k_jet_directions = /* ... */;
/// \brief Bit `k` set iff `k_jet_directions[k] = (o, f, u)` is forbidden for `role`: all mains
///   `u == 1 || f == 1 || (o,f,u) == (-1,0,0)`; `k_shoulder` `(o,f,u) == (-1,0,0) || (f == 1 &&
///   (u == -1 || o == -1))`; `k_hip` `(o,f,u) == (-1,0,0) || (f == 1 && (u != 0 || o == -1))`;
///   `k_ankle_outer` `u == 1 || (o,f,u) == (-1,0,0) || (f == 1 && o == -1)`; `k_ankle_inner`
///   `u == 1 || f == 1 || (f == 0 && u == 0)`. Bits 26..31 are zero. Pure.
[[nodiscard]] constexpr U32 thrusterForbiddenMask(ThrusterRole role);
/// \brief A wanted exhaust within this angle of a forbidden jet direction is forbidden (planner:
///   below half the 35.26° minimum angle between two jet directions, so no allowed jet direction
///   is ever inside it).
inline constexpr DegreeI32 k_thruster_forbidden_cone = 20 * deg;

// unbound/modelling/suit/body_proportions.hpp
// BodyProportions: `backpack_half` removed; adds
//   MilliMeterI32 backpack_bottom_up, backpack_half_forward, backpack_top_half_right,
//   backpack_rounding;   (backpack_bottom_half_right kept)
// BodyLandmarks: adds `waist_back` and `backpack_center_up`; `backpack_bottom`, `backpack_top`,
//   `backpack_forward`, `backpack_rear` change formula. Each field's Doxygen is its expression:
//   waist_back = -(max(abdomen.half_forward, pelvis.half_forward) + inflation);
//   backpack_bottom = backpack_bottom_up; backpack_top = yoke_bottom_up;
//   backpack_center_up = backpack_bottom + (backpack_top - backpack_bottom) / 2;
//   backpack_forward = waist_back - backpack_half_forward;
//   backpack_rear = backpack_forward - backpack_half_forward.

/// \brief The pack's half width at height `up`: `backpack_bottom_half_right` at
///   `bodyLandmarks(p).backpack_bottom`, `backpack_top_half_right` at `.backpack_top`, linear
///   between (integer, `/` truncates), clamped outside. \pre `backpack_bottom < backpack_top`.
[[nodiscard]] constexpr MilliMeterI32 backpackHalfRightAt(BodyProportions const& p,
                                                          MilliMeterI32 up);

// unbound/modelling/suit/body.hpp
// buildCoreBody's k_backpack: k_box, centre (0, L.backpack_forward, L.backpack_center_up), half
// (backpack_top_half_right, backpack_half_forward, (L.backpack_top - L.backpack_bottom) / 2),
// taper_bottom_half_right = backpack_bottom_half_right, rounding = backpack_rounding;
// buildBody's k_backpack equals it (never inflated).

// unbound/modelling/suit/suit_geometry.hpp

/// \brief One right-twin orb of a layout: its role and centre in the body frame (`right > 0`).
struct ThrusterPlacement { ThrusterRole role; FrameOffsetMm center;
                           constexpr bool operator==(ThrusterPlacement const&) const = default; };
inline constexpr std::size_t k_max_thruster_pairs = 8;
/// \brief A suit's orbs: one ball radius, `pair_count` right twins in role order.
struct ThrusterLayout { MilliMeterI32 pod_radius;
                        std::array<ThrusterPlacement, k_max_thruster_pairs> right;
                        U8 pair_count; };
/// \brief `2 * layout.pair_count`.
[[nodiscard]] constexpr U8 thrusterEntries(ThrusterLayout const& layout);
/// \brief The orbs of `layout` in mirror pairs: entry `2q` is `{mirroredAcrossRight(right[q].center),
///   pod_radius, k_left, right[q].role}`, entry `2q + 1` is `{right[q].center, pod_radius,
///   k_right, right[q].role}`; entries from `thrusterEntries(layout)` on are `{}`.
/// \pre `pair_count <= k_max_thruster_pairs`; every `right[q].center.right > 0`.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    ThrusterLayout const& layout);
/// \brief `k_left_shin`/`k_right_shin` (by `g.side`) for the ankle roles, `k_chest` otherwise.
[[nodiscard]] constexpr Bone thrusterBone(ThrusterGeometry const& g);
// SuitGeometryInputs::thrusters is a ThrusterLayout. k_suit_geometries' \detail replaces its
// thruster clause by R1..R7 (Design §Placement relations), each static_asserted.

// src/unbound/animation/thruster_clearance.hpp
/// \brief `clear[i]` bit `c` set: pod `i` of `suitThrusters(suit)` clears the body along cell
///   `c`'s representative direction (`thrusterClearanceCellRepresentative`). Entries at or past
///   `pods` have no bit set.
struct ThrusterClearance { std::array<std::bitset<k_thruster_clearance_cells>, k_max_thrusters> clear{};
                           std::size_t pods = 0; };

// src/unbound/animation/thruster_firing.hpp

/// \brief The direction every orb rests along when the suit does not jet, in its bone's axes:
///   down-back, `(0, -1/sqrt 2, -1/sqrt 2)`.
inline constexpr Vec3<double> k_thruster_idle_axis = /* ... */;
/// \brief The fewest orbs that must fire along the exact wanted exhaust before the fallback
///   split is skipped (developer: "none or single thrusters firing" is no solution).
inline constexpr std::size_t k_thruster_min_firing = 2;
/// \brief A heading-frame component of the wanted exhaust takes part in the fallback split when
///   its magnitude is at least this (engineering: about 14.5°).
inline constexpr double k_thruster_split_min_share = 0.25;

/// \brief The unit direction of jet direction `k` for an orb on `side`, in its bone's axes
///   `(x, y, z) = (right, forward, up)`: `normalized(σ out, forward, up)` of
///   `k_jet_directions[k]`, `σ = +1` for `k_right`, `-1` for `k_left`. \pre `k < 26`.
[[nodiscard]] Vec3<double> thrusterJetDirection(std::size_t k, ThrusterSide side);

/// \brief Whether exhaust `d` (bone axes, non-zero, any length) is forbidden for an orb of
///   `role` on `side`: true iff the angle between `normalized(d)` and
///   `thrusterJetDirection(k, side)` is strictly below `k_thruster_forbidden_cone` for some bit
///   `k` of `thrusterForbiddenMask(role)`. Mirror rule: `thrusterForbidden(role, k_left, d)`
///   equals `thrusterForbidden(role, k_right, d with x negated)`. Scale-invariant. \pre `d != 0`.
[[nodiscard]] bool thrusterForbidden(ThrusterRole role, ThrusterSide side, Vec3<double> const& d);

/// \brief False for `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand` (the arms are reworked
///   in steps 3 and 5); true for every other kind, `k_backpack` included.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind);

/// \brief The lowest index in `parts` of an obstacle (`isThrusterObstacle`) that the flame of an
///   orb at `center` (mm, same frame as `parts`) with ball `radius`, along unit `exhaust`, of
///   length `length`, comes too close to; `nullopt` when it clears every obstacle.
/// \pre `exhaust` unit; `length >= 0`.
/// \detail Samples `a_k = min(10 k, length)` for `k = 0, 1, ...` up to and including `length`,
///   points `p_k = center + exhaust * (k_pod_outlet_depth_share * r + a_k)`, flame radius
///   `f_k = thrusterFlameRadiusMm(radius, a_k, length)`; part `j` is too close iff
///   `bodyPartOutsideMm(parts[j], p_k) < f_k + k_thruster_clearance_margin_mm` for some `k`.
///   An implementation may stop sampling once every remaining sample provably clears; the result
///   is as if every sample were tested. Pure, deterministic.
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
    Vec3<double> const& center, MilliMeterI32 radius, Vec3<double> const& exhaust,
    MilliMeterF64 length);

/// \brief `!flameObstaclePart(suitBody(suit), c, r, exhaust, length).has_value()` for pod
///   `index` of `suitThrusters(suit)` (centre `c`, radius `r`), at rest. Other orbs are not
///   obstacles here (`flameClearsOrb`). \pre `suit` valid; `index < suitThrusters(suit).size()`;
///   `exhaust` unit; `length >= 0`.
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief Whether an orb's flame clears another orb: true iff the distance from `orb_center` to
///   the segment from `center + axis * (k_pod_outlet_depth_share * r)` to `center + axis *
///   (k_pod_outlet_depth_share * r + length)` (`r = radius`) is at least `orb_radius +
///   k_pod_outlet_radius_share * r + k_thruster_clearance_margin_mm` (the full outlet width
///   along the whole flame). Equality clears. Pure. \pre `axis` unit; `length >= 0`.
[[nodiscard]] bool flameClearsOrb(Vec3<double> const& center, MilliMeterI32 radius,
                                  Vec3<double> const& axis, MilliMeterF64 length,
                                  Vec3<double> const& orb_center, MilliMeterI32 orb_radius);

/// \brief What blocks a required flame in `thrusterFieldViolations`.
enum class FieldObstacleKind : U8 { k_body_part, k_orb };
/// \brief Pod `pod`'s flame along allowed jet direction `direction` meets `obstacle` (a part
///   index or an orb index).
struct FieldViolation { std::size_t pod; std::size_t direction; FieldObstacleKind kind;
                        std::size_t obstacle;
                        constexpr bool operator==(FieldViolation const&) const = default; };

/// \brief Every strict-field failure of `pods` over `parts` at rest (developer D2): for every pod
///   `i` and every jet direction `k` whose bit is clear in `thrusterForbiddenMask(role_i)`, with
///   `d = thrusterJetDirection(k, side_i)`: `{i, k, k_body_part, j}` for `j =
///   flameObstaclePart(parts, c_i, r_i, d, length)` when it has a value, and `{i, k, k_orb, j}`
///   for every `j != i` with `!flameClearsOrb(c_i, r_i, d, length, c_j, r_j)`. Sorted by
///   `(pod, direction, kind, obstacle)`. Empty means every orb can fire along every jet direction
///   its role allows. Pure, deterministic. \pre `length >= 0`; every pod's `radius > 0`.
[[nodiscard]] std::vector<FieldViolation> thrusterFieldViolations(
    std::span<BodyPart const> parts, std::span<ThrusterGeometry const> pods,
    MilliMeterF64 length);
/// \brief `thrusterFieldViolations(suitBody(suit), suitThrusters(suit), length)`. \pre suit valid.
[[nodiscard]] std::vector<FieldViolation> suitThrusterFieldViolations(suit::SuitType suit,
                                                                      MilliMeterF64 length);

/// \brief The direction a cell's table bit is evaluated along: the normalised jet direction
///   `(out, forward, up)` read as `(x, y, z)` whose `thrusterClearanceCell` is `cell`, if one is
///   (at most one is), else `thrusterClearanceCellCenter(cell)`. \pre `cell < cells`.
[[nodiscard]] Vec3<double> thrusterClearanceCellRepresentative(std::size_t cell);

/// \brief The body table of `suit`: `pods = suitThrusters(suit).size()`; bit `c` of `clear[i]`
///   set iff `exhaustClearsBody(suit, i, thrusterClearanceCellRepresentative(c), length)`.
///   Mirror symmetry as today for mirror pairs. Built once per suit at start-up.
///   \pre suit valid; `length >= 0`.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length);
// thrusterClearanceCell, thrusterClearanceCellCenter, thrusterFlameRadiusMm: unchanged.
// thrusterAim, ThrusterAim, thrusterIdleAxis, k_boot_shin_back_tilt, k_thruster_fire_cone: deleted.

/// \brief One orb as posed: centre (world, mm) and its carrying bone's axes (world).
struct ThrusterPodInput { Vec3<double> center_mm; Vec3<double> right; Vec3<double> forward;
                          Vec3<double> up; };
/// \brief One orb's decision: the unit world axis its cut-out faces, and whether it fires.
struct ThrusterFire { Vec3<double> axis; bool firing = false; };

/// \brief Whether orb `index` may fire along world direction `v`: `!thrusterForbidden(role,
///   side, b)`, `clearance.clear[index].test(thrusterClearanceCell(b))` with `b = (dot(right, v),
///   dot(forward, v), dot(up, v))` of `pods[index]`, and `flameClearsOrb(pods[index].center_mm,
///   r, v, length, pods[j].center_mm, r_j)` for every `j != index` (role, side, radii from
///   `suitThrusters(suit)`). \pre as `thrusterFiring`; `index < pods.size()`; `v` unit.
[[nodiscard]] bool thrusterPodAllows(suit::SuitType suit, ThrusterClearance const& clearance,
    std::span<ThrusterPodInput const> pods, std::size_t index, Vec3<double> const& v,
    MilliMeterF64 length);

/// \brief Every orb's axis and firing for the wanted world exhaust `exhaust` (developer D3–D5).
/// \pre `suit` valid; `clearance` is `buildThrusterClearance(suit, length)`; `pods.size() ==
///   suitThrusters(suit).size()`; each pod's axes orthonormal; `heading_forward` unit with zero z;
///   `exhaust` unit; `length >= 0`. Entries at or past `pods.size()` are value-initialised.
/// \detail With `ok_i(v) = thrusterPodAllows(suit, clearance, pods, i, v, length)`:
///   1. `!lit`: every orb `{F_i(k_thruster_idle_axis), false}` (`F_i(a) = a.x right_i + a.y
///      forward_i + a.z up_i`).
///   2. `E = {i : ok_i(exhaust)}`; `|E| >= k_thruster_min_firing`: `i ∈ E` `{exhaust, true}`,
///      every other `{exhaust, false}` (dark orbs follow).
///   3. Otherwise: `h_r = (heading_forward.y, -heading_forward.x, 0)`, `h_f = heading_forward`,
///      `h_u = (0, 0, 1)`, `c_a = dot(exhaust, h_a)`; members `m_a = sign(c_a) h_a` for every `a`
///      with `|c_a| >= k_thruster_split_min_share`; `cov(m) = |{j : ok_j(m)}|`. Orb `i ∈ E`:
///      `{exhaust, true}`. Other orb `i`: candidates `{m_a : ok_i(m_a)}`; none: `{exhaust,
///      false}`; else `{m*, true}` with `m*` the candidate of least `cov`, then largest `|c_a|`,
///      then first of right, forward, up.
///   Every firing orb's axis is `exhaust` or one member. Pure, deterministic.
[[nodiscard]] std::array<ThrusterFire, k_max_thrusters> thrusterFiring(
    suit::SuitType suit, ThrusterClearance const& clearance,
    std::span<ThrusterPodInput const> pods, Vec3<double> const& heading_forward,
    Vec3<double> const& exhaust, bool lit, MilliMeterF64 length);

// src/unbound/render/suit_mesh.hpp

inline constexpr int k_pod_dish_rings = 4;
/// \brief A thruster orb of ball radius `radius` (mm) in its own frame, `+z` the exhaust: the
///   ball minus the cut sphere (centre `(0, 0, k_pod_cut_center_share r)`, radius
///   `k_pod_cut_radius_share r`). Ball surface: `k_pod_segments` x `k_pod_rings`, ring `i` at
///   polar angle `acos(h) + (pi - acos(h)) i / k_pod_rings` from `+z` (`h =
///   k_pod_rim_height_share`), then the lower pole; smooth (each normal its unit position, 1e-3);
///   tone `k_undersuit`. Dish: `k_pod_segments` x `k_pod_dish_rings` on the cut sphere from the
///   rim (radius `k_pod_outlet_radius_share r` at `z = h r`) to the floor point `(0, 0,
///   k_pod_outlet_depth_share r)`, each normal the unit vector from the vertex to the cut sphere's
///   centre, tone `k_emissive`; the rim is duplicated per tone (hard edge). Every vertex within
///   `r` of the origin (1e-3); every dish vertex on the cut sphere (1e-3) with `p r <= z <= h r`;
///   no other tones. Closed (every geometric edge has two faces), counter-clockwise seen from
///   outside, deterministic. \pre `radius > 0`; otherwise the mesh is empty.
[[nodiscard]] EntityMeshData buildThrusterOrb(float radius);
// buildThrusterPod, buildThrusterHousing, k_housing_cell_mm: deleted. thrusterPodOutlet unchanged.

// src/unbound/render/entity_effects.hpp
// SuitMeshTable: housing_mesh removed; pod_mesh[s] = buildThrusterOrb(pod radius of s).
// ThrusterDemand: exact_only removed (contract otherwise unchanged).

/// \brief The orbs of `state` posed on the drawn torso.
/// \pre as today.
/// \detail `torso = torsoSkeletonPose(state, aim.frame, motion)`; `count =
///   suitThrusters(state.suit_type).size()`; orb `i` (bone `B = thrusterBone(spec)`, frame `F =
///   torso.bones[B]`) has `center_mm = restPointOn(suit, torso, B, spec.center)` and input axes
///   `F.right, F.forward, F.up`; with `D = thrusterDemand(state, debug, torso.bones[k_right_foot].up)`
///   and `fires = thrusterFiring(suit, clearance, inputs, detail::headingBasis(aim.frame).horizontal,
///   D.exhaust, D.lit, k_thruster_flame_length_mm)`, `pods[i] = {center_mm, fires[i].axis,
///   fires[i].firing}`. Each chest orb's centre, expressed in the posed `k_backpack` part's frame,
///   does not depend on `aim` or `motion` (1e-6 mm); each ankle orb's likewise in its `k_shin`
///   part's frame. Pure.
[[nodiscard]] ThrusterPodPoses thrusterPodPoses(/* unchanged parameters */);
// addThrusters: per orb `addRigidMesh(meshes.pod_mesh[suit], ...)` in every model as Design
// §Orb; no housing, nozzle disc or outlet sphere; flames, dash, backfire unchanged.
```

## Acceptance criteria

Each holds for every suit unless stated.

- A1 `ThrusterRole`, the role sets, the order, `thrusterBone` and `derivedThrusters` follow Design §Roles. `thruster_entries == 2 * describe(type).thruster_count` (4, 8, 16 by the concept row). No identifier of the old roles, `thrusterAim`, `thrusterIdleAxis`, `k_thruster_fire_cone`, `exact_only`, `nearest` or any housing symbol remains in `src/`, `unbound/` or `tools/`.
- A2 `k_suit_geometry_inputs` carries the Design tables (positions and pack rows). R1 to R7 are static_asserted.
- A3 `thrusterForbiddenMask` matches the table predicates for every role and all 26 directions. Down and down-back are allowed for every role.
- A4 `thrusterFiring` follows its Doxygen. With the light at rest and the exhaust `normalized(0, 1, -1)`, all four orbs fire: both shoulder orbs along `(0, 1, 0)` and both mains along `(0, 0, -1)`.
- A5 Not jetting, every orb's drawn cut-out faces down-back in its bone's frame. While jetting, every dark orb faces the wanted exhaust.
- A6 The pack is the Design §Pack part on every suit: its bottom face at `backpack_bottom_up` (the inner mains' tops), its front face at `waist_back`, its top at `yoke_bottom_up`, narrower at the bottom than the top, with rounded edges, undersuit tone, not inflated.
- A7 Every orb, in every suit model, is the `buildThrusterOrb` mesh with a glowing dish (effect colour, brighter and whitened while firing). No housing, nozzle disc or outlet sphere is drawn. Flames start at the dish floor.
- A8 `suitThrusterFieldViolations(suit, 3000 mm)` and the coverage counts (Test contract) are computed and logged by a test, not asserted.
- A9 Simulation: only `firing[k_throw]` changes. `k_kernel_identity_hash` is updated in one commit with the stated message. No other physics test changes except ones pinning the old throw-origin literal, rewritten to the relation.
- A10 Every demotion is in the table with its measured value. None falls outside families (b) and (d).
- A11 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The three scene scripts run with the already-built binary and write both window sizes.

## Test contract

Never pin a position, radius, pack size or count literal beyond the concept row's 2/4/8 pairs and the documented predicates. Pin relations, predicates, symmetry and the documented formulas.

- `k_jet_directions`: 26 distinct, every component in {-1, 0, 1}, none zero, strictly increasing in lexicographic `(out, forward, up)`, and the documented index formula.
- `thrusterForbiddenMask`: for every role and every `k`, bit `k` equals the role's documented predicate; bits 26..31 are zero. Relations: down and down-back are allowed for every role; mains forbid every direction with `up == 1` or `forward == 1`; `k_ankle_inner` forbids both horizontal side directions. Do not test the counts as separate literals.
- `thrusterJetDirection`: unit; `k_right` equals the normalised triple; `k_left` is that with x negated.
- `thrusterForbidden`:
  - Classes: exactly a forbidden jet direction → true; 19° off it toward an allowed jet direction → true; at least 21° from every forbidden jet direction → false; every allowed jet direction → false.
  - Mirror rule; scale invariance (×0.5, ×3).
  - Do not test exactly 20°. `d == 0` is a precondition violation: do not test.
- `isThrusterObstacle`: the four arm kinds false, every other kind true.
- `flameObstaclePart`, using hand-made `BodyPart` spans:
  - Empty span → `nullopt`.
  - A sphere on the axis → its index; the same sphere behind the orb (opposite the exhaust) → `nullopt`.
  - Two hits → the lower index; an arm-kind part on the axis → ignored.
  - A sphere beside the axis whose surface lies `f_0 + margin + 1` from the outlet sample → clear, and at `- 1` → hit.
  - `length == 0` samples only the outlet.
- `exhaustClearsBody`: equals `!flameObstaclePart(suitBody(suit), …)` for every pod and a sample of directions. For every pod, the exhaust that points from the orb's centre at its suit's chest-part centre does not clear.
- `flameClearsOrb`:
  - An orb on the axis inside the segment → false; behind the start → true; beyond the end (farther than `orb_radius + 0.6 r + margin` past it) → true.
  - Exactly at the clearance distance → true; 1 mm less → false.
  - Symmetric under a rigid motion of all inputs.
- `thrusterFieldViolations`, using hand-made inputs:
  - One pod alone in empty space → empty.
  - Two pods where one sits straight below the other at 1 m → contains `{upper, index of (0,0,-1), k_orb, lower}` and not the reverse (up is forbidden for mains; use the mains role).
  - Sorted; deterministic.
  - `suitThrusterFieldViolations` equals the span form on the suit tables.
- `thrusterClearanceCellRepresentative`: for each jet direction `g`, the cell of `normalized(g)` maps back to `g`; for a cell containing no jet direction, it is the centre. `buildThrusterClearance`: bit `c` equals `exhaustClearsBody` at the representative for a sample of cells; mirror symmetry for mirror pairs; nothing set past `pods`.
- `thrusterPodAllows`/`thrusterFiring`. Use rest inputs (`center_mm` = the pod's body-frame centre, axes the identity, heading `(0, 1, 0)`) and the real tables:
  - Not lit → every orb not firing, axis the idle axis.
  - Lit, for each of the 26 jet directions as `exhaust`: when at least 2 orbs allow it, the firing set equals `{i : thrusterPodAllows(...)}` and every axis is `exhaust`. Otherwise, every firing axis is `exhaust` or a member as documented, and every firing orb allows its axis.
  - Dark orbs' axes equal `exhaust`.
  - A4's light case exactly.
  - Rotating all inputs, the heading and the exhaust by one yaw rotates the axes and keeps the firing set.
  - Swapping left and right (mirror inputs and exhaust) swaps mirror-pair results.
- `derivedThrusters`/`thrusterBone`: mirror pairs, sides, roles and radii as documented, zeros past the count, the bone mapping. The role set per suit by the documented lists.
- Pack: `bodyLandmarks` fields equal their expressions. The `k_backpack` part fields are as documented, identical in the core and drawn layers. `backpackHalfRightAt` at the bottom, at the top, at the midpoint and clamped.
- `buildThrusterOrb`: every documented vertex property per tone; closed; deterministic; non-empty for `radius > 0` and empty for `0`; the deepest dish vertex is the floor point.
- `thrusterPodPoses`: the frame-invariance consequence; the firing per orb equals `thrusterFiring` on the documented inputs.
- Measured (A8, `size = "large"` allowed): per suit, log `suitThrusterFieldViolations(suit, 3000 mm)` grouped by (pod role, side, direction, obstacle). Also log, per suit and each of the 26 world exhausts, the firing count from `thrusterPodPoses` with `state.body.jetting` set and the force breakdown's thrust along minus the exhaust, in these poses:
  - rest;
  - `root_pitch = ±k_air_lean_max`;
  - `root_roll = ±k_air_lean_max`;
  - the standing body-motion target at view pitch ±60°.
  Assert only that the results are finite and that the test runs.
- Smoke: a `stepWorld` scenario (as the existing render-sim smoke) with one jetting agent per suit for 2 s and changing directions. Every frame's `thrusterPodPoses` has `count == suitThrusters(suit).size()`, unit finite axes, and at least one firing orb while lit.
- Kernel identity: only the hash constant changes.
- Must not be tested: position, pack and radius literals; `k_pod_dish_rings`; vertex counts; colours beyond the documented tone mapping; the glow levels.

## Playtest steps

Settings: `./play --host`, `testbed` map, Settings → graphics `suit_model = body`, third person (Z). Bind `bind_up` to E in Settings → Keys. A second client `./play --connect 127.0.0.1` watches the first from the side and from behind. Spawn as Light, Medium and Heavy in turn (loadouts 1 to 3), at 1280×720 then 1920×1080.

1. Stand still.
   - Correct: round orbs behind the lower back (the heavy's in two nested V's), over and behind the shoulders at chin height, the heavy's at the waist inward of the shoulders, and at the ankles (medium and heavy). Each dish faces down-back with a faint glow in your effect colour. A slim rounded slab sits on the back with its bottom edge on the inner mains.
   - Wrong: cups, collars or a pan around the orbs; an orb inside the body or the pack; a pack that floats or is thick.
   - Over-corrected: orbs so far from the body that they read as detached props. Plan 2b judges compactness, so note it.
2. Hover (Mouse Right).
   - Correct: every orb that can fire downward fires straight down from its dish.
   - Wrong: a flame through the suit, the pack or another orb; a flame not from a dish.
3. Light: Mouse Right + S + E (thrust up and back).
   - Correct: the mains fire down and the shoulder orbs fire forward together (the developer's case).
   - Wrong: no flame, or a single flame.
4. Mouse Right + A, then + D.
   - Correct: the orbs on the side you push away from fire outward. The other side's dark orbs turn their dishes the same way, unlit.
5. Settings → `suit_model = mesh`, then back to `body`.
   - Correct: the same free orbs in both modes; mesh mode has no housings; the switch needs no restart.
6. Jet in flight (lean) and look down while hovering.
   - Correct: orbs ride the torso.
   - Known, plan 2b: some orbs going dark or a flame grazing an orb under lean are accepted here and judged after the layout search.

## Sequencing

1. **Field data (green).** Append the eight new enumerators to `ThrusterRole` after the old six; nothing uses them yet, and every existing switch gains a `k_main_lower`..`k_ankle_inner` group that returns what `k_main` returns. Add `thruster_field.hpp` (`JetDirection`, `k_jet_directions`, `thrusterForbiddenMask` over the new enumerators, returning 0 for the old ones, `k_thruster_forbidden_cone`) with its tests. Step 3 deletes the old enumerators, which puts the new ones in the documented order.
2. **Remove housings (green).** Delete `thruster_housing.*` with its tests and BUILD entries; remove the housing logic from `exhaustClearsBody`, `buildThrusterHousing`, `housing_mesh` and its fill, and the `k_housing_*`/`k_yoke_*` constants. `addThrusters` stops drawing housings. The old roles and the old rule are still in place.
3. **Layout and pack switch (one commit series; builds at its end):**
   - (a) `ThrusterPlacement`, `ThrusterLayout`, `derivedThrusters(layout)`, `thrusterBone`; the old `ThrusterRole` enumerators deleted.
   - (b) The pack fields, landmarks, part and `backpackHalfRightAt`; the consumer renames.
   - (c) The rows (positions and pack); R1 to R7 replacing the old thruster clauses.
   - (d) `k_thruster_idle_axis`, `isThrusterObstacle`, `flameObstaclePart`, the new `exhaustClearsBody`; delete `thrusterAim`, `ThrusterAim`, `thrusterIdleAxis`, `k_boot_shin_back_tilt` and `k_thruster_fire_cone` (they name the old roles). `podKeepOuts` switches to `k_thruster_idle_axis`.
   - (e) A temporary `thrusterAim` replacement inside `thrusterPodPoses`: an orb fires iff lit and its body bit for the exhaust's cell is set, along the exhaust; otherwise it rests at the idle axis. Step 4 replaces it.
   - (f) Rewrite the thruster, layout and pack tests. Demote family (b)/(d) failures and fill the table.
   - (g) `k_kernel_identity_hash` in its own commit.
   - A failure outside families (b) and (d) is a stop condition.
4. **Fire rule (green).** `thrusterJetDirection`, `thrusterForbidden`, `flameClearsOrb`, `thrusterClearanceCellRepresentative`; `ThrusterClearance` without `nearest`; `thrusterPodAllows`, `thrusterFiring`; `thrusterPodPoses` on it, replacing step 3's temporary rule; `exact_only` removed; tests.
5. **Orb mesh (green).** `buildThrusterOrb` and its cut-out constants; `addThrusters` per Design §Orb in every model; the unused tuning constants deleted; tests.
6. **Measurement, scripts, smoke (green).** `thrusterFieldViolations`/`suitThrusterFieldViolations` with tests; the measured test (A8); the smoke; the three scene scripts. Run the scripts at both sizes for the art critic, who judges A5, A6, A7 and the orb look, not the fields.

This plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/thruster_*`, `render/entity_effects*`, `render/suit_mesh*` or `render/renderer3d_impl.cpp`. PLAN-thruster-layout starts after it merges.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
- (1) A test outside families (b) and (d) fails after step 3: sim (other than the throw origin and the hash), net, replay, body-motion promises, or anything else.
- (2) The light's A4 case does not hold with the first-pass light layout. Report the field violations of the light's mains and shoulders; do not move positions beyond ±10 mm per axis to fix it.

## Out of scope / follow-ups

- PLAN-thruster-layout (plan 2b): the position search, the strict-field and coverage assertions, and the art round on fields of fire.
- Step 4: housings and yokes meshed around the plan-2b positions; pack integration; mesh-mode armour keep-outs for the orbs.
- Step 3: arm roots, stows and carriers on the new pack (the demoted family-b promises).
- Pod slew rate (aims still snap; ISSUES "Thruster-pods leftovers" (i)).
- The CSV row "main parts in legs" is not followed by the draft's layout (the ankle orbs are minor). Noted for the developer, no action.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (concept rows, developer decisions D1–D9, planner engineering choices P1–P7, the analytic first pass with its rule column).
- [x] No new dependency edge violates MAP.md; no include cycle (one new header inside `//unbound/modelling:suit`; animation and render edges unchanged or removed).
- [x] Simulation invariants hold: `stepWorld` stays pure; the only sim value change is the throw origin, with the hash update.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
