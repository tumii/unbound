# PLAN-wrist-laser: a laser box on the left wrist, the left arm pointing it whenever the laser is on, always on with the large weapon, visible to every player

Status: ready
High pair: no
Backlog source: docs/backlog/fix-arms-part-deux.md:
> * while we are at positioning things, the laser pointer shall move the left hand of the weapon and point AND with the heavy weapon be always on (and drawn)
> * the model is simple: a box on the left wrist (it is built-into the suit)

Developer decisions 2026-09-29 (planning session): the left arm points the laser whenever the laser is on (V, or the large weapon held); the laser shall be visible to all players (a wire change). Split out of PLAN-weapon-stow-and-equip because of the wire change.
Concept sources: none in `csvs/` (the V laser is a tool from PLAN-trajectory-preview / PLAN-arm-aim-aids).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Order: after PLAN-weapon-models (it uses the class envelopes only indirectly; no hard dependency). Not in parallel with PLAN-weapon-stow-and-equip (both edit `human_arm_pose.hpp`).

## Goal

The laser becomes a visible piece of the suit and a readable action. A small box sits on every suit's left wrist; when a player lasers (V), their left arm points it at what they aim at and every player sees the beam. A heavy holding its large weapon always has the laser on, which is its aiming aid. This turns a local-only preview tool into something opponents can read.

## Scope

- In:
  1. `PlayerControls::laser_held` (on the wire every tick, like the other controls) and `AgentLook::laser_on` (copied by `step`, on every snapshot); the snapshot and input formats bump one version.
  2. `laserShown(state)`: `look.laser_on` or the current slot carried by the large carrier.
  3. The left arm holds `k_laser` (pointing along the aim) whenever `laserShown(state)`, and for the arm carrier as today.
  4. The wrist laser box: a pose function on the posed left forearm, drawn for every agent in both backends; its front face is the beam origin.
  5. Beams for every agent with `laserShown`, seen by every viewer; the ego's lasered-agent tube as today (now also with the large weapon held).
  6. The scene viewer's input grammar gains a held `laser` control, for the art critic's shots.
- Out (do not add):
  - Any gameplay effect of another player's laser (marking, damage, HUD). The lasered-agent tube stays the lasering player's own preview.
  - Changing the V binding, `marker_laser_toggle`, the laser range or the cast.
  - The marker turret's beams (unchanged).

## Current state

- V: `main.cpp` ~2270 `marker_laser_on = updateHoldOrToggle(&marker_laser_key, levels[k_marker_laser], config.marker_laser_toggle)`, handed to `preview_frame.laser_on` (~3139). It is not in the sim input.
- `src/unbound/physics/agent_input.hpp`: `PlayerControls` (on the wire every tick, `k_inputs`, coasted when missing); `PlayerIntents` (never on the wire). `src/unbound/physics/state.hpp` `AgentLook{view_yaw, view_pitch, aim_target}`; `step()` copies `aim_target` from the controls. `src/unbound/sync/serialization.hpp` `k_snapshot_format_version = 53` (a merge in between may have bumped it; the coder takes the current value + 1); input codec in `serialization.cpp` ~424-464.
- `src/unbound/physics/weapon_pose.hpp` `markerLaserOrigin` (eye-rigid mirror of the hand firing offset), used only by `app/preview_overlays.cpp` and tests.
- `src/unbound/app/preview_overlays.hpp`: `PreviewOverlayInputs::laser_on`, `PreviewOverlays::beam` (the ego's), `lasered_agent`, the lasered-agent tube, `turret_beams` for every viewer.
- `src/unbound/pose/human_arm_pose.hpp` `humanArmPoses`: left `k_laser` (left shoulder + aim * reach * `k_laser_reach_fraction`) for `k_large`/`k_arm` carriers; `HandHold::k_laser`.
- `src/unbound/physics/kernel_identity_test.cc`: the hash covers serialized state, so a layout change re-pins it.

## Design

### Wire and sim

- `PlayerControls::laser_held` (bool, after `attach_held`), encoded and decoded in the input codec, coasted like the other controls.
- `AgentLook::laser_on` (bool); `step()` sets it from the tick's controls (`next.look.laser_on = controls.laser_held`), nothing else reads it in the sim. Snapshot codec carries it with the other look fields; `k_snapshot_format_version` + 1.
- `k_kernel_identity_hash` re-pinned in that commit ("snapshot layout: AgentLook::laser_on").
- main.cpp sets `controls.laser_held = marker_laser_on` on the input it publishes, gated like the other controls (the sim input gate zeroes it while a menu owns the keyboard). Bots, the tutorial boss, the stress client and the scene runner leave it false unless scripted.

### Pose

`src/unbound/pose/human_arm_pose.hpp`:
- `laserShown(state)` as sketched.
- `humanArmPoses`: the left arm holds `k_laser` at the existing target whenever `laserShown(state)` or the current carrier is `k_arm`; otherwise as today. The right hand is unchanged (a side-arm, small or medium gun keeps its right grip while the left arm points). The switch blend of the left target (`ready + (T - ready) * t`) applies as today.
- `wristLaserBox(state, aim, now)`: on the posed left forearm of `humanArmPoses(state, aim, now)` with elbow `E`, wrist `W`, `a = unit(W - E)`: `up` = world up made orthogonal to `a` and normalised (if shorter than 1e-6: `h.right` made orthogonal to `a`); `forward = a`; `right = cross(forward, up)`; half extents `(arm_radius * 3/5, arm_radius * 2/5, arm_radius)` (right, up, forward; engineering: a flat box a hand long on top of the forearm); `center = W - a * (hand_radius + arm_radius) + up * (arm_radius * 9/10 + arm_radius * 2/5)`. That puts it on top of the forearm capsule, its front face one hand radius behind the wrist centre. `wristLaserPoint = center + forward * arm_radius`, the front face centre.

### Drawing

- The box: every agent with a body, in both backends, in the agent's effect colour (like the visor), next to the body draw (3D `addOrientedBox`; 2D the box's (forward, up) face like every box).
- Beams: `PreviewOverlays::beam` (the ego's) is set when `laserShown(ego)` and the ego has a body, from `wristLaserPoint(ego, weaponAimOf(ego), world tick)` to the same cast's end as today, in `effect_color`. New `PreviewOverlays::agent_beams`: for every agent in `world->agents` other than the ego with `laserShown(agent)`, from `wristLaserPoint(agent, weaponAimOf(agent), world tick)` to `castMarkerLaser(*world, *map, agent.agent_id, eyePoint(agent), aimDirFromViewAngles(agent), k_marker_laser_range_mm).end`, in `markerTeamColor(agent.team_id)`, for every viewer (spectators included). Drawn wherever `turret_beams` are drawn. Rebuilt on the same condition as `turret_beams`.
- The lasered-agent tube: when `laserShown(ego)` (V or the large weapon) and the ego's cast ends on an agent, as today.
- `markerLaserOrigin` is deleted (no user left); its tests go with it.
- `app:preview_overlays` includes `pose/human_arm_pose.hpp`: the package edge `app -> pose` exists since PLAN-dev-time-scale (`app:frame_scene -> pose:sub_tick`); add the target-level dep only. If PLAN-dev-time-scale has not merged, add the rule under `# PLAN-wrist-laser`.

### Scene viewer

`tools/scene_viewer/scene_script.hpp`: a held control `laser` in the action grammar, the same form as the other held controls (e.g. `jet`), setting `PlayerControls::laser_held` while held. The grammar doc gains the token.

### Public API sketch

```cpp
// src/unbound/physics/agent_input.hpp, PlayerControls (Doxygen addition):
///   `laser_held`: the wrist laser is on this tick (V held or toggled on). No sim effect; `step()`
///   copies it into `AgentLook::laser_on` so every viewer sees it.
bool laser_held = false;

// src/unbound/physics/state.hpp, AgentLook:
/// This tick's `PlayerControls::laser_held`, replicated so every viewer draws this agent's laser
/// and its pointing arm.
bool laser_on = false;

// src/unbound/pose/human_arm_pose.hpp:
/// \brief Whether `state`'s wrist laser is on: `state.look.laser_on`, or the current slot is
///   occupied and carried by the large carrier (`carrierClass(...) == k_large`; the large weapon
///   always shows the laser). Pure.
[[nodiscard]] inline bool laserShown(PlayerState const& state);

/// \brief The laser box on `state`'s left forearm (plan Design: axes from the posed forearm of
///   `humanArmPoses(state, aim, now)`, half extents `(3/5, 2/5, 1) * arm_radius`, on top of the
///   forearm with its front face one hand radius behind the wrist). Axes unit, orthogonal, `up ==
///   cross(right, forward)`; `forward` is the forearm's direction. Drawn for every agent.
/// \pre as `humanArmPoses`.
[[nodiscard]] inline WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now);

/// \brief Where the laser beam leaves: the front face centre of `wristLaserBox`.
/// \pre as `humanArmPoses`.
[[nodiscard]] inline Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now);
```

`humanArmPoses` Doxygen: "left `k_laser` ... whenever `laserShown(state)` or `c == k_arm`" replaces "`k_large`/`k_arm` -> right `k_ready`, left `k_laser`". The right hand keeps the carrier's rule (`k_large`/`k_arm`: `k_ready`).

`src/unbound/app/preview_overlays.hpp`: `PreviewOverlays::agent_beams` (`std::vector<MarkerBeam>`, in `world->agents` order); `buildPreviewOverlays` Doxygen: `beam` and tube (2) gated by `laserShown(ego)` (with `laser_on` meaning V: `inputs.laser_on` is kept for the frame before the ego's own input reaches the world, so `laser_on || laserShown(ego)`); the beam origin `wristLaserPoint(ego, weaponAimOf(ego), world->tick)`; `agent_beams` as in Design.

## Acceptance criteria

1. `laser_held` round-trips through the input codec; `laser_on` through the snapshot codec; version bumped once; decoding an older version is refused as usual (no back-compat).
2. `step()` sets `look.laser_on` from the controls; nothing else in the sim changes (every physics test but the kernel hash passes unchanged; the hash re-pinned once with the reason).
3. `laserShown` per its Doxygen for every carrier class and the flag.
4. With `laserShown`, the left wrist targets the laser point for every suit, current carrier and pitch -45..+45°, and the right hand is as without the laser.
5. `wristLaserBox` lies on top of the posed left forearm (its bottom face within 1 mm of the forearm capsule's surface along `up`, no point inside the forearm capsule) for every suit and hold.
6. Every viewer's overlays contain one `agent_beams` entry per other agent with `laserShown`, none for others; the ego's beam starts at `wristLaserPoint`.
7. A remote client in a `--host` session sees another player's beam and pointing arm while that player holds V, and sees a heavy's beam while it holds its large weapon.
8. The box is drawn on every agent in both backends.
9. `bazel test //...` green; `scripts/dependency-graph.sh --check` passes (the `app -> pose` package edge from PLAN-dev-time-scale, no other).

## Test contract

Codec (`sync` tests): `laser_held` both values round-trip; `laser_on` both values round-trip in full and delta snapshots.

`step` (physics test): `look.laser_on` equals the tick's `laser_held`, including across a coasted (missing) input.

`laserShown`: classes laser_on true/false × current carrier {side arm, small, medium, large, arm, melee, empty}; true exactly when laser_on, or when the carrier is large.

`humanArmPoses`: with `laser_on` set, the left hold is `k_laser` for every carrier; the right arm equals the same state's without `laser_on`; the switch blend of the left target.

`wristLaserBox` / `wristLaserPoint`: orthonormal right-handed axes, `forward` along the posed forearm, the placement relations of criterion 5, the point on the front face; heading covariance.

`buildPreviewOverlays`: a world with the ego and three others (one with `laser_on`, one heavy holding a large weapon, one plain) gives two `agent_beams` in world order with the documented start, end and colour; the ego's beam starts at `wristLaserPoint`; the ego holding its large weapon without V gets a beam and, when the cast ends on an agent, its tube.

Smoke (network, through the entry points): `net_session_test`-style session with host and one client, the client's agent holding `laser_held`; after a snapshot the host's world has that agent's `look.laser_on` true and the other client's view of it too.

Do not test: box size numbers, colours beyond the documented rule, draw call counts.

## Playtest steps

1. `./play --host` on one machine, `./play --connect <ip>` on another (or two local clients). Player A holds V. Correct, on B's screen: A's left arm points where A aims, a small box on A's left wrist, and a beam from it to where A aims. Wrong: no beam on B, or the beam starts at A's chest.
2. A as a heavy selects the large weapon without pressing V. Correct on both screens: the beam is on, from the left wrist, while the right-shoulder weapon is drawn; it goes off when A switches away.
3. A with a small or medium gun holds V. Correct: the right hand keeps the gun, the left arm leaves the gun and points; release V: the left hand returns to steady the gun.
4. Local play: the box is on every suit's left wrist (bots too), in 3D and in the 2D side view.

## Sequencing

1. Wire and sim: the two fields, `step`, codecs, version bump, kernel hash re-pin, main sets `laser_held`; codec and step tests. Nothing draws it yet.
2. Pose: `laserShown`, the new left-arm rule, `wristLaserBox`/`wristLaserPoint`; tests.
3. Drawing: the box in both backends; preview overlays (origin, `agent_beams`, gates), delete `markerLaserOrigin`, the `app:preview_overlays` target dep on `//src/unbound/pose:human_arm`; tests.
4. Scene viewer `laser` control.

## Out of scope / follow-ups

- A beam colour per player (the roster's effect colour) instead of the team colour.
- An audible cue for being lasered.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new package edge beyond `app -> pose`, introduced by PLAN-dev-time-scale.
- [x] Simulation invariants hold: the new state is a copied control, fixed layout, no sim effect.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
