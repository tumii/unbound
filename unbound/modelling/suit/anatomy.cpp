/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/anatomy.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
inline namespace modelling {

namespace {

/// \brief `v` in millimetres as a double.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief The index in `body` of the part of `kind` on `side`.
/// \pre `body` has such a part (every suit body has each centre kind once on `k_center` and each
///   side kind once per side); otherwise the program aborts rather than return a wrong part.
std::size_t partIndex(std::span<BodyPart const> body, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind && body[i].side == side) return i;
    }
    std::abort();
}

/// \brief The smooth minimum `min(x, y) - max(k - |x - y|, 0)^2 / (4k)`, `min(x, y)` for `k <= 0`.
double smoothMin(double x, double y, double k) {
    if (k <= 0.0) return std::min(x, y);
    double const reach = std::max(k - std::fabs(x - y), 0.0);
    return std::min(x, y) - (reach * reach / (4.0 * k));
}

}  // namespace

BodyPart anatomyHost(suit::SuitType suit, Gender gender, std::size_t part_index) {
    BodyPart part = genderCoreBody(suit, gender)[part_index];
    BodyProportions const& p = genderProportions(suit, gender);
    if (part.kind == BodyPartKind::k_neck) {
        part.end_radius = std::min(
            part.end_radius, p.helmet_half.right * k_neck_end_numerator / k_neck_end_denominator);
    }
    if (part.kind == BodyPartKind::k_pelvis) {
        MilliMeterI32 const bottom = part.taper_bottom_half_right > 0 * mm
                                         ? part.taper_bottom_half_right
                                         : part.half_extents.right;
        part.taper_bottom_half_right = std::min(bottom, p.hip_half_width);
    }
    return part;
}

BodyPart anatomyHost(suit::SuitType suit, std::size_t part_index) {
    return anatomyHost(suit, Gender::k_male, part_index);
}

double undersuitOutsideMm(suit::SuitType suit, Gender gender, std::size_t part_index, double right,
                          double forward, double up) {
    return bodyPartOutsideMm(anatomyHost(suit, gender, part_index), right, forward, up);
}

double undersuitOutsideMm(suit::SuitType suit, std::size_t part_index, double right, double forward,
                          double up) {
    return undersuitOutsideMm(suit, Gender::k_male, part_index, right, forward, up);
}

namespace {

/// \brief `smin` of the core head and core jaw of `suit`, each grown by `grow`, at the point.
double helmetOutsideMm(suit::SuitType suit, MilliMeterI32 grow, double right, double forward,
                       double up) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    BodyPart const& jaw = body[partIndex(body, BodyPartKind::k_jaw, BodySide::k_center)];
    BodyPart const& head = body[partIndex(body, BodyPartKind::k_head, BodySide::k_center)];
    return smoothMin(bodyPartOutsideMm(inflatedPart(head, grow), right, forward, up),
                     bodyPartOutsideMm(inflatedPart(jaw, grow), right, forward, up),
                     mmOf(jaw.rounding));
}

}  // namespace

double helmetShellOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    return helmetOutsideMm(
        suit, suitGeometry(suit).body_proportions.inflation - armorLayout(suit).plate_thickness,
        right, forward, up);
}

double helmetEnvelopeOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    return helmetOutsideMm(suit, suitGeometry(suit).body_proportions.inflation, right, forward, up);
}

}  // namespace modelling
}  // namespace unbound
