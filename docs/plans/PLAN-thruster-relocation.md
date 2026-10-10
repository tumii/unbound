# PLAN-thruster-relocation: one Ø80 pod everywhere, every orb placed by a fixed rule from the body, a declared field of fire per role with zero exhaust hits, plain stalks instead of mounts

Status: ready (developer approved the decisions D1-D7 on 2026-10-10)
High pair: no (analytic rules, no search; the sim and the kernel hash are unchanged; most of the diff deletes code)
Backlog source: none. The developer's prompt in the planning session of 2026-10-10 is the draft (quoted under "Draft" below). It overrides the thruster positions of the merged PLAN-compact-pods (`git show 0890a65^2:docs/plans/PLAN-compact-pods.md`) and supersedes `docs/backlog/shoulder-thruster-redesign.md` and the thruster bullets of `docs/backlog/plate-redesign-second-pass-light-and-thrusters.md`.
Concept sources:
- `guidance/unbound - armors - public summary.csv` row ",general,""build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""". The mains sit at the lower back and the feet carry pods.
- The same file, row ",style,""thrusters are permissive features, slightly glowing when inactive, brightly when active. ...""". The orb look and glow are unchanged.
- `guidance/unbound - numbers - armors.csv` row ",#thrusters,2,4,8" with `guidance/deviation-thruster-orb-pairs.md` (accepted: each CSV thruster is one mirrored orb pair). That gives light 2 pairs, medium 4, heavy 8, as today.
- `guidance/unbound - movement.csv` row "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions". The fields of fire are sets of these 26 directions.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**Runs first in the player-model queue**, before PLAN-high-base-short-arm, PLAN-body-flow and PLAN-armor-refit. Those three plans carry an "Amendment (PLAN-thruster-relocation)" block that removes what this plan deletes. The coder checks before step 1 that `0890a65` (compact-pods) is an ancestor of `HEAD` and that none of those three plans has merged (`git log --oneline | grep -E 'Merge PLAN-(high-base-short-arm|body-flow|armor-refit)'` is empty). Otherwise stop and report.

## Draft (developer, 2026-10-10, verbatim)

> The former search patterns results were not satisfactory, hence we will use a simple yet almost as complete solution:
> All thrusters pods shall have the same diameter, the exhaust has half that diameter.
> For all collision checks, the body around the exhaust may clip, though the exhausts must remain free of the other orbs at all time/allowed rotations.
> Light: Main thrusters are two at the lower back in a horizontal line. Center distance such that the exhausts never touch the other orb when swiveled 45 degree to the side of the other orb. Shoulders: behind the body and to the side such that the stow space is not affected (free line of fire to directly below), high enough such that it can fire directly forward (no clipping of exhaust with shoulders).
> Medium: As light plus: Main thrusters: have an additional pair further up and sideways such that the left side can fire completely to the left and vice versa and that both can fire completely down as well as in all backwards downwards and backwards horizontal directions (except to the other side). Shoulders: if required, further out to not hit the new main thrusters (but should from the shoulder geometry have moved out already). Feet: thrusters, 1 per foot, at the back of the chins, lower end roughly at ankle height. Must have free fire directly down and sidewards down as well as sidewards up and all back directions.
> Heavy: as medium plus: Main thrusters: 4 in the bottom row, the sidewards upwards as medium and an additional pair, more backwards and above .75 diameter, centered between the left and right horizontal ones, respectively. Waist: an additional pair 1 diameter higher than the highest main thruster, of to the side to be able to fire forward and just far enough back to be able to fire downwards freely. Shoulders: adapt further outwards if required due to waist thrusters (shoulder should be the furthest out). Feet: at height of the existing ones but to the outside of the chin, able to fire down, behind and even forwards freely.
> The layout allows all thrusters backwards and downwards plus most of the respective side directions. Feet will get more fire range if they are animated to point in the target direction (out of scope).

## Developer decisions (planning session 2026-10-10)

- D1 **One pod size on every suit.** Ball radius `R` = 40 mm (Ø80). The exhaust (the dish rim and the flame's outlet) has radius `R/2` = 20 mm (Ø40).
- D2 **Plain stalks replace the mounts.** The shoulder struts with Y-yokes, the pans, bosses and connectors, the mount rows and the search tool are deleted. Each orb gets one straight tube of radius `R/2` from its centre to a per-role anchor inside its host. Stalks are drawn in mesh mode only. They are never obstacles of any check and are never checked. The arm sockets and the integrated pack stay.
- D3 **Runs first.** Orb positions become `constexpr` rules on `BodyProportions`, so a later body change moves the orbs with no re-search. The queued plans are amended (see their amendment blocks).
- D4 **The clip rule.** An orb's ball (the housing around the exhaust) may intersect the body, the pack and other orbs. Every exhaust must clear three things: the other orbs, the drawn body except the arms (`isThrusterObstacle`), and the stowed guns. An exhaust here is a column of radius `R/2`, swept the full drawn flame length (3 m) from the outlet along each jet direction of the pod's field. This is asserted at rest on every suit.
- D5 **The outermost bottom-row pair fires straight sideways.** This is `k_main_lower` on the light and medium and `k_main_lower_outer` on the heavy. Developer: "the outmost side main thrusters shall all also be able to fire directly sidewards (so two flames for light)". On the medium and heavy that jet passes under the `k_main_upper` ball, which sits `⌈K⌉₅` higher ("they are moved upwards accordingly"). The heavy's inner `k_main_lower` keeps sideways forbidden, because its outward jet would hit the outer main at the same height.
- D6 **Lower mains at belt height.** Developer: "the height for the lower main thrusters shall always be roughly such that the upper end of the orb is approximately the belt height". Belt height is `abdomen_joint_up`, the top of the pelvis block (about 0.60 × stature, the iliac crest). Every bottom-row orb's top is there. No jet starts below the buttocks any more.
- D7 **The medium's stow fit becomes measured.** D6 raises the mains, and `derivedStowFloor` (unchanged) puts the small stow above the highest main. On the medium the small stow then likely enters the medium stow. `stowFitDeferred` returns true for the medium as well as the heavy: the depth is logged, not asserted. The stows are re-laid by the step 5 carrier re-plans. Every thruster check stays asserted.
- Planner decisions inside the draft:
  - P1 A foot's "sidewards" means outward only. An inward side jet from behind the shin crosses the other leg.
  - P2 Inward sideways (`(-1, 0, 0)`) is forbidden for every role. Outward sideways is allowed only for the outermost bottom-row pair (D5), `k_main_upper`, the shoulders, the waist and the feet.
  - P3 Every orb stays inside the suit's hit capsule (today's rule, kept). On the light this pulls the shoulder orb forward until its ball touches the capsule wall (Design §Rules, shoulder).
  - P4 The pack's bottom half width no longer follows the mains. It stays the row's literal, so the pack, the carrier roots and the sim do not move.

## Goal

The suits get a thruster layout that the developer can read and predict. It has one orb size, a rule per orb taken from his description, and a declared field of fire per role in which no exhaust ever hits another orb, the body or a stowed gun. The searched layout, its tool and the mount solids go away. This is where most of the layout's complexity and its measured residuals lived. Every later body change (PLAN-body-flow) moves the orbs automatically. TARGET.md: the 3D renderer is a permanent path and the suits are its showpiece. Thrusters are one of the three shared visual features of every armour (concept row "commonalities").

## Scope

- In:
  - Roles renamed to what they are (`k_main_rear`, `k_waist`, `k_foot_rear`, `k_foot_outer`). The new fields of fire per role.
  - One pod radius and an exhaust of half the diameter. The rim and dish shares follow.
  - `derivedThrusterLayout(type, body)`: every orb centre by the rules below. The rows lose their literal orb positions.
  - The exhaust check becomes a column of the exhaust radius over the flame length. A stow check is added. Strict field, stow field, ball-against-stow, capsule and rest coverage are asserted per suit.
  - Stalks (data, mesh) replace pans, bosses, connectors, struts and yokes.
  - Delete `tools/thruster_layout`, the search-only half of `animation:thruster_layout_check`, the mount half of `animation:thruster_mount` and `unbound/modelling/suit/thruster_mount.hpp`, `k_main_thruster_up_cap`, the relations R1-R7 and the R8-R10 row tests. Their tests go too.
  - Close the issue files named in Current state.
- Out (non-goals, follow-ups):
  - Animating the foot pods toward the target direction (draft: out of scope).
  - Any mesh or look work on orbs and stalks beyond the stalk tube: pod housings, sunk pods, coffin pack, the yoke look issue.
  - Moving the stows, the carrier roots or the utility arm. Re-solving the arm, gun or hand-over clearances against the new orbs (the step 5 plans and PLAN-high-base-short-arm). Arm, gun or hand-over hits on the new orbs are measured, never fixed here (developer hint in `docs/backlog/shoulder-thruster-redesign.md`: "if the weapon handling is violated by a small margin, we shall not hinder this plan").
  - Posed (non-rest) exhaust promises. The runtime firing rule (`thrusterPodAllows`) keeps checking orb against orb in every pose, as today.
  - Changing `thrusterFiring`'s rule, `k_thruster_min_firing`, the split, the idle axis or `derivedStowFloor`'s formula.

## Current state

- Orb data: `unbound/modelling/suit/thruster.hpp` (`ThrusterRole` with 8 roles, `ThrusterGeometry`, outlet shares 0.6 / 0.8 / 0.55), `thruster_field.hpp` (`k_jet_directions`, `thrusterForbiddenMask(role)`, `k_thruster_forbidden_cone` 20°). `suit_geometry.hpp` contains:
  - `ThrusterPlacement`, `ThrusterLayout` (`pod_radius` 35/40/45, `right[]`, `pair_count`), `k_max_thruster_pairs` 8, `thrusterEntries`, `derivedThrusters`, `thrusterBone`, `derivedStowFloor`;
  - `detail::documentedThrusterRoles`, `detail::thrusterTwin`, `thrusterPlacementRelationsHold` (R1-R7), `k_main_thruster_up_cap`;
  - the literal `.thrusters` layouts in `k_suit_geometry_inputs` (searched, pasted) and the R1-R10 prose on `k_suit_geometries` (~l.1100-1290);
  - `suitThrusters`.
- Mounts: `unbound/modelling/suit/thruster_mount.hpp` holds the mount kinds, the knobs, `ThrusterMountRow`, `k_thruster_mount_rows`, the socket and pack-blend constants. `src/unbound/animation/thruster_mount.hpp` holds `ThrusterCandidate`, `ThrusterMount`, `thrusterMounts`, the yoke and connector solids, `ArmSocket`, `armSockets`, `armSocketOutsideMm`, `integratedPackPart`, `packBlendMm`, `chestBaseOutsideMm`.
- Firing: `src/unbound/animation/thruster_firing.hpp` provides `k_thruster_clearance_margin_mm` 5, `thrusterFlameRadiusMm` (cone), `flameObstaclePart` (cone radius per sample), `exhaustClearsBody`, `FieldObstacleKind`, `FieldViolation`, `buildThrusterClearance`, `thrusterForbidden`, `flameClearsOrb`, `thrusterPodAllows`, `thrusterFiring`, `thrusterFieldViolations` and `suitThrusterFieldViolations`. `thruster_clearance.hpp` (`ThrusterClearance`) is unchanged.
- Layout check: `src/unbound/animation/thruster_layout_check.hpp` holds `weaponBoxOutsideMm`, the gap bounds, `thrusterCapsulePokeMm`, the 9 check poses, `thrusterCheckScene`, `thrusterCheckFiring(suit, ThrusterCandidate, ...)`, the fired-flame hits, the strut row, `stowFitDeferred`, `stowFitDepthMm(suit, ThrusterCandidate)`, the coverage deficit and the excess terms and keys of the search.
- Tool: `tools/thruster_layout/` (`layout_search.*`, `search_main.cpp`, two tests). `scripts/dependency_rules.txt` l.603-606 names it.
- Render: `render/mount_mesh.hpp` (`buildPanMesh`, `buildTubeMesh`, `buildYokeMesh`, `buildArmSocketMesh`). `render/suit_mesh.hpp/.cpp` puts the pans, connectors and sockets in the `k_backpack` slot (~l.1730) and the shin pans in the `k_shin` slot (doc ~l.527). `render/entity_effects.hpp` has `ThrusterYokeDraw`, `thrusterYokeDraws` and `EntityEffectsMeshes::yoke_mesh`. `render/renderer3d_impl.cpp` (~l.205-220) uploads the yokes. `render/entity_visual_tuning.hpp` has `k_thruster_flame_length_mm` 3000.
- Other readers: `src/unbound/animation/arm_layout.cpp` (orbs as arm obstacles, unchanged API), `tests/render_sim/thruster_orbs_step_world_test.cc`, and `tools/scene_viewer/scenes/thruster_orbs_{a_fields,b_close,c_pack}.sh` (header comments describe the old layout).
- Sim: no simulation code reads orb positions or mounts. `physics/suit.hpp` reads only `thruster_count`. The pack fields stay literal (P4), so `arm.root`, the throw offset and the firing points do not move. The kernel hash must not change.
- STATUS: "Arms, animation, rig" bullet "Thrusters: free orbs with per-role fields of fire ..." and the "Compact pods" entry (the orchestrator rewrites both).
- Issues this plan closes (the coder deletes the file and every `ISSUE <id>` link):
  - `low-26-09-29-04-thruster-pod-layout`: the pod, strut and back layout is replaced;
  - `low-26-10-05-03-thruster-strict-field`: the strict field is asserted zero and rest coverage is asserted;
  - `low-26-10-05-08-layout-search-differs-from-rows`: the search is deleted.
- Issues the orchestrator trims at write-back (items that name deleted code or the old layout):
  - `low-26-10-05-01` (a) the thruster sentence, (c) the mount-hit, strict-field and fired-flame clauses;
  - `low-26-10-01-16` (c);
  - `low-26-10-01-04` (b) and the pan-lip clause of (c);
  - `nit-26-10-05-07` (b) the search and strut items.

## Design

### Constants (modelling, `unbound/modelling/suit/thruster.hpp`)

| name | value | source |
|---|---|---|
| `k_thruster_pod_radius` (`MilliMeterI32`) | 40 mm | D1 |
| `k_pod_outlet_radius_share` | 0.5 (was 0.6) | draft "the exhaust has half that diameter" |
| `k_pod_rim_height_share` | 0.8660254037844386 (`sqrt(1 - 0.5²)`; the existing static_assert keeps the rim on the ball) | geometry |
| `k_pod_outlet_depth_share` | 0.55 (unchanged; still below the rim height) | unchanged |
| `k_thruster_exhaust_margin` (`MilliMeterI32`) | 5 mm | today's `k_thruster_clearance_margin_mm`, moved down so modelling can read it |
| `k_thruster_layout_slack` (`MilliMeterI32`) | 5 mm | engineering: every rule keeps 5 mm beyond the check, so no rule meets the check at equality |
| `k_thruster_flame_length` (`MilliMeterI32`) | 3000 mm | today's `render::k_thruster_flame_length_mm`; render's constant becomes this value as a double |
| `k_thruster_stalk_radius_share` | 0.5 | D2 (stalk radius = exhaust radius) |

Derived in the rules (not named constants): `R = k_thruster_pod_radius`, `e = R / 2` (static_assert `R` even), `c = e + k_thruster_exhaust_margin + k_thruster_layout_slack` (30 mm, body and stow clearance of a rule), `K = R + c` (70 mm, an exhaust axis's clearance from another orb's centre in a rule).

`k_thruster_clearance_margin_mm` (animation) becomes `static_cast<double>(k_thruster_exhaust_margin.numerical_value_in(mm))`. `render::k_thruster_flame_length_mm` becomes `static_cast<double>(k_thruster_flame_length.numerical_value_in(mm))`.

### Roles (modelling, `thruster.hpp`)

`ThrusterRole`, in this order: `k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`, `k_shoulder`, `k_waist`, `k_foot_rear`, `k_foot_outer`.

Four of these are renames: `k_main_upper_outer` → `k_main_rear`, `k_hip` → `k_waist`, `k_ankle_outer` → `k_foot_rear` and `k_ankle_inner` → `k_foot_outer`. All four get new names, so the compiler finds every old use. Never reuse an old name.

| role | suits | the draft's words |
|---|---|---|
| `k_main_lower` | all | "two at the lower back in a horizontal line"; the heavy's inner bottom pair |
| `k_main_upper` | medium, heavy | "further up and sideways"; on the heavy "the sidewards upwards as medium" |
| `k_main_lower_outer` | heavy | the outer pair of "4 in the bottom row" |
| `k_main_rear` | heavy | "more backwards and above .75 diameter, centered between" |
| `k_shoulder` | all | the shoulders |
| `k_waist` | heavy | "Waist: an additional pair" |
| `k_foot_rear` | medium, heavy | "at the back of the chins, lower end roughly at ankle height" |
| `k_foot_outer` | heavy | "to the outside of the chin" |

`thrusterBone`: `k_foot_rear` and `k_foot_outer` ride the shin of their side, every other role rides `k_chest` (as today's ankle and torso roles).

### Fields of fire (modelling, `thruster_field.hpp`)

`(o, f, u)` = (out from the mid-plane, forward, up). The mask now depends on the suit, because D5 makes one role's field depend on whether it is the outermost bottom-row pair. `thrusterForbiddenMask(suit, role)` sets bit `k` iff `k_jet_directions[k]` is forbidden. `outermost` is true for `k_main_lower_outer`, and for `k_main_lower` when `thrusterRoles(suit)` has no `k_main_lower_outer`:

| role | forbidden iff | allowed count | draft |
|---|---|---|---|
| `k_main_lower`, `k_main_lower_outer` | `u == 1 \|\| f == 1 \|\| (f == 0 && u == 0 && (o == -1 \|\| !outermost))` | 10 outermost, 9 otherwise | back and down, 45° to either side, straight out for the outermost pair (D5), never up or forward |
| `k_main_rear` | `u == 1 \|\| f == 1 \|\| (f == 0 && u == 0)` | 9 | back and down, 45° to either side |
| `k_main_upper` | `u == 1 \|\| f == 1 \|\| o == -1` | 7 | "completely to the left ... completely down ... all backwards downwards and backwards horizontal directions (except to the other side)" |
| `k_shoulder` | `o == -1 \|\| (f == 1 && u == -1)` | 15 | down past the stows, forward over the shoulder, up, back, out; never inward, never forward-down (through the shoulder) |
| `k_waist` | `o == -1 \|\| u == 1 \|\| (f == 1 && u == -1)` | 9 | "fire forward", "fire downwards", back and out |
| `k_foot_rear` | `f == 1 \|\| (f == 0 && o == -1) \|\| (o, f, u) == (0, 0, 1)` | 13 | "directly down and sidewards down as well as sidewards up and all back directions" (sideways = outward, P1) |
| `k_foot_outer` | `o == -1 \|\| u == 1` | 11 | "down, behind and even forwards" plus outward |

`k_thruster_forbidden_cone` (20°) is unchanged. `thrusterForbidden` and `thrusterFieldViolations` gain a leading `suit::SuitType suit` parameter and read `thrusterForbiddenMask(suit, role)`. `thrusterPodAllows`, `thrusterFiring` and `suitThrusterFieldViolations` already have the suit and pass it on. `thruster_field.hpp` includes `thruster_placement.hpp` (for `thrusterRoles`); the placement header does not include the field header, so there is no cycle.

### Rules (modelling, new `unbound/modelling/suit/thruster_placement.hpp`)

`ThrusterPlacement`, `ThrusterLayout`, `k_max_thruster_pairs`, `thrusterEntries`, `derivedThrusters` and `thrusterBone` move here from `suit_geometry.hpp`, unchanged except for `ThrusterLayout::pod_radius`, which stays a field and is always `k_thruster_pod_radius`. `suit_geometry.hpp` includes this header. The header is added to `//unbound/modelling:suit`'s `hdrs`. It needs only that target's existing deps (`:weapon` for `weaponClassTarget`, `//unbound/common:suit` for `describe`).

All centres are right twins in the body frame (`right > 0`, mm, origin at the feet). `p` = body proportions, `L = bodyLandmarks(p)`, `⌈x⌉₅` and `⌊x⌋₅` round to the next multiple of 5 mm up and down. All arithmetic is integer mm.

1. **Bottom row.** `d` = the smallest multiple of 5 with `2 d² >= K²` (the 45° rule: a twin `2 d` away is `√2 d >= K` off the swivelled axis). `F_m = ⌊L.backpack_rear - c⌋₅` (the straight-down column clears the pack's rear face, and so also the drawn lower back, which lies in front of it). `U_m = p.abdomen_joint_up - R` (the ball's top at belt height, D6).
   - `k_main_lower = (d, F_m, U_m)`.
   - heavy `k_main_lower_outer = (3 d, F_m, U_m)` (the same spacing `2 d` again).
2. **`k_main_upper`** (medium, heavy) `= B + (⌈K⌉₅, 0, ⌈K⌉₅)`, with `B` the outermost bottom-row twin (`k_main_lower` on the medium, `k_main_lower_outer` on the heavy). This makes `B`'s outward-back jet and the upper's straight-down jet each clear the other ball by `K`.
3. **heavy `k_main_rear`** `= (2 d, F_m - b, U_m + h)`, with `h = ⌈3 R / 2⌉₅` (".75 diameter") and `b` = the smallest multiple of 5 with `b >= d` and `(b - d)² >= 2 (K² - h²)`. This keeps the bottom pair's diagonal back jets (`(±1, -1, 0)`) `K` off the rear ball. static_assert `K > h`.
4. **heavy `k_waist`**:
   - `up = max over main twins of up + 2 R` ("1 diameter higher than the highest main").
   - `right = ⌈max(T + c, upper.right + K)⌉₅`, with `T = max(chest.bottom_half_right, abdomen.top_half_right, abdomen.bottom_half_right, pelvis.top_half_right) + inflation / 2` (the drawn waist side, so the forward jet clears it) and `upper` = the `k_main_upper` twin (its back-down jet clears the upper ball).
   - With the mains at belt height (D6), this rule puts the heavy's waist pair at about `chest_joint_up`, the lower chest. That is the draft's "1 diameter higher than the highest main thruster" applied literally.
   - `forward` = the largest multiple of 5 that is `<= 0` with `(right - hip_half_width)² + forward² >= (hip_joint_radius + inflation / 2 + c)²` ("just far enough back" that the straight-down column clears the drawn hip joint; 0 when it already clears).
5. **`k_shoulder`**:
   - `right = ⌈max(S + R, chest.top_half_right + inflation / 2 + c, m)⌉₅`. `S` = `weaponClassTarget(k_medium).forward` if `describe(type).capacity.medium > 0`, else `weaponClassTarget(k_small).forward` if `capacity.small > 0`, else 0. That is the half span of the widest stow lying across the pack, so the ball and its down column stay outside the stow space. The chest term makes the down column clear the chest side. `m` = the largest `right` over the suit's other chest-borne twins ("the shoulder should be the furthest out").
   - `up = ⌈shoulder_up + shoulder_joint_radius + inflation / 2 + c⌉₅` (the forward jet clears the drawn shoulder joint).
   - `forward = -min(chest.half_forward + inflation / 2, q)`, with `q` = the largest multiple of 5 such that `q² + right² <= (describe(type).radius - R)²` (centre on the drawn back plane, pulled forward only as far as the hit capsule needs, P3). static_assert `right + R <= describe(type).radius`.
6. **`k_foot_rear`** (medium, heavy) `= (hip_half_width, ⌊min(-(shin_radius.end + inflation / 2 + R), foot_forward - foot_half.forward - inflation - c)⌋₅, ankle_up + R)`. The ball touches the back of the drawn shin and its down column clears the drawn heel. The ball's bottom sits at ankle height.
7. **heavy `k_foot_outer`** `= (hip_half_width + ⌈max(shin_radius.end + inflation / 2 + R, foot_half.right + inflation + c)⌉₅, 0, ankle_up + R)`. It sits on the shin's side, outside the drawn boot by `c` so the down and forward-down columns clear it, at the rear pod's height.

Twins are listed in `thrusterRoles(type)` order (enum order of the suit's roles); a pair's left twin mirrors its right twin. `SuitGeometryInputs` loses `.thrusters`; `makeSuitGeometry` uses `derivedThrusterLayout(in.type, in.body_proportions)` wherever it used `in.thrusters` (`derivedThrusters`, `thrusterEntries`, `derivedStowFloor`). `derivedStowFloor` keeps its formula over the new main roles (`k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`).

Planner's evaluation on today's rows. These are the expected values, for the coder's sanity check only; no test pins them (see Test contract):

| suit | `k_main_lower` | `k_main_upper` | `k_main_lower_outer` | `k_main_rear` | `k_shoulder` | `k_waist` | `k_foot_rear` | `k_foot_outer` | stow floor |
|---|---|---|---|---|---|---|---|---|---|
| light | (50, -175, 1019) | | | | (240, -100, 1555) | | | | 1059 |
| medium | (50, -205, 1141) | (120, -205, 1211) | | | (290, -145, 1730) | | (98, -125, 155) | | 1251 |
| heavy | (50, -250, 1261) | (220, -250, 1331) | (150, -250, 1261) | (100, -355, 1321) | (320, -190, 1905) | (290, 0, 1411) | (120, -145, 180) | (270, 0, 180) | 1371 |

The planner checked these by hand against the orb-to-orb rule for every allowed direction, including D5's straight-out jet of the outermost bottom pair: it passes 70 mm under `k_main_upper`, where 65 are needed. The closest case is the heavy inner main's back-inward jet, which passes its twin rear ball at 67.9 mm. Body and stow clearances are from the drawn sizes; the tests are the arbiter. The bottom-row balls sit about 10 mm into the pack's rear face. That is allowed by D4, and their columns start behind it.

### Checks (animation)

- `flameObstaclePart` (`thruster_firing.hpp`): the sample radius `f_k` becomes the exhaust radius `k_pod_outlet_radius_share * r` for every sample (a column, D4). Before, it was the cone radius `thrusterFlameRadiusMm`. `thrusterFlameRadiusMm` keeps its cone contract, because render draws the flame with it. `flameClearsOrb` is unchanged (it already uses the full outlet width).
- `FieldObstacleKind` gains `k_stow` (appended).
- New `suitThrusterStowViolations` in `thruster_layout_check.hpp` (stows need `:arm_layout`, which `:thruster_firing` must not depend on).
- The remaining helpers of `thruster_layout_check.hpp` lose `ThrusterCandidate` and read the table.

### Stalks (animation `thruster_mount.hpp`, render)

- `ThrusterStalk {pod, from, to, radius_mm}`: `from` = the orb centre, radius `k_thruster_stalk_radius_share * R`. `to` (the anchor, body frame, rest) depends on the role:
  - the five torso main and waist roles: `(0, 0, centre.up)`, the body axis at the orb's height;
  - `k_shoulder`: the drawn shoulder joint centre of its side, `(±shoulder_half_width, 0, shoulder_up)`;
  - the two foot roles: the shin axis at the orb's height, `(±hip_half_width, 0, centre.up)`.
- `thrusterStalks(suit)` returns one stalk per orb, in `suitThrusters` order.
- Render, mesh mode only: `buildTubeMesh(from, to, radius)` (existing), placed in the carrying bone's rest frame the way today's connectors are. Chest-borne stalks go into the `k_backpack` slot before the arm sockets; shin-borne stalks go into that shin's `k_shin` slot. No emissive vertices.
- Delete the pans, bosses, struts, yokes, the yoke draw pass and the yoke meshes.

### Deletions (complete list)

- `tools/thruster_layout/` (directory) and `scripts/dependency_rules.txt` l.603-606.
- `unbound/modelling/suit/thruster_mount.hpp`: `ThrusterMountKind`, `thrusterMountKind`, `k_pan_min_deg`, `k_pan_max_deg`, `k_mount_orb_gap_mm`, `k_mount_fork_tube_mm`, `k_mount_pan_gap_mm`, `k_mount_pan_only_gap_mm`, `k_mount_strut_share`, `k_mount_boss_share`, `k_shoulder_strut_max_deg`, `ThrusterMountRow`, `k_thruster_mount_rows`, `thrusterMountRowHolds` and its static_asserts. It keeps `k_pack_blend_share`, the three `k_socket_*` arrays and `k_socket_sink_mm`, and its test keeps only their checks.
- `unbound/modelling/suit/suit_geometry.hpp`: `detail::documentedThrusterRoles` (replaced by `thrusterRoles`), `detail::thrusterTwin`, `thrusterPlacementRelationsHold`, `k_main_thruster_up_cap` and its static_asserts, every `.thrusters` literal, and the R1-R10 prose. That prose is replaced by one sentence: "the orbs are `derivedThrusters(derivedThrusterLayout(type, body_proportions))` (thruster_placement.hpp)". `k_pack_bottom_up_cap` stays.
- `src/unbound/animation/thruster_mount.hpp`: `ThrusterCandidate`, `suitThrusterCandidate`, `ThrusterMount`, `thrusterFiringJetDirections`, both `thrusterMounts`, `mountOutsideMm`, `connectorOutsideBallMm`, `yokePivotAxis`, `yokeOutsideMm`, `yokeBoundMm`. The socket, pack and chest-base functions stay.
- `src/unbound/animation/thruster_layout_check.hpp`: `thrusterOrbGapMm`, `thrusterOrbGapMinMm`, `k_shoulder_rest_margin_mm`, `thrusterShoulderRestUpMm`, `thrusterOrbGapMaxMm`, `FiredObstacle`, `FiredFlameHit`, `isMountObstacle`, `thrusterFiredFlameHits`, `thrusterShoulderStrutRow`, `ThrusterLayoutKeys`, `coverageExempt`, `thrusterCoverageDeficit`, `ThrusterTwinExcess`, `ThrusterExcessTerms`, `thrusterExcessTerms`, `thrusterLayoutExcess`, `thrusterLayoutKeys`.
- `render/mount_mesh.hpp`: `buildPanMesh`, `buildYokeMesh`. `render/entity_effects.hpp`: `ThrusterYokeDraw`, `thrusterYokeDraws`, `EntityEffectsMeshes::yoke_mesh` and the yoke draw in the suit pass. `render/renderer3d_impl.cpp`: the yoke uploads.
- Every test of a deleted symbol. Drop any BUILD dep that becomes unused (`python3 scripts/unused_deps.py --check`).

No new dependency edge. `animation:thruster_layout_check` already depends on `:arm_layout`, and `:thruster_mount` keeps or loses edges only.

### Public API sketch

```cpp
// unbound/modelling/suit/thruster.hpp

/// \brief What a thruster orb is; it sets the orb's field of fire (`thrusterForbiddenMask`) and its
///   carrying bone (`thrusterBone`). Bottom row of mains at the lower back: `k_main_lower` (inner
///   pair, every suit), `k_main_lower_outer` (outer pair, heavy); `k_main_upper` up and out of the
///   outermost bottom-row pair (medium, heavy); `k_main_rear` behind and above the bottom row,
///   between its two pairs (heavy); `k_shoulder` behind and beside the shoulders, above the joint;
///   `k_waist` beside the waist above the mains (heavy); `k_foot_rear` behind the shin at the
///   ankle (medium, heavy); `k_foot_outer` beside the shin at the same height (heavy).
enum class ThrusterRole : U8 {
    k_main_lower, k_main_upper, k_main_lower_outer, k_main_rear,
    k_shoulder, k_waist, k_foot_rear, k_foot_outer
};

/// \brief The ball radius of every thruster orb on every suit (Ø80); its exhaust (dish rim and
///   flame outlet) has radius `k_pod_outlet_radius_share * k_thruster_pod_radius` = half of it.
inline constexpr MilliMeterI32 k_thruster_pod_radius = 40 * mm;

/// \brief The clearance (mm) an exhaust column keeps beyond its own radius from every obstacle.
inline constexpr MilliMeterI32 k_thruster_exhaust_margin = 5 * mm;

/// \brief Extra clearance (mm) every placement rule keeps beyond the exhaust checks, so no
///   rule-placed orb meets a check at equality (engineering).
inline constexpr MilliMeterI32 k_thruster_layout_slack = 5 * mm;

/// \brief The flame length every exhaust check sweeps (render draws flames this long).
inline constexpr MilliMeterI32 k_thruster_flame_length = 3000 * mm;

/// \brief A stalk's radius as a share of the orb radius (the exhaust radius).
inline constexpr double k_thruster_stalk_radius_share = 0.5;
```

```cpp
// unbound/modelling/suit/thruster_field.hpp

/// \brief Bit `k` set iff `k_jet_directions[k] = (o, f, u)` is outside the field of fire of `role`
///   on `suit`. `outermost` is true for `k_main_lower_outer`, and for `k_main_lower` when
///   `thrusterRoles(suit)` has no `k_main_lower_outer`. `k_main_lower`, `k_main_lower_outer`:
///   `u == 1 || f == 1 || (f == 0 && u == 0 && (o == -1 || !outermost))` (10 allowed when
///   outermost: back and down, 45° to either side and straight out; 9 otherwise);
///   `k_main_rear`: `u == 1 || f == 1 || (f == 0 && u == 0)` (9 allowed); `k_main_upper`:
///   `u == 1 || f == 1 || o == -1` (7 allowed: down, back, outward, never inward);
///   `k_shoulder`: `o == -1 || (f == 1 && u == -1)` (15 allowed); `k_waist`: `o == -1 || u == 1 ||
///   (f == 1 && u == -1)` (9 allowed); `k_foot_rear`: `f == 1 || (f == 0 && o == -1) ||
///   (o, f, u) == (0, 0, 1)` (13 allowed: every backward direction, down, and the three outward
///   ones); `k_foot_outer`: `o == -1 || u == 1` (11 allowed). Only the bottom-row roles depend
///   on `suit`. Bits 26..31 are zero. Pure.
/// \pre `suit` valid; `role` is one of `thrusterRoles(suit)`. Another role gives its rule as if
///   `outermost` were false, which is unspecified for use.
[[nodiscard]] constexpr U32 thrusterForbiddenMask(suit::SuitType suit, ThrusterRole role);
```

```cpp
// src/unbound/animation/thruster_firing.hpp  (signature change: a leading suit; rule unchanged)

/// \brief Whether exhaust `d` (bone axes, non-zero, any length) is forbidden for an orb of `role`
///   on `side` of `suit`: true iff the angle between `normalized(d)` and
///   `thrusterJetDirection(k, side)` is strictly below `k_thruster_forbidden_cone` for some bit `k`
///   of `thrusterForbiddenMask(suit, role)`. Mirror rule: `k_left` with `d` equals `k_right` with
///   `d`'s x negated. Scale-invariant.
/// \pre `d != 0`; `suit` valid; `role` one of `thrusterRoles(suit)`.
[[nodiscard]] bool thrusterForbidden(suit::SuitType suit, ThrusterRole role, ThrusterSide side,
                                     Vec3<double> const& d);

/// \brief As today with the field read from `thrusterForbiddenMask(suit, role_i)`: every
///   `{i, k, k_body_part, j}` and `{i, k, k_orb, j}` failure of `pods` over `parts` at rest for
///   every jet direction `k` allowed for pod `i`. Sorted by `(pod, direction, kind, obstacle)`.
/// \pre `length >= 0`; every pod's `radius > 0`; every pod's role is one of `thrusterRoles(suit)`.
[[nodiscard]] std::vector<FieldViolation> thrusterFieldViolations(
    suit::SuitType suit, std::span<BodyPart const> parts, std::span<ThrusterGeometry const> pods,
    MilliMeterF64 length);
```

```cpp
// unbound/modelling/suit/thruster_placement.hpp  (moved: ThrusterPlacement, ThrusterLayout,
// k_max_thruster_pairs, thrusterEntries, derivedThrusters, thrusterBone -- contracts unchanged)

/// \brief The roles of `type`'s orb pairs in table order, and how many: light {`k_main_lower`,
///   `k_shoulder`}; medium {`k_main_lower`, `k_main_upper`, `k_shoulder`, `k_foot_rear`}; heavy all
///   eight in enum order. The count is `describe(type).thruster_count` (static_asserted per suit).
/// \pre `type` valid (as `suit::describe`).
[[nodiscard]] constexpr std::pair<std::array<ThrusterRole, k_max_thruster_pairs>, std::size_t>
thrusterRoles(suit::SuitType type);

/// \brief The orb layout of suit `type` on proportions `p`: `pod_radius = k_thruster_pod_radius`,
///   one right twin per role of `thrusterRoles(type)` in that order, each centre by its role's rule.
///   With `R` the pod radius, `e = R / 2`, `c = e + k_thruster_exhaust_margin +
///   k_thruster_layout_slack`, `K = R + c`, `L = bodyLandmarks(p)`, `⌈·⌉₅`/`⌊·⌋₅` rounding to a
///   multiple of 5 mm up/down, integer mm throughout:
///   - `d` the smallest multiple of 5 with `2 d² >= K²`; `F_m = ⌊L.backpack_rear - c⌋₅`;
///     `U_m = p.abdomen_joint_up - R` (every bottom-row ball's top at belt height).
///   - `k_main_lower = (d, F_m, U_m)`; `k_main_lower_outer = (3 d, F_m, U_m)`.
///   - `k_main_upper = B + (⌈K⌉₅, 0, ⌈K⌉₅)`, `B` the `k_main_lower_outer` twin if the suit has one,
///     else the `k_main_lower` twin.
///   - `k_main_rear = (2 d, F_m - b, U_m + h)`, `h = ⌈3 R / 2⌉₅`, `b` the smallest multiple of 5
///     with `b >= d` and `(b - d)² >= 2 (K² - h²)`.
///   - `k_waist`: `up` = the largest `up` of the main twins plus `2 R`; `right = ⌈max(T + c,
///     u.right + K)⌉₅` with `T = max(chest.bottom_half_right, abdomen.top_half_right,
///     abdomen.bottom_half_right, pelvis.top_half_right) + inflation / 2` and `u` the
///     `k_main_upper` twin; `forward` the
///     largest multiple of 5 that is `<= 0` with `(right - hip_half_width)² + forward² >=
///     (hip_joint_radius + inflation / 2 + c)²`.
///   - `k_shoulder`: `right = ⌈max(S + R, chest.top_half_right + inflation / 2 + c, m)⌉₅` with `S`
///     = `weaponClassTarget(k_medium).forward` if `describe(type).capacity.medium > 0`, else
///     `weaponClassTarget(k_small).forward` if `capacity.small > 0`, else 0, and `m` the largest
///     `right` of the suit's other twins whose `thrusterBone` is `k_chest`; `up =
///     ⌈shoulder_up + shoulder_joint_radius + inflation / 2 + c⌉₅`; `forward =
///     -min(chest.half_forward + inflation / 2, q)` with `q` the largest multiple of 5 such that
///     `q² + right² <= (describe(type).radius - R)²`.
///   - `k_foot_rear = (hip_half_width, ⌊min(-(shin_radius.end + inflation / 2 + R), foot_forward -
///     foot_half.forward - inflation - c)⌋₅, ankle_up + R)`.
///   - `k_foot_outer = (hip_half_width + ⌈max(shin_radius.end + inflation / 2 + R,
///     foot_half.right + inflation + c)⌉₅, 0, ankle_up + R)`.
///   Rules a role lacks on `type` are skipped; the waist and the shoulder are evaluated after the
///   mains. Pure, constexpr.
/// \pre `type` valid; `p` is a row's proportions (`k_suit_geometry_inputs`), on which every
///   `right` is positive and `right + R <= describe(type).radius` (static_asserted per row).
[[nodiscard]] constexpr ThrusterLayout derivedThrusterLayout(suit::SuitType type,
                                                             BodyProportions const& p);
```

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief (contract change) The first `suitGeometry(t).thruster_entries` orbs:
///   `derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions))` cut to
///   `2 * describe(t).thruster_count`; each role a mirror pair, left first, every radius
///   `k_thruster_pod_radius`.
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t);
```

```cpp
// src/unbound/animation/thruster_firing.hpp

/// \brief (unchanged signature; contract change) As today, but the flame radius of every sample
///   is the exhaust radius `f_k = k_pod_outlet_radius_share * r`: part `j` is too close iff
///   `bodyPartOutsideMm(parts[j], p_k) < f_k + k_thruster_clearance_margin_mm` for some sample
///   `k` (a column of the exhaust's width over the whole `length`). Sampling, the obstacle filter
///   (`isThrusterObstacle`) and the lowest-index result are unchanged.
/// \pre `exhaust` unit; `length >= 0`.
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                                           Vec3<double> const& center,
                                                           MilliMeterI32 radius,
                                                           Vec3<double> const& exhaust,
                                                           MilliMeterF64 length);

/// \brief What blocks a required exhaust: a body part, another orb, or a stowed gun's solid
///   (`k_stow`, reported by `suitThrusterStowViolations`, thruster_layout_check.hpp).
enum class FieldObstacleKind : U8 { k_body_part, k_orb, k_stow };
```

```cpp
// src/unbound/animation/thruster_layout_check.hpp  (kept unchanged: weaponBoxOutsideMm,
// thrusterCapsulePokeMm, ThrusterCheckPose, thrusterCheckPoses, ThrusterCheckScene,
// thrusterCheckScene, ThrusterCheckFiring)

/// \brief (contract change, D7) Whether `suit`'s stow fit is measured rather than asserted: true
///   for the medium and the heavy, false for the light. On the medium and heavy the belt-height
///   mains raise the stow floor, and the step 5 carrier re-plans re-lay the stows. Pure.
/// \pre `suit` valid.
[[nodiscard]] bool stowFitDeferred(suit::SuitType suit);

/// \brief The suit's orbs posed on `scene.torso` and the firing rule's decision for the world
///   exhaust `normalized(k_jet_directions[exhaust])` (read as `(x, y, z)`): `count =
///   suitThrusters(suit).size()`; orb `i` (bone `B_i = thrusterBone`) has `centers[i] =
///   restPointOn(suit, scene.torso, B_i, its centre)` (mm) and input axes those of
///   `scene.torso.bones[B_i]`; `fires = thrusterFiring(suit, clearance, inputs, (0, 1, 0), that
///   exhaust, true, length)`. These are `render::thrusterPodPoses`' centres, axes and firing flags
///   for the scene's state, aim and motion with the thrust opposite the exhaust. Pure.
/// \pre `suit` valid; `clearance == buildThrusterClearance(suit, length)`; `exhaust < 26`;
///   `length >= 0`.
[[nodiscard]] ThrusterCheckFiring thrusterCheckFiring(suit::SuitType suit,
                                                      ThrusterClearance const& clearance,
                                                      ThrusterCheckScene const& scene,
                                                      std::size_t exhaust, MilliMeterF64 length);

/// \brief (contract unchanged, reads the table) The stow fit depth of `suit` (mm, >= 0) over the
///   stows `armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)`: 0 on a suit without both
///   small and medium carriers; otherwise the summed separating-axis depths as today. Pure.
/// \pre `suit` valid.
[[nodiscard]] I64 stowFitDepthMm(suit::SuitType suit);

/// \brief Every exhaust of `suit` at rest that meets a stowed gun: for every orb `i` of
///   `suitThrusters(suit)` and every jet direction `k` allowed for its role (bit clear in
///   `thrusterForbiddenMask(suit, role_i)`), with `d = thrusterJetDirection(k, side_i)`, samples `a_m =
///   min(10 m, length)` for `m = 0, 1, ...` up to and including `length`, points `p_m = c_i + d
///   (k_pod_outlet_depth_share r + a_m)`: `{i, k, k_stow, j}` once per solid `j` (index into the
///   concatenation, in order, of the `solids` of every entry of `armLayoutStowsAt(suit,
///   suitGeometry(suit).stow_floor_up)`) for which some sample has `weaponBoxOutsideMm(solid_j,
///   p_m) < k_pod_outlet_radius_share * r + k_thruster_clearance_margin_mm`. Sorted by `(pod,
///   direction, obstacle)`. Empty on a suit without stows. Pure, deterministic.
/// \pre `suit` valid; `length >= 0`.
[[nodiscard]] std::vector<FieldViolation> suitThrusterStowViolations(suit::SuitType suit,
                                                                     MilliMeterF64 length);
```

```cpp
// src/unbound/animation/thruster_mount.hpp  (kept unchanged: ArmSocket, armSockets,
// armSocketOutsideMm, integratedPackPart (both), packBlendMm, chestBaseOutsideMm (both))

/// \brief One orb's stalk at rest in the body frame (mm, `(right, forward, up)`): a tube of radius
///   `radius_mm` from `from` (the orb centre) to `to` (its anchor inside the host). `pod` is the
///   orb's index in `suitThrusters` order. Drawn in mesh mode only; never an obstacle.
struct ThrusterStalk {
    std::size_t pod = 0;
    std::array<double, 3> from{};
    std::array<double, 3> to{};
    double radius_mm = 0.0;
};

/// \brief One stalk per orb of `suitThrusters(suit)`, in that order: `from` the orb centre,
///   `radius_mm = k_thruster_stalk_radius_share * radius`, `to` by role: the four main roles and
///   `k_waist` `(0, 0, centre.up)`; `k_shoulder` `(σ shoulder_half_width, 0, shoulder_up)`; the two
///   foot roles `(σ hip_half_width, 0, centre.up)` (`σ` = the sign of the orb's `right`, body
///   proportions of the suit's row). Mirror pairs give mirrored stalks. Every `to` lies strictly
///   inside the drawn body (`bodyPartOutsideMm < 0` for some part of `suitBody(suit)`). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ThrusterStalk> thrusterStalks(suit::SuitType suit);
```

Render (doc changes only, signatures kept): `suitMeshDraws`/`k_backpack` slot = base, then for every chest-borne pod in table order (right twin then left, as today) `buildTubeMesh(stalk.from, stalk.to, stalk.radius_mm)` mapped into the chest bone's rest frame, then the arm sockets. `k_shin` = undersuit, then the stalk tubes of the pods riding that shin. `render::k_thruster_flame_length_mm` = `k_thruster_flame_length` in mm as a double.

## Acceptance criteria

Each holds on the light, the medium and the heavy.

- A1 `suitThrusters(t)` equals `derivedThrusters(derivedThrusterLayout(t, row body))` cut to `2 * describe(t).thruster_count` entries. Every radius is `k_thruster_pod_radius`. The role order is `thrusterRoles(t)`, and mirror pairs come left first.
- A2 Strict field: `suitThrusterFieldViolations(t, k_thruster_flame_length)` is empty.
- A3 Stow field: `suitThrusterStowViolations(t, k_thruster_flame_length)` is empty.
- A4 Every orb ball clears every stow solid: `weaponBoxOutsideMm(solid, centre) >= radius`.
- A5 `thrusterCapsulePokeMm(t, pod) == 0` for every orb.
- A6 Rest coverage. In the pose "rest" of `thrusterCheckPoses()`, for each of the 26 exhausts, `thrusterCheckFiring` fires at least one orb. For the two straight-sideways exhausts `(±1, 0, 0)` it fires at least `k_thruster_min_firing` orbs, among them the outermost bottom-row main and the shoulder of that side (D5: "two flames for light"). Two counts are logged per suit as `[measured]` (not asserted): the exhausts with at least `k_thruster_min_firing` orbs, and the exhausts that fire only through the split.
- A7 Draft relations, from the table's own centres. These are the tester's relation tests:
  - every bottom-row ball's top (`up + R`) equals `abdomen_joint_up` (belt height, D6), and its centre lies behind `L.backpack_rear`;
  - the two bottom-row pairs (where present) lie on one horizontal line;
  - `k_main_upper` lies above the outermost bottom-row twin by at least `R + R/2 + k_thruster_exhaust_margin`, so that twin's straight-out jet clears it;
  - the shoulder twin has the largest `right` of all chest-borne twins;
  - the heavy waist's `up` is the highest main `up` plus `2 R`;
  - the heavy rear pair lies midway in `right` between the inner and outer bottom pairs, behind them, `⌈3R/2⌉₅` above;
  - each foot pair's bottom is within 5 mm of `ankle_up`;
  - the heavy outer foot twin is level with the rear foot twin and outward of it.
- A8 `stowFitDepthMm(t) == 0` unless `stowFitDeferred(t)`: asserted on the light. On the medium and heavy the depth is logged as `[measured]` (D7).
- A9 `thrusterStalks(t)` has one entry per orb. Every anchor is inside the drawn body, and mirror pairs mirror.
- A10 The kernel hash, `replay_test` and every physics, net and sync test are unchanged.
- A11 `tools/thruster_layout`, the mount symbols and the search-only check symbols listed under Deletions are gone. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- A12 The three closed issue files and their `ISSUE` links are deleted.
- A13 Mesh mode draws one stalk tube per orb and no pan, boss, strut, connector or yoke. Body and capsule modes draw no stalks.

## Test contract

Test from the headers. Name relations; never pin a coordinate, a count of firing orbs, a stow floor height or the planner's table above. The only numbers that are contract:
- `k_thruster_pod_radius` (Ø80, D1);
- the half-diameter exhaust share (0.5);
- the 26 jet directions;
- the allowed counts per role, a property of the masks: bottom row 10 when outermost else 9, rear 9, upper 7, shoulder 15, waist 9, rear foot 13, outer foot 11.

- `thrusterForbiddenMask(suit, role)`:
  - each (suit, role) mask equals its predicate over all 26 directions;
  - the allowed counts;
  - bits 26..31 are zero;
  - only the bottom-row roles differ between suits;
  - the boundary classes: (a) straight out `(1, 0, 0)` is allowed for `k_main_lower` on the light and medium, forbidden for it on the heavy, allowed for `k_main_lower_outer`, forbidden for `k_main_rear`, allowed for `k_main_upper`; (b) `(0, 0, -1)` is allowed for every role; (c) `(0, 1, 0)` is allowed only for `k_shoulder`, `k_waist` and `k_foot_outer`; (d) `(0, 0, 1)` is allowed only for `k_shoulder`; (e) no role allows an inward direction with `f == 0 && u == 0`.
- `thrusterRoles(type)`: the role sets, enum order, count `== describe(type).thruster_count`.
- `derivedThrusterLayout(type, p)`:
  - relation tests on the rows: every rule clause as an inequality or an equality on the row's proportions. Examples: `2 d² >= K²` for the inner twin's `right`, which is the smallest multiple of 5 with that property; `k_main_upper - B == (⌈K⌉₅, 0, ⌈K⌉₅)`; the waist's `forward` is the largest multiple of 5 meeting its inequality; the shoulder's `forward` is the back plane unless the capsule term is smaller;
  - every coordinate is a multiple of 5 except the foot pods' `right`, which is the skeleton's `hip_half_width`;
  - monotonicity on a synthetic `p` (a copy of a row with one field changed):
    - raising `backpack_bottom_up` by 5 raises every main twin by 5;
    - widening `chest.top_half_right` never moves a shoulder inward;
    - raising `shoulder_up` never lowers the shoulder;
    - growing `foot_half.right` never moves `k_foot_outer` inward;
  - mirror: `derivedThrusters` of the result has left twins mirroring right twins.
  - Precondition violations (a body whose shoulder would leave the capsule) are static_asserted on the rows and not tested at runtime.
- `flameObstaclePart`:
  - a part that the old cone cleared near the flame's apex but the column does not (a sphere placed `0.9 length` along the axis at distance `f_k + margin - 1` from the axis) is now reported;
  - one at `f_k + margin` is not (equality clears);
  - `length == 0` samples only the outlet;
  - arm kinds are never reported.
- `suitThrusterStowViolations`:
  - empty on every row (A3);
  - a synthetic check through the public pieces: for one orb and one allowed direction, a stow solid placed on the column at a distance below the threshold is found by recomputing the documented sampling with `weaponBoxOutsideMm` (the function itself takes only `suit`, so assert that the function equals that recomputation on each row);
  - sorted; deterministic.
- `thrusterCheckFiring` (new signature): equals `render::thrusterPodPoses` for the rest scene in `tests/render_sim` (as today's test does with the candidate).
- `thrusterForbidden(suit, role, side, d)`: the mirror rule; scale invariance; a direction 19° off a forbidden jet direction is forbidden, one 21° off is not when no other forbidden direction is within 20°. On the light and the heavy, `k_main_lower` with `d = (1, 0, 0)` differs exactly as the mask does.
- `stowFitDeferred`: false for the light, true for the medium and heavy.
- `stowFitDepthMm(suit)`: A8; 0 for the light (no medium carrier).
- `thrusterStalks(suit)`: count, order, `from` equals the orb centre, radius share, anchor by role, anchor inside the body, mirror.
- Smoke (`tests/render_sim/thruster_orbs_step_world_test.cc`, rewritten): for each suit, run a real `stepWorld` agent jetting along each of the 26 directions for 30 ticks from a standing spawn. For each, build `render::thrusterPodPoses`. Assert:
  - no firing orb's flame axis passes within `R + R/2 + k_thruster_clearance_margin_mm` of another orb's posed centre (`flameClearsOrb`);
  - at least one orb fires.
- Do not test:
  - any centre coordinate as a literal;
  - the stow floor value;
  - the counts A6 logs;
  - `k_thruster_layout_slack`'s value;
  - the mesh vertex counts of stalks (beyond "one tube per orb");
  - anything about deleted symbols.

## Playtest steps

The orchestrator copies these into PLAYTEST.md (area REN). Build first: `bazel build //tools/scene_viewer //:play`.

1. Scene viewer (update the header comments of the three scripts in step 5 first). Run:
   - `tools/scene_viewer/scenes/thruster_orbs_a_fields.sh /tmp/unbound_sv/relocation/a`
   - `... _b_close.sh /tmp/unbound_sv/relocation/b`
   - `... _c_pack.sh /tmp/unbound_sv/relocation/c`

   Judge them at 1280x720, plus a 1920x1080 pass of `a_fields` for the heavy (`--size 1920x1080` after the output directory).
   - Correct:
     - every suit: the bottom-row mains sit at belt height behind the pack's lower edge (the orb's top level with the top of the hips), never below the buttocks; on a sideways jet (`left`) the outermost bottom main and the shoulder of the far side both fire straight out;
     - light: two mains side by side, a shoulder orb behind each shoulder and clear above it;
     - medium: adds a pair up and outward of the mains, and an orb behind each heel at ankle height;
     - heavy: four mains in a row, a pair up and out, a pair behind and above between them (two small pyramids), a waist orb on each flank, and a rear plus an outer orb at each ankle;
     - every flame leaves its dish and passes no orb, the body (arms excepted) or a stowed gun;
     - straight up: shoulder flames clear the shoulders; straight down: the shoulder flames pass beside the stows; on the heavy "forward", the waist and outer foot orbs fire forward.
   - Wrong:
     - a flame through another orb, the torso, a leg, a boot or a stowed gun;
     - mains hanging below the buttocks;
     - a sideways jet with only one flame;
     - orbs of different sizes;
     - a pan, yoke or strut still drawn.
   - Known (D7): on the medium the small stowed gun may sit inside the medium stowed gun. That is for the step 5 re-plans.
   - Over-corrected: orbs floating more than a ball's width off the body with a long bare stalk (other than the heavy rear pair, which sits about a ball behind the bottom row by design).
2. In game: `./play --host`, graphics `suit_model = mesh`, then `body`. Third person (`Z`). Pick each suit (loadout screen `N`). Then:
   - jet (`Mouse Right`) straight up; jet + `W`, `S`, `A`, `D`; jet with `Down/Space` (`bind_ski_down`) to jet down;
   - dash (double-tap jet with a direction);
   - hover leaning forward.

   Correct:
   - jetting down lights the shoulder pods (and the medium/heavy rear foot pods sideways-up);
   - jet + `S` lights the shoulder pods (heavy: also waist and outer foot pods) forward;
   - jet + `A` or `D` lights at least the shoulder and the outermost bottom main on the side away from travel, both pointing straight out;
   - nothing fires through the suit or another orb, and the orbs never jump between frames.

   Wrong:
   - all orbs dark in some direction;
   - a flame visibly crossing another orb.
3. Arm and guns (measured, not fixed here): with a heavy, equip and switch every weapon slot (`1`-`4`), hold the utility arm gun ready, and look at ±60°. Note any gun or arm passing through a shoulder or waist orb; that is input for PLAN-high-base-short-arm and the step 5 plans, not a failure of this plan.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. Commit per step. The sim must not change in any step; a kernel-hash change is a stop.

0. **Preconditions.** As at the top of the plan. Run `bazel test //...` once on the base.
1. **Delete the search.**
   - Remove `tools/thruster_layout/` and its four lines in `scripts/dependency_rules.txt`.
   - Remove the search-only symbols of `thruster_layout_check.hpp` (Deletions list) with their tests and the test cases in `tests/render_sim` that use them.
   - Keep `thrusterCheckFiring` and `stowFitDepthMm` on `ThrusterCandidate` for now. Green.
2. **Rename the roles.**
   - `k_main_upper_outer` → `k_main_rear`, `k_hip` → `k_waist`, `k_ankle_outer` → `k_foot_rear`, `k_ankle_inner` → `k_foot_outer`, everywhere, with Doxygen wording.
   - Positions, masks and relations are untouched, so the heavy's `k_foot_outer` still sits on the inner side until step 4. That is temporary and true to the merged rows. Green.
3. **Stalks replace mounts.**
   - Add `ThrusterStalk` and `thrusterStalks` (anchors as Design §Stalks, computed on the current rows).
   - Switch `suit_mesh` and `entity_effects` to stalk tubes; delete pans, bosses, struts, yokes, yoke draws and uploads.
   - Delete the mount symbols in both `thruster_mount.hpp` headers and `ThrusterCandidate::mounts`. `ThrusterCandidate` keeps `body` and `layout` until step 4.
   - Update render tests. Green.
4. **Relocation (the core).** One commit:
   - add `thruster_placement.hpp` (moved types plus `thrusterRoles` and `derivedThrusterLayout`) and add it to `//unbound/modelling:suit`'s `hdrs`;
   - add the new constants;
   - new outlet shares; new masks (`thrusterForbiddenMask(suit, role)`; `thrusterForbidden` and `thrusterFieldViolations` take the suit first, and every caller passes it);
   - `SuitGeometryInputs` loses `.thrusters`; rows derive;
   - delete R1-R7, `k_main_thruster_up_cap`, `detail::documentedThrusterRoles`, `detail::thrusterTwin` and the R1-R10 prose;
   - column `flameObstaclePart`; `FieldObstacleKind::k_stow`; `suitThrusterStowViolations`;
   - `thrusterCheckFiring` and `stowFitDepthMm` lose the candidate; `stowFitDeferred` also covers the medium (D7); delete `ThrusterCandidate` and `suitThrusterCandidate`;
   - `k_thruster_clearance_margin_mm` and `render::k_thruster_flame_length_mm` read the modelling constants;
   - rewrite the tests that pinned old positions or masks to the Test contract (no literal centres);
   - A1-A9 asserted. Green.
5. **Smoke, scripts, issues.**
   - Rewrite `thruster_orbs_step_world_test.cc` (smoke).
   - Update the header comments ("Correct", "Wrong", "Known") of the three `thruster_orbs_*.sh` scripts to Playtest step 1's wording. The `c_pack` script names stalks instead of pans and yokes.
   - Delete the three closed issue files and their links.
   - Run `check_docs_refs`, `unused_deps` and `dependency-graph`. Green.
6. **Screenshots for review.** Run Playtest step 1's scripts and attach the output directory paths in the report. Take a close 1080p back shot of each suit with `--suit-model mesh --distance 1500 --size 1920x1080`, for the art critic.

Stop conditions (report the measured values and stop; do not hand-tune a rule):

1. A2 or A3 fails on some suit. Report every violation `(pod role, direction (o, f, u), obstacle)` and the rule term involved.
2. A4 or A5 fails. Report the orb, the solid and the depth.
3. A6 fails: some exhaust fires no orb at rest, or a straight-sideways exhaust fires fewer than `k_thruster_min_firing`.
4. The kernel hash or any sim test changes.
5. A `static_assert` of the rules fails on a row (shoulder outside the capsule, `K <= h`).

Parallelism: none with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/{thruster_*,arm_layout*}`, `src/unbound/render/{suit_mesh,mount_mesh,entity_effects,renderer3d_impl}*`, `tools/thruster_layout/`, `tests/render_sim/` or `tools/scene_viewer/scenes/thruster_orbs_*`. In the current queue this is every player-model plan, so this plan runs alone.

Write-back for the orchestrator:
- STATUS: rewrite the "Thrusters" bullet (rule-placed Ø80 orbs, per-role fields, column check, stalks) and the "Compact pods" entry (mounts are now stalks; the search tool is gone).
- MAP: animation `thruster_layout_check.hpp` and `thruster_mount.hpp` purposes; modelling `thruster_placement.hpp`; drop `tools/thruster_layout`.
- PLAYTEST: replace P-REN-09's "Close up" line (pans, nacelles, forks) with the stalk wording and add Playtest steps 1-3.
- ISSUES: trim the files listed in Current state.

## Out of scope / follow-ups

- Foot pods animated toward the wanted direction (draft).
- Arm, gun and hand-over clearances against the new orbs, especially the heavy waist pair, which sits about where the hand-over plane passes the right hip (`derivedHandover`, x ≈ 293 mm on the heavy). For PLAN-high-base-short-arm and the step 5 re-plans.
- Pod and stalk mesh work: sunk pods, housings, a "coffin" lower pack, glow tone (`low-26-10-01-04`).
- The flame drawn as a cone while the check uses a column. Drawing the column is an art decision.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (D1, the draft, today's constants, or a named engineering choice: `k_thruster_layout_slack`, the 5 mm grid).
- [x] No new dependency edge violates MAP.md; no include cycle (`thruster_placement.hpp` sits under `suit_geometry.hpp` in the same target; `thruster_layout_check` already reads `:arm_layout`).
- [x] Simulation invariants hold: no sim code reads orbs or mounts; pack fields and the arm root unchanged (P4); kernel hash unchanged (A10, stop 4).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
