/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/core_muscle.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "src/unbound/render/spine_foot.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

/// \brief How far (mm) the blends can carry the skin past the muscles.
constexpr double k_skin_margin_mm = (k_core_muscle_blend_mm / 4.0) + (k_core_muscle_union_mm / 2.0);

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
    bool const on_side = muscle.dir[0] != 0.0f;
    double const y_share = on_top ? 1.0 : muscle.position[on_side ? 0 : 1];
    double const top_share = (y_share + 1.0) / 2.0;
    auto const at_height = [&](MilliMeterI32 top, MilliMeterI32 tapered) {
        double const bottom = tapered > 0 * mm ? mmOf(tapered) : mmOf(top);
        return bottom + (top_share * (mmOf(top) - bottom));
    };
    double const hx = at_height(host.half_extents.right, host.taper_bottom_half_right);
    double const hz = at_height(host.half_extents.forward, host.taper_bottom_half_forward);
    double const hy = mmOf(host.half_extents.up);
    Point const d{muscle.dir[0], muscle.dir[2], muscle.dir[1]};
    double const x_share = on_side ? d[0] : muscle.position[0];
    double const z_share = on_top || on_side ? muscle.position[1] : d[1];
    Point const c = pointOf(host.a);
    Point const q{c[0] + (x_share * hx), c[1] + (z_share * hz), c[2] + (y_share * hy)};
    double const h = on_top ? hy : (on_side ? hx : hz);
    Point face_radii{muscle.radii[0] * hx, muscle.depth * h, muscle.radii[1] * hy};
    if (on_top) face_radii = {muscle.radii[0] * hx, muscle.radii[1] * hz, muscle.depth * h};
    if (on_side) face_radii = {muscle.depth * h, muscle.radii[1] * hz, muscle.radii[0] * hy};
    Point const apex = along(q, fullness * muscle.bulge * h, d);
    double const depth = muscle.depth * h;
    return PlacedMuscle{.apex = apex,
                        .dir = d,
                        .center = along(apex, -depth, d),
                        .axes = {Point{1.0, 0.0, 0.0}, Point{0.0, 1.0, 0.0}, Point{0.0, 0.0, 1.0}},
                        .radii = face_radii,
                        .height = h};
}

/// \brief `muscle` on the host at `part_index` of `suit`'s body of `gender`.
PlacedMuscle placed(suit::SuitType suit, Gender gender, std::size_t part_index,
                    CoreMuscle const& muscle) {
    BodyPart const host = anatomyHost(suit, gender, part_index);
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

/// \brief An end plane: through `point`, `normal` unit and pointing out of the part.
struct EndPlane {
    Point point;
    Point normal;
};

/// \brief A part's skin resolved once, so that meshing it asks the suit tables only here.
/// \detail `suit` and `gender` are the skin's body; `carries_ridge` that the part unites the spine
///   ridge; `carries_bust` that it unites `breast` (`bustForm(suit)`) by `bust_blend_mm`
///   (`bustBlendMm(suit)`), the female chest.
struct SkinSolid {
    suit::SuitType suit;
    Gender gender;
    bool carries_ridge;
    bool carries_bust;
    EggForm breast;
    double bust_blend_mm;
    BodyPart host;
    std::vector<PlacedMuscle> muscles;
    std::vector<EndPlane> ends;
};

/// \brief The end planes that hold `host`'s muscles back (`coreSkinOutsideMm`).
std::vector<EndPlane> endPlanes(BodyPart const& host) {
    Point const a = pointOf(host.a);
    if (host.kind == BodyPartKind::k_abdomen) {
        return {EndPlane{{a[0], a[1], a[2] - mmOf(host.half_extents.up)}, {0.0, 0.0, -1.0}}};
    }
    bool const far_end = host.kind == BodyPartKind::k_upper_arm ||
                         host.kind == BodyPartKind::k_forearm ||
                         host.kind == BodyPartKind::k_thigh || host.kind == BodyPartKind::k_shin;
    if (!far_end) return {};
    Point const b = pointOf(host.b);
    Point const u = unit({b[0] - a[0], b[1] - a[1], b[2] - a[2]});
    std::vector<EndPlane> ends{EndPlane{b, u}};
    if (host.kind == BodyPartKind::k_forearm || host.kind == BodyPartKind::k_shin) {
        ends.push_back(EndPlane{a, {-u[0], -u[1], -u[2]}});
    }
    return ends;
}

/// \brief Whether the female skin keeps `muscle`: no `k_pelvis` row (the female seat takes the
///   glutes' and hip masses' place) and no `k_chest` row facing forward (the pectorals: the
///   breasts take their place).
bool femaleKeeps(CoreMuscle const& muscle) {
    if (muscle.kind == BodyPartKind::k_pelvis) return false;
    return muscle.kind != BodyPartKind::k_chest || muscle.dir[2] <= 0.5f;
}

/// \brief The skin of the right or centre part `part_index` of `suit`'s body of `gender`.
SkinSolid skinSolid(suit::SuitType suit, Gender gender, std::size_t part_index) {
    SkinSolid solid{.suit = suit,
                    .gender = gender,
                    .carries_ridge = false,
                    .carries_bust = false,
                    .breast = {},
                    .bust_blend_mm = 0.0,
                    .host = anatomyHost(suit, gender, part_index),
                    .muscles = {},
                    .ends = {}};
    solid.carries_ridge = solid.host.kind == BodyPartKind::k_chest;
    solid.carries_bust = solid.carries_ridge && gender == Gender::k_female;
    if (solid.carries_bust) {
        solid.breast = bustForm(suit);
        solid.bust_blend_mm = bustBlendMm(suit);
    }
    solid.ends = endPlanes(solid.host);
    for (CoreMuscle const& muscle : k_core_muscles) {
        if (muscle.kind != solid.host.kind) continue;
        if (gender == Gender::k_female && !femaleKeeps(muscle)) continue;
        solid.muscles.push_back(placed(suit, gender, part_index, muscle));
    }
    return solid;
}

/// \brief `solid`'s `coreSkinOutsideMm` at `p` before the seat form or the neck form is united.
double musclesOutsideMm(SkinSolid const& solid, Point const& p) {
    double plain = bodyPartOutsideMm(solid.host, p[0], p[1], p[2]);
    if (solid.carries_ridge) {
        plain = smoothMin(plain, spineRidgeDrawnOutsideMm(solid.suit, p[0], p[1], p[2]),
                          k_core_muscle_union_mm);
    }
    if (solid.carries_bust) {
        plain =
            smoothMin(plain, eggFormOutsideMm(solid.breast, p[0], p[1], p[2]), solid.bust_blend_mm);
    }
    if (solid.muscles.empty()) return plain;
    double muscle = ellipsoidOutsideMm(solid.muscles.front(), p);
    for (PlacedMuscle const& other : std::span(solid.muscles).subspan(1)) {
        muscle = smoothMin(muscle, ellipsoidOutsideMm(other, p), k_core_muscle_union_mm);
    }
    for (EndPlane const& end : solid.ends) {
        Point const off{p[0] - end.point[0], p[1] - end.point[1], p[2] - end.point[2]};
        double const window = k_core_muscle_blend_mm + dot(off, end.normal);
        double const h = std::max(k_core_muscle_union_mm - std::fabs(muscle - window), 0.0);
        muscle = std::max(muscle, window) + (h * h / (4.0 * k_core_muscle_union_mm));
    }
    return smoothMin(plain, muscle, k_core_muscle_blend_mm);
}

/// \brief `solid`'s `coreSkinOutsideMm` at `p`.
double skinOutsideMm(SkinSolid const& solid, Point const& p) {
    double const skin = musclesOutsideMm(solid, p);
    if (solid.host.kind == BodyPartKind::k_yoke) {
        return smoothMin(skin, neckFormOutsideMm(solid.suit, p[0], p[1], p[2]),
                         k_neck_fillet_blend_mm);
    }
    if (solid.host.kind != BodyPartKind::k_pelvis) return skin;
    if (solid.gender == Gender::k_female) {
        return smoothMin(skin, femaleSeatJoinOutsideMm(solid.suit, p[0], p[1], p[2]),
                         k_female_seat_blend_mm);
    }
    return smoothMin(skin, seatFormOutsideMm(solid.suit, p[0], p[1], p[2]), k_seat_blend_mm);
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
    PlacedMuscle const place = placed(suit, Gender::k_male, part_index, muscle);
    return {place.apex, place.dir};
}

double coreSkinOutsideMm(suit::SuitType suit, Gender gender, std::size_t part_index, double right,
                         double forward, double up) {
    std::size_t const source = skinPartIndex(suit, part_index);
    return skinOutsideMm(skinSolid(suit, gender, source),
                         {source == part_index ? right : -right, forward, up});
}

double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right, double forward,
                         double up) {
    return coreSkinOutsideMm(suit, Gender::k_male, part_index, right, forward, up);
}

float coreMuscleReachMm(suit::SuitType suit, BodyPartKind kind) {
    double reach = 0.0;
    bool any = false;
    for (CoreMuscle const& muscle : k_core_muscles) {
        if (muscle.kind != kind) continue;
        any = true;
        std::size_t const index = centreOrRightIndex(suit, kind);
        PlacedMuscle const place = placed(suit, Gender::k_male, index, muscle);
        BodyPart const host = anatomyHost(suit, index);
        auto const off_host = [&](Point const& p) {
            return bodyPartOutsideMm(host, p[0], p[1], p[2]);
        };
        reach = std::max(reach, off_host(place.apex));
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                for (int c = -1; c <= 1; ++c) {
                    if (a == 0 && b == 0 && c == 0) continue;
                    Point const shares = unit(Point{static_cast<double>(a), static_cast<double>(b),
                                                    static_cast<double>(c)});
                    Point p = place.center;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        p = along(p, shares[axis] * place.radii[axis], place.axes[axis]);
                    }
                    reach = std::max(reach, off_host(p));
                }
            }
        }
    }
    if (kind == BodyPartKind::k_pelvis) {
        BodyPart const host = anatomyHost(suit, centreOrRightIndex(suit, kind));
        SeatForm const form = seatForm(suit);
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                for (int c = -1; c <= 1; ++c) {
                    if (a == 0 && b == 0 && c == 0) continue;
                    Point const shares = unit(Point{static_cast<double>(a), static_cast<double>(b),
                                                    static_cast<double>(c)});
                    reach = std::max(
                        reach, bodyPartOutsideMm(host, form.center[0] + (shares[0] * form.radii[0]),
                                                 form.center[1] + (shares[1] * form.radii[1]),
                                                 form.center[2] + (shares[2] * form.radii[2])));
                }
            }
        }
    }
    if (!any) return 0.0f;
    double const skin_reach = reach + k_skin_margin_mm;
    if (kind != BodyPartKind::k_yoke) return static_cast<float>(skin_reach);
    double const fillet_reach =
        (k_neck_fillet_radius_share *
         static_cast<double>(
             suitGeometry(suit).body_proportions.neck_radius.numerical_value_in(mm))) +
        (k_neck_fillet_blend_mm / 4.0);
    return static_cast<float>(std::max(skin_reach, fillet_reach));
}

double coreSkinCellMm(suit::SuitType suit, Gender gender, std::size_t part_index) {
    return std::min(undersuitCellMm(suit, gender, part_index), k_core_skin_cell_max_mm);
}

double coreSkinCellMm(suit::SuitType suit, std::size_t part_index) {
    return coreSkinCellMm(suit, Gender::k_male, part_index);
}

EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, Gender gender, std::size_t part_index) {
    BodyPart const& drawn = genderBody(suit, gender)[part_index];
    Point const joint =
        pointOf(suitSkeleton(suit).joint[toUnderlying(bodyPartBones(drawn.kind, drawn.side).bone)]);
    double const cell = coreSkinCellMm(suit, gender, part_index);
    std::size_t const source = skinPartIndex(suit, part_index);
    double const sign = source == part_index ? 1.0 : -1.0;
    SkinSolid const solid = skinSolid(suit, gender, source);
    bool const female = gender == Gender::k_female;
    std::array<Point, 2> bounds = boundsOf(drawn);
    for (PlacedMuscle const& muscle : solid.muscles) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            double squared = 0.0;
            for (std::size_t m = 0; m < 3; ++m) {
                double const extent = muscle.axes[m][axis] * muscle.radii[m];
                squared += extent * extent;
            }
            double const half = std::sqrt(squared);
            double const center = axis == 0 ? sign * muscle.center[0] : muscle.center[axis];
            bounds[0][axis] = std::min(bounds[0][axis], center - half);
            bounds[1][axis] = std::max(bounds[1][axis], center + half);
        }
    }
    if (solid.host.kind == BodyPartKind::k_pelvis) {
        SeatBounds const seat = female ? femaleSeatJoinBounds(suit) : seatFormBounds(suit);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            bounds[0][axis] = std::min(bounds[0][axis], seat.low[axis]);
            bounds[1][axis] = std::max(bounds[1][axis], seat.high[axis]);
        }
    }
    if (solid.carries_bust) {
        SeatBounds const bust = bustBounds(suit);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            bounds[0][axis] = std::min(bounds[0][axis], bust.low[axis]);
            bounds[1][axis] = std::max(bounds[1][axis], bust.high[axis]);
        }
    }
    if (solid.host.kind == BodyPartKind::k_yoke) {
        NeckFormBounds const form = neckFormBounds(suit);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            bounds[0][axis] = std::min(bounds[0][axis], form.low[axis]);
            bounds[1][axis] = std::max(bounds[1][axis], form.high[axis]);
        }
    }
    if (solid.carries_ridge) {
        PackBounds const ridge = spineRidgeDrawnBounds(suit);
        Point const ridge_low{ridge.low[0], ridge.low[1],
                              std::min(ridge.low[2], spineRidgeBottomMm(suit) - (2.0 * cell))};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            bounds[0][axis] = std::min(bounds[0][axis], ridge_low[axis]);
            bounds[1][axis] = std::max(bounds[1][axis], ridge.high[axis]);
        }
    }
    double const margin = k_skin_margin_mm + (2.0 * cell);
    Point const low{bounds[0][0] - joint[0], bounds[0][2] - joint[2], bounds[0][1] - joint[1]};
    Point const high{bounds[1][0] - joint[0], bounds[1][2] - joint[2], bounds[1][1] - joint[1]};
    SurfaceNetsGrid grid{.min_mm = {}, .cell_mm = cell, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const extent = high[axis] - low[axis] + (2.0 * margin);
        grid.cells[axis] = static_cast<int>(std::ceil(extent / cell));
        grid.min_mm[axis] = ((low[axis] + high[axis]) * 0.5) - (0.5 * cell * grid.cells[axis]);
    }
    auto const outside = [&](std::array<double, 3> const& local) {
        return skinOutsideMm(
            solid, {sign * (local[0] + joint[0]), local[2] + joint[1], local[1] + joint[2]});
    };
    return buildSurfaceNets(outside, grid, MeshTone::k_undersuit);
}

EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, std::size_t part_index) {
    return buildCoreSkinPartMesh(suit, Gender::k_male, part_index);
}

}  // namespace unbound::render3d
