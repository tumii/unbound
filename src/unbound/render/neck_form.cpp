/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/neck_form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `offset` as `(right, forward, up)` millimetres.
Point pointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

/// \brief `a - b`.
Point minus(Point const& a, Point const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }

/// \brief `a` scaled by `s`.
Point scaled(Point const& a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }

/// \brief The dot product of `a` and `b`.
double dot(Point const& a, Point const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }

/// \brief The sign of `x`: 1, -1, or 0 at zero.
double signOf(double x) {
    return static_cast<double>(static_cast<int>(x > 0.0) - static_cast<int>(x < 0.0));
}

/// \brief The exact distance (mm, negative inside) from `p` to the round cone `cone`: the convex
///   hull of the ball of `radius_a` at `a` and the ball of `radius_b` at `b`.
/// \pre `a != b`.
double roundConeOutsideMm(NeckFillet const& cone, Point const& p) {
    Point const ba = minus(cone.b, cone.a);
    double const l2 = dot(ba, ba);
    double const rr = cone.radius_a - cone.radius_b;
    double const a2 = l2 - (rr * rr);
    double const il2 = 1.0 / l2;
    Point const pa = minus(p, cone.a);
    double const y = dot(pa, ba);
    double const z = y - l2;
    Point const q = minus(scaled(pa, l2), scaled(ba, y));
    double const x2 = dot(q, q);
    double const y2 = y * y * l2;
    double const z2 = z * z * l2;
    double const k = signOf(rr) * rr * rr * x2;
    if (signOf(z) * a2 * z2 > k) return (std::sqrt(x2 + z2) * il2) - cone.radius_b;
    if (signOf(y) * a2 * y2 < k) return (std::sqrt(x2 + y2) * il2) - cone.radius_a;
    return ((std::sqrt(x2 * a2 * il2) + (y * rr)) * il2) - cone.radius_a;
}

/// \brief `smax(f, g, k) = max(f, g) + max(k - |f - g|, 0)² / (4 k)`.
double smoothMax(double f, double g, double k) {
    double const h = std::max(k - std::fabs(f - g), 0.0);
    return std::max(f, g) + (h * h / (4.0 * k));
}

/// \brief One head pitch with the neck pitch that goes with it, as their sines and cosines.
struct HeadPitch {
    double head_sin;
    double head_cos;
    double neck_sin;
    double neck_cos;
};

/// \brief `head_pitch` (radians) and `lookNeckPitch(head_pitch)` as sines and cosines.
HeadPitch headPitchOf(double head_pitch) {
    double const neck_pitch = lookNeckPitch(head_pitch);
    return HeadPitch{.head_sin = std::sin(head_pitch),
                     .head_cos = std::cos(head_pitch),
                     .neck_sin = std::sin(neck_pitch),
                     .neck_cos = std::cos(neck_pitch)};
}

/// \brief The rest joints of the neck and the head bone of a suit, body frame, mm.
struct NeckJoints {
    Point neck;
    Point head;
};

/// \brief The rest joints of `suit`'s neck and head bone.
NeckJoints neckJointsOf(suit::SuitType suit) {
    auto const& joint = suitSkeleton(suit).joint;
    return NeckJoints{.neck = pointOf(joint[toUnderlying(Bone::k_neck)]),
                      .head = pointOf(joint[toUnderlying(Bone::k_head)])};
}

/// \brief `neckHeadRestPoint` of body point `p` for the joints `joints` and the pitch `pitch`.
Point headRestPoint(NeckJoints const& joints, Point const& p, HeadPitch const& pitch) {
    double const length = joints.head[2] - joints.neck[2];
    Point const posed_head{joints.neck[0], joints.neck[1] - (pitch.neck_sin * length),
                           joints.neck[2] + (pitch.neck_cos * length)};
    Point const d = minus(p, posed_head);
    return {joints.head[0] + d[0],
            joints.head[1] + ((d[1] * pitch.head_cos) + (d[2] * pitch.head_sin)),
            joints.head[2] + ((d[2] * pitch.head_cos) - (d[1] * pitch.head_sin))};
}

/// \brief The head pitches of `helmetSweepOutsideMm`, in its documented order.
std::vector<HeadPitch> const& sweepPitches() {
    static std::vector<HeadPitch> const k_pitches = [] {
        std::vector<HeadPitch> list;
        for (int i = 0;; ++i) {
            double const degrees = k_look_neck_up_limit_deg - (i * k_neck_sweep_step_deg);
            if (degrees < -k_look_neck_down_limit_deg) break;
            list.push_back(headPitchOf(degrees * k_look_degree));
        }
        list.push_back(headPitchOf(-k_look_neck_down_limit_deg * k_look_degree));
        return list;
    }();
    return k_pitches;
}

}  // namespace

NeckFillet neckFillet(suit::SuitType suit) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    double const r = mmOf(p.neck_radius);
    double const yoke_top = mmOf(p.yoke_bottom_up) + (2.0 * mmOf(p.yoke_half.up));
    return NeckFillet{.a = {k_neck_fillet_out_share * r, -k_neck_fillet_back_share * r,
                            yoke_top - (k_neck_fillet_sink_share * r)},
                      .b = {k_neck_fillet_reach_share * mmOf(p.shoulder_half_width),
                            mmOf(p.yoke_forward), mmOf(p.shoulder_up)},
                      .radius_a = k_neck_fillet_radius_share * r,
                      .radius_b = k_neck_fillet_end_radius_share * r};
}

std::array<double, 3> neckHeadRestPoint(suit::SuitType suit, double right, double forward,
                                        double up, double head_pitch) {
    return headRestPoint(neckJointsOf(suit), {right, forward, up}, headPitchOf(head_pitch));
}

double helmetSweepOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    NeckJoints const joints = neckJointsOf(suit);
    double least = std::numeric_limits<double>::infinity();
    for (HeadPitch const& pitch : sweepPitches()) {
        Point const rest = headRestPoint(joints, {right, forward, up}, pitch);
        least = std::min(least, helmetShellOutsideMm(suit, rest[0], rest[1], rest[2]));
    }
    return least;
}

double neckFormOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    double const cone = roundConeOutsideMm(neckFillet(suit), {std::fabs(right), forward, up});
    if (cone >= 2.0 * k_neck_fillet_blend_mm) return cone;
    return smoothMax(cone, k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, right, forward, up),
                     k_neck_fillet_cut_round_mm);
}

NeckFormBounds neckFormBounds(suit::SuitType suit) {
    NeckFillet const fillet = neckFillet(suit);
    NeckFormBounds bounds{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] =
            std::min(fillet.a[axis] - fillet.radius_a, fillet.b[axis] - fillet.radius_b);
        bounds.high[axis] =
            std::max(fillet.a[axis] + fillet.radius_a, fillet.b[axis] + fillet.radius_b);
    }
    bounds.low[0] = -bounds.high[0];
    return bounds;
}

}  // namespace unbound::render3d
