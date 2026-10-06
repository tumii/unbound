# PLAN-compact-pods: a compact thruster-pod layout with its pack mounts (pans, struts, rotating Y-yokes), the pack merged into the torso, arm sockets and the light's harness

Status: ready (developer approved 2026-10-06)
High pair: yes (a re-search of every orb row under new hard constraints, a pose-aware flame check over the firing rule, and mesh changes on three bones. Any error silently puts armour into flames or leaves orbs floating.)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 2: model the thrusters" (positions) and "Step 4", item 4b (housings, pack, light harness). This is re-plan segment 3 of 4 of the developer's order of 2026-10-06 (run log `docs/reports/2026-10-05-player-model-redesign.md` D28 (3), O13). It supersedes the blocked `docs/plans/PLAN-pack-mounts.md` and revisits the layout of PLAN-thruster-layout (`git show 7d3eb97^2:docs/plans/PLAN-thruster-layout.md`).
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",general,""build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""". The pack is armour, and the thrusters are built in, so they sit on the body, not off it.
- The same file, row ",style,""thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail.""". The orbs and their glow are unchanged, and no mount covers a flame.
- `csvs/unbound - movement.csv` "… you can jet/dash in 26 different directions". The only exhausts the game fires.
- `csvs/unbound - numbers - armors.csv` ",#thrusters,2,4,8". The orb count is unchanged.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The draft, quoted (the parts this plan delivers):
- Step 2: "shoulder: positioned over and behind the shoulders … it is set some centimeter behind the back so diagonal down-sidewards thrust would be possible"; "main: … Same rules for compactness"; "hip: like shoulders, but at waist height".
- 4b: "backpacks are integrated into the suit/armor as one mesh, no gap."
- 4b: "houseing of the thrusters must be re-meshed to allow the range of motion. For the main thrusters it could be almost only a pan in the armor, for the shoulder/waist thrusters, we need a support struct/straight arm that goes from the backpack's edges (lower mid sides) to the pod positions and provides a pan (for the blocked fireing positons and potentially the y-yoke to explain the swivel, but that should also rotate with the orb (as if the y's stem would be able to rotate)"
- 4b: "light: chevron straps go to the breast belt and back to the backpack (H-form). Straps seemlesly integrate into the backpack"

Runs after PLAN-body-proportions and PLAN-look-pitch are merged; the coder checks both are on `main` before step 1. Segment 4 (higher arm base, shortest arm) plans against this plan's result.

## Developer decisions (2026-10-06)

- C1 Compactness is a hard limit, not a preference ("the pod layout is very generous"). For every orb on every suit, `gap = min over obstacle parts of bodyPartOutsideMm(part, c) - r` must satisfy `g_lo <= gap <= r`, where `r` is the orb radius (35 / 40 / 45 mm). `g_lo` is 0 for pan-only orbs and the yoke's reach past the ball for yoked orbs (Design §Compactness). Every orb also stays horizontally inside its suit's hit capsule. This removes the light shoulder's 22 mm poke (O7) and the heavy hips 130 mm behind the waist (D14).
- C2 When compactness and the strict field (PLAN-thruster-layout B2) conflict, compactness wins. The search still minimises strict violations, and any that remain are pasted, logged and measured, not a stop. The fire rule already darkens a blocked orb. Coverage stays asserted: at least `k_thruster_min_firing` orbs fire for every exhaust in every pose, now including the look-pitch bend. A coverage failure stops the coder.
- C3 Flames must clear the mounts only along the 26 jet directions (O13 option b): the flames the fire rule actually fires for the 26 world exhausts, not every allowed direction or cell corner.
- C4 Shoulder and hip orbs (`k_yoked`) get a strut from the pack's side edge and a rotating Y-yoke, and no pan. The strut points in a non-jet direction (O13, a variant of option d). Mains and ankles (`k_pan_only`) keep pans.
- C5 Orbs avoid the stowed guns. No orb ball, yoke or mount solid may enter a stow solid (hard). A flame through a stow counts as a violation the search minimises.
- C6 The pack may move, but never up. Developer: "the inner mains may be better off moving a bit downwards, so stows are possible above them again (target is that the whole main pack is below the two stowed guns (on med/heavy) (so they must fit, but more room will be on top since the arm bases move up) -> let it move but never up in z."
  - The pack's lower edge keeps following the inner mains (R2), and its `backpack_bottom_up` never exceeds today's row value.
  - The small stow and the small carrier pair's root rest on the stow floor (the top of the highest main orb) instead of the pack bottom.
  - The medium stow keeps its rule under the pack top.
  - On the medium and heavy both stows must fit, with no small stow solid entering a medium stow solid (hard). The mains then sit in the lower pack and the stows above them.
- Inherited from the blocked PLAN-pack-mounts (developer 2026-10-05), unchanged:
  - S3 the ankle orbs get no strut; a short boss where the pan does not reach the shin;
  - S4 struts start on the pack's side edge;
  - K1 the light's H harness: the breast belt is the crossbar and wraps round the flanks into the pack sides; the straps run over the shoulders and down the back into the pack top;
  - K2 the integrated pack is armour (`k_primary`), blended into the torso; the dorsal ridge is dropped (PLAN-armor-refit decides on it).

## Planner decisions (engineering)

- E1 **The pack follows the inner mains, never up (C6).** Each candidate's body is `packFollowingInnerMains(row body, layout)` (only `backpack_bottom_up` and `backpack_bottom_half_right` change). The inner main's `up` never exceeds the row's.
  - The arm root reads `backpack_top` and `backpack_rear`, which do not change, so the throw origin should not move. The stow floor moves the small carrier roots, which are presentation only.
  - If `kernel_identity_test` fails anyway, re-pin the hash in its own commit with the message "sim change: <what> follows the compact pods (PLAN-compact-pods)" and explain it in the report (standing rule, run log O1). This is not a stop.
- E2 **One search, every constraint.** `tools/thruster_layout` re-searches the rows and derives the stow floor, the stows and the mounts from each candidate. The objective is lexicographic: `(excess, mount_hits, field_hits, score)` (Design §Keys). Excess is C1, C5, C6's stow fit and the strut clause, and must end at 0. Mount hits must end at 0. Field hits are minimised (C2). The score prefers tighter orbs. Pans are grown after the descent, so they never steer it.
- E3 **Flames are checked as fired, over a pose set.** For each of the 9 poses of `thrusterCheckPoses()` and each of the 26 world exhausts, the check runs `thrusterFiring` on the posed candidate. Every firing orb's flame along its fired axis is then tested against the posed body, the stows and every mount (C3). The pose set adds the look-pitch extremes (−89°, the 26° bend, and +89°) to PLAN-thruster-layout's seven, so chest-borne orbs are checked bent (orchestrator, segment 2).
- E4 **The strut direction is a rule, not a search output.** Each yoked orb's anchor is the point of the pack's side edge whose direction from the orb is angularly farthest from the orb's firing jet directions (Design §Mounts). It is computed at run time and is deterministic. Only pan sizes are pasted.
- E5 **No dependency cycle.** `LoftRing`, `buildLoft` and `buildFacetedLoft` move from `render:suit_mesh` into a new leaf target `render:loft_mesh`. `render:mount_mesh` depends on `loft_mesh`, and `suit_mesh` depends on `mount_mesh`. This fixes the blocked plan's `mount_mesh <-> suit_mesh` cycle.
- E6 **A pan that cannot fit is dropped.** A pan-only pair whose largest clear pan is below `k_pan_min_deg` gets `pan_deg = 0`: a boss and no pan. This is logged, not a stop. The orb still sits within `r` of its host (C1).
- E7 WIP reuse: branch `worktree-agent-a5221ce7ec4ba9cdf` (commits `9895ca3`, `a741e7d`) has `unbound/modelling/suit/thruster_mount.hpp` and `animation:thruster_mount` (`mountOutsideMm`, `yokePivotAxis`, `yokeOutsideMm`, `armSockets`, `armSocketOutsideMm`, `integratedPackPart`, `packBlendMm`, `chestBaseOutsideMm`). Cherry-pick them and adapt them to this contract. `tools/thruster_mount` and `mountFiringDirections` (cell corners) are not reused.

## Goal

The orbs stop floating. Every orb sits within one orb radius of the body or pack and inside its hit capsule. Each one is held by visible armour:
- mains: a pan in the pack;
- ankles: a pan on the shin;
- shoulders and hips: a strut from the pack's side edge and a Y-yoke that turns with the orb.

No flame the game fires passes through any of it. The pack becomes one surface with the back armour, the arm roots get sockets, and the light gets its H harness. This is the CSV's "build into armor, no big backpack jetpack", and it is the body that PLAN-armor-refit and segment 4 build on.

## Scope

- In:
  - S0. The stow floor (C6): `derivedStowFloor`, `SuitGeometry::stow_floor_up`, the small carrier root and the small stow resting on it, and `armLayoutStowsAt` for candidates.
  - S1. A new `animation:thruster_layout_check` with the compactness measure, stow keep-out, the 9-pose fired-flame check and the search keys. It also takes a candidate-taking `buildThrusterClearance` overload.
  - S2. Mount data (`thruster_mount.hpp`) and the mount model (`animation:thruster_mount`) for candidate layouts.
  - S3. `tools/thruster_layout` re-searched under E1 and E2, followed by the pan growth. It prints the orb rows and `k_thruster_mount_rows`.
  - S4. The pasted rows. C1 asserted on the rows (R8); mount hits asserted empty; coverage asserted over 9 poses; the strict field and the fired-flame body and stow hits asserted where the search reached zero, measured otherwise (C2).
  - S5. `render:loft_mesh` extracted (E5). New `render:mount_mesh`: pans, tubes, yokes and sockets.
  - S6. The chest base becomes the smooth union of the chest undersuit and the integrated pack. The pack slot's base becomes the chest-borne mounts and sockets. The shin base gains the ankle pans and bosses. The pack cushion, front face and dorsal ridge are deleted.
  - S7. The light harness: back runs and the belt wrap into the pack.
  - S8. Yokes drawn in mesh mode with the pivot axis following the drawn orb axis.
  - S9. Scene scripts and the art round.
- Out (do not add):
  - The forbidden sets, the 20° cones, the fire rule's logic, the flame length and margins, orb radii and counts. Every pack field except the two R2 bottom fields; the pack top and rear.
  - Arm layout and arm-ready rows; the medium stow's rule and `k_medium_stow_drop`; hanging and drawn guns. Segment 4 re-searches them against this result and raises the arm base.
  - Mid and capsule mode mounts: orbs stay free there, with identical firing.
  - Medium and heavy scale mail, chevrons, heavy plates, the dorsal ridge (PLAN-armor-refit).
  - Making mounts obstacles of the fire rule or of the clearance table.

## Current state

Read the merged code. As of this plan's writing:

- Rows: `k_suit_geometry_inputs` in `unbound/modelling/suit/suit_geometry.hpp`, `.thrusters` (`ThrusterLayout {pod_radius, right[8], pair_count}`), orb radii 35/40/45. `derivedThrusters`, `thrusterBone` (ankles: their shin; every other role: `k_chest`). `thrusterPlacementRelationsHold` (R1-R7, constexpr, static_asserted per row through `thrustersHold`). The doc comment on `k_suit_geometries` documents the rows and the two hand edits (heavy hip `(245, -490, 1375)`, light shoulder `right = 215`).
- Measured gaps on today's rows (orb surface to the drawn back or pack, approx.): light shoulder ~35 mm (and 22 mm outside the 300 mm capsule); medium shoulder ~150, upper main ~55; heavy shoulder ~190, upper mains ~75, hip ~225. Hit capsule radii (`suit::describe(t).radius`, `unbound/common/suit/suits.hpp`): 300 / 500 / 700 mm.
- `src/unbound/animation/thruster_firing.hpp`: `flameObstaclePart`, `exhaustClearsBody`, `buildThrusterClearance(suit, length)`, `thrusterFieldViolations(parts, pods, length)`, `suitThrusterFieldViolations`, `thrusterJetDirection`, `thrusterForbidden`, `flameClearsOrb`, `thrusterPodAllows`, `thrusterFiring` (reads role, side and radius from `suitThrusters(suit)` and positions from its `pods` argument), `k_thruster_min_firing`, `k_thruster_clearance_margin_mm`.
- `tools/thruster_layout/layout_search.hpp`: `firstPassThrusterLayout`, `layoutScore`, `packFollowingInnerMains`, `layoutViolationCount`, `searchThrusterLayout` (starts s1-s4, steps 10-80 mm, objective `(violations, score)`); binary `search --suit <s> [--verbose]`.
- Coverage: `tests/render_sim/thruster_orbs_step_world_test.cc` `ThrusterLayoutCoverageTest` over the seven `coveragePoses()` (rest, `root_pitch ±k_air_lean_max`, `root_roll ±`, standing target at view ±60°) through `render::thrusterPodPoses` (`src/unbound/render/entity_effects.hpp`). One logged exception: `coverageMeasuredOnly` (light, root_pitch−, exhaust (0,1,0)). B2 is asserted in the same file.
- Posed body: `src/unbound/animation/body_pose.hpp` `posedBodyPartPoses(state, aim, now, motion)`, `posedBodyPartOutsideMm(state, layer, part, p)`. Bone poses: `torsoSkeletonPose(state, frame, motion)` (`body_motion.hpp`), `restPointOn(suit, torso, bone, point)`. After PLAN-look-pitch, `bodyMotionTarget(state, aim)` applies `applyLookPose` (torso bend to 26° at view −89°, lean back 13° at +89°).
- Stows: `animation:arm_layout` `armLayoutStows(suit)` (`ArmLayoutStow {weapon, carrier, solids[2], solid_count}`, `WeaponBoxPose` in the body frame, `physics/weapon_pose.hpp`). There is no public box distance function. Stow keys are in `src/unbound/animation/handover_pose.hpp` (`SwingKey::k_stow`, ~l.96-110 and Doxygen ~l.205-215):
  - the small carrier's stow lies across the lower pack at `L.backpack_bottom + s`, with `s = carriers.small_pair.segment_radius + k_stow_gap`;
  - the medium carrier's stow sits with its top `k_medium_stow_drop` below `L.backpack_top`.

  `derivedCarrierArms` (`suit_geometry.hpp` ~l.223) roots the small pair at `u_s = L.backpack_bottom` and the medium pair at `L.backpack_top`. Today's vertical room on the pack (pack bottom..top, highest main orb top, medium stow top): medium 1215..1570, 1390, 1515; heavy 1345..1720, 1700, 1665.
- Mesh: `src/unbound/render/suit_mesh.hpp` (`LoftRing` ~l.61, `buildLoft` ~l.87, `buildFacetedLoft` ~l.115, `buildSuitMeshes`, `SuitMeshTable`); `render:arm_mesh` depends on `suit_mesh` for lofts. `render:entity_effects` `thrusterPodPoses`, `addThrusters`. The `k_backpack` base is today's cushion and front face; its armour is the dorsal ridge; `k_chest` armour holds the light's straps and breast band.
- Pack reads: `derivedArmRoot` and the throw offset read `backpack_rear` and `backpack_top`, which are unchanged. `derivedCarrierArms` and the small stow read `backpack_bottom`, and both move to the stow floor (S0). Kernel hash as on `main` after PLAN-look-pitch.
- WIP: branch `worktree-agent-a5221ce7ec4ba9cdf` (E7). Its free-cone pictures `/tmp/unbound_sv/pack-mounts/r1/free_cones/` show why per-cell pans failed.
- STATUS "Thruster orbs and the slim pack", "Thruster layout". ISSUES entries this plan closes or touches:
  - "Thruster-layout leftovers" (a) (heavy hips floating) and (b) (medium upper mains in the stowed gun; the other (b) items stay);
  - "Thruster-orbs leftovers" (e)(d) (mesh-mode pack shell inside out, 10-14 mm past armour reach);
  - "Body-proportions demotions" (the heavy hip jet into the abdomen, restored if B2 is reached);
  - run log O7, O13, D14, D25.

## Design

### Frames and names

- Body frame at rest `(right, forward, up)`, mm, origin at the feet. Pod `i`: centre `c`, radius `r`, side `σ` (+1 right), role, bone `B = thrusterBone`. `L = k_thruster_flame_length_mm` (3000, `render/entity_visual_tuning.hpp`), `m = k_thruster_clearance_margin_mm`.
- "Obstacle parts": the drawn parts `suitBody(suit)` with `isThrusterObstacle(kind)` (pack included, arms excluded). This is the set the strict field already clears.

### Candidates

A candidate is `ThrusterCandidate {body, layout, mounts}`, with `body = packFollowingInnerMains(row body, layout)`. The table's own candidate is `suitThrusterCandidate(suit)` (the row's body, `.thrusters`, `k_thruster_mount_rows[suit]`). Every check below reads the candidate's `buildBody(body)` (its parts) and `derivedThrusters(layout)` (its pods), never the table's, except where the bone poses are taken from the suit's skeleton, which no candidate changes.

### Stow floor (C6, S0; modelling and animation)

- `derivedStowFloor(body, layout) = max(L.backpack_bottom, max over main-role twins q of right[q].center.up + pod_radius)` (main roles: `k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_upper_outer`). On the light this is `L.backpack_bottom` (R2), so the light is unchanged.
- `SuitGeometry::stow_floor_up = derivedStowFloor(row body, row layout)`.
- `derivedCarrierArms` gains a parameter `stow_floor_up` and roots the small pair at `u_s = stow_floor_up` (was `L.backpack_bottom`), at `right = backpackHalfRightAt(p, u_s)`. `makeSuitGeometry` passes the row's floor.
- `handover_pose.hpp` `k_stow`, small carrier: `L.backpack_bottom + s` becomes `G.stow_floor_up + s`. The Doxygen follows. The medium carrier's `k_stow` is unchanged.
- `armLayoutStowsAt(suit, stow_floor_up)` is `armLayoutStows(suit)` with every small-carrier stow's solids translated by `(0, 0, stow_floor_up - suitGeometry(suit).stow_floor_up)`. That is exact, because the floor enters the small stow only as that offset. `armLayoutStows(suit)` equals `armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)`.
- Stow fit (medium and heavy, i.e. both carrier capacities > 0): for every small-carrier stow `S` and medium-carrier stow `M` of `armLayoutStowsAt`, every solid pair is disjoint: separating-axis test on the two oriented boxes, touching allowed. The fit depth is the smallest translation along `up` that separates them (≥ 0, ceil mm), summed over pairs.

### Compactness (C1, "R8")

- `gap_i = min over obstacle parts P of bodyPartOutsideMm(P, c_i) - r` (exact Euclidean on every shape).
- Bounds: `g_lo(i) <= gap_i <= r`, with `g_lo = 0` for `k_pan_only`. For `k_yoked`, `g_lo = R_f + 1.5 w_f - r = g1 + 2.5 w_f` (10.5 mm with the knobs), so the turning fork never enters the body.
- Capsule: `poke_i = max(0, ceil(sqrt(right² + forward²)) + r - describe(suit).radius) == 0`.
- Stows (C5): with `ρ_i = r` (pan-only) or `R_f + 1.5 w_f` (yoked), `min over stow solids S of armLayoutStowsAt(suit, derivedStowFloor(candidate)) of weaponBoxOutsideMm(S, c_i) >= ρ_i`.
- Pack never up (C6): `backpack_bottom_up <= k_pack_bottom_up_cap[suit]`. That is a new modelling constant equal to the rows' `backpack_bottom_up` on `main` before this plan (light 1090, medium 1215, heavy 1345 mm), and it is static_asserted per row.
- Documented on `k_suit_geometries` as R8 (C1), R9 (C5) and R10 (C6: pack never above its pre-plan bottom, stows fit). They are asserted by a test on every row, not static_asserted, because `bodyPartOutsideMm` is not constexpr.

### Mounts (C4, S3, S4, E4, E6)

Per right pod; a left pod's mount is its right twin's mirrored across `right == 0`. Knobs (WIP values): `g1 = w_f = g2 = 3`, pan-only gap 6, `w_s = 2r/5`, `w_b = r/2`, `t = armorLayout(suit).plate_thickness`, `R_f = r + g1 + w_f`.

- Firing jet directions at rest, `J_i`: every `thrusterJetDirection(k, σ)` with bit `k` clear in `thrusterForbiddenMask(role)` and `!flameObstaclePart(suitBody(suit), c, r, d, L)`, in jet-direction order.
- `k_yoked` (shoulder, hip): no pan, a strut and a yoke.
  - `E_σ` is the pack's side edge, the segment from `(σ backpack_bottom_half_right, L.backpack_forward, L.backpack_bottom)` to `(σ backpack_top_half_right, L.backpack_forward, L.backpack_top)`.
  - Candidates are `P_k = E_σ(k / 64)`, `k = 0..64`, each with `s_k = unit(P_k - c)`.
  - The chosen `P` maximises `min over d ∈ J_i of angle(s_k, d)`. Ties within 1e-9 rad go to the smaller `|P_k - c|`, then the smaller `k`. An empty `J_i` gives the nearest `P_k`.
  - `A = P - w_s n_pack(P)` (`n_pack` the outward unit gradient of the pack part, central difference 0.5 mm), and `s = unit(A - c)`.
  - The strut is a capsule of radius `w_s` from the fork apex `c + s (R_f + w_f)` to `A`.
  - The yoke is the half-ring `{c + R_f (cos θ p + sin θ s) : θ ∈ [0, π]}`, tube radius `w_f`, plus pivot balls of radius `1.5 w_f` at `c ± R_f p`, with `p = yokePivotAxis(s, a, bone up, bone right)` for orb axis `a`.
- `k_pan_only` (mains on the pack, ankles on their drawn shin):
  - `H` is the pack part (mains) or the drawn `k_shin` of the pod's side (ankles); `d_H = bodyPartOutsideMm(H, c)`, `s = -n_H(c)`, `A = c + s (d_H + 2)`.
  - Pan: the spherical shell zone `R_p <= |x - c| <= R_p + t`, `angle(x - c, s) <= β`, with `R_p = r + 6` and `β = pan_deg` of the pair.
  - Boss: a capsule of radius `w_b`. With a pan (`β > 0`) it runs from `c + s (R_p + t/2)` to `A`, and only when `|A - c| > R_p + t - 2`. Without a pan (`β == 0`) it always runs from `c + s r/2` to `A`.
  - If `d_H <= 0` (the centre is inside its host), there is no boss and the pan is as above.
- Arm sockets: as WIP `armSockets` (utility root, plus the heavy large-arm root), a cup under each root. They follow `arm.root` automatically when segment 4 moves it.
- Integrated pack and chest base: as WIP `integratedPackPart` (front face moved forward by the smallest even mm `>= drawnInflation(k_chest) + 1`, back fixed) and `chestBaseOutsideMm = smin(undersuit chest, integrated pack, k = k_pack_blend_share * drawnInflation(k_chest))`.

### Fired flames (C3, E3)

- `thrusterCheckPoses()` has 9 poses, in this order:
  - rest;
  - `root_pitch +k_air_lean_max`, `root_roll +k_air_lean_max`;
  - standing target at view +60°;
  - `root_pitch −`, `root_roll −`;
  - standing target at view −60°;
  - standing target at view −89°;
  - standing target at view +89°.

  So the first seven are PLAN-thruster-layout's set in its order. The standing poses use `bodyMotionTarget(state, aim)` with `state.body.grounded = true`. The others use the given `BodyMotion` and `grounded = false`. Every pose has yaw heading `(0, 1, 0)`, `state.body.jetting = true` and `now = 0`.
- For a candidate (pods `t`, mount row `rows`): `T = buildThrusterClearance(suitBody(suit), t, L)`. For each pose and each world exhaust `w = normalized(k_jet_directions[e])`, `e = 0..25`:
  - `torso = torsoSkeletonPose(state, aim.frame, motion)`;
  - each pod's centre is `restPointOn(suit, torso, B_i, c_i)`, with the axes of `torso.bones[B_i]`;
  - `fires = thrusterFiring(suit, T, inputs, (0, 1, 0), w, true, L)`.
- Each firing pod `i` with axis `a` is sampled with `flameObstaclePart`'s rule: `p_j = c_i + a (0.55 r + a_j)`, `a_j = min(10 j, L)`, `f_j = thrusterFlameRadiusMm(r, a_j, L)`. It hits obstacle `X` when `X(p_j) < f_j + m` for some `j`. The obstacles are:
  - body: every obstacle part of the candidate's `buildBody(body)`, each carried by its bone (`bodyPartBones`) through `torso`, the sample mapped back into that bone's rest frame and measured with `bodyPartOutsideMm`. For the table's candidate this equals `posedBodyPartOutsideMm` on `posedBodyPartPoses(state, aim, 0, motion)` for every non-arm part. At rest every fired axis is a jet direction or a split member, both grid directions whose table bit is exact, so the rest pose yields no body hit;
  - stows: every solid of `armLayoutStowsAt(suit, derivedStowFloor(candidate))`, carried rigidly by `k_chest`;
  - mounts (each in its own bone's rest frame, the sample mapped back through that bone): every pan and connector (owner `m`); every other yoked pod's yoke bound ball (radius `R_f + 1.5 w_f` about its centre, owner `m != i`); pod `i`'s own yoke posed for pivot `yokePivotAxis(s_i, a_bone, bone up, bone right)`, with `a_bone` the fired axis in pod `i`'s bone axes; `chestBaseOutsideMm`; every socket; and on the light the harness bound (`envelopePart` of the core chest).
- The mount, chest-base, socket and harness hits are mount hits. The body and stow hits are field hits.

### Keys (E2)

- `excess` = Σ over right twins of these terms (integer mm, `ceil` of each positive real):
  - `max(0, gap - r)` and `max(0, g_lo - gap)`;
  - `poke`;
  - once per candidate, `max(0, body.backpack_bottom_up - k_pack_bottom_up_cap[suit])` (C6);
  - once per candidate (not per twin), the stow fit depth (C6);
  - `max(0, ρ - min stow distance)`;
  - for a yoked twin, the strut-body depth: max over strut-axis samples every 2 mm from the fork apex to `2 w_s` before `A` of `max(0, w_s - bodyPartOutsideMm(P, x))` over obstacle parts other than the pack;
  - the mount-stow depth: max over samples of `max(0, w - weaponBoxOutsideMm(S, x))`, where connector-axis samples every 2 mm carry `w` = its radius, and pan samples (mid-shell sphere `R_p + t/2`, polar 0..β in 3° steps, 120 azimuths) carry `w = t/2`.
- `mount_hits` = the number of distinct `(pose, exhaust, pod, obstacle)` mount hits.
- `field_hits` = `|thrusterFieldViolations(suitBody, t, L)|` (B2 at rest, orbs included) + the number of distinct body and stow hits over the pose set.
- `score` = Σ over right twins of `ceil(max(0, gap))`.
- Compared lexicographically.

### The search (`tools/thruster_layout`)

- Starts:
  - s1 is the suit's current row;
  - s2 is s1 with every twin except the inner main moved to `round(c - n (gap - floor(r/2)))` (componentwise to whole mm; `n` the outward unit gradient of the nearest obstacle part at `c`), only for twins whose `gap > r`, and only if the relations still hold for that twin; otherwise the twin keeps s1.
  - Run both, and keep the better final keys (ties to s1).
- Moves:
  - each twin in table order, axis right, forward, up, step 5, 10, 20, 40, 80 mm, sign `-` first. The inner main moves on every axis; the pack follows it (E1).
  - Admissible iff `thrusterPlacementRelationsHold(type, packFollowingInnerMains(row body, layout), layout)` and `right > 0`. The pack cap is in `excess`, not in admissibility, so the descent can cross it.
- Descent: evaluate every admissible move, take the smallest keys (ties to the earliest move), apply it iff strictly better, and stop when none is. Mount rows during the descent are all zero (no pans).
- Pan growth, after the descent:
  - for each pan-only pair in table order, the largest whole `β ∈ [k_pan_min_deg, k_pan_max_deg]` such that `mount_hits` stays 0 and the mount-stow depth stays 0 with the pans found so far, else 0 (E6);
  - repeat the pass until no value changes (the pans only ever shrink after the first pass, so this terminates).
- Output: per suit, the `.thrusters` initializer, the `ThrusterMountRow`, the four keys, and with `--verbose` every excess term, mount hit and field hit as `pose exhaust role side obstacle`.
- Output: the `.thrusters` initializer, the two pack fields (`backpack_bottom_up`, `backpack_bottom_half_right`) and the `ThrusterMountRow`.
- `layoutScore`, `firstPassThrusterLayout` and `layoutViolationCount` are deleted with their tests; the new keys replace them. `packFollowingInnerMains` stays.

### Rows (S4)

- Paste each suit's `.thrusters`, the two pack bottom fields and `k_thruster_mount_rows`. Both hand edits are gone (the search output stands). Rewrite the `k_suit_geometries` thruster and pack paragraphs: R8-R10 are added, the rows are "PLAN-compact-pods' search", the old hand-edit sentences are deleted, and the stow floor is described.
- `thrusterPlacementRelationsHold` stays as is (R1-R7). R2 holds by `packFollowingInnerMains`.
- Coverage: `coveragePoses()` in the test is replaced by `thrusterCheckPoses()`. `coverageMeasuredOnly` keeps only the light case, and only if it still fails.

### Meshes (S5-S8; render)

- `render:loft_mesh` (`loft_mesh.hpp/.cpp`): `LoftRing`, `buildLoft` and `buildFacetedLoft` moved verbatim. `suit_mesh.hpp` includes it, so existing callers keep compiling. `render:suit_mesh` and `render:arm_mesh` add the dep.
- `render:mount_mesh` → `loft_mesh`, `entity_vertex`, `animation:thruster_mount`. `render:suit_mesh` → `mount_mesh`. `render:entity_effects` → `mount_mesh`.
- Chest base: surface nets of `chestBaseOutsideMm` over the union of the drawn chest's and the pack's bounds, grown by two cells. The cell is `min(undersuitCellMm(chest), mannequinCellMm(pack part))`. Vertex tone is `k_primary` where the pack term is the smaller argument of `smin`, else `k_undersuit`.
- `k_backpack` slot base: every chest-borne pod's pan (if `β > 0`) and connector, right twin then left, per pair in table order, then the sockets. Its armour is empty: the cushion, front face and ridge are deleted.
- `k_shin` base: the undersuit plus that side's ankle pans and bosses.
- Light harness (armour of `k_chest`, `strap_band_rows > 0`): back runs and belt wrap exactly as the blocked plan's §Light harness. That text is restated here:
  - Back runs, one per side: chevrons down the back at `x = ±x_s` on the inscribed ellipse's back point. Chevron `k`'s tip is at `y = hy - A.scale_length - k p_s`, and the run ends at the first tip inside the integrated pack.
  - Belt wrap: each band row continues past its outermost front column, at the same arc spacing round the flank, and ends at the first column whose tip lies inside the integrated pack.
  - Lips are `k_emissive` except the first chevron of each run. Every harness vertex lies inside `envelopePart(core chest)` (0.5 mm) or inside the integrated pack.
- Yokes: `SuitMeshTable::yoke_mesh[suit][q]` (`std::optional<std::size_t>`, set for yoked pairs). `addThrusters`, `k_mesh` only, after each yoked orb: `addRigidMesh(yoke_mesh, c_posed, right = p, up = cross(p, s), forward = s, suitMeshPalette(...), glowForAlpha(k_glow_suit_seam, 1))`. Here `s` is carried by the bone and `p = yokePivotAxis(s, a, bone up, bone right)` with `a` the drawn orb axis (firing or dark). The frames come from the pure helper `thrusterYokeDraws`.

### Dependency edges (new; update `scripts/dependency_rules.txt`, run `scripts/dependency-graph.sh --check`)

- `//unbound/modelling:suit` gains `thruster_mount.hpp`.
- `animation:thruster_mount` → modelling (`suit`, `body_solid`, `anatomy`, `frame_offset`), `animation:thruster_firing`.
- `animation:thruster_layout_check` → `thruster_mount`, `thruster_firing`, `arm_layout`, `body_pose`, `body_motion`, `body_motion_drive` (bodyMotionTarget's target), `physics:types`, modelling, common.
- `render:loft_mesh`, `render:mount_mesh` as above.
- `tools/thruster_layout` → `animation:thruster_layout_check`. Its existing rule lines (animation, common, modelling, `render:entity_visual_tuning`) cover it.
- No edge points from animation to render. Nothing in `physics` changes.

### Demotion

Only these families may move from asserted to measured, each listed in the coder's final report with HEAD value and value before (the orchestrator files them in ISSUES "Compact-pods demotions"):
- (a) arm, gun, hang or ready clearance against orbs, mounts or the moved small stow and small carrier in `animation:arm_layout`, `arm_ready`, the carrier and hand-over tests and `tools/arm_layout` (`k_arm_orb`, `k_gun_orb`, `k_arm_stow`, `k_gun_stow` and kin), which segment 4 re-searches;
- (b) per C2, the strict field (B2) or the fired-flame body and stow hits of a suit where the pasted result is non-zero.

Any other failing test is a regression to fix.

### Tuning knobs (art round; log every move; every move re-runs the tool and re-pastes)

`g1`, `w_f`, `g2` in [2, 6]; strut share in [1/4, 1/2]; boss share in [1/3, 2/3]; pan-only gap in [3, 10]; `k_pan_max_deg` in [60, 120]; socket shares ±15 %; `k_pack_blend_share` in [1/2, 1]. Not knobs: the C1 bounds, the pose set, `k_pan_min_deg`.

### Scene shots (art critic; 720p only, developer rule; output `/tmp/unbound_sv/compact-pods/<script>/`)

| Script | What | Settings |
|---|---|---|
| `thruster_orbs_{a_fields,b_close,c_pack}.sh` (existing) | Compact layout in body mode, fields of fire | as merged, 1280×720 |
| `mounts_a_back.sh` (WIP) | Pack merged in, pans, struts, yokes, sockets | per suit, `--camera back` and `side`, `--distance 3000`, no guns, `--suit-model mesh`; once with `--mesh-armor off` |
| `mounts_b_firing.sh` (WIP) | Yokes turning: jet up, down, forward, back, left, right | as `thruster_orbs_a_fields.sh`, mesh |
| `mounts_c_harness.sh` | Light H and belt wrap into the pack | light, front, side, back, `--distance 1500`, mesh |
| `mounts_d_bend.sh` | View pitch −89 and +89, jetting down and back, mesh, side camera | per suit |

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp  (changed)

/// \brief The highest a suit's pack bottom may sit (mm, `backpack_bottom_up`): the rows' value
///   before PLAN-compact-pods (developer C6, "never up in z"). Static_asserted per row:
///   `body_proportions.backpack_bottom_up <= k_pack_bottom_up_cap[type]`.
inline constexpr std::array<MilliMeterI32, k_suit_count> k_pack_bottom_up_cap{/* 1090, 1215, 1345 mm */};

/// \brief The stow floor (mm, up): `max(bodyLandmarks(body).backpack_bottom, max over twins q of
///   `layout` with a main role of right[q].center.up + layout.pod_radius)`. The small stow and the
///   small carrier root rest on it, so every main orb lies below the small stow. Equals
///   `backpack_bottom` when the inner mains are the only mains (R2). Pure, constexpr.
/// \pre `layout` has a `k_main_lower` twin.
[[nodiscard]] constexpr MilliMeterI32 derivedStowFloor(BodyProportions const& body,
                                                       ThrusterLayout const& layout);

// SuitGeometry: + MilliMeterI32 stow_floor_up (= derivedStowFloor of the row's body and layout).
// derivedCarrierArms(p, capacity, lengths, arm_root, l, stow_floor_up): the small pair's root at
//   up = stow_floor_up, right = backpackHalfRightAt(p, stow_floor_up); everything else unchanged.

// src/unbound/animation/handover_pose.hpp: k_stow, small carrier, anchor up = G.stow_floor_up + s
//   (was L.backpack_bottom + s); Doxygen follows. Medium carrier unchanged.

// src/unbound/animation/arm_layout.hpp  (added)

/// \brief `armLayoutStows(suit)` with every small-carrier stow's solids translated by `(0, 0,
///   stow_floor_up - suitGeometry(suit).stow_floor_up)` (mm); other stows unchanged, same order.
///   `armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up) == armLayoutStows(suit)`. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ArmLayoutStow> armLayoutStowsAt(suit::SuitType suit,
                                                          MilliMeterI32 stow_floor_up);

// unbound/modelling/suit/thruster_mount.hpp  (inside //unbound/modelling:suit)

/// \brief How an orb is mounted in mesh mode: `k_yoked` (strut from the pack's side edge and a
///   rotating Y-yoke, no pan) or `k_pan_only` (a pan when its row entry is non-zero, and a boss
///   where the pan does not reach its host, always a boss without a pan).
enum class ThrusterMountKind : U8 { k_yoked, k_pan_only };

/// \brief `k_yoked` for `k_shoulder` and `k_hip`; `k_pan_only` for every other role. Pure.
[[nodiscard]] constexpr ThrusterMountKind thrusterMountKind(ThrusterRole role);

inline constexpr U8 k_pan_min_deg = 30;
inline constexpr U8 k_pan_max_deg = 90;

/// \brief A suit's pan sizes, pasted from `tools/thruster_layout`: `pan_deg[q]` the angular radius
///   (whole degrees) of right-twin pair `q`'s pan and its mirror's; 0 means no pan.
struct ThrusterMountRow {
    std::array<U8, k_max_thruster_pairs> pan_deg{};
    constexpr bool operator==(ThrusterMountRow const&) const = default;
};
inline constexpr std::array<ThrusterMountRow, k_suit_count> k_thruster_mount_rows{/* pasted */};

/// \brief True iff for each pair `q < pair_count` of `suit`: `pan_deg[q] == 0` when the pair is
///   `k_yoked`, and `pan_deg[q] == 0` or in `[k_pan_min_deg, k_pan_max_deg]` when `k_pan_only`;
///   and every entry from `pair_count` on is 0. Static_asserted per suit. Pure.
[[nodiscard]] constexpr bool thrusterMountRowHolds(ThrusterMountRow const& row,
                                                   suit::SuitType suit);

// src/unbound/animation/thruster_firing.hpp  (added overload)

/// \brief As `buildThrusterClearance(suit, length)` for arbitrary orbs: `pods` (positions free;
///   `pods.size() <= k_max_thrusters`), bit `c` of `clear[i]` set iff `!flameObstaclePart(parts,
///   pods[i].center, pods[i].radius, thrusterClearanceCellRepresentative(c), length)`. The suit
///   overload equals this with `suitBody(suit)`, `suitThrusters(suit)`. Pure, deterministic.
/// \pre every radius > 0; `length >= 0`.
[[nodiscard]] ThrusterClearance buildThrusterClearance(std::span<BodyPart const> parts,
                                                       std::span<ThrusterGeometry const> pods,
                                                       MilliMeterF64 length);

// src/unbound/animation/thruster_mount.hpp  (target animation:thruster_mount)

/// \brief A layout under test: body proportions (`packFollowingInnerMains` of the row's body),
///   orb layout, pan row.
struct ThrusterCandidate { BodyProportions body; ThrusterLayout layout; ThrusterMountRow mounts; };

/// \brief The table's own candidate: the row's `body_proportions`, `.thrusters` layout and
///   `k_thruster_mount_rows[suit]`. \pre `suit` valid.
[[nodiscard]] ThrusterCandidate suitThrusterCandidate(suit::SuitType suit);

/// \brief One orb's mount at rest in the body frame (mm). `axis` (`s`, unit, from the orb toward
///   its support), `anchor` (`A`), the pan (`pan_inner_mm` = `R_p`, `pan_thickness_mm` = plate
///   thickness, `pan_deg`; `pan_deg == 0` means no pan), the connector (`connector`, segment ends,
///   radius `connector_radius_mm`; a strut for `k_yoked`, a boss for `k_pan_only`; absent only for
///   a pan-only orb whose pan reaches its host or whose centre is inside it), for `k_yoked`
///   `fork_radius_mm` (`R_f`) and `fork_tube_mm` (`w_f`), both 0 otherwise.
struct ThrusterMount { /* kind, pod, center, axis, anchor, pan_inner_mm, pan_thickness_mm,
                          pan_deg, connector, connector_radius_mm, fork_radius_mm, fork_tube_mm */ };

/// \brief The firing jet directions `J_i` of pod `index` at rest, in its bone's axes: every
///   `thrusterJetDirection(k, side)` whose bit `k` is clear in `thrusterForbiddenMask(role)` and
///   for which `flameObstaclePart(parts, center, radius, d, length)` is empty, ascending in `k`.
///   Pure. \pre `index < pods.size()`; `length >= 0`.
[[nodiscard]] std::vector<Vec3<double>> thrusterFiringJetDirections(
    std::span<BodyPart const> parts, std::span<ThrusterGeometry const> pods, std::size_t index,
    MilliMeterF64 length);

/// \brief The mounts of `c` on `suit`, in pod order `derivedThrusters(c.layout)`, per
///   PLAN-compact-pods Design §Mounts, with hosts from `buildBody(c.body)`, pan sizes `c.mounts`
///   and `J_i = thrusterFiringJetDirections(buildBody(c.body), pods, i,
///   k_thruster_flame_length_mm)`.
/// \pre `c.layout` has the role set and radius of `suit`'s row; every twin `right > 0`;
///   `thrusterMountRowHolds(c.mounts, suit)`.
/// \detail Contracts: `axis` unit. `k_yoked`: no pan; `anchor` within `connector_radius_mm`
///   (1e-6) of the chosen `E_σ` point; that point maximises the smallest angle between
///   `unit(P_k - center)` and `J_i` over the 65 samples (ties: nearer, then lower k). `k_pan_only`:
///   `anchor` 2 mm inside the host along its nearest-point direction (1e-3); boss presence as
///   Design §Mounts. Left = right twin mirrored. Pure, deterministic.
[[nodiscard]] std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit,
                                                        ThrusterCandidate const& c);
/// \brief `thrusterMounts(suit, suitThrusterCandidate(suit))`.
[[nodiscard]] std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit);

/// \brief Signed exact distance (mm, negative inside) from `(r, f, u)` to the static solids of
///   `mount`: the pan zone (none when `pan_deg == 0`) and the connector capsule; +infinity when
///   it has neither. Mirror-invariant. Pure. \pre `mount` from `thrusterMounts`.
[[nodiscard]] double mountOutsideMm(ThrusterMount const& mount, double r, double f, double u);

// yokePivotAxis, yokeOutsideMm, ArmSocket, armSockets, armSocketOutsideMm, packBlendMm: as the
// WIP header (commit a741e7d) states them, unchanged. integratedPackPart and chestBaseOutsideMm:
// as WIP, plus overloads taking `BodyProportions const& body` (the pack from `buildBody(body)`);
// the suit overloads equal them with the row's body.

// src/unbound/animation/thruster_layout_check.hpp  (target animation:thruster_layout_check)

/// \brief Signed exact distance (mm, negative inside) from body-frame point `p` to box `box`
///   (`WeaponBoxPose` convention, lengths in mm). Pure. \pre `box` axes orthonormal.
[[nodiscard]] double weaponBoxOutsideMm(WeaponBoxPose const& box, Vec3<double> const& p);

/// \brief `min over parts j with isThrusterObstacle(parts[j].kind) of bodyPartOutsideMm(parts[j],
///   pod.center) - pod.radius` (mm): negative when the ball enters an obstacle part. Pure.
/// \pre `parts` contains at least one obstacle part.
[[nodiscard]] double thrusterOrbGapMm(std::span<BodyPart const> parts,
                                      ThrusterGeometry const& pod);

/// \brief The lower gap bound of C1: 0 for `k_pan_only`, `k_mount_orb_gap_mm + 2.5 *
///   k_mount_fork_tube_mm` for `k_yoked`. Pure.
[[nodiscard]] double thrusterOrbGapMinMm(ThrusterRole role);

/// \brief How far (whole mm, >= 0) `pod` pokes horizontally outside `suit`'s hit capsule:
///   `max(0, ceil(sqrt(right² + forward²)) + radius - describe(suit).radius)`. Pure.
[[nodiscard]] I64 thrusterCapsulePokeMm(suit::SuitType suit, ThrusterGeometry const& pod);

/// \brief One pose of the check set: a name, the motion (used when `!standing_target`), the view
///   pitch in degrees, and whether the motion is the standing `bodyMotionTarget` at that pitch.
struct ThrusterCheckPose { char const* name; BodyMotion motion; double view_pitch_deg;
                           bool standing_target; };

/// \brief The 9 poses of PLAN-compact-pods Design §Fired flames, in that order: rest,
///   root_pitch+, root_roll+, stand_view+60, root_pitch-, root_roll-, stand_view-60 (leans at
///   `k_air_lean_max`), then stand_view-89 and stand_view+89. Pure.
[[nodiscard]] std::vector<ThrusterCheckPose> thrusterCheckPoses();

/// \brief What a fired flame met.
enum class FiredObstacle : U8 { k_body_part, k_stow, k_pan, k_connector, k_yoke, k_chest_base,
                                k_socket, k_harness };

/// \brief One fired flame meeting an obstacle: pose index in `thrusterCheckPoses()`, exhaust
///   index `e` in `k_jet_directions`, firing pod, obstacle kind and index (part index in
///   `suitBody`, stow index in `armLayoutStows`, owner pod for pan/connector/yoke, socket index,
///   0 otherwise). Totally ordered by its fields in that order.
struct FiredFlameHit { std::size_t pose; std::size_t exhaust; std::size_t pod;
                       FiredObstacle kind; std::size_t obstacle;
                       auto operator<=>(FiredFlameHit const&) const = default; };

/// \brief Every hit of every flame `thrusterFiring` fires for candidate `c` on `suit` over the 9
///   poses and 26 world exhausts, per PLAN-compact-pods Design §Fired flames: clearance
///   `buildThrusterClearance(buildBody(c.body), derivedThrusters(c.layout), length)`, body
///   `buildBody(c.body)`, stows `armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout))`,
///   mounts `thrusterMounts(suit, c)`, chest base and sockets of `c.body`. Sorted, no duplicates.
///   On the rest pose no `k_body_part` hit occurs. For `suitThrusterCandidate(suit)` the firings
///   it evaluates equal `thrusterPodPoses`' (A6). Pure, deterministic.
/// \pre as `thrusterMounts`; `length > 0`.
[[nodiscard]] std::vector<FiredFlameHit> thrusterFiredFlameHits(suit::SuitType suit,
                                                                ThrusterCandidate const& c,
                                                                MilliMeterF64 length);

/// \brief The stow fit depth of `c` (mm, >= 0, ceil): 0 on a suit without both small and medium
///   carriers; otherwise the sum over (small-carrier stow solid, medium-carrier stow solid) pairs
///   of `armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout))` of the smallest upward or
///   downward translation along body `up` that makes the two oriented boxes disjoint (0 when they
///   already are; touching is disjoint). Pure. \pre `suit` valid.
[[nodiscard]] I64 stowFitDepthMm(suit::SuitType suit, ThrusterCandidate const& c);

/// \brief The search keys of PLAN-compact-pods Design §Keys, compared lexicographically.
struct ThrusterLayoutKeys { I64 excess; std::size_t mount_hits; std::size_t field_hits;
                            I64 score; auto operator<=>(ThrusterLayoutKeys const&) const = default; };

/// \brief The keys of candidate `c` on `suit` (Design §Keys), over `buildBody(c.body)` and the
///   stows at `derivedStowFloor(c.body, c.layout)`. `excess` is 0 iff:
///   - every right twin meets C1 (`thrusterOrbGapMinMm(role) <= thrusterOrbGapMm <= radius`,
///     poke 0);
///   - C5 holds (ball or yoke bound clear of every stow solid; every connector and pan sample
///     clear of every stow by its radius);
///   - C6 holds (`backpack_bottom_up <= k_pack_bottom_up_cap[suit]`, `stowFitDepthMm == 0`);
///   - the strut clause holds.
///   `mount_hits` and `field_hits` are the counts of `thrusterFiredFlameHits` by kind (mount kinds
///   vs `k_body_part`/`k_stow`); `field_hits` also adds `thrusterFieldViolations(buildBody(c.body),
///   derivedThrusters(c.layout), length).size()`. `score` is the sum of `ceil(max(0, gap))` over
///   right twins. Pure, deterministic. \pre as `thrusterFiredFlameHits`.
[[nodiscard]] ThrusterLayoutKeys thrusterLayoutKeys(suit::SuitType suit,
                                                    ThrusterCandidate const& c,
                                                    MilliMeterF64 length);

// tools/thruster_layout/layout_search.hpp  (replaces the current API)

/// \brief A searched candidate and its keys.
struct SearchResult { ThrusterCandidate candidate; ThrusterLayoutKeys keys; };

/// \brief PLAN-compact-pods Design §The search for `type`: starts s1, s2; descent; pan growth.
///   Every visited state keeps `thrusterPlacementRelationsHold(type, candidate.body, layout)`;
///   `candidate.body == packFollowingInnerMains(row body, candidate.layout)`; `keys ==
///   thrusterLayoutKeys(type, candidate, k_thruster_flame_length_mm * mm)`; `keys` are not above
///   s1's keys with an all-zero pan row; `thrusterMountRowHolds(candidate.mounts, type)`.
///   Deterministic. \pre `type` valid.
[[nodiscard]] SearchResult searchThrusterLayout(suit::SuitType type);

// render/loft_mesh.hpp: LoftRing, buildLoft, buildFacetedLoft (moved, contracts unchanged).
// render/mount_mesh.hpp: buildPanMesh(mount, bone_joint), buildTubeMesh(from, to, radius,
//   bone_joint), buildYokeMesh(mount), buildArmSocketMesh(root, joint_radius, chest_joint), with
//   the blocked plan's contracts (closed; tones; every vertex within 1e-3 mm of its solid);
//   buildPanMesh \pre pan_deg > 0.

// render/entity_effects.hpp
/// \brief One yoke draw: the pair's mesh slot `q`, origin (posed orb centre), right (`p`), up
///   (`cross(p, s)`), forward (`s`, the posed mount axis).
struct ThrusterYokeDraw { std::size_t pod; std::size_t pair; Vec3<double> origin_mm, right, up,
                          forward; };
/// \brief The yoke draws of `state` in mesh mode, one per `k_yoked` pod in pod order, from
///   `pods = thrusterPodPoses(...)`: `forward` = the mount axis carried by the pod's bone, `right`
///   = `yokePivotAxis(forward, pods.pods[i].axis, bone up, bone right)`, `up = cross(right,
///   forward)`, `origin` the posed centre. Orthonormal, finite. Pure.
/// \pre as `thrusterPodPoses`.
[[nodiscard]] std::vector<ThrusterYokeDraw> thrusterYokeDraws(/* thrusterPodPoses' args */);
```

## Acceptance criteria

Each holds for every suit (light, medium, heavy) unless stated.

- A1 Rows are the tool's output. Every pasted `.thrusters`, the two pack bottom fields and `k_thruster_mount_rows[suit]` equal `searchThrusterLayout(suit)`'s candidate, with no hand edit. `thrustersHold`, `thrusterMountRowHolds` and `backpack_bottom_up <= k_pack_bottom_up_cap[suit]` are static_asserted. Every other `BodyProportions` field equals `main`'s.
- A2 C1 on the rows: for every orb, `thrusterOrbGapMinMm(role) <= thrusterOrbGapMm(suitBody, orb) <= radius` and `thrusterCapsulePokeMm == 0`. C5: no orb ball or yoke bound and no mount sample enters a stow solid of `armLayoutStows`. C6 on the medium and heavy: every main orb's top lies at or below `stow_floor_up`, and `stowFitDepthMm == 0`. `thrusterLayoutKeys(suit, suitThrusterCandidate(suit), L).excess == 0`.
- A3 `mount_hits == 0`: no fired flame in any of the 9 poses meets a pan, connector, yoke, the chest base, a socket or the harness.
- A4 Coverage: every world exhaust fires at least `k_thruster_min_firing` orbs in each of the 9 poses (`thrusterPodPoses`), except the light root_pitch−/(0,1,0) case if it still fails (logged).
- A5 B2 (`suitThrusterFieldViolations`) and the fired-flame body and stow hits are empty, asserted on every suit where the pasted result is empty. On a suit where they are not, they are measured, logged per entry, and listed in the report (C2).
- A6 `thrusterFiredFlameHits`' firings equal `thrusterPodPoses`' firing flags and axes for the rows, in every pose and exhaust (the check sees what is drawn).
- A7 Mesh mode: the chest base is one surface (no gap lattice, as the blocked plan's A4); the pack region is `k_primary`; no cushion, front face or ridge remains; every connector start and socket bottom lies inside the integrated pack; each ankle pan or boss meets its drawn shin. ISSUES "Thruster-orbs leftovers" (e)(d) closes.
- A8 Light harness: back runs end buried in the pack; every belt row wraps to a buried column; every harness vertex lies inside the envelope or the pack.
- A9 Mesh mode draws one yoke per yoked orb with `thrusterYokeDraws`' frames. Body and capsule draws and every firing are identical across suit models. The kernel identity hash is unchanged, or re-pinned once in its own commit per E1.
- A12 The small carrier pair's root and the small stow (`swingKeyframe` `k_stow`, small carrier) rest on `stow_floor_up` exactly as their Doxygen states. On the light `stow_floor_up == L.backpack_bottom`, so the light's stows and carriers move only with its pack bottom.
- A10 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The scene scripts write 720p shots.
- A11 Art (critic, 720p): in profile and from behind, no orb reads as floating. Each shoulder and hip orb visibly hangs on a strut from the pack edge, each main sits in a pan on the pack, and each ankle orb sits in a pan on the shin. The heavy's hips sit at the waist, not behind it. On the medium and heavy the main cluster sits in the lower pack and both stowed guns lie above it; no orb pokes out of a stowed gun.

## Test contract

Never pin a pasted position, pan angle, gap value, knob, step size or vertex count. Pin rules and relations.

- `derivedStowFloor`: equals `backpack_bottom` for a layout of inner mains only; equals the highest main twin's `up + radius` when that is higher; ankle, shoulder and hip twins never raise it.
- `derivedCarrierArms`: the small pair's `root.up` equals the passed floor and its `right` equals `backpackHalfRightAt` there; the medium pair and the large arm do not depend on it.
- `k_stow` (small carrier): raising the floor by `d` translates the stow box by `(0, 0, d)`; the medium carrier's stow does not move.
- `armLayoutStowsAt`: equality with `armLayoutStows` at the table floor; small-carrier solids translate by the floor difference, the others stay identical.
- `stowFitDepthMm`: 0 on the light and on the rows; positive when a candidate's floor is raised until the small stow overlaps the medium stow; 0 again when lowered; never negative.
- `thrusterMountKind`: every role. `thrusterMountRowHolds`: the pasted rows hold; a yoked pair with a non-zero entry, a pan-only entry of 1..29 or 91+, and a non-zero entry past `pair_count` each fail.
- `buildThrusterClearance(parts, pods, length)`: equals the suit overload for `suitBody`/`suitThrusters`, bit for bit; moving one pod changes only that pod's bits.
- `thrusterFiringJetDirections`: a subset of the allowed jet directions in ascending order; a direction is present iff `flameObstaclePart` is empty for it; with no parts, every allowed direction.
- `thrusterMounts` (rows and a hand-moved candidate):
  - count and order;
  - kinds per role;
  - yoked: no pan, a strut whose end is within its radius of a point of `E_σ`, and no sample of `E_σ` beats the chosen point's smallest angle to `J_i` (brute force over the 65 samples);
  - pan-only: anchor 2 mm inside the host (within 1e-3) and boss presence per rule for `β = 0` and `β > 0`;
  - mirror symmetry; axis unit.
- `mountOutsideMm`: inside the shell, on both spheres and the rim cone (0 within 1e-9), past the rim, inside and on the capsule, far away, and `pan_deg == 0` (connector only). Mirror invariance.
- `weaponBoxOutsideMm`: centre (negative half-min-extent), on a face (0), outside a face, outside an edge and a corner (Euclidean), rotated box.
- `thrusterOrbGapMm`: a ball touching an obstacle part gives 0; one inside gives a negative value; arm parts are ignored; the pack counts.
- `thrusterOrbGapMinMm`: 0 for pan-only roles, and greater than 0 for yoked roles, equal to the knob expression.
- `thrusterCapsulePokeMm`: 0 inside, `e` for a ball poking out by `e`, ceil on fractions.
- `thrusterCheckPoses`: 9 poses; the first seven equal PLAN-thruster-layout's set in order; the last two are standing at −89 and +89.
- `thrusterFiredFlameHits`:
  - sorted and deterministic;
  - no `k_body_part` hit on pose 0;
  - with an orb moved so its flame along a fired exhaust crosses a strut, the hit appears, naming that owner and `k_connector`;
  - A6 against `thrusterPodPoses` (render_sim test).
- `thrusterLayoutKeys`: rows give `excess == 0` and `mount_hits == 0`. Moving one twin out by `r + 5` mm beyond the limit raises `excess` by at least 5. A twin pushed into a stow raises `excess`. A twin moved 1 mm closer within the bounds lowers `score` by 0 or 1.
- `thrusterLayoutKeys`, C6: a candidate whose `backpack_bottom_up` exceeds the cap by `d` has `excess >= d`.
- `searchThrusterLayout`: deterministic; relations hold; `candidate.body == packFollowingInnerMains(row body, layout)`; `keys` recount equal; rows hold; on the light, `excess == 0` and `mount_hits == 0`. The medium and heavy are covered by the row assertions (A1 reproduction may be `size = "large"`, or `manual` if over the large timeout; the coder says which).
- A2-A5 as assertions in `tests/render_sim/thruster_orbs_step_world_test.cc` (replacing `coveragePoses`), with messages naming suit, pose, exhaust, role, side and obstacle.
- Meshes, harness, chest base and sockets: as the blocked plan's test contract (closed, tones by dominance, burial, gap lattice). `buildPanMesh` is not called with `pan_deg == 0`.
- `thrusterYokeDraws`: orthonormal frames, forward equals the posed mount axis, right equals `yokePivotAxis` of the drawn orb axis; exactly one per `k_yoked` pod (two on the light and medium, four on the heavy).
- Smoke (`tests/render_sim`, through `stepWorld`): one agent per suit jets in each of the 26 directions with view pitch 0, −89 and +89, then lands. Every frame's yoke draws are finite and orthonormal, and no firing pod's flame (from `thrusterPodPoses`) comes within `f_j + m` of a posed mount solid.
- Must not be tested: pasted numbers, gaps as values, knobs, run time, the start order beyond determinism.

## Playtest steps

Settings: `./play --host`, `testbed`, 1280×720, third person (Z), side view (X); Light, Medium, Heavy in turn. First `suit_model = body`, then `mesh`.

1. Body mode, standing, orbit.
   - Correct: every orb hugs the body or pack (at most about a fist away). The heavy's hips sit at the waist, and the light's shoulders sit inside its silhouette.
   - Wrong: an orb standing off the back.
   - Over-corrected: orbs sunk into the body, or dishes facing into the back at rest.
2. Body mode, jet in all 8 horizontal directions with E (up) and Space (down), then hover looking straight down and straight up.
   - Correct: at least two flames in every direction, none through the suit or another orb, also while bent over.
   - Wrong: a direction with one or no flame (except light, pitched back, flying forward).
3. Mesh mode, standing, orbit behind.
   - Correct: the pack is one piece with the back in team colour, with no gap and dark cups under the arm roots. Mains sit in pans, ankle orbs in pans on the shins, and shoulder and hip orbs on a strut from the pack edge, held by a dark Y-fork. The light wears the H.
   - Wrong: floating pans or struts, a strut through a shoulder, harness ends in the air.
4. Mesh mode, jet in every direction, look up and down.
   - Correct: the forks turn with their orbs; no flame ever passes through a pan, strut, fork, socket or the pack; the same orbs fire as in body mode.
   - Accepted: a dark orb's dish facing its strut.
5. Stow and draw the arm gun (heavy: both arms).
   - Known: brief contact with struts or pans is possible until segment 4.

## Sequencing

Every step leaves the tree green (`tools/run_tests.sh`).

1. **Loft extraction.** `render:loft_mesh` with `LoftRing`, `buildLoft` and `buildFacetedLoft` moved. `suit_mesh.hpp` includes it, and the BUILD deps and dependency rules are updated. No behaviour change.
2a. **Stow floor (C6).** `k_pack_bottom_up_cap`, `derivedStowFloor`, `SuitGeometry::stow_floor_up`, the `derivedCarrierArms` parameter, the small `k_stow` anchor and `armLayoutStowsAt`. With today's rows the floor rises on the medium and heavy (their mains reach above the pack bottom), so the small stow and the small carrier root move up in this commit. Arm-layout tests that fail only because of that are demoted under §Demotion (a). If `kernel_identity_test` fails, re-pin it in its own commit (E1). Tests.
2. **Mount data.** Cherry-pick `9895ca3` and adapt it: kinds, knobs, `thrusterMountRowHolds` per this plan, and an all-zero provisional row on every suit (no pans). Tests.
3. **Clearance overload and mount model.** Add `buildThrusterClearance(parts, pods, length)`. Cherry-pick `a741e7d` into `animation:thruster_mount` and adapt it: candidate `pods`, `thrusterFiringJetDirections`, the yoked anchor rule, no yoked pan, the `β == 0` boss. Delete `mountFiringDirections`, `thrusterMountStaticViolations` and `thrusterYokeViolations`. Tests.
4. **Layout check.** `animation:thruster_layout_check` (all of Design §Compactness, §Fired flames, §Keys). Tests on hand-made candidates, plus the measured keys of the current rows logged, not asserted.
5. **Search tool.** Rewrite `tools/thruster_layout` (Design §The search) and its library test (light). Run `bazel run //tools/thruster_layout:search -- --suit light|medium|heavy --verbose`, and keep the output for the report.
6. **Rows and assertions.** Paste the rows (orbs, the two pack bottom fields) and `k_thruster_mount_rows`. Rewrite the row documentation. Add A2-A6 and A12 to the tests and demote per §Demotion. If `kernel_identity_test` fails, re-pin it in its own commit (E1). Run the three `thruster_orbs_*` scripts at 720p into `/tmp/unbound_sv/compact-pods/layout/` for the art critic.
7. **Meshes.** `render:mount_mesh`. `buildSuitMeshes`: chest base, pack slot, shin bases; cushion, front face and ridge deleted. Tests.
8. **Harness.** Back runs and belt wrap. A8 tests.
9. **Yokes drawn.** `yoke_mesh` upload, `thrusterYokeDraws`, `addThrusters` mesh branch. Smoke.
10. **Scene scripts and art round.** Knobs only; every knob move re-runs step 5 and re-pastes.

Steps 1 and 2 can run in parallel with any plan that does not touch `render/suit_mesh*` or `unbound/modelling/suit/`. The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/thruster_*`, `animation/arm_layout*`, `render/suit_mesh*`, `render/entity_effects*` or `tools/thruster_layout/`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
1. After the search some suit has `excess > 0`: no compact layout keeps the relations, the stows (keep-out and fit), the pack cap and the struts. Report the remaining terms per twin, plus the stow fit depth and the vertical room (stow floor, medium stow bottom), with pictures from step 6's scripts. The developer expects segment 4's higher arm base to free room on top, so this is the developer's call.
2. After the search some suit has `mount_hits > 0`. Report pose, exhaust, pod and mount, with `mounts_b_firing.sh` and `mounts_d_bend.sh` pictures.
3. A4 fails beyond the logged light case. Report suit, pose, exhaust and firing count, with pictures. Do not change the fire rule.
4. `kernel_identity_test` changes in a way the pack bottom and the small carrier root do not explain (a sim path reads a field this plan did not expect). Report the path.

## Out of scope / follow-ups

- Segment 4: the arm base higher, the shortest arm, re-searched against these orbs and mounts (§Demotion (a) goes back to asserted there).
- PLAN-armor-refit: medium and heavy scale mail and chevrons, the dorsal ridge decision, plates on the new torso and pack.
- If C2 leaves strict violations: a per-role exception list in `thrusterFieldViolations`, or mounts as obstacles of the clearance table. Neither is designed here.
- Walking and skiing leg poses in the fired-flame check (ankle orbs on striding shins; ISSUES "Thruster-layout leftovers" (b)).
- A fillet between mounts and the pack; mid-detail mounts.

## Open questions

None. Answered 2026-10-06: E1 replaced by C6 (the pack moves, never up; stows ride on the main cluster); E6 approved.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: C1 bounds (developer), orb and capsule radii (rows, suits.hpp), knobs (WIP, engineering), pose set (PLAN-thruster-layout, PLAN-look-pitch), steps and samples (engineering).
- [x] No new dependency edge violates MAP.md (animation → modelling, physics types; render → animation; tools → all); the mount_mesh cycle is removed (E5).
- [x] Simulation invariants hold: no `stepWorld` input is expected to change (arm root and throw origin read the pack top and rear only); a re-pin path in its own commit exists (E1); firing is presentation.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
