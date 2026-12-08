/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/seat_form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief The right hip ball of `suit` as `seatJoinOutsideMm` documents it: its centre `(right,
///   forward, up)` and radius, mm.
struct HipBall {
    std::array<double, 3> center;
    double radius;
};

/// \brief The right hip ball `seatJoinOutsideMm` documents.
HipBall hipBall(suit::SuitType suit) {
    std::span<BodyPart const> const core = suitCoreBody(suit);
    auto const right_part = [&](BodyPartKind kind) -> BodyPart const& {
        return *std::ranges::find_if(core, [&](BodyPart const& part) {
            return part.kind == kind && part.side == BodySide::k_right;
        });
    };
    BodyPart const& hip = right_part(BodyPartKind::k_hip_joint);
    return HipBall{
        .center = {mmOf(hip.a.right), mmOf(hip.a.forward), mmOf(hip.a.up)},
        .radius = std::min(mmOf(hip.radius), mmOf(right_part(BodyPartKind::k_thigh).radius))};
}

}  // namespace

SeatForm seatForm(suit::SuitType suit) {
    BodyPart const& hip = *std::ranges::find_if(suitCoreBody(suit), [](BodyPart const& part) {
        return part.kind == BodyPartKind::k_hip_joint && part.side == BodySide::k_right;
    });
    SuitGeometry const& geometry = suitGeometry(suit);
    double const t = mmOf(geometry.body_proportions.thigh_radius.start);
    double const fold = mmOf(hip.a.up) - (k_seat_fold_share * t);
    double const top = mmOf(geometry.stow_floor_up) + (k_seat_top_share * t);
    return SeatForm{.center = {mmOf(hip.a.right), mmOf(hip.a.forward) - (k_seat_bulge_share * t),
                               (top + fold) / 2.0},
                    .radii = {k_seat_width_share * t, t, (top - fold) / 2.0}};
}

double seatFormOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    SeatForm const form = seatForm(suit);
    double const qr = (std::fabs(right) - form.center[0]) / form.radii[0];
    double const qf = (forward - form.center[1]) / form.radii[1];
    double const qu = (up - form.center[2]) / form.radii[2];
    return (std::sqrt((qr * qr) + (qf * qf) + (qu * qu)) - 1.0) *
           std::min({form.radii[0], form.radii[1], form.radii[2]});
}

double seatJoinOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    HipBall const ball = hipBall(suit);
    double const seat = seatFormOutsideMm(suit, right, forward, up);
    double const off_ball = std::hypot(std::fabs(right) - ball.center[0], forward - ball.center[1],
                                       up - ball.center[2]) -
                            ball.radius;
    double const h = std::max(k_seat_hip_blend_mm - std::fabs(seat - off_ball), 0.0);
    return seat - (h * h / (4.0 * k_seat_hip_blend_mm));
}

SeatBounds seatJoinBounds(suit::SuitType suit) {
    SeatForm const form = seatForm(suit);
    double const min_radius = std::min({form.radii[0], form.radii[1], form.radii[2]});
    SeatBounds bounds = seatFormBounds(suit);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const grow = form.radii[axis] * k_seat_hip_blend_mm / (4.0 * min_radius);
        bounds.low[axis] -= grow;
        bounds.high[axis] += grow;
    }
    return bounds;
}

SeatBounds seatFormBounds(suit::SuitType suit) {
    SeatForm const form = seatForm(suit);
    SeatBounds bounds{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = form.center[axis] - form.radii[axis];
        bounds.high[axis] = form.center[axis] + form.radii[axis];
    }
    bounds.low[0] = -bounds.high[0];
    return bounds;
}

}  // namespace unbound::render3d
