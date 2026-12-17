/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/female_form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/female_body.hpp"

namespace unbound::render3d {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief The bounds grow (mm) of `femaleSeatJoinBounds` and `bustBounds` on every side.
constexpr double k_form_bounds_grow_mm = 30.0;

/// \brief The part of `kind` on `side` in the female core body of `suit`.
/// \pre the female core body has such a part.
BodyPart const& femaleCorePart(suit::SuitType suit, BodyPartKind kind, BodySide side) {
    std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
    return *std::ranges::find_if(
        core, [&](BodyPart const& part) { return part.kind == kind && part.side == side; });
}

/// \brief The bust size `S = k_bust_stature_share[suit] * stature` of the female proportions (mm).
double bustSizeMm(suit::SuitType suit) {
    return k_bust_stature_share[static_cast<std::size_t>(suit)] *
           mmOf(genderProportions(suit, Gender::k_female).stature);
}

/// \brief The smooth minimum `min(x, y) - max(k - |x - y|, 0)^2 / (4k)`.
/// \pre `k > 0`.
double smoothMin(double x, double y, double k) {
    double const reach = std::max(k - std::fabs(x - y), 0.0);
    return std::min(x, y) - (reach * reach / (4.0 * k));
}

/// \brief `bounds` joined with both mirrored eggs of `form` (centre plus and minus each semi-axis,
///   `radius_down` below).
void joinEgg(SeatBounds& bounds, EggForm const& form) {
    double const high_right = form.center[0] + form.radii[0];
    bounds.high[0] = std::max(bounds.high[0], high_right);
    bounds.low[0] = std::min(bounds.low[0], -high_right);
    bounds.low[1] = std::min(bounds.low[1], form.center[1] - form.radii[1]);
    bounds.high[1] = std::max(bounds.high[1], form.center[1] + form.radii[1]);
    bounds.low[2] = std::min(bounds.low[2], form.center[2] - form.radius_down);
    bounds.high[2] = std::max(bounds.high[2], form.center[2] + form.radii[2]);
}

/// \brief The bounds of every egg in `forms`, grown by `k_form_bounds_grow_mm` on every side.
template <std::size_t N>
SeatBounds grownEggBounds(std::array<EggForm, N> const& forms) {
    SeatBounds bounds{.low = {1e300, 1e300, 1e300}, .high = {-1e300, -1e300, -1e300}};
    for (EggForm const& form : forms) joinEgg(bounds, form);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] -= k_form_bounds_grow_mm;
        bounds.high[axis] += k_form_bounds_grow_mm;
    }
    return bounds;
}

}  // namespace

double femaleHipRadiusMm(suit::SuitType suit) {
    return std::round(k_female_hip_share *
                      mmOf(genderProportions(suit, Gender::k_female).thigh_radius.start));
}

double eggFormOutsideMm(EggForm const& form, double right, double forward, double up) {
    double const qr = (std::fabs(right) - form.center[0]) / form.radii[0];
    double const qf = (forward - form.center[1]) / form.radii[1];
    double const qu =
        (up - form.center[2]) / (up >= form.center[2] ? form.radii[2] : form.radius_down);
    double const m = std::min({form.radii[0], form.radii[1], form.radii[2], form.radius_down});
    return (std::sqrt((qr * qr) + (qf * qf) + (qu * qu)) - 1.0) * m;
}

EggForm bustForm(suit::SuitType suit) {
    BodyProportions const& p = genderProportions(suit, Gender::k_female);
    double const s = bustSizeMm(suit);
    MilliMeterI32 const u =
        static_cast<I32>(std::round(mmOf(p.chest_joint_up) +
                                    (0.35 * (mmOf(p.shoulder_up) - mmOf(p.chest_joint_up))))) *
        mm;
    double const f = mmOf(torsoHalfForwardAt(p, u));
    return EggForm{.center = {0.42 * mmOf(p.chest.top_half_right), f - (0.2 * s), mmOf(u)},
                   .radii = {0.8 * s, 0.75 * s, 0.85 * s},
                   .radius_down = 0.85 * s};
}

double bustBlendMm(suit::SuitType suit) { return k_bust_blend_share * bustSizeMm(suit); }

EggForm femaleGluteForm(suit::SuitType suit) {
    double const t = femaleHipRadiusMm(suit);
    BodyPart const& hip = femaleCorePart(suit, BodyPartKind::k_hip_joint, BodySide::k_right);
    BodyPart const& pack = femaleCorePart(suit, BodyPartKind::k_backpack, BodySide::k_center);
    double const rear = mmOf(pack.a.forward) - mmOf(pack.half_extents.forward);
    return EggForm{.center = {0.5 * (mmOf(hip.a.right) + (0.9 * 0.95 * t)),
                              rear + k_glute_pack_inset_mm + t, mmOf(hip.a.up) - (0.1 * t)},
                   .radii = {0.95 * t, t, t},
                   .radius_down = 1.15 * t};
}

EggForm hipFlareForm(suit::SuitType suit) {
    double const t = femaleHipRadiusMm(suit);
    BodyPart const& hip = femaleCorePart(suit, BodyPartKind::k_hip_joint, BodySide::k_right);
    double const outer = (1.0 + k_flare_hip_share) *
                         (mmOf(genderProportions(suit, Gender::k_female).hip_half_width) + t);
    return EggForm{
        .center = {outer - (0.6 * t), mmOf(hip.a.forward) - (0.15 * t), mmOf(hip.a.up) - (0.3 * t)},
        .radii = {0.6 * t, 0.75 * t, 1.4 * t},
        .radius_down = 1.4 * t};
}

double femaleSeatOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    return smoothMin(eggFormOutsideMm(femaleGluteForm(suit), right, forward, up),
                     eggFormOutsideMm(hipFlareForm(suit), right, forward, up), k_flare_blend_mm);
}

double femaleSeatJoinOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    BodyPart const& hip = femaleCorePart(suit, BodyPartKind::k_hip_joint, BodySide::k_right);
    BodyPart const& thigh = femaleCorePart(suit, BodyPartKind::k_thigh, BodySide::k_right);
    double const ball_radius = std::min(mmOf(hip.radius), mmOf(thigh.radius));
    double const seat = femaleSeatOutsideMm(suit, right, forward, up);
    double const off_ball = std::hypot(std::fabs(right) - mmOf(hip.a.right),
                                       forward - mmOf(hip.a.forward), up - mmOf(hip.a.up)) -
                            ball_radius;
    double const h = std::max(k_seat_hip_blend_mm - std::fabs(seat - off_ball), 0.0);
    return seat - (h * h / (4.0 * k_seat_hip_blend_mm));
}

SeatBounds femaleSeatJoinBounds(suit::SuitType suit) {
    return grownEggBounds(std::array{femaleGluteForm(suit), hipFlareForm(suit)});
}

SeatBounds bustBounds(suit::SuitType suit) { return grownEggBounds(std::array{bustForm(suit)}); }

}  // namespace unbound::render3d
