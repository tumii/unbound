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

/// \brief `bounds` joined with both mirrored eggs of `form`, each semi-axis (`radius_down` below)
///   grown by `semi-axis * drop / m`, `m` the smallest semi-axis: the eggs scaled about their
///   centres as far as a value `drop` below the egg's reaches.
void joinGrownEgg(SeatBounds& bounds, EggForm const& form, double drop) {
    double const m = std::min({form.radii[0], form.radii[1], form.radii[2], form.radius_down});
    double const scale = 1.0 + (drop / m);
    double const high_right = form.center[0] + (form.radii[0] * scale);
    bounds.high[0] = std::max(bounds.high[0], high_right);
    bounds.low[0] = std::min(bounds.low[0], -high_right);
    bounds.low[1] = std::min(bounds.low[1], form.center[1] - (form.radii[1] * scale));
    bounds.high[1] = std::max(bounds.high[1], form.center[1] + (form.radii[1] * scale));
    bounds.low[2] = std::min(bounds.low[2], form.center[2] - (form.radius_down * scale));
    bounds.high[2] = std::max(bounds.high[2], form.center[2] + (form.radii[2] * scale));
}

/// \brief The empty box, ready to be joined.
SeatBounds emptyBounds() {
    return SeatBounds{.low = {1e300, 1e300, 1e300}, .high = {-1e300, -1e300, -1e300}};
}

/// \brief One cheek of `form`: its egg value with `right` taken as is instead of `|right|`.
double cheekOutsideMm(EggForm const& form, double right, double forward, double up) {
    double const qr = (right - form.center[0]) / form.radii[0];
    double const qf = (forward - form.center[1]) / form.radii[1];
    double const qu =
        (up - form.center[2]) / (up >= form.center[2] ? form.radii[2] : form.radius_down);
    double const m = std::min({form.radii[0], form.radii[1], form.radii[2], form.radius_down});
    return (std::sqrt((qr * qr) + (qf * qf) + (qu * qu)) - 1.0) * m;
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
    EggForm const glute = femaleGluteForm(suit);
    double const cheeks =
        smoothMin(cheekOutsideMm(glute, right, forward, up),
                  cheekOutsideMm(glute, -right, forward, up), k_glute_midline_blend_mm);
    return smoothMin(cheeks, eggFormOutsideMm(hipFlareForm(suit), right, forward, up),
                     k_flare_blend_mm);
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
    double const drop = (k_flare_blend_mm + k_glute_midline_blend_mm + k_seat_hip_blend_mm +
                         k_female_seat_blend_mm) /
                        4.0;
    SeatBounds bounds = emptyBounds();
    joinGrownEgg(bounds, femaleGluteForm(suit), drop);
    joinGrownEgg(bounds, hipFlareForm(suit), drop);
    return bounds;
}

SeatBounds bustBounds(suit::SuitType suit) {
    SeatBounds bounds = emptyBounds();
    joinGrownEgg(bounds, bustForm(suit), bustBlendMm(suit) / 4.0);
    return bounds;
}

}  // namespace unbound::render3d
