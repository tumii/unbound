# PLAN-speed-lance-6-hold: both hands on the speed lance

Status: ready (plan 5 has merged; this plan builds on its `speed_lance_pose.hpp` and `speedLanceOut`)
Pair: normal (one new override in the arm rules built from the existing solver, four small "lance out" rules, a scene-viewer action, one comment-only kinematics edit; no sim, wire or threading change)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance"; the developer's draft is quoted in full in the series' plan 4. Its hold part, verbatim:

> It is held under the left arm, held by the left hand and supported by the right hand, facing directly at the view direction but so that the tip is actually in the center in 3m distance (so that visuals are identical to physical hit zone).

Concept sources: guidance/unbound - weapons - public summary.csv row "melee weapons are mounted to left arm, always ready". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 6 of 6. Series: 1 wire -> 2 row -> 3 rules -> 4 sim -> 5 visuals -> **6 hold** (this).

Decisions taken with the developer:
- While the lance is out, the guns go to their rest "as when the melee slot is current": a hand-held gun to its tube stow or its forearm rest, the heavy's large gun to its hang, the utility arm's gun to its ready start. Both hands go to the lance: the left hand grips it, the right hand supports it.
- Deploy and retract snap, as the drawn lance does (plan 5). No ease in or out. So on deploy no gun passes through any hand: it is at its rest on the deploy tick, and back in the right hand on the retract tick.
- Handover rule for the animated follow-up (binding there, not built here): a small- or medium-carrier gun is never handed over by the left arm while the lance comes out (the left hand goes to the lance). It runs the tube draw path in reverse, aim -> right hand -> right hand-over key -> right tube -> stow, and comes back on retract along the normal draw path (right tube -> right hand-over key -> right hand -> aim). A large gun goes back to its hang on the large arm's own ready path, and the left hand lets go of it for the lance; neither hand hands it over.
- The drawn lance never moves for the arms: it is the sim's hit zone (`speedLanceAxis`). The arms reach for it.
- The hands hold the lance of the agent's committed look, `speedLancePose(state)`, which is the sim's hit zone. It is also exactly the drawn lance for every remote agent and for the ego in side view. The ego's lance in first and third person is drawn on the frame's mouselook (`stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`), so there the hands trail the drawn lance by the look's motion since the last tick: nothing at rest, a little while turning fast. Rejected: building the lance from `aim.frame`. That frame points at the crosshair pick (`weaponAim`), not along the eye's view, so in third person the hands would sit off the drawn lance by the camera parallax even at rest. Making the ego exact needs every ego pose call in render to carry the frame's look (follow-up).
- ISSUE 26-11-03-09 (on a steep downward look the lance runs through the wielder's own left leg) is accepted: the lance stays rigid to the view at every pitch. This plan closes the issue.

Decisions taken by the planner (the draft does not say; the developer may veto at review):
- Grip: the left hand closes in a fist under the shaft, about a forearm's length ahead of the left shoulder, with its thumb toward the tip, palm up and knuckles pointing inward. This is a rifle-forestock grip that hugs the lance to the side; the left upper arm then passes outside the shaft, so the lance runs under the arm. The right hand reaches across the chest and cradles the shaft from below a hand's width farther forward: palm up, fingers pointing outward, thumb toward the tip (`k_cradle`, the steadying hand's shape). The right hand sits ahead of the left because the right arm cannot reach the left side much farther back without bending into the chest.
- "Under the shaft" uses the lance's heading-aware basis (`detail::aimBasis(d, heading)`, as `speedLanceAxis` does), so the hands do not flip to a world-fixed side near vertical.
- The lance overrides every other arm rule (switch, tube switch, reload, laser): no reload animation plays while it is out, and the wrist laser stud rides the left hand on the lance.

## Goal

With the speed lance out, the wielder visibly holds it as the draft describes: the left hand grips it under the left arm, the right hand supports it farther forward, and the gun is put away. Today the lance floats under the arm with the hands still on the gun, so the weapon reads like a prop, not something held. The plan also gives the scene viewer a melee key, so the critic can photograph a deploy with a gun in hand and a blade swing (ISSUE 26-09-15-12 item (c)).

## Scope

- In:
  - `speedLanceHands` in `animation/speed_lance_pose.hpp`; two grip constants.
  - `humanArmPoses`: `HandHold::k_lance` and the lance rule for both arms.
  - "Lance out" rules: `reloadMotion` -> `nullopt`; `weaponBoxPoses` puts every hand-carried numbered slot at its idle pose and the large slot at its hang; `sidearmHandShare` -> 0; `largeArmPose` hangs; `detail::armSlotReadyProgress` -> 0.
  - Scene viewer actions `melee@<t>` and `melee_hold:<ms>@<t>`; a canned scene `speed_lance_c_hold.sh`.
  - Close ISSUE 26-11-03-09 as accepted: delete `docs/issues/low-26-11-03-09-speed-lance-through-own-leg.md` and its `\todo` link in `unbound/kinematics/speed_lance.hpp`, replaced by one `\detail` sentence (comment only).
- Out: any change to the drawn lance, its rings, the sim, or `kinematics/speed_lance.hpp` beyond that comment (if an arm cannot reach, the grip constants move, never `k_speed_lance_tuck_drop`); an eased deploy or retract; arm-versus-torso or arm-versus-leg clearance checks (the critic judges clipping); posing the ego from the frame's look; the grapple's own ready weight; a lance sound; bots.

## Current state

- `src/unbound/animation/weapon_progress.hpp`: `speedLanceOut(state)` (line ~80); `meleeSwingProgress` / `meleeStowProgress` are `nullopt` for the lance; `reloadMotion(state, now)` (pistol magazine, shotgun break). Readers of `reloadMotion`: `human_arm_pose.hpp` (the left hand's reload rule), `weapon_motion.hpp` `pistolMagazinePose` and `shotgunBreakRad`.
- `src/unbound/animation/speed_lance_pose.hpp` (`:speed_lance_pose`, deps include `:weapon_progress`, `//unbound/common:suit`, `//unbound/kinematics:speed_lance`, `//unbound/kinematics:weapon_pose`; not yet `//unbound/modelling:suit`): `k_speed_lance_shaft_radius` (20 mm), `SpeedLancePose{axis, taper_start, rings}`, `speedLancePose(state)` (`nullopt` unless out; `axis == speedLanceAxis(state)`), `speedLanceShaftBox`, `stateWithLook(state, heading_yaw, view_pitch)`. The 3D renderer (`renderer3d_impl.cpp`, `render::addSpeedLance`) draws the ego's lance on `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)` outside `ViewMode::k_side`, `s.ego` in it; remote lances on their state.
- `unbound/kinematics/speed_lance.hpp` `speedLanceAxis(state)`: `f = aimDirFromViewAngles(state)`, heading `h = (cos y, sin y, 0)` with `y = yawFromQuantum(state.live.look.view_yaw)`, `(f, R, U) = detail::aimBasis(f, h)` (heading-aware; `unbound/kinematics/weapon_pose.hpp`, identical to the one-argument `aimBasis(f)` while `|f.z| <= k_weapon_pose_near_vertical_dot`, continuous to the heading's right at vertical). Carries `/// \todo ISSUE 26-11-03-09 ...` (two comment lines, ~46-47) at the end of its Doxygen block.
- `weaponBoxPoses` (`weapon_motion.hpp`, line ~758 `if (speedLanceOut(state)) continue;`): melee slot `nullopt` while out; every other slot as below. Tube slots (`tubeSlotOf` engaged: `k_small`, `k_medium`) take their tube switch box or `heldWeaponPose` or `idleWeaponPose`; the large slot `armReadyPose(state, aim, -1, w, tau, motion).gun` with `tau` from the switch; the side-arm slot `heldWeaponPose`, `sidearmSnapPoseOf(...)->gun` or `idleWeaponPose` (the forearm rest, carried by `humanArmPoses().right`'s forearm). `sidearmHandShare` (1 for the current settled side arm) also drives the side-arm strap (`render/entity_effects.cpp` `sidearmHarnessDraw`).
- `src/unbound/animation/human_arm_pose.hpp` (`:human_arm`, already deps on `:weapon_progress` and `//unbound/modelling:suit`): `HandHold { k_ready, k_grip, k_steady, k_laser, k_melee, k_reload }` (line 55; read outside this header only by `held_arm_model.cpp`, for `k_ready`, `k_grip`, `k_steady`). `humanArmPoses(state, aim, now, motion, presentation)` (line ~1683) computes `torso = torsoSkeletonPose(state, aim.frame, motion)`, `chest`, `suit`, `ready_left`, `ready_right` (`detail::readyArmPose`, `.shoulder` the upper-arm origin) at its top, then the hold, switch, tube, side-arm, reload and laser rules into `arms = detail::solvedHoldArms(...)`, then the melee block (`if (!swinging && !stowing) return arms;` and the left-arm override). Building blocks: `detail::solvedArmPose(state, ready, HandTarget, hint, hold, side)` (wrist on `palm - forward * wristToPalm` whenever within reach, hand turned at the inner reach), `detail::HandTarget{palm, forward, up, grip}`, `detail::defaultElbowHint(chest, side)`, `palmCenter(suit, arm)`. `meleeGripInHandBox` fixes the convention: a rod closed in the left hand runs along `cross(hand_forward, hand_up)` (the left thumb side), its centre `palm_half.up` plus its own half thickness behind the palm along `-hand_up`.
- Callers of `humanArmPoses` pass the agent's `WeaponAim`: remote agents `weaponAimOf(state)`, the ego `egoAim(s)`. Its `frame` is the eye-to-crosshair-pick direction (`weaponAim`), not the eye's view direction; only the torso follows it. The lance rule therefore never reads `aim`.
- `src/unbound/animation/large_arm_pose.hpp/.cpp` (`:large_arm`) `largeArmPose`: `τ = t` for the current large slot, `1 - t_out` while leaving, else 0, "so the arm and the large slot's `weaponBoxPoses` gun are one ready pose". `src/unbound/animation/arm_pose.hpp` (`:pose`) `detail::armSlotReadyProgress` (line ~246) drives the utility arm's gun (`armWeaponBoxPose`, `armPose`).
- Scene viewer `tools/scene_viewer/scene_script.hpp/.cpp`: `SceneAction::Kind` (`k_fire`, `k_fire_hold`, ... at hpp line ~126); the action parser (`name == "fire"` at cpp ~171, `name == "fire_hold"` ~174, `duration_arg` ~163) and `inputForTick` (`case SceneAction::Kind::k_fire_hold` ~1033). `PlayerIntents::melee_pressed` and `PlayerControls::melee_held` exist. Public entry points: `parseSceneArgs`, `buildSceneSetup`, `sceneInputsForTick`, `stepScene` (`scene_runner.hpp`). `--camera first` ignores `--camera-agent` (ISSUE 26-09-15-12 (d)); this plan's scene photographs only the ego.
- ISSUE 26-09-15-12 item (c): "A melee swing (`SceneAction::Kind` has no melee action) and an open loadout combo cannot be scripted". This plan closes the melee half.

Suit arm reach for reference (`suit_geometry.hpp`, light / medium / heavy): shoulder half width 175 / 235 / 260 mm, upper arm 325 / 355 / 385, forearm 255 / 280 / 305. With the axis about 150 mm below the left shoulder at level aim, the right palm target lies at about 0.82-0.86 of the right arm's reach in every suit (planner's estimate; the tests check it).

## Design

Modules: `animation` (5 headers, 1 `.cpp`, BUILD), `tools/scene_viewer` (script parser, one scene), and one comment in `unbound/kinematics/speed_lance.hpp`. New target edge `//src/unbound/animation:human_arm -> :speed_lance_pose`; `:speed_lance_pose` gains `//unbound/modelling:suit` (for `suitHand`); `:weapon`, `:large_arm`, `:pose` reach `speedLanceOut` through `:weapon_progress` (add the dep where not present). No cycle: `:speed_lance_pose` depends on `:weapon_progress`, never on `:human_arm`. Package edges unchanged (animation -> animation, animation -> unbound/modelling already allowed). Presentation only.

**Grip geometry** (`speed_lance_pose.hpp`, pure, no `HandGrip`: that enum lives in `human_arm_pose.hpp`). New constants:

| Constant | Value | Source |
|---|---|---|
| `k_speed_lance_left_grip_ahead` | 200 mm | the left grip along the lance ahead of the left shoulder: a bent forearm's reach; about 0.4 of the light suit's arm reach |
| `k_speed_lance_hand_gap` | 150 mm | right support ahead of the left grip: a palm width plus clearance; keeps the right palm within about 0.86 of reach in every suit |

`speedLanceHands(state, left_shoulder)`, `speedLanceOut(state)` required. With `A = speedLanceAxis(state)` (equal to `speedLancePose(state)->axis`), `d = A.direction`, `y = yawFromQuantum(state.live.look.view_yaw)`, `U = detail::aimBasis(d, {cos y, sin y, 0}).up`, `n = -U` (down across the lance), `F = A.butt + d * dot(left_shoulder - A.butt, d)` (the left shoulder's foot on the axis line), `G_L = F + d * k_speed_lance_left_grip_ahead`, `G_R = G_L + d * k_speed_lance_hand_gap`, `h = suitHand(state.spawn.suit_type).palm_half.up + k_speed_lance_shaft_radius`:
- left: `palm = G_L + n * h`, `up = n`, `forward = cross(n, d)`, so `cross(forward, up) == d` (left thumb toward the tip, `meleeGripInHandBox`'s convention);
- right: `palm = G_R + n * h`, `up = n`, `forward = cross(d, n)`, so `-cross(forward, up) == d` (right thumb toward the tip).
So both palms are under the shaft with their inner faces on it. The left knuckles point toward the wielder's right (inward), the right knuckles toward the wielder's left (outward). Use `Vec3<double>` for the axes and `MilliMeterF64` for the lengths, as `speedLanceAxis` does.

**Arm rule** (`human_arm_pose.hpp`). `HandHold` gains `k_lance` ("a hand on the held-out speed lance"). In `humanArmPoses`, directly after `ready_left` / `ready_right` are computed and before any other rule: when `speedLanceOut(state)`, with `H = speedLanceHands(state, ready_left.shoulder)`:
- `left = detail::solvedArmPose(state, ready_left, {H.left.palm, H.left.forward, H.left.up, HandGrip::k_fist}, -chest.right - chest.up, HandHold::k_lance, chest.right)`;
- `right = detail::solvedArmPose(state, ready_right, {H.right.palm, H.right.forward, H.right.up, HandGrip::k_cradle}, detail::defaultElbowHint(chest, BodySide::k_right), HandHold::k_lance, chest.right)`;
- `open_share` 0 on both; return `{left, right}`.
The early return is equivalent to "after every rule" because no other rule's output survives, and the melee rule cannot run while the lance is out (`meleeSwingProgress` / `meleeStowProgress` are `nullopt` then). It also saves the solve. Doxygen: a "Lance." paragraph after "Melee." in `humanArmPoses`' `\detail` (text in the API sketch), and `HandHold`'s `\brief` gains `k_lance`.

**"Lance out" rules** (all snap; each reads `speedLanceOut(state)`):
- `reloadMotion` (`weapon_progress.hpp`): `nullopt` while out. So no reload hand, loose magazine or broken shotgun is drawn.
- `weaponBoxPoses` (`weapon_motion.hpp`): while out, a numbered slot on the large carrier takes `tau = 0` (its hang). Every other occupied numbered slot takes `idleWeaponPose(state, aim, now, slot, motion, presentation)`, whatever the switch progress (tube stow; the side arm's forearm rest, which rides the right forearm now on the lance). Melee (`nullopt`) and arm slot (`nullopt`) unchanged.
- `sidearmHandShare` (`weapon_motion.hpp`): 0 while out (the strap folded, matching the rest).
- `largeArmPose` (`large_arm_pose.hpp/.cpp`): `τ = 0` while out, so the arm and the large slot's box stay one ready pose.
- `detail::armSlotReadyProgress` (`arm_pose.hpp`): 0 while out (the utility arm's gun at its ready start, as when another slot is current).
- Nothing else changes: a slot switch pressed while the lance is out keeps every gun at rest until the retract tick, and a switch still inside its duration on that tick continues on its existing legs (the left hand is free again then).

**Scene viewer** (`scene_script.hpp/.cpp`): `SceneAction::Kind` gains `k_melee` and `k_melee_hold`. Grammar `melee@<ms>` (no arguments; else `"melee takes no arguments"`) and `melee_hold:<ms>@<ms>` (through `duration_arg`, so its errors read `"melee_hold needs a duration"` / `"melee_hold: invalid duration '<v>'"`). Agent prefix `<i>:` as every action. In `inputForTick`: `k_melee` on its start tick sets `intents.melee_pressed` and `controls.melee_held`. `k_melee_hold` sets `controls.melee_held` on every tick in `[start, start + duration)` and `intents.melee_pressed` on the start tick. This mirrors `k_fire` / `k_fire_hold` exactly; copy how `fire` rejects arguments. Update the `SceneAction` doc comment's list of instantaneous kinds (`k_melee` joins `k_fire`, ...) and of `_hold` kinds.

**Scene** `tools/scene_viewer/scenes/speed_lance_c_hold.sh` (new, executable; header comment as `speed_lance_a_deploy.sh`'s):
```bash
out="${1:-/tmp/unbound_sv/speed_lance_c}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer
run() {
    local suit="$1" weapons="$2" slot="$3"
    for camera in side front first; do
        "$V" --out "$out/$suit/slot$slot/$camera" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" --camera "$camera" --do "melee_hold:600@100" --at 50,200,800 \
            --size 1280x720 "${@:4}"
    done
    for pitch in 30 -30; do
        "$V" --out "$out/$suit/slot$slot/pitch$pitch" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" --camera side --do "look:0,$pitch@0,melee_hold:600@100" --at 200 \
            --size 1280x720 "${@:4}"
    done
}
run light speed_lance,pistol,disc_launcher_s 1 "$@"
run light speed_lance,pistol,disc_launcher_s 2 "$@"
run medium speed_lance,pistol,chaingun_s,chaingun_m 1 "$@"
run medium speed_lance,pistol,chaingun_s,chaingun_m 3 "$@"
run heavy speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar 1 "$@"
run heavy speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar 3 "$@"
run heavy speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar 4 "$@"
```
50 ms: the gun in hand, the grip on the rail. 200 ms: the gun at its rest (side arm on the right forearm, tube gun on its tube, the mortar hanging from the large arm), the left fist under the shaft ahead of the shoulder, the right hand palm-up under it a hand's width farther forward. 800 ms: the gun back in hand. Before writing the scene, check the `look:` and `--weapons` spellings against `scene_script.hpp`'s grammar (and `speed_lance_a_deploy.sh`) and match them. If the scene viewer refuses a loadout for its suit (`--weapons do not fit suit`), replace the refused gun with one of the same carrier class that fits, and say so in the scene comment.

**Reach fallback** (apply it only if the test "palms on targets" below fails for some suit): lower `k_speed_lance_hand_gap` in 10 mm steps, not below 100 mm. If that is not enough, lower `k_speed_lance_left_grip_ahead` in 10 mm steps, not below 120 mm. Report the final values. If it still fails, stop and report rather than touching `k_speed_lance_tuck_drop`.

**Accepted leg clip** (`unbound/kinematics/speed_lance.hpp`): delete the two `\todo ISSUE 26-11-03-09 ...` lines and append to `speedLanceAxis`' `\detail`: "On a steep downward look the shaft passes through the wielder's own left leg; the lance stays rigid to the view at every pitch, since it is the hit zone." Delete `docs/issues/low-26-11-03-09-speed-lance-through-own-leg.md`. No code change.

**Docs (orchestrator, on landing):** MAP `animation` "Weapons" line: `speed_lance_pose.hpp` also `speedLanceHands`; "Arms" line: `humanArmPoses` holds the lance with both hands. STATUS "Melee": hands on the lance, guns to rest while it is out; the own-leg clip on a steep downward look is accepted. PLAYTEST: P-WPN-51's third-person line ends "Accepted: looking steeply down it passes through your own left leg." (no issue id); add P-WPN-52 below. ISSUE 26-09-15-12: item (c) narrowed to the open loadout combo (melee is scriptable). KEYS: unchanged. Follow-up issue to file: "the ego's arms are posed from the tick's look, its lance in first/third person from the frame's look" (see Out of scope).

### Public API sketch

```cpp
// src/unbound/animation/speed_lance_pose.hpp  (target //src/unbound/animation:speed_lance_pose)

/// \brief How far along the lance the left grip sits ahead of the left shoulder's foot on the
///   lance's line.
inline constexpr MilliMeterI32 k_speed_lance_left_grip_ahead = 200 * mm;
/// \brief How far along the lance the right hand supports it ahead of the left grip.
inline constexpr MilliMeterI32 k_speed_lance_hand_gap = 150 * mm;

/// \brief Where one hand holds the lance: its palm centre and its axes (`forward` wrist toward
///   knuckles, `up` out of the back of the hand), as a `HumanArmPose` hand.
struct SpeedLanceHand {
    Vec3<Length> palm;
    Vec3<double> forward;
    Vec3<double> up;
};

/// \brief Both hands on the lance.
struct SpeedLanceHands {
    SpeedLanceHand left;
    SpeedLanceHand right;
};

/// \brief Where `state`'s hands hold its speed lance, the left shoulder joint at `left_shoulder`:
///   with `A = speedLanceAxis(state)`, `d = A.direction`, `y =
///   yawFromQuantum(state.live.look.view_yaw)`, `n = -detail::aimBasis(d, (cos y, sin y, 0)).up`
///   (kinematics/weapon_pose.hpp, the heading-aware basis), `F` the foot of `left_shoulder` on
///   the line through `A.butt` along `d`, `G_L = F + d * k_speed_lance_left_grip_ahead`, `G_R =
///   G_L + d * k_speed_lance_hand_gap` and `h = suitHand(suit).palm_half.up +
///   k_speed_lance_shaft_radius`: `left = {G_L + n * h, cross(n, d), n}`, `right = {G_R + n * h,
///   cross(d, n), n}`.
/// \pre `speedLanceOut(state)`; `state.spawn.suit_type` valid.
/// \detail The lance is `speedLancePose(state)->axis`, the hit zone; `aim` plays no part (callers
///   pass only the shoulder). Both palms lie on the side of the shaft along `n`, each `h` from the
///   axis line, the palm's inner face on the shaft; `n` points away from world up (`n.z < 0`)
///   whenever `|d.z| <= k_weapon_pose_near_vertical_dot`, and follows the heading continuously
///   steeper than that, so the hands never flip to a world-fixed side near vertical. Every hand's
///   axes are unit and orthogonal (1e-9). `cross(left.forward, left.up) == d` (the left thumb
///   toward the tip), `-cross(right.forward, right.up) == d` (the right thumb toward the tip).
///   The right palm is `k_speed_lance_hand_gap` farther along `d` than the left. Moving
///   `left_shoulder` along `d` moves both palms by the same vector; moving it orthogonally to `d`
///   moves neither. Translating `live.body.position` and `left_shoulder` by one vector translates
///   both palms by it and leaves the axes unchanged. Pure.
[[nodiscard]] SpeedLanceHands speedLanceHands(PlayerState const& state,
                                              Vec3<Length> const& left_shoulder);

// src/unbound/animation/weapon_progress.hpp, reloadMotion's \brief gains:
///   `nullopt` while `speedLanceOut(state)` (both hands are on the lance), whatever the timers.

// src/unbound/animation/human_arm_pose.hpp
/// \brief What a human arm does: ... `k_reload` left hand working a reload (the pistol's
///   magazine, the shotgun's breech); `k_lance` a hand on the held-out speed lance (both arms).
enum class HandHold : std::uint8_t { k_ready, k_grip, k_steady, k_laser, k_melee, k_reload, k_lance };

// humanArmPoses' \detail gains, after the "Melee." paragraph:
///   Lance. While `speedLanceOut(state)` both arms are replaced and no rule above applies
///   (switch, tube, side arm, reload, laser, melee): with `H = speedLanceHands(state,
///   L_r.shoulder)` (animation/speed_lance_pose.hpp; the lance of the committed look, the sim's
///   hit zone; `L_r`/`R_r` the ready arms of `T`), the left arm is `detail::solvedArmPose(state,
///   L_r, {H.left.palm, H.left.forward, H.left.up, k_fist}, -K.right - K.up, k_lance, K.right)`
///   and the right arm `detail::solvedArmPose(state, R_r, {H.right.palm, H.right.forward,
///   H.right.up, k_cradle}, detail::defaultElbowHint(K, k_right), k_lance, K.right)`, both
///   `open_share` 0. So each palm centre is on its `H` palm and its axes are `H`'s whenever that
///   wrist target is within reach (the Consequences paragraph), at every heading. `aim` moves
///   the hands only through the torso (the shoulder); the lance itself never follows `aim`. The
///   arms snap onto the lance on the deploy tick and back to the rules above on the retract
///   tick. Not out: this rule changes nothing.

// src/unbound/animation/weapon_motion.hpp
// weaponBoxPoses' \brief gains, before "Colour is the caller's":
///   While `speedLanceOut(state)` (both hands on the lance) every occupied numbered slot is at
///   its rest, whatever the switch progress: a large-carrier slot `armReadyPose(state, aim, -1, w,
///   0, motion).gun` (the hang), every other one `idleWeaponPose(state, aim, now, slot, motion,
///   presentation)`.
// sidearmHandShare's \brief gains: 0 while `speedLanceOut(state)` (with a side arm).

// src/unbound/animation/large_arm_pose.hpp, largeArmPose's \detail gains:
///   `τ = 0` while `speedLanceOut(state)`, whatever the switch (the large gun hangs while both
///   hands hold the lance), matching `weaponBoxPoses`.

// src/unbound/animation/arm_pose.hpp, detail::armSlotReadyProgress' \brief gains:
///   0 while `speedLanceOut(state)`.

// tools/scene_viewer/scene_script.hpp, SceneAction::Kind gains:
        /// The melee key tapped on its start tick: `melee_pressed` and `melee_held` that tick
        /// only, like `k_fire`. Grammar `melee@<ms>`; any argument is rejected with
        /// "melee takes no arguments".
        k_melee,
        /// The melee key held for `duration_ms` from its start: `melee_held` on every tick in
        /// `[start, start + duration)`, `melee_pressed` on the start tick, like `k_fire_hold`.
        /// Grammar `melee_hold:<ms>@<ms>`; without a duration "melee_hold needs a duration".
        k_melee_hold,
```

### Blast radius

Measured on `main` at 3dd2f7c (`bazel query 'rdeps(//..., <target>)' | wc -l`):

| Header | Target | Dependents |
|---|---|---|
| `animation/speed_lance_pose.hpp` | `//src/unbound/animation:speed_lance_pose` | 22 (about 116 more once `:human_arm` depends on it, step 4) |
| `animation/weapon_progress.hpp` | `:weapon_progress` | 125 |
| `animation/human_arm_pose.hpp` | `:human_arm` | 116 |
| `animation/weapon_motion.hpp` | `:weapon` | 79 |
| `animation/arm_pose.hpp` | `:pose` | 40 |
| `animation/large_arm_pose.hpp/.cpp` | `:large_arm` | 32 |
| `scene_viewer/scene_script.hpp/.cpp` | `//tools/scene_viewer:scene_script` | 17 |
| `kinematics/speed_lance.hpp` (comment only) | `//unbound/kinematics:speed_lance` | 190 |

All but the last are animation-internal or tool targets; no render header and nothing in physics is edited. Step 1 edits the leaf while it has few dependents; the shared animation headers each change in one small, API-additive step. The kinematics edit is comment-only and goes last in a step of its own, so its 190-target rebuild happens once. Size: 12 files (5 animation headers, 1 `.cpp`, animation BUILD, 2 scene-viewer sources, 1 scene, the kinematics comment, the deleted issue file). Three modules, but the third is one comment, so it stays one plan. About 100-140 coder turns.

## Acceptance criteria

1. `speed_lance_c_hold.sh` at 200 ms, each suit, each listed slot, cameras side and front: the left fist closes under the shaft ahead of the left shoulder, the right hand is palm-up under it farther forward, and the left upper arm passes outside the shaft. The current gun is at its rest (side arm on the right forearm with the strap folded, tube gun on its tube, the heavy's mortar hanging). No gun floats in front of the body.
2. Same at 50 ms and 800 ms: the gun is in the hands as before the deploy.
3. Same, `first` camera at 200 ms: the lance's tip on the image centre (plan 5's rule still holds), any visible hand on the shaft, no gun in view.
4. Same, view pitches 30 and -30 at 200 ms, each suit: both hands still on the shaft.
5. Plan 5's scenes (`speed_lance_a_deploy.sh`, `speed_lance_b_rings.sh`) still show the lance as before, with the hands now on it. A shaft through the wielder's own left leg on a steep downward look is accepted, not a defect.
6. Every function in the API sketch behaves as its Doxygen states (test contract below), for every suit.
7. With the lance not out, every arm, gun box, large-arm and utility-arm pose is unchanged (all existing animation and render tests pass unchanged).
8. `docs/issues/low-26-11-03-09-*.md` is gone and `grep -rn '26-11-03-09' unbound src tools` finds nothing.
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Test from the headers only. "Out" means `live.melee.deployed = true` with `k_speed_lance` in the melee slot and a full melee cooldown, as plan 5's tests set it (`speed_lance_pose_test.cc`). Use `aim = weaponAimOf(state)` and zero motion unless a case says otherwise. "Ready left shoulder" means `detail::readyArmPose(torsoSkeletonPose(state, aim.frame, motion), BodySide::k_left).shoulder`.

- `speedLanceHands` (per suit; out states at yaw 0 and 1.0 rad, pitch 0, +30 and -30 degrees; `left_shoulder` the ready left shoulder or any point):
  - Axes unit and orthogonal (1e-9). `cross(left.forward, left.up)` equals `d = speedLanceAxis(state).direction`, `-cross(right.forward, right.up)` equals `d` (1e-9).
  - Each palm's distance from the axis line equals `suitHand(suit).palm_half.up + k_speed_lance_shaft_radius` (0.01 mm), on the side away from world up (`dot(palm - its foot on the line, world up) < 0`) at these pitches.
  - `dot(right.palm - left.palm, d) == k_speed_lance_hand_gap` (0.01 mm), which is positive.
  - The left palm's foot on the line is ahead of the left shoulder's foot along `d` by `k_speed_lance_left_grip_ahead` (0.01 mm).
  - Moving `left_shoulder` by `d * 100 mm` moves both palms by `d * 100 mm`; moving it by a vector orthogonal to `d` moves neither (0.01 mm).
  - Translating `live.body.position` and `left_shoulder` by the same whole-mm vector translates both palms by it (0.01 mm), axes unchanged (1e-9).
  - Near vertical (pitch -89.9 and +89.9 degrees, yaw 0 and 1.0): finite, axes unit and orthogonal; between pitch -89.9 and the look's clamp the left palm moves less than 5 mm (no flip). Do not assert the side relative to world up there.
- `humanArmPoses` while out (per suit; a pistol current for light and medium and a shotgun for heavy, plus a tube gun current per suit; yaw 0 and 1.0, pitch 0, +30, -30):
  - Both arms `hold == HandHold::k_lance`, left `grip == k_fist`, right `grip == k_cradle`, `open_share` 0.
  - `palmCenter(suit, arm)` within 1 mm of `H`'s palm for each arm, with `H = speedLanceHands(state, ready left shoulder)` (this is the "palms on targets" test the reach fallback refers to). Segment lengths equal the suit's `upper_arm_length` / `forearm_length` (1e-6 mm).
  - Aim independence of the lance: with `aim2 = weaponAim(state, target2, aimDirFromViewAngles(state))` for a `target2` 10 m from the eye and 5 degrees off the view ray, both palms are still within 1 mm + `h` of the line of `speedLanceAxis(state)` (that is, they hold the state's lance, not one along `aim2.frame`), and within 1 mm of `speedLanceHands(state, ready left shoulder for aim2)`.
  - With a pistol reload running (`magazine_reload_remaining` mid-way) and out: both holds `k_lance`. The same state not out: left hold `k_reload`.
  - Not out (`deployed = false`): both arms equal those of the same state with `k_melee` in the melee slot (no swing running).
- `reloadMotion`: a pistol reload mid-way, out -> `nullopt`; not out -> engaged.
- `weaponBoxPoses` while out: the current side-arm slot's entry equals `idleWeaponPose(state, aim, now, slot)` (centre 1e-6 mm, axes 1e-9); the same for a current tube slot, also mid-switch (`switched_at` half a switch ago); for the heavy's current large slot the entry equals `armReadyPose(state, aim, -1, w, 0, motion).gun`; melee and arm entries `nullopt`. Not out: entries equal those before this plan (the existing tests).
- `sidearmHandShare`: current settled side arm, out -> 0; not out -> 1.
- `largeArmPose` (heavy, large slot current, settled): out -> joints equal those with the large slot not current (`τ = 0`); not out -> unchanged.
- Utility arm (`armWeaponBoxPose`, arm slot current and settled): out -> equals the box with `armSlotReadyProgress` 0 (the same state with another slot current); not out -> unchanged.
- Scene script: `melee@100` parses to `k_melee` at 100 ms; `1:melee_hold:600@0` to `k_melee_hold`, agent 1, duration 600; `melee:5@0` -> error "melee takes no arguments"; `melee_hold@100` -> "melee_hold needs a duration". `sceneInputsForTick`: `melee@100` sets `melee_pressed` and `melee_held` on tick 10 only; `melee_hold:300@100` sets `melee_held` on ticks 10..39 and `melee_pressed` on tick 10 only.
- Smoke (scene-viewer test target): `parseSceneArgs` for `--map flat --suit light --weapons speed_lance,pistol --slot 1 --do melee_hold:300@0 --at 0`, `buildSceneSetup`, then `stepScene` tick by tick. At tick 10 the ego has `live.melee.deployed`, `humanArmPoses(ego, weaponAimOf(ego), now)` has both holds `k_lance`, and the `k_weapon_1` entry of `weaponBoxPoses` equals its `idleWeaponPose`. At tick 40 `deployed` is false, the right hold is `k_grip` and the `k_weapon_1` entry equals `heldWeaponPose(ego, aim)`.
- Do not test: the values of `k_speed_lance_left_grip_ahead` or `k_speed_lance_hand_gap` (use the constants by name), finger curls, elbow positions beyond segment lengths, draw colours, or anything only the scene shows (clipping, how the grip looks).

## Playtest steps

To be added as P-WPN-52:
- P-WPN-52 Speed lance hold: `./play --host`, chat `/map rolling_hills`; loadout (L) light suit, melee Speed Lance, a pistol and a disc launcher; graphics `self_view` med.
  - Third person (C), pistol drawn, hold E. Correct: the pistol snaps onto the right forearm, the left fist grips under the lance ahead of the shoulder, the right hand is palm-up under it farther forward, the lance passes under the left arm. Release: the pistol is back in the hand at once. Wrong: the pistol floats in front, a hand off the lance at rest, the lance through the upper arm. Over: the hands visibly slide along or off the shaft while you turn at normal speed (a finger's width that settles when you stop is expected).
  - Same with the disc launcher drawn: it goes to its tube while E is held, and is back in hand on release.
  - First person, E held, look up and down. Correct: the hands stay on the shaft or out of view, never cover the crosshair.
  - Heavy suit with a mortar in its large slot, mortar drawn, hold E: the mortar hangs from the large arm while E is held.
  - A second player holds E in front of you, standing and turning: their hands stay on their lance.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.
1. `speed_lance_pose.hpp`: the two constants, `SpeedLanceHand(s)`, `speedLanceHands`; BUILD `:speed_lance_pose` gains `//unbound/modelling:suit`. Tests.
2. `weapon_progress.hpp`: `reloadMotion` rule and Doxygen. Tests.
3. Guns to rest, in one step so the large arm and its gun stay one pose: `weaponBoxPoses` and `sidearmHandShare` (`weapon_motion.hpp`), `largeArmPose` (`large_arm_pose.hpp/.cpp`), `detail::armSlotReadyProgress` (`arm_pose.hpp`); BUILD deps on `:weapon_progress` where missing. Tests.
4. `human_arm_pose.hpp`: `HandHold::k_lance`, the lance rule (early return after the ready arms), Doxygen; BUILD `:human_arm` gains `:speed_lance_pose`. Run the "palms on targets" test; apply the reach fallback if it fails. Check that `held_arm_model.cpp`'s `switch`es on `HandHold` (if any) still compile without a default: add `k_lance` where the compiler demands it, treated as `k_grip`.
5. Scene viewer: `k_melee`, `k_melee_hold` in `scene_script.hpp/.cpp` (parser, `inputForTick`, doc comments); script tests and the smoke test.
6. Scene `speed_lance_c_hold.sh` (`chmod +x`); build `//tools/scene_viewer`, run it outside the sandbox, and re-run `speed_lance_a_deploy.sh` and `speed_lance_b_rings.sh`.
7. Close ISSUE 26-11-03-09: the comment edit in `unbound/kinematics/speed_lance.hpp`, delete the issue file. `tools/run_tests.sh`, `python3 scripts/check_docs_refs.py --check`.
Step 5 is independent of steps 1-4 and may go first. Steps 3 and 4 share no file. Step 7 is independent of all others but goes last (largest rebuild).

## Out of scope / follow-ups

- Pose the ego from the frame's look everywhere in render (arms, guns, torso), so its hands sit exactly on the drawn lance in first and third person and its pitch-dependent rules stop lagging the camera by a tick. Touches every ego pose call in `renderer3d_impl.cpp`; its own plan. The orchestrator files it as a low issue on landing.
- An eased deploy and retract of the arms and the guns, following the handover rule in the decisions above (tube guns through the right hand and the right tube in reverse, never the left hand; large guns on the large arm's own path to the hang). It needs the deploy and retract ticks, which the game does not record today. So it is two plans: first, `lance_deployed_at` / `lance_retracted_at` in `AgentPresentation` (`unbound/state/agent_presentation.hpp`, 420 dependents) with its sample, fold (`kinematics/presentation_fold.hpp`) and `sync/serialization.cpp`, kept small and API-stable; then the animation inside `animation/` (a reversed `tubeSwitchPoses` incoming leg as the outgoing path). Plan 5's lance retract follow-up joins the first.
- An arm-versus-torso clearance check for the lance hold in `held_arm_model` / `tools/arm_layout`, if the critic finds clipping the constants cannot fix.
- The loadout combo half of ISSUE 26-09-15-12 item (c).
- The wrist laser while the lance is out: the stud rides the left hand on the lance; whether the laser should be off then is a design question for later.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
