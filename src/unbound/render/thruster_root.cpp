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

/// \brief The drawn parts of `suit` a ridge pod's root and knee are cast onto, beside the seat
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
                        .knee = root.knee.has_value()
                                    ? std::optional<FrameOffsetMm>{mirroredAcrossRight(*root.knee)}
                                    : std::nullopt};
}

/// \brief The tangent of a root without a knee at `point` with outward normal `normal`, for the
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
///   index, and how many there are.
std::array<std::size_t, 2> ridgeRank(std::span<ThrusterGeometry const> pods, std::size_t index) {
    double const own_right = std::fabs(plainMm(pods[index].center.right));
    std::size_t rank = 0;
    std::size_t count = 0;
    for (std::size_t other = 0; other < pods.size(); ++other) {
        if (!isRidgeThruster(pods[other].role) || pods[other].side != pods[index].side) continue;
        ++count;
        double const other_right = std::fabs(plainMm(pods[other].center.right));
        if (other_right < own_right || (other_right == own_right && other < index)) ++rank;
    }
    return {rank, count};
}

/// \brief The root of ridge pod `pod` of rank `rank` among the `count` ridge pods of its side, as
///   `thrusterRoots` documents: cast on the right of the body, mirrored back to `pod`'s side.
/// \detail `center` is the right twin's centre. A side of more than two ridge pods is stacked:
///   lanes half a pitch apart, odd ranks lifted into the upper layer, even ranks with the lower
///   knee.
ThrusterRoot ridgeRoot(suit::SuitType suit, ThrusterGeometry const& pod, V const& center,
                       std::size_t rank, std::size_t count) {
    bool const stacked = count > 2;
    bool const upper_layer = stacked && rank % 2 == 1;
    double const lift_mm = upper_layer ? k_root_layer_mm : 0.0;
    double const pitch_mm = stacked ? k_root_pitch_mm / 2.0 : k_root_pitch_mm;
    double const knee_drop_mm =
        stacked && !upper_layer ? k_root_lower_knee_drop_mm : k_root_knee_drop_mm;
    TubeArmGeometry const& tube =
        k_tube_rows[toUnderlying(suit)].slots[toUnderlying(StowSlot::k_small)]->right_tube;
    double const root_up_mm = plainMm(tube.base.up) - plainMm(tube.radius) - k_root_tube_drop_mm;
    double const knee_up_mm = plainMm(suitGeometry(suit).stow_floor_up) - knee_drop_mm;
    double const right_mm = render3d::spineRidgeHalfWidthMm(suit, root_up_mm) +
                            k_root_flank_gap_mm + (static_cast<double>(rank) * pitch_mm);
    std::vector<BodyPart> const parts = ridgeCastParts(suit);
    SurfaceHit const root_hit =
        castOnto(parts, {right_mm, -k_root_cast_setback_mm, root_up_mm}, {0.0, 1.0, 0.0}, suit);
    V const root_normal{root_hit.normal[0], root_hit.normal[1], root_hit.normal[2]};
    FrameOffsetMm const point =
        roundedMm(V{root_hit.point[0], root_hit.point[1], root_hit.point[2]} +
                  (root_normal * (lift_mm - k_root_sink_mm)));
    if (!isMainThruster(pod.role)) {
        return onSideOf(pod,
                        ThrusterRoot{.bone = Bone::k_chest,
                                     .point = point,
                                     .tangent = kneelessTangent(pod, root_normal, point, center)});
    }
    SurfaceHit const knee_hit =
        castOnto(parts, {right_mm, -k_root_cast_setback_mm, knee_up_mm}, {0.0, 1.0, 0.0}, suit);
    V const knee_normal{knee_hit.normal[0], knee_hit.normal[1], knee_hit.normal[2]};
    FrameOffsetMm const knee =
        roundedMm(V{knee_hit.point[0], knee_hit.point[1], knee_hit.point[2]} +
                  (knee_normal * (k_root_knee_stand_mm + lift_mm)));
    return onSideOf(pod,
                    ThrusterRoot{.bone = Bone::k_chest,
                                 .point = point,
                                 .tangent = unitOf(V{0.0, 0.0, -1.0} + (root_normal * k_root_lean)),
                                 .knee = knee});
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
    if (isRidgeThruster(pod.role)) {
        auto const [rank, count] = ridgeRank(pods, index);
        return ridgeRoot(suit, pod, center, rank, count);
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
