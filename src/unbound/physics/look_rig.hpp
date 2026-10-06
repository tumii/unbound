#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <utility>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The look rig (PLAN-look-pitch): how far the upper body bends at the waist and the head pitches
// for one view pitch, and where a point on the bent chest or the pitched head lies relative to the
// feet. The simulation's eye (`eyePoint`), the first-person camera and the drawn body
// (animation/body_motion_drive.hpp `applyLookPose`) all read this one schedule, so the drawn head
// carries the eye onto the sim's eye point. Pure, header-only.
namespace unbound {

/// \brief One degree in radians.
inline constexpr double k_look_degree = std::numbers::pi / 180.0;

/// \brief The neck's pitch limit either way, whole degrees (O4, developer 2026-10-05).
inline constexpr double k_look_neck_limit_deg = 63.0;

/// \brief The look pitch, whole degrees, beyond which the upper body bends further down (looking
///   down) or leans back (looking up): developer, "below the 60deg (or similar)".
inline constexpr double k_look_bend_knee_deg = 60.0;

/// \brief The torso's forward bend at the steepest downward look, whole degrees: `89 -
///   k_look_neck_limit_deg`, so the head follows the look to the cap (developer P1).
inline constexpr double k_look_bend_down_max_deg = 26.0;

/// \brief The torso's backward lean at the steepest upward look, whole degrees (developer P3).
inline constexpr double k_look_lean_back_max_deg = 13.0;

/// \brief `k_look_neck_limit_deg` in radians: the largest `|head_pitch|` of `lookPose`.
inline constexpr double k_look_neck_limit = k_look_neck_limit_deg * k_look_degree;

/// \brief `k_look_bend_knee_deg` in radians.
inline constexpr double k_look_bend_knee = k_look_bend_knee_deg * k_look_degree;

/// \brief `k_look_bend_down_max_deg` in radians.
inline constexpr double k_look_bend_down_max = k_look_bend_down_max_deg * k_look_degree;

/// \brief `k_look_lean_back_max_deg` in radians.
inline constexpr double k_look_lean_back_max = k_look_lean_back_max_deg * k_look_degree;

/// \brief The torso's forward bend per radian of downward look down to the knee: 15 degrees per
///   90 (orchestrator decision D18, PLAN-body-motion fix round 1: 15 degrees at a -45 degree look
///   read as aiming). A first value, to be judged in play.
inline constexpr double k_torso_look_down_share = 15.0 / 90.0;

/// \brief The share of `BodyMotion::torso_pitch` the abdomen takes when the upper body bends at the
///   waist; the chest adds the rest on top of it (animation/body_motion.hpp `torsoSkeletonPose`,
///   and its sagittal twin `lookPointOffset`; orchestrator decisions D18 and D19, PLAN-body-motion
///   fix round 1). Found by search against the body-motion promises of
///   animation/body_motion_drive.hpp: at 0.5 the heavy suit's chaingun M on its medium carrier
///   entered the chest at a -89 degree look; 0.45 kept every gun out of the body at 1-degree
///   steps. A first value.
inline constexpr double k_waist_abdomen_share = 0.45;

/// \brief The upper body's bend and the head's pitch for one look: `torso_pitch` as
///   `BodyMotion::torso_pitch` (radians, positive bending forward at the waist), `head_pitch` as
///   `BodyMotion::head_pitch` (radians, the head relative to the chest, positive up).
struct LookPose {
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    constexpr bool operator==(LookPose const&) const = default;
};

/// \brief Which bone carries a body point in `lookPointOffset`.
enum class LookCarrier : U8 { k_chest, k_head };

/// \brief A sagittal offset from the feet: `forward` along the body's horizontal heading and `up`
///   along world up (mm).
struct LookOffset {
    Length forward{};
    Length up{};
};

/// \brief The torso bend and head pitch a body standing upright (no root motion) takes to look at
///   elevation `view_pitch` (radians, positive up).
/// \pre `view_pitch` finite.
/// \detail With `θ = clamp(view_pitch, -C, C)` (`C = k_aim_frame_max_elevation`), `K =
///   k_look_bend_knee`, `N = k_look_neck_limit`:
///   - `torso_pitch`: `0` for `0 <= θ <= K`; `-θ * k_torso_look_down_share` for `-K <= θ < 0`;
///     for `θ < -K`, `K * k_torso_look_down_share + (-θ - K) * (k_look_bend_down_max - K *
///     k_torso_look_down_share) / (C - K)`; for `θ > K`, `-(θ - K) * k_look_lean_back_max / (C -
///     K)`.
///   - `head_pitch = clamp(θ + torso_pitch, -N, N)`.
///   Consequences: both fields are continuous in `view_pitch`; `torso_pitch` is non-increasing
///   in `view_pitch`, `0` exactly on `[0, K]`, `k_look_bend_down_max` at `-C` and
///   `-k_look_lean_back_max` at `+C`, and constant beyond `±C`; `lookPose(0)` is `LookPose{}`
///   exactly. `head_pitch - torso_pitch` (the head's world pitch) equals `θ` (1e-12) for every
///   `θ` with `|θ + torso_pitch| <= N`, which holds on all of `[-C, 65°]`; above that `head_pitch`
///   is `N` and the world pitch is `N - torso_pitch`, which is increasing and below `θ`. Pure;
///   independent of the suit.
[[nodiscard]] inline LookPose lookPose(double view_pitch) {
    double const cap = k_aim_frame_max_elevation;
    double const theta = std::clamp(view_pitch, -cap, cap);
    double const knee_bend = k_look_bend_knee * k_torso_look_down_share;
    double torso = 0.0;
    if (theta < -k_look_bend_knee) {
        torso = knee_bend + ((-theta - k_look_bend_knee) * (k_look_bend_down_max - knee_bend) /
                             (cap - k_look_bend_knee));
    } else if (theta < 0.0) {
        torso = -theta * k_torso_look_down_share;
    } else if (theta > k_look_bend_knee) {
        torso = -(theta - k_look_bend_knee) * k_look_lean_back_max / (cap - k_look_bend_knee);
    }
    return LookPose{.torso_pitch = torso,
                    .head_pitch = std::clamp(theta + torso, -k_look_neck_limit, k_look_neck_limit)};
}

namespace detail {

/// \brief A sagittal vector `(forward, up)` in mm as plain doubles.
struct LookVector {
    double forward;
    double up;
};

/// \brief The pitch by `angle` (radians, positive forward) of `(forward, up)`: `(forward cos angle
///   + up sin angle, up cos angle - forward sin angle)`. Pure.
[[nodiscard]] inline LookVector lookPitched(double angle, double forward, double up) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return LookVector{.forward = (forward * c) + (up * s), .up = (up * c) - (forward * s)};
}

}  // namespace detail

/// \brief Where body-frame point `rest_point` lies when carried by `carrier` of `suit`'s skeleton
///   bent by `pose` with the feet at the origin and no root motion: its offset from the feet along
///   the body's forward and world up (mm). The sideways component is unchanged by any pitch and is
///   not returned.
/// \pre `suit` valid; both fields of `pose` finite.
/// \detail The sagittal form of `torsoSkeletonPose` (animation/body_motion.hpp) for `BodyMotion{
///   .torso_pitch = pose.torso_pitch, .head_pitch = pose.head_pitch}` with `root_pitch ==
///   root_roll == 0` and no drop or stride (that function's waist rule, restated here because the
///   simulation cannot call animation; a test ties the two to 1e-6 mm). Write `rot_x(f, u) = (f
///   cos x + u sin x, u cos x - f sin x)` for the pitch by `x` (positive forward) of a vector
///   `(forward, up)`. With `p = pose.torso_pitch`, `j = suitSkeleton(suit).joint` (every trunk
///   joint has forward 0), `a = abdomen.half_forward`, `c = chest.half_forward` of
///   `suitGeometry(suit).body_proportions`:
///   - `p == 0`: the chest origin `C = (0, j[k_chest].up)`.
///   - `p != 0`: `s = sign(p)`, `q = p * k_waist_abdomen_share`; the abdomen origin `A = (0,
///     j[k_abdomen].up) + rot_q(s a, 0) - (s a, 0)`; `J = A + rot_q(0, j[k_chest].up -
///     j[k_abdomen].up)`; `C = J - rot_q(s c, 0) + rot_p(s c, 0)`.
///   - `k_chest`: `C + rot_p(r.forward, r.up - j[k_chest].up)`.
///   - `k_head`: with the head joint `H = C + rot_p(0, j[k_head].up - j[k_chest].up)`, `H +
///     rot_{p - pose.head_pitch}(r.forward, r.up - j[k_head].up)`.
///   (`r = rest_point`; `rest_point.right` is ignored.) For `LookPose{}` the result is exactly
///   `(rest_point.forward, rest_point.up)`. Distances between two points on the same carrier are
///   preserved; `head_pitch` moves no `k_chest` point and turns a `k_head` point about the head
///   joint `H` (`rest_point = j[k_head]` gives `H` itself). Pure.
[[nodiscard]] inline LookOffset lookPointOffset(suit::SuitType suit, LookPose const& pose,
                                                LookCarrier carrier, FrameOffsetMm rest_point) {
    std::array<FrameOffsetMm, k_bone_count> const& joint = suitSkeleton(suit).joint;
    BodyProportions const& proportions = suitGeometry(suit).body_proportions;
    auto const up_of = [&](Bone bone) {
        return static_cast<double>(joint[toUnderlying(bone)].up.numerical_value_in(mm));
    };
    double const chest_up = up_of(Bone::k_chest);
    double const p = pose.torso_pitch;
    detail::LookVector chest{.forward = 0.0, .up = chest_up};
    if (p != 0.0) {
        double const side = p > 0.0 ? 1.0 : -1.0;
        double const q = p * k_waist_abdomen_share;
        double const abdomen_away =
            side * static_cast<double>(proportions.abdomen.half_forward.numerical_value_in(mm));
        double const chest_away =
            side * static_cast<double>(proportions.chest.half_forward.numerical_value_in(mm));
        detail::LookVector const abdomen_edge = detail::lookPitched(q, abdomen_away, 0.0);
        detail::LookVector const abdomen{.forward = abdomen_edge.forward - abdomen_away,
                                         .up = up_of(Bone::k_abdomen) + abdomen_edge.up};
        detail::LookVector const rise =
            detail::lookPitched(q, 0.0, chest_up - up_of(Bone::k_abdomen));
        detail::LookVector const abdomen_top{.forward = abdomen.forward + rise.forward,
                                             .up = abdomen.up + rise.up};
        detail::LookVector const back = detail::lookPitched(q, chest_away, 0.0);
        detail::LookVector const front = detail::lookPitched(p, chest_away, 0.0);
        chest = detail::LookVector{.forward = abdomen_top.forward - back.forward + front.forward,
                                   .up = abdomen_top.up - back.up + front.up};
    }
    double const rest_forward = static_cast<double>(rest_point.forward.numerical_value_in(mm));
    double const rest_up = static_cast<double>(rest_point.up.numerical_value_in(mm));
    detail::LookVector point{};
    if (carrier == LookCarrier::k_chest) {
        detail::LookVector const arm = detail::lookPitched(p, rest_forward, rest_up - chest_up);
        point = detail::LookVector{.forward = chest.forward + arm.forward, .up = chest.up + arm.up};
    } else {
        double const head_up = up_of(Bone::k_head);
        detail::LookVector const neck = detail::lookPitched(p, 0.0, head_up - chest_up);
        detail::LookVector const arm =
            detail::lookPitched(p - pose.head_pitch, rest_forward, rest_up - head_up);
        point = detail::LookVector{.forward = chest.forward + neck.forward + arm.forward,
                                   .up = chest.up + neck.up + arm.up};
    }
    return LookOffset{.forward = milliMetersF64(point.forward), .up = milliMetersF64(point.up)};
}

/// \brief The eye's offset from the feet of `suit` looking at elevation `view_pitch`:
///   `lookPointOffset(suit, lookPose(view_pitch), k_head, (0, 0, eyeHeightMm(suit)))`.
/// \pre `suit` valid; `view_pitch` finite.
/// \detail Exactly `(0, eyeHeightMm(suit))` at `view_pitch == 0`. Continuous in `view_pitch`;
///   constant beyond `±k_aim_frame_max_elevation`. Looking down the eye moves forward and down: at
///   `-k_aim_frame_max_elevation` `forward` is larger and `up` smaller than at 0. For every suit
///   and every `view_pitch`, `|forward|` is below `describe(suit).radius` (the eye stays inside
///   the hit capsule). Pure.
[[nodiscard]] inline LookOffset lookEyeOffset(suit::SuitType suit, double view_pitch) {
    return lookPointOffset(
        suit, lookPose(view_pitch), LookCarrier::k_head,
        FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = suitGeometry(suit).eye_height});
}

/// \brief The steep-aim standoff the simulation uses for `mount` of `suit`: modelling's rest-body
///   `firingSteepStandoff(suit, mount)` with `down` raised, where needed, to clear the body bent
///   for a vertical downward look.
/// \pre `suit` valid; `mount != FiringMount::k_count`.
/// \detail `k_left_shoulder`, `k_right_shoulder`, `k_throw`: `{0, 0}`. `k_hand`, `k_sidearm`: with
///   `T = firingSteepStandoff(suit, mount)`, `L = bodyLandmarks(p)` (`p` the suit's body
///   proportions), `P = lookPose(-k_aim_frame_max_elevation)`, `clear = steepAimClear(h)` (`h` the
///   held half height `derivedSteepStandoffs` uses for that mount:
///   `weaponClassTarget(k_side_arm).up` for `k_sidearm`; for `k_hand` `weaponClassTarget(c).up`
///   with `c = k_medium` when `describe(suit).capacity.medium > 0`, else `k_small`), `lift = o.up +
///   eye_height - p.shoulder_up` (`o = firingOffset(suit, mount)`, `eye_height =
///   suitGeometry(suit).eye_height`), `F_head = lookPointOffset(suit, P, k_head,
///   L.head_center).forward + L.head_reach`, `F_chest = lookPointOffset(suit, P, k_chest, (0,
///   L.chest_front, p.shoulder_up)).forward` (mm): `up = T.up`, `down = max(T.down,
///   ceil(max(F_head, F_chest) + clear - lift))` (rounded up to whole mm). So at a vertical
///   downward aim the barrel line stands at least `clear` in front of both the bent head's reach
///   and the bent chest's front at shoulder height, and never closer than before. Computed once per
///   (suit, mount) on first use (thread-safe); deterministic. Pure.
[[nodiscard]] inline SteepStandoff lookSteepStandoff(suit::SuitType suit, FiringMount mount) {
    using Table = std::array<std::array<SteepStandoff, toUnderlying(FiringMount::k_count)>,
                             toUnderlying(suit::SuitType::k_count)>;
    static Table const k_table = [] {
        Table built{};
        LookPose const bent = lookPose(-k_aim_frame_max_elevation);
        for (std::size_t suit_index = 0; suit_index < built.size(); ++suit_index) {
            auto const type = static_cast<suit::SuitType>(suit_index);
            SuitGeometry const& geometry = suitGeometry(type);
            BodyProportions const& proportions = geometry.body_proportions;
            BodyLandmarks const land = bodyLandmarks(proportions);
            double const head_front =
                lookPointOffset(type, bent, LookCarrier::k_head, land.head_center)
                    .forward.numerical_value_in(mm) +
                static_cast<double>(land.head_reach.numerical_value_in(mm));
            double const chest_front = lookPointOffset(type, bent, LookCarrier::k_chest,
                                                       FrameOffsetMm{.right = 0 * mm,
                                                                     .forward = land.chest_front,
                                                                     .up = proportions.shoulder_up})
                                           .forward.numerical_value_in(mm);
            weapon::WeaponCategoryType const hand_class = suit::describe(type).capacity.medium > 0
                                                              ? weapon::WeaponCategoryType::k_medium
                                                              : weapon::WeaponCategoryType::k_small;
            for (auto const [mount_kind, held_class] :
                 {std::pair{FiringMount::k_hand, hand_class},
                  std::pair{FiringMount::k_sidearm, weapon::WeaponCategoryType::k_side_arm}}) {
                SteepStandoff const rest = firingSteepStandoff(type, mount_kind);
                MilliMeterI32 const clear = steepAimClear(weaponClassTarget(held_class).up);
                MilliMeterI32 const lift = firingOffset(type, mount_kind).up + geometry.eye_height -
                                           proportions.shoulder_up;
                double const needed = std::max(head_front, chest_front) +
                                      static_cast<double>(clear.numerical_value_in(mm)) -
                                      static_cast<double>(lift.numerical_value_in(mm));
                MilliMeterI32 const bent_down = static_cast<I32>(std::ceil(needed)) * mm;
                built[suit_index][toUnderlying(mount_kind)] =
                    SteepStandoff{.up = rest.up, .down = std::max(rest.down, bent_down)};
            }
        }
        return built;
    }();
    return k_table[toUnderlying(suit)][toUnderlying(mount)];
}

}  // namespace unbound
