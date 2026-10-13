# PLAN-carrier-pairs: the auxiliary arms re-derived (side-edge roots, segment count and length, thin flat links with eccentric folds) by a search, clip-free at rest, folded and at the two hand-over keys; one mirrored return key; no runtime collision check

Status: in progress (branch `worktree-agent-aa7f764babcaedc5e`, worktree `.claude/worktrees/agent-aa7f764babcaedc5e`: steps 1-5 done with A3 measured, D-5b-3 in, reach-first search; geometry round per D-5b-4.)
High pair: yes (a search whose output is pasted into the suit table; a rule rewrite in `carrierArmPoses` that removes its runtime clearance test; the switch-key set shrinks in three animation headers)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5: Animate the weapon handover". This is plan 5b of three (5a PLAN-held-arm-reach, 5b this, 5c the handover motion).
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",arm array,""in pairs of two, orthogonal to spine. from bottom to top growing in size. the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it and pull the trigger.""" (pairs, the small pair below the medium pair, the medium links larger).
- Same file, row ",side arm,""is attached to right arm with some mechanic that can snap it into the right hand at any time""" (side arms ride the forearm; no pair carries a side-arm slot's gun).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted:
- "Here is the step were actually the auxilliary arms are re-added. Their position, number of segments etc. shall be derived as good solution from the constraints there are (positions, place left)."
- "They may be rather thin (e.g., 10x2x1 cm links) and have excentering joints (so two can be stowed right ontop each other without adding an angle. But these are just ideas. Anything that can hand them over (right arm always handing them down) and catching them/taking them fromt the left arm) is fine."
- Whole-procedure hint: "Any constraints on parts that will be reworked can be ignored in the former steps." Steps 1 to 4 and 5a are frozen. This plan moves only the pairs, the two hand-over keys (presentation values) and the switch-key set.

## Developer decisions

- Inherited for step 5: D-5-1 (three plans), D-5-2 (150 ms, relative speed rule in 5c), D-5-3 ("NO runtime overhead for collision checking, ever"; the joint-limit table is a test-time promise with the anatomy greenlight), D-5-4 (choreography kept: the pair hands the incoming gun down at the right hip and the right hand takes it; the left hand takes the outgoing gun and the pair takes it back on the left). All are recorded in PLAN-held-arm-reach.
- D-5b-1 (2026-10-05) The pair roots stay on the pack's side edges. The search picks each pair's height and depth along the edge, its segment count and its length.
- D-5b-2 (2026-10-05) The return path mirrors the hand-over. There is one return key `k_hand_back`, the mirror image of `k_hand_over` (muzzle down, grip back, left of the left hip). `k_front_turned` and `k_hip_up` are removed.
- D-5b-3 (2026-10-12) The holding arm at a key stays inside the joint-limit table. Today's elbow hint (`Q.right − Q.up`, mirrored on the left) flares the upper arm 40-47° out with a roll near −115° at both keys, which is outside the table and outside anatomy, so Stage K could not reach zero key violations below a lead of 160 mm. This plan changes the holding arm's elbow hint at the keys and in the switch frames that blend through them, so that the arm is greenlit there. Held poses, hand mounts, steady intervals and grip tops stay frozen. Stage K still starts at `{50, 0}` with the §1 ranges. If the pair stages then leave violations, stop condition (2) applies as written.
- D-5b-4 (2026-10-13) Clearance and reach on the medium and heavy are bought with geometry, in this order: move the handover keys to a point that both the pairs and the human hands reach cleanly; else vary the pair roots slightly, still on the back of the suit; the stow positions are virtual (no suit mesh around them yet) and may move or narrow in either step. If none gives a quick win, the clipping is accepted as a written deviation until the link meshes.

## Planner decisions for this plan

- P1 **Flat links with eccentric folds.** Each pair member's links are flat bars.
  - Cross-section: small pair 20 × 10 mm (the draft's "2x1 cm"); medium pair 26 × 12 mm (30 % larger, the concept's "growing in size", engineering).
  - Folded, consecutive links lie parallel, each offset outward by one link thickness: the draft's "stowed right on top of each other without adding an angle".
  - For clearance every link counts as a capsule of radius half its width (a superset of the bar). `segment_radius` = width / 2.
- P2 **No runtime collision check (D-5-3).** Today `carrierArmPoses` tries up to 24 stand-off directions per frame and samples each against the chest, abdomen, pack and stows. That rule is removed.
  - Each pair carries two searched stand-off indices: one for holding a stowed gun at rest, one for holding a gun at its key.
  - The runtime solves the chain with the stored stand-off only.
  - The clearance is proven by the model and the tests.
- P3 **Holder rule.** At a key, the member on the key's side holds the gun: the right member at `k_hand_over`, the left member at `k_hand_back`. It holds the end of the gun that lies on its own side at the stow: for the small stow (pointing left) that is the aft end on the right and the muzzle end on the left; for the medium stow (pointing right) the reverse. At rest both members hold their ends; otherwise a member is folded.
- P4 **One promise model, one search, as step 3.** `animation:carrier_layout` evaluates a candidate without reading the pair or key fields of the table, and a consistency test ties it to `carrierArmPoses`. `tools/arm_layout --pairs` searches. Every searched value is pasted; a hand edit is logged with its reason.
- P5 **Reach rule kept.** A target is reached when it lies within 9/10 of the free chain's length from the waypoint (today's `k_suit_geometries` rule, "within 9/10 of four segments"), generalised to `n − 1` free segments.
- P6 **States the promises quantify over.** Every state is checked at zero body motion except the torso pitch, which takes the ends and the centre of `k_torso_pitch_range`. The pairs ride the chest, while the keys ride the pelvis, so the torso pitch is the motion that changes the reach. The other driven motions move chest and pelvis together for these checks; they are 5c's.
- P7 **Interim switch path.** The key set changes here, so the switch blends change with it, kept minimal: the equip is unchanged (`S → H → G` at halves); the unequip becomes `G' → K → S` at halves, with `K` = `k_hand_back`, or `k_hand_over` when `returnsBesideOwnFlank`. Its motion promises (no clip mid-switch, the R5 evenness) are 5c's.

## Goal

The auxiliary arms come back in their final mid-detail form. They are thin flat arms on the pack's sides: the small pair low, the medium pair high. They hold every stowed gun by its ends, fold flat as a stack when the gun is in the hands, and reach down to the right hip to hand a gun over and to the left hip to take one back. Nothing they do passes through the body, the pack, an orb, the utility arm or its guns, another stow, the other pair or a hand. The proof runs in tests only, so the game pays nothing per frame. 5c then animates the switch between these proven poses.

## Scope

- In:
  - Data: `CarrierPairLayout` per pair in the suit inputs (root height and depth, segment count, segment length, two stand-off indices); link width and thickness per pair; `HandoverKey { lead, rise }` per suit replacing `k_handover_lead`.
  - `derivedCarrierArms` from those.
  - `SwingKey { k_stow, k_hand_over, k_hand_back }` with `k_hand_back` the mirror of `k_hand_over`; `derivedSwing` and `SuitGeometry::swing` removed; the interim unequip path (P7) in `unequipSwingPose`, `weaponBoxPoses`, `humanArmPoses` and `carrierArmPoses`.
  - `carrierArmPoses` pair rules: waypoint, stored stand-offs, stacked fold, holder rule; the runtime clearance test removed.
  - The render of pair links as flat boxes (`addCarrierArms`), in every 3D suit model.
  - The layout model `animation:carrier_layout` with violation kinds, the consistency test and the assertions.
  - The search stage `--pairs` in `tools/arm_layout`, the searched rows.
  - Two scene scripts at 720p.
- Out (do not add):
  - Motion between the keys and the switch timing (5c).
  - The large arm and the utility arm (step 3). They are obstacles here, unchanged.
  - Reload help by the pairs (the concept's "reload with help of the smaller arms"): not in the draft's step 5; follow-up.
  - High-detail meshes of the links (boxes are drawn in every mode); a mesh is a follow-up.
  - The 2D view (it draws no carrier arms).
  - Stow positions, stow overlap rules, the ball-launcher exemption, the side-arm and melee forearm rests.
  - Any sim value: the plan is presentation only, and the kernel hash does not change.

## Current state (after steps 1 to 4 and PLAN-held-arm-reach)

- `unbound/modelling/suit/suit_geometry.hpp`:
  - `CarrierArmGeometry { root, segment_count, segment_length, segment_radius }`, `CarrierArms { small_pair, medium_pair, large_arm }`, `k_carrier_pair_segment_count` 5, `k_stow_gap`, `k_medium_stow_drop`;
  - `derivedCarrierArms(p, capacity, lengths, arm_root, l)`: pair roots `(backpackHalfRightAt(p, u), L.backpack_forward, u)` with `u` = `backpack_bottom` (small) or `backpack_top` (medium); radii `upper_arm_radius.start / 4` and `* 3/10`; the large arm as PLAN-utility-arm-layout made it;
  - `SuitGeometryInputs::carrier_segment_lengths` (light 100; medium 110, 180; heavy 130, 210) with the "9/10 of four segments" rule in the `k_suit_geometries` Doxygen (minimality measured, not promised);
  - `derivedHandover(p)` with `k_handover_lead` 50 mm; `derivedSwing` (read only by `k_hip_up`).
- `src/unbound/animation/handover_pose.hpp`: `SwingKey { k_stow, k_hand_over, k_front_turned, k_hand_back, k_hip_up }`, `detail::swingKeyframeFor`, `currentSlotNeedsHand`, `returnsBesideOwnFlank`, `unequipSwingPose` (quarters `G' → M → B → V → S`, or `G' → H → S` beside its own flank, or the side-arm compressed rule).
- `src/unbound/animation/carrier_arm_pose.hpp/.cpp`: `CarrierArmPose { carrier, side, joint[6], segment_count, segment_radius, holding }`, `carrierArmPoses` with the waypoint `joint[1]`, the folded zigzag, the target rules per window, `solveChain` with 24 stand-off candidates and the per-frame clearance choice (P2 removes it), and the clearance statements of 2026-09-29.
- `src/unbound/animation/gripper_pose.hpp`: `carrierGripperPoses` (the effector's claws, sized from the arm).
- `src/unbound/animation/weapon_motion.hpp`: `weaponBoxPoses`, whose Doxygen names `M`, `B`, `V`.
- `src/unbound/animation/human_arm_pose.hpp`: the outgoing-gun rules (right hand passes to the left at `k_outgoing_hand_pass`; the left hand holds it until `t = 1/2` beside the left flank).
- `src/unbound/render/entity_effects.cpp` `addCarrierArms`: a sphere per joint and a cylinder per segment, then the gripper.
- `src/unbound/animation/arm_layout.hpp`: the model frame, solids (`B`, orbs, stows), sampling, `armGunSet`, `armLayoutHang`, `ArmViolation`.
- `src/unbound/animation/held_arm_model.hpp` (5a): `settledHoldArms`, the predicates `k_reach`, `k_limits` (with the greenlight), `k_limb`, `k_arm_gun`.
- Tests reading the removed keys: `motion_relations_test.cc` (~286-320), `weapon_motion_test.cc` (~2139, ~2192, ~2611), and the carrier tests in `carrier_arm_pose_test.cc` and `carrier_rest_clearance_test.cc`.
- ISSUES "Mannequin-skeleton leftovers" (f)(b) "carrier pair minimality" (closed here by the search's documented objective, which replaces the minimality rule).

## Design

### 1. Data (modelling, `suit_geometry.hpp`)

```
struct CarrierPairLayout { MilliMeterI32 root_up; MilliMeterI32 root_forward; U8 segment_count;
                           MilliMeterI32 segment_length; U8 rest_standoff; U8 key_standoff; };
struct HandoverKey { MilliMeterI32 lead; MilliMeterI32 rise; };
struct CarrierArmGeometry { FrameOffsetMm root; U8 segment_count; MilliMeterI32 segment_length;
                            MilliMeterI32 segment_radius; MilliMeterI32 link_thickness;
                            U8 rest_standoff; U8 key_standoff; };
```

- `SuitGeometryInputs`: `carrier_segment_lengths` is replaced by `small_pair` and `medium_pair` (`CarrierPairLayout`; a pair whose capacity is 0 has all fields 0) and `handover` (`HandoverKey`).
- `k_small_pair_link = {20, 10}` and `k_medium_pair_link = {26, 12}` mm (width, thickness), P1.
- `k_carrier_pair_segment_count` is removed. `k_carrier_pair_max_segments = 5` is the array bound (`CarrierArmPose::joint` keeps 6 entries).
- `derivedCarrierArms(p, capacity, small, medium, arm_root, l)`: a pair's root is `(backpackHalfRightAt(p, root_up), root_forward, root_up)`, its `segment_radius` is link width / 2, and its `link_thickness`, segment count, length and stand-offs come from its layout. The large arm is unchanged.
- `derivedHandover(p, key)` = `(hip_half_width + hip_joint_radius + inflation + k_stow_gap, key.lead, hip_up + key.rise)`. `k_handover_lead` is removed. The starting row is `{50, 0}`, today's key.
- `derivedSwing` and `SuitGeometry::swing` are removed.
- Static_asserted relations per row with a pair:
  - `root_up` in `[backpack_bottom, backpack_top]`, `root_forward` in `[backpack_rear, backpack_forward]`, both multiples of 10;
  - `segment_count` in [3, 5]; `segment_length` a multiple of 10 in [60, 300];
  - stand-offs in [0, 23];
  - with both pairs: `medium.root_up > small.root_up` and `medium.segment_length >= small.segment_length` (concept: "from bottom to top growing in size");
  - `handover.lead` in [0, 200] and `rise` in [−100, 200], multiples of 10.
- The `k_suit_geometries` Doxygen loses the pair-length rule paragraph; it states that the pair layouts and the key are `tools/arm_layout --pairs` output (PLAN-carrier-pairs).

### 2. Keys and switch path (animation, `handover_pose.hpp`, `weapon_motion.hpp`, `human_arm_pose.hpp`)

- `SwingKey { k_stow, k_hand_over, k_hand_back }`.
- `k_hand_back` is `k_hand_over`'s box mirrored across the mirror plane (every `R` component of every axis and of the centre negated, then `right` negated so the box stays right-handed), on the pelvis bone.
- `unequipSwingPose(state, aim, slot, t)`:
  - `K` = `k_hand_over` when `returnsBesideOwnFlank(state, slot)`, else `k_hand_back`;
  - `blend(G', K, 2t)` for `t <= 1/2`, `blend(K, S, 2t − 1)` after;
  - side-arm compressed rule as before, on `k_hand_over`: `blend(G', H, t/a)`, then `blend(H, S, (t − a)/(1 − a))`.
- `returnsBesideOwnFlank` and `currentSlotNeedsHand` are unchanged (PLAN-utility-arm-layout).
- `humanArmPoses`' outgoing rules name the gun's key `K`. The left hand holds it at `g(t, left)` until `t = 1/2`, after the right hand's pass at `k_outgoing_hand_pass`; beside its own flank the right hand holds it to `t = 1/2`. The structure is otherwise unchanged.
- `weaponBoxPoses`' Doxygen drops `M`, `B`, `V`, and names `K`.

### 3. Pair poses (animation, `carrier_arm_pose.hpp/.cpp`)

For a member with side sign `c` (+1 right, −1 left), root `R`, `n` segments of length `L`, radius `r`, thickness `τ`, chest bone `Q`:
- Eccentric pins (P1; amended 2026-10-05, see "Amendment" below):
  - A member is computed as a polyline `P_0 = R`, `P_1 = W` (the waypoint), `P_2 … P_n`, plus a chain-plane normal `ĉ` (unit).
  - Link `k` (`k = 0 … n−1`) runs from `P_k + k·τ·ĉ` to `P_{k+1} + k·τ·ĉ`: exactly `L` long, every link translated one thickness further along `ĉ` than the one before.
  - Pin `k` (`k = 1 … n−1`) joins link `k−1`'s end to link `k`'s start: a stub of length `τ` along `ĉ`.
  - The effector is the end of the last link, `P_n + (n−1)·τ·ĉ`.
  - Static_asserted: `τ <= width/2` for both sections, so every pin lies inside the end cap of the clearance capsule of the link it leaves.
- Waypoint: `W = R + Q.right·(c·r) − Q.forward·sqrt(L² − r²)`, unchanged.
- Folded (stacked):
  - With `d = +Q.up` when `root_up` is below the pack's mid height `(backpack_bottom + backpack_top)/2`, else `−Q.up`: `P_{k+1} = P_k + d·σ_k·L` for `k = 1 … n−1`, `σ = +1, −1, +1, …`, and `ĉ = c·Q.right`.
  - So consecutive free links are exactly antiparallel, each lying flat on the previous one, one thickness outward. This is the draft's "stowed right on top each other without adding an angle".
- Target `T`:
  - At rest, both members on their stow ends: the end on the member's side.
  - Equip with the slot current: the right member on its P3 end of the gun's box while `t <= 1/2`; both folded after.
  - Unequip: the member on `K`'s side (P3) on its end from `t >= 1/2`; the other folded; both folded before.
  - Side-arm draw: the holder (the right member, `K = k_hand_over`) from `t_out = 0`, as today.
  - The "empty or outside its window → folded" rule is unchanged.
- Holding chain:
  - The stand-off `n_k` is today's candidate `k` (same `n_0`, `b`, `φ = s_k · 15°` order), with `k = rest_standoff` at rest and `key_standoff` otherwise. No candidate is tested at runtime.
  - `ĉ` = `unit(cross(u, n_k))` with `u = unit(T − W)`, its sign chosen so `dot(ĉ, c·Q.right) >= 0`; when the cross product is shorter than 1e-6, `c·Q.right` made orthogonal to `u` and normalised.
  - The pins displace the effector by `(n−1)·τ·ĉ`, so the polyline is solved to the shifted target `T' = T − (n−1)·τ·ĉ`: `P_{1..n} = solveChain(W, T', {L × (n−1)}, hint)`. All pins are parallel to `ĉ`, so the effector lands on `T` exactly whenever `P_n` lands on `T'`.
  - The hint is today's zigzag hint, generalised to `n − 1` segments (inner joints alternately on the stand-off line and on the chord, each hint segment exactly `L`), toward `T'`.
  - Beyond reach (`|T' − W| > (n−1)L`) the member is folded, except the side-arm draw's holder (today's rule).
- `CarrierArmPose` for a pair member:
  - `joint[k]` is link `k`'s start for `k < n`, and `joint[n]` the effector;
  - new `std::array<Vec3<Length>, 5> link_end` holds each link's end (so `|link_end[k] − joint[k]| = L` and the pin `k` runs from `link_end[k−1]` to `joint[k]`);
  - new `link_normal[k]` = `ĉ` made orthogonal to link `k` and normalised: the hinge axis, normal to the link's flat faces;
  - plus `link_thickness`.
  - The large arm keeps `joint` as before (`link_end` and `link_normal` zero).

Amendment (planner, 2026-10-05, while planning the link mesh): the first version stepped each folded link outward through a shared joint point. That tilts every link by `asin(τ/L)` (about 6° at 10/100 mm) and contradicts this plan's own "parallel" criterion. The eccentric pins above are what the draft describes, and they make the fold exactly flat.
- The pair parts of the Doxygen are rewritten to these rules. The 2026-09-29 clearance paragraph is replaced by "proven by `carrierPairViolations` (PLAN-carrier-pairs A3)". The large-arm part is untouched.

### 4. Render (`render/entity_effects.cpp` `addCarrierArms`)

- A pair member's link `i` is an oriented box from `joint[i]` to `link_end[i]` (the last one to the gripper hub, as today): length along the link, width `2·segment_radius` along `cross(link_normal, axis)`, thickness `link_thickness` along `link_normal`.
- Each pin is a cylinder of radius `segment_radius / 2` from `link_end[i−1]` to `joint[i]` (the eccentric pin), and the root a sphere of radius `segment_radius / 2`.
- The large arm draws as today. Colours as today.

### 5. Promise model (animation, new `src/unbound/animation/carrier_layout.hpp/.cpp`, target `:carrier_layout`)

- Model frame and solids as `arm_layout` (body `B` drawn layer without the human arm kinds, orbs, stows), plus these obstacles:
  - the utility arm at idle (three segments) with every hanging gun of `armGunSet(suit, +1)`;
  - on the heavy, the large arm at rest with every hanging gun of `armGunSet(suit, −1)`;
  - the human arms (core layer) at the state's pose;
  - the other pair in the same state.
- `CarrierLayout { CarrierPairLayout small, medium; HandoverKey key; }`; `suitCarrierLayout(suit)` returns the table's.
- Reach sets: the small pair every `k_side_arm` and `k_small` weapon, the medium pair every `k_side_arm`, `k_small` and `k_medium` weapon; `k_ball_launcher` is exempt (its stow overlap is accepted).
- States (P6), at torso pitch `θ ∈ {k_torso_pitch_range.min, 0, k_torso_pitch_range.max}`, model frame, human arms ready unless named:
  - `rest`: for every gun of the reach set, both members on its stow ends; the other pair at rest with each gun of its set (heavy and medium only), or folded.
  - `folded`: both members folded; the other pair folded.
  - `key`: for every gun of the set and each key `K ∈ {k_hand_over, k_hand_back}`, the holder on its end of the gun at `K`, the other member folded. The holding human hand (right at `k_hand_over`, left at `k_hand_back`) is `k_grip` on `grip(K, w, side)` through `solvedArmPose`; the other arm is ready.
- Violations `CarrierViolationKind`, one per `(pair, gun, key, θ, member, kind)` with the first obstacle:
  - `k_unreached`: the pin-shifted target `T'` lies farther than `9/10 · (n−1) · L` from the waypoint `W` (P5). Link samples run along each link from `joint[k]` to `link_end[k]`; the pins lie inside the links' end caps (Design §3) and need no samples.
  - `k_link_body`: a link sample (41 per link, ends included) within `segment_radius` of a part of `B` other than `k_backpack`.
  - `k_link_pack`: a link sample within `segment_radius` inside the pack, ignoring samples within `2·segment_radius` of the root.
  - `k_link_orb`: a link sample within `segment_radius + r` of an orb centre.
  - `k_link_stow`: a link sample within `segment_radius` of another slot's stow solid; the own gun counts too, except samples within `2·segment_radius` of the effector.
  - `k_link_arm`: a link sample within `segment_radius + segment_radius_arm` of a robot-arm segment (utility, large), or within `segment_radius` of a hanging arm gun.
  - `k_link_pair`: a link sample within `r_a + r_b` of a sample of the other member or the other pair.
  - `k_link_human`: a link sample within `segment_radius` of a core human-arm part (`bodyPartOutsideMm`), the holding hand at a key excepted within `2·segment_radius` of the effector.
  - `k_hand_reach`, `k_hand_limits`, `k_hand_limb`, `k_hand_gun`: 5a's `k_reach`, `k_limits` (with the greenlight), `k_limb` and `k_arm_gun` for the holding human arm at a key (the same predicates, called through `held_arm_model`'s case evaluator on a key-hold case).
  - `k_key_gun_body`: at a key, a gun sample inside a drawn-layer part other than the human arm kinds (PLAN-utility-arm-layout A10's rule, now for both keys and all three torso pitches).
- `carrierPairViolations(table, layout, suit)` → sorted vector. It takes the joint-limit table for the hand kinds.
- `keyViolations(table, key, suit)` → the `k_hand_*` and `k_key_gun_body` subset, which depends only on the key; the search's first stage uses it.
- Consistency: for the table's layout, the model's rest, folded and key poses equal `carrierArmPoses` (zero motion but the torso pitch, state at rest, settled, and `t = 1/2` of the equip and the unequip) within 1e-6 mm.

### 6. Search (tools/arm_layout, `--pairs`)

- Stage K (keys): greedy descent on `(lead, rise)`. Moves ±10, ±20, ±40, minus first. Admissible as the §1 ranges. The objective is (`keyViolations` count, `|lead − 50| + |rise|`). Start `{50, 0}`. Ties go to the earliest move; apply only if strictly better.
- Stage S (the small pair), with the key fixed:
  - For `n` in 3, 4, 5 and `L` from `max(60, round10_up(backpack_half_forward + 2·r))` to 300 in steps of 10:
    - Descend the root `(root_up, root_forward)` with moves ±10, ±20, ±40, ±80 (minus first, `up` before `forward`), start today's root.
    - At each visited root, for each state family (rest, key), the stand-off is the first index in candidate order with the fewest violations in that family.
    - The objective is (violations, `score`) with `score = (n − 1)·L + 2·|root − start|₁`.
    - For each `n`, stop increasing `L` at the first `L` reaching 0 violations.
  - Keep the best by (violations, score, n, L).
- Stage M (the medium pair): as S, with the small pair fixed as an obstacle and the §1 order relations as admissibility.
- Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --pairs [--verbose]`. It prints `.small_pair`, `.medium_pair` and `.handover` ready to paste, the counts and scores, and with `--verbose` every remaining violation as `pair weapon key theta member kind obstacle`.
- `CarrierSearchResult { CarrierLayout layout; std::size_t key_violations, pair_violations; I64 score; }`. Deterministic.

### 7. Scene shots (art critic; `--size 1280x720` only)

Output `generated/sv/carrier-pairs/<script>/<suit>/`. Scripts pass `--suit-model body`, and once more `--suit-model mesh` for `pairs_a`. Loadouts are every suit's fullest hand-held loadout that `capacityHolds` accepts (the coder writes the names into the script, the largest small and medium guns).

| Script | What | Settings |
|---|---|---|
| `pairs_a_rest_fold.sh` | Pairs holding the stows; then with slot 1 drawn (its pair folded) | `--at 100` with no switch (rest), and `--do "switch:1@0" --at 300` (folded); cameras `back` and `side` |
| `pairs_b_keys.sh` | The hand-over at the right hip and the return at the left hip | `--do "switch:1@0" --at 75` (equip at `t = 1/2` of 150 ms) and `--do "switch:1@0,switch:2@300" --at 375` (slot 1 returning at `t = 1/2`); cameras `front`, `side`, `back` |

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp
/// \brief One carrier pair's searched layout (PLAN-carrier-pairs Design §1): the right member's
///   root on the pack's side edge at height `root_up` and depth `root_forward` (body frame; the
///   root's `right` is `backpackHalfRightAt(p, root_up)`), `segment_count` links of
///   `segment_length` (the first the waypoint), and the stand-off candidate indices (0..23, the
///   order of `carrierArmPoses`) for holding a stowed gun (`rest_standoff`) and a gun at its key
///   (`key_standoff`). All zero for an absent pair.
struct CarrierPairLayout { MilliMeterI32 root_up; MilliMeterI32 root_forward; U8 segment_count;
    MilliMeterI32 segment_length; U8 rest_standoff; U8 key_standoff;
    constexpr bool operator==(CarrierPairLayout const&) const = default; };

/// \brief Where the hand-over key holds the grip relative to the hip joints' plane and height:
///   `lead` ahead, `rise` above (body frame). Searched (PLAN-carrier-pairs).
struct HandoverKey { MilliMeterI32 lead; MilliMeterI32 rise;
    constexpr bool operator==(HandoverKey const&) const = default; };

/// \brief A pair link's flat cross-section (width, thickness): small 20 x 10 mm (draft "2x1
///   cm"), medium 26 x 12 mm (concept "growing in size"; engineering +30 %).
struct LinkSection { MilliMeterI32 width; MilliMeterI32 thickness; };
inline constexpr LinkSection k_small_pair_link{20 * mm, 10 * mm};
inline constexpr LinkSection k_medium_pair_link{26 * mm, 12 * mm};

/// \brief (changed) A carrier arm: ... `segment_radius` half the link width for a pair (the
///   clearance capsule), `link_thickness` the flat bar's thickness (0 for the large arm),
///   `rest_standoff`/`key_standoff` from the pair's layout (0 for the large arm).
struct CarrierArmGeometry { FrameOffsetMm root; U8 segment_count; MilliMeterI32 segment_length;
    MilliMeterI32 segment_radius; MilliMeterI32 link_thickness; U8 rest_standoff; U8 key_standoff;
    constexpr bool operator==(CarrierArmGeometry const&) const = default; };

/// \brief (changed) The hand-over anchor: `(hip_half_width + hip_joint_radius + inflation +
///   k_stow_gap, key.lead, hip_up + key.rise)`. Pure.
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p, HandoverKey key);

/// \brief (changed) The carrier arms: each present pair from its layout (root `(
///   backpackHalfRightAt(p, root_up), root_forward, root_up)`, its link section), the large arm as
///   PLAN-utility-arm-layout; an absent pair has `segment_count` 0 and every length 0. Pure.
/// \pre each present pair's layout satisfies the Design §1 relations; `l > 0`.
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(BodyProportions const& p,
    suit::WeaponCapacity const& capacity, CarrierPairLayout small, CarrierPairLayout medium,
    FrameOffsetMm arm_root, MilliMeterI32 l);

// src/unbound/animation/handover_pose.hpp
/// \brief (changed) The named boxes of a pair-carried gun's switch path: `k_stow`,
///   `k_hand_over` (muzzle down beside the right hip, the right hand takes it), `k_hand_back`
///   (`k_hand_over` mirrored across the mirror plane: muzzle down beside the left hip, the left
///   hand brings it there and the pair's left member takes it).
enum class SwingKey : std::uint8_t { k_stow, k_hand_over, k_hand_back };

/// \brief (changed) The just-left pair-carried slot's box at stow progress `t`: `K =
///   k_hand_over` when `returnsBesideOwnFlank(state, slot)`, else `k_hand_back`; `blend(G', K,
///   2t)` for `t <= 1/2`, `blend(K, S, 2t - 1)` after; the side-arm compressed rule on
///   `k_hand_over` as before. \pre as before.
[[nodiscard]] WeaponBoxPose unequipSwingPose(PlayerState const& state, WeaponAim const& aim,
    InventorySlot slot, double t, BodyMotion const& motion = {});

// src/unbound/animation/carrier_arm_pose.hpp
/// \brief (changed) ... For a pair member (eccentric pins, PLAN-carrier-pairs Design §3):
///   `joint[k]` is link `k`'s start for `k < segment_count` and `joint[segment_count]` the
///   effector; `link_end[k]` link `k`'s end (`|link_end[k] - joint[k]| == segment_length`); pin
///   `k` (`k >= 1`) runs from `link_end[k-1]` to `joint[k]`, `link_thickness` long along
///   `link_normal[k]`; `link_normal[k]` the unit hinge axis, normal to link `k`'s flat faces. For
///   the large arm `joint` is as before and `link_end`, `link_normal`, `link_thickness` are zero.
struct CarrierArmPose { /* as before */ std::array<Vec3<Length>, 5> link_end{};
                        std::array<Vec3<double>, 5> link_normal{}; Length link_thickness{}; };
/// \brief (changed) Pair members as PLAN-carrier-pairs Design §3: waypoint, stacked fold,
///   targets by the holder rule, `solveChain` with the stored stand-off (`rest_standoff` at rest,
///   `key_standoff` otherwise); no clearance test at run time; clearance proven by
///   `carrierPairViolations` (A3). Large arm unchanged. Pure, deterministic.
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now, BodyMotion const& motion = {});

// src/unbound/animation/carrier_layout.hpp  (new target :carrier_layout)
/// \brief A candidate pair and key layout of a suit.
struct CarrierLayout { CarrierPairLayout small; CarrierPairLayout medium; HandoverKey key; };
/// \brief The table's own layout of `suit`. \pre `suit` valid.
[[nodiscard]] CarrierLayout suitCarrierLayout(suit::SuitType suit);

/// \brief Which pair, which key (`k_stow` for rest and folded states), which member.
enum class CarrierPairId : U8 { k_small, k_medium };
enum class CarrierViolationKind : U8 { k_unreached, k_link_body, k_link_pack, k_link_orb,
    k_link_stow, k_link_arm, k_link_pair, k_link_human, k_hand_reach, k_hand_limits, k_hand_limb,
    k_hand_gun, k_key_gun_body };
/// \brief One violation: pair, gun, key, torso pitch (degrees), member side (`k_left`,
///   `k_right`, `k_center` for a human-hand kind), kind, first obstacle index in solid order.
///   Totally ordered by the fields in this order.
struct CarrierViolation { CarrierPairId pair; weapon::WeaponType weapon; SwingKey key;
    I32 torso_pitch_deg; BodySide member; CarrierViolationKind kind; std::size_t obstacle;
    auto operator<=>(CarrierViolation const&) const = default; };

/// \brief The model-frame pose of `pair`'s two members in `state` (`k_stow` with `holding` true:
///   rest; `k_stow` with `holding` false: folded; a key: the holder on its P3 end of `w` at that
///   key, the other folded) at torso pitch `torso_pitch_deg` (Design §5). \pre `w` in the pair's
///   reach set when holding.
[[nodiscard]] std::array<CarrierArmPose, 2> carrierLayoutPose(CarrierLayout const& layout,
    suit::SuitType suit, CarrierPairId pair, weapon::WeaponType w, SwingKey key, bool holding,
    double torso_pitch_deg);

/// \brief Every key violation (`k_hand_*`, `k_key_gun_body`) of `key` over every pair's reach set,
///   both keys and the three torso pitches, sorted. Pure, deterministic.
/// \pre `table.suit == suit`.
[[nodiscard]] std::vector<CarrierViolation> keyViolations(JointLimitTable const& table,
    HandoverKey key, suit::SuitType suit);

/// \brief Every violation of `layout` (Design §5) over the rest, folded and key states of every
///   present pair, its reach set and the three torso pitches, one per `(pair, gun, key, pitch,
///   member, kind)` with the first obstacle, sorted. Empty means every pair holds every stow,
///   folds and hands over clip-free and in reach, and the holding hand at each key is reachable,
///   within the joint limits (or greenlit) and clip-free (A3). Pure, deterministic.
/// \pre `table.suit == suit`; `layout` satisfies the Design §1 relations.
[[nodiscard]] std::vector<CarrierViolation> carrierPairViolations(JointLimitTable const& table,
    CarrierLayout const& layout, suit::SuitType suit);

// tools/arm_layout/layout_search.hpp  (addition)
struct CarrierSearchResult { CarrierLayout layout; std::size_t key_violations;
                             std::size_t pair_violations; I64 score; };
/// \brief The search of PLAN-carrier-pairs Design §6 on `type`: stages K, S, M; every visited
///   state admissible; the counts equal `keyViolations` and `carrierPairViolations` of the result;
///   `score` the documented sum. Deterministic. \pre `type` valid; `table.suit == type`.
[[nodiscard]] CarrierSearchResult searchCarrierPairs(suit::SuitType type, JointLimitTable const& table);
```

## Acceptance criteria

Each holds for every suit with that pair, at the three torso pitches, and on the heavy with the large arm present.

- A1 The rows' `small_pair`, `medium_pair` and `handover` are the tool's output (or a logged hand edit), with the Design §1 relations static_asserted.
- A2 `SwingKey` has exactly `k_stow`, `k_hand_over` and `k_hand_back`, and `k_hand_back` is `k_hand_over`'s mirror. The unequip path is P7's, and `derivedSwing`/`swing` are gone.
- A3 `carrierPairViolations(table, suitCarrierLayout(suit), suit)` is empty: asserted.
- A4 Consistency: the model's poses equal `carrierArmPoses` (Design §5).
- A5 `carrierArmPoses` contains no clearance sampling. Its per-frame work is bounded by one `solveChain` per holding member. The reviewer checks the diff; a test pins that two calls with different stow solids nearby (an extra weapon in another slot) give the same holding pose.
- A6 Folded members are stacked: consecutive free links are antiparallel within 1e-9, and each link is offset from the previous one by exactly `link_thickness` along `c·Q.right`. In every pose each link is `L` long and each pin `link_thickness` long along `ĉ`.
- A7 The render draws pair links as flat boxes of the documented section in body and mesh mode. The large arm and the 2D view are unchanged.
- A8 No sim value changes: the kernel identity hash is unchanged.
- A9 ISSUES "Mannequin-skeleton leftovers" (f)(b) "carrier pair minimality" is closed (the rule it measured is replaced by the search objective).
- A10 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The two scripts run at 1280×720.

## Test contract

Never pin the searched layout values, the key's lead or rise, or the stand-off indices. Pin the link sections (developer and concept sources), the 9/10 reach rule and the order relations.

- `derivedCarrierArms`: the root lies on the side edge (`right == backpackHalfRightAt(p, up)`); `segment_radius == width/2`; an absent pair is all zero; the large arm equals PLAN-utility-arm-layout's.
- `derivedHandover`: the formula, for `{50, 0}` equal to the former key.
- `swingKeyframe(k_hand_back)`: the mirror of `k_hand_over` (every right component negated, right-handed, on the pelvis); with motion, it follows the pelvis.
- `unequipSwingPose`: `G'` at 0, `K` at 1/2, `S` at 1 for both `K` choices; the side-arm rule; continuous.
- `humanArmPoses` outgoing rules: the left hand on `grip(K_back)` at `t = 1/2` for a non-own-flank return; the right on `grip(K_over)` for an own-flank return.
- `carrierArmPoses`:
  - folded stack (A6);
  - holding members' effectors on target within `k_arm_chain_target_tolerance_mm` whenever in reach;
  - every link exactly `segment_length` (`|link_end[k] − joint[k]|`) and every pin exactly `link_thickness` along `link_normal` (relative 1e-9);
  - `link_normal` unit and orthogonal to its link;
  - all of a member's `link_normal`s parallel (one chain plane);
  - the holder rule per key and stow direction (P3);
  - A5's independence test;
  - deterministic;
  - body motion: chest-attached as documented.
- `carrierLayoutPose`, `keyViolations`, `carrierPairViolations`:
  - A3 and A4;
  - hand-made breaks, each giving the named kind:
    - `segment_length` 60 with `segment_count` 3 gives `k_unreached`;
    - a root 200 mm inside the pack gives `k_link_pack`;
    - a rest stand-off pointing into the chest (the index whose `n_k` points most forward) gives `k_link_body` or `k_link_pack`;
    - a key with `lead` 400 gives `k_hand_reach`;
    - on the heavy, the medium root equal to the small root gives `k_link_pair`;
  - sorted, deterministic.
- `searchCarrierPairs`: determinism; the recount; admissibility (ranges, order relations); the light run is required in the test (may be `size = "large"`).
- Render: a `render_sim`-style test that `addCarrierArms` emits one box per pair link with the documented extents (through the entity renderer's recorded draws, as existing entity tests do).
- Smoke: a `stepWorld` scenario per suit with its fullest hand-held loadout. It switches through every slot pair both ways at pitches −45, 0 and 45. Every frame's `carrierArmPoses` is finite with exact link and pin lengths, and at `t = 1/2` of every switch the holder's effector is on its target.
- Must not be tested: layout values, stand-off indices, mid-switch clearance and smoothness (5c).

## Playtest steps

Settings: each suit, 1280×720, `suit_model` body then mesh, the fullest hand-held loadout.

1. Stand still and look at the back (side and back cameras, third person).
   - Correct: each stowed gun is held at its two ends by thin flat arms coming from the pack's sides, the small pair lower than the medium pair. Nothing passes through the pack, the orbs or the utility arm.
   - Wrong: links through the pack, crossing each other or the utility arm; a gun held at one end only.
2. Draw a small gun, then a medium gun (medium, heavy).
   - Correct: at the moment of hand-over the gun hangs muzzle down at the right hip, the right arm comfortably bent and holding the grip, and the pair arm reaches down to it without touching the hip or thigh. Once drawn, the pair folds into a flat stack on the pack's side.
   - Wrong: a pair link through the hip, the thigh or the hand; the right arm locked straight.
   - Over-corrected: pairs so long they hang below the waist when folded.
3. Switch away from a held small gun to another small or medium gun.
   - Correct: the left hand brings the old gun to the left hip, muzzle down, and the left pair member takes it there.
   - Note: the motion between the keys is not final here (5c); judge only the key poses.

## Sequencing

1. **Keys (green; presentation).** `SwingKey` three keys, `k_hand_back`, `unequipSwingPose` (P7), the human-arm and `weaponBoxPoses` rule updates, `derivedSwing` removed, the `HandoverKey` input at `{50, 0}`; tests rewritten to the new keys.
2. **Data and runtime pairs with today's values mapped (green).**
   - `CarrierPairLayout`, the link sections, `derivedCarrierArms`.
   - The rows carry today's roots, `segment_count` 5, today's lengths (light 100; medium 110, 180; heavy 130, 210), and stand-offs 0, 0.
   - `carrierArmPoses` rewritten (no runtime test), `link_normal`, `addCarrierArms` boxes; their tests.
   - Today's clearance statements become a `[measured]` log in this step and are deleted in step 6.
3. **Model (green).** `:carrier_layout` (deps: `:arm_layout`, `:held_arm_model`, `:carrier_arm`, `:handover`, `:joint_limits`, modelling), consistency A4, the hand-made breaks, and a `[measured]` test logging step 2's counts.
4. **Search (green).** `searchCarrierPairs`, `--pairs`, the library test (light). Run all three suits with `--verbose`; save the outputs in the run log.
5. **Rows (green; presentation only).** Paste `.small_pair`, `.medium_pair` and `.handover` per suit.
6. **Assertions (green).** A3 as an assertion replacing step 3's log; A9's ISSUES closure for the write-back.
7. **Pictures.** The two scripts at 1280×720 for the art critic.

The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/{carrier_*,handover_pose,weapon_motion,human_arm_pose,gripper_pose,arm_layout,held_arm_model}`, `render/entity_effects.*` or `tools/arm_layout`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards it to the developer):
- (1) Stage K leaves key violations. Report them grouped by (key, kind, gun, torso pitch). The hand-over geometry, not the pairs, is then the problem.
- (2) The best pair layout leaves violations on some suit. Paste it anyway, mark A3 as measured for that suit, and report the `--verbose` list grouped by (pair, state, kind, obstacle). Say whether they are all `k_link_stow` against the accepted stow overlaps, or all against the heavy's large arm or utility arm; each points at a different frozen step.
- (3) The `rest` state cannot be met for some gun with any stand-off, because its stow end lies under another stow (the accepted overlaps). Report the gun pair; the developer decides on an exemption like the ball launcher's.
- (4) Any test outside the families of this plan fails: sim, net, replay, body-motion promises, steps 1 to 4 or 5a assertions.

## Out of scope / follow-ups

- 5c: the switch motion (gun path between the keys, pair and human-arm motion, no clip mid-switch, the R5 evenness at 150 ms); reload and melee arms under the 5a predicates.
- Reload help by the small pairs (concept row), not asked for in the draft.
- High-detail link meshes (flat bars with visible eccentric pins), in a step 4 style plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - draft: 2 × 1 cm links;
  - concept: growing in size, giving 26 × 12 at +30 % (engineering);
  - inherited: 9/10 reach, 41 samples, the stand-off candidate order, `{50, 0}`;
  - engineering: the ranges [3, 5], [60, 300], ±200/±100, the moves.
- [x] No new dependency edge violates MAP.md: `animation:carrier_layout` → animation targets and modelling; `tools/arm_layout` → `:carrier_layout`. There is no cycle, because nothing in animation depends on `:carrier_layout`.
- [x] Simulation invariants hold: presentation only; the hash is unchanged; no runtime collision check (D-5-3).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
