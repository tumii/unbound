/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/arm_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/plate_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound::render3d {
namespace {

/// \brief The core radius as a share of the arm radius.
constexpr double k_core_share = 3.0 / 5.0;
/// \brief The sleeve's end radius as a share of the arm radius.
constexpr double k_sleeve_end_share = 3.0 / 4.0;
/// \brief The sleeve's thick (shoulder-side) radius as a share of the arm radius.
constexpr double k_sleeve_start_share = 1.0;
/// \brief The sleeve's slim (effector-side) radius as a share of the arm radius.
constexpr double k_sleeve_tip_share = 17.0 / 20.0;
/// \brief The lip band radius as a share of the arm radius.
constexpr double k_lip_share = 39.0 / 50.0;
/// \brief The chamfer of a block as a share of its smallest half extent.
constexpr double k_chamfer_share = 1.0 / 3.0;
/// \brief The polar angle (rad) of a ball's end rings from its poles.
constexpr double k_ball_pole_rad = 1e-3;

/// \brief `v` in millimetres as a double.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief A circle of `radius` at height `z` on the `z` axis.
LoftRing zRing(double z, double radius) {
    auto const rf = static_cast<float>(radius);
    return LoftRing{.center = {0.0f, 0.0f, static_cast<float>(z)},
                    .axis_a = {rf, 0.0f, 0.0f},
                    .axis_b = {0.0f, rf, 0.0f}};
}

/// \brief A smooth loft through the circles `(z, radius)` of `profile`, every vertex `tone`,
///   `loftSegments` points per ring at `quality`.
EntityMeshData zLoft(std::vector<std::array<double, 2>> const& profile, MeshTone tone,
                     render::MeshQuality quality) {
    std::vector<LoftRing> rings;
    rings.reserve(profile.size());
    for (std::array<double, 2> const& p : profile) rings.push_back(zRing(p[0], p[1]));
    return buildLoft(rings, loftSegments(rings, quality), tone);
}

/// \brief Whether `a` and `b` are within `k_arm_mesh_match_mm` on every axis.
bool sameBlock(std::array<double, 3> const& a, std::array<double, 3> const& b) {
    for (std::size_t i = 0; i < 3; ++i) {
        if (std::fabs(a[i] - b[i]) > k_arm_mesh_match_mm) return false;
    }
    return true;
}

/// \brief Whether `suit` has a large carrier arm.
bool hasLargeArm(suit::SuitType suit) {
    return suitGeometry(suit).carriers.large_arm.segment_count > 0;
}

/// \brief The finger segment block of `g`: `(half_width, half_thickness, segment_length / 2)`.
std::array<double, 3> fingerBlock(GripperGeometry const& g) {
    return {mmOf(g.half_width), mmOf(g.half_thickness), mmOf(g.segment_length) / 2.0};
}

/// \brief `half` in the weapon-box axis order `(right, up, forward)`.
std::array<double, 3> boxOrder(FrameOffsetMm const& half) {
    return {mmOf(half.right), mmOf(half.up), mmOf(half.forward)};
}

/// \brief The face `corners`, reordered counter-clockwise seen from outside a convex solid about
///   the origin.
FacetedFace outwardFace(std::vector<std::array<double, 3>> const& corners, MeshTone tone) {
    std::array<double, 3> normal{};
    std::array<double, 3> centroid{};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        std::array<double, 3> const& a = corners[i];
        std::array<double, 3> const& b = corners[(i + 1) % corners.size()];
        normal[0] += (a[1] - b[1]) * (a[2] + b[2]);
        normal[1] += (a[2] - b[2]) * (a[0] + b[0]);
        normal[2] += (a[0] - b[0]) * (a[1] + b[1]);
        for (std::size_t k = 0; k < 3; ++k) centroid[k] += a[k];
    }
    double const facing =
        (normal[0] * centroid[0]) + (normal[1] * centroid[1]) + (normal[2] * centroid[2]);
    FacetedFace face{.corners = {}, .tone = tone};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        std::array<double, 3> const& c =
            facing >= 0.0 ? corners[i] : corners[corners.size() - 1 - i];
        face.corners.push_back(
            {static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2])});
    }
    return face;
}

/// \brief The point with `value[axis[k]] = coordinate[k]`.
std::array<double, 3> onAxes(std::array<std::size_t, 3> const& axis,
                             std::array<double, 3> const& coordinate) {
    std::array<double, 3> p{};
    for (std::size_t k = 0; k < 3; ++k) p[axis[k]] = coordinate[k];
    return p;
}

}  // namespace

EntityMeshData buildArmSegmentMesh(double length_mm, double radius_mm,
                                   render::MeshQuality quality) {
    double const r = radius_mm;
    double const j = r * k_arm_elbow_joint_radius_scale;
    double const z_a = j;
    double const z_b = length_mm - j;
    EntityMeshData mesh = zLoft({{0.0, r * k_core_share}, {length_mm, r * k_core_share}},
                                MeshTone::k_undersuit, quality);
    if (z_b - z_a < r) return mesh;
    double const c = std::min(r / 4.0, (z_b - z_a) / 4.0);
    appendMesh(mesh, zLoft({{z_a, r * k_sleeve_end_share},
                            {z_a + c, r * k_sleeve_start_share},
                            {z_b - c, r * k_sleeve_tip_share},
                            {z_b, r * k_sleeve_end_share}},
                           MeshTone::k_primary, quality));
    appendMesh(mesh, zLoft({{z_a - k_arm_lip_mm, r * k_lip_share}, {z_a, r * k_lip_share}},
                           MeshTone::k_emissive, quality));
    appendMesh(mesh, zLoft({{z_b, r * k_lip_share}, {z_b + k_arm_lip_mm, r * k_lip_share}},
                           MeshTone::k_emissive, quality));
    return mesh;
}

EntityMeshData buildArmBallMesh(double radius_mm, render::MeshQuality quality) {
    int const bands = render::bandsOverArc(radius_mm, std::numbers::pi, quality);
    std::vector<LoftRing> rings;
    rings.reserve(static_cast<std::size_t>(bands) + 1);
    for (int i = 0; i <= bands; ++i) {
        double const polar = k_ball_pole_rad + ((std::numbers::pi - (2.0 * k_ball_pole_rad)) * i /
                                                static_cast<double>(bands));
        auto const ring = static_cast<float>(radius_mm * std::sin(polar));
        rings.push_back(
            LoftRing{.center = {0.0f, 0.0f, static_cast<float>(-radius_mm * std::cos(polar))},
                     .axis_a = {ring, 0.0f, 0.0f},
                     .axis_b = {0.0f, ring, 0.0f}});
    }
    return buildLoft(rings, render::segmentsAround(radius_mm, quality), MeshTone::k_undersuit);
}

EntityMeshData buildChamferedBoxMesh(std::array<double, 3> const& half_mm, double chamfer_mm,
                                     MeshTone tone) {
    double const e = chamfer_mm;
    std::array<double, 3> inner{};
    for (std::size_t k = 0; k < 3; ++k) inner[k] = half_mm[k] - e;
    std::vector<FacetedFace> faces;
    faces.reserve(26);
    for (std::size_t u = 0; u < 3; ++u) {
        std::size_t const v = (u + 1) % 3;
        std::size_t const w = (u + 2) % 3;
        std::array<std::size_t, 3> const axis{u, v, w};
        for (double const su : {1.0, -1.0}) {
            faces.push_back(outwardFace({onAxes(axis, {su * half_mm[u], -inner[v], -inner[w]}),
                                         onAxes(axis, {su * half_mm[u], inner[v], -inner[w]}),
                                         onAxes(axis, {su * half_mm[u], inner[v], inner[w]}),
                                         onAxes(axis, {su * half_mm[u], -inner[v], inner[w]})},
                                        tone));
        }
    }
    for (std::size_t w = 0; w < 3; ++w) {
        std::size_t const u = (w + 1) % 3;
        std::size_t const v = (w + 2) % 3;
        std::array<std::size_t, 3> const axis{u, v, w};
        for (double const su : {1.0, -1.0}) {
            for (double const sv : {1.0, -1.0}) {
                faces.push_back(
                    outwardFace({onAxes(axis, {su * half_mm[u], sv * inner[v], -inner[w]}),
                                 onAxes(axis, {su * half_mm[u], sv * inner[v], inner[w]}),
                                 onAxes(axis, {su * inner[u], sv * half_mm[v], inner[w]}),
                                 onAxes(axis, {su * inner[u], sv * half_mm[v], -inner[w]})},
                                tone));
            }
        }
    }
    for (double const sx : {1.0, -1.0}) {
        for (double const sy : {1.0, -1.0}) {
            for (double const sz : {1.0, -1.0}) {
                faces.push_back(outwardFace({{sx * half_mm[0], sy * inner[1], sz * inner[2]},
                                             {sx * inner[0], sy * half_mm[1], sz * inner[2]},
                                             {sx * inner[0], sy * inner[1], sz * half_mm[2]}},
                                            tone));
            }
        }
    }
    return buildFacetedSolid(faces);
}

std::vector<double> armSegmentDrawnLengthsMm(suit::SuitType suit) {
    SuitGeometry const& g = suitGeometry(suit);
    std::vector<double> lengths;
    for (MilliMeterI32 const length : g.arm.segment_lengths) lengths.push_back(mmOf(length));
    std::vector<double> offsets{0.0, mmOf(utilityGripper(suit).grasp_offset)};
    if (hasLargeArm(suit)) {
        lengths.push_back(mmOf(g.carriers.large_arm.segment_length));
        offsets.push_back(mmOf(largeCarrierGripper(suit).grasp_offset));
    }
    std::vector<double> candidates;
    for (double const length : lengths) {
        for (double const offset : offsets) candidates.push_back(length - offset);
    }
    std::ranges::sort(candidates);
    std::vector<double> drawn;
    for (double const candidate : candidates) {
        if (candidate <= 0.0) continue;
        if (!drawn.empty() && candidate - drawn.back() <= k_arm_mesh_match_mm) continue;
        drawn.push_back(candidate);
    }
    return drawn;
}

ArmMeshSet armMeshSet(suit::SuitType suit, render::MeshQuality quality) {
    double const r = mmOf(suitGeometry(suit).arm.segment_radius);
    bool const large = hasLargeArm(suit);
    RailClawGeometry const claw =
        railClaw(suitGeometry(suit).arm.segment_radius, k_weapon_rail_half_section);
    ArmMeshSet set;
    for (double const length : armSegmentDrawnLengthsMm(suit)) {
        set.segments.push_back(
            {.length_mm = length, .mesh = buildArmSegmentMesh(length, r, quality)});
    }
    std::vector<double> radii{r * k_arm_elbow_joint_radius_scale,
                              mmOf(utilityGripper(suit).hub_radius), mmOf(claw.hub_radius)};
    if (large) {
        radii.push_back(mmOf(largeCarrierGripper(suit).hub_radius));
    }
    for (double const radius : radii) {
        bool const seen = std::ranges::any_of(set.balls, [&](ArmBallMesh const& b) {
            return std::fabs(b.radius_mm - radius) <= k_arm_mesh_match_mm;
        });
        if (!seen)
            set.balls.push_back({.radius_mm = radius, .mesh = buildArmBallMesh(radius, quality)});
    }
    std::vector<std::array<double, 3>> halves{fingerBlock(utilityGripper(suit))};
    if (large) {
        halves.push_back(fingerBlock(largeCarrierGripper(suit)));
    }
    halves.push_back(boxOrder(claw.saddle_half));
    halves.push_back(boxOrder(claw.jaw_half));
    for (std::array<double, 3> const& half : halves) {
        bool const seen = std::ranges::any_of(
            set.blocks, [&](ArmBlockMesh const& b) { return sameBlock(b.half_mm, half); });
        if (seen) continue;
        double const chamfer = std::ranges::min(half) * k_chamfer_share;
        set.blocks.push_back(
            {.half_mm = half, .mesh = buildChamferedBoxMesh(half, chamfer, MeshTone::k_primary)});
    }
    return set;
}

}  // namespace unbound::render3d
