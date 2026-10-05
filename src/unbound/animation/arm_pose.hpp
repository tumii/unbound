#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/flag_grip.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_standing_pose.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The utility arm (PLAN-utility-arm-rig): a phase/progress readout from PlayerState alone
// (armMotion) and the world-space pose that phase implies (armPose), posed from the named
// keyframes of animation/arm_rig.hpp by forward kinematics and per-segment slerp blends -- idle,
// the throw's windup, release and follow-through, the flag reach, pull-in and carry, the held
// deployable -- or, for the arm-slot gun and the grapple launcher, the two-segment weapon arm
// clamping the gun's rail (rail_arm.hpp). Pure, header-only, a function of state (plus a
// caller-supplied aim, time and the world's flags) alone, so both renderers and a joined client
// draw an identical arm.
namespace unbound {

/// \brief Where the arm is in its throw cycle.
enum class ArmPhase : std::uint8_t { k_idle, k_windup, k_throw, k_return };

/// \brief Phase plus progress within it, in [0, 1]; `progress` is 0 for `k_idle`.
struct ArmMotion {
    ArmPhase phase = ArmPhase::k_idle;
    double progress = 0.0;
};

/// \brief The arm's phase from `state` alone: `arm.charge_ns > 0` -> `k_windup` with
///   `clamp(charge / k_arm_spinup_ns, 0, 1)` (charge wins if a cooldown is also positive); else
///   `arm.cooldown_remaining > 0` -> with `reload = armFireCooldownNs(state.arm.item)` (weapon.hpp
///   -- `weapon::describe(an arm throwable).cooldown` for a grenade/protector, the grapple's
///   own 1.5s cycle for `k_grapple`; PLAN-arm-alternatives) and `elapsed = reload -
///   arm.cooldown_remaining`: `k_throw` (`elapsed / k_arm_throw_swing_ns`) while `elapsed <
///   swing`, `k_return` (`(elapsed - swing) / k_arm_throw_return_ns`) while `elapsed < swing +
///   return`, else `k_idle`; else `k_idle`. For `state.arm.item == ArmItem::k_weapon` the arm is
///   never charging/cooling (the arm weapon fires through the ordinary hand-weapon path, never
///   `stepArm`), so this always reads `k_idle`. Pure.
[[nodiscard]] inline ArmMotion armMotion(PlayerState const& state) {
    if (state.arm.charge_ns > 0 * ns) {
        double const progress = std::clamp(static_cast<double>(toNanos(state.arm.charge_ns)) /
                                               static_cast<double>(toNanos(k_arm_spinup_ns)),
                                           0.0, 1.0);
        return {ArmPhase::k_windup, progress};
    }
    if (state.arm.cooldown_remaining > 0 * ns) {
        NanosecondI64 const reload = armFireCooldownNs(state.arm.item);
        NanosecondI64 const elapsed = reload - state.arm.cooldown_remaining;
        if (elapsed < k_arm_throw_swing_ns) {
            double const progress = static_cast<double>(toNanos(elapsed)) /
                                    static_cast<double>(toNanos(k_arm_throw_swing_ns));
            return {ArmPhase::k_throw, progress};
        }
        NanosecondI64 const return_elapsed = elapsed - k_arm_throw_swing_ns;
        if (return_elapsed < k_arm_throw_return_ns) {
            double const progress = static_cast<double>(toNanos(return_elapsed)) /
                                    static_cast<double>(toNanos(k_arm_throw_return_ns));
            return {ArmPhase::k_return, progress};
        }
        return {ArmPhase::k_idle, 0.0};
    }
    return {ArmPhase::k_idle, 0.0};
}

/// \brief The utility arm's drawn chain: `joint[0]` the root .. `joint[segment_count]` the
///   effector (the hand, or the weapon grip); later entries zero.
struct ArmPose {
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 3;
    Length segment_radius{};
};

/// \brief How far past the grab radius (horizontal) the arm starts reaching for a flag (draft "1
///   meter before", extended by another metre in PLAN-reload-and-flag-reach; presentation only,
///   the grab radius is unchanged).
inline constexpr MilliMeterF64 k_flag_reach_lead_mm = 2000.0 * mm;

/// \brief How far the pulled-in flag's pole clears the suit capsule while it swings around the
///   body (`flagPullInGrip`). Engineering.
inline constexpr MilliMeterF64 k_flag_swing_clearance_mm = 100.0 * mm;

/// \brief The width of the lateral band left of the body's mid-plane over which the pull-in's
///   side blends from right to left (`flagPullInGrip`), so the path is continuous in the
///   puller's position and heading. Engineering (fix round 1).
inline constexpr MilliMeterF64 k_flag_swing_side_blend_mm = 200.0 * mm;

/// \brief How long the arm takes to pull a just-grabbed flag into the carry pose. Engineering:
///   shorter than the 500 ms spin-up (`k_arm_spinup_ns`), so a pull-in always ends before a throw
///   can start.
inline constexpr NanosecondI64 k_flag_pull_in_ns = 300'000'000 * ns;

/// \brief The share of the throw's `k_return` phase (`k_arm_throw_return_ns`) the forearm spends
///   swinging from the release down into the follow-through, chosen so the follow-through lasts as
///   long as the swing itself (`k_arm_throw_swing_ns`). Engineering (PLAN-utility-arm-rig fix round
///   1: the release moved to the end of `k_throw`).
inline constexpr double k_arm_follow_through_share = 0.3;

static_assert(toNanos(k_arm_throw_swing_ns) % k_physics_tick_ns == 0,
              "armPose puts the hand on throwOrigin at k_return progress 0; that is the tick the "
              "projectile spawns only while the swing is a whole number of sim ticks");

/// \brief The share of the throw's `k_return` phase by which the arm has swung back from the
///   follow-through to the fling-ready pose over the right shoulder (the rest of the phase takes
///   it to idle). Engineering, as `k_arm_follow_through_share`; passing the fling-ready pose keeps
///   segment 3 out of the head (criterion 5).
inline constexpr double k_arm_return_fling_share = 0.65;

// unbound::detail rather than a nested pose detail: the helper names are shared with the other
// unbound::detail helpers, and a second nested detail namespace would make detail:: ambiguous.
namespace detail {

/// \brief The three-segment utility arm from `root` whose hand reaches for `target` with its
///   first two segments in line: `solveTwoBone(root, target, l1 + l2, l3, hint)` gives `joint[2]`
///   (its joint) and `joint[3]` (its effector); `joint[1]` is the midpoint of `root` and
///   `joint[2]`. `(l1, l2, l3) = lengths`.
/// \pre `lengths[0] == lengths[1]`; `hint` non-zero.
[[nodiscard]] inline std::array<Vec3<Length>, 4> armReachJoints(
    Vec3<Length> const& root, Vec3<Length> const& target, std::array<Length, 3> const& lengths,
    Vec3<double> const& hint) {
    TwoBonePosture const solved =
        solveTwoBone(root, target, lengths[0] + lengths[1], lengths[2], hint);
    return {root, root + (solved.joint - root) * 0.5, solved.joint, solved.effector};
}

/// \brief `point_mm` (untyped mm) as a sim length vector.
[[nodiscard]] inline Vec3<Length> armMmToLength(Vec3<double> const& point_mm) {
    return Vec3<Length>{point_mm.x * mm, point_mm.y * mm, point_mm.z * mm};
}

/// \brief `point` as untyped mm.
[[nodiscard]] inline Vec3<double> armPointMm(Vec3Point<ExactLength> const& point) {
    Vec3<Length> const length = toLength(point);
    return Vec3<double>{length.x.numerical_value_in(mm), length.y.numerical_value_in(mm),
                        length.z.numerical_value_in(mm)};
}

/// \brief The grip on the pole of a flag standing or lying at `base`:
///   `flagGripPoint(flagPoseAt(base))` as a sim length vector.
[[nodiscard]] inline Vec3<Length> standingFlagGrip(Vec3Point<ExactLength> const& base) {
    return armMmToLength(flagGripPoint(flagPoseAt(armPointMm(base))));
}

/// \brief The flag an arm reaches for (`index` into the caller's flags) and its reach weight.
struct FlagReach {
    std::size_t index;
    double weight;
};

/// \brief The flag `state`'s arm reaches for, as documented on `armPose`: over `flags` with
///   `flagHandleable(f, state.team_id)`, `|f.position.z - state.body.position.z| <=
///   k_flag_grab_half_height_mm` and horizontal distance `d` from `state.body.position` below
///   `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the smallest `d` (lower index on ties), with
///   `weight = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm - d) / k_flag_reach_lead_mm, 0,
///   1)`; `nullopt` without a candidate. Pure.
[[nodiscard]] inline std::optional<FlagReach> flagReach(PlayerState const& state,
                                                        std::span<FlagState const> flags) {
    Vec3<Length> const body = toLength(state.body.position);
    double const outer_mm = toMillimetersF64(k_flag_grab_radius_mm + k_flag_reach_lead_mm);
    std::optional<FlagReach> best;
    double best_distance_mm = 0.0;
    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        if (!flagHandleable(flag, state.team_id)) continue;
        Vec3<Length> const offset = toLength(flag.position) - body;
        if (abs(offset.z) > k_flag_grab_half_height_mm) continue;
        double const distance_mm =
            magnitude(Vec3<Length>{offset.x, offset.y, 0.0 * mm}).numerical_value_in(mm);
        if (!(distance_mm < outer_mm)) continue;
        if (best.has_value() && !(distance_mm < best_distance_mm)) continue;
        best_distance_mm = distance_mm;
        best = FlagReach{
            .index = i,
            .weight = std::clamp((outer_mm - distance_mm) / toMillimetersF64(k_flag_reach_lead_mm),
                                 0.0, 1.0)};
    }
    return best;
}

/// \brief The first flag of `flags` that `state` carries (`phase == k_carried`, `holder ==
///   state.agent_id`); `nullptr` when none.
[[nodiscard]] inline FlagState const* carriedFlag(PlayerState const& state,
                                                  std::span<FlagState const> flags) {
    for (FlagState const& flag : flags) {
        if (flag.phase == FlagPhase::k_carried && flag.holder == state.agent_id) return &flag;
    }
    return nullptr;
}

/// \brief The grapple launcher's firing pose, as documented on `armWeaponBoxPose` (`held`): a
///   `k_grapple_launcher_half_extents` box pointing along `roundDirection(grappleMuzzlePoint(state,
///   aim.frame), aim)`, rolled by `aimBasis` with the aim frame's heading, its muzzle end on
///   `grappleMuzzlePoint(state, aim.frame)`. Pure.
/// \pre `aim.frame` unit.
[[nodiscard]] inline WeaponBoxPose grappleLauncherHeldPose(PlayerState const& state,
                                                           WeaponAim const& aim) {
    Vec3<Length> const half_extents = weaponFrameVec(k_grapple_launcher_half_extents);
    Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
    AimBasis const basis =
        aimBasis(roundDirection(muzzle, aim), headingBasis(aim.frame).horizontal);
    Vec3<Length> const center = muzzle - basis.forward * half_extents.z;
    return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
}

/// \brief The two via poses of the grapple launcher between its hang and its firing pose.
struct GrappleLauncherVias {
    WeaponBoxPose behind;
    WeaponBoxPose front;
};

/// \brief The grapple launcher's via poses (PLAN-weapon-readiness art round 1: the straight blend
///   from the hang to the firing pose swept through the backpack, the right shoulder and the
///   head). With `d = held.center - hanging.center`, `U = chest.up`, the height `h = max(dot(d,
///   U), dot(head_joint - hanging.center, U))` and the level axes `F = unit(held.forward - U *
///   dot(held.forward, U))` (`chest.forward` when that is shorter than 1e-9), `R = cross(F, U)`,
///   `F x R`-up `cross(R, F)`: `behind` has the level axes and its centre `hanging.center +
///   chest.right * dot(d, chest.right) + U * h` (out at the firing pose's side, raised to `h`, as
///   far behind the body as the hang); `front` has the level axes and its centre `held.center + U *
///   (h - dot(d, U))` (the firing pose's centre raised to `h`). Both keep `held.half_extents`.
///   So the launcher turns level behind the shoulder, moves forward level above it, and only then
///   tilts to the aim. Pure.
/// \pre `chest.forward`, `chest.right`, `chest.up` unit and orthogonal; `held.forward` unit.
[[nodiscard]] inline GrappleLauncherVias grappleLauncherVias(WeaponBoxPose const& hanging,
                                                             WeaponBoxPose const& held,
                                                             BoneFrame const& chest,
                                                             Vec3<Length> const& head_joint) {
    Vec3<double> const up = chest.up;
    Vec3<Length> const d = held.center - hanging.center;
    Length const rise_to_held = dot(d, up);
    Length const rise = std::max(rise_to_held, dot(head_joint - hanging.center, up));
    Vec3<double> const flat = held.forward - up * dot(held.forward, up);
    Vec3<double> const forward = magnitude(flat) < 1e-9 ? chest.forward : normalized(flat);
    Vec3<double> const right = cross(forward, up);
    Vec3<double> const level_up = cross(right, forward);
    WeaponBoxPose const behind{hanging.center + chest.right * dot(d, chest.right) + up * rise,
                               forward, right, level_up, held.half_extents};
    WeaponBoxPose const front{held.center + up * (rise - rise_to_held), forward, right, level_up,
                              held.half_extents};
    return GrappleLauncherVias{.behind = behind, .front = front};
}

/// \brief `v` turned by `angle` radians about the unit axis `axis` (right-hand rule, Rodrigues).
[[nodiscard]] inline Vec3<double> rotatedAbout(Vec3<double> const& v, Vec3<double> const& axis,
                                               double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

/// \brief `v` carried by the smallest rotation that takes the unit `from` onto the unit `to`
///   (about `unit(cross(from, to))` by the angle between them); `v` unchanged when `|cross(from,
///   to)|` is below 1e-12 (parallel or anti-parallel ends).
[[nodiscard]] inline Vec3<double> transported(Vec3<double> const& from, Vec3<double> const& to,
                                              Vec3<double> const& v) {
    Vec3<double> const axis = cross(from, to);
    double const sine = magnitude(axis);
    if (sine < 1e-12) return v;
    return rotatedAbout(v, axis * (1.0 / sine), std::atan2(sine, dot(from, to)));
}

/// \brief The arm-held gun between `from` and `to` at `t` with its roll turned at a constant rate
///   (PLAN-weapon-arm-rails, developer 2026-10-04: some roll during the draw is fine, the flip is
///   not). `B = blendWeaponPose(from, to, t)` gives the centre and `half_extents`. For `t <= 0`,
///   `t >= 1`, or when the lerped forwards `f = from.forward * (1 - t) + to.forward * t` are
///   shorter than 1e-6 the result is exactly `B`. Otherwise `forward = f / |f|`, which is
///   `B.forward` bit for bit wherever `blendWeaponPose` keeps its lerped basis; where it falls back
///   to `to`'s whole basis because the lerped `right`s are shorter than 1e-6 (opposite `right`s,
///   e.g. a hang and a held pose rolled half a turn apart, at the `t` where they cancel), this
///   blend keeps `f / |f|` and does not copy that jump. With `r0 = transported(from.forward,
///   forward, from.right)` (`from`'s `right` carried along the turn of the axis, no roll of its
///   own), `r1 = transported(from.forward, to.forward, from.right)` and `phi` the right-hand angle
///   about `to.forward` from `r1` to `to.right`, taken in `(-pi/2, 3pi/2]` (the shorter way,
///   except that a roll near half a turn always goes the positive way, so the arm-slot draw and
///   the grapple swing roll the same way at every aim): `right = unit(rotatedAbout(r0, forward,
///   phi * t))`, `up = cross(right, forward)`. So the roll grows linearly from `from`'s to `to`'s,
///   and the result is continuous in `t` on `[0, 1]` whenever `f` does not vanish on it (it meets
///   `B` at both ends). With the branch cut at `-pi/2`, a needed roll near -150 degrees goes the
///   long way (about 210 degrees, positive); since the stow blends from the held pose back to the
///   hang with its own `phi`, a roll the draw takes the short way can come out the long way in the
///   stow (or the other way round). Axes unit and orthogonal, `up == cross(right, forward)`. Pure.
/// \pre `from`'s and `to`'s axes unit and orthogonal.
[[nodiscard]] inline WeaponBoxPose rollingWeaponBlend(WeaponBoxPose const& from,
                                                      WeaponBoxPose const& to, double t) {
    WeaponBoxPose blended = blendWeaponPose(from, to, t);
    if (t <= 0.0 || t >= 1.0) return blended;
    Vec3<double> const forward_lerp = from.forward * (1.0 - t) + to.forward * t;
    double const forward_length = magnitude(forward_lerp);
    if (forward_length < 1e-6) return blended;
    Vec3<double> const forward = forward_lerp * (1.0 / forward_length);
    Vec3<double> const r0 = transported(from.forward, forward, from.right);
    Vec3<double> const r1 = transported(from.forward, to.forward, from.right);
    double phi = std::atan2(dot(cross(r1, to.right), to.forward), dot(r1, to.right));
    if (phi <= -std::numbers::pi_v<double> / 2.0) phi += 2.0 * std::numbers::pi_v<double>;
    Vec3<double> const right = normalized(rotatedAbout(r0, forward, phi * t));
    blended.forward = forward;
    blended.right = right;
    blended.up = cross(right, forward);
    return blended;
}

}  // namespace detail

/// \brief Where the arm holds `flag` while pulling it in after a grab, or `nullopt` when it is not
///   pulling it in. Engaged iff `flag.phase == k_carried`, `flag.holder == state.agent_id`,
///   `state.arm.item == k_flag`, `armMotion(state).phase == k_idle`, `flag.grabbed_at` is set and
///   `now - grabbed_at < k_flag_pull_in_ns` (a `now` before `grabbed_at` counts as the start, so a
///   frame drawn just before the grab tick shows the flag where it stood). With `s =
///   clamp((now - grabbed_at) / k_flag_pull_in_ns, 0, 1)`, `G0 =
///   flagGripPoint(flagPoseAt(grabbed_from))` (the grip of the flag standing or lying where it was
///   grabbed) and `G1` the hand of the `k_flag_carry` keyframe on the body moved by `motion`
///   (`armForward` from the arm root `restPointOn(suit, T, k_chest, arm.root)` on the chest of `T =
///   torsoSkeletonPose(state, aim.frame, motion)`, `armPose`'s `FK(k_flag_carry)[3]` for that
///   motion; with the zero motion exactly the upright carry hand, `armForward` from
///   `detail::bodyPoint(state, h, arm.root)` on the chest of `restSkeletonPose(state, aim.frame)`,
///   which that point equals within 1e-6 mm), the result is the point at arc-length fraction `s` of
///   the polyline `G0 -> W1 -> W2 -> G1` (constant speed along its length): the flag swings around
///   a side of the body instead of through it. So `s = 0` gives `G0` and `s = 1` gives `G1`, where
///   the carry pose of `armPose` takes over. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail With `h = detail::headingBasis(aim.frame)`, `feet = state.body.position`, `P =
///   detail::bodyPoint(state, h, .)`, `R_c = suit::describe(suit).radius + k_flag_pole_radius_mm +
///   k_flag_swing_clearance_mm`, `z_c` the height above the feet of `G1` with the zero motion (the
///   hand of the upright body's carry keyframe, so the waypoints do not move with `motion`), `u =
///   dot(G0 - feet, h.right)` and `v = dot(G0 - feet, h.horizontal)`:
///   - side `σ = clamp(1 + 2 u / k_flag_swing_side_blend_mm, -1, 1)`: `+1` (right) for a flag on
///     the right, straight ahead or straight behind (`u >= 0`), `-1` (left) for `u <=
///     -k_flag_swing_side_blend_mm`, linear in between;
///   - front share `f = clamp(v / R_c, -1, 1)`;
///   - `W1 = P(σ R_c, f R_c, z_c)` (beside the body, as far forward as the flag up to `R_c`; equal
///     to `W2` for a flag at least `R_c` behind the feet), `W2 = P(σ R_c, -R_c, z_c)` (beside the
///     body, behind).
///   Continuity (fix round 1): every waypoint is a continuous function of `feet` and `aim.frame`
///   and the arc-length parametrisation is continuous (a zero-length leg contributes nothing), so
///   the grip moves continuously however the puller moves or turns during the pull-in; the side
///   never jumps. What it cannot do: `PlayerState` and `FlagState` hold no heading or position of
///   the grab, so the side follows the flag's current bearing; a flag that crosses the blend band
///   during the pull-in (running past it, turning) makes the waypoints slide across the front or
///   back of the body continuously instead of switching sides.
///   Clearance: with `|σ| = 1` the leg `W1 -> W2` runs at exactly `R_c` to the side, `100 mm`
///   (`k_flag_swing_clearance_mm`) outside `radius + k_flag_pole_radius_mm` horizontally. The
///   chord `W2 -> G1` clears `radius + k_flag_pole_radius_mm` for a level aim on every suit
///   (criterion 8: the carry grip is behind the back; smallest measured margin 6.3 mm, on the
///   heavy, with the PLAN-human-proportions bodies; on the PLAN-thruster-orbs slim pack measured,
///   not promised on the heavy, restored in step 3: the grip comes 100.0 mm inside it); for a
///   pitched aim
///   `G1` follows the carry keyframe and the chord is not guaranteed to clear. The first leg (from
///   where the flag stood) and any `|σ| < 1` path (the blend band) carry no clearance promise.
///   `motion` (PLAN-body-motion): `G0`, `W1` and `W2` are world-referenced (a path around the
///   capsule) and do not depend on it; only the end `G1` is body-attached, so the pull-in ends on
///   the moved carry hand and hands over to `armPose` without a step. With the zero motion `G1` is
///   the upright carry hand and every statement above holds as written.
[[nodiscard]] inline std::optional<Vec3<Length>> flagPullInGrip(PlayerState const& state,
                                                                WeaponAim const& aim, TickPoint now,
                                                                FlagState const& flag,
                                                                BodyMotion const& motion = {}) {
    if (flag.phase != FlagPhase::k_carried || flag.holder != state.agent_id) return std::nullopt;
    if (state.arm.item != ArmItem::k_flag || !flag.grabbed_at.has_value()) return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_idle) return std::nullopt;
    NanosecondI64 const elapsed = now - *flag.grabbed_at;
    if (!(elapsed < k_flag_pull_in_ns)) return std::nullopt;
    double const share = std::clamp(
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(k_flag_pull_in_ns)),
        0.0, 1.0);
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    FrameOffsetMm const arm_root = suitGeometry(state.suit_type).arm.root;
    auto const carry_hand_from = [&](Vec3<Length> const& root, SkeletonPose const& torso) {
        return armForward(root, torso.bones[toUnderlying(Bone::k_chest)],
                          armKeyframeDirections(ArmKeyframe::k_flag_carry, state.suit_type, 1.0),
                          detail::armSegmentLengths(state.suit_type), 3)[3];
    };
    Vec3<Length> const upright_carry_hand = carry_hand_from(
        detail::bodyPoint(state, heading, arm_root), restSkeletonPose(state, aim.frame));
    Vec3<Length> carry_hand = upright_carry_hand;
    if (motion != BodyMotion{}) {
        SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
        carry_hand =
            carry_hand_from(restPointOn(state.suit_type, torso, Bone::k_chest, arm_root), torso);
    }
    Vec3<Length> const start = detail::standingFlagGrip(flag.grabbed_from);
    Vec3<Length> const feet = toLength(state.body.position);
    Vec3<Length> const from_feet = start - feet;
    double const clear_mm = toMillimetersF64(MilliMeterF64{suit::describe(state.suit_type).radius} +
                                             k_flag_pole_radius_mm + k_flag_swing_clearance_mm);
    double const lateral_mm = dot(from_feet, heading.right).numerical_value_in(mm);
    double const ahead_mm = dot(from_feet, heading.horizontal).numerical_value_in(mm);
    double const side = std::clamp(
        1.0 + (2.0 * lateral_mm / toMillimetersF64(k_flag_swing_side_blend_mm)), -1.0, 1.0);
    double const front = std::clamp(ahead_mm / clear_mm, -1.0, 1.0);
    Vec3<Length> const lift = Vec3<Length>{0.0 * mm, 0.0 * mm, upright_carry_hand.z - feet.z};
    auto const beside = [&](double forward_share) {
        return feet + heading.right * ((side * clear_mm) * mm) +
               heading.horizontal * ((forward_share * clear_mm) * mm) + lift;
    };
    std::array<Vec3<Length>, 4> const path{start, beside(front), beside(-1.0), carry_hand};
    std::size_t const count = path.size();
    std::array<double, 3> legs{};
    double total_mm = 0.0;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        legs[i] = magnitude(path[i + 1] - path[i]).numerical_value_in(mm);
        total_mm += legs[i];
    }
    if (!(total_mm > 0.0)) return start;
    double remaining_mm = share * total_mm;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        if (legs[i] <= 0.0) continue;
        if (remaining_mm <= legs[i] || i + 2 == count) {
            double const t = std::clamp(remaining_mm / legs[i], 0.0, 1.0);
            return path[i] + (path[i + 1] - path[i]) * t;
        }
        remaining_mm -= legs[i];
    }
    return carry_hand;
}

/// \brief How far the grapple launcher is swung from its hang to the ready pose, in [0, 1]:
///   charging (`arm.charge_ns > 0`) -> `clamp(arm.charge_ns / armSpinupNs(k_grapple), 0, 1)`;
///   else a cord attached (`grapple.target != k_none`) -> 1; else a cord still drawn
///   (`grapple.remaining_ns > 0`) -> `clamp(remaining_ns / Grapple::retract, 0, 1)`; else 0.
/// \detail So the launcher is ready from the tick the charge reaches the spin-up (the only ticks
///   a cast can happen on) for as long as the cord holds, swings back over the last
///   `Grapple::retract` of a miss line or ground retract, and is back in the hang the frame after
///   a cord ends without a drawn remainder (a cut; developer W2: the one-frame snap is accepted).
///   Read only for `arm.item == k_grapple`, but defined for every state. Pure.
[[nodiscard]] inline double grappleReadyWeight(PlayerState const& state) {
    if (state.arm.charge_ns > 0 * ns) {
        return std::clamp(static_cast<double>(toNanos(state.arm.charge_ns)) /
                              static_cast<double>(toNanos(armSpinupNs(ArmItem::k_grapple))),
                          0.0, 1.0);
    }
    if (state.grapple.target != GrappleTargetKind::k_none) return 1.0;
    if (state.grapple.remaining_ns > 0 * ns) {
        NanosecondI64 const retract =
            extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
        return std::clamp(static_cast<double>(toNanos(state.grapple.remaining_ns)) /
                              static_cast<double>(toNanos(retract)),
                          0.0, 1.0);
    }
    return 0.0;
}

/// \brief The arm-held weapon box. `k_weapon` (half extents `e =
///   weaponFrameVec(weaponBoxHalfExtents(arm-slot weapon))`, `t = slotSwitchProgress(state,
///   now)` (the arm slot's draw, `k_arm_slot_draw_duration`), `t_out = slotStowProgress(state,
///   now)` (its put-away, the suit's `slot_switch_duration`)): the arm slot current ->
///   `firingWeaponPose(state, aim, k_arm)` when `t == 1`, else `detail::rollingWeaponBlend(hanging,
///   held, t)`; the arm slot the just-left previous slot (`slots.previous == k_arm`, `previous !=
///   current`, `t_out < 1`) -> `detail::rollingWeaponBlend(held, hanging, t_out)`; otherwise
///   `hanging = hangingWeaponPose(state, aim.frame, +1, e, motion)`. The centre and `forward` are
///   those of `blendWeaponPose` on the same arguments (the path of PLAN-weapon-readiness), except
///   where `blendWeaponPose` falls back for opposite `right`s (see `detail::rollingWeaponBlend`);
///   only the roll turns steadily (PLAN-weapon-arm-rails: the plain blend rolled the gun about half
///   a turn within about 6 % of the draw). `k_grapple` (developer W2, PLAN-weapon-readiness): with
///   `w = grappleReadyWeight(state)`, `L = weaponFrameVec(k_grapple_launcher_half_extents)`,
///   `hanging = hangingWeaponPose(state, aim.frame, +1, L, motion)`, `V =
///   detail::grappleLauncherVias(hanging, held, Q, H)` (`Q` the chest bone and `H` the head bone's
///   origin of `torsoSkeletonPose(state, aim.frame, motion)`) and `blend =
///   detail::rollingWeaponBlend` (centres and `forward`s those of `blendWeaponPose` except where it
///   falls back for opposite `right`s, see `detail::rollingWeaponBlend`; the roll turning steadily
///   within each leg, PLAN-weapon-arm-rails): exactly `held` at `w >= 1`, else over three equal
///   legs `blend(hanging, V.behind, 3w)` for `w < 1/3`, `blend(V.behind, V.front, 3w - 1)` for `w <
///   2/3`, `blend(V.front, held, 3w - 2)` after (the launcher turns level behind the shoulder,
///   moves forward above it and tilts to the aim in front; the straight blend swept through the
///   backpack, the right shoulder and the head), and `held` the firing pose: an
///   `L` box, `forward = roundDirection(grappleMuzzlePoint(state, aim.frame), aim)`, `right`/`up`
///   from `detail::aimBasis(forward, detail::headingBasis(aim.frame).horizontal)` (the same
///   heading roll as `firingWeaponPose`, so near vertical the box rolls with the aim frame's
///   heading, not a world axis), its muzzle end (`center + forward * half_extents.z`) exactly on
///   `grappleMuzzlePoint(state, aim.frame)`. At weight 1 (a charge at or past the spin-up, so on
///   every cast tick, and while the cord is attached) the box is exactly `held`; at weight 0
///   (idle, no cord) `hanging` (up to blend rounding). Measured 2026-10-03 (yaw 0, pitches -45, 0,
///   +45, w every 0.05, every suit): no sample of the launcher lies inside the body. Pure.
/// \pre `aim.frame` unit; `state.arm.item` is `k_weapon` (with the arm slot occupied) or
///   `k_grapple`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. The held box, the grapple launcher's held pose and its roll are world-referenced;
///   only the hanging box follows the chest.
[[nodiscard]] inline WeaponBoxPose armWeaponBoxPose(PlayerState const& state, WeaponAim const& aim,
                                                    TickPoint now, BodyMotion const& motion = {}) {
    if (state.arm.item == ArmItem::k_grapple) {
        WeaponBoxPose const held = detail::grappleLauncherHeldPose(state, aim);
        double const ready = grappleReadyWeight(state);
        if (ready >= 1.0) return held;
        WeaponBoxPose const hanging =
            hangingWeaponPose(state, aim.frame, 1.0, held.half_extents, motion);
        SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
        detail::GrappleLauncherVias const via =
            detail::grappleLauncherVias(hanging, held, torso.bones[toUnderlying(Bone::k_chest)],
                                        torso.bones[toUnderlying(Bone::k_head)].origin);
        double const leg = 3.0 * ready;
        if (leg < 1.0) return detail::rollingWeaponBlend(hanging, via.behind, leg);
        if (leg < 2.0) return detail::rollingWeaponBlend(via.behind, via.front, leg - 1.0);
        return detail::rollingWeaponBlend(via.front, held, leg - 2.0);
    }

    weapon::WeaponType const weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    WeaponBoxPose const held = firingWeaponPose(state, aim, InventorySlot::k_arm);
    WeaponBoxPose const hanging = hangingWeaponPose(state, aim.frame, 1.0, half_extents, motion);

    bool const arm_current = state.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm);
    if (arm_current) {
        double const progress = slotSwitchProgress(state, now);
        return progress >= 1.0 ? held : detail::rollingWeaponBlend(hanging, held, progress);
    }
    double const stow_progress = slotStowProgress(state, now);
    bool const arm_previous =
        state.slots.previous == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
        state.slots.previous != state.slots.current && stow_progress < 1.0;
    return arm_previous ? detail::rollingWeaponBlend(held, hanging, stow_progress) : hanging;
}

/// \brief The utility arm of `state` for `aim` at `now`; `flags` is the world's flags (the reach
///   and the pull-in read it; may be empty).
/// \pre `aim.frame` unit; `state.suit_type` valid; for `k_weapon` the arm slot occupied; every
///   field of `motion` finite.
/// \detail With `h = detail::headingBasis(aim.frame)`, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim.frame, motion)` (the heading's axes with the zero motion), the
///   root `R = restPointOn(suit, torsoSkeletonPose(state, aim.frame, motion), k_chest,
///   suitGeometry(suit).arm.root)` (the root `detail::bodyPoint` places at
///   `h`, within 1e-6 mm with the zero motion), `segment_radius =
///   suitGeometry(suit).arm.segment_radius`, lengths `(l1, l2, l3) =
///   suitGeometry(suit).arm.segment_lengths` (200, 200, 400 mm), `world(d) = boneDirection(Q, d)`,
///   `up = Q.up` (world up with the zero motion) and `FK(k) = armForward(R, Q,
///   armKeyframeDirections(k, suit, +1), lengths, 3)`. Every segment is exactly its length
///   (relative 1e-9) in every case.
///
///   `state.arm.item == k_weapon` (arm slot occupied, weapon `w`): with `rail = *weaponRail(w,
///   k_arm)`, `B = armWeaponBoxPose(state, aim, now, motion)`, `rest = railRestSlide(rail, +1)`,
///   `drawn = railDrawnSlide(state, aim.frame, +1, firingWeaponPose(state, aim, k_arm), rail)` and
///   `tau` = `slotSwitchProgress(state, now)` while the arm slot is current, `1 -
///   slotStowProgress(state, now)` while it is the just-left previous slot (`slots.previous ==
///   k_arm`, `previous != current`, `t_out < 1`), else 0: `segment_count 2`, the joints of
///   `railArmPose(state, aim.frame, +1, B, rail, p, motion).chain` with the preferred slide `p =
///   rest + (drawn - rest) * tau` (exactly `rest` at `tau == 0` and exactly `drawn` at `tau ==
///   1`).
///   `k_grapple`: the same with `w = k_grapple`, `held = detail::grappleLauncherHeldPose(state,
///   aim)` in place of the firing pose and `tau = grappleReadyWeight(state)`.
///   So the claws sit at the rail's rear end on the hanging gun, slide linearly toward the rail
///   point nearest the drawn keyframe's effector as the gun is drawn (clamped to what the arm can
///   reach comfortably), and the elbow bends toward `railArmPose`'s body-fixed hint (down the
///   chest, tilted toward the arm's side), which does not roll with the gun. `railDrawnSlide` is
///   a point on the gun and takes no motion; the root follows the chest. `railArmPose` holds the
///   claws exactly on the rail while the anchor is within its comfortable reach, at most 7.4 mm off
///   it (the soft band, `k_rail_arm_soft_reach_band`) while it is within full reach, and short of
///   it beyond. On the PLAN-thruster-orbs slim pack no sampled arm-slot gun or grapple (every suit,
///   pitches -45..+45 in 15-degree steps) settles within the comfortable reach (closest 3.1 mm
///   beyond it): measured, not promised, restored in step 3.
///   Conditions of every statement below (PLAN-weapon-arm-rails probe, 2026-10-04): light, medium
///   and heavy; yaw 0; zero motion; the aim `weaponAim(state, eyePoint(state) + view * 10 m,
///   view)` with `view = aimDirFromYawPitch(0, pitch)` (the target 10 000 mm out on the view ray,
///   not `k_view_aim_distance_mm`); `tau` driven by `slots.switched_at` (arm slot) or
///   `arm.charge_ns` (grapple) and sampled at `k/100`; pitches -45..+45 in 15-degree steps; "every
///   arm-slot gun" is `k_railgun` and every weapon of category side arm or small except
///   `k_ball_launcher` (a development tool outside the contract).
///   Promises:
///   - Rest reach: at pitch 0 and `tau` 0 the effector is on the anchor (`reached`) for every
///     arm-slot gun and the grapple on every suit, except the heavy's impaler S and ex-tip impaler
///     S (the folded-limb rail of the hanging gun lies beyond the arm).
///   - No snap: between consecutive `tau` samples at those pitches, and at `tau` 1 between
///     consecutive whole-degree pitches over -45..+45, each segment's direction turns by at most
///     10 degrees, for every arm-slot gun and the grapple on every suit except the heavy's railgun
///     and the heavy's grapple (named below).
///   Measurements (not promises):
///   - Rest reach holds at every sampled pitch, with the same exception.
///   - Drawn reach (`tau` 1): the railgun on the anchor at every pitch on the light, from 0
///     degrees up on the medium and from -15 up on the heavy; the grapple on the anchor from -15
///     up on the light (within the soft band at -30), from +30 up on the medium and heavy. The
///     smaller arm-slot guns are not reached at level aim on any suit (accepted by the developer
///     2026-10-04 for a later modelling pass): on the light the pistol, shotgun, disc and
///     shuriken launcher S and grenade launcher S at +45 (within the soft band at +30), the
///     chaingun S from +30 (band at +15), the thumper within the band at +45, the impalers S
///     never; on the medium and heavy none at any sampled pitch. Unreached, the claws stay on the
///     line from the root to their anchor, up to about 400 mm short of it (heavy impaler S).
///   - Gun clearance, counted only once the gun has cleared the arm root (a sample counts when
///     the root `R` lies at least `suitGeometry(suit).arm.segment_radius` (35 mm) outside both
///     `B`, for the impalers the spine box `weaponGripHalfExtents(w)` on `B`'s centre and axes, and
///     the rail part `weaponPartPoses(B, w, 0, 0, 0, k_arm)` ends in, as point-to-box distances):
///     no sample of either segment axis (41 per segment) lies strictly inside those boxes for the
///     heavy's thumper only. Every other arm-slot gun and the grapple cut into the gun mid-draw
///     (`tau` 0.19 to 0.56), deepest 59.5 mm (light railgun), 60.6 mm (medium chaingun S) and
///     49.1 mm (heavy railgun); the grapple 38.7, 38.6 and 13.4 mm on light, medium and heavy.
///   - No snap fails for the heavy's railgun (10.9 degrees, pitch -30, `tau` 0.95) and the heavy's
///     grapple (13.1 degrees, pitch -45, `tau` 0.60).
///   - Body clearance: at pitch 0 and `tau` 0 and 1, no segment axis sample lies inside any part
///     of `bodyPartPoses(state, aim.frame)` except `k_backpack` (the arm's mount), for every case
///     except, drawn on the light, the railgun (11.3 mm into the chest), the grapple (2.9 mm into
///     the chest) and the impalers S (5.2 mm into the head).
///
///   Every other item, `segment_count 3`, by `armMotion(state)` phase with progress `p`; `blend(A,
///   B, t) = blendArmJoints(A, B, lengths, 3, t, Q)`; "placing" is `armPlaces(item,
///   state.arm.weapon)`; `reach(G, hint) = detail::armReachJoints(R, G, lengths, hint)` (segments 1
///   and 2 in line; the hand on `G` within 1e-6 mm whenever `|G - R| <= l1 + l2 + l3`, else
///   straight toward it):
///   - `k_idle`, item `k_flag`: for the first flag of `flags` the agent carries (`phase ==
///     k_carried`, `holder == state.agent_id`), while `flagPullInGrip(state, aim, now, flag)` is
///     set: `reach(that grip, up)` (the hand on the travelling flag when it is within reach,
///     straight toward it otherwise; at the end of the pull-in the grip is `FK(k_flag_carry)`'s
///     hand and the reach pose is `FK(k_flag_carry)` within 1e-6 mm with the zero motion);
///     otherwise exactly `FK(k_flag_carry)`.
///   - `k_idle`, `armCanHandleFlag(item)` with reach weight `w > 0` (below): `blend(FK(k_idle),
///     reach(G, up), w)` with `G = flagGripPoint(flagPoseAt(f.position))` of the reached
///     flag `f` (exactly the reach pose at `w == 1`). Every other idle case: exactly `FK(k_idle)`.
///   - `k_windup`: `start` = `FK(k_flag_carry)` for `k_flag`, `FK(k_idle)` otherwise; throwing
///     -> `blend(start, FK(k_fling_ready), p)`; placing -> `via(start, FK(k_hold_in_view), p)`.
///   - `k_throw` (the swing; the sim launches the projectile on the tick it ends, which is the
///     tick `k_return` progress is 0 because `k_arm_throw_swing_ns` is a whole number of sim ticks,
///     static_asserted beside `k_arm_follow_through_share`): placing ->
///     `FK(k_hold_in_view)`; throwing -> `blend(FK(k_fling_ready), release, p)`, so the hand
///     reaches the release point as `p` reaches 1.
///     `release = reach(throwOrigin(state, aim.frame), world(k_release_level d1))`: its hand is
///     on `throwOrigin` within 1e-6 mm (`throwOrigin` is `eye` plus `firingOffset(suit, k_throw)`
///     turned rigidly with the aim, whose pitch turns it about the heading's `right`, which the
///     body frame shares; so with `o = firingOffset(suit, k_throw)` and `r = R - eye` in the body
///     frame, the `right` components differ by `k_arm_release_offset.right` (229 mm) at every aim
///     and by the triangle inequality in the `forward`-`up` plane `|throwOrigin - R| <= sqrt(229^2
///     + (|o_fu| + |r_fu|)^2)` with `o_fu`, `r_fu` the `forward`-`up` parts: about sqrt(229^2 +
///     (346 + 214)^2) = 605 mm on the light, sqrt(229^2 + (277 + 283)^2) = 605 mm on the medium
///     and sqrt(229^2 + (187 + 377)^2) = 609 mm on the heavy (PLAN-human-proportions bodies),
///     under `l1 + l2 + l3` (800 mm) for every aim); at level aim it equals
///     `FK(k_release_level)` within 0.5 mm per joint (the release offset is rounded to whole mm).
///     `follow`: release's first two segments, the third with the same horizontal direction as
///     release's (`h.horizontal` if release's is vertical within 1e-9) and an elevation 30
///     degrees lower (world-referenced: world horizontal and world up, whatever `motion`).
///   - `k_return`: placing -> `via(FK(k_hold_in_view), FK(k_idle), p)`; throwing -> with `a =
///     k_arm_follow_through_share`, `b = k_arm_return_fling_share`: `blend(release, follow, p / a)`
///     for `p < a` (so at `p = 0`, the tick the projectile spawns, the hand is on `throwOrigin`;
///     the round spawns at `throwSpawnPoint` (physics/weapon_pose.hpp), which is `throwOrigin`
///     unless that lies inside the thrower's grown capsule, when it is pushed along the aim, so the
///     hand-off may jump by that push distance; and at `p = a` the pose is exactly `follow`),
///     `blend(follow, FK(k_fling_ready), (p - a) / (b - a))` for `a <= p < b`,
///     `blend(FK(k_fling_ready), FK(k_idle), (p - b) / (1 - b))` from `p = b` on.
///   `via(A, B, t)` passes through the fling-ready pose: `blend(A, FK(k_fling_ready), 2t)` for `t <
///   1/2`, `blend(FK(k_fling_ready), B, 2t - 1)` from `t = 1/2` on -- the arm swings back over the
///   right shoulder between a front pose and the idle, because the direct per-segment slerp sweeps
///   segment 3 through the head (engineering, PLAN-utility-arm-rig criterion 5).
///   Reach weight (the `k_idle` phase of an `armCanHandleFlag` item only): over `flags` with
///   `flagHandleable(f, state.team_id)`, `|f.position.z - state.body.position.z| <=
///   k_flag_grab_half_height_mm` and horizontal distance `d` from `state.body.position` (the point
///   `flagTouches` measures from) below `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the
///   smallest `d` (lower index on ties); `w = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm
///   - d) / k_flag_reach_lead_mm, 0, 1)`; no candidate gives exactly `FK(k_idle)`. Pure,
///   deterministic.
///   Body clearance (PLAN-utility-arm-rig criterion 5, checked 2026-09-29 at every 1 % of every
///   phase): for grenade, protector and flag arms with `flags` empty, at yaws 0/90/180/270 degrees
///   and pitch 0, every point of every segment axis stays outside every `suitBody` part except the
///   backpack (the arm's mount), each grown by `segment_radius`, on every suit. Measured, not
///   promised on the slim pack (PLAN-thruster-orbs, restored in step 3): the root on its top rear
///   edge sits lower and closer to the back, and the segments reach up to 26.1 / 33.6 / 48.0 mm
///   into the yoke, 15.0 / 11.3 / 23.5 mm into the chest, 5.1 / 10.4 / 0 mm into the head and 0 /
///   0 / 3.4 mm into the left shoulder joint (light / medium / heavy).
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. In the idle phase with nothing reached for (no flag carried or reached for, a `k_idle`
///   arm), every joint is `C` of its zero-motion point, `C` the rigid map that takes the rest chest
///   frame onto the posed one; at `k_return` progress 0 of a throw the hand is on `throwOrigin`
///   (unchanged by `motion`) for every `motion` whose root is within reach (`|throwOrigin - R| <=
///   l1 + l2 + l3`). `throwOrigin` and the follow-through direction are world-referenced; the flag
///   pull-in grip is `flagPullInGrip(state, aim, now, flag, motion)` (its path world-referenced,
///   its end on the moved carry hand).
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                     std::span<FlagState const> flags,
                                     BodyMotion const& motion = {}) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    Length const segment_radius = MilliMeterF64{geometry.arm.segment_radius};

    if (state.arm.item == ArmItem::k_weapon || state.arm.item == ArmItem::k_grapple) {
        bool const grapple = state.arm.item == ArmItem::k_grapple;
        weapon::WeaponType const weapon =
            grapple ? weapon::WeaponType::k_grapple
                    : state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
        WeaponPart const rail = *weaponRail(weapon, weapon::WeaponCategoryType::k_arm);
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, now, motion);
        double draw = 0.0;
        if (grapple) {
            draw = grappleReadyWeight(state);
        } else if (state.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm)) {
            draw = slotSwitchProgress(state, now);
        } else {
            double const stow_progress = slotStowProgress(state, now);
            bool const arm_previous =
                state.slots.previous == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
                state.slots.previous != state.slots.current && stow_progress < 1.0;
            if (arm_previous) draw = 1.0 - stow_progress;
        }
        Length preferred = railRestSlide(rail, 1.0);
        if (draw > 0.0) {
            WeaponBoxPose const held = grapple ? detail::grappleLauncherHeldPose(state, aim)
                                               : firingWeaponPose(state, aim, InventorySlot::k_arm);
            Length const drawn = railDrawnSlide(state, aim.frame, 1.0, held, rail);
            preferred = draw >= 1.0 ? drawn : preferred + (drawn - preferred) * draw;
        }
        ChainPosture const chain =
            railArmPose(state, aim.frame, 1.0, box, rail, preferred, motion).chain;
        return ArmPose{.joint = {chain.joint[0], chain.joint[1], chain.joint[2], Vec3<Length>{}},
                       .segment_count = 2,
                       .segment_radius = segment_radius};
    }

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    std::array<Length, 3> const lengths = detail::armSegmentLengths(state.suit_type);
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const root = restPointOn(state.suit_type, torso, Bone::k_chest, geometry.arm.root);
    auto const forward_pose = [&](ArmKeyframe keyframe) {
        return armForward(root, chest, armKeyframeDirections(keyframe, state.suit_type, 1.0),
                          lengths, 3);
    };
    auto const blend = [&](std::array<Vec3<Length>, 4> const& from,
                           std::array<Vec3<Length>, 4> const& to,
                           double t) { return blendArmJoints(from, to, lengths, 3, t, chest); };
    auto const blend_via_fling = [&](std::array<Vec3<Length>, 4> const& from,
                                     std::array<Vec3<Length>, 4> const& to, double t) {
        std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
        return t < 0.5 ? blend(from, fling, 2.0 * t) : blend(fling, to, 2.0 * t - 1.0);
    };
    auto const release_pose = [&] {
        Vec3<double> const hint = boneDirection(
            chest,
            armKeyframeDirections(ArmKeyframe::k_release_level, state.suit_type, 1.0).segment[0]);
        return detail::armReachJoints(root, throwOrigin(state, aim.frame), lengths, hint);
    };
    auto const follow_pose = [&](std::array<Vec3<Length>, 4> const& release) {
        Vec3<double> const hand_direction = normalized(release[3] - release[2]);
        Vec3<double> const level{hand_direction.x, hand_direction.y, 0.0};
        Vec3<double> const horizontal =
            magnitude(level) < 1e-9 ? heading.horizontal : normalized(level);
        double const elevation = std::asin(std::clamp(hand_direction.z, -1.0, 1.0)) -
                                 detail::armRadians(k_arm_follow_through_deg);
        std::array<Vec3<Length>, 4> follow = release;
        follow[3] =
            release[2] +
            (horizontal * std::cos(elevation) + world_up * std::sin(elevation)) * lengths[2];
        return follow;
    };

    ArmMotion const arm_motion = armMotion(state);
    bool const placing = armPlaces(state.arm.item, state.arm.weapon);
    std::array<Vec3<Length>, 4> joints{};
    switch (arm_motion.phase) {
        case ArmPhase::k_idle: {
            if (state.arm.item == ArmItem::k_flag) {
                joints = forward_pose(ArmKeyframe::k_flag_carry);
                FlagState const* const carried = detail::carriedFlag(state, flags);
                if (carried == nullptr) break;
                std::optional<Vec3<Length>> const grip =
                    flagPullInGrip(state, aim, now, *carried, motion);
                if (grip.has_value()) {
                    joints = detail::armReachJoints(root, *grip, lengths, chest.up);
                }
                break;
            }
            joints = forward_pose(ArmKeyframe::k_idle);
            if (!armCanHandleFlag(state.arm.item)) break;
            std::optional<detail::FlagReach> const reach = detail::flagReach(state, flags);
            if (!reach.has_value() || !(reach->weight > 0.0)) break;
            joints = blend(
                joints,
                detail::armReachJoints(root, detail::standingFlagGrip(flags[reach->index].position),
                                       lengths, chest.up),
                reach->weight);
            break;
        }
        case ArmPhase::k_windup: {
            std::array<Vec3<Length>, 4> const start =
                forward_pose(state.arm.item == ArmItem::k_flag ? ArmKeyframe::k_flag_carry
                                                               : ArmKeyframe::k_idle);
            joints = placing ? blend_via_fling(start, forward_pose(ArmKeyframe::k_hold_in_view),
                                               arm_motion.progress)
                             : blend(start, forward_pose(ArmKeyframe::k_fling_ready),
                                     arm_motion.progress);
            break;
        }
        case ArmPhase::k_throw: {
            if (placing) {
                joints = forward_pose(ArmKeyframe::k_hold_in_view);
                break;
            }
            joints = blend(forward_pose(ArmKeyframe::k_fling_ready), release_pose(),
                           arm_motion.progress);
            break;
        }
        case ArmPhase::k_return: {
            if (placing) {
                joints = blend_via_fling(forward_pose(ArmKeyframe::k_hold_in_view),
                                         forward_pose(ArmKeyframe::k_idle), arm_motion.progress);
                break;
            }
            double const p = arm_motion.progress;
            std::array<Vec3<Length>, 4> const release = release_pose();
            std::array<Vec3<Length>, 4> const follow = follow_pose(release);
            std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
            double const follow_end = k_arm_follow_through_share;
            double const fling_end = k_arm_return_fling_share;
            joints = p < follow_end ? blend(release, follow, p / follow_end)
                     : p < fling_end
                         ? blend(follow, fling, (p - follow_end) / (fling_end - follow_end))
                         : blend(fling, forward_pose(ArmKeyframe::k_idle),
                                 (p - fling_end) / (1.0 - fling_end));
            break;
        }
    }
    return ArmPose{.joint = joints, .segment_count = 3, .segment_radius = segment_radius};
}

/// \brief The deployable held into view from the hand while it is charged for placing: engaged iff
///   `armPlaces(state.arm.item, state.arm.weapon)` and `armMotion(state).phase == k_windup`
///   (`nullopt` otherwise). With `(x, y, z) = deployableHalfExtents(armPlacedKind(
///   state.arm.item))` (the deployable's own half extents, `z` vertical), `h =
///   detail::headingBasis(aim.frame)`, `hand = armPose(state, aim, now, {}, motion).joint[3]` and
///   `e` the elevation of `hand - eyePoint(state)` in the heading's vertical plane (`atan2` of its
///   world-z component over its `h.horizontal` component): the box is pitched up by `e`, `forward =
///   h.horizontal * cos e + up_w * sin e`, `up = -h.horizontal * sin e + up_w * cos e` (`up_w`
///   world up), `right = h.right`; `half_extents = (x, z, y)` along (right, up, forward) in the
///   `WeaponBoxPose` convention; `center = hand + forward * y - up * z`. So the hand holds the box
///   by the centre of its top-rear edge and its top face lies in the plane through the eye and the
///   hand's sight line. Once the hand is in front of the eye (late in the windup, and at full
///   windup) the box lies ahead of and below the hand and the first-person eye sees it edge-on
///   along its top, hanging below the hand; early in the windup, while the hand is still behind
///   or above the eye, `e` exceeds 90 degrees and the box extends from the hand away from the eye
///   (backward and up), out of the first-person view. Pure.
/// \detail View frame (PLAN-utility-arm-rig criterion 11, checked 2026-09-29 at level aim and full
///   windup): the hand projects inside the 90 x 16:9 first-person frame, near its top edge (26 to
///   27 degrees above the eye line on the light and medium, about 25 on the heavy, re-derived
///   2026-09-30 for its off-centre utility root; on the PLAN-mannequin-skeleton body the
///   heavy's is measured, not promised (D2): vertical/depth 0.567 against the frame's 0.5625, just
///   above its top edge); at every windup progress the eye is outside the
///   box and no point of the box lies inside the suit's posed body (`posedBodyPartPoses`, at least
///   180 mm clear), for the protector, the marker and the ground mine on every suit (on the heavy
///   measured, not promised on the PLAN-thruster-orbs slim pack, restored in step 3: up to 88.4
///   mm into the posed body). The ground
///   mine then covers at most about a fifth of the frame; the 1 m protector covers most of it
///   (accepted by the plan).
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. The sight line from the eye, `h` and world up are world-referenced, so the result
///   differs from its zero-motion result only through the hand of `armPose` it reads.
/// \pre `aim.frame` unit; every field of `motion` finite.
[[nodiscard]] inline std::optional<WeaponBoxPose> heldPlaceablePose(PlayerState const& state,
                                                                    WeaponAim const& aim,
                                                                    TickPoint now,
                                                                    BodyMotion const& motion = {}) {
    if (!armPlaces(state.arm.item, state.arm.weapon)) return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_windup) return std::nullopt;
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<ExactLength> const extents = deployableHalfExtents(armPlacedKind(state.arm.item));
    Vec3<Length> const half_extents{extents.x, extents.z, extents.y};
    Vec3<Length> const hand = armPose(state, aim, now, {}, motion).joint[3];
    Vec3<Length> const sight = hand - eyePoint(state);
    double const elevation = std::atan2(sight.z.numerical_value_in(mm),
                                        dot(sight, heading.horizontal).numerical_value_in(mm));
    Vec3<double> const forward =
        heading.horizontal * std::cos(elevation) + world_up * std::sin(elevation);
    Vec3<double> const up =
        heading.horizontal * -std::sin(elevation) + world_up * std::cos(elevation);
    return WeaponBoxPose{hand + forward * half_extents.z - up * half_extents.y, forward,
                         heading.right, up, half_extents};
}

/// \brief The deployable a placing arm holds, as a `DeployableState` to draw in
///   `heldPlaceablePose(state, aim, now, motion)` (render's `addDeployableModel`): engaged exactly
///   when `heldPlaceablePose` is. Then `kind = armPlacedKind(state.arm.item)`, `half_extents =
///   deployableHalfExtents(kind)` (the placed solid's, `z` vertical), `team_id = state.team_id`,
///   `hitpoints == hitpoints_max` = the kind's own maximum (mine `k_mine_hitpoints`, protector
///   `weapon::Protector::hitpoints`, marker `weapon::Marker::hitpoints`), `payload =
///   weapon::payload(state.arm.weapon)` for a mine (the default for the turrets), `mine_hovers ==
///   false`, `aim_yaw`/`aim_pitch` the quantized yaw and pitch of the held pose's `forward` (so a
///   turret's barrel points along the held frame), `id` 0; every other field default. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] inline std::optional<DeployableState> heldDeployableState(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {}) {
    std::optional<WeaponBoxPose> const frame = heldPlaceablePose(state, aim, now, motion);
    if (!frame.has_value()) return std::nullopt;
    DeployableState held;
    held.kind = armPlacedKind(state.arm.item);
    held.half_extents = deployableHalfExtents(held.kind);
    held.team_id = state.team_id;
    switch (held.kind) {
        case DeployableKind::k_mine:
            held.hitpoints = k_mine_hitpoints;
            held.payload = weapon::payload(state.arm.weapon);
            break;
        case DeployableKind::k_protector_turret:
            held.hitpoints =
                extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
            break;
        case DeployableKind::k_marker_turret:
            held.hitpoints = extension<weapon::Marker>(weapon::WeaponType::k_marker)->hitpoints;
            break;
        case DeployableKind::k_box:
            break;
    }
    held.hitpoints_max = held.hitpoints;
    held.mine_hovers = false;
    Vec3<double> const forward = frame->forward;
    held.aim_yaw = yawToQuantum(std::atan2(forward.y, forward.x));
    held.aim_pitch = pitchToQuantum(std::atan2(forward.z, std::hypot(forward.x, forward.y)));
    return held;
}

/// \brief Where the round being thrown sits in the hand: `armPose(state, aim, now, {},
///   motion).joint[3]` (the hand) while `state.arm.item == ArmItem::k_grenade`,
///   `!armPlaces(state.arm.item, state.arm.weapon)` (a thrown grenade or hover mine, not a ground
///   mine) and `armMotion(state).phase` is `k_windup` or `k_throw`; `nullopt` otherwise (idle,
///   return, placing, every other item). So the in-hand round ends on the release tick: `k_return`
///   at progress 0, where the hand is on `throwOrigin` within 1e-6 mm and the live round spawns at
///   `throwSpawnPoint` (physics/weapon_pose.hpp): on the hand unless `throwOrigin` lies inside the
///   thrower's grown capsule, when the round appears that push distance further along the aim;
///   while `k_throw` lasts, the hand (and this centre) approaches that release point as its
///   progress approaches 1. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] inline std::optional<Vec3<Length>> heldThrowableCenter(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {}) {
    if (state.arm.item != ArmItem::k_grenade) return std::nullopt;
    if (armPlaces(state.arm.item, state.arm.weapon)) return std::nullopt;
    ArmPhase const phase = armMotion(state).phase;
    if (phase != ArmPhase::k_windup && phase != ArmPhase::k_throw) return std::nullopt;
    return armPose(state, aim, now, {}, motion).joint[3];
}

}  // namespace unbound
