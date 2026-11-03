# PLAN-speed-lance-6-hold: both hands on the speed lance

Status: draft (needs its own planning session after `PLAN-speed-lance-5-visuals.md` lands)
Pair: normal (expected; `high` if the arm rules turn out to need a rewrite of the melee override)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance"; the developer's draft is quoted in the series' plan 4. Its hold part, verbatim:

> It is held under the left arm, held by the left hand and supported by the right hand, facing directly at the view direction but so that the tip is actually in the center in 3m distance (so that visuals are identical to physical hit zone).

Concept sources: guidance/unbound - weapons - public summary.csv row "melee weapons are mounted to left arm, always ready".
Owner of the plan: planner + developer.

Part 6 of 6. Series: 1 wire -> 2 row -> 3 rules -> 4 sim -> 5 visuals -> **6 hold** (this).

## Decisions taken with the developer (planning of plan 5)

- While the lance is out (`speedLanceOut(state)`, animation/weapon_progress.hpp), the current gun goes to its rest, as when the melee slot is current: `weaponBoxPoses` puts the current slot at `idleWeaponPose` (tube stow, forearm rest, large-arm hang). Both hands go to the lance: the left hand grips it ahead of the armpit, the right hand supports it farther forward across the body.
- Deploy and retract snap (no ease). The lance must sit on the hit zone from the commit tick; an eased retract needs a presentation field in `unbound/state` (a separate follow-up).
- The drawn lance is plan 5's `speedLancePose` (on `speedLanceAxis`); this plan moves arms and the gun, never the lance. If an arm cannot reach or clips, retuning `k_speed_lance_tuck_drop` (`unbound/modelling/weapon/speed_lance.hpp`) moves the sim's hit zone with it: say so in the plan and re-run the physics lance tests.

## Facts found so far

- Arms: `src/unbound/animation/human_arm_pose.hpp` `humanArmPoses` (about 115 dependents). Its "Melee" paragraph overrides the left arm after every other rule; a lance rule would override both arms after it (and over reload, laser, switch). With plan 5's swing suppression the melee override never runs for the lance.
- Checks: `animation/held_arm_model.hpp` (`heldArmReport`: arm clip and grip violations) and `tools/arm_layout` search the hold and steady tables; a new hold class or `HandHold` value may have to join them.
- Scene viewer: no melee key action (ISSUE 26-09-15-12 item (c)); `fire_hold` on the melee slot deploys only with no gun current. This plan adds `melee:<t>` and `melee_hold:<ms>@<t>` (`SceneAction::Kind`, `tools/scene_viewer/scene_script.hpp/.cpp`), so a deploy with a gun in hand can be photographed.
- First person: `SelfView` `med` draws `addFirstPersonArms`; the hands on the lance must stay out of the crosshair's neighbourhood.

## Open questions (for the planning session)

- Grip points along the shaft (distance from the butt) for the left grip and the right support, per suit; hand shapes (`k_fist` around the shaft, or a new `HandHold`).
- Which arm rules the lance overrides (reload, the wrist laser's pointed arm, a switch in progress) and how the heavy's large arm and the utility arm behave.
- Blast radius: whether the lance arm rule can live in a new leaf that `humanArmPoses` calls, so the edit to `human_arm_pose.hpp` stays small.
- The sidearm on the right forearm: drawn at its forearm rest while the right hand supports the lance?
