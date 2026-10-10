#include "unbound/modelling/suit/anatomy.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <span>
#include <utility>

#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
inline namespace modelling {

namespace {

using Point = std::array<double, 3>;

/// \brief The neck end radius share of the helmet's half width:
///   the heavy's neck narrows visibly under its helmet.
constexpr I32 k_neck_end_numerator = 7;
constexpr I32 k_neck_end_denominator = 10;

/// \brief The bisection tolerance (mm) of the seat search.
constexpr double k_seat_tolerance_mm = 1e-5;

/// \brief `v` in millimetres as a double.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `offset` as `(right, forward, up)` millimetres.
Point pointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

/// \brief `v` rounded to the nearest whole millimetre, half away from zero.
MilliMeterI32 roundedMm(double v) { return static_cast<I32>(std::lround(v)) * mm; }

/// \brief The unit body axis of `seat` for a right-side solid, `(right, forward, up)`.
Point seatAxis(SeatDirection seat) {
    switch (seat) {
        case SeatDirection::k_out:
            return {1.0, 0.0, 0.0};
        case SeatDirection::k_in:
            return {-1.0, 0.0, 0.0};
        case SeatDirection::k_front:
            return {0.0, 1.0, 0.0};
        case SeatDirection::k_back:
            return {0.0, -1.0, 0.0};
        case SeatDirection::k_up:
            return {0.0, 0.0, 1.0};
        case SeatDirection::k_down:
            break;
    }
    return {0.0, 0.0, -1.0};
}

/// \brief The index of the axis `seat` runs along (0 right, 1 forward, 2 up).
std::size_t seatAxisIndex(SeatDirection seat) {
    switch (seat) {
        case SeatDirection::k_out:
        case SeatDirection::k_in:
            return 0;
        case SeatDirection::k_front:
        case SeatDirection::k_back:
            return 1;
        case SeatDirection::k_up:
        case SeatDirection::k_down:
            break;
    }
    return 2;
}

/// \brief `p + d * t`.
Point along(Point const& p, Point const& d, double t) {
    return {p[0] + (d[0] * t), p[1] + (d[1] * t), p[2] + (d[2] * t)};
}

/// \brief `bodyPartOutsideMm(part, p)`.
double outsideAt(BodyPart const& part, Point const& p) {
    return bodyPartOutsideMm(part, p[0], p[1], p[2]);
}

/// \brief Where a muscle sits on its host, before the seat search: the anchor, the semi-axes and
///   the largest reference size (the search interval's half length).
struct MusclePlacement {
    Point anchor;
    Point semi;
    double reference;
};

/// \brief The joint span `(lo, hi)` (body frame `up`, mm) of the torso host `kind` on `p`: chest
///   `chest_joint_up .. shoulder_up`, abdomen `abdomen_joint_up .. chest_joint_up`, pelvis
///   `crotch_up .. abdomen_joint_up`.
/// \pre `kind` is `k_chest`, `k_abdomen` or `k_pelvis`.
std::pair<double, double> torsoJointSpan(BodyPartKind kind, BodyProportions const& p) {
    switch (kind) {
        case BodyPartKind::k_chest:
            return {mmOf(p.chest_joint_up), mmOf(p.shoulder_up)};
        case BodyPartKind::k_abdomen:
            return {mmOf(p.abdomen_joint_up), mmOf(p.chest_joint_up)};
        default:
            break;
    }
    return {mmOf(p.crotch_up), mmOf(p.abdomen_joint_up)};
}

/// \brief The anchor and semi-axes of `spec` on the right (or centre) host `host` of a suit with
///   proportions `p` (`muscleSolids`' reference sizes).
/// \pre a box `host` is a torso block (`k_chest`, `k_abdomen`, `k_pelvis`).
MusclePlacement placementOn(MuscleSpec const& spec, BodyPart const& host,
                            BodyProportions const& p) {
    auto const percent = [](double share, double size) { return share * size / 100.0; };
    Point const a = pointOf(host.a);
    if (host.shape == BodyPartShape::k_capsule) {
        Point const b = pointOf(host.b);
        Point const delta{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        double const length =
            std::sqrt((delta[0] * delta[0]) + (delta[1] * delta[1]) + (delta[2] * delta[2]));
        Point const u{delta[0] / length, delta[1] / length, delta[2] / length};
        double const t = spec.anchor_percent[2] / 100.0;
        double const radius = mmOf(host.radius) + ((mmOf(host.end_radius) - mmOf(host.radius)) * t);
        Point anchor = along(a, u, length * t);
        anchor[0] += percent(spec.anchor_percent[0], radius);
        anchor[1] += percent(spec.anchor_percent[1], radius);
        std::size_t dominant = 0;
        for (std::size_t axis = 1; axis < 3; ++axis) {
            if (std::fabs(u[axis]) > std::fabs(u[dominant])) dominant = axis;
        }
        Point semi{};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            semi[axis] = percent(spec.semi_percent[axis], axis == dominant ? length : radius);
        }
        return {.anchor = anchor,
                .semi = semi,
                .reference = std::max({length, mmOf(host.radius), mmOf(host.end_radius)})};
    }
    Point const half = pointOf(host.half_extents);
    double const tapered_right = mmOf(host.taper_bottom_half_right);
    double const tapered_forward = mmOf(host.taper_bottom_half_forward);
    double const bottom_right = tapered_right > 0.0 ? tapered_right : half[0];
    double const bottom_forward = tapered_forward > 0.0 ? tapered_forward : half[1];
    auto const [low, high] = torsoJointSpan(host.kind, p);
    double const span_center = (low + high) / 2.0;
    double const span_half = (high - low) / 2.0;
    double const anchor_up = span_center + (spec.anchor_percent[2] / 100.0 * span_half);
    double const share = (anchor_up - (a[2] - half[2])) / (2.0 * half[2]);
    double const width = bottom_right + ((half[0] - bottom_right) * share);
    double const depth = bottom_forward + ((half[1] - bottom_forward) * share);
    return {.anchor = {a[0] + percent(spec.anchor_percent[0], width),
                       a[1] + percent(spec.anchor_percent[1], depth), anchor_up},
            .semi = {percent(spec.semi_percent[0], width), percent(spec.semi_percent[1], depth),
                     percent(spec.semi_percent[2], span_half)},
            .reference = std::max({half[0], half[1], half[2], tapered_right, tapered_forward})};
}

/// \brief The smallest `t >= 0` with `outsideAt(host, anchor + n t) >= target`, by bisection to
///   `k_seat_tolerance_mm` on `[0, 2 reference + target]`.
/// \detail The table check of `k_muscle_specs`: aborts when the anchor is not strictly inside
///   `host` or the interval's far end does not reach `target` (a muscle table row that would seat
///   nothing), instead of returning a wrong seat.
double seatDistance(BodyPart const& host, Point const& anchor, Point const& n, double reference,
                    double target) {
    double low = 0.0;
    double high = (2.0 * reference) + target;
    if (outsideAt(host, anchor) >= 0.0 || outsideAt(host, along(anchor, n, high)) < target) {
        std::abort();
    }
    while (high - low > k_seat_tolerance_mm) {
        double const middle = (low + high) / 2.0;
        if (outsideAt(host, along(anchor, n, middle)) >= target) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return high;
}

/// \brief The right (or centre) solid of `spec` on the host at `host_index` of `suit`, side
///   `side`.
MuscleSolid seatedSolid(suit::SuitType suit, MuscleSpec const& spec, std::size_t host_index,
                        BodySide side) {
    BodyPart const host = anatomyHost(suit, host_index);
    MusclePlacement const place = placementOn(spec, host, suitGeometry(suit).body_proportions);
    Point const n = seatAxis(spec.seat);
    double const inflation =
        mmOf(drawnInflation(host.kind, suitGeometry(suit).body_proportions.inflation));
    double const proud =
        spec.proud_percent * static_cast<double>(muscleReliefPercent(suit)) * inflation / 10000.0;
    auto const semi_mm = [](double v) { return std::max(roundedMm(v), 1 * mm); };
    FrameOffsetMm const semi{.right = semi_mm(place.semi[0]),
                             .forward = semi_mm(place.semi[1]),
                             .up = semi_mm(place.semi[2])};
    Point const rounded_semi = pointOf(semi);
    double const semi_n = rounded_semi[seatAxisIndex(spec.seat)];
    Point const apex =
        along(place.anchor, n, seatDistance(host, place.anchor, n, place.reference, proud));
    Point const center = along(apex, n, -semi_n);
    return MuscleSolid{.muscle = spec.muscle,
                       .side = side,
                       .host_index = host_index,
                       .solid = detail::bodyEllipsoid(host.kind, side,
                                                      {.right = roundedMm(center[0]),
                                                       .forward = roundedMm(center[1]),
                                                       .up = roundedMm(center[2])},
                                                      semi),
                       .blend_mm = spec.blend_percent * inflation / 100.0,
                       .apex = apex};
}

/// \brief `solid` moved to the left side: its solid's side `k_left` and centre
///   `mirroredAcrossRight`, its apex's right negated, its host `host_index`.
MuscleSolid mirroredSolid(MuscleSolid solid, std::size_t host_index) {
    solid.side = BodySide::k_left;
    solid.host_index = host_index;
    solid.solid = detail::mirroredToLeft(solid.solid);
    solid.apex[0] = -solid.apex[0];
    return solid;
}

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

/// \brief `muscleSolids` of every suit, built once.
std::vector<MuscleSolid> const& cachedMuscleSolids(suit::SuitType suit) {
    static std::array<std::vector<MuscleSolid>,
                      static_cast<std::size_t>(suit::SuitType::k_count)> const k_solids{
        muscleSolids(suit::SuitType::k_light), muscleSolids(suit::SuitType::k_medium),
        muscleSolids(suit::SuitType::k_heavy)};
    return k_solids[static_cast<std::size_t>(suit)];
}

}  // namespace

// ISSUE 26-10-06-01 Decide and fix anatomy proportions and readability
BodyPart anatomyHost(suit::SuitType suit, std::size_t part_index) {
    BodyPart part = suitCoreBody(suit)[part_index];
    BodyProportions const& p = suitGeometry(suit).body_proportions;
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

std::vector<MuscleSolid> muscleSolids(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    std::vector<MuscleSolid> solids;
    for (MuscleSpec const& spec : k_muscle_specs) {
        if (toUnderlying(spec.host) < k_body_center_part_count) {
            std::size_t const host = partIndex(body, spec.host, BodySide::k_center);
            if (spec.anchor_percent[0] == 0) {
                solids.push_back(seatedSolid(suit, spec, host, BodySide::k_center));
                continue;
            }
            MuscleSolid const right = seatedSolid(suit, spec, host, BodySide::k_right);
            solids.push_back(mirroredSolid(right, host));
            solids.push_back(right);
            continue;
        }
        MuscleSolid const right = seatedSolid(
            suit, spec, partIndex(body, spec.host, BodySide::k_right), BodySide::k_right);
        solids.push_back(mirroredSolid(right, partIndex(body, spec.host, BodySide::k_left)));
        solids.push_back(right);
    }
    return solids;
}

double undersuitOutsideMm(suit::SuitType suit, std::size_t part_index, double right, double forward,
                          double up) {
    double value = bodyPartOutsideMm(anatomyHost(suit, part_index), right, forward, up);
    for (MuscleSolid const& muscle : cachedMuscleSolids(suit)) {
        if (muscle.host_index != part_index) continue;
        value =
            smoothMin(value, bodyPartOutsideMm(muscle.solid, right, forward, up), muscle.blend_mm);
    }
    return value;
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
