# PLAN-speed-lance-5-visuals: the drawn speed lance, its rings and its hold

Status: draft (needs its own planning session after `PLAN-speed-lance-4-sim.md` lands)
Pair: normal (expected)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance"; the developer's draft is quoted verbatim in `PLAN-speed-lance-4-sim.md`. Its visual part:

> Visually, it is just a long thin white cylinder with a sharp  point (last meter grows every thinner). But it has three rings below the point that start glowing when enough speed is reached to one-shot a standing light/medium/heavy (in player color).
> It is held under the left arm, held by the left hand and supported by the right hand, facing directly at the view direction but so that the tip is actually in the center in 3m distance (so that visuals are identical to physical hit zone).

Concept sources: guidance/unbound - weapons - public summary.csv rows "melee weapons are mounted to left arm, always ready" and "in this category there are only few options, but a lot of skins"; guidance/unbound - numbers - weapons.csv melee note "Here, a lot of visual customization could take place".
Owner of the plan: planner + developer.

Part 5 of 5. Series: 1 wire -> 2 row -> 3 rules -> 4 sim -> **5 visuals** (this).

## Goal (draft)

Both renderers draw the held-out lance exactly where the sim's hit zone is (`speedLanceAxis`). The 3D view adds three rings that light up in the player's colour, one each once the wielder's own closing speed toward a standing target would one-shot a light, medium or heavy. The arms hold it: left hand gripping, right hand supporting, the butt tucked under the left arm.

## Facts found in planning

- The hit zone is fixed by plan 3: the tip lies on the view ray at `k_speed_lance_tip_distance` from `eyePoint`, the axis runs through `speedLanceTuckOffset(suit)` (aim frame, eye origin), and the length is `k_speed_lance_length` (`unbound/modelling/weapon/speed_lance.hpp`, `unbound/kinematics/speed_lance.hpp`). The drawn shaft must use these; retuning `k_speed_lance_tuck_drop` for the pose moves the sim with it.
- Ring thresholds: ring `i` (light, medium, heavy) lights when `speedLanceClosingSpeed(own velocity, zero, axis.direction) >= speedLanceOneShotSpeed(suit_i)` (`unbound/game/speed_lance.hpp`). Remote agents' velocities are in every snapshot, so remote lances can light their rings too.
- Deployed state: `AgentMelee::deployed` (replicated). Until this plan lands, a deploy plays the blade's grip animation: `animation/weapon_progress.hpp`'s swing progress is keyed off `melee.cooldown_remaining` over `meleeOf(w).swing`, and the lance carries the blade's numbers. This plan must suppress that for `holdsToDeploy` weapons.
- Rested lance: today the blade's grip box on the left forearm rail (`meleeRestBox`, `animation/forearm_mount.hpp`; `weaponFoldedHalfExtents`, `modelling/weapon/weapon_geometry.hpp`).
- Arms: `animation/human_arm_pose.hpp` (`settledHoldArms`: the right hand grips the held gun at every pitch; the left steadies inside `steady_pitch` intervals; melee grab/stow); `held_arm_model.hpp` checks grip and arm clip. The draft's "supported by the right hand" takes the right hand off the gun.
- Draw paths: 3D per-agent melee draw in `render/entity_effects.cpp` (box and trail colour via `meleeBladeColor`); 2D in `render/renderer.cpp` (melee wedge from `swing_remaining_ns`); first person by `render/self_view.hpp` draw groups; player colour from `world/color_palette.hpp`; glow via `render/glow.hpp` / bloom.
- Canned art-critic scenes live in `tools/scene_viewer/scenes/` (precedent: `shock_lance_a.sh`).

## Open questions

- While the lance is out, where is the held gun? It could stay on its carrier with the right hand off it, or be lowered or stowed like a slot switch.
- Ring look: how many mm below the tip, ring width, glow on/off at the threshold or a ramp toward it; "player color" means the team/player colour from `ColorPalette` (which role?).
- Shaft radius (the sim treats the axis as thin), tip taper over the last metre to a point (`k_speed_lance_taper_length = 1000 mm`, draft), white in every faction style?
- Rested look: keep the blade's grip on the forearm rail, or draw a stowed lance?
- 2D slice view: the axis as a line projected into the slice, or nothing?
- First person: is the shaft drawn in the ego's own view (with the tip on the crosshair), and in which `SelfView` levels?
