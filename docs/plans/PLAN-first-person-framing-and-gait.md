# PLAN-first-person-framing-and-gait: large guns out of the way in first person, legs that match the speed

Status: draft (cluster from the 10-28 playtest; needs its own planning session)
Pair: normal (expected; presentation only, no sim)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "mortar etc. take too much screen space when moving straight, can we move them back a bit?" and "animation of legs is comical (should be more in line with the actual moving speed, animation is like walking, doing a single step, but in game, you are practically always sprinting (also to the sides...))"
Concept sources: guidance/unbound - fluff.csv / movement.csv rows on animation (quote in the session).
Owner of the plan: planner + developer.

## Goal (draft)

In first person, the large weapons (mortar and the other big gravity weapons) leave the centre of the screen free while running straight. Third-person and remote bodies run with a stride whose cadence and length match their ground speed, sideways too, instead of a slow walking step.

## Facts found in planning

- First-person gun placement follows the hold table (`suit/hold_table.hpp`, `holdAt`) and the look rig (`kinematics/look_rig.hpp`); the renderer adds per-agent body motion (`animation/body_motion_drive.hpp`: bend, crouch, lean, stride, foot lift; config `body_motion`). "When moving straight" suggests the lean or bend brings the gun into view. Sim-visible geometry (muzzle, eye) lives in `//unbound/modelling` and changes the kernel hash; a presentation-only offset must not move the sim muzzle.
- The large carrier's view and claws: issue low-26-10-18-10; first-person polish: low-26-09-07-00.
- Legs: `body_motion_drive` stride; issues low-26-10-01-12 (body animation taste), low-26-10-01-11 (body motion promise failures), low-26-09-30-20 (animation test layout).

## Open questions

- Which weapons exactly (mortar, large chaingun, grenade launcher L, boom blaster)? Which suit? Screenshots at 1280x720 and 1920x1080 running straight.
- Move the gun back (toward the body) in first person only, or for every view?
- Gait: a run cycle with speed-driven cadence and stride length, a strafe cycle, and what happens at skiing speeds (legs together on the board?).
