/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/body_overlap.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace {

/// \brief Lattice points at or below which a region is tested point by point.
constexpr std::int64_t k_enumerate_points = 64;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief One posed part ready to evaluate: its rest solid, its bone's rest joint and the posed
///   bone frame (mm).
struct PlacedSolid {
    BodyPart rest;
    std::array<double, 3> joint;
    Vec3<double> origin;
    Vec3<double> right;
    Vec3<double> forward;
    Vec3<double> up;
};

/// \brief `posedBodyPartOutsideMm` of `solid` at world point `p` (mm).
double outsideOf(PlacedSolid const& solid, Vec3<double> const& p) {
    Vec3<double> const rel = p - solid.origin;
    return bodyPartOutsideMm(solid.rest, solid.joint[0] + dot(rel, solid.right),
                             solid.joint[1] + dot(rel, solid.forward),
                             solid.joint[2] + dot(rel, solid.up));
}

/// \brief An axis-aligned box in the body frame (mm).
struct RestBounds {
    std::array<double, 3> low;
    std::array<double, 3> high;
};

/// \brief The axis-aligned rest bounds of `part`'s solid (body frame, mm).
RestBounds restBounds(BodyPart const& part) {
    std::array<double, 3> const a{mmOf(part.a.right), mmOf(part.a.forward), mmOf(part.a.up)};
    auto const about = [](std::array<double, 3> const& c, std::array<double, 3> const& h) {
        return RestBounds{{c[0] - h[0], c[1] - h[1], c[2] - h[2]},
                          {c[0] + h[0], c[1] + h[1], c[2] + h[2]}};
    };
    double const radius = mmOf(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return about(a, {radius, radius, radius});
        case BodyPartShape::k_ellipsoid:
            return about(a, {mmOf(part.half_extents.right), mmOf(part.half_extents.forward),
                             mmOf(part.half_extents.up)});
        case BodyPartShape::k_capsule: {
            double const reach = std::max(radius, mmOf(part.end_radius));
            std::array<double, 3> const b{mmOf(part.b.right), mmOf(part.b.forward),
                                          mmOf(part.b.up)};
            RestBounds bounds{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                bounds.low[axis] = std::min(a[axis], b[axis]) - reach;
                bounds.high[axis] = std::max(a[axis], b[axis]) + reach;
            }
            return bounds;
        }
        case BodyPartShape::k_box:
            return about(
                a, {std::max(mmOf(part.half_extents.right), mmOf(part.taper_bottom_half_right)),
                    std::max(mmOf(part.half_extents.forward), mmOf(part.taper_bottom_half_forward)),
                    mmOf(part.half_extents.up)});
    }
    return about(a, {radius, radius, radius});
}

/// \brief A world axis-aligned box (mm).
struct WorldBounds {
    Vec3<double> low;
    Vec3<double> high;
};

/// \brief The world bounds of `solid`: its rest bounds' eight corners carried by its frame.
WorldBounds worldBounds(PlacedSolid const& solid) {
    RestBounds const rest = restBounds(solid.rest);
    WorldBounds world{{1e300, 1e300, 1e300}, {-1e300, -1e300, -1e300}};
    for (int corner = 0; corner < 8; ++corner) {
        double const r = ((corner & 1) != 0 ? rest.high[0] : rest.low[0]) - solid.joint[0];
        double const f = ((corner & 2) != 0 ? rest.high[1] : rest.low[1]) - solid.joint[1];
        double const u = ((corner & 4) != 0 ? rest.high[2] : rest.low[2]) - solid.joint[2];
        Vec3<double> const p = solid.origin + solid.right * r + solid.forward * f + solid.up * u;
        world.low = {std::min(world.low.x, p.x), std::min(world.low.y, p.y),
                     std::min(world.low.z, p.z)};
        world.high = {std::max(world.high.x, p.x), std::max(world.high.y, p.y),
                      std::max(world.high.z, p.z)};
    }
    return world;
}

/// \brief An inclusive box of lattice indices.
struct LatticeBox {
    std::array<std::int64_t, 3> low;
    std::array<std::int64_t, 3> high;
};

/// \brief What one pair's search found: whether a shared lattice point exists, and the deepest.
struct PairSearch {
    bool found = false;
    double depth = 0.0;
};

/// \brief Searches `box` for lattice points strictly inside both `first` and `second`, folding
///   each into `*result` (sets `found`, raises `depth` to the deepest point seen).
/// \pre `result` non-null.
void searchPair(PlacedSolid const& first, PlacedSolid const& second, LatticeBox const& box,
                double lattice_mm, PairSearch* result) {
    std::array<std::int64_t, 3> span{};
    std::int64_t count = 1;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        span[axis] = box.high[axis] - box.low[axis];
        count *= span[axis] + 1;
    }
    auto const point_at = [lattice_mm](double i, double j, double k) {
        return Vec3<double>{lattice_mm * i, lattice_mm * j, lattice_mm * k};
    };
    if (count <= k_enumerate_points) {
        for (std::int64_t i = box.low[0]; i <= box.high[0]; ++i) {
            for (std::int64_t j = box.low[1]; j <= box.high[1]; ++j) {
                for (std::int64_t k = box.low[2]; k <= box.high[2]; ++k) {
                    Vec3<double> const p = point_at(static_cast<double>(i), static_cast<double>(j),
                                                    static_cast<double>(k));
                    double const out_first = outsideOf(first, p);
                    if (!(out_first < 0.0)) continue;
                    double const out_second = outsideOf(second, p);
                    if (!(out_second < 0.0)) continue;
                    double const depth = std::min(-out_first, -out_second);
                    if (!result->found || depth > result->depth) result->depth = depth;
                    result->found = true;
                }
            }
        }
        return;
    }
    Vec3<double> const centre = point_at(0.5 * static_cast<double>(box.low[0] + box.high[0]),
                                         0.5 * static_cast<double>(box.low[1] + box.high[1]),
                                         0.5 * static_cast<double>(box.low[2] + box.high[2]));
    double const half_diagonal =
        0.5 * lattice_mm *
        std::sqrt(
            static_cast<double>((span[0] * span[0]) + (span[1] * span[1]) + (span[2] * span[2])));
    if (outsideOf(first, centre) > half_diagonal) return;
    if (outsideOf(second, centre) > half_diagonal) return;
    std::size_t const axis =
        static_cast<std::size_t>(std::max_element(span.begin(), span.end()) - span.begin());
    std::int64_t const split = box.low[axis] + (span[axis] / 2);
    LatticeBox lower = box;
    LatticeBox upper = box;
    lower.high[axis] = split;
    upper.low[axis] = split + 1;
    searchPair(first, second, lower, lattice_mm, result);
    searchPair(first, second, upper, lattice_mm, result);
}

}  // namespace

std::vector<PartOverlap> bodySelfOverlaps(PlayerState const& state, SkeletonPose const& pose,
                                          BodyLayer layer, double lattice_mm) {
    BodyPartPoses const poses = bodyPartPosesOn(state, pose, layer);
    std::span<BodyPart const> const body = layer == BodyLayer::k_core
                                               ? suitCoreBody(state.spawn.suit_type)
                                               : suitBody(state.spawn.suit_type);
    Skeleton const& skeleton = suitSkeleton(state.spawn.suit_type);
    std::vector<PlacedSolid> solids;
    std::vector<WorldBounds> bounds;
    solids.reserve(poses.count);
    bounds.reserve(poses.count);
    for (std::size_t i = 0; i < poses.count; ++i) {
        BodyPartPose const& placed = poses.parts[i];
        BodyPart const& rest = body[placed.index];
        FrameOffsetMm const joint =
            skeleton.joint[toUnderlying(bodyPartBones(rest.kind, rest.side).bone)];
        solids.push_back(
            PlacedSolid{.rest = rest,
                        .joint = {mmOf(joint.right), mmOf(joint.forward), mmOf(joint.up)},
                        .origin = {placed.frame_origin.x.numerical_value_in(mm),
                                   placed.frame_origin.y.numerical_value_in(mm),
                                   placed.frame_origin.z.numerical_value_in(mm)},
                        .right = placed.frame_right,
                        .forward = placed.frame_forward,
                        .up = placed.frame_up});
        bounds.push_back(worldBounds(solids.back()));
    }
    std::vector<PartOverlap> overlaps;
    for (std::size_t first = 0; first < solids.size(); ++first) {
        BodyPart const& a = solids[first].rest;
        if (a.kind == BodyPartKind::k_backpack) continue;
        for (std::size_t second = first + 1; second < solids.size(); ++second) {
            BodyPart const& b = solids[second].rest;
            if (b.kind == BodyPartKind::k_backpack) continue;
            if (partsAdjacent(a.kind, a.side, b.kind, b.side)) continue;
            Vec3<double> const low{std::max(bounds[first].low.x, bounds[second].low.x),
                                   std::max(bounds[first].low.y, bounds[second].low.y),
                                   std::max(bounds[first].low.z, bounds[second].low.z)};
            Vec3<double> const high{std::min(bounds[first].high.x, bounds[second].high.x),
                                    std::min(bounds[first].high.y, bounds[second].high.y),
                                    std::min(bounds[first].high.z, bounds[second].high.z)};
            LatticeBox const box{{static_cast<std::int64_t>(std::ceil(low.x / lattice_mm)),
                                  static_cast<std::int64_t>(std::ceil(low.y / lattice_mm)),
                                  static_cast<std::int64_t>(std::ceil(low.z / lattice_mm))},
                                 {static_cast<std::int64_t>(std::floor(high.x / lattice_mm)),
                                  static_cast<std::int64_t>(std::floor(high.y / lattice_mm)),
                                  static_cast<std::int64_t>(std::floor(high.z / lattice_mm))}};
            if (box.low[0] > box.high[0] || box.low[1] > box.high[1] || box.low[2] > box.high[2]) {
                continue;
            }
            PairSearch result;
            searchPair(solids[first], solids[second], box, lattice_mm, &result);
            if (result.found) overlaps.push_back({first, second, result.depth});
        }
    }
    return overlaps;
}

}  // namespace unbound
