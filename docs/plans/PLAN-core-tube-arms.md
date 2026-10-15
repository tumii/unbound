# PLAN-core-tube-arms: the CORE-style aux arms as flexible, extensible tubes, one right/left pair per stow slot, with the rear-grab hand-over and the mirrored retrieval through the human left hand

Status: ready
High pair: no
Backlog source: docs/backlog/intervention.md, item 7 ("the aux arm refactor was REALLY bad (the links are FAR to long, the idea was to have a chain of SMALL links (like 3x8cm)). For now, let's implement the arm of the still generic model with the CORE style (instead of the DEEP mechanical style). The CORE style are extensible, flexible tubes."), its hand-over and retrieval procedure (quoted under Decisions) and "the utility arm should never be considered in the way since it can simply lift for the handover procedure".
Concept sources: `guidance/unbound - fluff.csv` and `docs/art/` (the core faction: "flowing and octopus-like"); `guidance/unbound - loadout.csv` (stow slots per suit). Deviations touching these rows: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Plan 4 of 4 of the modelling intervention; runs after PLAN-hold-aim-fire, whose hold table gives the grip and the aim pose at the end of every equip and the start of every unequip.

## Goal

The carrier pairs (five flat links of 190-300 mm per member) read as long mechanical sticks and clip the pack. The developer wants the generic model's aux arms in the CORE style: flexible, extensible tubes rooted on the backpack's sides, flat enough at the base to sit between body and gun, curling into a U around the stowed gun at rest. A switch hands the incoming gun over by its rear on a short circling path that clears the main thrusters, and the right hand takes it by the grip. The outgoing gun goes back through the human left hand to the left tube on the mirrored path. The tube-held part takes a third of the switch and the hand-held part two thirds, so the hand-over point reads clearly. This replaces the superseded PLAN-weapon-handover and PLAN-link-mesh, and the pair parts of PLAN-arm-actions.

## Scope

- In:
  - Remove the carrier pairs: geometry (`CarrierPairLayout`, `LinkSection`, the small/medium parts of `derivedCarrierPair`/`derivedCarrierArms`, `k_carrier_pair_*`, `k_carrier_standoff_count` in `unbound/modelling/suit/suit_geometry.hpp` ~l.203-315), `src/unbound/animation/carrier_arm_pose.*`, `carrier_layout.*`, `carrier_rest_clearance_test.cc`, the pair search in `tools/arm_layout` (`pair_search.cpp`, `carrier_search_test.cc`), the small/medium pair draw in `render` (`addCarrierArms`), the pair scene scripts in `tools/scene_viewer/scenes/` (developer: remove).
  - One right and one left tube per stow slot: light small; medium small and medium; heavy small and medium. The heavy's large shoulder carrier stays as it is.
  - Stow pose: small and medium guns lie on their stow pointing backwards, grip to the right, held by both tubes (right tube at the gun's rear, left tube at its front).
  - Switch motion inside the 150 ms switch: incoming gun stow -> swing -> tilt -> right hand-over point -> right hand -> aim; outgoing gun aim -> tilted left in front -> human left hand -> left hand-over point -> left tube -> stow; the two overlap on a fixed timeline: incoming stow -> hand-over 50 ms, hand-over -> aim 100 ms; outgoing aim -> left hand-over 100 ms, left hand-over -> stow 50 ms.
  - The utility arm lifts while a tube leg is active.
  - Tube draw in every suit model; armour colour with three glowing stripes in the body colour.
  - A search (`tools/arm_layout --tubes`) for the swing keys and hand-over points, with the gun's clearance against the body and the main thrusters promised along the whole path.
- Out (non-goals and follow-ups):
  - Cutting the thrusters while a gun passes (the developer: "a non-issue now").
  - Side arm (not stowed on the back; PLAN-sidearm-snap, parked), large guns (shoulder carrier), arm-slot guns (utility arm), melee: their switch motions are unchanged.
  - DEEP-style arms; tube clearance as a promise (tubes are measured; the gun is promised).
  - Any sim change: the switch stays 150 ms and nothing here is serialized.

## Decisions (developer, 2026-10-14)

- One tube per slot side; a stowed gun is held by its tubes.
- 150 ms switch, no sim change.
- Hand-over (quoted): "weapon lies grip back on the stow; weapon is taken from aux arm at the weapons rear (not the handhold, that needs to be free for the arm to take over); weapon is rotated more or less around a body-relative point in space such that the gun first points backwards, grip upwards (swing out around point and rotate around its forwards axis). The point in space moves slightly moving outwards to the right during this. Then the weapon is tilted, around roughly that holding point to point downwards into the handover position. This means, the attachment point between weapon and aux arm does a small circling motion around the waist and downwards. The gun itself clears the main thrusters at all times and the reach of the aux arms does not really need to be very large." Heavy: "the handover will move the gun between [the waist thruster] and the main thrusters." Medium slot: "very similar, with the difference that more height needs to be overcome, but the handover positions shall be the same."
- Retrieval: the human left arm takes the gun over in front of the body and passes it to the left tube at the left hand-over point, the left-side mirror of the right hand-over point with the barrel up instead of down; the left tube attaches at the gun's front and swings it to the stow on the mirrored path. The medium stow uses the light's orientation (pointing backwards, grip right).
- The two guns of a switch overlap: the right hand first passes the outgoing gun to the left hand in front of the body, then moves to the right hand-over point and arrives when the right tube brings the incoming gun there.
- Timing (developer: no particular focus on the legs' speeds, fine-tuned later): the tube-held part is twice as fast as the hand-held part. Incoming gun: stow -> right hand-over 50 ms, right hand-over -> aim 100 ms. Outgoing gun: aim -> left hand-over 100 ms, left hand-over -> stow 50 ms. Within that the plan decides (Design).
- Tubes: radius decided by the coder (planner's guide: 14/16/18 mm light/medium/heavy, flattened 2:1 at the base); armour colour with three glowing stripes in the body colour (`player_color`) running along the tube; a tube may stretch up to 10 times its rest length.
- Clearance: promised for the gun against the body and the main thrusters along every path; measured for the tubes. The heavy's waist thrusters: the path should pass between them and the main thrusters; if no such path exists, crossing a waist thruster is accepted and reported (the developer expects a solution).
- Keep the search cheap (developer: brute searches have cost whole budgets; simple human guidance solved the same problems in minutes): hand-authored keys first, a bounded local refinement, stop and show pictures rather than widen it.
- The old pair scene scripts and pictures are removed.

## Current state

- Carrier pairs: geometry `unbound/modelling/suit/suit_geometry.hpp` (`CarrierPairLayout` ~l.203, `LinkSection` ~l.216, small 20x10 / medium 26x12 mm sections, 5 links, rows light 5x190, medium 5x220 / 5x300, heavy 5x260 / 5x300); poses `src/unbound/animation/carrier_arm_pose.hpp` (`CarrierArmPose`, `carrierArmPoses`, `carrierPairFoldsUp`); clearance measured (`carrier_layout.hpp`, issue low-26-10-12-09).
- Stow and switch: `src/unbound/animation/handover_pose.hpp` (`SwingKey {k_stow, k_hand_over, k_hand_back}`, `swingKeyframeAt` ~l.75, `swingKeyframe` ~l.260, `unequipSwingPose` ~l.293); small stow across the lower pack pointing left at `stow_floor_up + radius + k_stow_gap` (5 mm), medium across the upper pack pointing right at `backpack_top - k_medium_stow_drop` (`suit_geometry.hpp:280`); hand-over beside the right hip (`derivedHandover`, `suit_geometry.hpp:350`, keys light 0/100, medium 50/0, heavy 100/100). Switch boxes: `weaponBoxPoses` (`animation/weapon_motion.hpp:682`; progress `slotSwitchProgress`, `slotStowProgress`); `PlayerState::slots.previous`/`current`/`switched_at` (`physics/state.hpp` ~l.195-199). Hands: `humanArmPoses` (`animation/human_arm_pose.hpp:1308`).
- Pack and thrusters: `derivedStowFloor` (`suit_geometry.hpp` ~l.481), `derivedThrusterLayout` (`thruster_placement.hpp:225`), orb radius 40 mm; roles light main_lower + shoulder, medium + main_upper + foot_rear, heavy all eight (incl. the waist pair).
- Draw: `render/entity_effects.hpp` (`addCarrierArms`; palettes `mannequinPalette(armor_color, body_color)`, `suitMeshPalette(armor_color, body_color, effect_color)` ~l.284), mesh helpers in `render:arm_mesh`.
- PLAN-hold-aim-fire (merged before this plan): `suit::holdAt`, `weaponGripPoint`, `heldGunMuzzleAnchor`; the aim pose of every gun at every pitch.
- Issues this plan closes (the coder deletes each file and every link): low-26-10-12-09 (carrier pair clearance measured), nit-26-10-13-01 (pair scene scripts start slot), low-26-10-12-08 (pair-switch hand snap); any other issue file whose only subject is the carrier pairs (`grep -l -i 'carrier pair\|carrier arm\|link' docs/issues/*`, read each): delete when it names only pair code that this plan removes, else trim.

## Design

### Geometry data (`//unbound/modelling/suit:tube_arms`, new)

- `StowSlot { k_small, k_medium }`, `TubeSide { k_right, k_left }`.
- `TubeArmGeometry` per suit x slot x side (nullopt where the suit lacks the slot: light medium): `base` (body frame: the pack side, between body and gun), `base_tangent` (`DirectionMilli`, along the pack side), `radius` (mm), `base_flatten` (the base section's width : depth, 2:1).
- Gun keys per suit x slot, in the body frame (origin feet, heading = view yaw, axes right/forward/up), each a `GunKey { FrameOffsetMm anchor; DirectionMilli forward; DirectionMilli up; }` for the gun's muzzle anchor and axes:
  - `stow`: pointing backwards (forward = -forward), grip to the right (up = +right), small on the lower pack, medium on the upper pack (heights as today's stows);
  - `swing`: pointing backwards, grip up, swung out to the right around the circling point;
  - `hand_over` (right): pointing down, grip back; the same point for small and medium of one suit;
  - `take_over` (front): in front of the chest, pointing left, the human left hand at its frontal upper point;
  - `hand_back` (left): the mirror of `hand_over` across the body's mid-plane with the barrel up, grip back;
  - `swing_back`: the mirror of `swing`.
- Attach points on the gun (weapon frame, from `weapon_geometry`): `rear_attach` (the gun's rear end centre) for the right tube, `front_attach` (behind the muzzle, on the barrel's top) for the left tube. The grip (`weaponGripPoint`) stays free for the hand.
- Rows generated by `tools/arm_layout --tubes` (below) and checked in; `derivedHandover` and `HandoverKey` are replaced by the `hand_over` key.

### Paths and timing (`//src/unbound/animation:tube_switch`, new)

- Incoming path: `stow -> swing -> hand_over` held by the right tube (tube legs), then `hand_over -> aim` held by the right hand (human leg; `aim` = PLAN-hold-aim-fire's held pose at the current pitch).
- Outgoing path: `aim -> take_over` held by the right hand, `take_over -> hand_back` held by the left hand (human legs), `hand_back -> swing_back -> stow` held by the left tube (tube legs).
- Between keys the anchor follows a Catmull-Rom spline through the path's keys (end tangents along the first and last leg), the axes slerp; the attachment point between gun and tube therefore circles around the waist as the draft describes.
- Timeline of a switch, as fractions of its duration `D` (150 ms for every tube-stowed slot; the values below are for 150 ms):
  - incoming gun: right tube `stow -> swing -> hand_over` over [0, 1/3] (0-50 ms); right hand `hand_over -> aim` over [1/3, 1] (50-150 ms);
  - outgoing gun: right hand `aim -> take_over` over [0, 2/15] (0-20 ms); left hand `take_over -> hand_back` over [2/15, 2/3] (20-100 ms); left tube `hand_back -> swing_back -> stow` over [2/3, 1] (100-150 ms);
  - right hand: carries the outgoing gun until 2/15, moves empty to `hand_over` over [2/15, 1/3], arriving with the incoming gun at 1/3, carries it to the aim until 1.
- Within each leg the anchor moves at uniform speed along its spline arc length (no further speed rule; the fractions are tuning constants in `tube_switch.hpp`, `k_tube_in_end` 1/3, `k_take_over_end` 2/15, `k_hand_back_end` 2/3).
- Single-gun switches: from or to an empty slot, melee, the side arm, a large or an arm gun: only the tube gun's path runs on the same timeline (incoming: tube 0-1/3, hand 1/3-1; outgoing: right hand 0-2/15, left hand to 2/3, tube to 1); the other gun keeps today's motion.
- A switch interrupted by another switch starts the new paths from the current poses (the current pose is the first key).

### Utility arm

- While any tube leg is active, `armPose` blends to a new keyframe `ArmKeyframe::k_switch_lift` (up and out over the right shoulder, clear of the right hand-over point and the swing) over the first 20 % of `D` and back over the last 20 %; it never holds the switch. A throw or ready already in progress wins (the lift is skipped).

### Tube pose and draw

- Each tube is a cubic Bézier from `base` (tangent `base_tangent`) to its attachment point on the gun (tangent along the gun's axis there) while attached, or to its rest point (the U around the pack side, a stored `rest_end` key) while free; the tube's length is the curve's (up to 10 times the rest length; no length constraint is enforced below that).
- `capsule` and `body` models: a chain of 16 capsules of `radius` in the armour colour. `mesh`: a swept tube of 16 rings x 12 sides, base section flattened, armour colour, three longitudinal stripes 120 deg apart, one ring-side wide each, emissive in the body colour (`player_color`), so the glow pass picks them up.
- The renderer draws tubes for every agent in 3D; the 2D backend draws none (as the pairs today).

### Search (`tools/arm_layout --tubes`)

- Cheap, seeded by hand, bounded (the same rule as PLAN-hold-aim-fire's hold search): the coder first writes every key by hand from the draft's description and the pack and thruster geometry, checked in the scene viewer's free camera; the search then only nudges them (coordinate descent, 10 mm / 2 deg steps shrinking to 1 mm / 0.25 deg), at most 30 s per suit and slot, 5 minutes in all; no grid, restarts or random sampling; a key that does not converge keeps its best value with the residual reported; if a suit has no clear path, the coder stops and shows pictures to the developer.
- Per suit and slot: refines `swing`, `hand_over` (shared by small and medium of a suit), `take_over`, `hand_back` (its mirror), the tube bases and rest ends. Constraints: the gun box (inflated by 5 mm) does not intersect `buildCoreBody` or any main thruster orb along every path sampled every 2 ms of `D` at pitch 0; the heavy's incoming path passes between the waist and the main thrusters if the refinement finds it, else a waist-thruster crossing is reported and accepted; the right hand reaches `hand_over` and the left hand reaches `take_over` and `hand_back` within `k_hold_reach_fraction`; the left hand's grip on the gun at `take_over` is at its frontal upper point. Objective: minimise the total path length. Output: rows and a report (path length per leg, minimum clearance per sample, tube max stretch).

### Numbers

- 150 ms (`slot_switch_duration`), the 50/100 ms splits, 10x stretch, 2:1 base, three stripes, armour/body colours: developer decisions (2026-10-14).
- 16 segments / 16 x 12 rings: an engineering choice for a smooth curve at 1280x720 within the entity draw budget.
- 2 ms clearance sampling: a fifth of the 10 ms tick.
- 20 ms for the right-to-left hand pass (2/15 of the switch): an engineering choice that leaves the right hand 30 ms to reach the right hand-over point by 50 ms.
- 5 mm gun inflation: the stow gap `k_stow_gap`.
- 20 % lift blend: an engineering choice (the lift must be up before the first tube leg reaches the right flank).

### Public API sketch

```cpp
// unbound/modelling/suit/tube_arms.hpp
namespace unbound::suit {

enum class StowSlot : U8 { k_small, k_medium };
enum class TubeSide : U8 { k_right, k_left };

/// \brief A tube's root on the pack and its section.
struct TubeArmGeometry {
    FrameOffsetMm base;            ///< body frame: origin feet, axes right/forward/up of the heading
    DirectionMilli base_tangent;   ///< the tube leaves the pack along this
    MilliMeterI32 radius;
    FrameOffsetMm rest_end;        ///< the free tube's end (its U around the pack side)
};

/// \brief The tube of `suit`'s `slot` on `side`; nullopt when the suit has no such stow slot.
[[nodiscard]] constexpr std::optional<TubeArmGeometry> tubeArm(SuitType suit, StowSlot slot,
                                                               TubeSide side);

/// \brief A gun's muzzle anchor and axes in the body frame.
struct GunKey { FrameOffsetMm anchor; DirectionMilli forward; DirectionMilli up; };

/// \brief The keys of a stowed gun's paths.
struct TubeSwitchKeys { GunKey stow, swing, hand_over, take_over, hand_back, swing_back; };

/// \brief The keys of `suit`'s `slot`; nullopt when the suit has no such stow slot.
/// \detail hand_over is equal for both slots of a suit; hand_back mirrors hand_over across the
///   body's mid-plane (right component negated) with forward negated; swing_back mirrors swing.
[[nodiscard]] constexpr std::optional<TubeSwitchKeys> tubeSwitchKeys(SuitType suit, StowSlot slot);

}  // namespace unbound::suit
```

```cpp
// src/unbound/animation/tube_switch.hpp
namespace unbound::animation {

/// \brief Who holds a gun on a switch leg.
enum class Holder : U8 { k_right_tube, k_right_hand, k_left_hand, k_left_tube };

/// \brief A gun on its switch path at one instant.
struct SwitchGunPose { WeaponBoxPose box; Holder holder; };

/// \brief The two guns of a switch in progress at `now`.
struct TubeSwitchPoses {
    std::optional<SwitchGunPose> incoming;   ///< the slot switched to, while still on its path
    std::optional<SwitchGunPose> outgoing;   ///< the slot switched from, while still on its path
};

/// \brief Switch timeline fractions (tuning constants; see the plan's Design).
inline constexpr double k_take_over_end = 2.0 / 15.0;  ///< right hand hands the outgoing gun over
inline constexpr double k_tube_in_end = 1.0 / 3.0;     ///< incoming gun reaches the right hand
inline constexpr double k_hand_back_end = 2.0 / 3.0;   ///< outgoing gun reaches the left tube

/// \brief The tube-switch poses of `state` at `now` for `aim`.
/// \detail Only guns stowed by tubes (small and medium carrier slots) get a path; a switch with
///   none of them returns both empty. Progress p = (now - switched_at) / D with D the switch
///   duration of the destination (unbound/game/loadout.hpp slotSwitchDuration); p >= 1 or no
///   switch: both empty (the incoming gun is held, the outgoing stowed). The legs follow the
///   timeline: incoming tube [0, k_tube_in_end], right hand [k_tube_in_end, 1]; outgoing right hand
///   [0, k_take_over_end], left hand [k_take_over_end, k_hand_back_end], left tube
///   [k_hand_back_end, 1]; uniform speed along each leg's spline arc length. Along a leg the anchor follows the
///   Catmull-Rom spline through the path keys and the axes slerp; the box's holder is the leg's.
///   The incoming gun reaches the right hand-over key exactly when the right hand does (at
///   k_tube_in_end), and its pose at p = 1 is the held pose (heldGunMuzzleAnchor) at aim's pitch.
/// \pre aim.frame unit; slots valid.
[[nodiscard]] TubeSwitchPoses tubeSwitchPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now);

/// \brief One drawn tube: Bezier control points in world mm, the radius, and the side.
struct TubeCurve { std::array<Vec3<double>, 4> control_mm; double radius_mm; suit::TubeSide side; };

/// \brief The tubes of `state` at `now`: attached ones end on their gun's attach point (right tube
///   at the gun's rear, left tube at its front), free ones at their rest end.
/// \detail A stowed gun has both its tubes attached; during a switch a tube is attached exactly
///   while its gun's holder is that tube.
[[nodiscard]] std::vector<TubeCurve> tubeCurves(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now);

}  // namespace unbound::animation
```

## Acceptance criteria

For every suit, both stow slots it has, every pair of guns that can occupy the switched slots (including empty, side arm, large and arm on the other end), at pitch -60, 0 and +60:

1. Every switch runs inside 150 ms; at its end the incoming gun is in the right hand at the held pose and the outgoing gun on its stow, both tubes attached.
2. Continuity: no gun anchor or tube end jumps more than 20 mm between 1 ms samples; holders change only at keys.
3. During each leg the holder is on its point: the hand on the grip (`weaponGripPoint`), the right tube on the rear attach, the left tube on the front attach, within 1 mm.
4. Timeline: at 150 ms the incoming gun reaches the right hand-over key at 50 ms (within 1 ms) and the aim at 150 ms; the outgoing gun is in the left hand from 20 ms, at the left hand-over key at 100 ms and on its stow at 150 ms.
5. The incoming gun reaches the right hand-over key at the same instant as the right hand (within 1 ms).
6. The gun box inflated by 5 mm never meets `buildCoreBody` or a main thruster orb (pitch 0, every 2 ms); a heavy waist-thruster crossing is either absent or listed as an accepted residual in the tube table's header and asserted at its listed depth; the tube clearance is reported, not asserted.
7. The utility arm is in its lift whenever a tube leg is active and the arm is not throwing or readying.
8. The small and medium hand-over keys of each suit are identical; `hand_back` mirrors `hand_over` with the barrel up.
9. No carrier-pair code, data, draw, search, test or scene script remains; `grep -rn 'CarrierPair\|carrierArmPoses\|LinkSection' src unbound tools` finds nothing.
10. Tubes draw in all three suit models; in mesh mode with three body-colour emissive stripes on the armour colour.
11. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` pass; the kernel hash is unchanged.

## Test contract

- `tubeArm` / `tubeSwitchKeys`: nullopt exactly for the light's medium slot; `hand_over` shared per suit; `hand_back` and `swing_back` the documented mirrors; every `DirectionMilli` unit within 1/1000; stow keys point backwards with the grip right.
- `tubeSwitchPoses`: no switch or p >= 1 -> both empty; p = 0 -> outgoing at the held pose, incoming at its stow; the holder sequence of each gun over p at the timeline fractions; arrival at `hand_over` at `k_tube_in_end`; continuity (criterion 2) and the timeline (criterion 4) over 1 ms samples; uniform speed within a leg (equal arc length per equal time, within 5 %); single-gun switches (empty, side arm, large, arm on the other end) run only the tube gun's path; an interrupted switch starts from the current pose (no jump).
- `tubeCurves`: one curve per tube of the suit; attached tubes end on the attach points (criterion 3); free tubes end on `rest_end`; control points finite.
- Matrix tests for criteria 1-8 over suits x slots x gun pairs x pitches; criterion 6 at pitch 0.
- Smoke: a scene-runner test that scripts `switch:1@0`, `switch:2@500`, `switch:1@1000` on a medium and checks the poses' holder sequence and the end poses.
- Do not test: Bezier tangent magnitudes, mesh vertex counts, colours' exact values, the search's internals.

## Playtest steps

- P-ARM: `./play`, medium with two stowed guns, F5 debug spectate, freelook around yourself, switch back and forth (and in slow motion via a recorded replay at 25 %): the incoming gun leaves its stow by the rear, swings out to the right, tilts down beside the right hip, the right hand takes it and brings it up; the outgoing gun goes to the left hand in front of the chest, then to the left tube beside the left hip, then back to its stow. The tubes curl around the pack at rest. Wrong: a gun passing through a thruster or the body, a jump in the motion, the hand-over point not readable in slow motion. Over-corrected: a switch that visibly lasts longer than before.
- P-ARM: heavy: the incoming gun passes between the waist thrusters and the main thrusters (or, if the merge summary lists a waist-thruster residual, crosses it only there).

## Sequencing

1. `tube_arms` data types and provisional rows (stow keys from today's stow heights, hand_over from `derivedHandover`); tests on the relations.
2. Hand-authored keys for every suit and slot (free-camera pictures); then `tools/arm_layout --tubes` refinement within its budget + report; paste the rows and any residual.
3. `animation/tube_switch` (`tubeSwitchPoses`, `tubeCurves`) + tests.
4. Switch the presentation to it: `weaponBoxPoses` and `humanArmPoses` read `tubeSwitchPoses` for tube-stowed slots; `armPose` gains `k_switch_lift`.
5. Draw tubes (`render`: capsule chain, swept mesh with stripes); remove `addCarrierArms`' pair path.
6. Remove the carrier pairs (geometry, poses, layout, tests, search, scene scripts); delete the closed issue files and links.
Steps 1-3 build on each other; 4-6 in order. Must start after PLAN-hold-aim-fire has merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`//unbound/modelling` data, `animation:tube_switch` reads physics, modelling and game; render reads animation as today).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
