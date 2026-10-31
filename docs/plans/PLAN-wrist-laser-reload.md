# PLAN-wrist-laser-reload: the wrist laser during a reload

Status: draft (needs its own planning session)
Pair: normal (expected)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "when reloading shotgun with activated wrist laser, the laser goes front still"
Concept sources: guidance/unbound - loadout.csv and guidance/unbound - gunplay.csv rows on the wrist laser and reloads (quote in the session).
Owner of the plan: planner + developer.

## Goal (draft)

The wrist laser keeps pointing where the player aims while the left hand works a reload.

## Facts found in planning

- The beam is drawn from a stud on the left hand's back, from its front (`wristAnchoredBeam`, STATUS "Rendering 3D"). The reload moves the left hand, so the beam follows the hand, not the aim.
- The sim's laser ray starts at the eye (`eyePoint`), so this is presentation only.
- The left hand works the side-arm shotgun's and pistol's reloads (`reloadMotion`, `animation/weapon_progress.hpp`; `humanArmPoses`, `animation/human_arm_pose.hpp`). After `PLAN-arm-slot-weapons.md` both happen only on the side-arm slot.
- Hold cases already measure the arms with the laser shown (`heldCases`), but only settled, with no reload running.

## Open questions

- During a reload with the laser on: freeze the beam on the aim, hide it, or keep the stud's direction locked to the aim while the hand moves?
- Is "laser goes front" also seen with the pistol's magazine reload, or only with the shotgun?
