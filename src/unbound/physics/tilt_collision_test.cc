/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// capsuleBoxOverlap and capsuleWedgeOverlap against a tilted box, tapered box and wedge: the
// tilted solid is the untilted twin rigidly turned (sphere rigidity), an upright capsule on a
// tilted top, an axis crossing the solid, an overhang, hit flags following the tilted shape, the
// dispatch, the support and nearest-surface queries, and step() on tilted solids.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_normal_tol = 1e-6;
constexpr double k_len_tol_mm = 1e-3;

Vec3<double> v3(double x, double y, double z) { return Vec3<double>{x, y, z}; }
Vec3<double> add(Vec3<double> const& a, Vec3<double> const& b) {
    return v3(a.x + b.x, a.y + b.y, a.z + b.z);
}
Vec3<double> scale(Vec3<double> const& a, double k) { return v3(a.x * k, a.y * k, a.z * k); }
double dotD(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3<Length> len(Vec3<double> const& mm_v) { return {mm_v.x * mm, mm_v.y * mm, mm_v.z * mm}; }
Vec3<double> mmOf(Vec3<Length> const& p) {
    return v3(p.x.numerical_value_in(mm), p.y.numerical_value_in(mm), p.z.numerical_value_in(mm));
}

// `local` (components along the structure's own axes) expressed in world by `axes`.
Vec3<double> applyAxes(StructureAxes const& a, Vec3<double> const& local) {
    return add(add(scale(a.x, local.x), scale(a.y, local.y)), scale(a.z, local.z));
}
Vec3<double> intoAxes(StructureAxes const& a, Vec3<double> const& world) {
    return v3(dotD(world, a.x), dotD(world, a.y), dotD(world, a.z));
}

void expectNormalNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(expected.x, actual.x, k_normal_tol);
    EXPECT_NEAR(expected.y, actual.y, k_normal_tol);
    EXPECT_NEAR(expected.z, actual.z, k_normal_tol);
}
void expectPointNear(Vec3<double> const& expected_mm, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected_mm.x * mm, actual.x, k_len_tol_mm * mm);
    EXPECT_QUANTITY_NEAR(expected_mm.y * mm, actual.y, k_len_tol_mm * mm);
    EXPECT_QUANTITY_NEAR(expected_mm.z * mm, actual.z, k_len_tol_mm * mm);
}

struct Hit {
    bool hit = false;
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
};

Hit overlap(StructurePrimitive const& s, Vec3<double> const& bottom_mm, Vec3<double> const& top_mm,
            double radius_mm) {
    Hit h;
    h.hit = s.kind == StructureKind::k_box
                ? capsuleBoxOverlap(len(bottom_mm), len(top_mm), radius_mm * mm, s, &h.normal,
                                    &h.penetration, &h.contact)
                : capsuleWedgeOverlap(len(bottom_mm), len(top_mm), radius_mm * mm, s, &h.normal,
                                      &h.penetration, &h.contact);
    return h;
}

Hit dispatched(StructurePrimitive const& s, Vec3<double> const& bottom_mm,
               Vec3<double> const& top_mm, double radius_mm) {
    Hit h;
    h.hit = capsuleStructureOverlap(len(bottom_mm), len(top_mm), radius_mm * mm, s, &h.normal,
                                    &h.penetration, &h.contact);
    return h;
}

StructurePrimitive solid(StructureKind kind, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = kind;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive untilted(StructurePrimitive s) {
    s.pitch_rad = 0.0;
    s.roll_rad = 0.0;
    return s;
}

// --- Rigidity -------------------------------------------------------------------------------

enum class Shape : std::uint8_t { k_box, k_tapered, k_wedge };

StructurePrimitive randomShape(Shape shape, std::mt19937_64& rng, int i) {
    std::uniform_real_distribution<double> half(300.0, 8000.0);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    StructurePrimitive s =
        solid(shape == Shape::k_wedge ? StructureKind::k_wedge : StructureKind::k_box, half(rng),
              half(rng), half(rng));
    if (shape == Shape::k_tapered) {
        std::uniform_real_distribution<double> inset(-0.4, 0.8);
        s.top_inset_neg_x_mm = inset(rng) * s.half_x_mm;
        s.top_inset_pos_x_mm = inset(rng) * s.half_x_mm;
        s.top_inset_neg_y_mm = inset(rng) * s.half_y_mm;
        s.top_inset_pos_y_mm = inset(rng) * s.half_y_mm;
    }
    s.center_x_mm = unit(rng) * 100'000.0;
    s.center_y_mm = unit(rng) * 100'000.0;
    s.center_z_mm = unit(rng) * 100'000.0;
    s.yaw_rad = unit(rng) * k_pi;
    // Every eighth shape takes a pitch of exactly +-pi/2, the authored range's ends.
    s.pitch_rad = i % 8 == 0 ? (i % 16 == 0 ? k_pi / 2 : -k_pi / 2) : unit(rng) * k_pi / 2;
    s.roll_rad = unit(rng) * k_pi;
    return s;
}

// Whether the sphere of `r` at local point `l` of the untilted twin is at least 1 mm from the
// hit/miss boundary and the probe point 1 mm from the solid's surface.
bool clearOfBoundaries(StructurePrimitive const& twin, Vec3<double> const& l, double r) {
    Vec3<double> const w = structureWorldPoint(twin, l);
    if (overlap(twin, w, w, r - 1.0).hit != overlap(twin, w, w, r + 1.0).hit) return false;
    Hit const probe = overlap(twin, w, w, 1.0);
    return !probe.hit || probe.penetration > 2.0 * mm;
}

void checkRigidity(Shape shape) {
    std::mt19937_64 rng(0x7117 + static_cast<int>(shape));
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    std::uniform_real_distribution<double> radius(200.0, 1200.0);
    int hits = 0;
    int inside = 0;
    int misses = 0;
    for (int i = 0; i < 400; ++i) {
        StructurePrimitive const s = randomShape(shape, rng, i);
        ASSERT_TRUE(structureTilted(s));
        StructurePrimitive const twin = untilted(s);
        StructureAxes const axes = structureAxes(s);
        StructureAxes const twin_axes = structureAxes(twin);
        for (int k = 0; k < 8; ++k) {
            double const r = radius(rng);
            Vec3<double> const l{unit(rng) * 1.4 * (s.half_x_mm + r),
                                 unit(rng) * 1.4 * (s.half_y_mm + r),
                                 unit(rng) * 1.4 * (s.half_z_mm + r)};
            if (!clearOfBoundaries(twin, l, r)) continue;
            Vec3<double> const w_twin = structureWorldPoint(twin, l);
            Vec3<double> const w = structureWorldPoint(s, l);
            Hit const expected = overlap(twin, w_twin, w_twin, r);
            Hit const got = overlap(s, w, w, r);
            ASSERT_EQ(expected.hit, got.hit) << "shape " << i << " sample " << k;
            if (!got.hit) {
                ++misses;
                continue;
            }
            (expected.penetration > r * mm ? inside : hits) += 1;
            EXPECT_QUANTITY_NEAR(expected.penetration, got.penetration, k_len_tol_mm * mm);
            expectNormalNear(applyAxes(axes, intoAxes(twin_axes, expected.normal)), got.normal);
            expectPointNear(
                structureWorldPoint(s, structureLocalPoint(twin, mmOf(expected.contact))),
                got.contact);
        }
    }
    // Setup: every class of the relation is exercised.
    EXPECT_GT(hits, 50);
    EXPECT_GT(inside, 50);
    EXPECT_GT(misses, 50);
}

TEST(TiltCollisionTest, TiltedBoxIsTheUntiltedTwinRigidlyTurnedForASphere) {
    checkRigidity(Shape::k_box);
}

TEST(TiltCollisionTest, TiltedTaperedBoxIsTheUntiltedTwinRigidlyTurnedForASphere) {
    checkRigidity(Shape::k_tapered);
}

TEST(TiltCollisionTest, TiltedWedgeIsTheUntiltedTwinRigidlyTurnedForASphere) {
    checkRigidity(Shape::k_wedge);
}

// --- Upright capsule on a tilted top ----------------------------------------------------------

constexpr double k_deg = k_pi / 180.0;

StructurePrimitive pitchedSlab(double pitch_rad) {
    StructurePrimitive s = solid(StructureKind::k_box, 6000.0, 6000.0, 1000.0);
    s.center_x_mm = 1000.0;
    s.center_y_mm = -2000.0;
    s.center_z_mm = 5000.0;
    s.yaw_rad = 0.4;
    s.pitch_rad = pitch_rad;
    return s;
}

// The bottom axis point of an upright capsule above the top face's centre whose lowest axis
// point lies `gap_mm` from the face plane along its normal.
Vec3<double> bottomAboveTop(StructurePrimitive const& s, double gap_mm) {
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const top_centre = structureWorldPoint(s, v3(0.0, 0.0, s.half_z_mm));
    return add(top_centre, v3(0.0, 0.0, gap_mm / axes.z.z));
}

TEST(TiltCollisionTest, UprightCapsuleOnAPitchedTopTakesTheTopNormalAndThePlaneGap) {
    StructurePrimitive const s = pitchedSlab(10.0 * k_deg);
    StructureAxes const axes = structureAxes(s);
    constexpr double k_r = 400.0;
    for (double const gap : {50.0, 200.0, 390.0}) {
        Vec3<double> const bottom = bottomAboveTop(s, gap);
        Hit const h = overlap(s, bottom, add(bottom, v3(0, 0, 1200.0)), k_r);
        ASSERT_TRUE(h.hit) << gap;
        expectNormalNear(axes.z, h.normal);
        EXPECT_QUANTITY_NEAR((k_r - gap) * mm, h.penetration, k_len_tol_mm * mm) << gap;
    }
}

TEST(TiltCollisionTest, UprightCapsuleLiftedClearOfAPitchedTopMisses) {
    StructurePrimitive const s = pitchedSlab(10.0 * k_deg);
    constexpr double k_r = 400.0;
    for (double const gap : {k_r + 1.0, 2.0 * k_r + 1.0}) {
        Vec3<double> const bottom = bottomAboveTop(s, gap);
        EXPECT_FALSE(overlap(s, bottom, add(bottom, v3(0, 0, 1200.0)), k_r).hit) << gap;
    }
}

// --- Axis crossing the solid ------------------------------------------------------------------

TEST(TiltCollisionTest, AxisThroughARolledBoxExitsThroughOneFace) {
    StructurePrimitive s = solid(StructureKind::k_box, 3000.0, 2000.0, 1000.0);
    s.center_x_mm = 500.0;
    s.center_y_mm = 700.0;
    s.center_z_mm = 4000.0;
    s.roll_rad = 45.0 * k_deg;
    StructureAxes const axes = structureAxes(s);
    constexpr double k_r = 300.0;
    for (double const dx : {0.0, 1500.0, -800.0}) {
        Vec3<double> const bottom{s.center_x_mm + dx, s.center_y_mm, s.center_z_mm - 6000.0};
        Hit const h = overlap(s, bottom, add(bottom, v3(0, 0, 12000.0)), k_r);
        ASSERT_TRUE(h.hit) << dx;
        EXPECT_GT(h.penetration, k_r * mm) << dx;
        bool on_a_face_normal = false;
        for (Vec3<double> const& a : {axes.x, axes.y, axes.z}) {
            for (double const sign : {1.0, -1.0}) {
                Vec3<double> const n = scale(a, sign);
                on_a_face_normal = on_a_face_normal || (std::abs(n.x - h.normal.x) < k_normal_tol &&
                                                        std::abs(n.y - h.normal.y) < k_normal_tol &&
                                                        std::abs(n.z - h.normal.z) < k_normal_tol);
            }
        }
        EXPECT_TRUE(on_a_face_normal) << dx;
        Vec3<double> const c = mmOf(h.contact);
        EXPECT_TRUE(structureContainsPoint(s, c)) << dx;
        EXPECT_FALSE(structureContainsPoint(s, add(c, h.normal))) << dx;
    }
}

// --- Overhang ---------------------------------------------------------------------------------

StructurePrimitive overhangWedge(double hx, double hz, double cz) {
    StructurePrimitive s = solid(StructureKind::k_wedge, hx, 3000.0, hz);
    s.center_z_mm = cz;
    s.roll_rad = k_pi;
    return s;
}

// The slope face's outward normal in world: in the local frame the ramp face through (-hx, -hz)
// and (hx, hz) faces local (-hz, 0, hx).
Vec3<double> slopeNormal(StructurePrimitive const& s) {
    double const k = std::hypot(s.half_x_mm, s.half_z_mm);
    return applyAxes(structureAxes(s), v3(-s.half_z_mm / k, 0.0, s.half_x_mm / k));
}

TEST(TiltCollisionTest, CapsuleRisingUnderAnUpsideDownWedgeIsPushedDownOffItsSlope) {
    StructurePrimitive const s = overhangWedge(4000.0, 1000.0, 5000.0);
    constexpr double k_r = 400.0;
    // At local x = 0 the slope passes through the centre; a capsule top 100 mm below it.
    Vec3<double> const top{0.0, 0.0, s.center_z_mm - 100.0};
    Hit const h = overlap(s, add(top, v3(0, 0, -1200.0)), top, k_r);
    ASSERT_TRUE(h.hit);
    EXPECT_LT(h.normal.z, 0.0);
    expectNormalNear(slopeNormal(s), h.normal);
}

// --- Hit flags follow the tilted shape --------------------------------------------------------

// A flat slab rolled upright: the twin spans |z| <= 500, |y| <= 3000; the tilted one |y| <= 500,
// |z| <= 3000.
StructurePrimitive standingSlab() {
    StructurePrimitive s = solid(StructureKind::k_box, 3000.0, 3000.0, 500.0);
    s.roll_rad = k_pi / 2;
    return s;
}

TEST(TiltCollisionTest, CapsuleTheTwinWouldTouchMissesTheTiltedBox) {
    StructurePrimitive const s = standingSlab();
    Vec3<double> const bottom{0.0, 2000.0, -200.0};
    Vec3<double> const top{0.0, 2000.0, 200.0};
    ASSERT_TRUE(overlap(untilted(s), bottom, top, 400.0).hit);
    EXPECT_FALSE(overlap(s, bottom, top, 400.0).hit);
}

TEST(TiltCollisionTest, CapsuleTheTwinWouldMissHitsTheTiltedBox) {
    StructurePrimitive const s = standingSlab();
    Vec3<double> const bottom{0.0, 0.0, 1800.0};
    Vec3<double> const top{0.0, 0.0, 2200.0};
    ASSERT_FALSE(overlap(untilted(s), bottom, top, 400.0).hit);
    EXPECT_TRUE(overlap(s, bottom, top, 400.0).hit);
}

TEST(TiltCollisionTest, CapsuleTheTwinWouldTouchMissesTheTiltedWedge) {
    // A wedge rolled upright: its footprint |y| <= 3000 stands up along world z.
    StructurePrimitive s = solid(StructureKind::k_wedge, 3000.0, 3000.0, 500.0);
    s.roll_rad = k_pi / 2;
    Vec3<double> const bottom{2000.0, 2000.0, -200.0};
    Vec3<double> const top{2000.0, 2000.0, 200.0};
    ASSERT_TRUE(overlap(untilted(s), bottom, top, 400.0).hit);
    EXPECT_FALSE(overlap(s, bottom, top, 400.0).hit);
}

// --- Dispatch ---------------------------------------------------------------------------------

void expectSame(Hit const& a, Hit const& b) {
    ASSERT_EQ(a.hit, b.hit);
    if (!a.hit) return;
    EXPECT_EQ(a.normal.x, b.normal.x);
    EXPECT_EQ(a.normal.y, b.normal.y);
    EXPECT_EQ(a.normal.z, b.normal.z);
    EXPECT_QUANTITY_EQ(a.penetration, b.penetration);
    EXPECT_QUANTITY_EQ(a.contact.x, b.contact.x);
    EXPECT_QUANTITY_EQ(a.contact.y, b.contact.y);
    EXPECT_QUANTITY_EQ(a.contact.z, b.contact.z);
}

TEST(TiltCollisionTest, DispatchReturnsThePerKindResultForTiltedShapes) {
    std::mt19937_64 rng(0xD15);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    int hits = 0;
    for (Shape const shape : {Shape::k_box, Shape::k_tapered, Shape::k_wedge}) {
        for (int i = 0; i < 40; ++i) {
            StructurePrimitive const s = randomShape(shape, rng, i);
            for (int k = 0; k < 8; ++k) {
                Vec3<double> const l{unit(rng) * 1.4 * s.half_x_mm, unit(rng) * 1.4 * s.half_y_mm,
                                     unit(rng) * 1.4 * s.half_z_mm};
                Vec3<double> const bottom = structureWorldPoint(s, l);
                Vec3<double> const top = add(bottom, v3(0, 0, 1000.0));
                Hit const direct = overlap(s, bottom, top, 500.0);
                hits += direct.hit ? 1 : 0;
                expectSame(direct, dispatched(s, bottom, top, 500.0));
            }
        }
    }
    EXPECT_GT(hits, 50);
}

TEST(TiltCollisionTest, PitchAndRollLeaveArcFrustumSphereAndBendUnchanged) {
    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.radius_mm = 3000.0;
    arc.sweep_rad = k_pi / 2;
    arc.length_mm = 4000.0;
    arc.yaw_rad = 0.3;
    StructurePrimitive frustum;
    frustum.kind = StructureKind::k_frustum;
    frustum.radius_mm = 2000.0;
    frustum.top_radius_mm = 1000.0;
    frustum.half_z_mm = 2000.0;
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.radius_mm = 2000.0;
    StructurePrimitive bend;
    bend.kind = StructureKind::k_bend;
    bend.radius_mm = 2000.0;
    bend.sweep_rad = k_pi / 2;
    bend.bend_radius_mm = 5000.0;
    bend.bend_rad = k_pi / 2;
    int hits = 0;
    for (StructurePrimitive const& flat : {arc, frustum, sphere, bend}) {
        StructurePrimitive tilted = flat;
        tilted.pitch_rad = 0.6;
        tilted.roll_rad = -1.1;
        for (double x = -6000.0; x <= 6000.0; x += 1500.0) {
            for (double z = -4000.0; z <= 4000.0; z += 1000.0) {
                Vec3<double> const bottom{x, 0.5 * x, z};
                Vec3<double> const top = add(bottom, v3(0, 0, 1000.0));
                Hit const a = dispatched(flat, bottom, top, 400.0);
                hits += a.hit ? 1 : 0;
                expectSame(a, dispatched(tilted, bottom, top, 400.0));
            }
        }
    }
    EXPECT_GT(hits, 20);
}

// --- Queries ----------------------------------------------------------------------------------

TEST(TiltCollisionTest, SupportOnAGentlyPitchedTopButNotOnASteepOne) {
    constexpr double k_r = 400.0;
    {
        std::vector<StructurePrimitive> const solids{pitchedSlab(10.0 * k_deg)};
        StructureAxes const axes = structureAxes(solids[0]);
        Vec3<double> const bottom = bottomAboveTop(solids[0], k_r - 1.0);
        StructureSupport const sup = classifyStructureSupport(
            solids, len(bottom), len(add(bottom, v3(0, 0, 1200.0))), k_r * mm);
        ASSERT_TRUE(sup.supported);
        expectNormalNear(axes.z, sup.normal);
        EXPECT_NEAR(std::cos(10.0 * k_deg), sup.normal.z, k_normal_tol);
    }
    {
        std::vector<StructurePrimitive> const solids{pitchedSlab(70.0 * k_deg)};
        ASSERT_LT(structureAxes(solids[0]).z.z, k_walk_support_cos);
        Vec3<double> const bottom = bottomAboveTop(solids[0], k_r - 1.0);
        ASSERT_TRUE(overlap(solids[0], bottom, add(bottom, v3(0, 0, 1200.0)), k_r).hit);
        EXPECT_FALSE(classifyStructureSupport(solids, len(bottom),
                                              len(add(bottom, v3(0, 0, 1200.0))), k_r * mm)
                         .supported);
    }
}

TEST(TiltCollisionTest, NearestSurfaceAboveATiltedFaceIsItsNormalAndPlaneDistance) {
    StructurePrimitive s = pitchedSlab(25.0 * k_deg);
    s.roll_rad = -15.0 * k_deg;
    std::vector<StructurePrimitive> const solids{s};
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const foot = structureWorldPoint(s, v3(800.0, -500.0, s.half_z_mm));
    Vec3<double> const query = add(foot, scale(axes.z, 700.0));
    NearestSurface const n = nearestStructureSurface(solids, len(query), 5000.0 * mm);
    ASSERT_TRUE(n.found);
    expectNormalNear(axes.z, n.normal);
    EXPECT_QUANTITY_NEAR(700.0 * mm, n.distance, k_len_tol_mm * mm);
    expectPointNear(foot, n.point);
}

// --- Smoke: step() on tilted solids, every suit -----------------------------------------------

constexpr suit::SuitType k_suit_types[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy};

PlayerState agentAt(suit::SuitType type, Vec3<double> const& feet_mm) {
    PlayerState p;
    p.spawn.agent_id = 1;
    p.spawn.suit_type = type;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.vitals.armor = suit::describe(type).armor;
    Vec3Point<ExactLength> const feet{exactLengthFromMm(std::llround(feet_mm.x)),
                                      exactLengthFromMm(std::llround(feet_mm.y)),
                                      exactLengthFromMm(std::llround(feet_mm.z))};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    return p;
}

Vec3<double> feetMm(PlayerState const& p) {
    return v3(static_cast<double>(toMillimeters(p.live.body.position.x)),
              static_cast<double>(toMillimeters(p.live.body.position.y)),
              static_cast<double>(toMillimeters(p.live.body.position.z)));
}

int ticksFor(double seconds) {
    return static_cast<int>(seconds * 1e9 / static_cast<double>(k_physics_tick_ns));
}

// Runs `seconds` of step() and calls `each(state)` after every tick.
template <typename Each>
PlayerState run(PlayerState p, PlayerInputState const& in, GameMap const& map,
                std::span<StructurePrimitive const> solids, double seconds, Each each) {
    for (int t = 0; t < ticksFor(seconds); ++t) {
        TickPoint const now = tickFromNanos(k_physics_tick_ns * (t + 1));
        p = step(p, AgentInput{in}, now, map, freeHeading(), solids).state;
        each(p);
    }
    return p;
}

StructurePrimitive smokeSlab(double pitch_rad, double cz) {
    StructurePrimitive s = solid(StructureKind::k_box, 12'000.0, 12'000.0, 500.0);
    s.center_z_mm = cz;
    s.pitch_rad = pitch_rad;
    return s;
}

TEST(TiltCollisionSmokeTest, EverySuitDroppedOnAGentlyPitchedBoxIsGroundedOnItsTop) {
    GameMap const map = wideFlatFloor();
    std::vector<StructurePrimitive> const solids{smokeSlab(10.0 * k_deg, 4000.0)};
    StructurePrimitive const& s = solids[0];
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const top_centre = structureWorldPoint(s, v3(0.0, 0.0, s.half_z_mm));
    for (suit::SuitType const type : k_suit_types) {
        PlayerState const end =
            run(agentAt(type, add(top_centre, v3(0, 0, 1500.0))), PlayerInputState{}, map, solids,
                2.0, [](PlayerState const&) {});
        EXPECT_TRUE(end.live.body.grounded) << static_cast<int>(type);
        Capsule const c = suitCapsule(type);
        double const r = c.radius_mm.numerical_value_in(mm);
        Vec3<double> const bottom = add(feetMm(end), v3(0, 0, r));
        Vec3<double> const top = add(bottom, v3(0, 0, c.segment_length_mm.numerical_value_in(mm)));
        Hit const h = overlap(s, bottom, top, r + k_ground_epsilon_mm);
        ASSERT_TRUE(h.hit) << static_cast<int>(type);
        expectNormalNear(axes.z, h.normal);
    }
}

TEST(TiltCollisionSmokeTest, EverySuitDroppedOnASteeplyPitchedBoxIsNeverGroundedOnIt) {
    GameMap const map = wideFlatFloor();
    // Raised so its low edge stays above a body standing on the floor.
    std::vector<StructurePrimitive> const solids{smokeSlab(70.0 * k_deg, 16'000.0)};
    StructurePrimitive const& s = solids[0];
    Vec3<double> const top_centre = structureWorldPoint(s, v3(0.0, 0.0, s.half_z_mm));
    for (suit::SuitType const type : k_suit_types) {
        int grounded_off_floor = 0;
        run(agentAt(type, add(top_centre, v3(0, 0, 1500.0))), PlayerInputState{}, map, solids, 3.0,
            [&](PlayerState const& p) {
                if (p.live.body.grounded && feetMm(p).z > 100.0) ++grounded_off_floor;
            });
        EXPECT_EQ(0, grounded_off_floor) << static_cast<int>(type);
    }
}

TEST(TiltCollisionSmokeTest, EverySuitJettingUpUnderAnUpsideDownWedgeStopsBelowIt) {
    GameMap const map = wideFlatFloor();
    // A wide, gently sloped underside: z = center_z - x * half_z / half_x (roll pi).
    std::vector<StructurePrimitive> const solids{overhangWedge(30'000.0, 1000.0, 5000.0)};
    StructurePrimitive const& s = solids[0];
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    for (suit::SuitType const type : k_suit_types) {
        Capsule const c = suitCapsule(type);
        double const height =
            2.0 * c.radius_mm.numerical_value_in(mm) + c.segment_length_mm.numerical_value_in(mm);
        double max_head = -1e18;
        double worst_excess = -1e18;
        run(agentAt(type, v3(0, 0, 0)), in, map, solids, 3.0, [&](PlayerState const& p) {
            Vec3<double> const f = feetMm(p);
            double const head = f.z + height;
            double const underside = s.center_z_mm - f.x * s.half_z_mm / s.half_x_mm;
            max_head = std::max(max_head, head);
            worst_excess = std::max(worst_excess, head - underside);
        });
        ASSERT_GT(max_head, s.center_z_mm - 1500.0) << "setup: must reach the wedge";
        EXPECT_LE(worst_excess, k_ground_epsilon_mm) << static_cast<int>(type);
    }
}

}  // namespace
}  // namespace unbound
