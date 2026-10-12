#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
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

/// \brief The head's largest pitch down on the chest, whole degrees (about
///   a human chin-to-chest flexion). The largest whole degree at which the jaw clears the yoke on
///   every suit, at every heading and lattice offset (`bodySelfOverlaps`, core layer, 4 mm
///   lattice, headings in 3-degree steps: the light's jaw meets its yoke from 50 degrees on, up to
///   0.05 mm deep).
inline constexpr double k_look_neck_down_limit_deg = 49.0;

/// \brief The look pitch, whole degrees, beyond which the upper body leans back looking up (the
///   knee of the bend). Looking up only: looking down the bend
///   takes over from the neck where the neck reaches its down limit, at `-k_look_neck_down_limit /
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

/// \brief `k_look_bend_knee_deg` in radians.
inline constexpr double k_look_bend_knee = k_look_bend_knee_deg * k_look_degree;

/// \brief `k_look_bend_down_max_deg` in radians.
inline constexpr double k_look_bend_down_max = k_look_bend_down_max_deg * k_look_degree;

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
///   k_look_bend_knee`, `D = k_look_neck_down_limit`, `U = k_look_neck_up_limit`, `B =
///   k_look_bend_down_max`:
///   - `torso_pitch`: `0` for `0 <= θ <= K`; for `θ < 0`, `max(-θ * k_torso_look_down_share,
///     min(B, -θ - D))` (the bend takes `k_torso_look_down_share` of the look while the neck
///     follows, and from the pitch where the neck reaches `D`, `-D / (1 -
///     k_torso_look_down_share)` (currently -58.8 degrees), the whole rest of the look until it
///     reaches `B`, at `-(D + B)` (currently -74 degrees)); for `θ > K`,
///     `-(θ - K) * k_look_lean_back_max / (C - K)`.
///   - `head_pitch = clamp(θ + torso_pitch, -D, U)`.
///   Consequences: both fields are continuous in `view_pitch`; `torso_pitch` is non-increasing in
///   `view_pitch`, `0` exactly on `[0, K]`, `B` on `[-C, -(D + B)]`, `-k_look_lean_back_max` at
///   `+C`, and constant beyond `±C`; `head_pitch` lies in `[-D, U]`; `lookPose(0)` is `LookPose{}`
///   exactly. `head_pitch - torso_pitch` (the head's world pitch) equals `θ` (1e-12) for every `θ`
///   with `-D <= θ + torso_pitch <= U`, which holds on all of `[-(D + B), F]` with `F = (U - K *
///   k_look_lean_back_max / (C - K)) / (1 - k_look_lean_back_max / (C - K))` (currently [-74,
///   65.4] degrees); below that it is `-(D + B)` (the eyes look the rest of the way down), above it
///   `U - torso_pitch`, which is increasing and below `θ`. Pure; independent of the suit.
[[nodiscard]] inline LookPose lookPose(double view_pitch) {
    double const cap = k_aim_frame_max_elevation;
    double const theta = std::clamp(view_pitch, -cap, cap);
    double torso = 0.0;
    if (theta < 0.0) {
        torso = std::max(-theta * k_torso_look_down_share,
                         std::min(k_look_bend_down_max, -theta - k_look_neck_down_limit));
    } else if (theta > k_look_bend_knee) {
        torso = -(theta - k_look_bend_knee) * k_look_lean_back_max / (cap - k_look_bend_knee);
    }
    return LookPose{
        .torso_pitch = torso,
        .head_pitch = std::clamp(theta + torso, -k_look_neck_down_limit, k_look_neck_up_limit)};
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
///   (`r = rest_point`; `rest_point.right` is ignored.) For `LookPose{}` the result is
///   `(rest_point.forward, rest_point.up)` within rounding (`Length` is metres, so the mm values
///   pass through one unit conversion). Distances between two points on the same carrier are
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

/// \brief How many points `lookHeadFrontMm` samples on each head part's sagittal outline.
inline constexpr int k_look_head_outline_samples = 1440;

/// \brief How far forward of the feet, along the body's heading, the head of `suit` bent by `pose`
///   reaches at heights up to `top_up` above the feet (mm), or `-infinity` when no part of it lies
///   that low.
/// \pre `suit` valid; both fields of `pose` finite; `top_up` finite.
/// \detail The head's envelope in the sagittal plane (the plane through the capsule axis along the
///   heading, where both parts reach furthest forward), each part grown by the suit's full
///   `inflation` `i` (the clearance envelope, as `bodyLandmarks`), with `p` the body proportions
///   and `L = bodyLandmarks(p)`:
///   - helmet: the ellipse of semi-axes `(p.helmet_half.forward, p.helmet_half.up)` about
///     `L.head_center` (body.hpp's helmet ellipsoid), offset outward by `i`;
///   - jaw guard: the rectangle of half extents `(p.jaw_half.forward, p.jaw_half.up)` about
///     `(p.jaw_forward, p.chin_up + p.jaw_half.up)`, offset outward by `i` (rounding ignored).
///   Each outline is sampled at `k_look_head_outline_samples` points (the ellipse evenly in its
///   parameter; the rectangle's corner arcs evenly in the angle of the outward normal, and each of
///   its four offset sides at as many points `2 / k_look_head_outline_samples` of the side apart,
///   from one end up to but not including the other, whose end is the corner arc's sample),
///   each carried by
///   `lookPointOffset(suit, pose, k_head, ·)`; the result is the largest `forward` of the samples
///   whose `up <= top_up`. Monotone non-decreasing in `top_up`. Never more than `L.head_center`'s
///   carried `forward` plus `L.head_reach` (the bounding sphere) for the helmet part.
///   Deterministic. Pure.
/// \todo ISSUE 26-10-05-04 Look rig limits, eye margins, tests
[[nodiscard]] inline double lookHeadFrontMm(suit::SuitType suit, LookPose const& pose,
                                            double top_up) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    double const inflation = mm_of(p.inflation);
    double best = -std::numeric_limits<double>::infinity();
    auto const consider = [&](double forward, double up) {
        LookOffset const carried =
            lookPointOffset(suit, pose, LookCarrier::k_head,
                            FrameOffsetMm{.right = 0 * mm,
                                          .forward = static_cast<I32>(std::lround(forward)) * mm,
                                          .up = static_cast<I32>(std::lround(up)) * mm});
        double const lift_f = forward - std::round(forward);
        double const lift_u = up - std::round(up);
        double const down = pose.torso_pitch - pose.head_pitch;
        double const f = carried.forward.numerical_value_in(mm) + (lift_f * std::cos(down)) +
                         (lift_u * std::sin(down));
        double const u = carried.up.numerical_value_in(mm) + (lift_u * std::cos(down)) -
                         (lift_f * std::sin(down));
        if (u <= top_up) best = std::max(best, f);
    };
    double const helmet_f = mm_of(p.helmet_half.forward);
    double const helmet_u = mm_of(p.helmet_half.up);
    double const jaw_f = mm_of(p.jaw_half.forward);
    double const jaw_u = mm_of(p.jaw_half.up);
    double const jaw_centre_f = mm_of(p.jaw_forward);
    double const jaw_centre_u = mm_of(p.chin_up) + jaw_u;
    for (int k = 0; k < k_look_head_outline_samples; ++k) {
        double const t = 2.0 * std::numbers::pi * k / k_look_head_outline_samples;
        double const ct = std::cos(t);
        double const st = std::sin(t);
        double const normal = std::hypot(helmet_u * ct, helmet_f * st);
        consider(
            mm_of(land.head_center.forward) + (helmet_f * ct) +
                (inflation * helmet_u * ct / normal),
            mm_of(land.head_center.up) + (helmet_u * st) + (inflation * helmet_f * st / normal));
        consider(jaw_centre_f + std::copysign(jaw_f, ct) + (inflation * ct),
                 jaw_centre_u + std::copysign(jaw_u, st) + (inflation * st));
        double const along = (2.0 * k / k_look_head_outline_samples) - 1.0;
        for (double const side : {-1.0, 1.0}) {
            consider(jaw_centre_f + (side * (jaw_f + inflation)), jaw_centre_u + (along * jaw_u));
            consider(jaw_centre_f + (along * jaw_f), jaw_centre_u + (side * (jaw_u + inflation)));
        }
    }
    return best;
}

namespace detail {

/// \brief The steep-aim standoff the simulation would use for the hand-held mount `mount` of `suit`
///   (`k_hand` or `k_sidearm`) with the firing offset `offset` in place of the row's: with `p` the
///   suit's body proportions, `e = suitGeometry(suit).eye_height`, `h` the held half height
///   `derivedSteepStandoffs` uses for that mount (`weaponClassTarget(k_side_arm).up` for
///   `k_sidearm`; for `k_hand` `weaponClassTarget(c).up` with `c = k_medium` when
///   `describe(suit).capacity.medium > 0`, else `k_small`) and `T = derivedSteepStandoff(p, e,
///   offset, h)`: `up = T.up`, `down = max(T.down, ceil(max(F_head, F_chest) + clear - lift))` in
///   the symbols of `lookSteepStandoff` with `o = offset`. With the row's own offset
///   (`firingOffset(suit, mount)`) this is `lookSteepStandoff(suit, mount)` exactly, which reads
///   it. Deterministic. Pure.
/// \pre `suit` valid; `mount` is `k_hand` or `k_sidearm`.
[[nodiscard]] inline SteepStandoff lookSteepStandoffAt(suit::SuitType suit, FiringMount mount,
                                                       FrameOffsetMm offset) {
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    SuitGeometry const& geometry = suitGeometry(suit);
    BodyProportions const& proportions = geometry.body_proportions;
    BodyLandmarks const land = bodyLandmarks(proportions);
    LookPose const bent = lookPose(-k_aim_frame_max_elevation);
    double const chest_front = lookPointOffset(suit, bent, LookCarrier::k_chest,
                                               FrameOffsetMm{.right = 0 * mm,
                                                             .forward = land.chest_front,
                                                             .up = proportions.shoulder_up})
                                   .forward.numerical_value_in(mm);
    weapon::WeaponCategoryType const held_class =
        mount == FiringMount::k_sidearm            ? weapon::WeaponCategoryType::k_side_arm
        : suit::describe(suit).capacity.medium > 0 ? weapon::WeaponCategoryType::k_medium
                                                   : weapon::WeaponCategoryType::k_small;
    FrameOffsetMm const held = weaponClassTarget(held_class);
    SteepStandoff const rest =
        derivedSteepStandoff(proportions, geometry.eye_height, offset, held.up);
    MilliMeterI32 const clear = steepAimClear(held.up);
    MilliMeterI32 const lift = offset.up + geometry.eye_height - proportions.shoulder_up;
    double const top = mm_of(proportions.shoulder_up) - mm_of(offset.forward) +
                       (2.0 * mm_of(held.forward)) + mm_of(k_steep_aim_margin);
    double const head_front = lookHeadFrontMm(suit, bent, top);
    double const needed = std::max(head_front, chest_front) +
                          static_cast<double>(clear.numerical_value_in(mm)) -
                          static_cast<double>(lift.numerical_value_in(mm));
    MilliMeterI32 const bent_down = static_cast<I32>(std::ceil(needed)) * mm;
    return SteepStandoff{.up = rest.up, .down = std::max(rest.down, bent_down)};
}

}  // namespace detail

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
///   suitGeometry(suit).eye_height`), `F_head = lookHeadFrontMm(suit, P, top)` with `top =
///   p.shoulder_up - o.forward + 2 * g.forward + k_steep_aim_margin` (`g = weaponClassTarget(c)` of
///   the mount's held class: at a vertical downward aim the firing point is `o.forward` below the
///   shoulder and no held gun of that class reaches more than its class length `2 g.forward` above
///   it, as its muzzle anchor lies within the box; plus the margin), so only the part of the bent
///   helmet and jaw that the gun can meet counts (the head's own shape, not the bounding sphere
///   `L.head_center + L.head_reach`, to win back reach; `-infinity` when the head lies wholly above
///   the gun), `F_chest = lookPointOffset(suit, P, k_chest, (0, L.chest_front,
///   p.shoulder_up)).forward` (mm): `up = T.up`, `down = max(T.down, ceil(max(F_head, F_chest) +
///   clear - lift))` (rounded up to whole mm). So at a vertical downward aim the barrel line stands
///   at least `clear` in front of both the bent head's front and the bent chest's front at shoulder
///   height, and never closer than before. Computed once per (suit, mount) on first use
///   (thread-safe) by `detail::lookSteepStandoffAt` with the row's offset; deterministic. Pure.
[[nodiscard]] inline SteepStandoff lookSteepStandoff(suit::SuitType suit, FiringMount mount) {
    using Table = std::array<std::array<SteepStandoff, toUnderlying(FiringMount::k_count)>,
                             toUnderlying(suit::SuitType::k_count)>;
    static Table const k_table = [] {
        Table built{};
        for (std::size_t suit_index = 0; suit_index < built.size(); ++suit_index) {
            auto const type = static_cast<suit::SuitType>(suit_index);
            for (FiringMount const mount_kind : {FiringMount::k_hand, FiringMount::k_sidearm}) {
                built[suit_index][toUnderlying(mount_kind)] =
                    detail::lookSteepStandoffAt(type, mount_kind, firingOffset(type, mount_kind));
            }
        }
        return built;
    }();
    return k_table[toUnderlying(suit)][toUnderlying(mount)];
}

}  // namespace unbound
