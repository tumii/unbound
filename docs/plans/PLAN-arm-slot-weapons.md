# PLAN-arm-slot-weapons: arm-slot ball launcher, shotgun reload hand and the wrist laser during reloads

Status: draft (cluster from the 10-28 playtest; needs its own planning session)
Pair: normal (expected; the ball launcher item may touch the sim)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "ball launcher ball gets stuck on self on arm slot", "shotgun on arm slot reloads with left arm (very strange animation)", "when reloading shotgun with activated wrist laser, the laser goes front still"
Concept sources: guidance/unbound - loadout.csv and guidance/unbound - gunplay.csv rows on arm weapons and reloads (quote in the session).
Owner of the plan: planner + developer.

## Goal (draft)

Guns carried on the utility arm behave and look right. An arm-slot ball launcher's ball leaves the shooter instead of sticking to them. An arm-slot shotgun reloads with a believable motion. The wrist laser keeps pointing where the player aims while the left hand works a reload.

## Facts found in planning

- Ball stuck on self: a sim question first. Rounds leave `heldGunMuzzleAnchor` (`kinematics/weapon_pose.hpp`); the arm gun is held at the rail's grip slide (STATUS "Arms, animation, rig"). `k_owner_collision_grace` 100 ms applies to direct hits only (STATUS "Simulation core"). Suspect the arm-slot muzzle inside or behind the own capsule, plus the ball's bouncy behaviour re-touching the owner. Check `physics/projectile*` owner rules and the arm muzzle anchor.
- Shotgun reload on the arm: magazines auto-reload off-hand at half rate (`stepMagazine`, STATUS "Weapons"); the reload pose uses the left hand. Issues low-26-09-30-15 (magazine appears in fist) and low-26-09-30-10 (movable rig gaps) are in this area.
- Wrist laser: drawn from a stud on the left hand's back, beam from its front (`wristAnchoredBeam`, STATUS "Rendering 3D"); the reload moves the left hand, so the beam follows the hand, not the aim. The sim's laser ray starts at the eye (`eyePoint`), so this is presentation only, unless PLAN-laser-mark changes that.
- Arm ready/stow: `animation/arm_ready_pose.hpp` (400 ms), `animation/tube_switch.hpp`.

## Open questions

- Ball launcher: which suit and loadout reproduces it, and is it "stuck" (attached and riding along) or "hits self at once"?
- Who reloads an arm-slot gun: the arm itself (no hand), or the right hand reaching over? Decide the look.
- During a reload with the laser on: freeze the beam on the aim, hide it, or keep the stud's direction locked to the aim while the hand moves?
- Is the "laser goes front" also seen with hand-held shotguns, or only on the arm slot?
