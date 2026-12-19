/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/female_bust.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/female_body.hpp"

namespace unbound {
inline namespace modelling {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

}  // namespace

double eggFormOutsideMm(EggForm const& form, double right, double forward, double up) {
    double const qr = (std::fabs(right) - form.center[0]) / form.radii[0];
    double const qf = (forward - form.center[1]) / form.radii[1];
    double const qu =
        (up - form.center[2]) / (up >= form.center[2] ? form.radii[2] : form.radius_down);
    double const m = std::min({form.radii[0], form.radii[1], form.radii[2], form.radius_down});
    return (std::sqrt((qr * qr) + (qf * qf) + (qu * qu)) - 1.0) * m;
}

double bustSizeMm(suit::SuitType suit) {
    return k_bust_stature_share[static_cast<std::size_t>(suit)] *
           mmOf(genderProportions(suit, Gender::k_female).stature);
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

}  // namespace modelling
}  // namespace unbound
