# PLAN-first-person-framing-and-gait: large guns out of the way in first person, legs that run at running speed

Status: ready
Pair: normal (developer's decision)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "mortar etc. take too much screen space when moving straight, can we move them back a bit?" and "animation of legs is comical (should be more in line with the actual moving speed, animation is like walking, doing a single step, but in game, you are practically always sprinting (also to the sides...))"
Concept sources: guidance/unbound - movement.csv row `"for-, backward, left, right",business as usual`; guidance/unbound - core features.csv row `"a ""modern"" shooter (in terms of gunplay)","no ads/sprinting, forcing gunplay to only happen at sluggish speeds"`; guidance/unbound - weapons - public summary.csv row `(large),"mortar (rain green love as we know it, the bain of friend and foe)"`. No CSV row describes animation; `guidance/unbound - fluff.csv` has none. No `guidance/deviation-*.md` touches these rows. Top speed comes from `k_run_top_speed` (`unbound/kinematics/suit.hpp`), 10 m/s for every suit.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two playtest complaints, both about how the game reads while moving.

1. The heavy's large-carrier guns block too much of the view when aiming straight ahead. Moving them back and up frees the centre of the screen. The hold-table row moves, so every view, the drawn muzzle and the fired muzzle stay one thing.
2. Bodies move at 10 m/s on a walking-length step, which works out to 7 to 8 cycles per second: a comical scurry. They get a run: a cadence and stride that fit the ground speed, flight phases at speed, forward and sideways. On a sharp change of direction (the A-D-A-D of a duel) the foot on the old travel side plants and pushes off, while the upper body and view stay on the input with no lag. The player keeps instant competitive input and the body shows the change of direction.

## Scope

- In:
  - New `k_large` hold keys for the heavy (level and +30), and a tighter cover bar for a large gun at a level look, in the hold rules.
  - A per-agent gait: speed-driven cadence, stance sweep and swing lift, flight phases at speed, every travel direction, planted feet that stay put on the ground, a foot plant on a sharp change of direction, a per-foot toe-off pitch.
  - `BodyMotion`'s four stride fields replaced by one `FootStep` per foot, and `torsoSkeletonPose`'s leg rule simplified accordingly.
  - Scene scripts, all at 1280x720 only: large guns in first person, the run, the reversal.
- Out (non-goals and follow-ups):
  - 1920x1080 shots of any of this. The developer ruled 720p enough.
  - The look at steep pitches. The developer accepted that a large gun may show more or less far up or down; keys -89, -60, -30, +60 and +89 are not touched.
  - A first-person-only gun offset. The drawn muzzle stays the fired muzzle.
  - Skiing. A skier keeps its crouch, feet together on the board; a foot does not step while `body.skiing`.
  - Airborne legs. Feet return to rest in flight, as today.
  - Slope-following feet, pelvis yaw into the travel direction, ground lean, body bob, swinging arms, footstep sounds (none exist today). Follow-ups.
  - The large carrier's hidden segments and claws (low-26-10-18-10 item (b)).
  - Any first-person or camera motion. The camera and `eyePoint` never read the feet.

## Current state

- Holds: `unbound/modelling/suit/hold_table.hpp` (`k_hold_curves`, seven keys per suit and class) feeds `heldGunMuzzleAnchor` (`unbound/kinematics/weapon_pose.hpp`), so one row places the drawn gun and the sim's muzzle. STATUS "Arms, animation, rig" and STATUS line "Sim-visible geometry (firing offsets, eye height, throw origin) lives in `//unbound/modelling` and changes the hash".
- `k_large` is the heavy's only large carrier; light and medium have no large carrier. Its row also holds every `k_medium` gun placed on the carrier (`holdGunSet`). Rows at index 3 (level) and 4 (+30) are:
  - key 0: grip right -320, forward 110, up 290; barrel (0, 990, -139); hint (-400, -250, 340)
  - key +30: grip right -400, forward -90, up 420; barrel (0, 866, 500); hint (-400, -250, 340)
- Hold rules: `tools/arm_layout/hold_search.hpp` (`holdHardFailure`, `holdFailureDepth`, `holdCoverStrict` [-10, 10] for `k_large`, `k_hold_cover_max` 0.30, `k_hold_gun_min` 0.008, `k_hold_aim_error_max_deg` 20) and `animation/view_cover.hpp` (64x36 rays, 90 degree FOV, 16:9; `cover` counts the gun, arms and hands). `tools/arm_layout/hold_search_test.cc` pins the muzzle step below 30 mm between adjacent whole degrees.
- Measured with `search --hold --suit heavy --class large --report --rows`:

  | Row set | Worst level cover | Worst gun share at key 0 | Hard failures | Residuals | Lowest reach margin near level |
  |---|---|---|---|---|---|
  | shipped | 0.193 | 0.039 | 0 | 70 | 58.5 mm at key 0 |
  | this plan's rows | 0.146 | 0.033 | 0 | 70 | 9.3 mm at key +30, 69.4 mm at key 0 |

  Further back or up, reach improves but the medium impalers (`impaler_m`, `impaler_ex_m`) fall below the 0.8 % gun floor at a level look. Reach is not the limit, the visibility floor is.
- Gait: `src/unbound/animation/body_motion_drive.hpp` (`walksOnFoot`, `untaperedHalfStep`, `bodyMotionTarget`, `approachBodyMotion`, `BodyMotionHold`, `resolveBodyMotion`; promises A to H in the file comment) and `src/unbound/animation/body_motion.hpp` (`BodyMotion`, `torsoSkeletonPose`). The half step is `min(leg * 7/20, s * 150 ms) / sqrt(1 + 3 c^2)` and the cadence `s / (4 * half step)`. Rest legs (hip to ankle): light 865 mm, medium 945 mm, heavy 1020 mm. That gives half steps of 303, 331 and 357 mm at top speed, hence 8.3, 7.6 and 7.0 cycles/s. Stance is always half the cycle, so there is no flight.
- `resolveBodyMotion` runs in `render/renderer3d_impl.cpp` `resolveBodyMotions` for the ego and every agent at `s.pose_ns`, with `s.body_motion` on; with it off the hold is cleared and every motion is zero. The ego's motion passes through `applyLookPose` in first person, which leaves the feet alone.
- `held_arm_model.hpp` walking cases already include `k_run_top_speed` in 8 directions; `weapon_clearance_test` `BodyMotionPromisesTest` sweeps `stride_phase` in 1/16 steps.
- Issues touched: low-26-10-18-10 (a) closes. low-26-10-01-12 (b) shrinks to what stays open. low-26-10-01-11, low-26-09-30-20 and low-26-09-07-00 stay as they are.

## Design

### Part 1: large gun framing

- `unbound/modelling/suit/hold_table.hpp`, heavy `k_large`, exactly:
  - key 0 (index 3): grip right -320, forward 70, up 320; barrel (0, 997, -70); hint unchanged.
  - key +30 (index 4): grip right -400, forward 0, up 400; barrel unchanged; hint unchanged.
  - Rewrite the `k_hold_curves` `\detail` sentence on the heavy's `k_large` key 0 as: the keys 0 and +30 hand-placed for the lowest level cover that keeps the medium impalers at or above the gun floor from -10 to +10.
  - `k_hold_cover_residuals` does not change (70 heavy `k_large` entries either way, all from pitches -89 to -70). Confirm it; if a value does change, regenerate that list from the report.
- `tools/arm_layout/hold_search.hpp`: new `k_hold_large_level_cover_max = 0.15` and `holdCoverLimit`; `holdHardFailure` and `holdFailureDepth` use `holdCoverLimit` in place of `k_hold_cover_max`. Source of 0.15: the developer's ask, rounded up from the measured 0.146. It keeps the row from drifting back.
- Sim effect: the large and medium guns on the carrier fire from a muzzle a few cm from the old one. If `src/unbound/physics/kernel_identity_test.cc` fails, update `k_kernel_identity_hash` and name the change in the commit message, as that file's comment allows. No serialized field changes, so no snapshot version bump.

### Part 2: gait

New files, dependency direction unchanged (`animation -> common, kinematics`, no new package edge):

- `src/unbound/animation/gait_state.hpp`, target `:gait_state`: plain data (`GaitFoot`, `FootGait`, `GaitState`, `GaitSample`). Deps `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/common:fundamental_types` as the code needs.
- `src/unbound/animation/gait.hpp`, target `:gait`: constants and pure functions. Header-only. Deps `:body_motion`, `:gait_state`, `//unbound/common:suit`, `:units`, `:vec3`, `//unbound/kinematics:suit`.
- `:body_motion_drive` gains `:gait`.

`FootStep` lives in `body_motion.hpp`, next to `BodyMotion`, which holds two of them.

The model, in the body frame (x `right`, y `forward` of the aim heading):

- Cadence `f`, cycles per second: linear in speed from `k_gait_cadence_low_hz` to `k_gait_cadence_top_hz` at `k_run_top_speed`, capped there, scaled by `sqrt(leg_medium / leg)` so a longer leg swings slower. One cycle covers `s / f` of ground: 4.5 m for the medium at top speed.
- Stance sweep: a foot lands ahead of its rest place and sweeps back at ground speed over `2 * A`, with the half sweep `A` capped by the leg as today. So the stance share is `2 A f / s`, about 0.15 at top speed and 0.6 when slow. Below 0.5 both feet are off the ground for part of the cycle: that is the run.
- Swing: from lift-off to landing, eased, with a lift that grows with speed (the heel kick).
- Direction: as today, the sweep is shortened by `sqrt(1 + 3 c^2)` and kept on the foot's own side, so feet never cross. Every foot stays in a disc of radius `leg * k_step_half_leg_share` around its rest place.
- Memory: `advanceGait` integrates a planted foot against the true velocity in the body frame, not in world coordinates, so a teleport or a spawn cannot strand a foot and a view flick does not slide it.
- Two lags keep the feet behind the input, and neither reaches the upper body or the camera:
  - a lagged velocity (60 ms) sets the landing target;
  - a lagged speed (150 ms) sets cadence and sweep, so a reversal does not stall the legs when the true speed passes zero.
- Plant: when the true velocity falls under half of the lagged velocity along it, the foot on the old travel side stays down if it is in the first quarter of its stance sweep, and otherwise lands within 50 ms at 0.6 of its old-side landing, which leaves it room to push. It is then held until the body has moved it out of reach or across its own side.

The `advanceGait` step, for each sub-step `dt` (at most `k_gait_step_ns`), in order:

1. With `v` the sample's horizontal velocity: `velocity_mm_s` moves toward `v` with `1 - exp(-dt / k_gait_velocity_lag_ns)`, `speed_mm_s` toward `|v|` with `1 - exp(-dt / k_gait_speed_lag_ns)`.
2. When `!on_foot` or `speed_mm_s <= k_walk_min_speed`: nothing else changes (phase and feet frozen); `plant_armed` becomes true.
3. Plant trigger: when `plant_armed`, `|lagged| >= k_gait_plant_min_speed` and `dot(v, lagged) < k_gait_plant_ratio * |lagged|^2`: `plant_armed = false`, choose the outer foot, and plant it (rules below). `plant_armed` becomes true again whenever `dot(v, lagged) >= k_gait_plant_ratio * |lagged|^2`.
4. `phase = frac(phase + gaitCadence(suit, speed_mm_s) * dt)`.
5. Each foot, with `side` +1 right and -1 left, `u` its cycle position (`phase` for the right, `frac(phase + 1/2)` for the left), `t` the current travel (`gaitTravel`), `(sr, sf)` the current half sweep along `t`, `R = legSweepRadius(suit)`:
   - Planted: subtract `(dot(v, heading_right), dot(v, heading_forward)) * dt` from its offset, then project it into the disc of radius `R` and clamp `side * right >= 0`. It lifts when any of these holds:
     - (a) not the held foot, and its offset relative to `(side * |sr|, 0)` lies at or past `-(sr, sf)` along `t`;
     - (b) it reached the disc's edge moving outward (`dot(offset, -v_b) > 0`);
     - (c) the side clamp acted;
     - (d) not the held foot, and `u >= k_gait_stance_share_max`.

     Lifting sets `planted = false`, `lift_off_*` to the offset, `swing_elapsed_ns = 0`, `swing_total_ns = max((1 - u) / f, k_gait_min_swing_ns)`, and clears `held`.
   - Swinging: `swing_elapsed_ns += dt`. When it reaches `swing_total_ns`: the foot lands, offset at its landing point, `planted = true`. If it is the plant's foot, `phase` is re-based so its `u` is 0 and `held = true`.
   - Landing point: `gaitLanding(foot, t, suit, speed)`, except for the plant's foot, whose point is frozen at the plant.

Outer foot:

- When `|t_old.right| >= 0.5` (`t_old` the unit lagged velocity in the body frame): the foot on that side.
- Otherwise: the planted foot furthest along `t_old`; with neither planted, the swinging foot with the least time left.

Plant, with `w` the outer foot's position along `t_old` relative to its mid stance, divided by its half sweep:

- Planted with `w >= k_gait_plant_hold_w`: `held = true`, `phase` re-based so its `u` is 0.
- Otherwise: it swings to the frozen point `k_gait_plant_land_share * (its landing for t_old)`; a planted foot lifts first, and `swing_total_ns = min(time left, k_gait_plant_land_ns)` (for a foot lifted here, `k_gait_plant_land_ns`).

`gaitFootStep` reads a foot, with `P = gaitToeOff(speed_mm_s)` and `toe = leg * k_gait_toe_leg_share`:

- Planted: `w = clamp(along / half sweep, -1, 1)`, `along` the offset relative to mid stance along `t` (`w = 1` when the half sweep is 0), `pitch = P * max(0, -w)^2`, `lift = toe * sin(pitch)`.
- Swinging, with `p = swing_elapsed_ns / swing_total_ns`, `h = p^2 (3 - 2p)`: offset `lift_off + (landing - lift_off) * h`, `pitch = P * (1 - p)^3`, `lift = gaitSwingLift(...) * sin(pi * p^0.7) + toe * sin(pitch)`.

`steadyFootStep` is the same path in closed form, which is what the promises sweep:

- `u < b` (`b = gaitStanceShare(...)`): `w = 1 - 2u/b`, offset `(sr w + side |sr|, sf w)`.
- `u >= b`: `p = (u - b) / (1 - b)`, then as swinging from lift-off `(-sr + side |sr|, -sf)` to landing `(sr + side |sr|, sf)`.

Integration into `body_motion_drive.hpp`:

- `k_walk_min_speed`, `k_step_half_leg_share` and `k_step_lift_leg_share` move to `gait.hpp`; `k_step_half_time_ns` is removed.
- `untaperedHalfStep(state, aim)` becomes `gaitHalfSweep(suit, s) / sqrt(1 + 3 c^2)` when `walksOnFoot(state)`, else 0.
- `bodyMotionTarget` gains a fourth parameter `double stride_phase = 0.0`. Walking, its feet are `scaledFootStep(steadyFootStep(suit, foot, travel, s, stride_phase, theta), k)`; otherwise both zero. Everything else about it is unchanged: `drop`, gates and `walkLookScale`.
- `approachBodyMotion` blends every field of both `FootStep`s like the other fields.
- `BodyMotionHoldEntry` gains `GaitState gait` and `double gait_share = 0.0`.
- `resolveBodyMotion`: see the sketch below.
- The promises in the file comment change only where they name stride fields: E and the A/D walker text read "every phase of the steady gait (`bodyMotionTarget`'s `stride_phase`)". The measured margins in those comments are re-measured from the test logs. The reach arguments stay valid: the foot stays in the same disc, and `walkDrop` is unchanged.
- Run lift against steep looks: `gaitSwingLift` takes the view elevation. The run part of the lift is full for `|theta| <= 45` degrees and falls linearly to 0 at 60 degrees, leaving the walking lift the promises already hold with. If promise E or D fails with `k_gait_lift_run_leg_share = 0.40`, lower it in 0.05 steps to the largest value that holds, and state that in its Doxygen.

Config, keys and formats: none. `body_motion` keeps its meaning. No wire or map format change; the gait is renderer memory, never state.

Threads: all gait state is in `BodyMotionHold`, owned by the 3D renderer on the main thread.

Numbers, all engineering choices living in `gait.hpp` except where noted:

| Constant | Value | Source |
|---|---|---|
| `k_hold_large_level_cover_max` | 0.15 | developer's ask; measured 0.146 on the new rows (`hold_search.hpp`) |
| `k_gait_cadence_low_hz` | 0.75 | fit: about 1 cycle/s at 1.5 m/s, a walk |
| `k_gait_cadence_top_hz` | 2.2 | fit: a sprinter's 4.5 m cycle at 10 m/s |
| `k_gait_stance_share_max` | 0.6 | a walk's duty factor |
| `k_step_half_leg_share` | 7/20 | moved unchanged; `walkDrop` is searched against it |
| `k_step_lift_leg_share` | 1/8 | moved unchanged; the walking lift |
| `k_gait_lift_run_leg_share` | 0.40 | heel recovery of a run; bounded by promises E and D |
| `k_gait_lift_walk_speed` | 2 m/s | the walk-run transition |
| `k_gait_toe_off_walk`, `k_gait_toe_off_run` | 20, 55 degrees | a run's toe-off, reached at `k_run_top_speed`, walking value at or below `k_gait_lift_walk_speed` |
| `k_gait_toe_leg_share` | 0.2 | ankle to ball of the foot |
| `k_gait_velocity_lag_ns` | 60 ms | "a tiny bit behind": the lag from the backlog notes |
| `k_gait_speed_lag_ns` | 150 ms | carries the cadence through a reversal's zero crossing |
| `k_gait_plant_ratio` | 0.5 | see the timing below |
| `k_gait_plant_min_speed` | 3 m/s | below it there is no sharp change to show |
| `k_gait_plant_hold_w` | 0.5 | a held foot needs room: the body travels on past the trigger (see the timing below) |
| `k_gait_plant_land_ns` | 50 ms | under the velocity lag, so the foot is down by the turning point |
| `k_gait_plant_land_share` | 0.6 | leaves 0.4 of the reach to push through |
| `k_gait_min_swing_ns` | 100 ms | no teleporting swing after a forced lift |
| `k_gait_step_ns` | 10 ms | sub-step, frame-rate independence |

Plant timing: at constant deceleration `a` the lagged velocity leads the true one by `a * 60 ms`, so the trigger fires when the true speed is about `a * 60 ms`, which is 60 ms before the zero crossing at any `a`. A 50 ms landing is then down 10 ms before the turning point. The body travels `a * (60 ms)^2 / 2` further after the trigger: about 115 mm at `k_run_accel`, and about 200 mm in the sim, where ground friction adds to the deceleration at speed. On a pure side run (half sweep `legSweepRadius / 2`) a foot at `w >= 0.5` has that room before it reaches its own rest place on every suit: 248 mm for the medium, 227 mm for the light.

### Public API sketch

`src/unbound/animation/body_motion.hpp`:

```cpp
/// \brief One foot's step, in the root frame: how far its ankle target sits from the foot's rest
///   place. `right` and `forward` along the root's axes, `lift` along its `up` (never negative),
///   `pitch` radians about the root's `right`, added to `BodyMotion::foot_pitch` for this foot
///   (positive tips the toe down, so a positive pitch raises the heel). All zero at rest.
struct FootStep {
    Length right{};
    Length forward{};
    Length lift{};
    double pitch = 0.0;
    constexpr bool operator==(FootStep const&) const = default;
};

struct BodyMotion {
    // ...
    Length drop{};
    /// The left foot's step; zero at rest.
    FootStep left_foot{};
    /// The right foot's step; zero at rest.
    FootStep right_foot{};
    // foot_pitch, foot_roll, board_roll, foot_lift unchanged
};

/// \brief `torsoSkeletonPose`'s contract with its leg paragraph replaced by:
/// \detail Legs, when `drop != 0`, `foot_lift != 0` or a `FootStep` has a nonzero `right`,
///   `forward` or `lift` (else they stay as above): per side with `S` that side's step, the ankle
///   target is the foot's rest place under `T` plus `T.forward * S.forward + T.right * S.right +
///   T.up * (S.lift + foot_lift)`. The hip, `solveTwoBone`, the limb frames and the knee rule are
///   as before. The foot's axes are `T`'s pitched by `foot_pitch + S.pitch` about `T.right`, then
///   rolled by `foot_roll`. `S.pitch` alone does not re-pose the legs; it only turns that foot's
///   axes. The feet may differ in pitch. Foot within reach: the foot's origin is the target.
///   Every other consequence of the leg rule stands except those naming `stride_*`.
[[nodiscard]] SkeletonPose torsoSkeletonPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                             BodyMotion const& motion);
```

`bodySoleFrame`'s axes stay the rest-feet axes: it takes only `root_pitch`, `root_roll`, `foot_pitch` and `foot_roll`, never a `FootStep`. Reword its `\detail` so it no longer says "the right foot bone's axes" unconditionally: that holds with `right_foot.pitch == 0`.

`src/unbound/animation/gait_state.hpp`:

```cpp
/// \brief A foot of the gait; indexes `GaitState::feet`.
enum class GaitFoot : U8 { k_left, k_right };

/// \brief One foot's gait memory, in the heading frame, before `scaledFootStep`.
///   `right` and `forward`: the foot's offset from its rest place while planted, and its
///   offset from the rest place at lift-off in `lift_off_right` and `lift_off_forward` while
///   swinging. `held`: a plant holds this foot down until it runs out of reach.
struct FootGait {
    bool planted = true;
    bool held = false;
    Length right{};
    Length forward{};
    Length lift_off_right{};
    Length lift_off_forward{};
    std::int64_t swing_elapsed_ns = 0;
    std::int64_t swing_total_ns = 0;
};

/// \brief One agent's gait memory. Presentation only; never state, never on the wire.
///   `phase`: the right foot's cycle position in [0, 1) (0 its landing); the left is half a cycle
///   later. `velocity_mm_s`: the lagged horizontal velocity, world axes, z 0. `speed_mm_s`: the
///   lagged horizontal speed. `plant_armed`: a plant may fire. `plant_foot`, `plant_landing_*`:
///   the foot a running plant lands and where. `plant_active`: such a landing is under way.
struct GaitState {
    double phase = 0.0;
    Vec3<double> velocity_mm_s{};
    double speed_mm_s = 0.0;
    bool plant_armed = true;
    bool plant_active = false;
    GaitFoot plant_foot = GaitFoot::k_left;
    Length plant_landing_right{};
    Length plant_landing_forward{};
    std::array<FootGait, 2> feet{};
};

/// \brief What the gait reads of an agent in one frame. `velocity_mm_s` world axes, z ignored;
///   `heading_right`, `heading_forward` unit horizontal; `on_foot`: grounded and not skiing;
///   `view_elevation` radians, positive up.
struct GaitSample {
    Vec3<double> velocity_mm_s{};
    Vec3<double> heading_right{};
    Vec3<double> heading_forward{};
    bool on_foot = false;
    double view_elevation = 0.0;
};
```

`src/unbound/animation/gait.hpp`:

```cpp
/// \brief The travel `t` the feet step along, in the heading frame.
///   `right` and `forward` are the components; `|t| <= 1`, 1 in a steady run.
struct GaitTravel {
    double right = 0.0;
    double forward = 0.0;
};

/// \brief The foot's reach from its rest place: `restLegLength(suit) * k_step_half_leg_share`.
/// \pre `suit` valid. Pure.
[[nodiscard]] inline Length legSweepRadius(suit::SuitType suit);

/// \brief The step cycles per second of `suit` at the horizontal speed `speed`.
/// \pre `suit` valid; `speed >= 0`.
/// \detail `(L + (T - L) * min(speed, k_run_top_speed) / k_run_top_speed) * sqrt(leg_m / leg)`
///   with `L = k_gait_cadence_low_hz`, `T = k_gait_cadence_top_hz`, `leg =
///   restLegLength(suit)`, `leg_m` the medium suit's. Positive; strictly increasing up to
///   `k_run_top_speed`, constant above it; at one speed light > medium > heavy, because
///   light's leg < medium's < heavy's. Direction plays no part. Pure.
[[nodiscard]] inline double gaitCadence(suit::SuitType suit, Speed speed);

/// \brief The half stance sweep of `suit` at `speed` along the travel, before the side factor:
///   `min(legSweepRadius(suit), speed * k_gait_stance_share_max / (2 * gaitCadence(suit, speed)))`.
/// \pre as `gaitCadence`.
/// \detail Non-decreasing in `speed` and never above `legSweepRadius(suit)`; 0 at speed 0.
///   Pure.
[[nodiscard]] inline Length gaitHalfSweep(suit::SuitType suit, Speed speed);

/// \brief The share of a cycle a foot is down: `min(k_gait_stance_share_max, 2 * A *
///   gaitCadence(suit, speed) / speed)` with `A = gaitHalfSweep(suit, speed) / sqrt(1 + 3 *
///   travel.right^2)`.
/// \pre as `gaitCadence`, `speed > 0`; `|travel| <= 1`.
/// \detail For a unit travel: above 0.5 just over `k_walk_min_speed` going straight ahead or
///   back (both feet down for part of the cycle: a walk), below 0.5 at `k_run_top_speed` in every
///   direction and on every suit (both feet up for part of the cycle: a run). Never above
///   `k_gait_stance_share_max`. Pure.
[[nodiscard]] inline double gaitStanceShare(suit::SuitType suit, Speed speed, GaitTravel travel);

/// \brief The peak height of a swing, at `speed`, along a travel with half sweep `half_sweep`,
///   viewed at elevation `view_elevation` (radians).
/// \pre as `gaitCadence`; `half_sweep >= 0`.
/// \detail `min(leg * k_step_lift_leg_share, half_sweep / 2) + leg * (k_gait_lift_run_leg_share -
///   k_step_lift_leg_share) * r * m`, with `r = clamp((speed - k_gait_lift_walk_speed) /
///   (k_run_top_speed - k_gait_lift_walk_speed), 0, 1)` and `m` 1 for `|view_elevation| <= 45`
///   degrees, falling linearly to 0 at 60 degrees and beyond. Non-decreasing in `speed`.
///   Continuous. Pure.
[[nodiscard]] inline Length gaitSwingLift(suit::SuitType suit, Speed speed, Length half_sweep,
                                          double view_elevation);

/// \brief The toe-off pitch at `speed`, radians: `k_gait_toe_off_walk` up to
///   `k_gait_lift_walk_speed`, rising linearly to `k_gait_toe_off_run` at `k_run_top_speed`,
///   constant beyond. Positive. Pure.
[[nodiscard]] inline double gaitToeOff(Speed speed);

/// \brief The travel `state` steps along for the sample's heading.
/// \pre `sample`'s headings unit.
/// \detail With `v = state.velocity_mm_s`, `u = (dot(v, heading_right), dot(v, heading_forward))`
///   and `S = max(state.speed_mm_s, |v|)`: `u / S`, or zero when `S < 1` mm/s. `|t| <= 1`;
///   passes smoothly through 0 when the lagged velocity reverses. Pure.
[[nodiscard]] inline GaitTravel gaitTravel(GaitState const& state, GaitSample const& sample);

/// \brief Where `foot` lands, in the heading frame, as `(right, forward)` in `FootStep`.
/// \pre as `gaitCadence`; `|travel| <= 1`.
/// \detail With `A = gaitHalfSweep(suit, speed) / sqrt(1 + 3 * travel.right^2)`, `sr = A *
///   travel.right`, `sf = A * travel.forward` and `side` +1 for the right foot, -1 for the left:
///   `(sr + side * |sr|, sf)`; `lift` and `pitch` zero. Inside the disc of `legSweepRadius(suit)`
///   and on the foot's own side (`side * right >= 0`) for every `speed` and `travel`. Pure.
[[nodiscard]] inline FootStep gaitLanding(GaitFoot foot, GaitTravel travel, suit::SuitType suit,
                                          Speed speed);

/// \brief `foot`'s step in the steady gait at the right foot's cycle position `phase`.
/// \pre as `gaitLanding`; `speed > 0`; `0 <= phase < 1`.
/// \detail `u` the foot's cycle position (`phase` for the right, `frac(phase + 1/2)` for the
///   left), `b = gaitStanceShare(suit, speed, travel)`, `A`, `sr`, `sf`, `side` as `gaitLanding`.
///   Stance (`u < b`): `w = 1 - 2 u / b`, `right = sr * w + side * |sr|`, `forward = sf * w`,
///   `pitch = P * max(0, -w)^2`, `lift = toe * sin(pitch)`. Swing (`u >= b`): `p = (u - b) / (1 -
///   b)`, `h = p^2 (3 - 2p)`, `(right, forward)` from `(-sr + side |sr|, -sf)` to the landing by
///   `h`, `pitch = P * (1 - p)^3`, `lift = gaitSwingLift(suit, speed, A, view_elevation) * sin(pi *
///   p^0.7) + toe * sin(pitch)`. `P = gaitToeOff(speed)`, `toe = restLegLength(suit) *
///   k_gait_toe_leg_share`. Continuous in `phase`, also across the wrap from just below 1 to 0.
///   During stance the foot moves back at `2 A / (b / gaitCadence(suit, speed))`, which is `speed`
///   for a unit travel below the stance cap: the steady foot does not slide on the ground.
///   The two feet are half a cycle apart. `lift >= 0`, and in stance it only clears the toe.
///   The right foot's `right` is never negative, the left's never positive: the legs do not cross.
///   Pure.
[[nodiscard]] inline FootStep steadyFootStep(suit::SuitType suit, GaitFoot foot, GaitTravel travel,
                                             Speed speed, double phase, double view_elevation);

/// \brief The gait memory of `suit` already running as `sample` calls for, at `phase`.
/// \pre as `advanceGait`; `0 <= phase < 1`.
/// \detail `velocity_mm_s` the sample's horizontal velocity, `speed_mm_s` its magnitude, the feet
///   planted or swinging as `steadyFootStep` has them at `phase`, so `gaitFootStep` of the result
///   equals `steadyFootStep` (1e-6 mm). With a zero velocity or `!sample.on_foot`: zero speed,
///   both feet planted at rest. `plant_armed` true, nothing held. Pure.
[[nodiscard]] inline GaitState settledGait(suit::SuitType suit, GaitSample const& sample,
                                           double phase);

/// \brief `state` advanced by `elapsed_ns` of presentation time under `sample`.
/// \pre `suit` valid; `sample`'s headings unit; every field finite.
/// \detail `elapsed_ns <= 0` returns `state`. Otherwise sub-steps of at most `k_gait_step_ns`, the
///   sample constant across them. In each: the two lags; then, unless the gate below holds, the
///   plant, the phase at `gaitCadence` of the lagged speed, and the feet.
///   Gate: with `!sample.on_foot` or the lagged speed at or below `k_walk_min_speed`, phase and
///   feet do not change.
///   Feet: a planted foot's offset moves against the true velocity in the heading frame; that is
///   exactly `-(dot(v, right), dot(v, forward)) * elapsed` while nothing below acts on it, so it
///   does not slide on the ground. It lifts past its sweep's end, at the edge of its reach moving
///   outward, when it would cross to the other side, or at `k_gait_stance_share_max` of its cycle;
///   a held foot only by reach or by crossing. A swinging foot lands when its swing time is over.
///   Plant: when `|lagged| >= k_gait_plant_min_speed` and `dot(v, lagged) < k_gait_plant_ratio *
///   |lagged|^2`, once per such episode, the foot on the old travel side (for a mostly fore-aft
///   travel: the planted foot furthest along it, else the swinging foot closest to landing)
///   stays down if it is planted with its sweep position `w >= k_gait_plant_hold_w` (1 at the
///   landing, -1 at lift-off), and is otherwise on the ground within `k_gait_plant_land_ns`, at
///   `k_gait_plant_land_share` of its landing for the old travel. It is then held. The cycle is
///   re-based so that foot is at the start of its stance.
///   Invariants, every call, both feet, every suit and sample, of `gaitFootStep`:
///   `|(right, forward)| <= legSweepRadius(suit)`; `side * right >= 0`; `lift >= 0`; `0 <= pitch
///   <= gaitToeOff(speed)`; `0 <= phase < 1`. A steady sample settles onto `steadyFootStep` within
///   a few cycles. Result nearly independent of how `elapsed_ns` is split. Pure, deterministic.
[[nodiscard]] inline GaitState advanceGait(GaitState const& state, suit::SuitType suit,
                                           GaitSample const& sample, std::int64_t elapsed_ns);

/// \brief `foot`'s step in `state` for `sample`.
/// \pre as `advanceGait`.
/// \detail Planted: `(right, forward)` the stored offset, `w` its place in the current sweep (1 at
///   the landing, -1 at lift-off; 1 with a zero sweep), `pitch = P * max(0, -w)^2`, `lift = toe *
///   sin(pitch)`. Swinging: as `steadyFootStep`'s swing, from the stored lift-off point to the
///   current landing (the plant's stored point for the plant's foot), `p` the swing time share.
///   Pure.
[[nodiscard]] inline FootStep gaitFootStep(GaitState const& state, GaitFoot foot,
                                           suit::SuitType suit, GaitSample const& sample);

/// \brief `step` with `right`, `forward`, `lift` and `pitch` each multiplied by `share`.
/// \pre `0 <= share <= 1`. Pure.
[[nodiscard]] constexpr FootStep scaledFootStep(FootStep const& step, double share);
```

`src/unbound/animation/body_motion_drive.hpp`:

```cpp
/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre as today; `0 <= stride_phase < 1`.
/// \detail As today, except the Walking clause: when `walksOnFoot(state)` and `k =
///   walkLookScale(theta) > 0`, with `d` the unit horizontal velocity, `s` its speed and `t =
///   (dot(d, h.right), dot(d, h.horizontal))`: `drop = walkDrop(suit) * k` and each foot is
///   `scaledFootStep(steadyFootStep(suit, foot, t, s, stride_phase, theta), k)`. Otherwise both
///   feet are zero. `stride_phase` has no other effect. Pure.
[[nodiscard]] inline BodyMotion bodyMotionTarget(PlayerState const& state, WeaponAim const& aim,
                                                 AgentPresentation const& presentation = {},
                                                 double stride_phase = 0.0);

/// \brief One agent's motion memory: its smoothed motion, its gait, how much of the gait is
///   applied (`gait_share`, in [0, 1]), the pose time it was last resolved at, and whether it was
///   resolved since the last prune.
struct BodyMotionHoldEntry {
    BodyMotion motion{};
    GaitState gait{};
    double gait_share = 0.0;
    std::int64_t last_ns = 0;
    bool seen = false;
};

/// \brief Advances `state.spawn.agent_id`'s entry of `hold` to `pose_ns` and returns its motion.
/// \pre as `bodyMotionTarget`.
/// \detail With `S` the agent's `GaitSample` (`on_foot` = grounded and not skiing, the heading of
///   `aim.frame`, `view_elevation = theta`), `k = walkLookScale(theta)`:
///   - no entry, `pose_ns < last_ns` or a gap above `k_body_motion_snap_ns`: `gait =
///     settledGait(suit, S, 0)`, the motion is `bodyMotionTarget(state, aim, presentation)`,
///     `gait_share` is `k` when `walksOnFoot(state)` else 0.
///   - otherwise: `gait = advanceGait(gait, suit, S, elapsed)`; with `w` = on foot and the lagged
///     speed above `k_walk_min_speed`, `target = bodyMotionTarget(state, aim, presentation,
///     gait.phase)` with its `drop` set to `walkDrop(suit) * k` when `w` and the suit is not
///     preparing to ski; `motion = approachBodyMotion(motion, target, elapsed)`; `gait_share`
///     moves toward `w ? k : 0` by the same share as `approachBodyMotion`; then each foot of the
///     motion is `scaledFootStep(gaitFootStep(gait, foot, suit, S), gait_share)`.
///   Then `last_ns = pose_ns`, `seen = true`. A second call with the same `pose_ns` leaves the
///   motion unchanged. Entries of different agents are independent. The upper body fields never
///   read the gait: the feet alone carry its lag.
[[nodiscard]] inline BodyMotion resolveBodyMotion(BodyMotionHold& hold, PlayerState const& state,
                                                  WeaponAim const& aim, std::int64_t pose_ns,
                                                  AgentPresentation const& presentation = {});
```

`tools/arm_layout/hold_search.hpp`:

```cpp
/// \brief The largest cover of a `k_large` gun at a level look: the centre of the screen stays
///   free when aiming straight ahead.
inline constexpr double k_hold_large_level_cover_max = 0.15;

/// \brief The cover limit of `cls` at `pitch_deg`: `k_hold_large_level_cover_max` for `k_large` at
///   pitch 0, else `k_hold_cover_max`. Applies inside `holdCoverStrict`. Pure.
[[nodiscard]] constexpr double holdCoverLimit(HoldClass cls, double pitch_deg);
```

`holdHardFailure` and `holdFailureDepth` read `holdCoverLimit` where they read `k_hold_cover_max` today; their Doxygen says so.

## Acceptance criteria

Large guns:

- The heavy's `k_large` keys 0 and +30 are the rows in Design; every other row of `k_hold_curves` is unchanged, so light and medium are untouched.
- `search --hold --suit heavy --class large --report` reports 0 hard failures and 70 residuals, for every gun of `holdGunSet(heavy, k_large)`.
- At a level look no gun of that set covers more than `k_hold_large_level_cover_max` at a 90 degree FOV; every one still reaches `k_hold_gun_min`, at every checked pitch from -10 to +10.
- The muzzle moves less than 30 mm per whole degree of pitch, and the drawn muzzle equals `muzzlePoint` for every gun of the set.
- The kernel identity test passes, with its hash updated only if the rows changed it, and the commit message names that.

Gait, for every suit, every travel direction (forward, backward, both sides, diagonals):

- At `k_run_top_speed` both feet are off the ground for part of the cycle (stance share below 0.5).
- Just above `k_walk_min_speed`, going straight ahead or back, both feet are down for part of the cycle.
- Cadence rises with speed up to `k_run_top_speed`, and at one speed light > medium > heavy.
- A steady planted foot stays put on the ground: in the heading frame it moves back at the body's speed.
- Both feet stay inside the reach disc and on their own side at all times, in steady runs and through direction changes.
- Reversal: an agent settled at `k_run_top_speed` to one side and reversing at `k_run_accel`, from any starting phase, has the foot on the old travel side planted at the instant its velocity crosses zero, on that side of its rest place, and planted still 30 ms later.
- The upper body and camera ignore the gait: `eyePoint`, the held gun, the muzzle and every bone above the legs are the same with the feet at rest as with any `FootStep` values.
- Standing still, skiing and airborne, the feet return to rest as today; `body_motion` off gives the zero motion.
- Promises A, B, C, D, E, F, G and H still hold as stated in `body_motion_drive.hpp`, with E and A/D for walkers swept over the steady gait at `k_run_top_speed`.
- Scene scripts exist, run at 1280x720 and need nothing but the already-built `scene_viewer`.

Merge gate: `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`.

## Test contract

The tester works from the headers and this section. Tests pin relations; no test pins a tuning value (cadence numbers, lag times, lift shares, toe angles, plant shares). `k_hold_large_level_cover_max`, `k_hold_gun_min` and the 30 mm muzzle step are documented contracts and are read from their constants or the existing test.

`holdCoverLimit`: `k_large` at pitch 0 gives `k_hold_large_level_cover_max`; `k_large` at 5 and -10, and every other class at 0, gives `k_hold_cover_max`. `holdHardFailure`: a `k_large` measure at pitch 0 with cover between the two limits fails; the same at pitch 5 does not, and the same for `k_medium` at 0 does not. Shipped rows: `holdReport` for the heavy's `k_large` has no hard failure and its largest level cover is within `k_hold_large_level_cover_max`.

`gaitCadence`:

- Classes: 0, the middle of the range, `k_run_top_speed`, three times that.
- Positive; strictly increasing between 0 and `k_run_top_speed`; equal at top speed and above.
- At each of those speeds light > medium > heavy.

`gaitHalfSweep`:

- Non-decreasing in speed; 0 at speed 0; never above `legSweepRadius`; equal to it at `k_run_top_speed`.
- Boundary: the speed where the cap starts.

`gaitStanceShare`:

- At `k_walk_min_speed` plus 2 mm/s, unit travel straight ahead and back: above 0.5.
- At `k_run_top_speed`, the 8 travel directions, every suit: below 0.5.
- Never above `k_gait_stance_share_max`.
- Precondition `speed > 0` not tested.

`gaitSwingLift`:

- Non-decreasing in speed.
- Larger at `k_run_top_speed` than at `k_gait_lift_walk_speed`.
- The same at elevations 0 and 45 degrees; lower at 60, equal to the walking part at 60 and 89, symmetric in the sign of the elevation.
- Continuous across 45 and 60.

`gaitToeOff`: non-decreasing, constant above `k_run_top_speed`, positive at 0.

`gaitTravel`:

- Zero velocity and zero speed gives zero.
- Magnitude never above 1.
- Heading turned by 90 degrees rotates the components.
- Lagged speed above the true velocity shrinks it without changing its direction.

`gaitLanding` and `steadyFootStep`, for every suit, the 8 directions, speeds `k_walk_min_speed + 2 mm/s`, 3 m/s and `k_run_top_speed`, 64 phases:

- Inside the reach disc; `side * right >= 0`; `lift >= 0`.
- Continuous across phases including the wrap: the largest step between neighbouring phases shrinks as phases get finer.
- Stance foot moves back at `speed` along the travel for a unit travel on the leg cap.
- Lift is nonzero in a swing away from its ends.
- Left at `phase` equals right at `frac(phase + 1/2)` mirrored in `right` for a straight run.
- `gaitLanding` equals the step at the start of stance.

`settledGait`:

- `gaitFootStep` of the result equals `steadyFootStep` at that phase, every suit and direction.
- Velocity zero or `on_foot` false gives both feet planted at rest.

`advanceGait`:

- Boundaries: `elapsed_ns` 0 and negative return the state unchanged; a single call of 1 s equals, within a stated tolerance on phase, many small calls.
- Gate: `on_foot` false, and a lagged speed at or below `k_walk_min_speed`, each leave phase and feet alone, while the lags still move.
- Steady: settled at each direction, a few cycles later the state still matches `steadyFootStep` at its own phase (tolerance a few mm). Phase advances at `gaitCadence`.
- Planted foot, one sub-step away from any lift condition: the offset moves by exactly `-velocity * elapsed` in the heading frame.
- Invariants of the `\detail`, over a scripted input of direction changes (every 200 ms a new direction among the 8, full speed reversals, speed drops to 0 and back), every suit, 60 and 240 frames per second.
- Reversal: every suit, both sides, 8 starting phases, the reversal from `k_run_top_speed` at constant `k_run_accel`: the acceptance criterion's three statements. The same fore-aft: some foot is planted at the zero crossing.
- A speed change without reversal (a 20 % slowdown): the plant does not fire, `plant_active` stays false.

`resolveBodyMotion`:

- First call for an agent, `pose_ns` backward, and a gap above the snap: the motion equals `bodyMotionTarget`'s feet at phase 0.
- Steady run: over a full cycle both feet's steps equal the gait's (share 1 at level look).
- Second call at the same `pose_ns`: unchanged.
- Skiing, airborne, standing still: feet go to zero, at the same rate as the other fields.
- Look taper: at `walkLookScale(theta) == 0` feet settle at zero.
- A skier's feet are at rest.
- Two agents: independent.
- The upper body ignores the gait: every field of the motion other than the feet is the same for two runs that differ only in their starting phase.

`bodyMotionTarget`: walking feet follow `stride_phase`; not walking they are zero at every `stride_phase`; `stride_phase` touches nothing else.

`torsoSkeletonPose`:

- Zero steps give the existing exact results.
- A step on one foot moves only that side's thigh, shin and foot.
- The foot's origin is the target within reach.
- `pitch` turns only that foot's axes, leaves origins alone, and does not trigger leg re-posing.
- Limb rules as before.

`body_no_clip`, `weapon_clearance` and `held_arm_model` sweeps replace `motion.stride_phase = k / 16.0` by `bodyMotionTarget(state, aim, {}, k / 16.0)`. The weapon-clearance promise E speeds use `k_run_top_speed` in place of the leg-limited speed.

Smoke scenario, in `//src/unbound/app` next to `motion_relations_test` because it steps the world: one agent of each suit on `testing::flatFloor` (`flatGroundMap`), driven through `stepWorld` with real strafe input alternating left and right every 400 ms for 3 s at a level look, resolved through `resolveBodyMotion` at 60 frames per second. Assert the invariants on every frame and, at each sign change of the sideways velocity once the agent has reached top speed, that the foot on the old travel side is planted.

Must not be tested: exact tuning values, the sub-step size, private lift-off bookkeeping fields beyond what a relation above reads, exact hold rows (the rules test them), exact cover per gun, pictures.

## Playtest steps

Offline session (`./play`), default `fov_deg` 90, `self_view` med, `body_motion` on.

1. Large guns, first person. Heavy, in turn with the mortar, chaingun L, disc launcher L, grenade launcher L and boom blaster. Stand, then run forward, aiming level.
   - Correct: the gun sits left of and above the crosshair, the middle of the screen is free, you can tell which gun you hold.
   - Wrong: it still reaches toward the crosshair, or blocks noticeably more of the top left than before.
   - Over-corrected: at a level look you cannot see the gun at all.
   - Also try a medium impaler on the large carrier: it may be small but must be there.
2. Large guns, third person, port 1 (the view cycle key; `bind_view_third_1` is unbound by default). The gun rests on the left shoulder and the large arm still holds it; rounds visibly leave its muzzle.
3. Run forward, third person, each suit, 10 m/s on flat ground.
   - Correct: reads as a run, about two strides a second, long reach, heels kicking up behind, both feet in the air between landings. The heavy's legs swing a bit slower than the light's.
   - Wrong: fast scurrying, or a walk.
   - Over-corrected: a slow-motion bounding look, feet hanging in the air.
4. Strafe left and right at full speed, third person.
   - Correct: a quick side run, feet never crossing.
   - Wrong: feet sliding on the ground, legs crossing.
5. A-D-A-D, spectated in third person or with a bot duel (`/bot`), then in your own third person.
   - Correct: on each change the outer foot lands out there and the body pushes off it, with the upper body and view snapping to the input with no delay.
   - Wrong: any lag of aim, view or the upper body; feet snapping; legs collapsing together at each change.
   - Over-corrected: the legs visibly fall behind the body for more than a beat.
6. First person, look down while running: feet in view read as a run, no gun enters a leg, and at steep looks the legs quieten as before.
7. Run to ski to run, jump and land: no pop bigger than a quick settle.

## Sequencing

Each step builds and passes on its own. Part 1 and Part 2 are independent; a coder killed after step 1 leaves a useful, green tree.

1. Hold rows.
   - `hold_search.hpp` and `hold_search.cpp`: `k_hold_large_level_cover_max`, `holdCoverLimit`, the two callers, their Doxygen.
   - `hold_table.hpp`: the two rows and the `\detail` sentence.
   - Run `bazel run //tools/arm_layout:search -- --hold --suit heavy --class large --report`, confirm 0 hard, 70 residuals.
   - Run `tools/run_tests.sh`. Update `k_kernel_identity_hash` if it moved, and any measured number in a comment the rows changed (`arm_layout`, `large_arm_pose`). A failing `weapon_clearance_test` on the large carrier (contract pitches 0 to 45) is a blocker: report it instead of moving the rows further.
   - Delete item (a) from `docs/issues/low-26-10-18-10-large-carrier-view-and-claws.md`.
   - Add `tools/scene_viewer/scenes/framing_a_large_first_person.sh`: for each of `mortar`, `chaingun_l`, `disc_launcher_l`, `shuriken_launcher_l`, `impaler_l`, `grenade_launcher_l`, `boom_blaster`:

     ```sh
     bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$gun" --suit heavy \
         --weapons "melee,shotgun,chaingun_s,disc_launcher_m,$gun,none" --camera first \
         --size 1280x720 --map drop --spawn-xy 60000,0 --do "switch:4@0,look:0,30@600" --at 500,800
     ```
2. Gait leaves, no users.
   - In `body_motion.hpp` add `FootStep` only.
   - Add `gait_state.hpp` and `gait.hpp` with targets `:gait_state` and `:gait`.
   - Move `k_walk_min_speed`, `k_step_half_leg_share` and `k_step_lift_leg_share` there, and include `gait.hpp` from `body_motion_drive.hpp` with its dep.
   - All of the API sketch's `gait.hpp` functions, implemented and unit-tested enough for the coder's own confidence. `body_motion_drive` keeps working: `k_step_half_time_ns` stays until step 3.
3. The switch, one commit, since `BodyMotion`'s fields and every user change together.
   - `BodyMotion` fields; `torsoSkeletonPose` leg rule; `bodySoleFrame`'s doc; `bodyMotionTarget`; `approachBodyMotion`; `BodyMotionHoldEntry`; `resolveBodyMotion`; `untaperedHalfStep`; remove `k_step_half_time_ns`; file comment promises.
   - Users: `held_arm_model.cpp` and `.hpp`.
   - Existing tests naming stride fields in `body_motion_drive_test`, `body_motion_test`, `weapon_clearance_test`, `human_arm_pose_test`, `body_no_clip_test`, `joint_angles_test`, `ski_lock_lean_test`, `entity_effects_test`, `body_pose_test`, `skeleton_pose_test`, `joint_limits_scenarios_test`, and `tests/render_sim/mannequin_step_world_test`: translate each to the new fields, delete assertions pinned to the old cadence or stance share.
   - Check `grep -rn 'stride_\|k_step_half_time' src tools tests unbound` comes back empty, except the word in prose where it stays true.
   - Tune `k_gait_lift_run_leg_share` only by the rule in Design, then re-measure the margins in the file comment from the promise tests' logs.
4. Scenes and issue text.
   - Replace `tools/scene_viewer/scenes/stride_a_walk.sh` by `gait_a_run.sh`. Same structure, `--size 1280x720` only, `--do "switch:${largest_slot}@0,move:f:1800@200"` and `move:r:1800@200`, `--at 1200,1240,1280,1320,1360,1400,1440,1480,1520,1560,1600,1640` (one cycle at top speed). Update any reference found by `grep -rn stride_a_walk docs tools`.
   - Add `gait_b_reversal.sh`: each suit, `--camera front --distance 6000 --size 1280x720 --map drop --spawn-xy 60000,0`, `--do "move:l:700@200,move:r:700@900"`, `--at 900,940,980,1020,1060,1100,1140,1180,1220`. The header says what correct looks like: the left foot out left, then the body moving away from it.
   - Rewrite item (b) of `docs/issues/low-26-10-01-12-body-animation-taste.md` to what stays open: the glide at +60 pitch, slope-following feet. Remove "the feet stay flat through the swing" and the heavy's weight remark.

Parallel: step 1 touches `hold_table.hpp` and `tools/arm_layout`; do not run it beside a plan that moves holds. Steps 2 to 4 touch most of `src/unbound/animation` tests; do not run them beside a plan that changes `BodyMotion` or `torsoSkeletonPose`.

Docs left to the orchestrator: STATUS (the kernel hash line if it moved, the pose rules line), MAP (`gait_state.hpp`, `gait.hpp` in the animation section), PLAYTEST steps above, and any existing step that describes the old stride.

Follow-ups for the backlog: pelvis yaw into the travel direction, which would give the side run a longer stride (its stance sweep is half the forward one, because feet must stay on their own side); ground lean at speed; slope-following feet; a light body bob.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time). The hold rows are constexpr data; the gait is renderer memory.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
