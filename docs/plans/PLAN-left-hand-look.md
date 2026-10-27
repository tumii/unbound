# PLAN-left-hand-look: tiny wrist-laser emitter and a turned-over shotgun reload fist

Status: ready
Pair: normal
Backlog source: docs/backlog/tidbits.md ("wrist laser shall be integrated into armor, no separate box please (minimal change of laser spawning position, there may be a tiny player-color box there (max 1cm high, 3cm long, 2cm wide))"; "shotgun reload hand pose is strange, even a fist is better than holding hand...")
Concept sources: none (presentation only; no CSV row covers the laser emitter or the reload hand). No deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The left hand carries two things players notice. The first is an effect-coloured laser box on the back of the hand, the loudest shape on the arm, often mistaken for the melee grip. The second is a palm-up "holding" fist during the shotgun's break reload.
After this plan the emitter is a tiny player-coloured stud flush on the back of the hand, and the beam still leaves where it did, give or take 5 mm. The shotgun reload fist is turned back of the hand up and stays a fist for the whole reload.
Presentation only: no sim, wire or kernel-hash change.

## Scope

- In:
  - `wristLaserBox` geometry (half extents 10 x 5 x 15 mm: right x up x forward), and with it `wristLaserPoint`;
  - the box drawn in the agent's player (body) colour;
  - the left hand's axes and grip during a `k_shotgun_break` reload;
  - docs, tests, the hands scene script.
- Out:
  - moving the emitter onto the forearm armour (developer decision: it stays on the back of the hand);
  - the marker-beam start at self_view none/low (issue 26-10-24-06);
  - the pistol magazine reload (unchanged, palm up);
  - issue 26-09-30-09 items (b) and (c) (stay open);
  - the 2D renderer (draws no laser box);
  - the beam's colour or glow.

## Current state

- `src/unbound/animation/human_arm_pose.hpp`:
  - `wristLaserBox` (about line 1968) builds a box with half extents `(ar*3/10, ar/5, ar/2)` from the forearm radius at the elbow plus inflation (`ar`). Its bottom face lies on the back of the palm (`u = c`) and its front face in the closed hand's foremost plane (`f = b + t`).
  - `wristLaserPoint` (about line 2002) = front face centre. The doc carries a clearance promise (the beam enters no left-hand box while the arm is the settled laser arm, target >= 0.5 m, pitch in [-45, 45] degrees) whose proof needs only that the beam starts above `u = c` on the front plane.
- `src/unbound/render/entity_effects.cpp` `addWristLaserBox` (line 94) draws it in `effect_color`. It is called from the three body draws (lines 1348, 1375, 1402), each of which has `body_color` (the player colour) in scope. It carries `\todo ISSUE 26-09-30-09` and `\todo ISSUE 26-10-26-09`. `entity_effects.hpp` docs (lines 835, 860, 886) say "in `effect_color`".
- Shotgun reload: in `humanArmPoses` (about line 1840) the reload branch builds `on = detail::handFromWrist(suit, wrist, reload_held.forward, -reload_held.up, HandGrip::k_fist)`, palm up, for both reload kinds. The left target blends `normal -> on` over `p < k_reload_hand_in` and back over `p >= k_reload_hand_out`. `blendedHand`/`slerpedHand` switch the grip at `s >= 1/2`, so the first and last frames show the steadying hand's grip (`k_cradle` for the shotgun). The doc paragraph "Reload." in `humanArmPoses`' `\detail` (about lines 1560-1578) describes it.
- `ReloadKind::k_shotgun_break` (`animation/weapon_progress.hpp`) is the break motion during the shotgun's cooldown after each shot. `reload_motion_test.cc` covers reload poses.
- Issues: `low-26-10-26-09-wrist-laser-into-armour.md` asks for the emitter in the forearm armour. The developer replaced that with this plan's tiny stud on the hand, so this plan closes 26-10-26-09: delete the file and its `\todo ISSUE 26-10-26-09` link. `low-26-09-30-09-wrist-laser-box.md` stays open with its (b) and (c).

## Design

### Wrist laser stud

- New constants in `human_arm_pose.hpp`, next to `wristLaserBox`, with `\brief`s:
  - `inline constexpr Vec3<Length> k_wrist_laser_half_extents{10 mm, 5 mm, 15 mm}` (right, up, forward). Source: the developer's maxima of 2 cm wide, 1 cm high and 3 cm long, taken at the maximum.
- `wristLaserBox`: same frame as today (`forward = f`, `up = u`, `right = cross(f, u)`), half extents `k_wrist_laser_half_extents`, centre `P + u * (c + h.y) + f * (b + t - h.z)` with `h = k_wrist_laser_half_extents`. Its bottom face stays on the back of the hand (`u = c`) and its front face stays in the plane `b + t`. `ar` and the forearm radius are no longer read; drop the now-unused `BodyProportions` lookup.
- `wristLaserPoint` = `center + forward * h.z` = `P + u * (c + 5 mm) + f * (b + t)`. The beam start moves down by `ar/5 - 5 mm` and keeps its forward plane. The clearance proof is unchanged in form: the start lies above `u = c` on the front plane. Restate the promise with the new numbers.
- `addWristLaserBox` draws in the agent's player colour: rename its colour parameter `player_color`, and pass `body_color` at all three call sites. Update the three `entity_effects.hpp` doc sentences to "in `body_color` (the player colour)". Remove the `\todo ISSUE 26-10-26-09` line; keep 26-09-30-09.
- The stud draws without glow (as today's box).

### Shotgun reload fist

- In the reload branch, for `reload->kind == ReloadKind::k_shotgun_break` only:
  - `on = detail::handFromWrist(suit, wrist, reload_held.forward, reload_held.up, HandGrip::k_fist)`: back of the hand up, knuckles forward, the palm centre on the same planned point `X(p)` as today (same `wrist` computation);
  - the left grip is `k_fist` for every `p` in [0, 1] of the reload: after the blend, set `left.grip = HandGrip::k_fist` in the in-blend and out-blend windows too, so no cradle frame shows.
- `k_pistol_magazine` is unchanged (palm up, grips as today).
- The right arm is unchanged by a reload (as today).

### Docs

Rewrite in place (no history wording):
- `wristLaserBox` and `wristLaserPoint` docs: sizes, centre, front point, clearance promise.
- `humanArmPoses` "Reload." paragraph: `K(p)`'s axes are `forward = G.forward` and `up = -G.up` (palm up) for `k_pistol_magazine`, and `up = +G.up` (back of the hand up) for `k_shotgun_break`; for `k_shotgun_break` the left grip is `k_fist` for every `p`.

No new dependency edge. No thread, wire or snapshot change. The kernel hash must not change: run `kernel_identity_test` and stop if it fails, since a change there means presentation leaked into the sim.

### Public API sketch

```cpp
/// \brief Half extents (right, up, forward) of the wrist laser stud on the back of the left hand:
///   20 mm wide, 10 mm high, 30 mm long.
inline constexpr Vec3<Length> k_wrist_laser_half_extents{...};

/// \brief The laser stud on the back of `state`'s left hand, built into the suit and drawn for
///   every agent.
/// \pre as `humanArmPoses`.
/// \detail With `L = humanArmPoses(state, aim, now, motion).left`, `P = palmCenter(suit, L)`,
///   `f = L.hand_forward`, `u = L.hand_up`, `(a, b, c) = suitHand(suit).palm_half`, `t` the
///   digits' half thickness and `h = k_wrist_laser_half_extents`: `forward = f`, `up = u`,
///   `right = cross(f, u)`; half extents `h`; centre `P + u * (c + h.y) + f * (b + t - h.z)`.
///   Its bottom face lies on the back of the hand and its front face in the plane `b + t` ahead
///   of the palm centre (the closed hand's foremost plane). Clearance promise: while the left arm
///   is the settled laser arm (switch complete, no melee swing or put-back running) and
///   `aim.target` is at least 0.5 m from `eyePoint(state)`, the segment from `wristLaserPoint` to
///   `aim.target` enters no box of the left hand, for every suit, carrier and pitch in
///   [-45, 45] degrees. No promise in the transient states, for a closer target, or with the laser
///   not shown. Heading covariant and `motion` rules as before. Pure.
[[nodiscard]] WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                          TickPoint now, BodyMotion const& motion = {},
                                          AgentPresentation const& presentation = {});

/// \brief Where the laser beam leaves: the stud's front face centre, `center + forward * h.z` =
///   `P + u * (c + h.y) + f * (b + t)` in `wristLaserBox`'s symbols; the same clearance promise.
/// \pre as `humanArmPoses`.
[[nodiscard]] Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim,
                                           TickPoint now, BodyMotion const& motion = {},
                                           AgentPresentation const& presentation = {});

// humanArmPoses: signature unchanged; \detail "Reload." paragraph as described above.
```

## Acceptance criteria

- For every suit: `wristLaserBox(...).half_extents == k_wrist_laser_half_extents`. Its bottom face centre is `P + u*c` and its front face centre is `P + u*(c + h.y) + f*(b + t)` (within 1e-6 mm).
- `wristLaserPoint` equals the box's front face centre for every suit, carrier and pitch in the promise's range. The clearance promise test passes for every suit, carrier and pitch in [-45, 45] degrees.
- In 3D (mesh, body and capsule suit models) the stud draws in the agent's player colour, not its effect colour.
- During a shotgun break reload, the left arm's `grip == k_fist` at every progress in [0, 1]. In [`k_reload_hand_in`, `k_reload_hand_out`) its `hand_up` has a positive dot product with the held shotgun's `up` (back of the hand up), and its palm centre is on `X(p)` where in reach (as today).
- A pistol magazine reload is unchanged: `hand_up` has a negative dot product with the pistol's `up` mid-reload.
- `kernel_identity_test` passes unchanged. Issue file 26-10-26-09 and its link are gone. `bazel build //...`, `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `wristLaserBox`:
  - each suit (light, medium, heavy) with the settled laser arm, at pitches -45, 0, 45: half extents equal the constant; bottom face on the back of the hand; front face on the front plane;
  - heading covariance: rotate the aim frame by an angle about the vertical, and the box rotates about the body's vertical line by the same angle;
  - translation: moving the body translates the box.
- `wristLaserPoint`: equals `center + forward * half_extents.z`. The clearance promise is tested over suits x carriers x pitches in [-45, 45] (the existing promise test, with its assertions unchanged). Do not test transient states.
- `humanArmPoses`, shotgun break reload:
  - grip `k_fist` at progress 0.05, 0.1, 0.5, 0.9, 0.95 (both blend windows and the hold);
  - mid-hold `dot(left.hand_up, held.up) > 0`;
  - the palm centre on `X(p)` mid-hold when in reach.
  - Pistol magazine mid-hold: `dot(left.hand_up, held.up) < 0` (pins that the pistol is untouched).
  Take progress values from `k_reload_hand_in`/`k_reload_hand_out`, not literals.
- Do not test: the 10/5/15 mm values except through the named constant, colours in the renderer (no GPU in tests), elbow positions.
- Smoke: `kernel_identity_test` unchanged.

## Playtest steps

- P-ARM: extend `tools/scene_viewer/scenes/human_hands_b_laser_melee_reload.sh` with a `reload_shotgun/` block: `--weapons melee,shotgun,chaingun_s,chaingun_m,none,none --do "switch:1@0,fire@300" --at 390,750,1110` (10 %, 50 %, 90 % of the shotgun's 900 ms cooldown), both cameras and sizes. Update the script's header comment (laser: "a small player-coloured stud on the back of the left hand"; reload_shotgun: "the left fist, back of the hand up, at the broken breech").
  - Correct: a fist, knuckles forward, back of the hand up, at the breech; never a palm-up cupped hand.
  - Wrong: palm-up hand, or open or cradle fingers at 390 or 1110.
  - Over-corrected: the hand buried inside the gun body.
- P-ARM: laser block at 800 ms. Correct: a small stud in the player colour, flush on the back of the hand; the beam leaves its front face and clears the fingers. Wrong: the old large effect-coloured box, the stud floating above the hand, or the beam crossing the fist.
- P-ARM: in game, medium suit, hold the marker laser in first and third person at 1280x720: the stud reads as part of the hand, not as a grip.

## Sequencing

1. `k_wrist_laser_half_extents`, `wristLaserBox` and `wristLaserPoint` geometry and docs; update the existing box tests. Build and tests green.
2. `addWristLaserBox` player colour, the three call sites, the `entity_effects.hpp` docs; delete issue 26-10-26-09 and its link.
3. Shotgun reload axes and grip, the `humanArmPoses` doc paragraph, the new tests.
4. Scene script block.

Each step builds on its own. Disjoint from PLAN-thin-weapon-rail (modelling) and from the configure-page plans; it runs in parallel with them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (stud size: developer draft maxima; 0.5 m and [-45, 45] degrees: the existing promise).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; kernel hash checked).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
