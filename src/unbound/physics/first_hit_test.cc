/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/first_hit.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// firstHit and firstSolidHit against contacts computed by hand: every solid kind met at a face by a
// point, a sphere and an upright capsule, the start and end of the path, and the pick over a set.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr double k_pi = std::numbers::pi;
constexpr double k_ride = 2000.0;
constexpr double k_wall = 200.0;
constexpr double k_half_len = 3000.0;
constexpr double k_corner = 6000.0;
constexpr V k_up{0.0, 0.0, 1.0};
constexpr V k_x{1.0, 0.0, 0.0};
constexpr V k_y{0.0, 1.0, 0.0};

struct Body {
    char const* name;
    double radius;
    double axis;
};
constexpr std::array<Body, 3> k_bodies = {
    {{"point", 0.0, 0.0}, {"sphere", 120.0, 0.0}, {"capsule", 400.0, 1000.0}}};

/// \brief A solid of `kind` off the world origin and yawed, its sizes still 0.
StructurePrimitive placed(StructureKind kind) {
    StructurePrimitive s;
    s.kind = kind;
    s.center_x_mm = 1000.0;
    s.center_y_mm = -2000.0;
    s.center_z_mm = 5000.0;
    s.yaw_rad = 0.4;
    return s;
}

StructurePrimitive box(double hx, double hy, double hz) {
    StructurePrimitive s = placed(StructureKind::k_box);
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive wedge() {
    StructurePrimitive s = box(1000.0, 800.0, 500.0);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive frustum() {
    StructurePrimitive s = placed(StructureKind::k_frustum);
    s.radius_mm = 1200.0;
    s.top_radius_mm = 700.0;
    s.half_z_mm = 900.0;
    return s;
}

StructurePrimitive sphere() {
    StructurePrimitive s = placed(StructureKind::k_sphere);
    s.radius_mm = 900.0;
    return s;
}

/// \brief A capsule lying along the yaw direction.
StructurePrimitive lyingCapsule() {
    StructurePrimitive s = placed(StructureKind::k_capsule);
    s.radius_mm = 400.0;
    s.half_z_mm = 1000.0;
    s.pitch_rad = k_pi / 2.0;
    return s;
}

/// \brief The lower half of a pipe, open at the top, its two cuts facing up at the axis's height.
StructurePrimitive halfPipe(ArcEdge edge, double slope) {
    StructurePrimitive s = placed(StructureKind::k_arc);
    s.radius_mm = k_ride;
    s.thickness_mm = k_wall;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi;
    s.length_mm = 2.0 * k_half_len;
    s.arc_edge = edge;
    s.slope = slope;
    return s;
}

/// \brief halfPipe's section turned a quarter about a vertical axis.
StructurePrimitive halfPipeCorner(ArcEdge edge) {
    StructurePrimitive s = halfPipe(edge, 0.0);
    s.kind = StructureKind::k_bend;
    s.length_mm = 0.0;
    s.bend_radius_mm = k_corner;
    s.bend_rad = k_pi / 2.0;
    return s;
}

/// \brief `local`, turned by the solid's yaw only.
V turned(StructurePrimitive const& s, V const& local) {
    double const c = std::cos(s.yaw_rad);
    double const n = std::sin(s.yaw_rad);
    return {c * local.x - n * local.y, n * local.x + c * local.y, local.z};
}
V worldAt(StructurePrimitive const& s, V const& local) {
    return V{s.center_x_mm, s.center_y_mm, s.center_z_mm} + turned(s, local);
}

/// \brief A point of a solid's surface, in the solid's yawed frame.
struct Face {
    std::string name;
    StructurePrimitive solid;
    V point;
    V normal;
    V along;            ///< A direction in the face a body can drift along on its way in.
    bool flat_upright;  ///< Vertical and flat: a capsule touches it along a whole line.
};

std::vector<Face> faces() {
    std::vector<Face> out;
    StructurePrimitive const b = box(1000.0, 1500.0, 800.0);
    out.push_back({"box top", b, {200, 300, 800}, k_up, k_x, false});
    out.push_back({"box bottom", b, {200, 300, -800}, -k_up, k_x, false});
    out.push_back({"box +x", b, {1000, 300, 0}, k_x, k_y, true});
    out.push_back({"box -y", b, {200, -1500, 0}, -k_y, k_x, true});

    StructurePrimitive const w = wedge();
    out.push_back({"wedge slope", w, {0, 100, 0}, normalized(V{-500, 0, 1000}), k_y, false});
    out.push_back({"wedge bottom", w, {100, 100, -500}, -k_up, k_y, false});
    out.push_back({"wedge back", w, {1000, 100, 0}, k_x, k_y, true});

    StructurePrimitive const f = frustum();
    out.push_back({"frustum top", f, {100, 200, 900}, k_up, k_x, false});
    out.push_back({"frustum bottom", f, {100, 200, -900}, -k_up, k_x, false});
    out.push_back({"frustum side", f, {950, 0, 0}, normalized(V{1800, 0, 500}), k_y, false});

    V const slanted = normalized(V{1, 2, 2});
    out.push_back({"sphere", sphere(), slanted * 900.0, slanted, normalized(V{2, -1, 0}), false});
    out.push_back({"sphere equator", sphere(), k_x * 900.0, k_x, k_y, false});

    StructurePrimitive const c = lyingCapsule();
    out.push_back({"capsule top", c, {300, 0, 400}, k_up, k_x, false});
    out.push_back({"capsule side", c, {300, 400, 0}, k_y, k_x, false});
    out.push_back({"capsule end", c, {1400, 0, 0}, k_x, k_y, false});

    // Section angle 0.6 from straight down toward +x, on the ride surface and on the outer shell.
    V const out_dir{std::sin(0.6), 0.0, -std::cos(0.6)};
    double const mid = k_ride + k_wall / 2.0;
    double const hi = k_ride + k_wall;
    for (ArcEdge edge : {ArcEdge::k_straight, ArcEdge::k_rounded}) {
        bool const round = edge == ArcEdge::k_rounded;
        std::string const tag = round ? "rounded " : "straight ";
        double const lip_top = round ? k_wall / 2.0 : 0.0;
        StructurePrimitive const a = halfPipe(edge, 0.0);
        V const y700 = k_y * 700.0;
        out.push_back({tag + "arc floor", a, y700 - k_up * k_ride, k_up, k_y, false});
        out.push_back({tag + "arc bore", a, y700 + out_dir * k_ride, -out_dir, k_y, false});
        out.push_back({tag + "arc underside", a, y700 - k_up * hi, -k_up, k_y, false});
        out.push_back({tag + "arc outer shell", a, y700 + out_dir * hi, out_dir, k_y, false});
        out.push_back({tag + "arc cut", a, {mid, 700, lip_top}, k_up, k_y, false});
        out.push_back({tag + "arc +y mouth", a, {0, k_half_len, -mid}, k_y, k_x, true});
        out.push_back({tag + "arc -y mouth", a, {0, -k_half_len, -mid}, -k_y, k_x, true});

        StructurePrimitive const bend = halfPipeCorner(edge);
        V const u = normalized(V{1, 1, 0});
        V const across = normalized(V{-1, 1, 0});
        V const lifted = u * out_dir.x + k_up * out_dir.z;
        V const centre = u * k_corner;
        out.push_back({tag + "bend floor", bend, centre - k_up * k_ride, k_up, across, false});
        out.push_back({tag + "bend bore", bend, centre + lifted * k_ride, -lifted, across, false});
        out.push_back(
            {tag + "bend outer shell", bend, centre + lifted * hi, lifted, across, false});
        out.push_back(
            {tag + "bend cut", bend, centre + u * mid + k_up * lip_top, k_up, across, false});
        out.push_back({tag + "bend start", bend, {k_corner, 0, -mid}, -k_y, k_x, true});
        out.push_back({tag + "bend end", bend, {0, k_corner, -mid}, -k_x, k_y, true});
    }
    for (double slope : {1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive const a = halfPipe(ArcEdge::k_straight, slope);
        double const lift = slope * k_half_len;
        out.push_back({"sloped arc +y mouth", a, {0, k_half_len, lift - mid}, k_y, k_x, true});
        out.push_back({"sloped arc -y mouth", a, {0, -k_half_len, -lift - mid}, -k_y, k_x, true});
    }
    return out;
}

/// \brief The world pose (axis bottom) at which `body` rests on `face`: its lower end on a face
///   that looks up, its upper end under one that looks down, its middle beside an upright one.
V restingOn(Face const& face, Body const& body) {
    double const below = face.normal.z > 1e-9 ? 0.0 : face.normal.z < -1e-9 ? 1.0 : 0.5;
    V const local = face.point + face.normal * body.radius - k_up * (below * body.axis);
    return worldAt(face.solid, local);
}

MovingBody moving(V const& from, V const& motion, Body const& body) {
    return {.bottom_mm = from, .motion_mm = motion, .radius_mm = body.radius, .axis_mm = body.axis};
}

void expectNear(V const& got, V const& want, double tolerance) {
    EXPECT_NEAR(got.x, want.x, tolerance);
    EXPECT_NEAR(got.y, want.y, tolerance);
    EXPECT_NEAR(got.z, want.z, tolerance);
}

struct Overlap {
    bool hit = false;
    V normal;
    Length penetration{};
    V point;
};
Overlap overlapAt(StructurePrimitive const& s, V const& bottom, Body const& body) {
    Overlap o;
    Vec3<Length> contact;
    o.hit = capsuleStructureOverlap(bottom * mm, (bottom + k_up * body.axis) * mm, body.radius * mm,
                                    s, &o.normal, &o.penetration, &contact);
    o.point = {contact.x.numerical_value_in(mm), contact.y.numerical_value_in(mm),
               contact.z.numerical_value_in(mm)};
    return o;
}

// Position tolerance of a contact, mm: the promised 2e-4 mm of distance, along a slanted path.
constexpr double k_near_mm = 1e-3;

}  // namespace

// --- one solid ---

TEST(FirstHitTest, AtAFaceOfEveryKindTheContactIsTheHandComputedOne) {
    for (Face const& face : faces()) {
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(face.name + ", " + body.name);
            V const contact = restingOn(face, body);
            for (double drift : {0.0, 300.0}) {
                V const from =
                    contact + turned(face.solid, face.normal * 800.0 + face.along * drift);
                V const motion = (contact - from) * 2.0;
                std::optional<FirstHit> const hit =
                    firstHit(face.solid, moving(from, motion, body));
                ASSERT_TRUE(hit.has_value()) << "drift " << drift;
                EXPECT_NEAR(hit->t * magnitude(motion), magnitude(contact - from), k_near_mm);
                expectNear(hit->normal, turned(face.solid, face.normal), 1e-5);
                V const point = worldAt(face.solid, face.point);
                if (face.flat_upright && body.axis > 0.0) {
                    EXPECT_NEAR(hit->point_mm.x, point.x, 2.0 * k_near_mm);
                    EXPECT_NEAR(hit->point_mm.y, point.y, 2.0 * k_near_mm);
                    EXPECT_GE(hit->point_mm.z, contact.z - k_near_mm);
                    EXPECT_LE(hit->point_mm.z, contact.z + body.axis + k_near_mm);
                } else {
                    expectNear(hit->point_mm, point, 2.0 * k_near_mm);
                }
            }
        }
    }
}

TEST(FirstHitTest, SidewaysOutOfAClosedPipesBoreTheWallIsMetByTheEndNearestIt) {
    StructurePrimitive arc = halfPipe(ArcEdge::k_straight, 0.0);
    arc.sweep_rad = 2.0 * k_pi;
    StructurePrimitive bend = halfPipeCorner(ArcEdge::k_straight);
    bend.sweep_rad = 2.0 * k_pi;
    for (StructurePrimitive const& pipe : {arc, bend}) {
        bool const is_bend = pipe.kind == StructureKind::k_bend;
        V const u = is_bend ? normalized(V{1, 1, 0}) : k_x;
        V const centre = u * (is_bend ? k_corner : 0.0);
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(std::string(is_bend ? "bend " : "arc ") + body.name);
            // The body's middle rides 100 mm above the axis, so its upper end meets the wall first.
            double const height = 100.0 + body.axis / 2.0;
            double const reach = k_ride - body.radius;
            double const travel = std::sqrt(reach * reach - height * height);
            V const from = centre + k_up * (100.0 - body.axis / 2.0);
            std::optional<FirstHit> const hit =
                firstHit(pipe, moving(worldAt(pipe, from), turned(pipe, u * 4000.0), body));
            ASSERT_TRUE(hit.has_value());
            EXPECT_NEAR(hit->t * 4000.0, travel, k_near_mm);
            V const out = (u * travel + k_up * height) / reach;
            expectNear(hit->normal, turned(pipe, -out), 1e-5);
            expectNear(hit->point_mm, worldAt(pipe, centre + out * k_ride), 2.0 * k_near_mm);
        }
    }
}

TEST(FirstHitTest, OnASlopedPipesFloorTheContactIsTheLiftedSectionsWithTheTrueNormal) {
    for (double slope : {1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive const arc = halfPipe(ArcEdge::k_straight, slope);
        V const floor{0.0, 700.0, slope * 700.0 - k_ride};
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(body.name);
            V const from = worldAt(arc, floor + k_up * (body.radius + 600.0));
            std::optional<FirstHit> const hit = firstHit(arc, moving(from, k_up * -1000.0, body));
            ASSERT_TRUE(hit.has_value());
            EXPECT_NEAR(hit->t * 1000.0, 600.0, k_near_mm);
            expectNear(hit->normal, turned(arc, normalized(V{0.0, -slope, 1.0})), 1e-5);
            expectNear(hit->point_mm, worldAt(arc, floor), 2.0 * k_near_mm);
        }
    }
}

TEST(FirstHitTest, AOneMillimetreSlabIsNotSkippedByAFastBody) {
    StructurePrimitive const floor = box(2000.0, 2000.0, 0.5);
    StructurePrimitive const wall = box(0.5, 2000.0, 2000.0);
    for (Body const& body : {Body{"point", 0.0, 0.0}, Body{"sphere", 7.5, 0.0}}) {
        SCOPED_TRACE(body.name);
        std::optional<FirstHit> const down =
            firstHit(floor, moving(worldAt(floor, {100, 200, 4000}), k_up * -10000.0, body));
        ASSERT_TRUE(down.has_value());
        EXPECT_NEAR(down->t * 10000.0, 3999.5 - body.radius, k_near_mm);
        expectNear(down->normal, k_up, 1e-5);
        std::optional<FirstHit> const across = firstHit(
            wall, moving(worldAt(wall, {4000, 100, 200}), turned(wall, k_x * -10000.0), body));
        ASSERT_TRUE(across.has_value());
        EXPECT_NEAR(across->t * 10000.0, 3999.5 - body.radius, k_near_mm);
        expectNear(across->normal, turned(wall, k_x), 1e-5);
    }
}

TEST(FirstHitTest, ParallelToAFaceThereIsNoHitUntilThePathTiltsIntoIt) {
    constexpr double k_gap = 2.0;
    StructurePrimitive closed_pipe = halfPipe(ArcEdge::k_straight, 0.0);
    closed_pipe.sweep_rad = 2.0 * k_pi;
    struct Run {
        StructurePrimitive solid;
        V floor;
        V along;
    };
    for (Run const& run : {Run{box(1000.0, 1500.0, 800.0), {-900, 0, 800}, k_x * 1800.0},
                           Run{closed_pipe, {0, -2900, -k_ride}, k_y * 5800.0}}) {
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(body.name);
            V const from = worldAt(run.solid, run.floor + k_up * (body.radius + k_gap));
            V const along = turned(run.solid, run.along);
            EXPECT_FALSE(firstHit(run.solid, moving(from, along, body)).has_value());
            std::optional<FirstHit> const hit =
                firstHit(run.solid, moving(from, along - k_up * (4.0 * k_gap), body));
            ASSERT_TRUE(hit.has_value());
            EXPECT_NEAR(hit->t * 4.0 * k_gap, k_gap, k_near_mm);
        }
    }
}

TEST(FirstHitTest, ABodyOverlappingAtTheStartHitsThereWithTheOverlapsContact) {
    for (Face const& face : faces()) {
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(face.name + ", " + body.name);
            V const n = turned(face.solid, face.normal);
            V const from = restingOn(face, body) - n * 5.0;
            Overlap const overlap = overlapAt(face.solid, from, body);
            ASSERT_TRUE(overlap.hit);
            for (V const& motion : {n * -1000.0, n * 1000.0, V{}}) {
                std::optional<FirstHit> const hit =
                    firstHit(face.solid, moving(from, motion, body));
                ASSERT_TRUE(hit.has_value());
                EXPECT_EQ(hit->t, 0.0);
                expectNear(hit->normal, overlap.normal, 1e-9);
                expectNear(hit->point_mm, overlap.point, 1e-6);
            }
        }
    }
}

TEST(FirstHitTest, ABodyTouchingAtTheStartHitsThereEvenWhenItMovesAway) {
    StructurePrimitive b = box(1000.0, 1500.0, 800.0);
    b.yaw_rad = 0.0;
    for (Body const& body : k_bodies) {
        SCOPED_TRACE(body.name);
        V const from = worldAt(b, k_up * (800.0 + body.radius));
        for (V const& motion : {k_up * 1000.0, k_up * -1000.0, k_x * 100.0}) {
            std::optional<FirstHit> const hit = firstHit(b, moving(from, motion, body));
            ASSERT_TRUE(hit.has_value());
            EXPECT_EQ(hit->t, 0.0);
            expectNear(hit->normal, k_up, 1e-9);
        }
    }
}

TEST(FirstHitTest, WithoutMotionOnlyTheStartPoseCounts) {
    for (Face const& face : faces()) {
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(face.name + ", " + body.name);
            V const n = turned(face.solid, face.normal);
            V const rest = restingOn(face, body);
            std::optional<FirstHit> const in =
                firstHit(face.solid, moving(rest - n * 0.01, {}, body));
            ASSERT_TRUE(in.has_value());
            EXPECT_EQ(in->t, 0.0);
            EXPECT_FALSE(firstHit(face.solid, moving(rest + n * 0.01, {}, body)).has_value());
        }
    }
}

TEST(FirstHitTest, AHitPastTMaxIsNotReported) {
    for (Face const& face : faces()) {
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(face.name + ", " + body.name);
            V const n = turned(face.solid, face.normal);
            MovingBody const m = moving(restingOn(face, body) + n * 500.0, n * -1000.0, body);
            std::optional<FirstHit> const whole = firstHit(face.solid, m);
            ASSERT_TRUE(whole.has_value());
            EXPECT_FALSE(firstHit(face.solid, m, whole->t - 1e-5).has_value());
            EXPECT_FALSE(firstHit(face.solid, m, 0.0).has_value());
            for (double t_max : {whole->t, whole->t + 1e-5}) {
                std::optional<FirstHit> const hit = firstHit(face.solid, m, t_max);
                ASSERT_TRUE(hit.has_value()) << "t_max - t " << t_max - whole->t;
                EXPECT_LE(hit->t, t_max);
                EXPECT_NEAR(hit->t * 1000.0, whole->t * 1000.0, k_near_mm);
            }
        }
    }
}

TEST(FirstHitTest, APathThatEndsShortOfTheSolidOrPointsAwayHasNoHit) {
    for (Face const& face : faces()) {
        for (Body const& body : k_bodies) {
            SCOPED_TRACE(face.name + ", " + body.name);
            V const n = turned(face.solid, face.normal);
            V const from = restingOn(face, body) + n * 500.0;
            EXPECT_FALSE(firstHit(face.solid, moving(from, n * -499.0, body)).has_value());
            EXPECT_FALSE(firstHit(face.solid, moving(from, n * 300.0, body)).has_value());
        }
    }
}

// --- a set of solids ---

namespace {

StructurePrimitive cubeAt(double x) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = x;
    s.half_x_mm = 100.0;
    s.half_y_mm = 100.0;
    s.half_z_mm = 100.0;
    return s;
}

/// \brief A sphere body flying 10 m along +x from the origin.
MovingBody alongX() { return {.bottom_mm = {}, .motion_mm = k_x * 10000.0, .radius_mm = 50.0}; }

}  // namespace

TEST(FirstSolidHitTest, TheEarliestOfSeveralWinsWhateverItsIndex) {
    std::vector<StructurePrimitive> const solids = {cubeAt(5000.0), cubeAt(2000.0), cubeAt(3000.0),
                                                    cubeAt(-1000.0)};
    std::optional<SolidHit> const hit = firstSolidHit(solids, alongX());
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->solid_index, 1u);
    EXPECT_NEAR(hit->hit.t * 10000.0, 1850.0, k_near_mm);
    expectNear(hit->hit.normal, -k_x, 1e-5);
    EXPECT_NEAR(hit->hit.point_mm.x, 1900.0, k_near_mm);
}

TEST(FirstSolidHitTest, OnATieTheLowerIndexWins) {
    std::vector<StructurePrimitive> const solids = {cubeAt(5000.0), cubeAt(2000.0), cubeAt(2000.0)};
    std::optional<SolidHit> const hit = firstSolidHit(solids, alongX());
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->solid_index, 1u);
}

TEST(FirstSolidHitTest, SkippedSolidsAreNotSeen) {
    std::vector<StructurePrimitive> const solids = {cubeAt(5000.0), cubeAt(2000.0), cubeAt(3000.0)};
    std::array<std::size_t, 2> const near_two = {2, 1};
    std::optional<SolidHit> const hit = firstSolidHit(solids, alongX(), near_two);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->solid_index, 0u);
    std::array<std::size_t, 3> const all = {0, 1, 2};
    EXPECT_FALSE(firstSolidHit(solids, alongX(), all).has_value());
}

TEST(FirstSolidHitTest, ExtrasAreFoundAfterTheMapsSolidsAndCanBeSkipped) {
    GameMap map;
    map.structures = {cubeAt(5000.0), cubeAt(7000.0)};
    map.structure_grid = buildStructureGrid(map.structures);
    std::vector<StructurePrimitive> const extras = {cubeAt(6000.0), cubeAt(3000.0)};
    SolidSet const set{map, extras};
    ASSERT_NE(set.grid(), nullptr);
    std::optional<SolidHit> const hit = firstSolidHit(set, alongX());
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->solid_index, 3u);
    std::array<std::size_t, 1> const extra = {3};
    std::optional<SolidHit> const next = firstSolidHit(set, alongX(), extra);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->solid_index, 0u);
}

TEST(FirstSolidHitTest, AnEmptySetAndAClearPathHaveNoHit) {
    EXPECT_FALSE(firstSolidHit(SolidSet{}, alongX()).has_value());
    std::vector<StructurePrimitive> const behind = {cubeAt(-1000.0)};
    EXPECT_FALSE(firstSolidHit(behind, alongX()).has_value());
}

}  // namespace unbound
