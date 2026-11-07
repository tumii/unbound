# PLAN-buckler-5-visuals: the projector in the left hand and the half-orb dome

Status: draft
Pair: normal
Backlog source: none. The developer asked for it in the planning session; the draft and the planning decisions are quoted in `PLAN-buckler-3-deploy.md`. The bullets this plan delivers: "player model holds forward the left hand holding a shield projector (grip that unfolds a round shape (half orb) covering the fist pointing forward in shield = effect color)" and "while buckler is deployed, an additional half-orb shield is drawn in front of ego (view direction)". The decision it applies: in first person the ego's dome is a very faint effect-colour tint, nearly clear at the centre of the view and brighter toward the edges.
Concept sources: guidance/unbound - weapons - public summary.csv rows "buckler,energy-based shield that can absorb some frontal damage at the cost of energy" and "melee weapons are mounted to left arm, always ready". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5 of 5. Series: 1 wire -> 2 row -> 3 deploy -> 4 block -> **5 visuals** (this; draft). After probing, this plan is expected to split into **5a pose** (animation: the left arm and the projector; both renderers draw the projector) and **5b dome** (render only: the half orb in 3D and its arc in 2D).

## Goal

Make the raised buckler readable for everyone: the left fist held out on the view line with a small half-orb projector over it, and the half orb in front of the body that actually blocks (plan 4's covered half). Both are in the owner's effect colour, the colour the body shield's flash already uses.

## Decided

- Colour: the owner's resolved effect colour (`agentShieldShellColor`'s source in `renderer3d_impl.cpp:150`; ISSUE 26-10-20-00 notes the same colour on the shield overlay). The weapon row's own colour (plan 2) stays for text and the rested grip.
- Left arm: while `bucklerUp(state)` (`kinematics/buckler.hpp`), the left arm is replaced the way the lance replaces both arms (`human_arm_pose.hpp` "Lance" rule, line ~1626): its palm on a target in front of the left shoulder on the view direction, in a fist, with the hint `-K.right - K.up`. The right arm keeps every rule it has today (it holds the gun alone; the steady hand releases as when the left hand is busy). The melee slot's rested grip is not drawn while the projector is out (as `weaponBoxPoses` leaves the slot empty while the lance is out).
- Projector: a short grip in the fist along the forearm, and over the fist a half-orb shell, its pole on the view direction. It unfolds over `k_buckler_setup`: the shell grows from the grip to full size over the 200 ms the sim spends before it blocks, so "fully open" means "blocking".
- Dome: a half-orb shell centred on `bucklerCentreMm(state)` with its pole on `aimDirFromViewAngles(state)`, the same half as plan 4's `bucklerCovers`. It is drawn for every agent with the buckler up, translucent in the effect colour, and fades in over the setup. For the ego in first person (`SelfView` above `k_none`), per-vertex alpha grows with the angle from the pole: nearly clear on the view axis, brighter toward the rim. A faint fresnel that needs no shader change.
- 2D slice view: the dome's cut by the slice plane, a half circle on the facing side, plus the projector as a small box at the left fist, the way `drawSpeedLance` draws the lance's shaft (`renderer.cpp:1478`).

## Current state (read so far)

- `src/unbound/animation/human_arm_pose.hpp` `settledHoldArms`/`humanArmPoses`: the per-rule left-arm overrides (switch, side arm, reload, laser, melee swing) and the lance rule that replaces both arms with `detail::solvedArmPose` onto `speedLanceHands` (`animation/speed_lance_pose.hpp:170`).
- `src/unbound/animation/weapon_motion.hpp:702-790` `weaponBoxPoses`: skips the melee slot while `speedLanceOut`.
- `src/unbound/render/entity_effects.hpp:494` `addSpeedLance` (3D) and `renderer.cpp:1478` `drawSpeedLance` (2D): the precedent for a held-out melee item in both renderers.
- `src/unbound/render/renderer3d_impl.cpp:139-156` `agentShieldShellColor`: effect rgb at `k_shield_shell_alpha`, scaled by the flash.
- `src/unbound/render/self_view.hpp` `selfViewDraws`: `held_items` at every level but `k_none`, `arms` at `k_med` with limbs.

## Open questions (to resolve before ready)

1. Probe: the left-hand target. For each suit at view pitch -60, 0, +60 degrees and in the run, jet and ski poses, find a palm distance along the view line from the left shoulder that every pose reaches (two-bone IK within the joint limits, `animation/joint_limits.hpp`) with a straight-ish elbow. Run it with the `tools/arm_layout` harness or a `scene_trace` over real poses, and record the margin. The candidate is a fixed share of the suit's arm reach, the way the lance's hands are placed.
2. Probe: the dome radius against every suit's capsule. The candidate is half the capsule height plus the capsule radius, so the dome encloses the capsule's front. Check that the third-person and spectator cameras (`render/view_cameras`) never sit inside another agent's dome at their usual distances, and the first-person view cover (`animation/view_cover.hpp`) of the projector at every pitch.
3. Projector sizes (grip and shell radius) against the fist (`modelling/hand.hpp`), so the shell covers the fist at every grip roll.
4. Translucency order: the dome against the body shield's flash shell and the deployable shield shells (both translucent). The draw order must keep a blocked hit's flash visible through the dome.
5. Then split into 5a and 5b with their blast radius (`animation` rdeps for 5a; `render:backend_3d`, `render:backend_2d` for 5b) and write scene-viewer shots (times in 10 ms multiples) at 720p (world only; the series changes no HUD).

## Playtest steps (to be finalised)

- `P-WPN-70` Buckler look: raise the buckler in first person (`self_view` low, med, high), third person and spectator, each suit, 3D then 2D. Correct: the left fist out on the view line, the projector opening over 0.2 s, the dome in the effect colour around the front of the body, faint in first person with a brighter rim. Wrong: the arm through the body or the gun, the dome tinting the crosshair area strongly, the dome lagging the view.

## Out of scope / follow-ups (whole series)

- Block feedback: a flash on the dome when it absorbs a hit (the sim raises no event for a fully absorbed hit today, so this needs a presentation sample or event field: a wire or presentation change of its own), a block sound, and the shooter's hit marker and damage stats for blocked hitpoints.
- A deploy, hum and collapse sound (the swing cue plays on the deploy today, as for the lance).
- Bots that raise the buckler.
- Moving `holdsToDeploy` out of `game/speed_lance.hpp` next to `meleeWeapon` in `common/weapon/melee_table.hpp`, now that it covers two weapons (it touches the shared `//unbound/common:weapon`, so only alongside another change there).
- Tuning review of the 2 energy per hitpoint factor on the heavy (four body shields of blocking from a full pool), after P-WPN-69.
