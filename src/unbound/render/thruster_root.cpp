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
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render {
namespace {

using render3d::SurfaceHit;
using render3d::surfaceHit;
using V = Vec3<double>;

/// \brief The longest cast (mm): past any suit from any start.
constexpr double k_root_cast_reach_mm = 3000.0;
/// \brief How far behind the body frame's origin a lower-back cast starts (mm): behind every suit.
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

/// \brief The half width of the box `pelvis` at height `up_mm`, clamped to its top and bottom.
double pelvisHalfWidthMm(BodyPart const& pelvis, double up_mm) {
    double const half_up = plainMm(pelvis.half_extents.up);
    double const top = plainMm(pelvis.half_extents.right);
    double const tapered = plainMm(pelvis.taper_bottom_half_right);
    double const bottom = tapered > 0.0 ? tapered : top;
    double const share =
        std::clamp((up_mm - (plainMm(pelvis.a.up) - half_up)) / (2.0 * half_up), 0.0, 1.0);
    return bottom + ((top - bottom) * share);
}

/// \brief Whether `pod` takes a lower-back root.
bool isLowerBackPod(ThrusterGeometry const& pod) {
    return thrusterBone(pod) == Bone::k_chest && pod.role != ThrusterRole::k_shoulder;
}

/// \brief Whether lower-back pod `index` sits above the lowest lower-back pod of its side.
bool takesUpperRow(std::span<ThrusterGeometry const> pods, std::size_t index) {
    return std::ranges::any_of(pods, [&](ThrusterGeometry const& other) {
        return isLowerBackPod(other) && other.side == pods[index].side &&
               other.center.up < pods[index].center.up;
    });
}

/// \brief The right-side lower-back cast of rank `rank` of `count`, in the upper or lower row.
SurfaceHit lowerBackHit(suit::SuitType suit, std::size_t rank, std::size_t count, bool upper_row) {
    BodyPart const& pelvis = drawnPart(suit, BodyPartKind::k_pelvis, BodySide::k_center);
    double const up_mm = plainMm(suitGeometry(suit).stow_floor_up) - k_root_floor_margin_mm -
                         (upper_row ? 0.0 : k_root_stagger_mm);
    double const right_mm = k_root_band_span * (static_cast<double>(rank) + 0.5) /
                            static_cast<double>(count) * pelvisHalfWidthMm(pelvis, up_mm);
    return castOnto({pelvis, drawnPart(suit, BodyPartKind::k_abdomen, BodySide::k_center),
                     drawnPart(suit, BodyPartKind::k_hip_joint, BodySide::k_left),
                     drawnPart(suit, BodyPartKind::k_hip_joint, BodySide::k_right)},
                    {right_mm, -k_root_cast_setback_mm, up_mm}, {0.0, 1.0, 0.0});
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

/// \brief The right-side foot cast from above the right twin's centre `center`.
SurfaceHit footHit(suit::SuitType suit, V const& center) {
    BodyPart const& shin = drawnPart(suit, BodyPartKind::k_shin, BodySide::k_right);
    V const origin = center + V{0.0, 0.0, k_root_foot_rise_mm};
    V const a = plainMm(shin.a);
    V const b = plainMm(shin.b);
    V const axis = a + ((b - a) * std::clamp((origin.z - a.z) / (b.z - a.z), 0.0, 1.0));
    return castOnto({shin}, origin, unitOf(V{axis.x - origin.x, axis.y - origin.y, 0.0}));
}

/// \brief The drawn parts of `suit` a main pod's root and knee are cast onto, beside the seat
///   form: chest, abdomen, pelvis, yoke and hip joints.
std::vector<BodyPart> mainCastParts(suit::SuitType suit) {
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

/// \brief The root of main pod `pod` of rank `rank` among the mains of its side, as
///   `thrusterRoots` documents: cast on the right of the body, mirrored back to `pod`'s side.
ThrusterRoot mainRoot(suit::SuitType suit, ThrusterGeometry const& pod, std::size_t rank) {
    TubeArmGeometry const& tube =
        k_tube_rows[toUnderlying(suit)].slots[toUnderlying(StowSlot::k_small)]->right_tube;
    double const root_up_mm = plainMm(tube.base.up) - plainMm(tube.radius) - k_root_tube_drop_mm;
    double const knee_up_mm = plainMm(suitGeometry(suit).stow_floor_up) - k_root_knee_drop_mm;
    double const right_mm = render3d::spineRidgeHalfWidthMm(suit, root_up_mm) +
                            k_root_flank_gap_mm + (static_cast<double>(rank) * k_root_pitch_mm);
    std::vector<BodyPart> const parts = mainCastParts(suit);
    SurfaceHit const root_hit =
        castOnto(parts, {right_mm, -k_root_cast_setback_mm, root_up_mm}, {0.0, 1.0, 0.0}, suit);
    SurfaceHit const knee_hit =
        castOnto(parts, {right_mm, -k_root_cast_setback_mm, knee_up_mm}, {0.0, 1.0, 0.0}, suit);
    V const root_normal{root_hit.normal[0], root_hit.normal[1], root_hit.normal[2]};
    V const knee_normal{knee_hit.normal[0], knee_hit.normal[1], knee_hit.normal[2]};
    FrameOffsetMm const point =
        roundedMm(V{root_hit.point[0], root_hit.point[1], root_hit.point[2]} -
                  (root_normal * k_root_sink_mm));
    FrameOffsetMm const knee =
        roundedMm(V{knee_hit.point[0], knee_hit.point[1], knee_hit.point[2]} +
                  (knee_normal * k_root_knee_stand_mm));
    V const tangent = unitOf(V{0.0, 0.0, -1.0} + (root_normal * k_root_lean));
    if (pod.side == ThrusterSide::k_right) {
        return ThrusterRoot{
            .bone = Bone::k_chest, .point = point, .tangent = tangent, .knee = knee};
    }
    return ThrusterRoot{.bone = Bone::k_chest,
                        .point = mirroredAcrossRight(point),
                        .tangent = V{-tangent.x, tangent.y, tangent.z},
                        .knee = mirroredAcrossRight(knee)};
}

/// \brief The rank of main pod `index` among the main pods of its side, by `|right|` then index.
std::size_t mainRank(std::span<ThrusterGeometry const> pods, std::size_t index) {
    double const own_right = std::fabs(plainMm(pods[index].center.right));
    std::size_t rank = 0;
    for (std::size_t other = 0; other < pods.size(); ++other) {
        if (!isMainThruster(pods[other].role) || pods[other].side != pods[index].side) continue;
        double const other_right = std::fabs(plainMm(pods[other].center.right));
        if (other_right < own_right || (other_right == own_right && other < index)) ++rank;
    }
    return rank;
}

/// \brief The root of `pod` from `hit`, both on the right of the body, mirrored back to `pod`'s
///   side: sunk, rounded, with the tangent `thrusterRoots` documents.
ThrusterRoot rootFromHit(ThrusterGeometry const& pod, SurfaceHit const& hit, V const& center,
                         Bone bone) {
    V const normal{hit.normal[0], hit.normal[1], hit.normal[2]};
    V const sunk = V{hit.point[0], hit.point[1], hit.point[2]} - (normal * k_root_sink_mm);
    FrameOffsetMm const point{.right = static_cast<int>(std::lround(sunk.x)) * mm,
                              .forward = static_cast<int>(std::lround(sunk.y)) * mm,
                              .up = static_cast<int>(std::lround(sunk.z)) * mm};
    V const nozzle =
        center + (k_thruster_idle_axis * (k_pod_outlet_depth_share * plainMm(pod.radius)));
    V const to_nozzle = unitOf(nozzle - plainMm(point));
    V const tangent = dot(normal, to_nozzle) >= 0.0 ? unitOf(normal + to_nozzle) : normal;
    if (pod.side == ThrusterSide::k_right) {
        return ThrusterRoot{.bone = bone, .point = point, .tangent = tangent};
    }
    return ThrusterRoot{.bone = bone,
                        .point = mirroredAcrossRight(point),
                        .tangent = V{-tangent.x, tangent.y, tangent.z}};
}

/// \brief The rank of pod `index` among the lower-back pods of its side, by `|right|` then index,
///   and how many there are.
std::array<std::size_t, 2> lowerBackRank(std::span<ThrusterGeometry const> pods,
                                         std::size_t index) {
    auto const on_side = [&](std::size_t other) {
        return isLowerBackPod(pods[other]) && pods[other].side == pods[index].side;
    };
    auto const further_in = [&](std::size_t other) {
        double const other_right = std::fabs(plainMm(pods[other].center.right));
        double const own_right = std::fabs(plainMm(pods[index].center.right));
        return other_right < own_right || (other_right == own_right && other < index);
    };
    std::size_t rank = 0;
    std::size_t count = 0;
    for (std::size_t other = 0; other < pods.size(); ++other) {
        if (!on_side(other)) continue;
        ++count;
        if (further_in(other)) ++rank;
    }
    return {rank, count};
}

/// \brief The root of pod `index` of `suit`.
ThrusterRoot rootOf(suit::SuitType suit, std::size_t index) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    ThrusterGeometry const& pod = pods[index];
    V const center{std::fabs(plainMm(pod.center.right)), plainMm(pod.center.forward),
                   plainMm(pod.center.up)};
    if (isMainThruster(pod.role)) return mainRoot(suit, pod, mainRank(pods, index));
    if (isLowerBackPod(pod)) {
        auto const [rank, count] = lowerBackRank(pods, index);
        return rootFromHit(pod, lowerBackHit(suit, rank, count, takesUpperRow(pods, index)), center,
                           Bone::k_pelvis);
    }
    if (pod.role == ThrusterRole::k_shoulder) {
        return rootFromHit(pod, shoulderHit(suit, center), center, Bone::k_chest);
    }
    return rootFromHit(pod, footHit(suit, center), center, thrusterBone(pod));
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
