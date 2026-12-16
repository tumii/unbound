# PLAN-steer-lean: the body leans into the pressed direction in flight and on skis

Status: ready
Pair: normal
Backlog source: none; the developer's request in the planning session, quoted:
> - if you fly or ski and press a direction, the lean shall follow it. This is like the feet are already reacting. The body lean afaik is based on speed, so only shows the state, not the input.
> - for skiing, I also want to see visible lean into a direction, ego may go a bit more into the knees in that side, upper body moving in the steering direction => should improve visual indication of the upcoming motion
> - the body shall still not leave the capsule, the feet may, a bit, if necessary to give a realistic pose.

Concept sources: guidance/unbound - movement.csv rows `,on ground: direction + ski,"cancel friction in certain direction, i.e. you can steer at the cost of speed"` and `,"down, aka. ski","if jetting: jet downwards, if not: ski"`. No `guidance/deviation-*.md` or `guidance/under-playtest-*.md` touches them.
Owner of the plan: planner + developer.

## Goal

A suit's body shows where its player is about to go, not only where it is going: in flight the lean follows the held move keys on top of the speed lean, and on skis the body leans into the pressed direction like a carving skier (feet out, inside knee deeper, body lower).
Opponents read the next move earlier (TARGET.md: readable fast jetpack combat); presentation only, nothing in the simulation changes.

## Scope

- In:
  - Flight lean = speed lean + a 10-degree key lean toward the held horizontal steer, the sum capped in length (a circle) at `k_air_lean_max` (15 degrees). The circle also replaces today's per-axis clamp for the speed lean alone.
  - Ski key lean on the ground and while preparing to ski: 10 degrees toward the held direction, backward at most 4 degrees, feet levelled on the ground and slid outward, body lowered so the outside knee keeps its crouch bend and the inside knee bends deeper.
  - The promises in `body_motion_drive.hpp`'s file comment for both (C rewritten with a recorded clash, J new), one new leaf header, one scene script.
- Out (non-goals, follow-ups at the end):
  - The on-foot (walking/running) lean; the ski lock lean; the 2D renderer.
  - Tilting or moving the ski board under the lean (the board keeps its cushion pose; the feet slide along its long axis).
  - Renaming `LegSwingInput` (it now feeds the lean too).
  - The stale reach margins in the file comment (ISSUE 26-12-10-02).

## Current state

Read for this plan (HEAD 1cba56b):
- `src/unbound/animation/body_motion_drive.hpp` (header-only, target `//src/unbound/animation:body_motion_drive`): `bodyMotionTarget(state, aim, presentation, stride_phase, lagged_velocity, leg_swing)`.
  - Flight rule (airborne = neither `body.grounded` nor `presentation.structure_supported`): `root_pitch = k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)`, `root_roll` the same with `h.right`; each axis clamped on its own, so a diagonal velocity reaches 15 degrees on both axes (about 21 degrees of tilt). `k_air_lean_max` = 15 degrees, `k_air_lean_full_speed` = 20 m/s. Feet: `flightTuckStep(flightTuck(root_pitch))`, or `legSwingStep(legSwingOf(leg_swing, root))` when not skiing.
  - A grounded skier (`body.skiing`, grounded) falls into the same branch with `lean() == 0`: no lean, `feet_level = 0`, `drop = crouchDrop(suit)` (light 55, medium 80, heavy 85 mm).
  - `presentation.ski_preparing` (not locked): `root_pitch = root_roll = 0`, `feet_level = 0`, `drop = crouchDrop`.
  - On foot (`leansOnFoot`): `groundLean` (8 degrees max, 1 back) with `feet_level = 1`; `drop = max(drop, levelStanceDrop(...))`. This is the mechanics the ski lean reuses: `torsoSkeletonPose` (`body_motion.hpp`) turns the body about the shoulder point `P0` and, with `feet_level == 1`, puts each ankle target at the foot's leaned rest place moved down to its rest height with level soles, so a lean slides the feet away from it on the ground.
  - `leg_swing.steer` is `steeredJetDirection(state, constraint)` (`leg_swing.hpp`): the held move keys turned into a world direction (`steerWalkDirection`), plus `thrust_z` while the jet is held. The renderer passes it for every drawn suit (`renderer3d_impl.cpp` `resolveBodyMotions`); remote agents carry their held keys in `AgentLook::held` (`unbound/state/held_controls.hpp`), so remote suits lean too. The only other callers passing a non-default `LegSwingInput` are tests.
- The ski board's long axis follows `presentation.ski_axis`, the ski heading while skiing with a direction held (`physics_world.cpp`), 3 capsule radii long and 1 wide (`render/ski_dish_tuning.hpp`); a lean along the held direction slides the feet along that long axis.
- Capsule radii (`unbound/common/suit/suits.hpp`): light 300, medium 500, heavy 700 mm.
- Promise tests: `weapon_clearance_test.cc` (`BodyMotionPromisesTest.*`, size large, about 160 s alone); `leg_swing_test.cc`, `body_motion_drive_test.cc`, `src/unbound/app/leg_swing_smoke_test.cc`.
- Status: `docs/status/animation.md` "Arms, animation, rig" (flight lean, leg swing, ski crouch sentences). Issues touched: ISSUE 26-10-01-11 (body motion promise failures; gains the recorded diagonal flight clash), ISSUE 26-10-01-12 (body motion taste; unchanged).

## Probe results

All three rounds apply the rules of this plan to `body_motion_drive.hpp` and measure with weapon_clearance_test's helpers (`motionClash`, `reachShortfallMm`, `worstLevelFootMissMm`).
Sanity: with no lean every round reproduces the shipped `[measured] B/D skiing` lines exactly (clash 0.00; shortfall light -67.67, medium -64.80, heavy -280.42 mm), and rounds 1 and 2 agree on the unleaned torso reach (342.2 / 395.4 / 447.3 mm).

- `probes/ski-steer-lean-1/` (BASE 4a6f906): a per-axis clamp of speed + key lean puts guns up to 29 mm into the body on diagonals; heavy 16 mm with no key at full diagonal speed (today's game, untested). Plain levelled ski lean: inside knee does not bend more (outside leg straightens). Superseded by round 2.
- `probes/ski-steer-lean-2/` (BASE 1cba56b):
  - Flight, combined lean capped as a circle; grid: rest and full lean speed along 16 azimuths, no steer and the 8 flat move directions, view yaw 0, pitches -45..45 by 15, every hand-held gun: cap 15 deepest clash light 0.00, medium 2.26 mm (impaler M into the right thigh, pitch -45), heavy 1.95 mm (chaingun M into the head, pitch +45); cap 13 and 11: 0.00 on every suit. Developer's decision: keep 15, record the clash.
  - Ski lean with `skiLeanDrop`, 8 key directions, view yaw 0, 5-degree pitch grid -45..45: clash 0.00 and foot miss 0.0000 at every lean 4..12 and back 0..4. Worst reach shortfall at 10 degrees: light -37.43, medium -30.26, heavy -213.64 mm (fails -20 only at 12, medium -19.41). Torso horizontal reach beyond max(radius, unleaned reach) at 10: light 18.07 mm (the head, already 42 mm outside the 300 mm radius looking down unleaned), medium -96.56, heavy -243.27; the shipped on-foot lean (8 degrees, standing, same grid) gives light 23.49, medium -85.52, heavy -231.73. Back 4 at 10: clash 0.00, shortfall at most -44.50, light torso excess negative. Foot reach at 10: light 455.0, medium 526.6, heavy 611.1 mm. Max drop at 10: light 90.1, medium 119.2, heavy 129.8 mm.
  - Knees, pure roll right at level aim (hip-to-ankle mm / knee flex deg, inside then outside): at 0 light 810.0/41.4 both; at 10 light inside 780.9/51.2, outside 810.0/41.4; medium inside 831.5/56.9, outside 865.0/47.7; heavy inside 893.9/57.7, outside 935.0/47.3.
- `probes/ski-steer-lean-3/` (BASE 3729882): the final rules and constants of this plan (circle cap 15 with and without keys, ski 10 / back 4, `skiLeanDrop` skipped at zero lean) against all 84 tests depending on `body_motion_drive` plus weapon_clearance_test: the only failures are the tests the test contract rewrites (`body_motion_drive_test` 7 tests, `leg_swing_test` 2, `leg_swing_smoke_test` 1, weapon_clearance_test's `AirborneWithTheLegsSwungNoGunEntersTheBody`, heavy 1.94 mm). `held_arm_model_test`, `body_no_clip_test`, every `tools/arm_layout` test and the thruster tests pass; `SkiingCrouchesByTheSuitsDropAndNotSkiingDoesNot` passes again (exact no-key drop).

## Design

Module: `//src/unbound/animation` only (presentation; no simulation, wire, map or kernel-hash change). New leaf header for the new rules; `body_motion_drive.hpp` calls them. No new dependency edge outside the module (the new target's deps are a subset of `body_motion_drive`'s).

### Rules

- **Steer share**: the unit direction of `leg_swing.steer`'s horizontal part in the heading basis, `(forward, right)`; zero when `steer.x^2 + steer.y^2 <= 1e-9` (the same threshold as `legSwingOf`: no move key, hover, pure up or down). `steer.z` is ignored.
- **Flight** (the flight branch, airborne): velocity lean `V = (lean(h.horizontal), lean(h.right))` as today (each axis in `[-15, 15]` degrees); `S = V + k_air_steer_lean * share`; when `|S| > k_air_lean_max`, `S` is scaled to length `k_air_lean_max`. `root_pitch = S.pitch`, `root_roll = S.roll`; tuck, swing and feet follow from this root as today. Consequences: hovering with a key leans 10 degrees toward it; full speed forward plus the back key leans 5 degrees forward; full speed forward with a sideways key leans `(15, 10) * 15 / 18.03 = (12.5, 8.3)` degrees (pitch, roll); with no key and a velocity lean of length at most 15 nothing changes bit for bit; a diagonal velocity alone now leans 15 degrees along the diagonal instead of 15 on each axis.
- **Ski stance** (`skiLeans`): `!body.ski_locked && (presentation.ski_preparing || (body.skiing && (body.grounded || presentation.structure_supported)))`. Checked after the lock and the on-foot branch, before the flight branch (so preparing in the air takes it too).
  - `root = skiSteerLean(share) = (max(k_ski_steer_lean * share.forward, -k_ski_steer_lean_back), k_ski_steer_lean * share.right)`: 10 degrees toward the key, backward at most 4; a back diagonal is (-4, ±7.07).
  - `feet_level = 1` (also with no key: without a root lean it has no effect, `torsoSkeletonPose`), both `FootStep`s zero, foot angles zero.
  - `drop = skiLeanDrop(state, aim.frame, m, crouchDrop(suit))`, then `max` with `levelStanceDrop` as every `feet_level` state already does. `skiLeanDrop` is exactly `crouchDrop` with no lean (no evaluation, so the unleaned ski target is bit for bit today's but for `feet_level`), and with a lean the smallest drop at which neither leg's hip-to-ankle distance exceeds its unleaned crouch length: the outside leg keeps its crouch bend, the inside one bends deeper (probe round 2 knees).
- Smoothing: unchanged (`approachBodyMotion`, 120 ms); the lean, the drop and `feet_level` blend between flight, ski and on foot like every other field.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_air_steer_lean` | 10 degrees | `steer_lean.hpp` | developer |
| `k_air_lean_max` | 15 degrees (unchanged), now the length cap of the combined flight lean | `body_motion_drive.hpp` | developer; probe round 2 (cap 15: medium 2.26, heavy 1.95 mm clash recorded) |
| `k_ski_steer_lean` | 10 degrees | `steer_lean.hpp` | developer; probe round 2 (largest with the 20 mm reach margin is 11) |
| `k_ski_steer_lean_back` | 4 degrees | `steer_lean.hpp` | developer; probe round 2 (largest searched, every check passes) |

### Public API sketch

New file `src/unbound/animation/steer_lean.hpp` (header-only), target `//src/unbound/animation:steer_lean`, deps `:body_motion`, `:skeleton_frame`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/state:agent`, `//unbound/state:agent_presentation` (trim to what it includes; `scripts/unused_deps.py --check`).

```cpp
// What the held move keys add to a suit's lean: the key lean in flight and on skis, and the drop
// that bends the inside knee of a ski lean. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief The key lean in flight, radians (10 degrees). Developer's choice.
inline constexpr double k_air_steer_lean = 10.0 * std::numbers::pi / 180.0;

/// \brief The ski key lean toward the held direction, radians (10 degrees). The promise J sweep
///   (body_motion_drive.hpp) holds at it; at 12 degrees the medium's right hand keeps less than
///   20 mm to the grip.
inline constexpr double k_ski_steer_lean = 10.0 * std::numbers::pi / 180.0;

/// \brief The largest backward ski key lean, radians (4 degrees). Promise J holds at it.
inline constexpr double k_ski_steer_lean_back = 4.0 * std::numbers::pi / 180.0;

/// \brief A unit horizontal steer direction in a heading basis: `forward` along the heading,
///   `right` along its right; both 0 for no steer.
struct SteerShare {
    double forward = 0.0;
    double right = 0.0;
    constexpr bool operator==(SteerShare const&) const = default;
};

/// \brief A lean: `pitch` positive forward, `roll` positive right, radians.
struct SteerLean {
    double pitch = 0.0;
    double roll = 0.0;
    constexpr bool operator==(SteerLean const&) const = default;
};

/// \brief The direction of `steer`'s horizontal part in the basis `(forward, right)`.
/// \pre `forward` and `right` unit, horizontal (z 0) and orthogonal; `steer` finite.
/// \detail With `d = (steer.x, steer.y, 0)`: `SteerShare{}` when `d.x^2 + d.y^2 <= 1e-9`;
///   otherwise `{dot(d, forward) / |d|, dot(d, right) / |d|}`, of unit length (1e-12).
///   `steer.z` has no effect; scaling `steer` by a positive factor changes nothing; `steer`
///   along `forward` gives `{1, 0}`, along `right` `{0, 1}`, along `-forward` `{-1, 0}`. Pure.
[[nodiscard]] SteerShare steerShareOf(Vec3<double> const& steer, Vec3<double> const& forward,
                                      Vec3<double> const& right);

/// \brief The ski key lean for `share`: `{max(k_ski_steer_lean * share.forward,
///   -k_ski_steer_lean_back), k_ski_steer_lean * share.right}`.
/// \pre `share` is `SteerShare{}` or of unit length.
/// \detail Zero share gives the zero lean; forward `{1, 0}` gives pitch `k_ski_steer_lean`;
///   right `{0, 1}` roll `k_ski_steer_lean`, left roll `-k_ski_steer_lean`; back `{-1, 0}` pitch
///   `-k_ski_steer_lean_back`; a back diagonal keeps its full roll share and clamps only the pitch.
///   Length never above `k_ski_steer_lean`; pitch never below `-k_ski_steer_lean_back`. Pure.
[[nodiscard]] SteerLean skiSteerLean(SteerShare share);

/// \brief The flight lean: `velocity_lean` plus `k_air_steer_lean` toward `share`, capped in
///   length at `cap`.
/// \pre `cap > 0`; inputs finite; `share` as `skiSteerLean`.
/// \detail `s = {velocity_lean.pitch + k_air_steer_lean * share.forward, velocity_lean.roll +
///   k_air_steer_lean * share.right}`; when `hypot(s.pitch, s.roll) > cap` both are multiplied
///   by `cap / hypot(...)`, else `s` is returned unchanged (bit for bit). So the result's length
///   is at most `cap` (1e-12), its direction is that of `s`, a zero share returns `velocity_lean`
///   itself when its length is at most `cap`, and a share opposite a velocity lean of length
///   `k_air_steer_lean` or more shortens it by `k_air_steer_lean`. Pure.
[[nodiscard]] SteerLean flightLean(SteerLean velocity_lean, SteerShare share, double cap);

/// \brief Whether `state` takes the ski key lean: `!body.ski_locked &&
///   (presentation.ski_preparing || (body.skiing && (body.grounded ||
///   presentation.structure_supported)))`. Speed and keys play no part. Pure.
[[nodiscard]] bool skiLeans(PlayerState const& state, AgentPresentation const& presentation);

/// \brief The drop of a ski lean: the smallest drop, not below `crouch_drop`, at which neither
///   leg's hip-to-ankle distance exceeds its unleaned crouch length.
/// \pre as `torsoSkeletonPose` (body_motion.hpp); `0 <= crouch_drop <
///   restLegLength(state.spawn.suit_type)`.
/// \detail Exactly `crouch_drop` when `motion.root_pitch == 0 && motion.root_roll == 0` (nothing
///   else is evaluated). Otherwise, per leg: `r` = the distance from the thigh's to the foot's
///   origin in `torsoSkeletonPose(state, aim_dir, BodyMotion{.drop = crouch_drop})` (the
///   crouched leg); with the leaned thigh origin `h0` and the ankle `target` as
///   `levelStanceDrop` builds them for `motion` (root lean only, level share `feet_level` when a
///   lean is set, `motion`'s step of that side and `foot_lift`), `u` the root's up, `c = target -
///   h0`: `d = max(0, -(c.u) - sqrt((c.u)^2 - |c|^2 + r^2))`, or 0 when the term under the root is
///   negative. Result `max(crouch_drop, d_left, d_right)`. Consequences, for `motion` with
///   `feet_level == 1`, zero steps and `drop` set to the result: each leg whose `d` binds has its
///   hip-to-ankle distance equal to its crouched `r` (1e-6 mm), the other leg's is at most its
///   `r`; under a pure right roll the left (outside) leg binds, so its knee keeps the crouch bend
///   and the right (inside) knee bends further; continuous in the lean; at least
///   `crouch_drop`. Does not read `drop`, `torso_pitch`, `head_pitch` or the foot angles. Pure.
[[nodiscard]] Length skiLeanDrop(PlayerState const& state, Vec3<double> const& aim_dir,
                                 BodyMotion const& motion, Length crouch_drop);

}  // namespace unbound
```

Changed: `bodyMotionTarget` in `body_motion_drive.hpp` (signature unchanged; `#include "src/unbound/animation/steer_lean.hpp"`, BUILD dep `:steer_lean`). Its `\detail` replaces the flight-lean, preparing and "default `LegSwingInput{}` gives today's motion bit for bit" sentences with:

```cpp
///   - Flight rule (none of the cases below applies): with `V = {k_air_lean_max * clamp(dot(v,
///     h.horizontal) / k_air_lean_full_speed, -1, 1), the same with h.right}` when airborne, else
///     zero, and `K = steerShareOf(leg_swing.steer, h.horizontal, h.right)` when airborne, else
///     `SteerShare{}`: `(root_pitch, root_roll) = flightLean(V, K, k_air_lean_max)`. So the body
///     leans toward the held keys (`k_air_steer_lean` hovering) on top of the speed lean, never
///     longer than `k_air_lean_max` in any direction. Then feet as before: the tuck of
///     `root_pitch`, or the swing in the root these angles give.
///   - Ski stance (`skiLeans(state, presentation)`, after the lock and on-foot cases): with
///     `L = skiSteerLean(steerShareOf(leg_swing.steer, h.horizontal, h.right))`: `root_pitch =
///     L.pitch`, `root_roll = L.roll`, `feet_level = 1`, both feet the zero step, `foot_pitch =
///     foot_roll = board_roll = 0`; `drop = skiLeanDrop(state, aim.frame, m, crouchDrop(suit))`
///     (`m` the motion so far), then raised to `levelStanceDrop` like every `feet_level` state.
///     This replaces the old preparing case and the grounded skier's zero lean: with no
///     horizontal steer the ski motion is the old one except `feet_level == 1`.
///   `leg_swing` has no effect in the on-foot and lock cases; `LegSwingInput{}` gives the old
///   motion bit for bit except `feet_level` in the ski stance and a speed lean longer than
///   `k_air_lean_max` (a diagonal), which is now shortened to it.
```

File comment of `body_motion_drive.hpp`, promise C replaced and J added (the coder copies these; the tester asserts them):

```text
//   C. Airborne at any horizontal velocity and any held keys (the flight lean of `flightLean`,
//      length at most k_air_lean_max), view pitches -45 to +45 degrees: every gun is clear on the
//      light; on the medium and the heavy a gun may enter the body by at most 2.5 mm on diagonal
//      leans (measured 2.26 mm, medium impaler M into the right thigh at -45; 1.95 mm, heavy
//      chaingun M into the head at +45; ISSUE 26-10-01-11). C also holds with the legs swung by
//      any `legSwingOf` swing; a sideways swing puts each thigh with its hip ball into the other
//      side's, up to the bound of `leg_swing_test` (accepted).
//   J. Ski key lean (`skiLeans`; the lean of `skiSteerLean` for each of the eight key
//      directions; the drop of `bodyMotionTarget`), every suit and hand-held gun, view yaw 0,
//      view pitches -45 to +45 (5-degree grid and ends): every gun is clear, both feet stand on
//      their targets within 1 mm, the right hand reaches the grip with at least 20 mm to spare
//      (measured at least 30 mm, the medium), and no torso part (head, jaw, neck, yoke, chest,
//      abdomen, pelvis, backpack) lies further from the capsule axis, horizontally, than the
//      larger of the capsule radius and its unleaned ski reach at the same aim by more than the
//      on-foot lean of length k_ground_lean_max (forward, left, right, both forward diagonals,
//      standing still, same grid) moves it, and never further at all on a suit whose on-foot
//      lean keeps the torso inside (medium and heavy). Measured: light 18.1 mm against the
//      on-foot lean's 23.5 (its head is already 42 mm outside its 300 mm radius looking down);
//      medium and heavy at least 96 mm inside. The feet may leave the capsule (light up to 455 mm
//      from the axis at radius 300); they stay on the board, whose long axis is the held
//      direction.
```

### Blast radius

- `//src/unbound/animation:steer_lean` (new): 0 dependents before; after step 2 everything that depends on `body_motion_drive`.
- `//src/unbound/animation:body_motion_drive` (`body_motion_drive.hpp`, header-only): 121 targets depend on it (`bazel query 'rdeps(//..., //src/unbound/animation:body_motion_drive)' | wc -l`), 85 of them tests (weapon_clearance_test included). The edit is unavoidable (the rule lives in `bodyMotionTarget`) and is one sequencing step; the new code sits in the new leaf header.
- Not edited: `leg_swing.hpp` (rename of `LegSwingInput` is a follow-up), `body_motion.hpp`, any render file.
- Size: coder files 6 (`steer_lean.hpp`, `body_motion_drive.hpp`, `animation/BUILD.bazel`, one new and two edited scene scripts); 1 module plus `tools/scene_viewer/scenes`; about 50 to 80 coder turns.

### Derived data

- Kernel hash, snapshot version, map data: none (presentation only).
- Hold tables (`suit/hold_table.hpp`), joint-limit tables, thruster clearance tables: the tuck range stays `[0, flightTuck(k_air_lean_max)]`, the flight lean stays inside 15 degrees on each axis. Held-arm driven airborne states at diagonal velocities (`held_arm_model.cpp`, 40 m/s, dir 135/225 among them) now lean 15 degrees along the diagonal instead of 15 per axis; `held_arm_model_test`, `body_no_clip_test` and the `tools/arm_layout` tests pass with it (probe round 3), so no hold row, recorded deviation (`heldArmRecordedDeviation`) or baked table changes.
- Relation tests whose margins move: promise C (recorded clash above), the swung-thigh overlap bound (`leg_swing_test` `k_thigh_overlap_bound_mm`, medium measured 4.06 against 4 at the 15 cap with keys), promise J new, B unchanged (no-key ski pose identical).
- `docs/status/animation.md` (flight lean, leg swing, ski crouch sentences) and `docs/PLAYTEST.md`: orchestrator at merge.

## Acceptance criteria

- `src/unbound/animation/steer_lean.hpp` exists with the five functions, two structs and three constants of the sketch; `//src/unbound/animation:steer_lean` builds; `body_motion_drive` depends on it.
- `bodyMotionTarget` follows the sketch: hovering (zero velocity, airborne) with a forward key gives `root_pitch == k_air_steer_lean`, a right key `root_roll == k_air_steer_lean`; at full forward lean speed with the back key `root_pitch == k_air_lean_max - k_air_steer_lean`; no flight state exceeds `k_air_lean_max` in lean length.
- A grounded skier with no key has exactly the old motion but `feet_level == 1` (drop `crouchDrop` exactly); with the right key `root_roll == k_ski_steer_lean`, `root_pitch == 0`, drop above `crouchDrop`, and in `torsoSkeletonPose` the left hip-to-ankle distance equals the unleaned crouch one (1e-6 mm) while the right is shorter; with the back key `root_pitch == -k_ski_steer_lean_back`.
- A ski-locked state is unchanged by any key; an on-foot state is unchanged by any key.
- weapon_clearance_test asserts promise C on the probe grid (light 0, medium and heavy at most 2.5 mm) and promise J as written, on every suit.
- `body_motion_drive.hpp`'s file comment carries the C and J texts above; `bodyMotionTarget`'s `\detail` the replacement sentences.
- `tools/scene_viewer/scenes/steer_lean_a_ski_and_flight.sh` exists and runs after `bazel build //tools/scene_viewer`; `leg_swing_a_directions.sh` and `body_motion_b_ski_and_flight.sh` comments state the swung legs' angle from the body (35 degrees sideways) and from vertical (about 45 when hovering).
- `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `scripts/check_docs_refs.py --check` pass.

## Test contract

New `src/unbound/animation/steer_lean_test.cc` (`cc_test` `steer_lean_test`, deps the new target plus what it includes):
- `steerShareOf`: zero steer, pure vertical steer (`(0, 0, ±1)`), a horizontal steer of squared length exactly at and just above `1e-9` → zero / unit; each of the eight flat key directions → the matching unit share (1e-12); invariance under positive scaling and under `steer.z`; a rotated basis (heading yaw 37 degrees) gives the same share for the correspondingly rotated steer. Precondition violations (non-unit basis) are undefined: do not test.
- `skiSteerLean`: zero share → zero; the four axis shares and four diagonals → the values the `\detail` states (relations to the constants, not literals); length never above `k_ski_steer_lean`, pitch never below `-k_ski_steer_lean_back` over a sweep of 360 unit shares.
- `flightLean`: zero share returns the input bit for bit when its length is at most `cap`; length of the result at most `cap` (1e-12) over velocity leans in `[-cap, cap]^2` times the nine shares; direction kept (cross product of input sum and result 1e-12); a velocity lean of length `cap` with the opposite share → length `cap - k_air_steer_lean`; boundary: sum length one ulp below `cap` unchanged, above it scaled.
- `skiLeans`: the truth table of `ski_locked`, `ski_preparing`, `skiing`, `grounded`, `structure_supported` (32 rows) against the `\brief`.
- `skiLeanDrop`: no lean → exactly `crouch_drop` for every suit; pure roll right and left at 4, 10 and 15 degrees with `feet_level = 1`, zero steps: the outside leg's hip-to-ankle distance equals its crouched one (1e-6 mm), the inside one is strictly shorter, the result is strictly above `crouch_drop`; forward pitch 10: both legs at most their crouched length; continuity: results at lean `a` and `a + 1e-6` within 0.01 mm.

`body_motion_drive_test.cc` (rewrite to the new contract): the tests that pin the old contract, found by probe round 1 and 2: `SkiingCrouchesByTheSuitsDropAndNotSkiingDoesNot` (holds again: no-key drop is exact), `AttachedTheBodyDoesNotLeanAndTheNormalChangesNothing`, `OffFootTheFeetAreNotLevelAndTheLaggedVelocityIsIgnored`, `PreparingInFlightKeepsTheLegsStraight`, `OnTheGroundSkiingOrLockedTheFeetAreNotSeated` (ski stance: `feet_level == 1`), `AirborneNotSkiingASwingSetsBothFeetAndTheFootRoll`, `AnEmptySwingLeavesTheFlightRule`, `OffTheFlightRuleTheSwingHasNoEffect` (the root now includes the key lean: compute the expected root from `flightLean` / `skiSteerLean`). New cases: the acceptance criteria's flight and ski examples; a diagonal full-speed velocity with no key gives lean length `k_air_lean_max`; lock and on-foot unchanged by any key; `resolveBodyMotion` with a ski key held settles to the target and its `feet_level` stays 1 across a key press and release.

`leg_swing_test.cc`: `ThroughTheTorsoPoseEachFootLiesOnTheSwungLegLine` takes the swing in the target's leaned root (`motion.root_pitch`, `motion.root_roll`), not the level one; `SwungLegsOverlapOnlyThighToThighWithinTheSuitsBound` keeps light 4 and heavy 9 mm and raises the medium's bound to 5 mm (measured 4.06 with keys).

`src/unbound/app/leg_swing_smoke_test.cc` `ClimbingTheLegsTrailThePlumeAndTheyAreDownByTouchdown`: the settled reference is `bodyMotionTarget(b, aim, {}, 0.0, std::nullopt, input)` (the key lean is part of the landing pose while forward is held).

`weapon_clearance_test.cc`:
- Promise C: replace `AirborneWithTheLegsSwungNoGunEntersTheBody`'s grid by the probe's (rest and the full lean speed along 16 azimuths, no steer and the eight flat move directions, view yaw 0, pitches -45..45 by 15, every hand-held gun, legs as `bodyMotionTarget` poses them): light clash 0, medium and heavy at most 2.5 mm; log the `[measured]` lines.
- Promise J: new test as the J text states (needs the torso-reach measure: farthest horizontal distance from the axis through `body.position` of each named torso part of `posedBodyPartPoses`, spheres by centre plus radius, capsules by both ends plus the larger radius, boxes and ellipsoids by the eight corners of their box with the taper half extents where larger); the on-foot reference computed in the same test.
- Expected cost: about 60 to 90 s more in a test that already takes about 160 s alone (size large stays).

Smoke scenario: the scene script (below) run by the art critic; `leg_swing_smoke_test` drives `stepWorld` with keys through `resolveBodyMotion` end to end.

Do not test: the constants' values, the exact drop numbers, the probe's measured margins beyond the bounds the promises state.

## Playtest steps

New, `P-ARM-86` (ARM section):
- P-ARM-86 Key lean. `./play --host`, `suit_model = mesh`, third person, each of light, medium, heavy; then a second client (`./play --connect 127.0.0.1`) watching the first.
  - Ski on flat ground and tap A, D, W, S one at a time: the body tilts about 10 degrees toward the key (S: only slightly back) within about a third of a second and returns as fast; feet stay on the board and slide out away from the lean; the inside knee visibly deeper; no pop at key press or release. Wrong: feet sinking into or floating above the board, the body snapping, the head swinging out beside the board.
  - Hover with the jet and tap A or D, then fly fast forward and press S: the body rolls toward A/D at once; flying fast, S takes most of the forward lean away. Wrong: lean only after the suit starts moving; a pop when the key goes down.
  - On the second client: the remote suit shows the same leans at the same moments (up to its interpolation delay). Wrong: no lean, or a lean that flickers with packet loss.
  - Over-corrected: a skier that reads as falling over, or a hovering suit that wobbles on every key tap.

Rewritten (the orchestrator replaces the text): P-ARM-85 step 1 "with A or D the legs stop at about 35 degrees while the flame leans 45 (side limit)" becomes "with A or D the body rolls about 10 degrees toward the key and the legs stand about 35 degrees from the body, about 45 from vertical, along the flame"; step 2 "D only: legs out to the left, about 35 degrees" becomes "D only: the body rolls toward D, the legs out to the left about 35 degrees from the body".

## Sequencing

1. Add `steer_lean.hpp` and its `cc_library` in `src/unbound/animation/BUILD.bazel` (no users yet). Builds; nothing else changes.
2. `body_motion_drive.hpp`: include, `:steer_lean` dep, the flight and ski-stance rules of the sketch in `bodyMotionTarget`, the `\detail` and file-comment texts (C, J). Builds; the tests listed in the test contract fail until the tester rewrites them (expected; probe round 3 found no other failure).
3. `tools/scene_viewer/scenes/steer_lean_a_ski_and_flight.sh` (new) and the comment updates of `leg_swing_a_directions.sh` and `body_motion_b_ski_and_flight.sh`.

Scene script (step 3), shape of `leg_swing_a_directions.sh` (a `shot` helper, `--size 1280x720`, `--distance 3500`, default weapons), each suit:
- `ski_right` `--camera back`, `--do "ski:1600@200,move:r:1100@600"`, `--at 500,1400`. Correct: at 500 ms upright in the crouch; at 1400 ms tilted about 10 degrees to the suit's right (picture right), feet slid to the left on the board, the right knee bent deeper than the left, the body lower than at 500 ms, the gun outside the body.
- `ski_forward` `--camera side`, `--do "ski:1600@200,move:f:1100@600"`, `--at 1400`. Correct: tilted about 10 degrees forward, feet behind the hips on the board.
- `ski_back` `--camera side`, `--do "ski:1600@200,move:b:1100@600"`, `--at 1400`. Correct: a slight backward tilt (about 4 degrees).
- `ski_right_first` `--camera first`, `--do "ski:1600@200,move:r:1100@600"`, `--at 1400`. Correct: level horizon; no helmet or jaw edge in the picture.
- `hover_left` `--camera front`, `--map ubd_drop --spawn air --spawn-xy 60000,0`, `--do "jet:1500@0,move:l:1500@0"`, `--at 300`. Correct: rolled 10 to 15 degrees toward the suit's left (picture right), legs out to its right along the flame.
- `fly_brake` `--camera side`, `--map ubd_drop --spawn air --spawn-xy 60000,0`, `--do "jet:2000@0,move:f:1200@0,move:b:800@1200"`, `--at 1100,1900`. Correct: at 1100 ms leaning well forward; at 1900 ms close to upright while still moving forward.
Default output directory `/tmp/unbound_sv/steer_lean_a_ski_and_flight`; header comment states each shot's Correct/Wrong as above.

Disjoint from plans not touching `src/unbound/animation/body_motion_drive.hpp`, `weapon_clearance_test.cc`, `leg_swing_test.cc` or `body_motion_drive_test.cc`.

## Out of scope / follow-ups

- Rename `LegSwingInput` to a steer input (it feeds the lean and the swing); touches `leg_swing.hpp` and its users.
- Tilt the ski board onto its edge under the ski lean (carving edge); needs the ski dish's terrain fit.
- The no-key diagonal flight clash is reduced by the circle (round 1 measured up to 16 mm at today's per-axis corner); the recorded 2.5 mm remains in ISSUE 26-10-01-11 (orchestrator adds the bullet at merge).
- The file comment's reach margins for B (242 mm stated, -64.80 measured) are stale like C's: fold into ISSUE 26-12-10-02.

## Open questions


## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
