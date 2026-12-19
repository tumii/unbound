/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_bust.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/female_bust.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace {

/// \brief The depth (mm) of the sphere at world point `w` of radius `r` inside the breasts `form`,
///   with `w` mapped into the body frame by the chest bone `chest` and its rest joint `joint`.
double bustPointDepthMm(EggForm const& form, BoneFrame const& chest, FrameOffsetMm const& joint,
                        Vec3<Length> const& w, double r) {
    Vec3<Length> const d = w - chest.origin;
    double const right = dot(d, chest.right).numerical_value_in(mm) +
                         static_cast<double>(joint.right.numerical_value_in(mm));
    double const forward = dot(d, chest.forward).numerical_value_in(mm) +
                           static_cast<double>(joint.forward.numerical_value_in(mm));
    double const up = dot(d, chest.up).numerical_value_in(mm) +
                      static_cast<double>(joint.up.numerical_value_in(mm));
    return r - eggFormOutsideMm(form, right, forward, up);
}

/// \brief The largest depth of a tapered segment from `a` (radius `ra`) to `b` (radius `rb`)
///   inside the breasts `form`, at `ceil(|b - a| / 5 mm - 1e-6) + 1` evenly spaced points, mapped
///   by `chest` and `joint` as `bustPointDepthMm`.
double segmentBustDepthMm(EggForm const& form, BoneFrame const& chest, FrameOffsetMm const& joint,
                          Vec3<Length> const& a, Vec3<Length> const& b, double ra, double rb) {
    double const length = magnitude(b - a).numerical_value_in(mm);
    int const steps = std::max(0, static_cast<int>(std::ceil((length / 5.0) - 1e-6)));
    double worst = -std::numeric_limits<double>::infinity();
    for (int i = 0; i <= steps; ++i) {
        double const t = steps == 0 ? 0.0 : static_cast<double>(i) / steps;
        worst = std::max(
            worst, bustPointDepthMm(form, chest, joint, a + (b - a) * t, ra + ((rb - ra) * t)));
    }
    return worst;
}

/// \brief `v` in mm as plain doubles.
Vec3<double> inMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

}  // namespace

double heldArmBustDepthMm(suit::SuitType suit, HumanArmPose const& arm, SkeletonPose const& pose) {
    BodyProportions const& p = genderProportions(suit, Gender::k_female);
    BoneFrame const& chest = pose.bones[toUnderlying(Bone::k_chest)];
    FrameOffsetMm const& joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_chest)];
    EggForm const form = bustForm(suit);
    auto const r = [](MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); };
    double worst = segmentBustDepthMm(form, chest, joint, arm.shoulder, arm.elbow,
                                      r(p.upper_arm_radius.start), r(p.upper_arm_radius.end));
    worst =
        std::max(worst, bustPointDepthMm(form, chest, joint, arm.elbow, r(p.elbow_joint_radius)));
    return std::max(worst, segmentBustDepthMm(form, chest, joint, arm.elbow, arm.wrist,
                                              r(p.forearm_radius.start), r(p.forearm_radius.end)));
}

HumanArmPose swivelledElbow(HumanArmPose arm, double deg) {
    if (deg == 0.0) return arm;
    Vec3<double> const e = inMm(arm.elbow - arm.shoulder);
    Vec3<double> const a = normalized(inMm(arm.wrist - arm.shoulder));
    Vec3<double> const c = a * dot(e, a);
    Vec3<double> const v = e - c;
    double const r = magnitude(v);
    if (r < 1e-9) return arm;
    Vec3<double> const u = v / r;
    double const t = deg * std::numbers::pi / 180.0;
    Vec3<double> const turned = c + ((u * std::cos(t)) + (cross(a, u) * std::sin(t))) * r;
    arm.elbow = arm.shoulder + turned * Length{1.0 * mm};
    return arm;
}

double bustClearSwivelDeg(suit::SuitType suit, HumanArmPose const& arm, SkeletonPose const& pose) {
    auto const clear = [&](double deg) {
        return heldArmBustDepthMm(suit, swivelledElbow(arm, deg), pose) <= k_held_bust_overlap_mm;
    };
    if (clear(0.0)) return 0.0;
    if (!clear(k_bust_swivel_max_deg)) return k_bust_swivel_max_deg;
    double clear_end = k_bust_swivel_max_deg;
    double deep_end = 0.0;
    for (int i = 0; i < 24; ++i) {
        double const mid = 0.5 * (clear_end + deep_end);
        if (clear(mid)) {
            clear_end = mid;
        } else {
            deep_end = mid;
        }
    }
    return clear_end;
}

}  // namespace unbound
