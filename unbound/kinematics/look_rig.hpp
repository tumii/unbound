/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <utility>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The look rig: how far the upper body bends at the waist and the head pitches
// for one view pitch, and where a point on the bent chest or the pitched head lies relative to the
// feet. The simulation's eye (`eyePoint`), the first-person camera and the drawn body
// (animation/body_motion_drive.hpp `applyLookPose`) all read this one schedule, so the drawn head
// carries the eye onto the sim's eye point. Pure, header-only.
namespace unbound {

/// \brief One degree in radians.
inline constexpr double k_look_degree = std::numbers::pi / 180.0;

/// \brief The head's largest pitch up on the chest, whole degrees.
inline constexpr double k_look_neck_up_limit_deg = 63.0;

/// \brief The head's largest pitch down on the chest, whole degrees: a human's chin-to-chest
///   flexion, of which the neck takes `k_look_neck_share`. With that share head, jaw and neck
///   stay clear of the rest of the body up to this pitch on every suit (`bodySelfOverlaps`, core
///   layer). A body without root motion reaches only `k_aim_frame_max_elevation -
///   k_look_bend_down_max` (`lookPose`); the rest is room for a backward lean (`applyLookPose`).
inline constexpr double k_look_neck_down_limit_deg = 75.0;

/// \brief The head pitch down, whole degrees, from which the torso takes the rest of a downward
///   look (`lookPose`). At most `k_look_neck_down_limit_deg`.
inline constexpr double k_look_bend_start_deg = 49.0;
static_assert(k_look_bend_start_deg <= k_look_neck_down_limit_deg);

/// \brief The look pitch, whole degrees, beyond which the upper body leans back looking up (the
///   knee of the bend). Looking up only: looking down the bend
///   takes over from the neck where the head reaches `k_look_bend_start`, at `-k_look_bend_start /
///   (1 - k_torso_look_down_share)` (currently -58.8 degrees, `lookPose`).
inline constexpr double k_look_bend_knee_deg = 60.0;

/// \brief The torso's largest forward bend, whole degrees: the largest whole degree at which the
///   abdomen clears the hip joints on every suit, at every heading and lattice offset
///   (`bodySelfOverlaps`, core layer, 4 mm lattice, headings in 3-degree steps: the heavy's
///   abdomen meets its hip joints from 26 degrees on, up to 0.15 mm deep, 0.8 mm at 27; the
///   light's from 29, the medium's from 30).
inline constexpr double k_look_bend_down_max_deg = 25.0;

/// \brief The torso's backward lean at the steepest upward look, whole degrees.
inline constexpr double k_look_lean_back_max_deg = 13.0;

/// \brief `k_look_neck_up_limit_deg` in radians: the largest `head_pitch` of `lookPose`.
inline constexpr double k_look_neck_up_limit = k_look_neck_up_limit_deg * k_look_degree;

/// \brief `k_look_neck_down_limit_deg` in radians: the largest `-head_pitch` of `lookPose`.
inline constexpr double k_look_neck_down_limit = k_look_neck_down_limit_deg * k_look_degree;

/// \brief `k_look_bend_start_deg` in radians.
inline constexpr double k_look_bend_start = k_look_bend_start_deg * k_look_degree;

/// \brief The share of the head's downward pitch the neck bone takes (`lookNeckPitch`): the
///   smallest of 0.2, 0.35, 0.5 at which the jaw clears the yoke with margin at
///   `k_look_neck_down_limit_deg`; from 0.65 on the jaw meets the chest instead.
inline constexpr double k_look_neck_share = 0.5;

/// \brief The downward look, whole degrees, from which the hips move back (`lookPose`).
inline constexpr double k_look_hip_back_start_deg = 45.0;

/// \brief `k_look_hip_back_start_deg` in radians.
inline constexpr double k_look_hip_back_start = k_look_hip_back_start_deg * k_look_degree;

/// \brief `LookPose::hip_back` at the steepest downward look (`lookPose`): the eye is then about
///   over the middle of the feet, inside the hit capsule on every suit.
inline constexpr double k_look_hip_back_share = 0.19;

/// \brief The largest `hip_back` `lookHipOffset` accepts.
inline constexpr double k_look_hip_back_limit = 0.3;

/// \brief How far short of straight (mm) the legs stay under `lookHipOffset`.
inline constexpr double k_look_hip_reach_margin_mm = 0.5;

/// \brief `k_look_bend_knee_deg` in radians.
inline constexpr double k_look_bend_knee = k_look_bend_knee_deg * k_look_degree;

/// \brief `k_look_bend_down_max_deg` in radians.
inline constexpr double k_look_bend_down_max = k_look_bend_down_max_deg * k_look_degree;

static_assert(k_look_neck_down_limit >= k_aim_frame_max_elevation - k_look_bend_down_max);

/// \brief `k_look_lean_back_max_deg` in radians.
inline constexpr double k_look_lean_back_max = k_look_lean_back_max_deg * k_look_degree;

/// \brief The torso's forward bend per radian of downward look while the neck follows the look:
///   15 degrees per 90 (15 degrees at a
///   -45 degree look reads as aiming). A first value, to be judged in play.
inline constexpr double k_torso_look_down_share = 15.0 / 90.0;

/// \brief The share of `BodyMotion::torso_pitch` the abdomen takes when the upper body bends at the
///   waist; the chest adds the rest on top of it (animation/body_motion.hpp `torsoSkeletonPose`,
///   and its sagittal twin `lookPointOffset`). Found by search against the body-motion promises of
///   animation/body_motion_drive.hpp: at 0.5 the heavy suit's chaingun M on its medium carrier
///   entered the chest at a -89 degree look; 0.45 kept every gun out of the body at 1-degree
///   steps. A first value.
inline constexpr double k_waist_abdomen_share = 0.45;

/// \brief The upper body's bend, the head's and the neck's pitch and the hips' shift for one look.
///   `torso_pitch` as `BodyMotion::torso_pitch` (radians, positive bending forward at the waist),
///   `head_pitch` as `BodyMotion::head_pitch` (radians, the head's axes relative to the chest,
///   positive up), `neck_pitch` as `BodyMotion::neck_pitch` (radians, the neck bone relative to
///   the chest about the neck joint, positive up), `hip_back` as `BodyMotion::hip_back` (a share
///   of the leg height, `lookHipOffset`). All zero at a level look.
struct LookPose {
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    double neck_pitch = 0.0;
    double hip_back = 0.0;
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

/// \brief The neck's pitch for a head pitch of `head_pitch` (both radians, relative to the chest,
///   positive up): `k_look_neck_share * min(head_pitch, 0)`.
/// \pre `head_pitch` finite.
/// \detail Zero for every `head_pitch >= 0` (the neck bends only looking down); never positive;
///   non-decreasing in `head_pitch`; `|result| <= |head_pitch|`. Pure.
[[nodiscard]] constexpr double lookNeckPitch(double head_pitch) {
    return k_look_neck_share * std::min(head_pitch, 0.0);
}

/// \brief How far everything above the legs of `suit` moves for a hip shift of `hip_back`:
///   `forward` along the body's horizontal forward and `up` along world up (mm), both `<= 0`.
/// \pre `suit` valid; `0 <= hip_back <= k_look_hip_back_limit`. Outside that the result is
///   unspecified.
/// \detail With `j = suitSkeleton(suit).joint`, the right leg's hip `P = j[k_right_thigh]`, knee
///   `K = j[k_right_shin]`, ankle `A = j[k_right_foot]` (they lie in one sagittal plane), `h =
///   P.up - A.up`, `r = |K - P| + |A - K| - k_look_hip_reach_margin_mm` (lengths in the
///   forward/up plane), `b = hip_back * h` and `x = (A.forward - P.forward) + b`:
///   `forward = -b`, `up = -max(0, h - sqrt(r * r - x * x))`. `hip_back == 0` gives exactly
///   `(0, 0)`. Continuous; `forward` is linear in `hip_back`; `up` is non-increasing in
///   `hip_back`. Consequence: with the hips moved by the result and the ankle at rest, the ankle
///   is within `|K - P| + |A - K|` of the hip (the leg reaches the planted foot). Pure.
[[nodiscard]] inline LookOffset lookHipOffset(suit::SuitType suit, double hip_back) {
    if (hip_back == 0.0)
        return LookOffset{.forward = milliMetersF64(0.0), .up = milliMetersF64(0.0)};
    std::array<FrameOffsetMm, k_bone_count> const& joint = suitSkeleton(suit).joint;
    auto const sagittal = [&](Bone bone) {
        FrameOffsetMm const& offset = joint[toUnderlying(bone)];
        return std::pair<double, double>{static_cast<double>(offset.forward.numerical_value_in(mm)),
                                         static_cast<double>(offset.up.numerical_value_in(mm))};
    };
    auto const [hip_forward, hip_up] = sagittal(Bone::k_right_thigh);
    auto const [knee_forward, knee_up] = sagittal(Bone::k_right_shin);
    auto const [ankle_forward, ankle_up] = sagittal(Bone::k_right_foot);
    double const height = hip_up - ankle_up;
    double const reach = std::hypot(knee_forward - hip_forward, knee_up - hip_up) +
                         std::hypot(ankle_forward - knee_forward, ankle_up - knee_up) -
                         k_look_hip_reach_margin_mm;
    double const back = hip_back * height;
    double const along = (ankle_forward - hip_forward) + back;
    double const drop = std::max(0.0, height - std::sqrt((reach * reach) - (along * along)));
    return LookOffset{.forward = milliMetersF64(-back), .up = milliMetersF64(-drop)};
}

/// \brief The torso bend, head pitch, neck pitch and hip shift a body standing upright (no root
///   motion) takes to look at elevation `view_pitch` (radians, positive up).
/// \pre `view_pitch` finite.
/// \detail With `θ = clamp(view_pitch, -C, C)` (`C = k_aim_frame_max_elevation`), `K =
///   k_look_bend_knee`, `S = k_look_bend_start`, `D = k_look_neck_down_limit`, `U =
///   k_look_neck_up_limit`, `B = k_look_bend_down_max`, `H = k_look_hip_back_start`:
///   - `torso_pitch`: `0` for `0 <= θ <= K`; for `θ < 0`, `max(-θ * k_torso_look_down_share,
///     min(B, -θ - S))` (the bend takes `k_torso_look_down_share` of the look while the neck
///     follows, and from the pitch where the head reaches `S`, `-S / (1 -
///     k_torso_look_down_share)` (currently -58.8 degrees), the whole rest of the look until it
///     reaches `B`, at `-(S + B)`); for `θ > K`,
///     `-(θ - K) * k_look_lean_back_max / (C - K)`.
///   - `head_pitch = clamp(θ + torso_pitch, -D, U)`.
///   - `neck_pitch = lookNeckPitch(head_pitch)`.
///   - `hip_back = k_look_hip_back_share * min(1, t * t * (3 - 2 * t))` with `t = clamp((-θ - H) /
///     (C - H), 0, 1)`.
///   Consequences: every field is continuous in `view_pitch` and constant beyond `±C`;
///   `torso_pitch` is non-increasing in `view_pitch`, `0` exactly on `[0, K]`, `B` on `[-C, -(S +
///   B)]`, `-k_look_lean_back_max` at `+C`; `head_pitch` lies in `[-D, U]`; `neck_pitch` is `0`
///   for `view_pitch >= 0`; `hip_back` is `0` for `view_pitch >= -H`, non-increasing in
///   `view_pitch`, within `[0, k_look_hip_back_share]` and `k_look_hip_back_share` at `-C`;
///   `lookPose(0)` is `LookPose{}` exactly. `head_pitch - torso_pitch` (the head's world pitch)
///   equals `θ` (1e-12) for every `θ` with `-D <= θ + torso_pitch <= U`.
///   Looking down the neck limit is never reached (`D >= C - B`, asserted), so for every
///   `view_pitch <= 0` the head's world pitch `head_pitch - torso_pitch` is `θ` (1e-12): the head
///   follows the look all the way down. Looking up it is `θ` on `[0, F]` with `F = (U - K *
///   k_look_lean_back_max / (C - K)) / (1 - k_look_lean_back_max / (C - K))`; above `F` it is
///   `U - torso_pitch`, which is increasing and below `θ`. Pure; independent of the suit.
[[nodiscard]] inline LookPose lookPose(double view_pitch) {
    double const cap = k_aim_frame_max_elevation;
    double const theta = std::clamp(view_pitch, -cap, cap);
    double torso = 0.0;
    if (theta < 0.0) {
        torso = std::max(-theta * k_torso_look_down_share,
                         std::min(k_look_bend_down_max, -theta - k_look_bend_start));
    } else if (theta > k_look_bend_knee) {
        torso = -(theta - k_look_bend_knee) * k_look_lean_back_max / (cap - k_look_bend_knee);
    }
    double const head = std::clamp(theta + torso, -k_look_neck_down_limit, k_look_neck_up_limit);
    double const t =
        std::clamp((-theta - k_look_hip_back_start) / (cap - k_look_hip_back_start), 0.0, 1.0);
    return LookPose{.torso_pitch = torso,
                    .head_pitch = head,
                    .neck_pitch = lookNeckPitch(head),
                    .hip_back = k_look_hip_back_share * std::min(1.0, t * t * (3.0 - (2.0 * t)))};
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
/// \pre `suit` valid; every field of `pose` finite; `0 <= pose.hip_back <=
///   k_look_hip_back_limit`.
/// \detail The sagittal form of `torsoSkeletonPose` (animation/body_motion.hpp) for `BodyMotion{
///   .torso_pitch = pose.torso_pitch, .head_pitch = pose.head_pitch, .neck_pitch =
///   pose.neck_pitch, .hip_back = pose.hip_back}` with `root_pitch ==
///   root_roll == 0` and no drop or stride (that function's waist rule, restated here because the
///   simulation cannot call animation; a test ties the two to 1e-6 mm). Write `rot_x(f, u) = (f
///   cos x + u sin x, u cos x - f sin x)` for the pitch by `x` (positive forward) of a vector
///   `(forward, up)`. With `p = pose.torso_pitch`, `j = suitSkeleton(suit).joint` (every trunk
///   joint has forward 0), `a = abdomen.half_forward`, `c = chest.half_forward`
///   of `suitGeometry(suit).body_proportions`:
///   - `p == 0`: the chest origin `C = (0, j[k_chest].up)`.
///   - `p != 0`: `s = sign(p)`, `q = p * k_waist_abdomen_share`; the abdomen origin `A = (0,
///     j[k_abdomen].up) + rot_q(s a, 0) - (s a, 0)`; `J = A + rot_q(0, j[k_chest].up -
///     j[k_abdomen].up)`; `C = J - rot_q(s c, 0) + rot_p(s c, 0)`.
///   - `k_chest`: `C + rot_p(r.forward, r.up - j[k_chest].up)`.
///   - `k_head`: with `n = pose.neck_pitch`, the neck joint `N = C + rot_p(0, j[k_neck].up -
///     j[k_chest].up)`, the head joint `H = N + rot_{p - n}(0, j[k_head].up - j[k_neck].up)`, the
///     point is `H + rot_{p - pose.head_pitch}(r.forward, r.up - j[k_head].up)`. With `n == 0`
///     the head joint is computed as `H = C + rot_p(0, j[k_head].up - j[k_chest].up)`.
///   - Either carrier: the point is then moved by `lookHipOffset(suit, pose.hip_back)`.
///   (`r = rest_point`; `rest_point.right` is ignored.) With `neck_pitch == 0` and `hip_back ==
///   0` the result is what it is for a `LookPose` of the same `torso_pitch` and `head_pitch`,
///   bit for bit (the neck and hip terms are skipped, not added as zeros). For `LookPose{}` the
///   result is `(rest_point.forward, rest_point.up)` within rounding (`Length` is metres, so the
///   mm values pass through one unit conversion). Distances between two points on the same
///   carrier are preserved; `head_pitch` moves no `k_chest` point and turns a `k_head` point
///   about the head joint `H` (`rest_point = j[k_head]` gives `H` itself); `neck_pitch` moves no
///   `k_chest` point, and a `k_head` point at the head joint moves on a circle about `N`; a
///   negative `neck_pitch` moves it forward and down. `hip_back` moves every point of either
///   carrier by the same vector. Pure.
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
        detail::LookVector neck{};
        if (pose.neck_pitch != 0.0) {
            double const neck_up = up_of(Bone::k_neck);
            detail::LookVector const base = detail::lookPitched(p, 0.0, neck_up - chest_up);
            detail::LookVector const bone =
                detail::lookPitched(p - pose.neck_pitch, 0.0, head_up - neck_up);
            neck =
                detail::LookVector{.forward = base.forward + bone.forward, .up = base.up + bone.up};
        } else {
            neck = detail::lookPitched(p, 0.0, head_up - chest_up);
        }
        detail::LookVector const arm =
            detail::lookPitched(p - pose.head_pitch, rest_forward, rest_up - head_up);
        point = detail::LookVector{.forward = chest.forward + neck.forward + arm.forward,
                                   .up = chest.up + neck.up + arm.up};
    }
    if (pose.hip_back != 0.0) {
        LookOffset const hip = lookHipOffset(suit, pose.hip_back);
        point.forward += static_cast<double>(hip.forward.numerical_value_in(mm));
        point.up += static_cast<double>(hip.up.numerical_value_in(mm));
    }
    return LookOffset{.forward = milliMetersF64(point.forward), .up = milliMetersF64(point.up)};
}

/// \brief The eye's offset from the feet of `suit` looking at elevation `view_pitch`:
///   `lookPointOffset(suit, lookPose(view_pitch), k_head, e)` with `e =
///   eyeRestPoint(suitGeometry(suit).body_proportions)` (modelling/suit/body.hpp: the eye in the
///   helmet just behind the optics row, not on the capsule axis).
/// \pre `suit` valid; `view_pitch` finite.
/// \detail `(e.forward, e.up)` at `view_pitch == 0` within rounding (`Length` is metres)
///   (`e.up == eyeHeightMm(suit)`, `e.forward > 0`). Continuous in `view_pitch`;
///   constant beyond `±k_aim_frame_max_elevation`. Looking down the eye moves forward and down: at
///   `-k_aim_frame_max_elevation` `forward` is larger and `up` smaller than at 0. For every suit
///   and every `view_pitch`, `|forward|` is below `describe(suit).radius` (the eye stays inside
///   the hit capsule). Pure.
[[nodiscard]] inline LookOffset lookEyeOffset(suit::SuitType suit, double view_pitch) {
    return lookPointOffset(suit, lookPose(view_pitch), LookCarrier::k_head,
                           eyeRestPoint(suitGeometry(suit).body_proportions));
}

}  // namespace unbound
