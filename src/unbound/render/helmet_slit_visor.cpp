#include "src/unbound/render/helmet_slit_visor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/helmet_style_detail.hpp"
#include "src/unbound/render/plate_mesh.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace helmet_detail {

namespace {

static_assert(k_merc_stitch_right_mm ==
              (k_eye_inner_right + k_eye_line_step).numerical_value_in(mm));

/// \brief How far (mm) one facet polygon's starting square reaches each way from its centre.
constexpr double k_merc_face_start_half_mm = 500.0;
/// \brief Corners nearer than this (mm) are one corner: well above float rounding at head size.
constexpr double k_merc_weld_mm = 0.01;
/// \brief The longest step (mm) between two points of a stitch's grid.
constexpr double k_merc_stitch_step_mm = 4.0;

/// \brief `a · b`.
double dotOf(Point const& a, Point const& b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

/// \brief `a + scale b`.
Point moved(Point const& a, Point const& b, double scale) {
    return {a[0] + (scale * b[0]), a[1] + (scale * b[1]), a[2] + (scale * b[2])};
}

/// \brief `a × b`.
Point crossOf(Point const& a, Point const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}

/// \brief `a` scaled to unit length.
/// \pre `a` not zero.
Point unitOf(Point const& a) {
    double const length = std::sqrt(dotOf(a, a));
    return {a[0] / length, a[1] / length, a[2] / length};
}

/// \brief `q` mirrored in `right`.
Point mirrorOf(Point const& q) { return {-q[0], q[1], q[2]}; }

/// \brief The unit direction `d(a, e)` of azimuth `azimuth_deg` and elevation `elevation_deg`.
Point directionAt(double azimuth_deg, double elevation_deg) {
    double const azimuth = azimuth_deg * std::numbers::pi / 180.0;
    double const elevation = elevation_deg * std::numbers::pi / 180.0;
    return {std::sin(azimuth) * std::cos(elevation), std::cos(azimuth) * std::cos(elevation),
            std::sin(elevation)};
}

/// \brief One bounding plane: the points `q` with `normal · q <= offset` lie behind it.
struct MercPlane {
    Point normal{};
    double offset = 0.0;
};

/// \brief One planar convex face in the body frame, corners in rotational order either way.
struct BodyFace {
    std::vector<Point> corners;
    Point outward{};
};

/// \brief One blade of the `k_slit_visor` helmet: its five faces and their planes.
struct MercBlade {
    std::array<BodyFace, 5> faces;
    std::array<MercPlane, 5> planes;
};

/// \brief The `k_slit_visor` solid of one suit: `P`'s planes and the two blades, right first.
struct MercHelmetSolid {
    std::vector<MercPlane> facets;
    std::array<MercBlade, 2> blades;
};

/// \brief Where a ray leaves `P`, and the normal of the plane it leaves through.
struct PolytopeExit {
    Point point{};
    Point normal{};
};

/// \brief Where the line through `origin` along `direction` leaves `facets`.
/// \pre The line crosses the polytope, which is bounded.
PolytopeExit polytopeExit(std::vector<MercPlane> const& facets, Point const& origin,
                          Point const& direction) {
    double nearest = std::numeric_limits<double>::infinity();
    Point normal{};
    for (MercPlane const& plane : facets) {
        double const rate = dotOf(plane.normal, direction);
        if (rate <= 0.0) continue;
        double const along = (plane.offset - dotOf(plane.normal, origin)) / rate;
        if (along < nearest) {
            nearest = along;
            normal = plane.normal;
        }
    }
    return {.point = moved(origin, direction, nearest), .normal = normal};
}

/// \brief `P`'s planes for `suit`: `h(n)` the support of today's shell and its mirror image.
std::vector<MercPlane> mercFacets(suit::SuitType suit) {
    std::vector<Point> normals{{0.0, 0.0, 1.0}, {0.0, 0.0, -1.0}};
    for (double const elevation : {60.0, 30.0, 0.0, -30.0, -60.0}) {
        for (int k = 0; k < k_merc_helmet_azimuths; ++k) {
            normals.push_back(directionAt(360.0 * k / k_merc_helmet_azimuths, elevation));
        }
    }
    Point const joint = pointOf(suitSkeleton(suit).joint[toUnderlying(Bone::k_head)]);
    EntityMeshData const shell = buildHelmetShellMesh(suit);
    std::vector<MercPlane> facets;
    for (Point const& normal : normals) {
        double support = -std::numeric_limits<double>::infinity();
        for (EntityVertex const& vertex : shell.vertices) {
            Point const q{vertex.position[0] + joint[0], vertex.position[2] + joint[1],
                          vertex.position[1] + joint[2]};
            support = std::max({support, dotOf(normal, q), dotOf(normal, mirrorOf(q))});
        }
        facets.push_back({.normal = normal, .offset = support});
    }
    return facets;
}

/// \brief The right blade on `facets`: the prism of `R1, R2, T`.
MercBlade rightBlade(suit::SuitType suit, std::vector<MercPlane> const& facets) {
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    Point const center = pointOf(land.head_center);
    Point const top = polytopeExit(facets, center,
                                   directionAt(k_merc_blade_root_azimuth_deg,
                                               k_merc_blade_root_top_elevation_deg))
                          .point;
    Point const bottom = polytopeExit(facets, center,
                                      directionAt(k_merc_blade_root_azimuth_deg,
                                                  k_merc_blade_root_bottom_elevation_deg))
                             .point;
    Point const tip =
        moved(center, directionAt(k_merc_blade_tip_azimuth_deg, k_merc_blade_tip_elevation_deg),
              k_merc_blade_reach_share * mmOf(land.head_reach));
    Point inward = unitOf(crossOf(moved(bottom, top, -1.0), moved(tip, top, -1.0)));
    if (inward[0] > 0.0) inward = moved({}, inward, -1.0);
    std::array<Point, 3> const outer{top, bottom, tip};
    std::array<Point, 3> inner{};
    for (std::size_t i = 0; i < 3; ++i) {
        inner[i] = moved(outer[i], inward, k_merc_blade_thickness_mm);
    }
    MercBlade blade;
    blade.faces[0] = {.corners = {outer[0], outer[1], outer[2]},
                      .outward = moved({}, inward, -1.0)};
    blade.faces[1] = {.corners = {inner[0], inner[1], inner[2]}, .outward = inward};
    for (std::size_t i = 0; i < 3; ++i) {
        std::size_t const next = (i + 1) % 3;
        Point normal = unitOf(crossOf(moved(outer[next], outer[i], -1.0), inward));
        Point const to_opposite = moved(outer[(i + 2) % 3], outer[i], -1.0);
        if (dotOf(normal, to_opposite) > 0.0) normal = moved({}, normal, -1.0);
        blade.faces[i + 2] = {.corners = {outer[i], outer[next], inner[next], inner[i]},
                              .outward = normal};
    }
    for (std::size_t i = 0; i < blade.faces.size(); ++i) {
        blade.planes[i] = {.normal = blade.faces[i].outward,
                           .offset = dotOf(blade.faces[i].outward, blade.faces[i].corners[0])};
    }
    return blade;
}

/// \brief `blade` mirrored in `right`.
MercBlade mirroredBlade(MercBlade blade) {
    for (BodyFace& face : blade.faces) {
        for (Point& corner : face.corners) corner = mirrorOf(corner);
        face.outward = mirrorOf(face.outward);
    }
    for (MercPlane& plane : blade.planes) plane.normal = mirrorOf(plane.normal);
    return blade;
}

/// \brief `suit`'s `k_slit_visor` solid, built once: a part seated on the helmet asks for the
///   distance many times.
/// \pre `suit` valid.
MercHelmetSolid const& mercHelmetSolid(suit::SuitType suit) {
    static std::array<MercHelmetSolid, 3> const k_solids = [] {
        std::array<MercHelmetSolid, 3> built;
        for (suit::SuitType const each :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            MercHelmetSolid& solid = built[toUnderlying(each)];
            solid.facets = mercFacets(each);
            MercBlade const right = rightBlade(each, solid.facets);
            solid.blades = {right, mirroredBlade(right)};
        }
        return built;
    }();
    return k_solids[toUnderlying(suit)];
}

/// \brief The largest signed distance of `q` to `planes`: a lower bound of the distance to their
///   intersection.
template <typename Planes>
double planesOutsideMm(Planes const& planes, Point const& q) {
    double worst = -std::numeric_limits<double>::infinity();
    for (MercPlane const& plane : planes) {
        worst = std::max(worst, dotOf(plane.normal, q) - plane.offset);
    }
    return worst;
}

/// \brief `q` (body frame) in the head bone's rest frame.
std::array<float, 3> localOf(Point const& q, Point const& joint) {
    return {static_cast<float>(q[0] - joint[0]), static_cast<float>(q[2] - joint[2]),
            static_cast<float>(q[1] - joint[1])};
}

/// \brief `face` as a `FacetedFace` of `tone` in the head bone's frame, turned so its corners run
///   counter-clockwise seen from its outward side in that frame's coordinates.
FacetedFace localFace(BodyFace const& face, Point const& joint, MeshTone tone) {
    FacetedFace result{.corners = {}, .tone = tone};
    for (Point const& corner : face.corners) result.corners.push_back(localOf(corner, joint));
    auto const swapped = [](Point const& q) { return Point{q[0], q[2], q[1]}; };
    Point const first = swapped(face.corners[0]);
    Point const winding = crossOf(moved(swapped(face.corners[1]), first, -1.0),
                                  moved(swapped(face.corners[2]), first, -1.0));
    if (dotOf(winding, swapped(face.outward)) < 0.0) std::ranges::reverse(result.corners);
    return result;
}

/// \brief `plane`'s polygon clipped by every plane of `facets`; empty when nothing is left.
/// \pre `plane` is an element of `facets`.
std::vector<Point> clippedFacet(std::vector<MercPlane> const& facets, MercPlane const& plane,
                                Point const& center) {
    Point const helper =
        std::fabs(plane.normal[2]) < 0.9 ? Point{0.0, 0.0, 1.0} : Point{1.0, 0.0, 0.0};
    Point const side = unitOf(crossOf(helper, plane.normal));
    Point const rise = crossOf(plane.normal, side);
    Point const middle = moved(center, plane.normal, plane.offset - dotOf(plane.normal, center));
    std::vector<Point> polygon;
    for (auto const& [along_side, along_rise] : std::array<std::array<double, 2>, 4>{
             {{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}}}) {
        polygon.push_back(moved(moved(middle, side, along_side * k_merc_face_start_half_mm), rise,
                                along_rise * k_merc_face_start_half_mm));
    }
    for (MercPlane const& cutter : facets) {
        if (&cutter == &plane) continue;
        std::vector<Point> kept;
        for (std::size_t i = 0; i < polygon.size(); ++i) {
            Point const& from = polygon[i];
            Point const& to = polygon[(i + 1) % polygon.size()];
            double const from_height = dotOf(cutter.normal, from) - cutter.offset;
            double const to_height = dotOf(cutter.normal, to) - cutter.offset;
            if (from_height <= 0.0) kept.push_back(from);
            if ((from_height < 0.0 && to_height > 0.0) || (from_height > 0.0 && to_height < 0.0)) {
                double const share = from_height / (from_height - to_height);
                kept.push_back(moved(from, moved(to, from, -1.0), share));
            }
        }
        polygon = std::move(kept);
    }
    return polygon;
}

/// \brief `polygon` with each corner replaced by the first equal corner in `welded` (added there
///   when new) and repeated neighbours removed.
std::vector<Point> weldedCorners(std::vector<Point> const& polygon, std::vector<Point>& welded) {
    std::vector<Point> result;
    for (Point const& corner : polygon) {
        auto const found = std::ranges::find_if(welded, [&corner](Point const& other) {
            Point const gap = moved(corner, other, -1.0);
            return dotOf(gap, gap) <= k_merc_weld_mm * k_merc_weld_mm;
        });
        Point const kept = found != welded.end() ? *found : welded.emplace_back(corner);
        if (result.empty() || result.back() != kept) result.push_back(kept);
    }
    if (result.size() > 1 && result.front() == result.back()) result.pop_back();
    return result;
}

/// \brief One sample of an optics slab in the head bone's frame: on `P`, and moved out along its
///   facet's normal.
struct OpticsSample {
    std::array<float, 3> inner{};
    std::array<float, 3> outer{};
};

/// \brief The sample where the ray from `origin` along `direction` leaves `P`, mirrored in `right`
///   when `mirror`, so both halves of a mirror-symmetric slab are exact images.
OpticsSample opticsSample(std::vector<MercPlane> const& facets, Point const& joint,
                          Point const& origin, Point const& direction, bool mirror) {
    PolytopeExit const exit = polytopeExit(facets, origin, direction);
    Point const outer = moved(exit.point, exit.normal, k_merc_optics_proud_mm);
    return {.inner = localOf(mirror ? mirrorOf(exit.point) : exit.point, joint),
            .outer = localOf(mirror ? mirrorOf(outer) : outer, joint)};
}

/// \brief Appends triangle `(a, b, c)` to `faces` unless two corners coincide.
void addTriangle(std::vector<FacetedFace>& faces, std::array<float, 3> const& a,
                 std::array<float, 3> const& b, std::array<float, 3> const& c) {
    if (a == b || b == c || c == a) return;
    faces.push_back({.corners = {a, b, c}, .tone = MeshTone::k_emissive});
}

/// \brief Appends the wall between the outer edge `from -> to`, as wound by the outer face, and
///   its inner copy.
void addWall(std::vector<FacetedFace>& faces, OpticsSample const& from, OpticsSample const& to) {
    addTriangle(faces, to.outer, from.outer, from.inner);
    addTriangle(faces, to.outer, from.inner, to.inner);
}

/// \brief Appends the closed slab of the `rows` by `cols` grid `samples` (row-major), rows rising
///   in `up`, columns rising in `right`, as single triangles; triangles a collapsed row makes
///   degenerate are left out.
/// \pre `rows >= 2`, `cols >= 2`, `samples.size() == rows * cols`.
void addSlab(std::vector<FacetedFace>& faces, std::vector<OpticsSample> const& samples,
             std::size_t rows, std::size_t cols) {
    auto const at = [&](std::size_t row, std::size_t col) -> OpticsSample const& {
        return samples[(row * cols) + col];
    };
    for (std::size_t row = 0; row + 1 < rows; ++row) {
        for (std::size_t col = 0; col + 1 < cols; ++col) {
            OpticsSample const& a = at(row, col);
            OpticsSample const& b = at(row, col + 1);
            OpticsSample const& c = at(row + 1, col + 1);
            OpticsSample const& d = at(row + 1, col);
            addTriangle(faces, a.outer, b.outer, c.outer);
            addTriangle(faces, a.outer, c.outer, d.outer);
            addTriangle(faces, c.inner, b.inner, a.inner);
            addTriangle(faces, d.inner, c.inner, a.inner);
        }
    }
    for (std::size_t col = 0; col + 1 < cols; ++col) {
        addWall(faces, at(0, col), at(0, col + 1));
        addWall(faces, at(rows - 1, col + 1), at(rows - 1, col));
    }
    for (std::size_t row = 0; row + 1 < rows; ++row) {
        addWall(faces, at(row + 1, 0), at(row, 0));
        addWall(faces, at(row, cols - 1), at(row + 1, cols - 1));
    }
}

/// \brief Appends the stitch triangle at `right` whose base lies at height `base_up` and whose
///   apex lies `k_merc_stitch_height_mm` along `direction` (+1 up, -1 down), each grid point the
///   front of `facets` at its `(right, up)`.
void addStitch(std::vector<FacetedFace>& faces, std::vector<MercPlane> const& facets,
               Point const& joint, double center_forward, double right, double base_up,
               double direction) {
    auto const steps_across = static_cast<std::size_t>(
        std::ceil(2.0 * k_merc_stitch_half_width_mm / k_merc_stitch_step_mm));
    auto const steps_along =
        static_cast<std::size_t>(std::ceil(k_merc_stitch_height_mm / k_merc_stitch_step_mm));
    std::vector<OpticsSample> samples;
    for (std::size_t row = 0; row <= steps_along; ++row) {
        double const rise = static_cast<double>(row) / static_cast<double>(steps_along);
        double const toward_apex = direction > 0.0 ? rise : 1.0 - rise;
        double const up = base_up + (direction * toward_apex * k_merc_stitch_height_mm);
        for (std::size_t col = 0; col <= steps_across; ++col) {
            double const across =
                (2.0 * static_cast<double>(col) / static_cast<double>(steps_across)) - 1.0;
            double const at_right =
                right + (across * k_merc_stitch_half_width_mm * (1.0 - toward_apex));
            samples.push_back(opticsSample(facets, joint, {std::fabs(at_right), center_forward, up},
                                           {0.0, 1.0, 0.0}, at_right < 0.0));
        }
    }
    addSlab(faces, samples, steps_along + 1, steps_across + 1);
}

}  // namespace

/// \brief The `k_slit_visor` helmet of `suit`.
HelmetMeshes slitVisorMeshes(suit::SuitType suit) {
    MercHelmetSolid const& solid = mercHelmetSolid(suit);
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Point const joint = pointOf(suitSkeleton(suit).joint[toUnderlying(Bone::k_head)]);
    Point const center = pointOf(bodyLandmarks(p).head_center);
    double const eye_up = mmOf(p.eye_up);

    std::vector<FacetedFace> shell_faces;
    std::vector<Point> welded;
    for (MercPlane const& plane : solid.facets) {
        std::vector<Point> const corners =
            weldedCorners(clippedFacet(solid.facets, plane, center), welded);
        if (corners.size() < 3) continue;
        shell_faces.push_back(
            localFace({.corners = corners, .outward = plane.normal}, joint, MeshTone::k_primary));
    }
    for (MercBlade const& blade : solid.blades) {
        for (BodyFace const& face : blade.faces) {
            shell_faces.push_back(localFace(face, joint, MeshTone::k_primary));
        }
    }

    std::vector<FacetedFace> optics_faces;
    auto const half_steps =
        static_cast<int>(std::lround(k_merc_slit_half_angle_deg / k_merc_cast_step_deg));
    std::vector<OpticsSample> slit;
    for (double const offset : {-k_merc_slit_half_height_mm, k_merc_slit_half_height_mm}) {
        for (int step = -half_steps; step <= half_steps; ++step) {
            slit.push_back(opticsSample(solid.facets, joint, {0.0, center[1], eye_up + offset},
                                        directionAt(std::abs(step) * k_merc_cast_step_deg, 0.0),
                                        step < 0));
        }
    }
    addSlab(optics_faces, slit, 2, (2 * static_cast<std::size_t>(half_steps)) + 1);
    for (double const right : mercStitchRights(suit)) {
        addStitch(optics_faces, solid.facets, joint, center[1], right,
                  eye_up + k_merc_slit_half_height_mm, 1.0);
        addStitch(optics_faces, solid.facets, joint, center[1], right,
                  eye_up - k_merc_slit_half_height_mm, -1.0);
    }
    return {.shell = buildFacetedSolid(shell_faces), .optics = buildFacetedSolid(optics_faces)};
}

double slitVisorOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    MercHelmetSolid const& solid = mercHelmetSolid(suit);
    Point const q{right, forward, up};
    return std::min({planesOutsideMm(solid.facets, q), planesOutsideMm(solid.blades[0].planes, q),
                     planesOutsideMm(solid.blades[1].planes, q)});
}

}  // namespace helmet_detail

std::vector<double> mercStitchRights(suit::SuitType suit) {
    double const s = k_merc_stitch_right_mm;
    double const g = k_merc_stitch_pair_half_gap_mm;
    if (suit == suit::SuitType::k_light) return {0.0};
    if (suit == suit::SuitType::k_medium) return {-s, s};
    return {-s - g, -s + g, s - g, s + g};
}
}  // namespace unbound::render3d
