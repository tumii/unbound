# PLAN-thruster-preaim-hover-fan: pods aim where you steer, flames stay lit while they turn, a fan while hovering still

Status: ready
Pair: normal (recommendation: the firing and slew rules decide it more than the look; two modules, about ten files)
Backlog source: docs/backlog/jet-animation-and-hover-in-place.md: "improve thruster animation: thrusters point into the direction you are steering, independent on whether jet is pressed or not; jet starts fireing with 50ms delay, which is the time from idle thrusters to the fireing direction; when direction is changed while fireing, it is fine to see the sweep rather than an instant jump in direction." and "optically: when close to standstill point all jets outwards (shoulders to top left/right, waist to straight left/right, main thrusters: fan, feet: bottom left/right, for heavy: each foot bottom left/right)".
Concept sources: `guidance/unbound - movement.csv` row ",only jet,apply force that cancels gravity (used to hover)" (the hover itself landed with `PLAN-hover-in-place`; this plan only draws it).
Owner of the plan: planner + developer.

## Goal

- **Pre-aim:** the pods turn toward the exhaust the steering asks for before the jet burns, so pressing jet with a direction held lights them at once.
- **Lit while turning:** a firing pod keeps its flame while it turns to a new direction, instead of blacking out on every strafe flip.
- **Hover fan:** a slow hover shows a symmetric fan of outward flames instead of one column straight down.
- **Why:** the jet reads as a pilot's response and not as a state switch (TARGET: readable movement).

## Scope

- In:
  - `thrusterDemand` resolves the agent's steering from its replicated `look.held` and `look.view_yaw` under the frame's movement constraint. It gains the pre-aim case, the hover case (the fan when slow) and the zero-thrust hover;
  - `thrusterPodPoses` draws pre-aimed pods dark and hover-fan pods on their role's fan direction;
  - `slewedThrusterPodPoses` keeps a pod's flame lit while it turns, if it was lit the frame before;
  - a new animation leaf with the fan table;
  - the `lit` memory in `ThrusterAimHoldEntry`;
  - the renderer passes the frame's constraint;
  - the existing tests that follow the new hover gate;
  - one scene script.
- Out:
  - any sim, wire or snapshot change: the hover physics is `PLAN-hover-in-place`'s, and `k_thruster_slew_rate_rad_s` (900°/s) stays;
  - flames checked along a mid-turn axis (a sweeping flame may cross the body for up to about 100 ms; accepted, see Design);
  - the other items of ISSUE 26-11-14-17 ((b) to (g));
  - pre-aim for agents whose thrusters are not drawn (`observeUndrawnThrusters` keeps its early-out on `!lit`).

## Decided with the developer (planner session 2026-11-29)

- Presentation only. The 50 ms is visual: thrust starts on the press tick as today. A pod lights when its drawn axis reaches its target.
  - From idle `k_thruster_idle_axis` (down-back) to straight back or straight down is 45°, which is 50 ms at 900°/s.
  - The hover fan's directions lie up to 120° from idle (the shoulder's up-out), so a shoulder lights about 133 ms after a hover press.
- Pre-aim:
  - While not jetting, a pod's target is the axis the firing rule gives it for the exhaust `-unit(walk + z ẑ)` with every pod dark. `z` (`held.thrust_z`) counts only while `held.jet_held` (planner decision: otherwise up and down are jump and ski).
  - With no move key and no `z`: idle as today.
- Lit while sweeping: a firing pod keeps its flame along its drawn axis while it turns. Only a pod lighting from dark waits until it arrives. This closes ISSUE 26-11-14-17 items (a) and (h).
- Hover fan:
  - When: the agent jets, `jetHovers(walk, z)` holds and `|velocity| < 500 mm/s` (planner decision).
  - What: each pod targets its role's fan direction in its bone's `(right, forward, up)` axes, with `σ = +1` on the right twin and `-1` on the left:
    - `k_shoulder`: up-out `(σ, 0, 1)/√2`;
    - `k_waist`: straight out `(σ, 0, 0)`;
    - `k_heel_outer`: down-out `(σ, 0, -1)/√2`;
    - `k_heel_inner`: down-in `(-σ, 0, -1)/√2`;
    - the mains, at angle `θ` out from straight down, `(σ sin θ, 0, -cos θ)`: `k_main_rear` 15°, `k_main_lower` 30°, `k_main_upper` 45°, `k_main_lower_outer` 60°.
  - Above 500 mm/s a hover draws its pods along `-jet_thrust_dir`, the braking thrust.
- Zero-thrust hover (planner decision): a climbing hover's `jet_thrust_dir` can be zero (`state/agent.hpp`). With squared length `<= 0.25`, the hover is drawn unlit:
  - slow: the fan, every pod dark;
  - otherwise: pre-aimed to straight down, every pod dark.
  A downward thrust is drawn as any other exhaust.

## Current state

- `src/unbound/render/entity_effects.cpp:327` `thrusterDemand`:
  - jetting: lit, exhaust `-normalized(jet_thrust_dir)` or `(0, 0, -1)` when the squared length is `<= 0.25`;
  - ski-lock assist: lit, exhaust `(b.x, b.y, -b.z)`;
  - otherwise: dark, exhaust `(0, 0, -1)`.
- `entity_effects.cpp:378` `thrusterPodPoses`: `thrusterFiring(..., demand.exhaust, demand.lit, ...)`. A dark pod under a lit demand takes `darkPodAxis` (line 347); without a lit demand every pod rests on `idle_axis`.
- `entity_effects.cpp:437` `slewedThrusterPodPoses`: `firing = poses.pods[i].firing && pod_aim.on_target`. This is ISSUE 26-11-14-17 (a) and (h).
- `src/unbound/animation/thruster_slew.hpp`: `ThrusterAimHoldEntry {axis_in_bone, count, last_ns, seen}` and `resolveThrusterAims`, which snaps after a gap over 1 s.
- `unbound/kinematics/steer.hpp` (target `//unbound/kinematics:steer`, landed with hover-in-place): `steerAxes`, `steerViewForward`, `steerWalkDirection` and `jetHovers`. The sim composes them in `src/unbound/physics/agent_drive.cpp:33` `moveKeys`. `jetThrust` (line 74) hovers when `jetHovers(keys.walk, keys.z)` with `keys.z = held.thrust_z`. Otherwise its thrust is along `normalized(walk.x, walk.y, z)`.
- `unbound/state/agent.hpp` `AgentLook::held`: this tick's `HeldControls`, replicated, read by nothing in the sim. Next to it: `view_yaw`, and `body.velocity` (`Vec3<ExactSpeed>`; `jetThrust` reads it as `Vec3<Speed>{velocity}`).
- `src/unbound/render/renderer_api.hpp:317` `FrameScene::aim_clamp` (`std::optional<Slice>`). `unbound/state/rules.hpp` has `clampedTo(Slice)` and `freeHeading()`.
- `src/unbound/render/renderer3d_impl.cpp`:
  - `addThrusters` calls at 1860, 1945 and 1982;
  - `observeUndrawnThrusters` (885; called at 1796, 1808 and 1989) calls `thrusterDemand(...).lit` and `drawnThrusterPodPoses`.
- Tests that build a jetting state without move keys, and that become hovers under the new gate:
  - `src/unbound/render/entity_effects_test.cc`, 8 states with `jetting = true`, such as `ThrusterDemandTest.JettingWithThrustExhaustsAgainstIt` and `ThrusterPodPosesTest` cases;
  - `tests/render_sim/thruster_slew_step_world_test.cc:136` (jet with no keys);
  - `tests/render_sim/thruster_orbs_step_world_test.cc:108` (phase 1 without `move_forward`).
- `docs/issues/low-26-11-14-17-thruster-slew-leftovers.md`: items (a) and (h) close here.

## Design

Modules: `//src/unbound/animation` (new leaf, one field) and `//src/unbound/render`. The new edges are render → `//unbound/kinematics:steer` and render → `//unbound/state:rules`; both are allowed (`scripts/dependency_rules.txt`: render reaches kinematics and state). No sim, wire or thread change.

1. `src/unbound/animation/thruster_hover_fan.hpp` (new, header-only, `cc_library` `thruster_hover_fan`, deps `//unbound/common:vec3` and `//unbound/modelling:suit`):
   - `k_thruster_hover_fan_speed_mm_s = 500.0`;
   - `thrusterHoverFanAxis(role, side)`, the table above.
   Data apart from the rule; no other code in the leaf.
2. `thruster_slew.hpp`: `ThrusterAimHoldEntry` gains `std::array<bool, k_max_thrusters> lit{}`. `resolveThrusterAims` neither reads nor writes it.
3. `entity_effects.hpp/.cpp`:
   - `ThrusterDemand` gains `aimed` and `hover_fan`. `thrusterDemand`, `thrusterPodPoses`, `drawnThrusterPodPoses` and `addThrusters` take a trailing `unbound::MovementConstraint const& constraint = unbound::freeHeading()`. The 44 calls in `entity_effects_test.cc` and the render_sim tests compile unchanged.
   - Rules as in the sketch.
   - New BUILD deps of `:entity_effects`: `//src/unbound/animation:thruster_hover_fan`, `//unbound/kinematics:steer` and `//unbound/state:rules`.
4. `renderer3d_impl.cpp`:
   - Once per frame: `unbound::MovementConstraint const steer_constraint = s.aim_clamp ? unbound::clampedTo(*s.aim_clamp) : unbound::freeHeading();`.
   - Pass it to the three `addThrusters` calls, to `observeUndrawnThrusters` (new trailing parameter `unbound::MovementConstraint const& constraint`) and from there to `thrusterDemand` and `drawnThrusterPodPoses`.
   - Add `//unbound/state:rules` to `:backend_3d` only if the unused-deps check asks for it.
5. Shared predicate: render composes `steerAxes`, `steerViewForward`, `steerWalkDirection` and `jetHovers` exactly as `moveKeys` and `jetThrust` do. No second hover rule exists.
6. Sweep without a fresh firing check: a pod lit at its old target stays lit along its slewed axis for at most the turn time: a 90° strafe flip takes 100 ms, a full reversal 200 ms. Its flame is not re-checked against the body on the way. Accepted: presentation, and the developer chose "fine to see the sweep".
7. Measured (probe fan-1, `generated/probe/fan-1/`, BASE ac23b32): `thrusterPodAllows` passes every fan direction for every pod of every suit at every tuck step `0..8`, at rest. So the fan table is used as decided, with no replacement. Sanity passed: `k_main_lower` straight down is allowed at every step, and twins are symmetric.

### Public API sketch

`src/unbound/animation/thruster_hover_fan.hpp`:

```cpp
// The hover fan: the outward exhaust each thruster role shows while its agent hovers nearly
// still. Presentation only; data apart from the rule (render/entity_effects.hpp). Header-only.
namespace unbound {

/// \brief The speed (mm/s) below which a hovering agent's pods show the hover fan instead of the
///   braking thrust (engineering).
inline constexpr double k_thruster_hover_fan_speed_mm_s = 500.0;

/// \brief The hover-fan exhaust of a pod with `role` on `side`, unit, in its bone's `(right,
///   forward, up)` axes.
/// \detail With `σ = 1` on `k_right` and `-1` on `k_left`: `k_shoulder` `(σ, 0, 1) / √2` (up and
///   out); `k_waist` `(σ, 0, 0)` (straight out); `k_heel_outer` `(σ, 0, -1) / √2` (down and out);
///   `k_heel_inner` `(-σ, 0, -1) / √2` (down and in); the mains `(σ sin θ, 0, -cos θ)` with `θ`
///   15° (`k_main_rear`), 30° (`k_main_lower`), 45° (`k_main_upper`), 60° (`k_main_lower_outer`)
///   out from straight down. Twins mirror in `right`; no component forward. Pure.
[[nodiscard]] Vec3<double> thrusterHoverFanAxis(ThrusterRole role, ThrusterSide side);

}  // namespace unbound
```

`src/unbound/animation/thruster_slew.hpp`, in `ThrusterAimHoldEntry`:

```cpp
    /// Whether each pod was drawn firing when the entry was last resolved: written by the renderer
    /// after `resolveThrusterAims` (render/entity_effects.hpp `slewedThrusterPodPoses`); neither
    /// read nor written by `resolveThrusterAims`. All false in a new entry.
    std::array<bool, k_max_thrusters> lit{};
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief What a suit's thrusters want this frame: the world exhaust direction, whether they are
///   lit, whether the pods aim along `exhaust` at all (lit, or pre-aimed while dark), and whether
///   they show the hover fan instead.
struct ThrusterDemand {
    unbound::Vec3<double> exhaust;  ///< unit, world
    bool lit = false;
    bool aimed = false;
    bool hover_fan = false;
};

/// \brief The thruster demand of `state`, whose drawn board (feet) faces `board_up`, steered
///   under `constraint`.
/// \pre `board_up` unit.
/// \detail With `h = state.live.look.held`, `A = steerAxes(h)`, `w =
///   steerWalkDirection(constraint, steerViewForward(state.live.look.view_yaw), A.x, A.f)`
///   (kinematics/steer.hpp, the sim's own composition), `t = state.live.body.jet_thrust_dir`,
///   `has_thrust = |t|² > 0.25`, `slow = |state.live.body.velocity| < k_thruster_hover_fan_speed_mm_s`
///   (mm/s; animation/thruster_hover_fan.hpp). By case, first match:
///   - `state.live.body.jetting` and `jetHovers(w, A.z)` (a hover): `hover_fan = slow`,
///     `aimed = true`, `lit = has_thrust`, exhaust `-normalized(t)` when `has_thrust`, else
///     `(0, 0, -1)`. So a hover with zero thrust (a climb braked by gravity alone) is dark.
///   - `state.live.body.jetting`: lit, aimed; exhaust `-normalized(t)` when `has_thrust`, else
///     `(0, 0, -1)`.
///   - `presentation.ski_lock_assisting`: lit, aimed; exhaust `(board_up.x, board_up.y,
///     -board_up.z)`. With a level `board_up` of (0, 0, 1) the exhaust is (0, 0, -1).
///   - `d = (w.x, w.y, h.jet_held ? A.z : 0)` with `|d|² > 1e-9` (pre-aim: the exhaust a jet would
///     burn along if pressed now): not lit, aimed, exhaust `-normalized(d)`.
///   - otherwise: not lit, not aimed, exhaust `(0, 0, -1)`.
///   `hover_fan` implies `aimed`; `lit` implies `aimed`. With `FrameScene::body_motion` off the
///   renderer poses the feet unrolled, so the `board_up` it passes is world up. Pure.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
[[nodiscard]] ThrusterDemand thrusterDemand(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::Vec3<double> const& board_up,
    unbound::MovementConstraint const& constraint = unbound::freeHeading());
```

`thrusterPodPoses`: the same parameters plus the trailing `constraint` (default `freeHeading()`). The `\detail` replaces the sentence from "with `D = thrusterDemand(...)`" through "when `D` is not lit, `axis == idle_axis`" with:

```cpp
///   with `D = thrusterDemand(state, presentation, torso.bones[k_right_foot].up, constraint)`:
///   - `D.hover_fan`: pod `i` with `v_i = F_i(thrusterHoverFanAxis(role_i, side_i))` (its bone's
///     axes to world): `firing = D.lit && thrusterPodAllows(state.spawn.suit_type, clearance,
///     inputs, i, v_i, k_thruster_flame_length_mm)`; `axis = v_i` when firing, else the calm pose
///     below with `v_i` in place of `D.exhaust`.
///   - otherwise: `fires = thrusterFiring(state.spawn.suit_type, clearance, inputs,
///     detail::headingBasis(aim.frame).horizontal, D.exhaust, D.aimed,
///     k_thruster_flame_length_mm)`; `firing = fires[i].firing && D.lit`; `axis = fires[i].axis`
///     unless `D.aimed` and `!fires[i].firing`, when it is the calm pose. So a pre-aimed pod
///     (`D.aimed`, not lit) points where it would fire and fires nothing; when `D` is not aimed,
///     `axis == idle_axis` and nothing fires.
```

The calm-pose paragraph stays as written, with "a dark pod under a lit `D`" read as "a dark pod under an aimed `D`", for the direction it is given (`D.exhaust`, or `v_i` in the fan).

`slewedThrusterPodPoses`: the brief becomes "…and `firing` kept on pods that have reached their axis or were drawn firing the frame before". In the `\detail`, `firing = poses.pods[i].firing && aims[i].on_target` becomes:

```cpp
///   `firing = poses.pods[i].firing && (aims[i].on_target || L_i)`, `L_i` the entry's `lit[i]`
///   (animation/thruster_slew.hpp) as it stood before this call (false for a new entry); then the
///   entry's `lit[i] = firing` for `i < poses.count`. So a pod that was firing keeps its flame along
///   its turning axis until its target stops firing, and a pod lighting from dark waits until it
///   arrives. A second call with the same `pose_ns` and the same poses returns the same result.
```

And "So a firing pod's axis is exactly the one `thrusterPodPoses` gave it" becomes "So a pod that lights from dark does so on exactly the axis `thrusterPodPoses` gave it; a pod kept lit through a turn fires along its drawn axis, which `thrusterPodAllows` did not check".

`drawnThrusterPodPoses` and `addThrusters`: a trailing `unbound::MovementConstraint const& constraint = unbound::freeHeading()`, passed to `thrusterPodPoses`. `addThrusters`' sentence "A pod still turning toward its axis is drawn dark" becomes "A pod turning toward its axis is drawn dark unless it was drawn firing the frame before (`slewedThrusterPodPoses`)".

### Blast radius

- `//src/unbound/animation:thruster_slew`: 46 rdeps (one field added; API-stable).
- `//src/unbound/render:entity_effects`: 23 rdeps.
- The new `:thruster_hover_fan` leaf has no rdeps yet.
- `//unbound/kinematics:steer` (321) and `//unbound/state:rules` are only included, not changed.
- Size: about ten files in two modules:
  - `animation/thruster_hover_fan.hpp` (new), `animation/thruster_slew.hpp`, `animation/BUILD.bazel`;
  - `render/entity_effects.hpp/.cpp`, `render/renderer3d_impl.cpp`, `render/BUILD.bazel`;
  - `render/entity_effects_test.cc`, `tests/render_sim/thruster_slew_step_world_test.cc`, `tests/render_sim/thruster_orbs_step_world_test.cc`;
  - one scene script.
  About 80 coder turns.

### Derived data

None:
- no kernel hash, snapshot version, hold table, layout or baked map changes;
- `buildThrusterClearance` tables are unchanged, and the fan only queries them;
- `docs/status/presentation.md` (thrusters) is updated by the orchestrator on landing.

## Acceptance criteria

1. `thruster_hover_fan.hpp` exists with the sketch's declarations. Every fan axis is unit, has zero forward component and mirrors between twins (a test in `//src/unbound/animation`).
2. A hand-built state with no move key, `jetting`, velocity 0 and a non-zero `jet_thrust_dir` has `hover_fan`, `aimed` and `lit`. Every pod of every suit fires along `F_i(thrusterHoverFanAxis(role_i, side_i))` (fan-1: every fan direction is allowed at rest at every tuck step).
3. The same state with velocity `(k_thruster_hover_fan_speed_mm_s + 1, 0, 0)` mm/s is not `hover_fan`, and its exhaust is `-normalized(jet_thrust_dir)`.
4. A hover with `jet_thrust_dir` zero is aimed and not lit, and no pod fires, slow or fast.
5. Not jetting, with `move_forward` held at view yaw 0 under `freeHeading()`, the demand is aimed, not lit, with exhaust `(-1, 0, 0)`. Every pod of every suit fires nothing, and every pod's axis equals what the same state jetting along `(1, 0, 0)` gives it.
6. Not jetting, with `thrust_z = 1` and no jet held, the demand is not aimed. With `jet_held` and `thrust_z = 1` (energy empty, so not jetting) it is aimed with exhaust `(0, 0, -1)`.
7. Under `clampedTo(slice)`, `move_right` pre-aims the exhaust to `-slice.direction`, whatever `view_yaw` and `move_forward` are.
8. `slewedThrusterPodPoses`: a pod firing at frame `n` whose target turns at frame `n+1` stays firing on every frame of the turn. A pod lighting from dark is dark until `on_target`. Two calls with one `pose_ns` give the same result.
9. ISSUE 26-11-14-17 (a) and (h): `tests/render_sim/thruster_slew_step_world_test.cc` asserts that after releasing a held strafe in flight, a pod is firing on every frame between the release and the end of its turn if it fires both on the frame before the release and once its turn is complete.
10. Every existing test passes. A test changed to follow the hover gate sets `look.held.thrust_z = 1` (or a move key) on a state meant as a directed jet, and keeps its intent. The coder lists every test it changed in its report.
11. `tools/run_tests.sh` and the merge gates pass.

## Test contract

`thrusterHoverFanAxis(role, side)`: every role and side.
- Unit within 1e-12.
- `forward == 0`.
- Mirror: `right(k_left) == -right(k_right)`, other components equal.
- `up > 0` exactly for `k_shoulder`, `== 0` for `k_waist`, `< 0` for the rest.
- `right` points away from the body (`σ right > 0`) for every role but `k_heel_inner`, where it is `< 0`.
- The mains' angle from straight down increases in the order rear, lower, upper, lower_outer.
- Do not pin the angle values.

`thrusterDemand` input classes, each with the expected `lit`, `aimed`, `hover_fan` and exhaust:
- jetting-hover slow;
- jetting-hover at or above the speed (boundary: one unit inside and one outside `k_thruster_hover_fan_speed_mm_s`, with velocity in whole mm/s);
- jetting-hover with zero thrust (squared length 0.25 and 0.26 as the boundary pair);
- directed jet (a move key, or `thrust_z != 0`);
- ski assist;
- pre-aim by move key (free heading: all eight key combinations including diagonals; clamped: `move_x` only);
- pre-aim by `z` only with `jet_held`;
- `z` without `jet_held` (not aimed);
- opposite keys held (left and right: `x = 0`);
- idle.

`thrusterPodPoses`, every suit:
- hover fan: every pod `firing == lit`, axis equal to its fan axis in world (fan-1 measured every one allowed);
- a pre-aimed state: no pod fires, and each axis equals the axis the lit state with the same exhaust gives;
- not aimed: idle axes.

`slewedThrusterPodPoses`:
- lit-through-turn;
- dark-until-arrival;
- the target goes dark mid-turn, so the pod goes dark at once;
- a new entry (`lit` all false);
- the same-`pose_ns` idempotence;
- a snap after over 1 s, so on target and lit at once.

Smoke: a render_sim run with `jet` and `move:r` then `move:l` mid-burn keeps at least one pod firing on every frame of the flip. A run with `move:f` then `jet` pressed lights its pods on the press frame (pre-aimed).

Do not test:
- the slew rate;
- the 500 value;
- the fan angles;
- exact frame counts of a turn;
- flame look.

## Playtest steps

P-REN-136, Thrusters pre-aim, stay lit through turns, fan in a still hover:
- Setup: `./play`, each suit, third person at 1280x720, flat map.
- Run forward without jet:
  - correct: the pods point back (and down where back is blocked), dark;
  - wrong: idle down-back pose while running.
- Press jet while running:
  - correct: flames appear on the press, with no visible turn;
  - wrong: a visible 50–100 ms dark turn first.
- Strafe right, then left, mid-air with jet held:
  - correct: the flames sweep across without going out;
  - wrong: all flames vanish for a moment;
  - over-corrected: the flames jump instantly to the new side.
- Release every key and keep jet held in the air until still:
  - correct: shoulders up-out, waist (heavy) straight out, mains fanned (light a V, heavy four angles), feet down-out (heavy: inner feet down-in), flames on all;
  - wrong: one column straight down, or the fan while still moving fast.
- From standing, press jet with no direction:
  - correct: the mains light after a short turn, and the shoulders last (about 0.13 s).

## Sequencing

1. Animation:
   - add `thruster_hover_fan.hpp` with its `cc_library`;
   - add `ThrusterAimHoldEntry::lit`.
   Builds on its own; no behaviour change.
2. Render:
   - `ThrusterDemand` fields, the constraint parameters (defaulted), and the `thrusterDemand` and `thrusterPodPoses` rules;
   - `slewedThrusterPodPoses` with the `lit` memory;
   - the Doxygen as sketched;
   - the BUILD deps.
   In the same commit, make the hover-gate tests follow (acceptance criterion 10): `entity_effects_test.cc`'s jetting states and the two render_sim tests named in Current state. Run `bazel test --config=quiet //src/unbound/render:entity_effects_test //tests/render_sim/...`.
3. `renderer3d_impl.cpp`: `steer_constraint` and its passing; the `observeUndrawnThrusters` parameter.
4. Scene script `tools/scene_viewer/scenes/thruster_preaim_a.sh`. Team 1 (CORE), mesh, `--map flat --spawn-xy 0,0`, 1280x720; one run per suit (light, medium, heavy), all shot times multiples of 10 ms:
   - (a) `--camera side --distance 3000 --do "move:f:1000@0,jet:400@600" --at 500,590,600,610,620`;
   - (b) `--camera back --distance 3000 --do "jet:1200@0,thrust_z:u:1200@0,move:r:500@0,move:l:700@500" --at 490,500,510,520,530,560,600`;
   - (c) `--camera back --distance 3000 --do "jump@0,jet:2000@100" --at 1500,2000`.
   Header: correct and wrong as in the playtest step.
5. `tools/run_tests.sh --config=quiet` and the merge gates.

This plan conflicts with any plan editing `render/entity_effects.*` or `animation/thruster_slew.hpp`; F2 and F3 of `PLAN-backside-finish` touch neither.

Orchestrator on landing:
- tick ISSUE 26-11-14-17 (a) and (h) in the issue file;
- add P-REN-136;
- update `docs/status/presentation.md` (pre-aim, lit sweep, hover fan).

## Probes

- fan-1: `generated/probe/fan-1/`, BASE ac23b32. `thrusterPodAllows` along each pod's fan direction at rest, every suit and tuck step 0–8: all allowed. Sanity passed: `k_main_lower` straight down allowed at every step on every suit; twins symmetric.

## Out of scope / follow-ups

- Re-checking a sweeping flame against the body (accepted for the sweep's duration).
- Pre-aim for undrawn agents (jet trail only).
- ISSUE 26-11-14-17 (b) to (g).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source:
  - 900°/s from `thruster_slew.hpp`;
  - 45° to 50 ms and 120° to 133 ms recomputed from it;
  - 500 mm/s is engineering;
  - the fan table is the developer's, measured allowed (fan-1).
- [x] Current state cited from code read for this plan.
- [x] The geometric premise (fan directions allowed) carries probe fan-1; derived data: none.
- [x] P-REN-136 is free (the last is P-REN-135); ISSUE 26-11-14-17 exists; shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] New edges render → kinematics:steer and render → state:rules are allowed.
- [x] Blast radius filled in; the animation field edit is its own step.
- [x] No simulation change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
