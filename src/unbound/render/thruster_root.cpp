#include "src/unbound/render/thruster_root.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render {
namespace {

using render3d::SurfaceHit;
using render3d::surfaceHit;
using V = Vec3<double>;

/// \brief The longest cast (mm): past any suit from any start.
constexpr double k_root_cast_reach_mm = 3000.0;
/// \brief How far behind the body frame's origin a ridge cast starts (mm): behind every suit.
constexpr double k_root_cast_setback_mm = 1000.0;

/// \brief `value` as plain millimetres.
double plainMm(MilliMeterI32 value) { return value.numerical_value_in(mm); }

/// \brief `offset` as a plain vector `(right, forward, up)` of millimetres.
V plainMm(FrameOffsetMm const& offset) {
    return {plainMm(offset.right), plainMm(offset.forward), plainMm(offset.up)};
}

/// \brief `v` scaled to unit length.
/// \pre `v` non-zero.
V unitOf(V const& v) { return v / std::sqrt(dot(v, v)); }

/// \brief The drawn part `kind` on `side` of `suit`.
/// \pre `suitBody(suit)` holds such a part.
BodyPart const& drawnPart(suit::SuitType suit, BodyPartKind kind, BodySide side) {
    return *std::ranges::find_if(suitBody(suit), [&](BodyPart const& part) {
        return part.kind == kind && part.side == side;
    });
}

/// \brief The first hit of the ray from `origin` along unit `direction` on the union of `parts`
///   and, with `seat_of`, the seat form of that suit.
/// \pre `parts` non-empty.
/// \detail The least `bodyPartOutsideMm`, with `seat_of` also `seatFormOutsideMm`, is the bound
///   `surfaceHit` asks for. Throws `std::bad_optional_access` on a miss.
SurfaceHit castOnto(std::vector<BodyPart> const& parts, V const& origin, V const& direction,
                    std::optional<suit::SuitType> seat_of = std::nullopt) {
    auto const outside = [&](std::array<double, 3> const& p) {
        double least = bodyPartOutsideMm(parts.front(), p[0], p[1], p[2]);
        for (BodyPart const& part : parts) {
            least = std::min(least, bodyPartOutsideMm(part, p[0], p[1], p[2]));
        }
        if (seat_of.has_value()) {
            least = std::min(least, render3d::seatFormOutsideMm(*seat_of, p[0], p[1], p[2]));
        }
        return least;
    };
    return surfaceHit(outside, {origin.x, origin.y, origin.z},
                      {direction.x, direction.y, direction.z}, k_root_cast_reach_mm)
        .value();
}

/// \brief The right-side shoulder cast from the right twin's centre `center`.
SurfaceHit shoulderHit(suit::SuitType suit, V const& center) {
    BodyPart const& joint = drawnPart(suit, BodyPartKind::k_shoulder_joint, BodySide::k_right);
    BodyPart const& yoke = drawnPart(suit, BodyPartKind::k_yoke, BodySide::k_center);
    V const target{k_root_shoulder_share * std::fabs(plainMm(joint.a.right)),
                   plainMm(yoke.a.forward), plainMm(yoke.a.up)};
    return castOnto({yoke, drawnPart(suit, BodyPartKind::k_chest, BodySide::k_center)}, center,
                    unitOf(target - center));
}

/// \brief The drawn parts of `suit` the waist root is cast onto, beside the seat
///   form: chest, abdomen, pelvis, yoke and hip joints.
std::vector<BodyPart> ridgeCastParts(suit::SuitType suit) {
    std::vector<BodyPart> parts;
    for (BodyPart const& part : suitBody(suit)) {
        if (part.kind == BodyPartKind::k_chest || part.kind == BodyPartKind::k_abdomen ||
            part.kind == BodyPartKind::k_pelvis || part.kind == BodyPartKind::k_yoke ||
            part.kind == BodyPartKind::k_hip_joint) {
            parts.push_back(part);
        }
    }
    return parts;
}

/// \brief `v` rounded to whole millimetres.
FrameOffsetMm roundedMm(V const& v) {
    return {.right = static_cast<int>(std::lround(v.x)) * mm,
            .forward = static_cast<int>(std::lround(v.y)) * mm,
            .up = static_cast<int>(std::lround(v.z)) * mm};
}

/// \brief `root`, built on the right of the body, mirrored to `pod`'s side.
ThrusterRoot onSideOf(ThrusterGeometry const& pod, ThrusterRoot const& root) {
    if (pod.side == ThrusterSide::k_right) return root;
    return ThrusterRoot{.bone = root.bone,
                        .point = mirroredAcrossRight(root.point),
                        .tangent = V{-root.tangent.x, root.tangent.y, root.tangent.z},
                        .knee = std::nullopt,
                        .arrival_reach_mm = root.arrival_reach_mm};
}

/// \brief The knee-less tangent of a root at `point` with outward normal `normal`, for the
///   right twin of `pod` centred at `center`, as `thrusterRoots` documents.
V kneelessTangent(ThrusterGeometry const& pod, V const& normal, FrameOffsetMm const& point,
                  V const& center) {
    V const nozzle =
        center + (k_thruster_idle_axis * (k_pod_outlet_depth_share * plainMm(pod.radius)));
    V const to_nozzle = unitOf(nozzle - plainMm(point));
    return dot(normal, to_nozzle) >= 0.0 ? unitOf(normal + to_nozzle) : normal;
}

/// \brief The root of `pod` from `hit`, both on the right of the body, mirrored back to `pod`'s
///   side: sunk, rounded, with the tangent `thrusterRoots` documents.
ThrusterRoot rootFromHit(ThrusterGeometry const& pod, SurfaceHit const& hit, V const& center,
                         Bone bone) {
    V const normal{hit.normal[0], hit.normal[1], hit.normal[2]};
    FrameOffsetMm const point =
        roundedMm(V{hit.point[0], hit.point[1], hit.point[2]} - (normal * k_root_sink_mm));
    return onSideOf(pod, ThrusterRoot{.bone = bone,
                                      .point = point,
                                      .tangent = kneelessTangent(pod, normal, point, center)});
}

/// \brief The rank of ridge pod `index` among the ridge pods of its side, by `|right|` then
///   index.
std::size_t ridgeRank(std::span<ThrusterGeometry const> pods, std::size_t index) {
    double const own_right = std::fabs(plainMm(pods[index].center.right));
    std::size_t rank = 0;
    for (std::size_t other = 0; other < pods.size(); ++other) {
        if (!isRidgeThruster(pods[other].role) || pods[other].side != pods[index].side) continue;
        double const other_right = std::fabs(plainMm(pods[other].center.right));
        if (other_right < own_right || (other_right == own_right && other < index)) ++rank;
    }
    return rank;
}

/// \brief The root of the waist pod `pod` of rank `rank` among the ridge pods of its side, as
///   `thrusterRoots` documents: cast on the right of the body, mirrored back to `pod`'s side.
/// \detail `center` is the right twin's centre.
ThrusterRoot waistRoot(suit::SuitType suit, ThrusterGeometry const& pod, V const& center,
                       std::size_t rank) {
    double const root_up_mm = k_ridge_root_up_mm[toUnderlying(suit)];
    double const right_mm = render3d::spineRidgeHalfWidthMm(suit, root_up_mm) +
                            k_root_flank_gap_mm +
                            (static_cast<double>(rank) * k_root_pitch_mm / 2.0);
    SurfaceHit const hit =
        castOnto(ridgeCastParts(suit), {right_mm, -k_root_cast_setback_mm, root_up_mm},
                 {0.0, 1.0, 0.0}, suit);
    return rootFromHit(pod, hit, center, Bone::k_chest);
}

/// \brief The forward (mm) of the spine ridge's rear on the mirror plane at height `up`, inset 0.
double fallRearMm(suit::SuitType suit, double up) {
    return render3d::spineRidgeRearMm(suit, up, 0.0);
}

/// \brief Whether `pod` sits in the rear row of a two-row side: `k_main_rear` or `k_main_upper`.
bool inRearRow(ThrusterGeometry const& pod) {
    return pod.role == ThrusterRole::k_main_rear || pod.role == ThrusterRole::k_main_upper;
}

/// \brief The forward (mm) of main pod `pod`'s row, as `thrusterRoots` documents: the fall's
///   middle on a one-row side, `k_root_row_offset_mm` in front of it on the front row and behind
///   it on the rear row of a side with a `k_main_rear` pod.
double rowForwardMm(suit::SuitType suit, std::span<ThrusterGeometry const> pods,
                    ThrusterGeometry const& pod) {
    double const floor_up = plainMm(suitGeometry(suit).stow_floor_up);
    double const middle =
        (fallRearMm(suit, floor_up) + fallRearMm(suit, render3d::spineRidgeBottomMm(suit))) / 2.0;
    bool const two_rows = std::ranges::any_of(pods, [&](ThrusterGeometry const& other) {
        return other.role == ThrusterRole::k_main_rear && other.side == pod.side;
    });
    if (!two_rows) return middle;
    return inRearRow(pod) ? middle - k_root_row_offset_mm : middle + k_root_row_offset_mm;
}

/// \brief The height (mm) in `[B, F]` at which the fall's rear lies at `forward_mm`: 60
///   bisections of `[spineRidgeBottomMm(suit), stow_floor_up]`, the last interval's midpoint.
double rowHeightMm(suit::SuitType suit, double forward_mm) {
    constexpr int k_bisections = 60;
    double low = render3d::spineRidgeBottomMm(suit);
    double high = plainMm(suitGeometry(suit).stow_floor_up);
    for (int i = 0; i < k_bisections; ++i) {
        double const middle = (low + high) / 2.0;
        (fallRearMm(suit, middle) > forward_mm ? low : high) = middle;
    }
    return (low + high) / 2.0;
}

/// \brief The root of main pod `pod` of `suit` with right twin centre `center`, as
///   `thrusterRoots` documents: no cast, on the spine ridge's foot, mirrored to `pod`'s side.
ThrusterRoot mainRoot(suit::SuitType suit, std::span<ThrusterGeometry const> pods,
                      ThrusterGeometry const& pod, V const& center) {
    double const forward_mm = rowForwardMm(suit, pods, pod);
    double const up_mm = rowHeightMm(suit, forward_mm);
    V const fall_normal =
        unitOf(V{0.0, -1.0, fallRearMm(suit, up_mm + 0.5) - fallRearMm(suit, up_mm - 0.5)});
    bool const inner =
        pod.role == ThrusterRole::k_main_lower || pod.role == ThrusterRole::k_main_rear;
    V const normal = inner ? fall_normal : unitOf(V{1.0, 0.0, 0.0} + fall_normal);
    double const right_mm =
        inner ? k_root_inner_x_mm : render3d::k_spine_foot_half_width_mm[toUnderlying(suit)];
    FrameOffsetMm const point =
        roundedMm(V{right_mm, forward_mm, up_mm} - (normal * k_root_sink_mm));
    return onSideOf(
        pod, ThrusterRoot{.bone = Bone::k_chest,
                          .point = point,
                          .tangent = inner ? kneelessTangent(pod, normal, point, center) : normal,
                          .knee = std::nullopt,
                          .arrival_reach_mm = k_root_arrival_reach_mm});
}

/// \brief The root of heel pod `pod` of `suit` with right twin centre `center`: no cast, `point`
///   the core foot box's centre on the pod's side, `tangent` from it to the centre.
ThrusterRoot heelRoot(suit::SuitType suit, ThrusterGeometry const& pod, V const& center) {
    BodyProportions const& body = suitGeometry(suit).body_proportions;
    FrameOffsetMm const point{.right = body.hip_half_width,
                              .forward = body.foot_forward,
                              .up = body.inflation + body.foot_half.up};
    return onSideOf(pod, ThrusterRoot{.bone = thrusterBone(pod),
                                      .point = point,
                                      .tangent = unitOf(center - plainMm(point)),
                                      .knee = std::nullopt});
}

/// \brief The root of pod `index` of `suit`.
ThrusterRoot rootOf(suit::SuitType suit, std::size_t index) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    ThrusterGeometry const& pod = pods[index];
    V const center{std::fabs(plainMm(pod.center.right)), plainMm(pod.center.forward),
                   plainMm(pod.center.up)};
    if (isMainThruster(pod.role)) return mainRoot(suit, pods, pod, center);
    if (pod.role == ThrusterRole::k_waist) {
        return waistRoot(suit, pod, center, ridgeRank(pods, index));
    }
    if (pod.role == ThrusterRole::k_shoulder) {
        return rootFromHit(pod, shoulderHit(suit, center), center, Bone::k_chest);
    }
    return heelRoot(suit, pod, center);
}

using SuitRoots = std::array<ThrusterRoot, k_max_thrusters>;

/// \brief Every root of `suit`.
SuitRoots buildRoots(suit::SuitType suit) {
    SuitRoots roots{};
    for (std::size_t index = 0; index < suitThrusters(suit).size(); ++index) {
        roots[index] = rootOf(suit, index);
    }
    return roots;
}

}  // namespace

std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit) {
    static std::array<SuitRoots, toUnderlying(suit::SuitType::k_count)> const k_roots = [] {
        std::array<SuitRoots, toUnderlying(suit::SuitType::k_count)> all{};
        for (std::size_t index = 0; index < all.size(); ++index) {
            all[index] = buildRoots(static_cast<suit::SuitType>(index));
        }
        return all;
    }();
    return std::span<ThrusterRoot const>(k_roots[toUnderlying(suit)].data(),
                                         suitThrusters(suit).size());
}

}  // namespace unbound::render
