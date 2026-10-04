# PLAN-weapon-arm-rails: every robot-carried gun rides a rail, and the weapon arms tilt onto it without snapping

Status: in-progress (resumed 2026-10-04 on branch `worktree-agent-a0e3505b06b369047` after the Design 6 stop condition; developer's answers in run log 2026-10-04 O2: some gun roll during the draw is fine, the impaler's folded limb may serve as its rail, small arm-slot guns unreached at level aim are accepted until the redesign pass)
High pair: yes (a shared IK rule for three arms whose clearance and reach contracts are re-measured, a carrier argument threaded through the weapon-part API, and one engineering constant chosen by a probe with a stop condition)
Backlog source: docs/backlog/housekeeping.md, "mini features", quoted: "utility-to-weapon-arm weapons shall loose their handling grip and also get a rail, animation shall also move the weapon along the rail and else just tilt the arm back to the middle (from back middle to right shoulder, i.e., first segment moves from pointing diagonally back to pointing diagonally sidewards and second from pointing back to pointing forward up <- rough estimates, but should be like this for the heavy arm too)"
Developer decisions in the planning session 2026-10-04 (quoted where they decide):
- D1: every gun in the arm slot (railgun, every side-arm and small gun) loses its trigger box and rides a rail, decided by the carrier, not by the weapon type.
- D2: the grapple launcher too: rail, claws and the same arm rule.
- D3, on the heavy: "The movement of the heavy weapon actually looks good BUT the arm does collide with the held weapon and does some extremely quick motion to fulfill the IK -> find a solution that works with the central arm of light and medium as well as the off-center arms of the heavy. the movement of the heavy weapon looks good, but not the arm's. it can also be a circular trajectory if that helps, anything is fine that has no extra swing of either the weapon or the arm. Note that the underside rail may also help solving some issues when aiming far up/down since it is another degree of freedom." So **every gun path stays as it is** (arm-slot blend, grapple three legs, large blend plus `largeDrawBow`); only the arms change.
- D4: a smaller gun on the heavy's large carrier also rides a rail in claws ("robot arms use rails").
Concept sources: csvs/unbound - armors - public summary.csv rows ",arm array,""... the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it and pull the trigger.""" and ",main arm,""has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) ... when used as weapon slot, is aimed with targeting laser"""; csvs/unbound - weapons - public summary.csv row ",general,""usually the arm is used to toss grenades (see below) but it can be exchanged for some other options. ... arm slot weapons are always aimed by the targeting laser ..."""; csvs/unbound - loadout.csv row ",alternatives,we are considering an additional (medium) weaponslot or for instance a grappling hook ...".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The guns a robotic weapon arm carries (the arm slot's gun, the grapple launcher, everything on the heavy's large carrier) have no human-hand trigger box any more. Instead they ride the same standard rail as the large weapons, held by the same static claws. All three weapon arms follow one rule: the claws slide along the rail to a reachable point, and the elbow always bends toward the rail's side of the gun. So the arm never cuts through the gun it holds and never flips its elbow mid-draw, on the central utility root of light and medium and on the heavy's off-centre roots alike. The rail's extra degree of freedom also widens the reach at steep aims. This is presentation only. It serves TARGET's readable third-person silhouettes: the arm and the gun must read as one mechanism.

## Scope

- In:
  1. Carrier-aware underside parts: `weaponTriggerBox(type, carrier)` and `weaponRail(type, carrier)` replace the one-argument forms. Robot carriers (`k_large`, `k_arm`) give a rail to every gun (side arm, small, medium, large, railgun, grapple launcher). Hand-held carriers (`k_side_arm`, `k_small`, `k_medium`) give the trigger box exactly as today. `weaponPartPoses` takes the carrier, and both renderers pass it.
  2. The grapple launcher is drawn through `weaponPartPoses` (envelope plus rail) in its own colour. `weaponGripHalfExtents(k_grapple)` returns the launcher's envelope.
  3. A new header `src/unbound/animation/rail_arm.hpp` (`:rail_arm`) holds the rail rule for all weapon arms: `railSlideLimit`, `railClawAnchor` (moved here from carrier_arm_pose and keyed on the rail part), `railRestSlide`, `railDrawnSlide`, `railArmPose`, and the constant `k_rail_arm_outward_deg`.
  4. `armPose` (`k_weapon`, `k_grapple`) and `carrierArmPoses` (large arm, any gun on it) pose their two-segment arm with `railArmPose`. The preferred slide moves linearly from the rest slide to the drawn slide with the existing draw weight (`t`, `1 - t_out`, `grappleReadyWeight`).
  5. `utilityGripperPose` (`k_weapon`, `k_grapple`) and `carrierGripperPoses` (the large arm with any gun) draw the rail claws (`railClawPose`) instead of the three-finger gripper.
  6. `ArmKeyframe::k_weapon_fire` becomes the developer's estimate: segment 1 diagonally up toward the arm's own side, segment 2 diagonally up and forward (`k_arm_weapon_fire_elevation_deg` 45 for both). `k_arm_weapon_fire_tilt_deg` goes away.
  7. Removed, with their tests: `weaponArmPose`, `weaponArmPoseAt`, `firingGripParameter`, `nearestGripParameter` (arm_rig.hpp), the `(box, type, g)` form of `railClawAnchor`.
  8. Measured reach and clearance tables in the new Doxygen, new scene scripts and pictures.
- Out (non-goals; a coder must not add them):
  - Any change to a gun's path or orientation during a draw: `armWeaponBoxPose`, `hangingWeaponPose`, `weaponBoxPoses`, `largeDrawBow`, the grapple's `grappleLauncherVias` stay bit-identical (D3).
  - Any simulation change: firing points, muzzles, `firingWeaponPose`, the firing table in `suit_geometry.hpp`, the wire format and the kernel identity hash (`0xb537dfb96be41ddd`) stay unchanged.
  - `unbound/modelling/suit/suit_geometry.hpp` is not edited. Its `k_left_shoulder` derivation note names the 2026-09-29 `k_weapon_fire` and stays as history. The orchestrator logs the stale sentence for the comment sweep. This also keeps the plan disjoint from PLAN-thruster-housings.
  - Spinning chaingun barrels on the arm slot (the arm draw passes spin 0 today; unchanged).
  - A per-gun rail width: the rail section is the one standard `k_weapon_rail_half_section` (80 x 20 mm) under every rail-carried gun, because the claws are one rigid piece of hardware on the arm. It sticks out sideways under a pistol; that is the intended look (playtest step 2 asks).
  - Human-hand holds: `humanArmPoses` keeps its holds (both hands free for `k_large` and `k_arm`, the left arm points the laser for `k_arm`).
  - Follow-ups go under "Out of scope / follow-ups" below.

## Current state

- STATUS "Keyframed utility arm, hanging weapon arms, 5-segment carrier pairs" (2026-09-29), "Large weapons ride a rail" (2026-10-01), "Grippers on the robotic arms", "Weapon readiness" (2026-10-03: 0.5 s arm-slot draw, grapple three-leg swing).
- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponTriggerBox(type)` is engaged for categories side arm, small and medium and for `k_railgun`. `weaponRail(type)` is engaged for `k_large`. `k_weapon_rail_half_section` (40, 0, 10) mm. `weaponGripHalfExtents`. `k_grapple_launcher_half_extents` (40, 250, 40) is declared at the end of the file. `weaponBoxHalfExtents(k_grapple)` is zero.
- `unbound/modelling/suit/rail_claw.hpp`: `railClaw(r, q)`, with `saddle_half.forward = 2r` (70 mm for `k_utility_arm_segment_radius` 35), hub under the rail.
- `src/unbound/animation/weapon_motion.hpp` `weaponPartPoses(envelope, type, spin, fold, break)` appends the trigger box or the rail as its last part. Callers: `render/renderer.cpp:1266` (slots), `:1395` (arm weapon), `render/entity_effects.cpp:486` (slots), `:721` (arm weapon). The grapple launcher is drawn as one plain box (`renderer.cpp:1379ff`, `entity_effects.cpp:709ff`).
- `src/unbound/animation/arm_rig.hpp`:
  - `armKeyframeDirections(k_weapon_fire)`: unit(tan 20°·σ, −1, 1), unit(tan 20°·σ, 1, 1).
  - `weaponArmPoseAt` solves `solveTwoBone` toward a target with the **fixed** hint `k_weapon_fire.segment[0]` (up and back). As the target swings, the hint's part orthogonal to the chord shrinks and changes side: that is D3's "extremely quick motion". The bend plane does not know where the gun is: that is D3's "arm collides with the held weapon".
  - `firingGripParameter` picks the drawn grip as the point on the box nearest the keyframe effector.
  - `hangingWeaponPose`: side +1 hangs muzzle down, `armGripPoint(-z)` on the idle effector. Side −1 hangs muzzle up, `armGripPoint(+z)` on it.
- `src/unbound/animation/arm_pose.hpp`:
  - `armWeaponBoxPose`: arm-slot blend hanging → held by `t`, back by `t_out`; grapple three legs by `grappleReadyWeight`.
  - `armPose`: `k_weapon`/`k_grapple` slide a grip parameter `g` from `-z` to `g*` and call `weaponArmPose`.
- `src/unbound/animation/carrier_arm_pose.hpp`/`.cpp`: the large arm targets `G = A + (J − A)·τ`. A `k_large` weapon goes from rail front `g − s` to rear third; a smaller gun goes from `armGripPoint(+z)` to `triggerGripPoint`. `railClawAnchor(box, type, g)` is defined in the .cpp.
- `src/unbound/animation/gripper_pose.hpp`: `railClawPose` exists. The large arm uses it for `k_large` only. `utilityGripperPose` gives a closed three-finger gripper for `k_weapon`/`k_grapple`.
- `src/unbound/animation/arm_chain.hpp` `solveTwoBone(root, target, l1, l2, bend_hint)`: the elbow lies on the side of the hint's part orthogonal to `target − root`. If the hint is parallel to the chord, an arbitrary orthogonal is used. The weapon arm's segments are 200/200 mm (`weaponArmSegmentLengths`), so `|l1 − l2| = 0`.
- Which guns: the arm slot holds `k_railgun` and any side-arm or small weapon (STATUS "The arm slot", 1236 and 1803). The large carrier holds `k_large` weapons and, on the heavy, a smaller gun `carrierClass` puts there (for example the second of two mediums).
- ISSUES touched:
  - "Large-weapon-rail leftovers": (a) claws past the rail's rear at steep aims, and (d) no mid-draw test through `carrierArmPoses`. This plan closes (d) and changes (a), because the slide is clamped to the rail.
  - "Utility-arm-rig leftovers" (a) O5 and "Weapon-models leftovers" (a): the reach ranges get re-measured.
  - "Weapon-readiness leftovers": the grapple swing (B2) stays as it is.

## Design

### Modules, files, dependency direction

- `unbound/modelling/weapon/weapon_geometry.hpp` (`//unbound/modelling:weapon`): carrier-aware `weaponTriggerBox`, `weaponRail`, new `carrierRidesRail`. Move `k_grapple_launcher_half_extents` above `weaponGripHalfExtents`, which returns it for `k_grapple`. No new edge: the file already names `weapon::WeaponCategoryType` through `weapon::describe`.
- `unbound/modelling/suit/rail_claw.hpp`: add `static_assert(detail::everyRailHoldsTheClaws())`. Every type with a rail on a robot carrier must have `weaponGripHalfExtents(type).forward >= railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section).saddle_half.forward`. rail_claw.hpp already includes the weapon geometry, so there is no new edge.
- New `src/unbound/animation/rail_arm.hpp`, header-only target `:rail_arm` (visibility public). Deps: `:arm_chain`, `:arm_rig`, `:body_motion`, `:skeleton_frame`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/common:suit`, `//unbound/modelling:frame_offset`, `//unbound/modelling:suit`, `//unbound/modelling:weapon`. Exactly the deps `:arm_rig` has, plus `:arm_rig` and `//unbound/modelling:weapon`. Same package, downstream of `:arm_rig`.
- `:pose` (arm_pose.hpp), `:carrier_arm` and `:gripper` add `:rail_arm`. `carrier_arm_pose.cpp` loses its `railClawAnchor` definition. `gripper_pose.hpp` includes `rail_arm.hpp` for `railClawAnchor`.
- `src/unbound/animation/weapon_motion.hpp`: `weaponPartPoses` gains `carrier`. `triggerGripPoint` reads `weaponTriggerBox(type, weapon::describe(type).category)`; the hands use it only for hand-held guns.
- `src/unbound/animation/human_arm_pose.hpp`: every `weaponTriggerBox(type)` becomes `weaponTriggerBox(type, c_class)` (the carrier it already computes). Behaviour is unchanged, because the hands grip only on hand-held carriers.
- `src/unbound/physics/weapon_pose.hpp`: Doxygen only. The `firingWeaponPose` clearance contract says "its trigger box when engaged (`weaponTriggerBox(w, c)`)". For `c = k_arm` and `c = k_large` the rail (`weaponRail(w, c)`) is not excepted, at the pitches the contract already covers ([0, +45]) and for the weapons it already names (the railgun and `k_large`). No newly promised weapons.
- Renderers, `src/unbound/render/renderer.cpp` and `src/unbound/render/entity_effects.cpp`:
  - Slot boxes pass `carrierClass(state.suit_type, state.loadout.weapons, slot)`.
  - The arm weapon passes `weapon::WeaponCategoryType::k_arm`.
  - The grapple launcher draws `weaponPartPoses(armWeaponBoxPose(...), k_grapple, 0, 0, 0, k_arm)` in `k_grapple_line_color` (envelope plus rail) instead of one box.
  - 2D draws the utility arm's gripper as today; its `GripperPose` parts become the claws.
- Threads: none involved. Every changed function is a pure presentation function of state, aim, time and motion, called by both backends and by a joined client alike.
- Config, keys, wire, map format: none. KEYS.md unchanged.

### The rail rule (one rule for the arm slot, the grapple and the large arm)

Notation: σ is `side` (+1 the utility root's weapon arm, −1 the heavy's large arm). `R = weaponArmRoot(state, aim.frame, σ, motion)`. `l1`, `l2` come from `weaponArmSegmentLengths`. `L = railSlideLimit(rail)`. `a(g) = railClawAnchor(box, rail, g)`.

1. Rest slide: `railRestSlide(rail, σ)` is `−L` for σ = +1 and `+L` for σ = −1. That is the rail end nearest the arm on the hanging gun: the arm-slot gun and the launcher hang muzzle down with the rear end up, the large gun hangs muzzle up. For the large gun this is today's `A` (`g − s`), bit for bit.
2. Drawn slide: `railDrawnSlide(state, aim.frame, σ, held, rail)` is the rail point nearest the effector of the new `k_weapon_fire` keyframe on the upright body, clamped to `[−L, L]`. It replaces `firingGripParameter`; the large arm's rear-third `J` is dropped (D3: the arm settles where the keyframe puts it).
3. Preferred slide at draw weight τ: `p = rest + (drawn − rest)·τ`. Today's weights are reused unchanged:
   - Arm slot: τ = `slotSwitchProgress` while current, `1 − slotStowProgress` while it is the just-left previous slot with `t_out < 1`, 0 otherwise.
   - Grapple: τ = `grappleReadyWeight`.
   - Large: τ as `carrierArmPoses` defines it today.

   `box` is that frame's gun box (`armWeaponBoxPose` or `weaponBoxPoses[s]`). `held` is the firing pose: `firingWeaponPose(state, aim, k_arm)`, `detail::grappleLauncherHeldPose(state, aim)`, or `firingWeaponPose(state, aim, s)`.
4. `railArmPose(state, aim.frame, σ, box, rail, p, motion)`:
   - Reach interval `I = {g ∈ [−L, L] : |a(g) − R| ≤ l1 + l2}`. It is one interval because `a` is affine and the reach ball is convex; compute it in closed form (sphere ∩ line, then ∩ `[−L, L]`).
   - If `I` is non-empty, `slide = clamp(p, min I, max I)` and the effector is on `a(slide)`. That is where the rail's degree of freedom gains reach at steep aims (D3).
   - If `I` is empty, `slide` is the `g` in `[−L, L]` nearest `R` (closed form), and the arm is straight toward `a(slide)`, as `solveTwoBone` does beyond reach.
   - Bend hint `h = −box.up·cos β + Q.right·(σ·sin β)`, where `Q` is the chest bone of `torsoSkeletonPose(state, aim.frame, motion)` and `β = k_rail_arm_outward_deg`. The elbow bends toward the rail's side of the gun (away from the gun's top), tilted outward by β toward the arm's own side.
   - The joints are `solveTwoBone(R, a(slide), l1, l2, h)`.
5. Why this removes both defects:
   - Snap: `h` turns continuously with the gun box and `slide` is continuous in every input, so the elbow cannot jump. It only becomes ill-defined where `h` is parallel to the chord, which the no-snap criterion (A7) measures.
   - Collision: with β = 0, if `R` lies strictly on the rail side of the plane through the rail's bottom face (`dot(R − a(0), box.up) < 0`; the anchor lies `−c.hub_offset.up` under that plane), then the chord, the elbow (whose offset has a non-negative `−box.up` part) and both segments stay in that half-space. The gun envelope, its parts and its rail all lie on or above the plane, so no segment point can be inside the gun. At rest `R` is in front of the hanging gun's rail (the idle effector is ≥ 200 mm behind the root). Whether that holds for the drawn gun on every suit is measured (A6 and the probe below).
6. Choosing β (`k_rail_arm_outward_deg`, engineering): a throwaway probe at the end of step 4 takes the smallest β of {0, 15, 30, 45, 60} degrees for which acceptance criteria A5, A6 and A7 all hold. The plan expects 0 to pass A6 and A7, with A5 (body clearance of the drawn elbow near the shoulder) as the risk that a larger β fixes. If no listed β passes all three, **stop and report** the table (β × suit × case × criterion, worst margins) to the orchestrator. That is a developer decision, not a coder choice. Record the chosen β and the probe's worst margins in the constant's Doxygen.
7. Grippers: whenever a weapon arm holds a rail gun (`k_weapon` with the arm slot occupied, `k_grapple`, or the large arm with any gun in its slot), the gripper is `railClawPose(railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section), chain.joint[2], box)`, at rest, during the draw and drawn alike. Where the anchor is out of reach, the claws sit at the effector off the rail, as they do on the large arm today.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_arm_weapon_fire_elevation_deg` | 45.0 | developer estimate 2026-10-04 ("first segment ... diagonally sidewards ... second ... forward up"), used for both segments | `animation/arm_rig.hpp` (replaces `k_arm_weapon_fire_tilt_deg` 20) |
| `k_rail_arm_outward_deg` | smallest passing of {0, 15, 30, 45, 60}; initial 0 | engineering, probe of step 4 (Design 6) | `animation/rail_arm.hpp` |
| rail section | `k_weapon_rail_half_section` (40, 0, 10) mm for every rail gun | developer 2026-10-01 (large rail), extended by D1/D2/D4; one claw hardware | `modelling/weapon/weapon_geometry.hpp` (unchanged) |
| slide limit `L` | `grip.forward − railClaw(...).saddle_half.forward` | the saddle never leaves the rail (PLAN-large-weapon-rail rule) | `railSlideLimit` |
| no-snap bound | 10° per sample | engineering: about 7× the mean per-sample turn of a ~135° tilt over 100 samples; any elbow flip is ≥ 90° | A7 |
| tolerances | 1e-6 mm effector, 1e-9 relative segment length | existing `solveTwoBone` contract | — |

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp

/// \brief Whether a gun carried by `carrier` hangs from a robotic weapon arm, and so rides a rail
///   instead of carrying a trigger box: true for `k_large` (the heavy's large arm) and `k_arm`
///   (the arm slot's weapon arm, which also carries the grapple launcher); false for every other
///   category (`k_side_arm`, `k_small`, `k_medium` are held in human hands; `k_melee`, `k_none`,
///   `k_count`). Pure, constexpr.
[[nodiscard]] constexpr bool carrierRidesRail(weapon::WeaponCategoryType carrier);

/// \brief The box the hands hold on `type` (unchanged rule) -- and for `k_grapple` the launcher's
///   own envelope `k_grapple_launcher_half_extents`, so the launcher's rail follows the same rule
///   as every gun's. Pure, constexpr.
[[nodiscard]] constexpr FrameOffsetMm weaponGripHalfExtents(weapon::WeaponType type);

/// \brief The trigger box of `type` carried by `carrier`, as a `k_box` part in the weapon frame.
///   Engaged exactly when `carrierRidesRail(carrier)` is false, `carrier` is `k_side_arm`,
///   `k_small` or `k_medium`, and `weapon::describe(type).category` is `k_side_arm`, `k_small` or
///   `k_medium`; `nullopt` otherwise. That covers every `k_large` weapon, `k_railgun`, `k_grapple`,
///   melee, every other arm item and `k_none` on any carrier, and every type on `k_large`,
///   `k_arm`, `k_melee` or `k_none`. When engaged, the box is the one the one-argument form
///   returned: `half_extents = k_weapon_trigger_half_extents`, `offset = (0, -g.forward * 2 / 3,
///   -(g.up + k_weapon_trigger_half_extents.up))` with `g = weaponGripHalfExtents(type)` (integer
///   mm, `/` truncating), so its top face touches the grip box's bottom face, centred under the
///   grip's rear third. `spins`, `folds`, `breaks` false, `roll` 0. Not part of `weaponParts`.
///   Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponTriggerBox(weapon::WeaponType type,
                                                                   weapon::WeaponCategoryType carrier);

/// \brief The rail under `type` carried by `carrier`, as a `k_box` part in the weapon frame.
///   Engaged exactly when `carrierRidesRail(carrier)` and `type` is a rail gun: category
///   `k_side_arm`, `k_small`, `k_medium` or `k_large`, or `type` is `k_railgun` or `k_grapple`;
///   `nullopt` otherwise. With `g = weaponGripHalfExtents(type)` and `q =
///   k_weapon_rail_half_section`: `half_extents = (q.right, g.forward, q.up)`, `offset = (0, 0,
///   -(g.up + q.up))` (right, forward, up), so its top face lies on the grip box's bottom face and
///   it runs the grip's whole length; the section is the same for every gun (one claw set fits
///   all). `spins`, `folds`, `breaks` false, `roll` 0. Not part of `weaponParts`.
///   For every type and carrier at most one of `weaponTriggerBox` and `weaponRail` is engaged. On
///   a robot carrier the rail is engaged for every rail gun; on a hand-held carrier the trigger box
///   is engaged for every side-arm, small and medium type. Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponRail(weapon::WeaponType type,
                                                             weapon::WeaponCategoryType carrier);
```

```cpp
// src/unbound/animation/weapon_motion.hpp (changed signature, rest of the contract as today)

/// \brief ... (today's text), with the last part chosen by `carrier`: when `weaponTriggerBox(type,
///   carrier)` or `weaponRail(type, carrier)` is engaged (never both) one more `k_box` part, the
///   last, posed like a non-spinning, non-folding part with roll 0 whatever `spin_rad`, `fold` and
///   `break_rad`. So a gun ends in its trigger box on a hand-held carrier and in its rail on
///   `k_arm` or `k_large`, and `weaponPartPoses(box, k_grapple, 0, 0, 0, k_arm)` is the
///   launcher's envelope (`weaponParts(k_grapple)` is empty) plus its rail. `count` is `max(1,
///   weaponParts(type).size()) + (either engaged ? 1 : 0)`.
/// \pre `envelope`'s axes unit and mutually orthogonal.
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope,
                                                     weapon::WeaponType type, double spin_rad,
                                                     double fold, double break_rad,
                                                     weapon::WeaponCategoryType carrier);
```

```cpp
// src/unbound/animation/arm_rig.hpp

/// \brief The elevation (degrees) of both segments of `k_weapon_fire`: segment 1 rises this far
///   toward the arm's own side, segment 2 this far toward the front. Developer estimate
///   2026-10-04 (PLAN-weapon-arm-rails): "first segment ... pointing diagonally sidewards and
///   second ... pointing forward up".
inline constexpr double k_arm_weapon_fire_elevation_deg = 45.0;

/// \brief (today's list, with `k_weapon_fire` changed:)
///   - `k_weapon_fire`: with e = `k_arm_weapon_fire_elevation_deg`: segment 1 `(cos e, 0, sin e)`,
///     segment 2 `(0, cos e, sin e)`, `segment[2]` = segment 2. After the side flip (every right
///     component times `side`) segment 1 points up and outward toward the arm's own side (right
///     for +1, left for -1) and segment 2 points up and forward on both sides.
///   Every direction is unit. Pure.
/// \pre `suit` valid; `side` is +1 or -1.
[[nodiscard]] inline ArmDirections armKeyframeDirections(ArmKeyframe keyframe, suit::SuitType suit,
                                                         double side);
// Removed: weaponArmPoseAt, weaponArmPose, firingGripParameter, nearestGripParameter,
// k_arm_weapon_fire_tilt_deg. Kept: armGripPoint, hangingWeaponPose, weaponArmRoot.
```

```cpp
// src/unbound/animation/rail_arm.hpp (new, target :rail_arm)
// The rail every robot-carried gun rides and the two-segment weapon arm that clamps it
// (PLAN-weapon-arm-rails): the arm slot's gun and the grapple launcher on the utility root (side
// +1), any gun on the heavy's large arm (side -1). Presentation only. Pure, header-only.

/// \brief How far the bend hint of `railArmPose` turns from straight under the gun (`-box.up`)
///   toward the arm's own side, degrees. Engineering (PLAN-weapon-arm-rails, Design 6): the
///   smallest of 0, 15, 30, 45, 60 for which the gun-clearance, no-snap and body-clearance
///   promises of `railArmPose`'s callers hold; <probe date, chosen value, worst margins>.
inline constexpr double k_rail_arm_outward_deg = /* probe result */;

/// \brief How far the claws may slide from the rail's centre: `h.z - c.saddle_half.forward` with
///   `h = weaponFrameVec(rail.half_extents)` and `c = railClaw(k_utility_arm_segment_radius,
///   k_weapon_rail_half_section)` (mm as `weaponFrameVec` converts): the largest `|g|` at which
///   the claws' saddle stays on the rail. Pure.
/// \pre `rail.half_extents.forward >= c.saddle_half.forward` (static_asserted for every rail
///   `weaponRail` returns, `detail::everyRailHoldsTheClaws`).
[[nodiscard]] inline Length railSlideLimit(WeaponPart const& rail);

/// \brief The claw hub centre on the gun posed as `box`, whose rail is `rail`, at slide `g`:
///   `box.center + box.right * o.x + box.forward * (o.z + clamp(g, -L, L)) + box.up * (o.y - h.y
///   + c.hub_offset.up)` with `o = weaponFrameVec(rail.offset)`, `h =
///   weaponFrameVec(rail.half_extents)` (x right, y up, z forward), `L = railSlideLimit(rail)`, `c`
///   as `railSlideLimit`. So the anchor lies on a line parallel to `box.forward`, under the
///   rail's bottom-face centre line by `-c.hub_offset.up` (the hub sphere's top touches the rail);
///   it is affine in `g` on `[-L, L]` and constant beyond; it moves rigidly with `box`. Reads only
///   `box`'s centre and axes, never `box.half_extents`. For a `k_large` weapon,
///   `railClawAnchor(box, *weaponRail(type, k_large), g)` is the point the former `(box, type, g)`
///   form returned. Pure.
/// \pre `box`'s axes unit and orthogonal; `rail` a `weaponRail` result.
[[nodiscard]] inline Vec3<Length> railClawAnchor(WeaponBoxPose const& box, WeaponPart const& rail,
                                                 Length g);

/// \brief The slide at which the claws hold a hanging gun: `-railSlideLimit(rail)` for `side` +1
///   (the rail's rear end: the arm-slot gun and the grapple launcher hang muzzle down, rear end
///   up, `hangingWeaponPose`), `+railSlideLimit(rail)` for `side` -1 (the front end: the large
///   gun hangs muzzle up). Pure.
/// \pre `side` is +1 or -1; as `railSlideLimit`.
[[nodiscard]] inline Length railRestSlide(WeaponPart const& rail, double side);

/// \brief The slide at which the claws settle on the drawn gun `held`: `clamp(dot(K - C,
///   held.forward), -L, L)` with `C = held.center + held.forward * o.z` (the rail's centre along
///   the gun, `o = weaponFrameVec(rail.offset)`), `L = railSlideLimit(rail)` and `K` the effector
///   `armForward(weaponArmRoot(state, aim_frame, side), Q, armKeyframeDirections(k_weapon_fire,
///   suit, side), detail::weaponArmSegmentLengths(suit), 2)[2]`, `Q` the chest bone of
///   `restSkeletonPose(state, aim_frame)`: the rail point nearest the drawn keyframe's effector
///   of the upright body. A point on the gun, so it takes no body motion. Pure.
/// \pre as `weaponArmRoot`; `held.forward` unit; as `railSlideLimit`.
[[nodiscard]] inline Length railDrawnSlide(PlayerState const& state, Vec3<double> const& aim_frame,
                                           double side, WeaponBoxPose const& held,
                                           WeaponPart const& rail);

/// \brief A weapon arm on a rail: the posed chain (`segment_count` 2), the slide its claws sit
///   at, and whether the effector is on the claw anchor.
struct RailArmPose {
    ChainPosture chain;
    Length slide{};
    bool reached = false;
};

/// \brief The two-segment weapon arm on `side` clamping the rail of the gun posed as `box`,
///   preferring the slide `preferred`.
/// \pre as `weaponArmRoot` (`side` +1, or -1 on a suit with a large carrier; `aim_frame` unit;
///   every field of `motion` finite); `box`'s axes unit and orthogonal; `rail` a `weaponRail`
///   result. `preferred` may be any finite length.
/// \detail With `R = weaponArmRoot(state, aim_frame, side, motion)`, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim_frame, motion)`, `(l1, l2) = detail::weaponArmSegmentLengths
///   (suit)`, `L = railSlideLimit(rail)` and `a(g) = railClawAnchor(box, rail, g)`:
///   - Reach interval `I = {g in [-L, L] : |a(g) - R| <= l1 + l2}`, one closed interval or empty
///     (`a` is affine on `[-L, L]` and the reach ball convex), computed in closed form.
///   - `I` non-empty: `slide = clamp(preferred, min I, max I)` (`preferred` itself whenever it lies
///     in `I`), `reached` true, and `chain.joint[2]` is on `a(slide)` within 1e-6 mm.
///   - `I` empty: `slide` is the `g` in `[-L, L]` minimising `|a(g) - R|`, `reached` false, and the
///     chain is straight toward `a(slide)` (`solveTwoBone` beyond reach).
///   - Bend: `h = -box.up * cos(beta) + Q.right * (side * sin(beta))`, `beta =
///     k_rail_arm_outward_deg`. The joints are `solveTwoBone(R, a(slide), l1, l2, h)`, so the
///     elbow lies on `h`'s side of the chord (`dot(joint[1] - R, n) >= 0`, `n` the part of `h`
///     orthogonal to `a(slide) - R`).
///   - `chain.segment_count == 2`, `chain.joint[0] == R`, both segments exactly `l1`, `l2`
///     (relative 1e-9).
///   Consequences:
///   - The result is continuous in `box`, `preferred`, `aim_frame` and `motion` wherever `h` is not
///     parallel to `a(slide) - R`.
///   - With `beta == 0` and `R` strictly on the rail side of the plane through the rail's bottom
///     face (`dot(R - B, box.up) < 0`, `B = box.center + box.up * (o.y - h.y)` with `o`, `h` as
///     `railClawAnchor`), every point of both segments lies strictly on that side, so none lies
///     inside the gun's envelope `box` or its rail.
///   Pure, deterministic: two calls with the same arguments give identical bits.
[[nodiscard]] inline RailArmPose railArmPose(PlayerState const& state,
                                             Vec3<double> const& aim_frame, double side,
                                             WeaponBoxPose const& box, WeaponPart const& rail,
                                             Length preferred, BodyMotion const& motion = {});
```

```cpp
// src/unbound/animation/arm_pose.hpp (armPose \detail, k_weapon and k_grapple paragraphs replaced)

///   `state.arm.item == k_weapon` (arm slot occupied, weapon `w`): with `rail = *weaponRail(w,
///   k_arm)`, `B = armWeaponBoxPose(state, aim, now, motion)`, `rest = railRestSlide(rail, +1)`,
///   `drawn = railDrawnSlide(state, aim.frame, +1, firingWeaponPose(state, aim, k_arm), rail)`
///   and `tau` = `slotSwitchProgress(state, now)` while the arm slot is current, `1 -
///   slotStowProgress(state, now)` while it is the just-left previous slot (`t_out < 1`), else 0:
///   `segment_count 2`, the joints of `railArmPose(state, aim.frame, +1, B, rail, rest + (drawn -
///   rest) * tau, motion).chain`.
///   `k_grapple`: the same with `w = k_grapple`, `held = detail::grappleLauncherHeldPose(state,
///   aim)` in place of the firing pose and `tau = grappleReadyWeight(state)`.
///   Promises (yaw 0, every suit, zero motion; "every arm-slot gun" is `k_railgun` and every
///   weapon of category side arm or small except `k_ball_launcher`, a development tool outside
///   reach contracts):
///   - Reach: at pitch 0 the effector is on the anchor (`reached`) at `tau` 0 and 1 for every
///     arm-slot gun and the grapple.
///   - Gun clearance: at pitches -45..+45 in 15-degree steps and `tau = k/100`, no point of
///     either segment axis (41 samples per segment) lies strictly inside `B` or the rail part
///     `weaponPartPoses(B, w, 0, 0, 0, k_arm)` ends in.
///   - No snap: between consecutive `tau` samples at those pitches, and at `tau` 1 between
///     consecutive whole-degree pitches over -45..+45, each segment's direction turns by at most
///     10 degrees.
///   - Body clearance: at pitch 0 and `tau` 0 and 1, no segment axis sample lies inside any part
///     of `bodyPartPoses(state, aim.frame)` except `k_backpack` (the arm's mount).
///   Measured, not a promise (<probe date>): the pitches at which `reached` holds per suit and
///   weapon, and mid-draw body clearance.
```

```cpp
// src/unbound/animation/carrier_arm_pose.hpp (large-arm paragraph replaced; railClawAnchor removed)

///   Large arm (side -1, `segment_count` 2), its slot `s` occupied by weapon `w`, `B = boxes[s]`,
///   `rail = *weaponRail(w, k_large)` (every gun on the large carrier rides a rail): the joints of
///   `railArmPose(state, aim.frame, -1, B, rail, rest + (drawn - rest) * tau, motion).chain` with
///   `rest = railRestSlide(rail, -1)`, `drawn = railDrawnSlide(state, aim.frame, -1,
///   firingWeaponPose(state, aim, s), rail)` and `tau` as before (`t` while current, `1 - t` while
///   just-left previous, 0 otherwise). `holding` is true exactly when the slot is occupied. Empty
///   slot: `armForward(... k_weapon_idle ...)` as today. Promises as `armPose`'s weapon arm, for
///   every `k_large` weapon on the heavy (reach at pitch 0, gun clearance, no snap, body
///   clearance). A smaller gun on the large carrier: gun clearance and no snap promised; reach
///   measured and stated.
```

```cpp
// src/unbound/animation/gripper_pose.hpp (\detail amendments)

///   utilityGripperPose: `state.arm.item` is `k_weapon` (arm slot occupied, weapon `w`) or
///   `k_grapple` (`w = k_grapple`): `railClawPose(railClaw(k_utility_arm_segment_radius,
///   k_weapon_rail_half_section), A.joint[2], armWeaponBoxPose(state, aim, now, motion))`,
///   `grip == k_closed`, at rest, during the draw and drawn alike.
///   carrierGripperPoses: the large arm whenever its slot is occupied and its box exists:
///   `railClawPose(..., joint[n], B)` for every gun on it (no longer only `k_large`).
```

## Acceptance criteria

- A1. `weaponTriggerBox(t, c)` and `weaponRail(t, c)` follow the API contract for every `WeaponType` × every `WeaponCategoryType`. The one-argument forms are gone (no caller left). `carrierRidesRail` is true exactly for `k_large` and `k_arm`.
- A2. `weaponGripHalfExtents(k_grapple) == k_grapple_launcher_half_extents`. `detail::everyRailHoldsTheClaws()` is static_asserted.
- A3. Both renderers draw the arm-slot gun with its rail and no trigger box, the grapple launcher as envelope plus rail, and each slot's gun with the underside its `carrierClass` selects. A pistol on the side-arm carrier still shows its trigger box.
- A4. The utility arm in `k_weapon` (any arm-slot gun) or `k_grapple`, and the large arm with any gun, end in the rail claws at rest, during the draw and drawn. The three-finger gripper appears on the utility arm only for the other items.
- A5. Body clearance (as in the `armPose` promise) holds for the utility weapon arm on light, medium and heavy, and for the large arm on the heavy, at pitch 0, τ ∈ {0, 1}.
- A6. Gun clearance (as in the `armPose` promise) holds at pitches −45..+45 (15° steps) and τ = k/100, for every arm-slot gun except the ball launcher on every suit, the grapple on every suit, every `k_large` weapon on the heavy, and `disc_launcher_m` and `chaingun_m` on the heavy's large carrier.
- A7. No snap (as in the `armPose` promise) holds for the same cases as A6.
- A8. Reach at pitch 0, τ ∈ {0, 1}: `reached` for every arm-slot gun, the grapple and every `k_large` weapon on every suit that carries it. Every range in today's Doxygen (arm-slot railgun: light ≥ −30°, medium and heavy ≥ 0°; the large-arm list in `carrierArmPoses`) is measured again and the new table replaces the old. A range narrower than today's is reported to the orchestrator as a developer call, never silently accepted.
- A9. Every gun path is bit-identical to `main`: `armWeaponBoxPose`, `weaponBoxPoses`, `hangingWeaponPose` and `largeDrawBow` on the same inputs give the same bits (existing tests stay green unchanged).
- A10. No simulation change: kernel identity hash `0xb537dfb96be41ddd` unchanged; `tools/run_tests.sh` green; `python3 scripts/unused_deps.py --check` clean.
- A11. `k_rail_arm_outward_deg` is set by the Design 6 procedure, and its Doxygen records the probe date, the value and the worst margins of A5–A7. If no listed β passes, the coder stopped and reported instead of picking one.
- A12. `weaponArmPose`, `weaponArmPoseAt`, `firingGripParameter`, `nearestGripParameter`, `k_arm_weapon_fire_tilt_deg` and the `(box, type, g)` `railClawAnchor` are removed, together with tests that only exercised them.
- A13. New scene scripts (Playtest steps list them) exist under `tools/scene_viewer/scenes/` with Correct/Wrong comments, and their pictures go to `generated/sv/weapon-arm-rails/` for the art critic.

## Test contract

The tester works from the headers and this section. Name relations, not catalogue values; take every number below from a named constant or function.

`carrierRidesRail(c)`: every `WeaponCategoryType` value. True for `k_large` and `k_arm`, false for the rest.

`weaponTriggerBox(t, c)` / `weaponRail(t, c)`, over every type × every carrier:
- Never both engaged.
- Hand-held carrier (`k_side_arm`, `k_small`, `k_medium`) × type of category side arm, small or medium: the trigger box is engaged; its top face equals the grip box's bottom face and it is centred under the grip's rear third (relation to `weaponGripHalfExtents`), with `k_weapon_trigger_half_extents`.
- Robot carrier × rail gun (categories side arm through large, `k_railgun`, `k_grapple`): the rail is engaged, its top face is on the grip's bottom face, its half length equals the grip's half length, and its section equals `k_weapon_rail_half_section`.
- Robot carrier × non-gun (melee, `k_none`, throwables, protector, marker): both nullopt.
- `k_melee` and `k_none` carriers: both nullopt for every type.
- `k_railgun`, `k_grapple` and every `k_large` weapon: no trigger box on any carrier.

`weaponGripHalfExtents(k_grapple)` equals `k_grapple_launcher_half_extents`.

`weaponPartPoses(..., carrier)`:
- Count relation as documented.
- The last part is the posed trigger box (hand-held carrier) or the posed rail (robot carrier) and does not move with spin, fold or break.
- `k_grapple` on `k_arm` gives the envelope plus the rail.
- The same gun on `k_side_arm` and on `k_arm` differs only in its last part.

`railSlideLimit(rail)`: equals the rail's half length minus the claws' saddle half length; positive for every rail gun on `k_arm`, and on `k_large` for every type that fits the large carrier.

`railClawAnchor(box, rail, g)`:
- Affine in `g` on `[−L, L]`: equal steps of `g` give equal steps along `box.forward`.
- Constant beyond `±L`: `g = 2L` equals `g = L`.
- Lies `−hub_offset.up` below the rail's bottom-face centre line.
- Rigid: translating and rotating `box` moves the anchor by the same map.
- Independent of `box.half_extents`.

`railRestSlide(rail, side)`: `−L` for +1, `+L` for −1.

`railDrawnSlide`:
- Always in `[−L, L]`.
- Equal to the projection of the keyframe effector (`armForward` with `k_weapon_fire`) onto the rail centre line when that projection lies inside; clamped to the nearer end otherwise (construct a `held` box far forward to force the clamp).
- Unchanged by a `BodyMotion`; it has no motion parameter, so assert the documented formula only.

`armKeyframeDirections(k_weapon_fire, suit, side)`: equals the documented formula with `k_arm_weapon_fire_elevation_deg`. Side −1 negates the right components. Every direction is unit.

`railArmPose`, on hand-built boxes, every suit, both sides where valid. Equivalence classes:
- (a) `preferred` inside `I`: `slide == preferred`, `reached`, effector on `railClawAnchor(box, rail, preferred)` within 1e-6 mm.
- (b) `preferred` outside `I` with `I` non-empty: `slide` at the end of `I` nearer `preferred`; `reached`; `|a(slide) − R|` equals `l1 + l2` within tolerance unless that end is `±L`.
- (c) `I` empty (box translated several metres away): `reached` false; the chain is straight toward `a(slide)`; `|a(slide) − R|` is not larger than at `slide ± 1 mm` within `[−L, L]`.
- Always: `joint[0] == weaponArmRoot(...)`, segment lengths exact, `dot(joint[1] − R, n) >= 0` for the documented `n`.
- The half-space consequence: build a box whose rail plane has `R` strictly on its rail side, set β to the constant, and check it if the chosen β is 0. If β ≠ 0, test only the side-of-hint relation.
- Determinism: two calls give identical bits.
- Boundaries: `preferred` exactly at `min I` and `max I`; `preferred = ±L`.

`armPose` (`k_weapon`, `k_grapple`) and `carrierArmPoses` (large arm):
- At τ = 0, ¼, ½, ¾, 1 at pitch 0, every suit: the effector is on `railClawAnchor(B, rail, s)` for some `s` in `[−L, L]` whenever the documented `railArmPose` reports `reached`. This closes "Large-weapon-rail leftovers" (d).
- At τ = 0, `s == railRestSlide`; settled at pitch 0, `s == railDrawnSlide` when that lies in `I`.
- The A6 gun-clearance and A7 no-snap promises as written in the Doxygen, for the light railgun, the medium chaingun S in the arm slot, the heavy grapple, the heavy mortar and the heavy with `disc_launcher_m` on the large carrier. Use the τ sampling from the Doxygen; drive τ by `slots.switched_at`/`now` for the arm slot and the large arm, by `arm.charge_ns` for the grapple.
- Use loadouts the game accepts (`weaponFitsLoadout`).

`utilityGripperPose` / `carrierGripperPoses`:
- For `k_weapon`, `k_grapple` and a large arm with any gun: `grip == k_closed`, `count == 5`, `hub_center == arm effector`, and every part's axes equal the gun box's axes (`railClawPose` relations).
- For a grenade arm: still the three-finger gripper.

Smoke (through the entry points the app uses): a heavy with a mortar on the large carrier and `chaingun_s` in the arm slot (`arm.item = k_weapon`) switches to the arm slot. Over the 0.5 s draw (`k_arm_slot_draw_duration`):
- `armPose` stays a 2-segment chain with exact lengths.
- `utilityGripperPose` is the claws.
- `weaponPartPoses(armWeaponBoxPose(...), chaingun_s, 0, 0, 0, k_arm)` ends in a rail.
- The large arm keeps its claws on the hanging mortar's rail at the rest slide.
- `stepWorld` results equal those of the same inputs on `main` (kernel hash test).

Must not be tested:
- The values of `k_rail_arm_outward_deg`, `k_arm_weapon_fire_elevation_deg` and `k_weapon_rail_half_section`.
- Exact slide numbers per weapon, the measured reach tables, pixel output, and the private closed-form steps of the reach interval.
- Assert relations and the promises as stated.

## Playtest steps

Settings: `./play --host`, graphics `body_motion = on` (default), third-person port 1 (Z). Loadout screen: the arm item is "weapon" with the arm weapon named in each step, or "grapple". Draw the arm slot with F (`bind_throw` selects the arm weapon slot with a weapon arm); switch back with 1–4.

1. Light, arm weapon railgun. Press F, then 1, several times, and look from the side and from behind.
   - Correct: the railgun swings from the back to over the right shoulder as before. The arm's first segment turns from leaning back to leaning out to the right, the second from pointing back to pointing forward and up. The claws stay under the rail and slide along it. The arm never passes through the gun, never flips its elbow, never jerks.
   - Wrong: the elbow snaps across in one frame; a segment cuts through the railgun; the claws hang off the rail at level aim.
   - Over-corrected: the arm detours in a wide loop or swings out far beyond the right shoulder (D3: "no extra swing").
2. Medium, arm weapon pistol, then chaingun S. The same motion. The pistol shows a broad flat rail with no trigger grip under it, and the pistol in the side-arm slot (key 1) still has its trigger grip. Judge whether the 80 mm rail under the 48 mm pistol reads as a mounting plate (accepted) or as a defect (report it).
3. Heavy (off-centre roots), arm weapon railgun, and the default large weapon (mortar):
   - Draw each, at level aim, then while looking 30° down and 30° up.
   - Correct: both arms follow the same tilt, mirrored (the large arm to the left shoulder). The mortar's own motion looks exactly as before (D3). The large arm no longer cuts through the mortar or whips round. At 30° down the claws stay on the rail more often than before (the rail slide).
   - Wrong: the mortar path changed; the arm crosses the gun; a fast swing near the end of the draw.
4. Heavy with two medium guns (chaingun M and disc launcher M): equip the one on the large carrier. It rides on the large arm's claws with a rail and no trigger grip.
5. Any suit, arm item grapple: hold F (the charge), cast, release.
   - Correct: the launcher swings exactly as before (three legs). It has a rail and claws, and the arm follows without crossing the launcher or snapping.
   - Wrong: the launcher's path changed; the arm through the launcher.
6. First person, each suit with the arm railgun: draw it. The claws and arm do not cover more of the view than the old hand gripper did.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. A step that changes a contract updates or deletes the existing tests that pinned the old contract in the same commit. New tests come from the tester after step 3.

1. Modelling and the part API:
   - `carrierRidesRail`, carrier-aware `weaponTriggerBox`/`weaponRail` (the one-argument forms removed), `weaponGripHalfExtents(k_grapple)`, and the `rail_claw.hpp` static_assert.
   - `weaponPartPoses(..., carrier)`, `triggerGripPoint`'s carrier rule, and human_arm_pose's `c_class` argument.
   - Both renderers pass the carrier and draw the grapple through `weaponPartPoses`.
   - `carrier_arm_pose.cpp` calls `weaponRail(w, k_large)` and still uses its old targets. The large arm's smaller gun still aims at `triggerGripPoint`, now a point under a gun that shows a rail: visually wrong for one step, tests green.
   - `physics/weapon_pose.hpp` Doxygen.
   - After this step the arm-slot gun shows a rail under today's three-finger gripper.
2. Rail rule:
   - New `rail_arm.hpp` and `:rail_arm` with `railSlideLimit`, the moved `railClawAnchor(box, rail, g)` (its definition removed from `carrier_arm_pose.cpp`; `carrier_arm_pose.cpp`, `gripper_pose.hpp` and their tests call the new form), `railRestSlide`, `railDrawnSlide`, `railArmPose`, and `k_rail_arm_outward_deg` = 0.
   - BUILD deps for `:pose`, `:carrier_arm`, `:gripper`.
   - `k_weapon_fire` redefined with `k_arm_weapon_fire_elevation_deg`. The removed tilt constant and the tests that pinned the old keyframe are updated.
   - No caller uses `railArmPose` yet.
3. Switch the arms:
   - `armPose` (`k_weapon`, `k_grapple`) and the large arm in `carrierArmPoses` use `railArmPose`.
   - `utilityGripperPose` and `carrierGripperPoses` draw the claws for every rail gun.
   - Delete `weaponArmPose`, `weaponArmPoseAt`, `firingGripParameter` and `nearestGripParameter` and their tests.
   - Doxygen of `armPose`, `carrierArmPoses` and the grippers as in the API sketch, with the measured parts left as `<probe>` placeholders.
   - The tester starts here.
4. Probe and measurements: a throwaway probe (not committed) runs Design 6.
   - Set `k_rail_arm_outward_deg`, or stop and report.
   - Measure A5–A8 and fill in the Doxygen tables and promises.
   - Add the scene scripts below and shoot the pictures for the art critic.

Scene scripts (new; each runs the already-built `bazel-bin/tools/scene_viewer/scene_viewer`, `--size 1280x720`, out dir `generated/sv/weapon-arm-rails/<name>`):
- `rails_a_light_railgun_draw.sh`: `--suit light --arm-item weapon --weapons melee,pistol,chaingun_s,none,none,railgun --camera side --do "switch:5@0" --at 0,125,250,375,500,700`.
- `rails_b_medium_pistol_draw.sh`: `--suit medium --arm-item weapon --weapons melee,pistol,chaingun_s,disc_launcher_m,none,pistol --camera third --do "switch:5@0" --at 0,250,500,700`.
- `rails_c_heavy_both_arms.sh`: `--suit heavy --arm-item weapon --weapons melee,pistol,chaingun_m,disc_launcher_m,mortar,railgun --camera side --do "switch:1@0,switch:4@300,switch:5@1200" --at 250,400,500,600,1300,1450,1700,1900`.
- `rails_d_heavy_down.sh`: the same loadout, `--do "look:0,-30@0,switch:5@0" --at 0,250,500,700`, then a copy `rails_e_heavy_up.sh` with `look:0,30@0`.
- `rails_f_heavy_medium_on_large.sh`: `--suit heavy --weapons melee,pistol,chaingun_m,disc_launcher_m,none,none --camera side --do "switch:1@0,switch:3@300" --at 300,450,600,800`. Confirm with `carrierClass` that position 3 is the large carrier's slot. If it is position 2, switch to 2 instead.
- `rails_g_grapple.sh`: `--suit heavy --arm-item grapple --camera side --hud default --do "throw_hold:600@300" --at 300,450,550,700,900,1200`.

Parallel: disjoint from PLAN-thruster-housings' files, except `src/unbound/animation/BUILD.bazel`; whichever merges second resolves that BUILD file by hand. Not parallel with any plan touching `arm_rig.hpp`, `arm_pose.hpp`, `carrier_arm_pose.*`, `gripper_pose.hpp`, `weapon_motion.hpp` or `weapon_geometry.hpp`.

## Out of scope / follow-ups

- Spinning chaingun barrels on an arm-slot chaingun S (the arm draw passes spin 0).
- A gun path for the arm-slot draw that avoids the backpack and head the way the grapple's three legs do. D3 keeps the paths; if the art critic flags the arm-slot gun itself crossing the body, that is pre-existing and goes to ISSUES.
- Rails on the reload animations (backlog "add reload animations for all weapons").
- The stale `k_weapon_fire` sentence in `suit_geometry.hpp`'s `k_left_shoulder` derivation, for the comment sweep.

## Open questions

None. The value of β is a probe result with a stop condition (Design 6), not an open question.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`:rail_arm` sits between `:arm_rig` and `:pose`/`:carrier_arm`/`:gripper` in the same package; modelling gains no edge).
- [x] Simulation invariants hold: presentation only; `stepWorld`, fixed-point state and the kernel hash untouched (A10).
- [x] Acceptance criteria and test contract cover every "In" scope line (1: A1/A3; 2: A2/A3; 3: test contract rail_arm; 4: A5–A8; 5: A4; 6: keyframe test; 7: A12; 8: A11/A13).
- [x] Open questions empty.
