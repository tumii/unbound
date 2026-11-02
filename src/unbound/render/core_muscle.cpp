#include "src/unbound/render/core_muscle.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `offset` as `(right, forward, up)` millimetres.
Point pointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

/// \brief The dot product.
double dot(Point const& a, Point const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }

/// \brief `a + s b`.
Point along(Point const& a, double s, Point const& b) {
    return {a[0] + (s * b[0]), a[1] + (s * b[1]), a[2] + (s * b[2])};
}

/// \brief `v` scaled to unit length.
/// \pre `v` is not zero.
Point unit(Point const& v) {
    double const length = std::sqrt(dot(v, v));
    return {v[0] / length, v[1] / length, v[2] / length};
}

/// \brief The cross product.
Point cross(Point const& a, Point const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}

/// \brief The smooth minimum `min(f, g) - max(k - |f - g|, 0)^2 / (4 k)`.
double smoothMin(double f, double g, double k) {
    double const h = std::max(k - std::fabs(f - g), 0.0);
    return std::min(f, g) - (h * h / (4.0 * k));
}

/// \brief A muscle resolved on a suit's host, body frame: apex `apex`, unit direction `dir`, the
///   ellipsoid's `center`, orthonormal `axes`, `radii` along them, and `height`, the host's `h` or
///   `r(s)` under the muscle.
struct PlacedMuscle {
    Point apex;
    Point dir;
    Point center;
    std::array<Point, 3> axes;
    Point radii;
    double height;
};

/// \brief `muscle` on limb host `host`, fullness `fullness` (`CoreMuscle`'s limb clause).
PlacedMuscle placeOnLimb(BodyPart const& host, CoreMuscle const& muscle, double fullness) {
    Point const a = pointOf(host.a);
    Point const b = pointOf(host.b);
    Point const axis{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    double const length = std::sqrt(dot(axis, axis));
    Point const u = unit(axis);
    double const s = muscle.position[0];
    double const r = mmOf(host.radius) + (s * (mmOf(host.end_radius) - mmOf(host.radius)));
    Point const raw{muscle.dir[0], muscle.dir[2], muscle.dir[1]};
    Point const d = unit(along(raw, -dot(raw, u), u));
    Point const apex = along(along(a, s * length, u), (1.0 + (fullness * muscle.bulge)) * r, d);
    double const depth = muscle.depth * r;
    return PlacedMuscle{.apex = apex,
                        .dir = d,
                        .center = along(apex, -depth, d),
                        .axes = {u, d, cross(u, d)},
                        .radii = {muscle.radii[0] * length, depth, muscle.radii[1] * r},
                        .height = r};
}

/// \brief `muscle` on box host `host`, fullness `fullness` (`CoreMuscle`'s box clause).
PlacedMuscle placeOnBox(BodyPart const& host, CoreMuscle const& muscle, double fullness) {
    bool const on_top = muscle.dir[1] > 0.0f;
    double const y_share = on_top ? 1.0 : muscle.position[1];
    double const top_share = (y_share + 1.0) / 2.0;
    auto const at_height = [&](MilliMeterI32 top, MilliMeterI32 tapered) {
        double const bottom = tapered > 0 * mm ? mmOf(tapered) : mmOf(top);
        return bottom + (top_share * (mmOf(top) - bottom));
    };
    double const hx = at_height(host.half_extents.right, host.taper_bottom_half_right);
    double const hz = at_height(host.half_extents.forward, host.taper_bottom_half_forward);
    double const hy = mmOf(host.half_extents.up);
    Point const d{muscle.dir[0], muscle.dir[2], muscle.dir[1]};
    double const z_share = on_top ? muscle.position[1] : d[1];
    Point const c = pointOf(host.a);
    Point const q{c[0] + (muscle.position[0] * hx), c[1] + (z_share * hz), c[2] + (y_share * hy)};
    double const h = on_top ? hy : hz;
    Point const apex = along(q, fullness * muscle.bulge * h, d);
    double const depth = muscle.depth * h;
    return PlacedMuscle{.apex = apex,
                        .dir = d,
                        .center = along(apex, -depth, d),
                        .axes = {Point{1.0, 0.0, 0.0}, Point{0.0, 1.0, 0.0}, Point{0.0, 0.0, 1.0}},
                        .radii = on_top ? Point{muscle.radii[0] * hx, muscle.radii[1] * hz, depth}
                                        : Point{muscle.radii[0] * hx, depth, muscle.radii[1] * hy},
                        .height = h};
}

/// \brief `muscle` on `suit`'s host at `part_index`.
PlacedMuscle placed(suit::SuitType suit, std::size_t part_index, CoreMuscle const& muscle) {
    BodyPart const host = anatomyHost(suit, part_index);
    double const fullness = k_core_muscle_fullness[static_cast<std::size_t>(suit)];
    return muscle.anchor == MuscleAnchor::k_limb ? placeOnLimb(host, muscle, fullness)
                                                 : placeOnBox(host, muscle, fullness);
}

/// \brief The value of `muscle`'s ellipsoid bound at `p`.
double ellipsoidOutsideMm(PlacedMuscle const& muscle, Point const& p) {
    Point const offset{p[0] - muscle.center[0], p[1] - muscle.center[1], p[2] - muscle.center[2]};
    double squared = 0.0;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const share = dot(offset, muscle.axes[axis]) / muscle.radii[axis];
        squared += share * share;
    }
    double const smallest = std::min({muscle.radii[0], muscle.radii[1], muscle.radii[2]});
    return (std::sqrt(squared) - 1.0) * smallest;
}

/// \brief A part's skin resolved once, so that meshing it asks the suit tables only here.
struct SkinSolid {
    BodyPart host;
    std::vector<PlacedMuscle> muscles;
};

/// \brief The skin of the right or centre part `part_index` of `suit`.
SkinSolid skinSolid(suit::SuitType suit, std::size_t part_index) {
    SkinSolid solid{.host = anatomyHost(suit, part_index), .muscles = {}};
    for (CoreMuscle const& muscle : k_core_muscles) {
        if (muscle.kind == solid.host.kind) {
            solid.muscles.push_back(placed(suit, part_index, muscle));
        }
    }
    return solid;
}

/// \brief `solid`'s `coreSkinOutsideMm` at `p`.
double skinOutsideMm(SkinSolid const& solid, Point const& p) {
    double const plain = bodyPartOutsideMm(solid.host, p[0], p[1], p[2]);
    if (solid.muscles.empty()) return plain;
    double muscle = ellipsoidOutsideMm(solid.muscles.front(), p);
    for (PlacedMuscle const& other : solid.muscles) {
        muscle = std::min(muscle, ellipsoidOutsideMm(other, p));
    }
    return smoothMin(plain, muscle, k_core_muscle_blend_mm);
}

/// \brief The index in `suitCoreBody(suit)` of the centre or right part of `kind`.
/// \pre `suit` has such a part.
std::size_t centreOrRightIndex(suit::SuitType suit, BodyPartKind kind) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    auto const part = std::ranges::find_if(body, [&](BodyPart const& candidate) {
        return candidate.kind == kind && candidate.side != BodySide::k_left;
    });
    return static_cast<std::size_t>(part - body.begin());
}

/// \brief The right twin of left part `part_index`; any other part itself.
std::size_t skinPartIndex(suit::SuitType suit, std::size_t part_index) {
    BodyPart const& part = suitCoreBody(suit)[part_index];
    return part.side == BodySide::k_left ? centreOrRightIndex(suit, part.kind) : part_index;
}

/// \brief The axis-aligned bounds of capsule or box `part`, `(right, forward, up)` mm: the low
///   corner, then the high corner.
std::array<Point, 2> boundsOf(BodyPart const& part) {
    Point const a = pointOf(part.a);
    if (part.shape == BodyPartShape::k_box) {
        Point half = pointOf(part.half_extents);
        half[0] = std::max(half[0], mmOf(part.taper_bottom_half_right));
        half[1] = std::max(half[1], mmOf(part.taper_bottom_half_forward));
        return {along(a, -1.0, half), along(a, 1.0, half)};
    }
    Point const b = pointOf(part.b);
    double const ra = mmOf(part.radius);
    double const rb = mmOf(part.end_radius);
    std::array<Point, 2> bounds{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds[0][axis] = std::min(a[axis] - ra, b[axis] - rb);
        bounds[1][axis] = std::max(a[axis] + ra, b[axis] + rb);
    }
    return bounds;
}

}  // namespace

std::pair<std::array<double, 3>, std::array<double, 3>> coreMuscleApex(suit::SuitType suit,
                                                                       std::size_t part_index,
                                                                       CoreMuscle const& muscle) {
    PlacedMuscle const place = placed(suit, part_index, muscle);
    return {place.apex, place.dir};
}

double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right, double forward,
                         double up) {
    std::size_t const source = skinPartIndex(suit, part_index);
    return skinOutsideMm(skinSolid(suit, source),
                         {source == part_index ? right : -right, forward, up});
}

float coreMuscleReachMm(suit::SuitType suit, BodyPartKind kind) {
    double const fullness = k_core_muscle_fullness[static_cast<std::size_t>(suit)];
    double reach = 0.0;
    for (CoreMuscle const& muscle : k_core_muscles) {
        if (muscle.kind != kind) continue;
        double const height = placed(suit, centreOrRightIndex(suit, kind), muscle).height;
        reach = std::max(reach, fullness * muscle.bulge * height);
    }
    return reach > 0.0 ? static_cast<float>(reach + (k_core_muscle_blend_mm / 4.0)) : 0.0f;
}

EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, std::size_t part_index) {
    BodyPart const& drawn = suitBody(suit)[part_index];
    Point const joint =
        pointOf(suitSkeleton(suit).joint[toUnderlying(bodyPartBones(drawn.kind, drawn.side).bone)]);
    double const cell = undersuitCellMm(suit, part_index);
    double const margin = static_cast<double>(coreMuscleReachMm(suit, drawn.kind)) + (2.0 * cell);
    std::array<Point, 2> const bounds = boundsOf(drawn);
    Point const low{bounds[0][0] - joint[0], bounds[0][2] - joint[2], bounds[0][1] - joint[1]};
    Point const high{bounds[1][0] - joint[0], bounds[1][2] - joint[2], bounds[1][1] - joint[1]};
    SurfaceNetsGrid grid{.min_mm = {}, .cell_mm = cell, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const extent = high[axis] - low[axis] + (2.0 * margin);
        grid.cells[axis] = static_cast<int>(std::ceil(extent / cell));
        grid.min_mm[axis] = ((low[axis] + high[axis]) * 0.5) - (0.5 * cell * grid.cells[axis]);
    }
    std::size_t const source = skinPartIndex(suit, part_index);
    double const sign = source == part_index ? 1.0 : -1.0;
    SkinSolid const solid = skinSolid(suit, source);
    auto const outside = [&](std::array<double, 3> const& local) {
        return skinOutsideMm(
            solid, {sign * (local[0] + joint[0]), local[2] + joint[1], local[1] + joint[2]});
    };
    return buildSurfaceNets(outside, grid, MeshTone::k_undersuit);
}

}  // namespace unbound::render3d
