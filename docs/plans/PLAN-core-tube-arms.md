# PLAN-core-tube-arms: the CORE-style aux arms as flexible, extensible tubes, one right/left pair per stow slot, with the rear-grab hand-over and the mirrored retrieval

Status: draft (decisions of 2026-10-14 recorded below; open questions at the end; the API sketch and test contract are written when they are answered and PLAN-hold-aim-fire has fixed the hand-over grip points)
High pair: no
Backlog source: docs/backlog/intervention.md, item 7 ("the aux arm refactor was REALLY bad (the links are FAR to long ...). For now, let's implement the arm of the still generic model with the CORE style ... extensible, flexible tubes"), with its hand-over and retrieval procedure, quoted in Design.
Concept sources: `docs/art/` core design language and `guidance/unbound - fluff.csv` (the core faction: "flowing and octopus-like"); `guidance/unbound - loadout.csv` (stow slots per suit). Deviations touching these rows: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Plan 4 of 4 of the modelling intervention; runs after PLAN-hold-aim-fire (the hand-over position is where that plan's hold puts the right hand's grip at the switch).

## Goal

The carrier pairs (five flat links of 190-300 mm per member) read as long mechanical sticks and clip the pack; the developer wants the aux arms of the still-generic model in the CORE style: flexible, extensible tubes rooted on the backpack's sides, so flat that their base sits between the body and the gun, curling into a U around the stowed gun while idle. A switch hands the gun over by its rear on a short circling path that clears the main thrusters, the right hand takes it by the grip; the retrieval is the mirror on the left. This replaces PLAN-weapon-handover, PLAN-arm-actions' pair parts and PLAN-link-mesh.

## Scope

- In:
  - Remove the carrier pairs: `CarrierPairLayout`, `LinkSection`, `derivedCarrierPair`/`derivedCarrierArms`'s small/medium parts (`unbound/modelling/suit/suit_geometry.hpp` ~l.203-315), `animation/carrier_arm_pose.*`, `animation/carrier_layout.*`, their tests and searches (`tools/arm_layout` pair search), the pair draw in `render` (`addCarrierArms` small/medium), their scene scripts.
  - Add one right and one left tube per stow slot (light: small; medium: small and medium; heavy: small and medium): base on the backpack side, a flexible extensible tube whose length and curve follow the attachment point.
  - Stow orientation: the small and the medium gun lie grip back on their stow, pointing backwards, grip to the right (the medium uses the light's orientation).
  - Hand-over (equip) and retrieval (unequip) paths for the gun and the tube ends, within the 150 ms switch.
  - The tube draw (all three suit models: a capsule chain in capsule/body, a swept tube mesh in mesh), at zero motion and with `BodyMotion`.
  - The utility arm lifts out of the way during a switch.
- Out (non-goals and follow-ups):
  - The heavy's large shoulder carrier (L guns) stays as it is (decision: L guns keep the shoulder carrier).
  - Cutting the thrusters while a gun passes (the developer: "a non-issue now").
  - The DEEP faction's mechanical arms; per-faction arm styles.
  - The side arm (it is not stowed on the back; PLAN-sidearm-snap is parked).

## Decisions (developer, 2026-10-14)

- **One tube per slot side**: each stow slot has its own right tube (hands its gun over) and left tube (takes it back). Light 2 tubes, medium 4, heavy 4 (L stays on the shoulder carrier). A stowed gun is held by its tubes.
- **The switch stays 150 ms.** The whole path (rear grab, swing, tilt, hand-over) runs within it; it is readable in slow motion and the scene viewer, a quick swing in play. No sim change.
- **The procedure** (draft, quoted):
  - Hand-over: "weapon lies grip back on the stow; weapon is taken from aux arm at the weapons rear (not the handhold, that needs to be free for the arm to take over); weapon is rotated more or less around a body-relative point in space such that the gun first points backwards, grip upwards (swing out around point and rotate around its forwards axis). The point in space moves slightly moving outwards to the right during this. Then the weapon is tilted, around roughly that holding point to point downwards into the handover position. This means, the attachment point between weapon and aux arm does a small circling motion around the waist and downwards. The gun itself clears the main thrusters at all times and the reach of the aux arms does not really need to be very large."
  - Heavy: "the handover will move the gun between [the waist thruster] and the main thrusters."
  - Medium slot: "very similar, with the difference that more height needs to be overcome, but the handover positions shall be the same."
  - Retrieval: "weapon is tilted to point left; left arm takes weapon at a frontal upper point, and swings it around so it is at a mirrored handover position, on the left, pointing up, grip pointing back; the left aux arm attaches to the weapons front and swings it around to the stow position. The trajectory is practically mirrored from the handover movement."
  - "the utility arm should never be considered in the way since it can simply lift for the handover procedure".
  - Tubes: "flexible, extensible tubes that have their base at the 'backpack's' sides (they are so flat that their base can be between the body and the gun), while stowed, they may reach around, more or less forming a U shape."

## Current state

- Carrier pairs: geometry in `unbound/modelling/suit/suit_geometry.hpp` (`CarrierPairLayout` ~l.203, `LinkSection` ~l.216: small 20x10 mm, medium 26x12 mm, `k_carrier_pair_max_segments` 5, pair rows light 5x190, medium 5x220 / 5x300, heavy 5x260 / 5x300); poses `src/unbound/animation/carrier_arm_pose.hpp` (`carrierArmPoses`, `carrierPairFoldsUp`); clearance measured, not promised (`carrier_layout.hpp`, issue low-26-10-12-09).
- Stow and switch: `animation/handover_pose.hpp` (`SwingKey`, `swingKeyframeAt`, `swingKeyframe`); small stow across the lower pack pointing left, medium across the upper pack pointing right; hand-over beside the right hip (`derivedHandover`, `suit_geometry.hpp` ~l.350); equip/unequip blends in `weapon_motion.hpp` (`weaponBoxPoses` ~l.681, `unequipSwingPose` ~l.293).
- Pack and thrusters: `derivedStowFloor` (`suit_geometry.hpp` ~l.481), `derivedThrusterLayout` (`thruster_placement.hpp:225`), orb radius 40 mm; heavy has the waist thrusters.
- Plans replaced: PLAN-weapon-handover (superseded, its worktree abandoned), PLAN-link-mesh (superseded), PLAN-arm-actions (superseded).

## Open questions

1. Tube section and look: radius per suit (recommendation: 14/16/18 mm light/medium/heavy, flattened 2:1 at the base so it fits between body and gun), colour (recommendation: the suit's effect colour at low saturation, a glowing tip ring where it grips), and whether a tube may stretch beyond its rest length during the swing (recommendation: up to 1.5x).
2. Timing inside 150 ms: recommendation equip = rear grab and swing 0-60 %, tilt down 60-85 %, hand on the grip and tube release 85-100 %; unequip mirrored. Agree, or a different split?
3. Clearance: promise (tests assert no tube or gun clip with the body and thrusters along the whole path, every suit) or measure (report residuals, as the pairs do today)? Recommendation: promise for the gun against the main thrusters and the body (the draft's "clears the main thrusters at all times"), measure for the tubes.
4. The retrieval's "left arm" is the human left arm (it takes the gun at a frontal upper point and swings it to the mirrored position)? Then the left hand is busy for part of every unequip; confirm.
5. Do the scene scripts and pictures of the old pairs get deleted (recommendation: yes, replaced by tube scenes per suit and slot).

## Ready checklist (planner)

- [ ] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [ ] Every number has a source.
- [ ] No new dependency edge violates MAP.md; no include cycle.
- [ ] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [ ] Acceptance criteria and test contract cover every "In" scope line.
- [ ] Open questions empty.
