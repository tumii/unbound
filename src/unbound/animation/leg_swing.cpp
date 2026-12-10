/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/leg_swing.hpp"

#include <algorithm>
#include <cmath>

#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/steer.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

Vec3<double> steeredJetDirection(PlayerState const& state, MovementConstraint const& constraint) {
    HeldControls const& held = state.live.look.held;
    SteerAxes const axes = steerAxes(held);
    Vec3<double> const walk =
        steerWalkDirection(constraint, steerViewForward(state.live.look.view_yaw), axes.x, axes.f);
    return Vec3<double>{walk.x, walk.y, held.jet_held ? axes.z : 0.0};
}

std::optional<LegSwing> legSwingOf(LegSwingInput const& input, BoneFrame const& root) {
    Vec3<double> const d = input.steer;
    if (d.x * d.x + d.y * d.y <= 1e-9) return std::nullopt;
    if (d.z < 0.0) return std::nullopt;
    double const length = std::sqrt(dot(d, d));
    if (input.near_surface && d.z / length < k_leg_swing_lift_away_min_z) return std::nullopt;
    Vec3<double> const e = d * (-1.0 / length);
    double const e_r = dot(e, root.right);
    double const e_f = dot(e, root.forward);
    double const e_u = dot(e, root.up);
    double const s = std::hypot(e_r, e_f);
    if (s <= 1e-9) return LegSwing{};
    LegSwing swing{.toward_right = e_r / s,
                   .toward_forward = e_f / s,
                   .angle = std::min(std::atan2(s, -e_u), k_leg_swing_max)};
    double const side_limit = std::sin(k_leg_swing_side_max);
    if (std::abs(swing.toward_right) * std::sin(swing.angle) > side_limit) {
        swing.angle = std::asin(side_limit / std::abs(swing.toward_right));
    }
    return swing;
}

FootStep legSwingStep(suit::SuitType suit, LegSwing const& swing) {
    Skeleton const& skeleton = suitSkeleton(suit);
    FrameOffsetMm const hip = skeleton.joint[toUnderlying(Bone::k_right_thigh)];
    FrameOffsetMm const ankle = skeleton.joint[toUnderlying(Bone::k_right_foot)];
    Vec3<double> const v{static_cast<double>((ankle.right - hip.right).numerical_value_in(mm)),
                         static_cast<double>((ankle.forward - hip.forward).numerical_value_in(mm)),
                         static_cast<double>((ankle.up - hip.up).numerical_value_in(mm))};
    Vec3<double> const axis{swing.toward_forward, -swing.toward_right, 0.0};
    double const c = std::cos(swing.angle);
    double const s = std::sin(swing.angle);
    Vec3<double> const turned = v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c));
    Vec3<double> const step = turned - v;
    return FootStep{.right = step.x * mm,
                    .forward = step.y * mm,
                    .lift = std::max(0.0, step.z) * mm,
                    .pitch = std::atan2(-swing.toward_forward * s, c)};
}

double legSwingFootRoll(LegSwing const& swing) {
    return std::asin(-swing.toward_right * std::sin(swing.angle));
}

}  // namespace unbound
