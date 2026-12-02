/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/thruster_root.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

/// \brief The step (mm) of the shoulder and waist roots' walks along a line.
constexpr double k_root_walk_step_mm = 0.25;

/// \brief `value` as plain millimetres.
double plainMm(MilliMeterI32 value) { return value.numerical_value_in(mm); }

/// \brief `offset` as a plain vector `(right, forward, up)` of millimetres.
V plainMm(FrameOffsetMm const& offset) {
    return {plainMm(offset.right), plainMm(offset.forward), plainMm(offset.up)};
}

/// \brief `v` scaled to unit length.
/// \pre `v` non-zero.
V unitOf(V const& v) { return v / std::sqrt(dot(v, v)); }

/// \brief `spineRidgeOutsideMm` of `suit` at `p`, inset 0.
double ridgeOutsideMm(suit::SuitType suit, V const& p) {
    return render3d::spineRidgeOutsideMm(suit, p.x, p.y, p.z, 0.0);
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
                        .arrival_reach_mm = root.arrival_reach_mm,
                        .arrival_reach_long_mm = root.arrival_reach_long_mm};
}

/// \brief The lean tangent of a root at `point` with outward normal `normal`, for the
///   right twin of `pod` centred at `center`, as `thrusterRoots` documents.
V leanTangent(ThrusterGeometry const& pod, V const& normal, FrameOffsetMm const& point,
              V const& center) {
    V const nozzle =
        center + (k_thruster_idle_axis * (k_pod_outlet_depth_share * plainMm(pod.radius)));
    V const to_nozzle = unitOf(nozzle - plainMm(point));
    return dot(normal, to_nozzle) >= 0.0 ? unitOf(normal + to_nozzle) : normal;
}

/// \brief The root of shoulder pod `pod` of `suit` with right twin centre `center`, as
///   `thrusterRoots` documents: a little below the ridge's top corner, mirrored to `pod`'s side.
ThrusterRoot shoulderRoot(suit::SuitType suit, ThrusterGeometry const& pod, V const& center) {
    std::array<double, 3> const corner = render3d::spineShoulderArm(suit).corner;
    V const start{corner[0], corner[1], corner[2] - k_shoulder_root_drop_mm};
    V const axis = unitOf(center - start);
    double s = 0.0;
    while (ridgeOutsideMm(suit, start + (axis * s)) < 0.0) s += k_root_walk_step_mm;
    V const exit = start + (axis * s);
    return onSideOf(pod, ThrusterRoot{.bone = Bone::k_chest,
                                      .point = roundedMm(exit - (axis * k_root_sink_mm)),
                                      .tangent = axis});
}

/// \brief The height (mm) midway between the highest box corner of every solid of the
///   `k_small`-carrier stows of `armLayoutStowsAt(suit, F)` and the lowest of every other stow's.
double stowGapUpMm(suit::SuitType suit) {
    double small_top = -std::numeric_limits<double>::infinity();
    double other_bottom = std::numeric_limits<double>::infinity();
    for (ArmLayoutStow const& stow : armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)) {
        for (std::size_t index = 0; index < stow.solid_count; ++index) {
            WeaponBoxPose const& box = stow.solids[index];
            for (int const sr : {-1, 1}) {
                for (int const su : {-1, 1}) {
                    for (int const sf : {-1, 1}) {
                        double const up =
                            box.center.z.numerical_value_in(mm) +
                            (box.right.z * sr * box.half_extents.x.numerical_value_in(mm)) +
                            (box.up.z * su * box.half_extents.y.numerical_value_in(mm)) +
                            (box.forward.z * sf * box.half_extents.z.numerical_value_in(mm));
                        if (stow.carrier == weapon::WeaponCategoryType::k_small) {
                            small_top = std::max(small_top, up);
                        } else {
                            other_bottom = std::min(other_bottom, up);
                        }
                    }
                }
            }
        }
    }
    return (small_top + other_bottom) / 2.0;
}

/// \brief The root of waist pod `pod` of `suit` with right twin centre `center`, as
///   `thrusterRoots` documents: on the ridge's flank between the stow rows, mirrored to `pod`'s
///   side.
ThrusterRoot waistRoot(suit::SuitType suit, ThrusterGeometry const& pod, V const& center) {
    V hit{center.x, center.y + k_thruster_stalk_radius_mm, stowGapUpMm(suit)};
    while (ridgeOutsideMm(suit, hit) >= 0.0) hit.x -= k_root_walk_step_mm;
    V const out{1.0, 0.0, 0.0};
    return onSideOf(pod, ThrusterRoot{.bone = Bone::k_chest,
                                      .point = roundedMm(hit - (out * k_root_sink_mm)),
                                      .tangent = out,
                                      .arrival_reach_mm = k_root_arrival_reach_mm,
                                      .arrival_reach_long_mm = k_root_arrival_reach_mm});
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
        pod,
        ThrusterRoot{.bone = Bone::k_chest,
                     .point = point,
                     .tangent = inner ? leanTangent(pod, normal, point, center) : normal,
                     .arrival_reach_mm = k_root_arrival_reach_mm,
                     .arrival_reach_long_mm = k_root_arrival_reach_long_mm[toUnderlying(suit)]});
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
                                      .tangent = unitOf(center - plainMm(point))});
}

/// \brief The root of pod `index` of `suit`.
ThrusterRoot rootOf(suit::SuitType suit, std::size_t index) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    ThrusterGeometry const& pod = pods[index];
    V const center{std::fabs(plainMm(pod.center.right)), plainMm(pod.center.forward),
                   plainMm(pod.center.up)};
    if (isMainThruster(pod.role)) return mainRoot(suit, pods, pod, center);
    if (pod.role == ThrusterRole::k_waist) return waistRoot(suit, pod, center);
    if (pod.role == ThrusterRole::k_shoulder) return shoulderRoot(suit, pod, center);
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
