# PLAN-flight-leg-swing: Legs swing into the jet plume in flight

Status: ready
Pair: normal
Backlog source: the developer's request in the planning session (no backlog file), verbatim:
> In addition to the whole body lean, the models' feet shall always swing into the thrust direction, e.g., when going upwards left, the feet point downwards right (like the jet plume). Animation shall happen like the thrusters: already on direction input, independent of whether thrusters are already firing or not. Exceptions:
> * downwards jet (any of the 9 directions) => nothing to do put feet down (current status);
> * flat jet (no up or down): feet move only to about 45 degree, like sidewards/upwards, i.e., within their natural joint limits (no, the model shall not do splits...);
> * if approaching ground/an attachable surface: feet swing towards the ground/surface, so they are in position before the model lands (normal anmiations can presume there); this naturally also includes when the model is already skiing/attached; only when the acceleration is clearly away from the ground, change to the new adaptive stance.

Decisions taken with the developer while planning: a pure up-jet keeps today's flight tuck, and so do the down-jets. The legs swing straight and rigid about the hips. The angle limit is engineering, not a hard 45: the legs line up with the plume where the joints allow. Sideways the swing stops at 35 degrees, and the small thigh overlap that leaves is accepted (a scissor stagger was probed and does not clear the thighs). Feet come down for landing when ground lies within 1.5 m below or within 0.4 s ahead along the flight path; any up-jet keeps the swing even near the ground.
Concept sources: none. `guidance/` has no row on drawn leg poses; `unbound - movement.csv` covers jet physics only, and this plan does not change it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A flying suit's legs point where its jet plume goes: steer up-left and the straight legs swing down-right, steer flat forward and they swing back. The legs move on steering input exactly as the thruster pods pre-aim, before the jet lights. Near the ground or a surface the legs stay in today's landing-ready pose, so touchdown and ski or attach animations start from the pose they assume. The flight then reads as thrust-driven, which TARGET's movement-first game needs, and the probe shows the swing also keeps most main flames out of the thighs (issue 26-11-25-16).

## Scope

- In:
  - A new leaf rule `animation/leg_swing.{hpp,cpp}`. It holds the steered jet direction shared with the thruster pre-aim, the swing (direction and angle in the leaned body's frame, with the 55 degree cap and the 35 degree sideways limit), the swung foot step and the foot angles.
  - `bodyMotionTarget` and `resolveBodyMotion` take a defaulted `LegSwingInput`. Under the flight rule (airborne, not skiing, not locked, not preparing) a swing replaces today's flight tuck on both feet. Without input everything is bit for bit today's.
  - A new render leaf `render/landing_approach.{hpp,cpp}`: whether a surface is near (two casts from the feet).
  - The 3D renderer passes the input for every drawn suit, the ego included. `thrusterDemand`'s pre-aim reads the shared steered direction.
  - The body-motion promise C (airborne guns clear) extended to swung legs, and a recorded thigh-overlap deviation for sideways swings.
  - A scene script for the art critic.
- Out (do not add):
  - Turning the soles toward an approaching wall before a ski lock. Near any surface the legs keep today's flight pose, and the lock pose takes over when the lock starts.
  - Thruster clearance tables for swung legs. The table stays chosen by `thrusterTuckStep(flightTuckOf(...))`; the probes measured flames with exactly that choice.
  - A wider in-flight hip stance that would allow 45 degrees sideways without thigh overlap.
  - The 2D renderer (pose rules are 3D only).
  - Any sim, wire or kernel change.

## Current state

- Flight legs: `src/unbound/animation/body_motion_drive.hpp` `bodyMotionTarget`, flight branch (`else if (!presentation.ski_preparing)`): `root_pitch`/`root_roll` lean up to `k_air_lean_max` (15 deg) with horizontal velocity, and both feet are `flightTuckStep(suit, flightTuck(root_pitch))` (thighs forward by 2.5 times a forward lean, cap 40 deg, shins at rest orientation). `foot_pitch = foot_roll = 0`. The branch runs whenever neither `body.grounded` nor `structure_supported` is set and the suit is not locked or preparing, including `body.skiing` while airborne.
- Smoothing: `resolveBodyMotion` keeps one smoothed `flight_feet` step (`BodyMotionHoldEntry::flight_feet`), moved toward `F(target) = target.right_foot` (documented as "equal on both feet"). `foot_pitch`/`foot_roll` blend through `approachBodyMotion` (time constant `k_body_motion_time_constant_ns`, 120 ms).
- Leg posing: `animation/body_motion.hpp` `torsoSkeletonPose`. Each ankle target is the foot's rest place plus `FootStep` along the root axes (`detail::legAnkleTarget`), solved by `solveTwoBone` with the knee hint `T.forward`. The foot axes are pitched by `foot_pitch + step.pitch`, then rolled by `foot_roll`. `FootStep::lift >= 0` is a precondition. Every suit's rest hip-to-ankle vector is plumb, `(0, 0, -restLegLength)`: light 865, medium 945, heavy 1020 mm (probe leg-swing-1).
- Thruster pre-aim: `src/unbound/render/entity_effects.cpp` `thrusterDemand`. Not jetting, no lock assist: `wanted = (w.x, w.y, held.jet_held ? A.z : 0)` with `A = steerAxes(held)` and `w = steerWalkDirection(constraint, steerViewForward(view_yaw), A.x, A.f)` (`unbound/kinematics/steer.hpp`). It pre-aims along `-normalized(wanted)` when `|wanted|^2 > 1e-9`. A directed jet's sim thrust is the unit vector of `(walk, z)` (`src/unbound/physics/agent_drive.hpp` `jetThrust`), so a straight up-jet climbs at 45 degrees from vertical and an up-diagonal at 54.7.
- Renderer: `src/unbound/render/renderer3d_impl.cpp` `resolveBodyMotions(FrameScene const& s)` calls `resolveBodyMotion(m_body_motion_hold, state, aim, s.pose_ns, presentation)` for the ego and every agent. The steering constraint used for the pods is `s.aim_clamp ? unbound::clampedTo(*s.aim_clamp) : unbound::freeHeading()` (same file, `render.agents` phase).
- Thruster table: `thrusterPodPoses` takes the table `clearance[s][thrusterTuckStep(flightTuckOf(suit, motion))]` (`render/entity_effects.hpp`). `flightTuckOf` reads the smaller forward foot step.
- Surface casts: `src/unbound/world/jet_clearance.hpp` `clearanceAlong` (terrain columns and structures, thread-safe). `render/contact_shadow.{hpp,cpp}` already casts once per drawn suit per frame (step 100 mm).
- Ski approach: `AgentPresentation::ski_preparing` (ski held, a surface within `k_ski_prepare_range` = 1 m toward which the velocity points).
- Issues: `low-26-11-25-16-main-flames-pass-legs.md` (main flames through the thighs on a down-forward exhaust; partly improved, stays open), `low-26-10-01-12-body-animation-taste.md` (taste; untouched).
- Status: `docs/status/animation.md` "In flight with a forward lean both legs seat (`flightTuck` ...)".

## Design

Presentation only. Modules: `animation` (new leaf, one header edit) and `render` (new leaf, two `.cpp` edits, BUILD), plus one scene script. New first-party edges: `render:landing_approach -> state`, `render:landing_approach -> world`, `render:backend_3d -> render:landing_approach` (added to `scripts/dependency_rules.txt`). `animation:leg_swing` uses only allowed edges (`animation -> kinematics, state, modelling`), and `render:entity_effects -> animation` and `render:backend_3d -> animation` exist already.

### The rule

With `d` the steered jet direction (world, unnormalized; the pods' pre-aim vector), the swing exists iff all of these hold:
- `d` has a horizontal part (`d.x^2 + d.y^2 > 1e-9`). A pure up-jet, a hover and no input give no swing.
- `d.z >= 0`. A down-jet gives no swing.
- Not near a surface, or `d.z / |d| >= k_leg_swing_lift_away_min_z` (0.5, 30 degrees above horizontal). Near the ground every up-jet with a direction keeps the swing (unit z 0.707 straight, 0.577 diagonal); a flat jet does not.

The exhaust `e = -d / |d|` expressed in the root frame `T` gives `(e_r, e_f, e_u)` and `s = hypot(e_r, e_f)`. The legs swing toward `(e_r, e_f) / s` by `min(atan2(s, -e_u), k_leg_swing_max)`. When the sideways part `|t_r| sin(angle)` exceeds `sin(k_leg_swing_side_max)`, the angle becomes `asin(sin(k_leg_swing_side_max) / |t_r|)`. `T` is `torsoSkeletonPose`'s root: the heading basis pitched by `root_pitch`, then rolled by `root_roll`. Within the caps the legs therefore point exactly along the plume. For example, an up-forward jet while leaning forward 15 degrees swings the legs back 30 degrees relative to the body, which is 45 degrees in the world, along the exhaust.

Applied to the motion, under the flight rule and `!body.skiing` only: both feet get `legSwingStep(suit, swing)`, which includes its pitch, and `foot_roll = legSwingFootRoll(swing)`. That replaces the tuck. Everything else in the motion, `foot_pitch` included, stays as the flight rule sets it. In every other case (no swing, on foot, locked, preparing, skiing) the motion is exactly today's. The smoothing is unchanged: `flight_feet` follows `target.right_foot` (still equal on both feet), and `foot_roll` blends in `approachBodyMotion`. Tuck and swing therefore cross-fade over about a third of a second.

Near-surface (`landingApproach`): starting from the feet `F` (whole mm), a surface is near if solid lies within 1.5 m straight down, or within `min(|v| * 0.4 s, 20 m)` along the velocity direction (when `|v| > 0`). Both casts use 100 mm steps. A 0.4 s horizon is 3.3 smoothing time constants, so the feet are about 96 % back in the landing pose at touchdown. Skiing, locked and preparing (`ski_preparing`) suits never swing, which covers "already skiing/attached" and the ski approach.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_leg_swing_max` | 55 deg | `animation/leg_swing.hpp` | Probes leg-swing-1 and leg-swing-3. At 55 no gun enters a swung leg on any suit or azimuth. At 60 the medium's impaler M enters a thigh by 25.5 mm (pitch -45, flying backward). |
| `k_leg_swing_side_max` | 35 deg | `animation/leg_swing.hpp` | Developer decision. Past about 28 deg (heavy) to 32 deg (light, medium) the parallel thighs meet; at 35 the core overlap is recorded below. A scissor stagger of 10 to 30 deg left 10 to 19 mm at 45 sideways (probe leg-swing-2), so it was dropped. |
| `k_leg_swing_lift_away_min_z` | 0.5 | `animation/leg_swing.hpp` | "clearly away" = at least 30 deg above horizontal: every up-jet qualifies (0.707, 0.577), a flat jet (0) does not. |
| `k_landing_below_range_mm` | 1500 | `render/landing_approach.hpp` | Developer decision. |
| `k_landing_horizon_s` | 0.4 | `render/landing_approach.hpp` | Developer decision; 3.3 x `k_body_motion_time_constant_ns`. |
| `k_landing_ahead_cap_mm` | 20000 | `render/landing_approach.hpp` | Engineering: bounds the march to 200 samples; full horizon up to 50 m/s. |
| `k_landing_step_mm` | 100 | `render/landing_approach.hpp` | Same step as `k_contact_shadow_step_mm`. |

Probe results (BASE `3da04de9ca7d1a7605097829ec0d8b424a9d0dd2`; every sanity line passed: zero-angle step 0, baseline promise-C clash 0.00 mm on every suit, baseline core leg overlap 0.00 mm, round 2 reproducing round 1's 11.12 mm):
- `generated/probe/leg-swing-1/`: rest legs plumb; rigid-swing lift never negative. Cap 45 and 55: gun clash 0.00 mm on all 3 suits x 8 azimuths x 5 velocities x 7 pitches; cap 60: medium 25.54 mm (impaler M, azimuth 0). Parallel sideways swings: core thigh overlap at 45/55/60 deg sideways light 11.1/22.0/28.0, medium 13.1/25.6/32.6, heavy 20.0/35.4/44.1 mm; fore/aft swings 0.00.
- `generated/probe/leg-swing-2/`: scissor stagger 10-30 deg at 45 sideways leaves 10.2-10.9 (light), 12.1-12.8 (medium), 18.8-19.6 (heavy) mm. Sideways limit 27 deg: 0.00 overlap, 0.00 clash.
- `generated/probe/leg-swing-3/` (this rule: cap 55, side 35; swing azimuths at 45-degree steps, angles 30-55, 5 velocities): gun clash 0.00 mm on all 24 suit x azimuth rows (7 pitches, 5 velocities, every hand-held gun). The core leg overlap is only thigh against thigh: worst light 3.26, medium 3.96, heavy 8.52 mm, all at swing azimuth 135 and angle 55 (which the side limit cuts to 54.2). Fore/aft swings 0.00. Drawn layer at 55, still: light 13.26, medium 23.96, heavy 38.32 mm (today's drawn thighs already overlap 0 / 8 / 18 mm at rest).
- Flames into legs (drawn layer; worst depth over 8 directions x {up, flat} x {still, moving}, today's table choice). Today: light 66.1, medium 95.1, heavy 137.0 mm. This rule: light 0.0 (0 of 32 cases), medium 6.0 (3 of 32), heavy 35.4 mm (10 of 32; worst a waist pod's flame starting at the thigh on a flat forward jet).

The probe reported one stale code comment: the body_motion_drive.hpp file comment claims at least 223 mm of airborne reach margin for promise D, but the sweep measures 73.11 mm (light) and 71.16 mm (medium) today. The legs do not affect reach. This is a follow-up, not part of this plan.

### Public API sketch

`src/unbound/animation/leg_swing.hpp` (new, target `//src/unbound/animation:leg_swing`, srcs `leg_swing.cpp`; deps `:body_motion`, `:skeleton_frame`, `//unbound/kinematics:steer`, `//unbound/state:agent`, `//unbound/state:rules`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/modelling:suit`):

```cpp
// How a flying suit's legs swing into its jet plume: the steered jet direction the thruster pre-aim
// shares, the swing it calls for in the leaned body's frame, and the foot step and foot angles that
// pose it. Presentation only; no simulation code reads it.

/// \brief The largest leg swing from the root's down axis, radians (55 degrees).
inline constexpr double k_leg_swing_max = 55.0 * std::numbers::pi / 180.0;
/// \brief The largest sideways part of a leg swing, radians (35 degrees): the swing's angle `a` and
///   its rightward share `t_r` keep `|t_r| sin(a) <= sin(k_leg_swing_side_max)`.
inline constexpr double k_leg_swing_side_max = 35.0 * std::numbers::pi / 180.0;
/// \brief Near a surface the legs still swing when the steered direction's unit z is at least this.
inline constexpr double k_leg_swing_lift_away_min_z = 0.5;

/// \brief What the leg swing reads beyond the agent's state: the steered jet direction (world,
///   unnormalized; zero for none) and whether a surface is near (`landingApproach`).
struct LegSwingInput {
    Vec3<double> steer{};
    bool near_surface = false;
};

/// \brief A leg swing in the root frame: the unit direction the feet move toward, as components
///   along the root's `right` and `forward` (`toward_right^2 + toward_forward^2 == 1`, or both 0
///   with `angle == 0`), and the angle of both legs from the root's down axis, radians, in
///   `[0, k_leg_swing_max]`.
struct LegSwing {
    double toward_right = 0.0;
    double toward_forward = 0.0;
    double angle = 0.0;
};

/// \brief The jet direction `state`'s held keys steer under `constraint`, the vector the thruster
///   pre-aim points against: `(w.x, w.y, held.jet_held ? A.z : 0)` with `held =
///   state.live.look.held`, `A = steerAxes(held)`, `w = steerWalkDirection(constraint,
///   steerViewForward(state.live.look.view_yaw), A.x, A.f)` (kinematics/steer.hpp). Not
///   normalized; zero with no move key and (jet not held or `thrust_z == 0`). Reads only `held`
///   and `view_yaw`, so it is the same whether or not the jet burns. Pure.
[[nodiscard]] Vec3<double> steeredJetDirection(PlayerState const& state,
                                               MovementConstraint const& constraint);

/// \brief The swing `input` calls for on a body whose root axes are `root`, or empty.
/// \pre `root.right`, `root.forward`, `root.up` orthonormal; `input.steer` finite.
/// \detail With `d = input.steer`: empty when `d.x^2 + d.y^2 <= 1e-9` (no horizontal steering:
///   none, hover, pure up or pure down), when `d.z < 0` (a down-jet), and when `input.near_surface`
///   and `d.z / |d| < k_leg_swing_lift_away_min_z` (a flat jet near a surface). Otherwise, with
///   `e = -d / |d|`, `e_r = dot(e, root.right)`, `e_f = dot(e, root.forward)`, `e_u = dot(e,
///   root.up)`, `s = hypot(e_r, e_f)`: for `s <= 1e-9` the zero swing `{0, 0, 0}`; else
///   `toward = (e_r, e_f) / s`, `a0 = min(atan2(s, -e_u), k_leg_swing_max)`, and `angle = a0`
///   unless `|toward_right| sin(a0) > sin(k_leg_swing_side_max)`, when `angle =
///   asin(sin(k_leg_swing_side_max) / |toward_right|)`. Consequences: when neither limit binds, the
///   unit leg direction `(sin(angle) toward_right, sin(angle) toward_forward, -cos(angle))` in root
///   axes is `e` (1e-9); a level root (`root` = heading right, heading forward, world up) and a
///   straight up-jet forward or back give 45 degrees exactly opposite to the move; any sideways jet
///   (up or flat, left or right) gives `k_leg_swing_side_max`; a flat jet forward or back gives
///   `k_leg_swing_max`; a
///   diagonal never exceeds either limit. Scaling `d` by a positive factor changes nothing. Pure.
[[nodiscard]] std::optional<LegSwing> legSwingOf(LegSwingInput const& input, BoneFrame const& root);

/// \brief The foot step that swings a leg of `suit` by `swing`: the displacement of the right
///   leg's rest ankle when the whole leg turns rigidly about the rest hip toward `swing`'s
///   direction by its angle, with the foot pitch that turns the foot with it. Used on both feet.
/// \pre `suit` valid; `swing` as `LegSwing` documents.
/// \detail With `v` the rest vector hip to ankle of the right leg (`suitSkeleton(suit).joint`,
///   components right, forward, up; plumb `(0, 0, -restLegLength(suit))` on every shipped suit) and
///   `R` the rotation by `swing.angle` about `(toward_forward, -toward_right, 0)`: `right`,
///   `forward` are `(R v - v)`'s, `lift = max(0, (R v - v).up)`, `pitch = atan2(-toward_forward
///   sin(angle), cos(angle))`. So `angle == 0` gives the zero step; for the plumb rest leg the
///   step is `restLegLength * (sin(angle) toward_right, sin(angle) toward_forward, 1 -
///   cos(angle))`, its length `2 restLegLength sin(angle / 2)`, and `lift >= 0`. Pure.
[[nodiscard]] FootStep legSwingStep(suit::SuitType suit, LegSwing const& swing);

/// \brief The foot roll that turns a swung foot with its leg: `asin(-toward_right sin(angle))`.
/// \detail With `legSwingStep`'s pitch `p` and this roll `q`, the foot axes `torsoSkeletonPose`
///   builds (root axes pitched by `p` about `right`, then rolled by `q` about the pitched
///   `forward`) have `up` equal to minus the leg direction `(sin(angle) toward_right, sin(angle)
///   toward_forward, -cos(angle))` (1e-9): the sole faces down the leg. 0 for `angle == 0`. Pure.
[[nodiscard]] double legSwingFootRoll(LegSwing const& swing);
```

`src/unbound/animation/body_motion_drive.hpp` (changed; add dep `:leg_swing`):

```cpp
/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre (unchanged) ...; `leg_swing.steer` finite.
/// \detail (existing text, with the flight branch extended:) ... With that `root_pitch` (the flight
///   rule only: not locked, not preparing, not on foot) both feet are
///   `flightTuckStep(suit, flightTuck(root_pitch))` -- unless `!body.skiing` and `S =
///   legSwingOf(leg_swing, T)` has a value, `T` the root axes (`detail::headingBasis(aim.frame)`'s
///   `right`, `horizontal`, world up, pitched by `root_pitch` about `right`, then rolled by
///   `root_roll` about the pitched forward: `torsoSkeletonPose`'s root). Then both feet are
///   `legSwingStep(suit, *S)` and `foot_roll = legSwingFootRoll(*S)`: the straight legs swing
///   into the plume, replacing the tuck. In every other case `leg_swing` has no effect, and the
///   default `LegSwingInput{}` gives today's motion bit for bit.
[[nodiscard]] inline BodyMotion bodyMotionTarget(
    PlayerState const& state, WeaponAim const& aim, AgentPresentation const& presentation = {},
    double stride_phase = 0.0, std::optional<Vec3<double>> const& lagged_velocity = std::nullopt,
    LegSwingInput const& leg_swing = {});

/// \brief (unchanged brief) ...
/// \detail (existing text; every `bodyMotionTarget(...)` call in it passes `leg_swing`; `F(t)` is
///   `t.right_foot` -- the flight rule's feet, tuck or swing, equal on both feet.) The swing's
///   `foot_roll` blends like every other field, so tuck and swing cross-fade with the motion's
///   time constant.
[[nodiscard]] inline BodyMotion resolveBodyMotion(BodyMotionHold& hold, PlayerState const& state,
                                                  WeaponAim const& aim, std::int64_t pose_ns,
                                                  AgentPresentation const& presentation = {},
                                                  LegSwingInput const& leg_swing = {});
```

The file comment's promise C gains one sentence: "C also holds with the legs swung by any `legSwingOf` swing (`k_leg_swing_max`, `k_leg_swing_side_max`); a sideways swing puts the two thighs up to the bound of `leg_swing_test` into each other (accepted)."

`src/unbound/render/landing_approach.hpp` (new, target `//src/unbound/render:landing_approach`, srcs `landing_approach.cpp`, deps as `:contact_shadow`'s: `//src/unbound/world:jet_clearance`, `//src/unbound/world:map_data`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/state:agent`; namespace `unbound::render`):

```cpp
// Whether a flying suit is about to meet a surface, so its legs come down for the landing (the
// leg swing's `LegSwingInput::near_surface`). Pure pose math for the 3D backend.

inline constexpr double k_landing_below_range_mm = 1500.0;
inline constexpr double k_landing_horizon_s = 0.4;
inline constexpr double k_landing_ahead_cap_mm = 20000.0;
inline constexpr double k_landing_step_mm = 100.0;

/// \brief Whether solid lies close below or ahead of `state`'s feet.
/// \pre `state.spawn.suit_type` valid.
/// \detail With the feet `F = state.live.body.position` (mm) and `v = state.live.body.velocity`
///   (mm/s): true iff `clearanceAlong(map, F, (0, 0, -1), k_landing_below_range_mm,
///   k_landing_step_mm, 0).hit`, or `|v| > 0` and `clearanceAlong(map, F, v / |v|, min(|v| *
///   k_landing_horizon_s, k_landing_ahead_cap_mm), k_landing_step_mm, 0).hit`
///   (world/jet_clearance.hpp: terrain and structures; a solid thinner than the step may be
///   missed). So a suit standing on the ground, within 1.5 m above it, or whose flight reaches a
///   surface within 0.4 s (at most 20 m out) is near; a suit high in open air is not, whatever
///   its speed. Depends on `state` only through position and velocity. Pure; safe from any thread.
[[nodiscard]] bool landingApproach(PlayerState const& state, GameMap const& map);
```

`thrusterDemand` (`render/entity_effects.cpp`): the pre-aim branch takes `wanted = steeredJetDirection(state, constraint)` in place of its own composition; the header text is unchanged. The result stays bit for bit the same.

`renderer3d_impl.cpp` `resolveBodyMotions`: build `constraint` as the `render.agents` phase does, and pass `LegSwingInput{.steer = steeredJetDirection(state, constraint), .near_surface = render::landingApproach(state, *m_map)}` to each `resolveBodyMotion` call (ego and agents). Update the member's Doxygen to say so.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `animation/body_motion_drive.hpp` (edited, header-only) | `//src/unbound/animation:body_motion_drive` | 116 |
| `animation/body_motion.hpp` (read, not edited) | `:body_motion` | 236 |
| `render/entity_effects.cpp` (`.cpp` only) | `//src/unbound/render:entity_effects` | 26 (relink) |
| `kinematics/steer.hpp` (not edited; the shared function lives in the animation leaf on purpose) | `//unbound/kinematics:steer` | 367 |
| new `animation/leg_swing.hpp`, `render/landing_approach.hpp` | new | 0 before step 2 / 4 |

The one shared-header edit (`body_motion_drive.hpp`, 116 dependents) is a step of its own (step 2), with defaulted parameters so no caller changes. Size: 6 changed and 5 new files (`leg_swing.{hpp,cpp}`, `landing_approach.{hpp,cpp}`, a scene script), modules `animation` and `render` (plus a shell script under `tools/scene_viewer/scenes`), about 60 to 90 coder turns.

### Derived data

- Kernel hash, snapshot version, wire, replay: none. Presentation only; no sim code reads `animation` or `render`.
- Hold tables, arm layouts, stows, baked maps: none (legs only).
- Thruster clearance tables: unchanged and not rebuilt; a swung motion selects its table through the unchanged `flightTuckOf`.
- Relation tests the new leg poses must satisfy, with current margins (probe leg-swing-3): promise C, gun into body airborne: 0.00 mm with the swing (required 0.00; a 60-degree cap would give 25.54 mm). Core no-clip of swung legs: thigh-thigh overlap 3.26 / 3.96 / 8.52 mm (light / medium / heavy), recorded bound 4 / 4 / 9 mm; every other pair 0.00. Reach (promise D): unchanged by the legs (identical rows with and without swing).
- STATUS: `docs/status/animation.md`'s flight sentence and the pre-aim sentence change (orchestrator).

## Acceptance criteria

- `src/unbound/animation/leg_swing.{hpp,cpp}` and `src/unbound/render/landing_approach.{hpp,cpp}` exist with the declarations and Doxygen of the API sketch; constants carry the values in the Numbers table.
- `bodyMotionTarget` and `resolveBodyMotion` have a trailing `LegSwingInput const& leg_swing = {}`, and no existing caller outside `renderer3d_impl.cpp` changes (`git diff` touches no other call site).
- Under the flight rule with a swing, both feet of the target equal `legSwingStep(suit, swing)` and `foot_roll == legSwingFootRoll(swing)`. With `body.skiing`, on foot, locked, preparing, or `legSwingOf` empty, the target equals today's (default-input) target field for field.
- `thrusterDemand`'s pre-aim calls `steeredJetDirection`, and `render/entity_effects.cpp` no longer composes `wanted` itself.
- `renderer3d_impl.cpp` passes `LegSwingInput{steeredJetDirection(state, constraint), landingApproach(state, *m_map)}` for the ego and every agent, with `constraint` built as in the agents phase.
- `scripts/dependency_rules.txt` lists the three new edges; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- `body_motion_drive.hpp`'s file comment carries the promise-C sentence; the swing relation tests (Test contract) pass on light, medium and heavy.
- `tools/scene_viewer/scenes/leg_swing_a_directions.sh` exists and runs after `bazel build //tools/scene_viewer`; `body_motion_b_ski_and_flight.sh`'s `fly_sideways` text names the legs swinging away from the travel side.
- `tools/run_tests.sh` is green.

## Test contract

`steeredJetDirection`:
- Classes (free heading, view yaw 0 and a non-axis yaw): no keys → zero. Move forward only → horizontal unit along the view heading, z 0. Forward+right → length sqrt 2, z 0. Jet held with `thrust_z` +1 / -1 and no move key → (0, 0, +-1). Jet not held with `thrust_z` +1 → z 0. Opposite keys cancel (`steerAxes`). Clamped constraint: move right → `slice.direction`, forward ignored.
- Relation: equals the negated `thrusterDemand(...).exhaust` direction for a dark, pre-aimed suit (not jetting, no lock assist), so pre-aim and legs agree.

`legSwingOf` (build `root` from a heading and a pitch/roll exactly as documented):
- Empty: zero steer; pure up (0,0,1); pure down; every down-jet with a direction (z -1); a flat jet with `near_surface`; `d.z / |d|` one step below `k_leg_swing_lift_away_min_z` (`(1, 0, z)` with unit z `0.5 - 1e-6`) with `near_surface`.
- Present: the same `d` at unit z `0.5 + 1e-6` with `near_surface`; every straight and diagonal up-jet with and without `near_surface`; flat jets without it.
- Level root: up-jet forward or back gives angle 45 deg (1e-9) with `toward` opposite the move; up-jet and flat jet sideways give `k_leg_swing_side_max`; flat forward/back gives `k_leg_swing_max`; a diagonal keeps `|toward_right| sin(angle) <= sin(k_leg_swing_side_max)` (1e-12) and `angle <= k_leg_swing_max`.
- Plume relation: for roots leaned by `root_pitch`, `root_roll` in {-15, 0, 15} deg and every up-jet whose result is below both limits, the leg direction in world equals `e` (1e-9). Forward lean 15 with an up-forward jet gives 30 deg backward.
- Invariance: scaling `d` by 0.5 and 3 gives the same swing; `toward` unit or the zero swing.
- Do not assert the constants' values; use them by name.

`legSwingStep`, `legSwingFootRoll`:
- `angle == 0` → zero step and roll 0. For each suit and swing directions at 45 deg steps and angles 0, 10, `k_leg_swing_side_max`, `k_leg_swing_max`: step length `2 restLegLength sin(angle/2)` (1e-6 mm), `lift >= 0`, horizontal part along `toward`; the foot axes built as documented have `up` = minus the leg direction (1e-9).
- Through `torsoSkeletonPose` with the target's motion: each foot origin lies on `hip + restLegLength * legDirection` (1 mm).

`bodyMotionTarget` / `resolveBodyMotion` with `leg_swing`:
- Default input → identical to calling without it (every field, every state class: standing, walking, skiing, locked, preparing, airborne).
- Airborne, not skiing, swing present → both feet and `foot_roll` as the rule; airborne skiing, preparing, locked, on foot → identical to the default.
- `resolveBodyMotion`: from tuck to swing the feet and `foot_roll` move monotonically toward the swing target and reach it within 1 mm and 1e-3 rad after 1 s at 10 ms frames; never overshoot; a snap (gap above `k_body_motion_snap_ns`) lands on the target.

`landingApproach` (map fixtures `//src/unbound/testing:map_fixtures`, as `contact_shadow_test`):
- Feet 1.4 m above flat ground, still → true; 1.6 m, still → false. Feet 10 m up, falling at a speed whose 0.4 s reach passes the ground → true; the same height at a speed that does not reach it → false. Fast horizontal flight toward a structure wall within 0.4 s → true; flying away from it → false. Rising fast in open air → false. Do not test the cap value directly; test that a 100 m/s flight with ground 25 m ahead is false.

Relation tests (in the existing `weapon_clearance_test` style, tester's choice of file):
- Promise C with swing: on every suit, every hand-held gun, view yaw 0, pitches -45..45 in 15-degree steps, the 5 velocities of the airborne sweep, swings from `legSwingOf` of the 8 flat move directions (the limit-bound swings): no gun sample inside the posed body (0.00 mm).
- No-clip: `bodySelfOverlaps(..., k_core, 4.0)` of those swung poses has no pair other than the two thighs (kind `k_thigh`, left and right); their depth stays at or below the per-suit bound recorded from probe leg-swing-3 (light 4 mm, medium 4 mm, heavy 9 mm; measured 3.26 / 3.96 / 8.52), logged as measured.
- Flames into swung legs: logged only (measured, not promised).

Smoke (through the app's entry points, like `src/unbound/app/flight_tuck_smoke_test.cc`): each suit spawned 10 m over flat ground on a fixture map, held `move_forward` + jet + `thrust_z` +1 through `stepWorld`; per 10 ms frame `resolveBodyMotion` with `LegSwingInput{steeredJetDirection(state, freeHeading()), landingApproach(state, map)}`. After 0.5 s: both feet have a negative `forward` step and a positive pitch (legs back along the plume). Then release jet and `thrust_z`, keep `move_forward`, fall: at touchdown (`grounded` first true) the feet are within 10 % of their swing step's size from the tuck/stance target. Must not test: constant values, the exact smoothing curve.

## Playtest steps

P-ARM-85 Legs into the plume (`./play --host` on `ubd_drop`, `suit_model = mesh`, third person, each of light, medium, heavy):
1. Jet up while holding W, then A, then S+D: the straight legs trail opposite the climb. Correct: with W (and S) legs and plume aligned; with A or D the legs stop at about 35 deg while the flame leans 45 (side limit); in all cases legs move when the key goes down (before the jet lights), about a third of a second to settle. Wrong: legs that only move once the jet fires; knees bending; feet pointing forward while the flame goes back.
2. Flat jet (W only, no up) high in the air: legs back about 55 deg from the body; D only: legs out to the left, about 35 deg. Over-corrected: legs flung horizontal, splits.
3. Down-jet (with any direction) and pure up: legs as before (seated with a forward lean).
4. Coast down from high with W held and no jet onto flat ground: the legs come down before touchdown, the landing shows no snap. Flat jet low over the ground: legs stay down. Up-jet off the ground: legs swing at once.
5. Ski held toward a wall and lock: legs in the landing pose before the lock, no snap into the lock pose.
Known: strafing in the air, the upper thighs touch (heavy most; accepted, a wider stance is a follow-up). Report whether the flames still visibly cross the legs and in which direction.

## Sequencing

1. `animation/leg_swing.{hpp,cpp}` and its BUILD target (no dependents yet). Builds alone.
2. `body_motion_drive.hpp`: the `:leg_swing` dep, the two defaulted parameters, the flight-branch rule, Doxygen and the file comment's promise-C sentence. Builds alone; no caller changes (116 dependents rebuild once).
3. `render/landing_approach.{hpp,cpp}`, BUILD target, `scripts/dependency_rules.txt` edges for it. Builds alone.
4. `render/entity_effects.cpp` pre-aim through `steeredJetDirection` (BUILD dep `//src/unbound/animation:leg_swing` on `:entity_effects`); `renderer3d_impl.cpp` passes the input (BUILD deps `:landing_approach`, `//src/unbound/animation:leg_swing` on the backend target; the `render:backend_3d -> render:landing_approach` rule line).
5. `tools/scene_viewer/scenes/leg_swing_a_directions.sh` (pattern of `body_motion_b_ski_and_flight.sh`; `--map ubd_drop --spawn air --spawn-xy 60000,0`, 1280x720; per suit with its default weapons): `up_forward` side camera `jet:1500@0,thrust_z:u:1500@0,move:f:1500@0` at 400,800; `flat_right` front camera `jet:1500@0,move:r:1500@0` at 400; `flat_forward` side camera `jet:1500@0,move:f:1500@0` at 400; `up_back` side camera `jet:1500@0,thrust_z:u:1500@0,move:b:1500@0` at 400; `down_forward` side camera `jet:600@0,thrust_z:d:600@0,move:f:600@0` at 300; `pure_up` side camera `jet:1500@0,thrust_z:u:1500@0` at 600; `coast_landing` side camera `move:f:1600@0` at 400,1400 (from 10 m with no jet the forward cast reaches the ground at about 1.08 s, touchdown about 1.43 s). The header comment states correct and wrong per shot as in this plan's playtest. Update `body_motion_b_ski_and_flight.sh`'s `fly_sideways` text.
Disjoint from plans not touching `body_motion_drive.hpp`, `entity_effects.cpp` or `renderer3d_impl.cpp`.

## Out of scope / follow-ups

- Soles turned toward an approaching wall before a ski lock (needs the face normal from a cast).
- A wider in-flight hip stance (or abducted thighs) so sideways swings reach 45 deg without thigh contact (an art plan).
- Thruster clearance tables keyed by the swing; the remaining flame-into-leg cases (issue 26-11-25-16, stays open with the new numbers).
- The stale reach-margin sentence in `body_motion_drive.hpp`'s file comment (claims 223 mm airborne; measured 71.16 mm medium, 73.11 mm light): for the orchestrator to file.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (leg-swing-1..3, BASE 3da04de9) with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-ARM-85 free; P-ARM-83 is reserved by PLAN-sidearm-support-clear; 26-11-25-16, 26-10-01-12 exist); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
