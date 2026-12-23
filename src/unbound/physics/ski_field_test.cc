/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ski_field.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/floor_under.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// physics/ski_field.hpp's pure functions, from their Doxygen. Seeds are read from constants.hpp,
// never restated.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
Vec3<double> const k_up{0.0, 0.0, 1.0};

Capsule lightCapsule() { return suitCapsule(suit::SuitType::k_light); }
double lightRadiusMm() { return lightCapsule().radiusMm().numerical_value_in(mm); }

Vec3<Length> feetMm(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    double const c = dot(a, b) / (magnitude(a) * magnitude(b));
    return std::acos(std::clamp(c, -1.0, 1.0));
}

double maxHeadingStep() {
    return (k_ski_heading_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
}

// A tall box whose -x face stands at x = k_wall_face_x_mm, spanning y, z in [0, 6000] mm.
constexpr double k_wall_face_x_mm = 5500.0;
StructurePrimitive plumbWall() {
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_wall_face_x_mm + 1000.0;
    wall.center_z_mm = 3000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 7000.0;
    wall.half_z_mm = 3000.0;
    return wall;
}

GameMap floorWithWall() {
    GameMap map = flatFloor();
    map.structures.push_back(plumbWall());
    return map;
}

// A terrain plane rising along +x at `deg` degrees, its baked normal the plane's own.
GameMap slopeAt(double deg) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    double const slope = std::tan(deg * k_deg);
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x, double) { return slope * x; }));
    buildRegionIndex(&map);
    return map;
}

// Feet this far beside the wall's face (capsule surface to face), high enough above the floor
// that the floor is out of range.
Vec3<Length> besideWall(double gap_mm, double z_mm = 2000.0) {
    return feetMm(k_wall_face_x_mm - lightRadiusMm() - gap_mm, 0.0, z_mm);
}

PlayerState lightAt(Vec3<Length> const& feet) {
    PlayerState p;
    p.spawn.suit_type = suit::SuitType::k_light;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(feet.x.numerical_value_in(mm))),
                               exactLengthFromMm(std::llround(feet.y.numerical_value_in(mm))),
                               exactLengthFromMm(std::llround(feet.z.numerical_value_in(mm)))};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// --- skiUp ---

TEST(SkiUpTest, IsWorldUpForAnyState) {
    PlayerState plain;
    PlayerState locked = lightAt(besideWall(50.0));
    locked.live.body.ski_locked = true;
    locked.live.body.skiing = true;
    locked.live.body.ski_normal = Vec3<double>{-1.0, 0.0, 0.0};
    locked.live.body.ski_heading = Vec3<double>{0.0, 1.0, 0.0};
    for (PlayerState const& s : {plain, locked}) {
        Vec3<double> const up = skiUp(s);
        EXPECT_EQ(up.x, 0.0);
        EXPECT_EQ(up.y, 0.0);
        EXPECT_EQ(up.z, 1.0);
    }
}

// --- skiSurface ---

TEST(SkiSurfaceTest, FlatTerrainIsFoundWithinRangeAndNotBeyond) {
    GameMap const map = flatFloor();
    for (Length const z : {Length{0.0 * mm}, Length{k_ski_layer}, Length{k_ski_range - 1.0 * mm}}) {
        SkiSurface const s = skiSurface(map, map.structures, Vec3<Length>{0.0 * mm, 0.0 * mm, z},
                                        lightCapsule(), k_up);
        ASSERT_TRUE(s.found) << z;
        EXPECT_EQ(s.kind, SkiSurfaceKind::k_terrain);
        EXPECT_NEAR(s.normal.z, 1.0, 1e-9);
        EXPECT_QUANTITY_NEAR(z, s.distance, 0.01 * mm);
    }
    SkiSurface const beyond =
        skiSurface(map, map.structures, Vec3<Length>{0.0 * mm, 0.0 * mm, k_ski_range + 1.0 * mm},
                   lightCapsule(), k_up);
    EXPECT_FALSE(beyond.found);
    EXPECT_EQ(beyond.kind, SkiSurfaceKind::k_none);
}

TEST(SkiSurfaceTest, APlumbWallBesideTheCapsuleHasAHorizontalNormalAndItsGapAsDistance) {
    GameMap const map = floorWithWall();
    double previous_mm = -1.0;
    for (double const gap : {50.0, 200.0, 400.0}) {
        SkiSurface const s = skiSurface(map, map.structures, besideWall(gap), lightCapsule(), k_up);
        ASSERT_TRUE(s.found) << gap;
        EXPECT_EQ(s.kind, SkiSurfaceKind::k_structure);
        EXPECT_NEAR(s.normal.x, -1.0, 1e-6);
        EXPECT_NEAR(s.normal.z, 0.0, 1e-6);
        EXPECT_QUANTITY_NEAR(gap * mm, s.distance, 1.0 * mm);
        double const d = s.distance.numerical_value_in(mm);
        EXPECT_GT(d, previous_mm);
        previous_mm = d;
    }
    double const beyond_gap = (k_ski_range + 100.0 * mm).numerical_value_in(mm);
    EXPECT_FALSE(
        skiSurface(map, map.structures, besideWall(beyond_gap), lightCapsule(), k_up).found);
}

TEST(SkiSurfaceTest, InAFloorWallCornerTheNearerSurfaceWins) {
    GameMap const map = floorWithWall();
    SkiSurface const floor_nearer =
        skiSurface(map, map.structures, besideWall(300.0, 100.0), lightCapsule(), k_up);
    ASSERT_TRUE(floor_nearer.found);
    EXPECT_EQ(floor_nearer.kind, SkiSurfaceKind::k_terrain);
    EXPECT_NEAR(floor_nearer.normal.z, 1.0, 1e-9);

    SkiSurface const wall_nearer =
        skiSurface(map, map.structures, besideWall(50.0, 400.0), lightCapsule(), k_up);
    ASSERT_TRUE(wall_nearer.found);
    EXPECT_EQ(wall_nearer.kind, SkiSurfaceKind::k_structure);
    EXPECT_NEAR(wall_nearer.normal.x, -1.0, 1e-6);
}

TEST(SkiSurfaceTest, AnOverhangOrCeilingNeverBearsTheField) {
    // A slab whose underside is 100 mm above the light's head, floor out of range below.
    GameMap ceiling = flatFloor();
    double const head_mm = 2000.0 + lightCapsule().heightMm().numerical_value_in(mm);
    StructurePrimitive slab;
    slab.kind = StructureKind::k_box;
    slab.center_z_mm = head_mm + 100.0 + 500.0;
    slab.half_x_mm = 3000.0;
    slab.half_y_mm = 3000.0;
    slab.half_z_mm = 500.0;
    ceiling.structures.push_back(slab);
    EXPECT_FALSE(
        skiSurface(ceiling, ceiling.structures, feetMm(0.0, 0.0, 2000.0), lightCapsule(), k_up)
            .found);

    // An inverted cone: its side overhangs ~20 deg past vertical (normal.z ~ -0.35).
    GameMap cone = flatFloor();
    StructurePrimitive frustum;
    frustum.kind = StructureKind::k_frustum;
    frustum.center_z_mm = 4000.0;
    frustum.half_z_mm = 2000.0;
    frustum.radius_mm = 500.0;
    frustum.top_radius_mm = 2000.0;
    cone.structures.push_back(frustum);
    // Beside the side at mid height (side radius 1250 mm at z = 4000), 100 mm off it.
    double const x = 1250.0 + 100.0 + lightRadiusMm();
    double const feet_z = 4000.0 - 0.5 * lightCapsule().heightMm().numerical_value_in(mm);
    EXPECT_FALSE(
        skiSurface(cone, cone.structures, feetMm(x, 0.0, feet_z), lightCapsule(), k_up).found);
}

TEST(SkiSurfaceTest, ARegionShaftWallIsFoundAsARegion) {
    // flatSlabWithShaft: a void shaft of radius 3000 mm through the slab z = [3000, 4000] mm.
    GameMap const map = flatSlabWithShaft();
    Vec3<Length> const feet = feetMm(3000.0 - lightRadiusMm() - 100.0, 0.0, 3500.0);
    SkiSurface const s = skiSurface(map, map.structures, feet, lightCapsule(), k_up);
    ASSERT_TRUE(s.found);
    EXPECT_EQ(s.kind, SkiSurfaceKind::k_region);
    EXPECT_LT(s.normal.x, -0.9);
    EXPECT_NEAR(s.normal.z, 0.0, 1e-6);
    EXPECT_LE(s.distance, k_ski_range);
}

// A body a little inside two flush solids: the face it is over counts, not the edge of the
// neighbour the face covers.
void expectTheFaceAtAJoint(std::vector<StructurePrimitive> const& pieces, double ride_mm,
                           bool bowl) {
    constexpr double k_inside_mm = 0.2;
    GameMap map = wideFlatFloor();
    for (StructurePrimitive const& piece : pieces) map.structures.push_back(piece);
    double const centre_z = pieces.front().center_z_mm;
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Capsule const c = suitCapsule(t);
        double const r = c.radiusMm().numerical_value_in(mm);
        for (double const up_the_wall : {10.0, 30.0, 50.0, 65.0}) {
            for (double const past : {-20.0, -3.0, -0.5, 0.5, 3.0, 20.0}) {
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(t) << ", " << up_the_wall
                             << " deg up the wall, " << past << " mm past the joint");
                double const reach = ride_mm - r + k_inside_mm;
                double const out = reach * std::sin(up_the_wall * k_deg);
                double const x = bowl ? std::sqrt(out * out - past * past) : out;
                Vec3<double> const sphere{x, past, -reach * std::cos(up_the_wall * k_deg)};
                // Both faces look at the pipe's axis or the bowl's centre.
                Vec3<double> const face =
                    normalized(Vec3<double>{-sphere.x, bowl ? -sphere.y : 0.0, -sphere.z});
                SkiSurface const s =
                    skiSurface(map, map.structures,
                               feetMm(sphere.x, sphere.y, centre_z + sphere.z - r), c, k_up);
                ASSERT_TRUE(s.found);
                EXPECT_EQ(s.kind, SkiSurfaceKind::k_structure);
                EXPECT_NEAR(magnitude(s.normal - face), 0.0, 1e-3);
                EXPECT_QUANTITY_EQ(0.0 * mm, s.distance);
            }
        }
    }
}

TEST(SkiSurfaceTest, AtTheJointOfTwoFlushPipesTheFaceWins) {
    constexpr double k_ride_mm = 6000.0;
    StructurePrimitive before;
    before.kind = StructureKind::k_arc;
    before.center_y_mm = -3000.0;
    before.center_z_mm = 8000.0;
    before.radius_mm = k_ride_mm;
    before.sweep_start_rad = -90.0 * k_deg;
    before.sweep_rad = 180.0 * k_deg;
    before.length_mm = 6000.0;
    StructurePrimitive after = before;
    after.center_y_mm = 3000.0;
    expectTheFaceAtAJoint({before, after}, k_ride_mm, false);
    expectTheFaceAtAJoint({after, before}, k_ride_mm, false);
}

TEST(SkiSurfaceTest, AtTheJointOfTwoHalvesOfABowlTheFaceWins) {
    constexpr double k_ride_mm = 6000.0;
    StructurePrimitive before;
    before.kind = StructureKind::k_bend;
    before.center_z_mm = 8000.0;
    before.radius_mm = k_ride_mm;
    before.sweep_rad = 90.0 * k_deg;
    before.bend_rad = 180.0 * k_deg;
    before.yaw_rad = -180.0 * k_deg;
    StructurePrimitive after = before;
    after.yaw_rad = 0.0;
    expectTheFaceAtAJoint({before, after}, k_ride_mm, true);
    expectTheFaceAtAJoint({after, before}, k_ride_mm, true);
}

// --- isSkiLockFace ---

Vec3<double> faceAt(double steepness_deg) {
    return Vec3<double>{std::sin(steepness_deg * k_deg), 0.0, std::cos(steepness_deg * k_deg)};
}

TEST(IsSkiLockFaceTest, PlumbAndSeventyDegreeFacesLock) {
    EXPECT_TRUE(isSkiLockFace(Vec3<double>{1.0, 0.0, 0.0}, k_up));
    EXPECT_TRUE(isSkiLockFace(Vec3<double>{0.0, -1.0, 0.0}, k_up));
    EXPECT_TRUE(isSkiLockFace(faceAt(70.0), k_up));
}

TEST(IsSkiLockFaceTest, SixtyDegreesExactlyAndShallowerDoNotLock) {
    EXPECT_FALSE(isSkiLockFace(faceAt(55.0), k_up));
    // dot(normal, up) == k_ski_lock_max_up_cos exactly: the bound is strict.
    double const c = k_ski_lock_max_up_cos;
    EXPECT_FALSE(isSkiLockFace(Vec3<double>{std::sqrt(1.0 - c * c), 0.0, c}, k_up));
    EXPECT_FALSE(isSkiLockFace(k_up, k_up));
}

TEST(IsSkiLockFaceTest, AnOverhangLocksOnlyWithinTheSlack) {
    double const s = k_ski_overhang_slack;
    EXPECT_TRUE(isSkiLockFace(Vec3<double>{std::sqrt(1.0 - s * s), 0.0, -s}, k_up));
    double const beyond = 2.0 * s;
    EXPECT_FALSE(isSkiLockFace(Vec3<double>{std::sqrt(1.0 - beyond * beyond), 0.0, -beyond}, k_up));
    EXPECT_FALSE(isSkiLockFace(Vec3<double>{0.0, 0.0, -1.0}, k_up));
}

// --- skiLayerAccel ---

Speed const k_rest = 0.0 * m / s;

TEST(SkiLayerAccelTest, IsZeroAtTheLayerAtRest) {
    EXPECT_QUANTITY_NEAR(0.0 * m / (s * s), skiLayerAccel(k_ski_layer, k_rest), 1e-9 * m / (s * s));
}

TEST(SkiLayerAccelTest, PushesAwayBelowAndPullsTowardAbove) {
    EXPECT_GT(skiLayerAccel(k_ski_layer - 10.0 * mm, k_rest), 0.0 * m / (s * s));
    EXPECT_LT(skiLayerAccel(k_ski_layer + 10.0 * mm, k_rest), 0.0 * m / (s * s));
}

TEST(SkiLayerAccelTest, SaturatesAtTheCapFarFromTheLayer) {
    EXPECT_QUANTITY_NEAR(Acceleration{k_ski_layer_max_accel}, skiLayerAccel(0.0 * mm, k_rest),
                         1e-9 * m / (s * s));
    EXPECT_QUANTITY_NEAR(-Acceleration{k_ski_layer_max_accel},
                         skiLayerAccel(k_ski_layer + 10.0 * k_ski_layer_ramp, k_rest),
                         1e-9 * m / (s * s));
    // Never beyond the cap, at any distance or speed.
    for (double d_mm : {0.0, 50.0, 100.0, 150.0, 400.0}) {
        for (double v : {-30.0, -1.0, 0.0, 1.0, 30.0}) {
            Acceleration const a = skiLayerAccel(d_mm * mm, v * m / s);
            EXPECT_LE(a, Acceleration{k_ski_layer_max_accel} + 1e-9 * m / (s * s));
            EXPECT_GE(a, -Acceleration{k_ski_layer_max_accel} - 1e-9 * m / (s * s));
        }
    }
}

TEST(SkiLayerAccelTest, IsNonIncreasingInDistanceAndInNormalSpeed) {
    for (double v : {-2.0, 0.0, 2.0}) {
        Acceleration previous = skiLayerAccel(0.0 * mm, v * m / s);
        for (double d_mm = 5.0; d_mm <= 500.0; d_mm += 5.0) {
            Acceleration const a = skiLayerAccel(d_mm * mm, v * m / s);
            EXPECT_LE(a, previous) << d_mm << " mm, " << v << " m/s";
            previous = a;
        }
    }
    for (double d_mm : {60.0, 100.0, 140.0}) {
        Acceleration previous = skiLayerAccel(d_mm * mm, -5.0 * m / s);
        for (double v = -4.9; v <= 5.0; v += 0.1) {
            Acceleration const a = skiLayerAccel(d_mm * mm, v * m / s);
            EXPECT_LE(a, previous) << d_mm << " mm, " << v << " m/s";
            previous = a;
        }
    }
}

TEST(SkiLayerAccelTest, ApproachingPushesAwayHarderThanRestOrReceding) {
    Acceleration const approaching = skiLayerAccel(k_ski_layer, -0.05 * m / s);
    Acceleration const rest = skiLayerAccel(k_ski_layer, k_rest);
    Acceleration const receding = skiLayerAccel(k_ski_layer, 0.05 * m / s);
    EXPECT_GT(approaching, rest);
    EXPECT_GT(rest, receding);
    EXPECT_GT(approaching, 0.0 * m / (s * s));
}

// --- stepSkiHeading ---

Vec3<double> yawDir(double deg) {
    return Vec3<double>{std::cos(deg * k_deg), std::sin(deg * k_deg), 0.0};
}

TEST(StepSkiHeadingTest, EveryOutputIsUnitInThePlaneAndWithinTheRateLimit) {
    Vec3<double> const tilted_normal = normalized(Vec3<double>{0.3, -0.2, 1.0});
    for (Vec3<double> const& normal : {k_up, tilted_normal}) {
        for (double const offset : {0.5, 45.0, 90.0, 179.0, -0.5, -45.0, -90.0, -179.0}) {
            Vec3<double> const heading = yawDir(10.0);
            Vec3<double> const command = yawDir(10.0 + offset);
            Vec3<double> const out = stepSkiHeading(heading, command, normal);
            Vec3<double> const projected_in = normalized(heading - normal * dot(heading, normal));
            EXPECT_NEAR(magnitude(out), 1.0, 1e-9) << offset;
            EXPECT_NEAR(dot(out, normal), 0.0, 1e-9) << offset;
            EXPECT_LE(angleBetween(out, projected_in), maxHeadingStep() + 1e-9) << offset;
        }
    }
}

TEST(StepSkiHeadingTest, NeverOvershootsTheCommandAndTurnsTowardIt) {
    for (double const offset : {0.01, 0.5, 45.0, -0.01, -45.0}) {
        Vec3<double> const heading = yawDir(0.0);
        Vec3<double> const command = yawDir(offset);
        Vec3<double> const out = stepSkiHeading(heading, command, k_up);
        double const before = std::abs(offset) * k_deg;
        EXPECT_LE(angleBetween(out, command), before + 1e-12) << offset;
        EXPECT_LE(angleBetween(out, heading), before + 1e-12) << offset;
        // Same side of the heading as the command (no overshoot past it, no turn away).
        EXPECT_GE(cross(heading, out).z * offset, 0.0) << offset;
    }
}

TEST(StepSkiHeadingTest, ACommandEqualToTheHeadingLeavesItUnchanged) {
    Vec3<double> const heading = yawDir(33.0);
    Vec3<double> const out = stepSkiHeading(heading, heading, k_up);
    EXPECT_NEAR(out.x, heading.x, 1e-12);
    EXPECT_NEAR(out.y, heading.y, 1e-12);
    EXPECT_NEAR(out.z, heading.z, 1e-12);
}

TEST(StepSkiHeadingTest, ACommandWithNoInPlaneComponentLeavesTheHeadingUnchanged) {
    Vec3<double> const heading = yawDir(-20.0);
    for (Vec3<double> const& command : {k_up, Vec3<double>{0.0, 0.0, -3.0}, Vec3<double>{}}) {
        Vec3<double> const out = stepSkiHeading(heading, command, k_up);
        EXPECT_NEAR(out.x, heading.x, 1e-12);
        EXPECT_NEAR(out.y, heading.y, 1e-12);
        EXPECT_NEAR(out.z, 0.0, 1e-12);
    }
}

TEST(StepSkiHeadingTest, ExactlyOppositeTurnsPositiveAboutTheNormal) {
    Vec3<double> const heading = yawDir(0.0);
    Vec3<double> const out = stepSkiHeading(heading, -heading, k_up);
    EXPECT_GT(cross(heading, out).z, 0.0);
    Vec3<double> const down{0.0, 0.0, -1.0};
    Vec3<double> const flipped = stepSkiHeading(heading, -heading, down);
    EXPECT_GT(dot(cross(heading, flipped), down), 0.0);
}

// --- stepSkiHeadingAt ---

double lockTiltStep() {
    return (k_ski_lock_tilt_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
}

TEST(StepSkiHeadingAtTest, AtTheSkiRatesEqualsStepSkiHeadingBitForBit) {
    Vec3<double> const tilted_normal = normalized(Vec3<double>{0.3, -0.2, 1.0});
    for (Vec3<double> const& normal : {k_up, tilted_normal}) {
        for (double offset = -180.0; offset <= 180.0; offset += 7.5) {
            for (double const nudge : {0.0, 0.01, -0.01}) {
                Vec3<double> const heading = yawDir(10.0);
                Vec3<double> const command = yawDir(10.0 + offset + nudge);
                Vec3<double> const a = stepSkiHeading(heading, command, normal);
                Vec3<double> const b = stepSkiHeadingAt(heading, command, normal,
                                                        k_ski_heading_gain, k_ski_heading_max_rate);
                EXPECT_EQ(a.x, b.x) << offset << " " << nudge;
                EXPECT_EQ(a.y, b.y) << offset << " " << nudge;
                EXPECT_EQ(a.z, b.z) << offset << " " << nudge;
            }
        }
        Vec3<double> const heading = yawDir(0.0);
        Vec3<double> const a = stepSkiHeading(heading, -heading, normal);
        Vec3<double> const b =
            stepSkiHeadingAt(heading, -heading, normal, k_ski_heading_gain, k_ski_heading_max_rate);
        EXPECT_EQ(a.x, b.x);
        EXPECT_EQ(a.y, b.y);
        EXPECT_EQ(a.z, b.z);
    }
}

TEST(StepSkiHeadingAtTest, AtTheLockTiltRatesEveryTurnIsUnitInThePlaneAndWithinTheLockLimit) {
    Vec3<double> const tilted_normal = normalized(Vec3<double>{0.3, -0.2, 1.0});
    for (Vec3<double> const& normal : {k_up, tilted_normal}) {
        for (double offset = -180.0; offset <= 180.0; offset += 7.5) {
            Vec3<double> const heading = yawDir(10.0);
            Vec3<double> const command = yawDir(10.0 + offset);
            Vec3<double> const out = stepSkiHeadingAt(
                heading, command, normal, k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate);
            Vec3<double> const projected_in = normalized(heading - normal * dot(heading, normal));
            EXPECT_NEAR(magnitude(out), 1.0, 1e-9) << offset;
            EXPECT_NEAR(dot(out, normal), 0.0, 1e-9) << offset;
            EXPECT_LE(angleBetween(out, projected_in), lockTiltStep() + 1e-9) << offset;
        }
    }
}

TEST(StepSkiHeadingAtTest, AtTheLockTiltRatesNeverOvershootsAndTurnsTowardTheCommand) {
    for (double const offset : {0.001, 0.01, 0.5, 45.0, 179.0, -0.001, -0.01, -45.0, -179.0}) {
        Vec3<double> const heading = yawDir(0.0);
        Vec3<double> const command = yawDir(offset);
        Vec3<double> const out = stepSkiHeadingAt(heading, command, k_up, k_ski_lock_tilt_gain,
                                                  k_ski_lock_tilt_max_rate);
        double const before = std::abs(offset) * k_deg;
        EXPECT_LE(angleBetween(out, command), before + 1e-12) << offset;
        EXPECT_LE(angleBetween(out, heading), before + 1e-12) << offset;
        EXPECT_GE(cross(heading, out).z * offset, 0.0) << offset;
    }
}

TEST(StepSkiHeadingAtTest, AtTheLockTiltRatesACommandEqualToTheHeadingReturnsTheHeading) {
    Vec3<double> const heading = yawDir(33.0);
    Vec3<double> const out =
        stepSkiHeadingAt(heading, heading, k_up, k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate);
    EXPECT_NEAR(out.x, heading.x, 1e-12);
    EXPECT_NEAR(out.y, heading.y, 1e-12);
    EXPECT_NEAR(out.z, heading.z, 1e-12);
}

TEST(StepSkiHeadingAtTest, AtTheLockTiltRatesExactlyOppositeTurnsPositiveAboutTheNormal) {
    Vec3<double> const heading = yawDir(0.0);
    Vec3<double> const out =
        stepSkiHeadingAt(heading, -heading, k_up, k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate);
    EXPECT_GT(cross(heading, out).z, 0.0);
}

// --- skiEdgeCap ---

TEST(SkiEdgeCapTest, IsTheBaseAtRestAndTwiceItAtHalfTheReferenceSpeed) {
    EXPECT_QUANTITY_NEAR(Acceleration{k_ski_edge_base}, skiEdgeCap(0.0 * m / s),
                         1e-9 * m / (s * s));
    EXPECT_QUANTITY_NEAR(2.0 * Acceleration{k_ski_edge_base},
                         skiEdgeCap(Speed{k_ski_edge_speed_ref} / 2.0), 1e-9 * m / (s * s));
}

TEST(SkiEdgeCapTest, IsStrictlyIncreasingInSpeed) {
    Acceleration previous = skiEdgeCap(0.0 * m / s);
    for (double v = 0.5; v <= 60.0; v += 0.5) {
        Acceleration const a = skiEdgeCap(v * m / s);
        EXPECT_GT(a, previous) << v;
        previous = a;
    }
}

// --- applySkiEdge ---

Vec3<Speed> ms(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

Speed edgeStep(Vec3<Speed> const& v, Vec3<double> const& normal) {
    Vec3<Speed> const tangential = v - normal * dot(v, normal);
    return skiEdgeCap(magnitude(tangential)) * k_physics_tick;
}

TEST(ApplySkiEdgeTest, AlongHeadingAndNormalPartsAreUnchanged) {
    Vec3<double> const heading{1.0, 0.0, 0.0};
    for (bool const one_sided : {false, true}) {
        Vec3<Speed> const v = ms(12.0, 3.0, -0.7);
        Vec3<Speed> const out = applySkiEdge(v, k_up, heading, k_up, one_sided);
        EXPECT_QUANTITY_NEAR(v.x, out.x, 1e-9 * m / s);
        EXPECT_QUANTITY_NEAR(v.z, out.z, 1e-9 * m / s);
    }
}

TEST(ApplySkiEdgeTest, ASmallLateralIsRemovedAndALargeOneShrinksByCapTimesTick) {
    Vec3<double> const heading{1.0, 0.0, 0.0};
    Vec3<Speed> const base = ms(10.0, 0.0, 0.2);
    Speed const step_small = edgeStep(base, k_up);
    Vec3<Speed> const small{base.x, 0.5 * step_small, base.z};
    EXPECT_QUANTITY_NEAR(0.0 * m / s, applySkiEdge(small, k_up, heading, k_up, false).y,
                         1e-9 * m / s);
    Vec3<Speed> const small_left{base.x, -0.5 * step_small, base.z};
    EXPECT_QUANTITY_NEAR(0.0 * m / s, applySkiEdge(small_left, k_up, heading, k_up, false).y,
                         1e-9 * m / s);

    Vec3<Speed> const large = ms(10.0, 5.0, 0.2);
    Speed const step_large = edgeStep(large, k_up);
    EXPECT_QUANTITY_NEAR(large.y - step_large, applySkiEdge(large, k_up, heading, k_up, false).y,
                         1e-9 * m / s);
    Vec3<Speed> const large_left = ms(10.0, -5.0, 0.2);
    EXPECT_QUANTITY_NEAR(large_left.y + step_large,
                         applySkiEdge(large_left, k_up, heading, k_up, false).y, 1e-9 * m / s);
}

TEST(ApplySkiEdgeTest, SpeedNeverIncreases) {
    Vec3<double> const wall_normal{-1.0, 0.0, 0.0};
    Vec3<double> const along_wall{0.0, 1.0, 0.0};
    for (double vy : {-20.0, -1.0, 0.0, 0.3, 8.0}) {
        for (double vz : {-6.0, -0.01, 0.0, 2.0}) {
            Vec3<Speed> const v = ms(0.5, vy, vz);
            for (bool const one_sided : {false, true}) {
                Vec3<Speed> const out = applySkiEdge(v, wall_normal, along_wall, k_up, one_sided);
                EXPECT_LE(magnitude(out), magnitude(v) + 1e-12 * m / s);
            }
            Vec3<Speed> const flat = ms(vy, vz, 0.0);
            EXPECT_LE(magnitude(applySkiEdge(flat, k_up, Vec3<double>{1.0, 0.0, 0.0}, k_up, false)),
                      magnitude(flat) + 1e-12 * m / s);
        }
    }
}

TEST(ApplySkiEdgeTest, OneSidedLeavesAnUpwardLateralAndReducesADownwardOne) {
    Vec3<double> const wall_normal{-1.0, 0.0, 0.0};
    Vec3<double> const along_wall{0.0, 1.0, 0.0};
    Vec3<Speed> const up_face = ms(0.0, 6.0, 3.0);
    Vec3<Speed> const kept = applySkiEdge(up_face, wall_normal, along_wall, k_up, true);
    EXPECT_QUANTITY_EQ(up_face.z, kept.z);
    EXPECT_QUANTITY_EQ(up_face.y, kept.y);

    Vec3<Speed> const down_face = ms(0.0, 6.0, -3.0);
    Vec3<Speed> const reduced = applySkiEdge(down_face, wall_normal, along_wall, k_up, true);
    EXPECT_GT(reduced.z, down_face.z);
    EXPECT_LE(reduced.z, 0.0 * m / s);
    EXPECT_QUANTITY_NEAR(down_face.z + edgeStep(down_face, wall_normal), reduced.z, 1e-9 * m / s);

    // Two-sided, the upward lateral is reduced too.
    EXPECT_LT(applySkiEdge(up_face, wall_normal, along_wall, k_up, false).z, up_face.z);
}

// --- skiLockLine ---

Vec3<double> const k_wall_n{-1.0, 0.0, 0.0};

TEST(SkiLockLineTest, IsPerpendicularToTheNormalAndToUp) {
    for (double yaw : {0.0, 60.0, 90.0, 135.0, 270.0}) {
        for (bool const reverse : {false, true}) {
            Vec3<double> const line =
                skiLockLine(k_wall_n, k_up, yawDir(yaw), Vec3<double>{0.0, 1.0, 0.0}, reverse);
            EXPECT_NEAR(magnitude(line), 1.0, 1e-9);
            EXPECT_NEAR(dot(line, k_wall_n), 0.0, 1e-9);
            EXPECT_NEAR(dot(line, k_up), 0.0, 1e-9);
        }
    }
}

TEST(SkiLockLineTest, AViewAlongTheWallSignsItAndReverseNegatesIt) {
    for (double yaw : {60.0, -60.0, 120.0, -120.0}) {
        Vec3<double> const view = yawDir(yaw);
        Vec3<double> const heading{0.0, -std::copysign(1.0, view.y), 0.0};  // against the view
        Vec3<double> const line = skiLockLine(k_wall_n, k_up, view, heading, false);
        EXPECT_GT(dot(line, view), 0.0) << yaw;
        Vec3<double> const back = skiLockLine(k_wall_n, k_up, view, heading, true);
        EXPECT_NEAR(back.y, -line.y, 1e-9) << yaw;
    }
}

TEST(SkiLockLineTest, LookingStraightAtOrAwayFromTheWallKeepsTheHeadingsSign) {
    for (Vec3<double> const& view : {yawDir(0.0), yawDir(180.0)}) {
        for (double const sign : {1.0, -1.0}) {
            Vec3<double> const heading{0.0, sign, 0.0};
            for (bool const reverse : {false, true}) {
                Vec3<double> const line = skiLockLine(k_wall_n, k_up, view, heading, reverse);
                EXPECT_GE(dot(line, heading), 0.0);
                EXPECT_NEAR(line.y, sign, 1e-9);
            }
        }
    }
}

// --- skiLockAssist ---

TEST(SkiLockAssistTest, ReducesDownwardDriftByTheLesserOfDriftAndFundedThrust) {
    Acceleration const thrust = thrustAccel(suit::SuitType::k_light);
    Vec3<double> const heading{0.0, 1.0, 0.0};
    Speed const per_tick = thrust * k_physics_tick;
    for (double const funded : {1.0, 0.5, 0.1}) {
        for (Speed const drift : {0.25 * per_tick, 3.0 * per_tick}) {
            Vec3<Speed> const v{0.0 * m / s, 4.0 * m / s, -drift};
            SkiLockAssist const a = skiLockAssist(v, k_wall_n, heading, k_up, thrust, funded);
            Speed const expected = std::min(drift, per_tick * funded);
            EXPECT_QUANTITY_NEAR(v.z + expected, a.velocity.z, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(v.x, a.velocity.x, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(v.y, a.velocity.y, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(expected, a.applied, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(magnitude(a.velocity - v), a.applied, 1e-9 * m / s);
        }
    }
}

TEST(SkiLockAssistTest, UpwardVelocityIsUnchanged) {
    Acceleration const thrust = thrustAccel(suit::SuitType::k_heavy);
    for (double const vz : {0.0, 0.5, 4.0}) {
        Vec3<Speed> const v = ms(0.0, -3.0, vz);
        SkiLockAssist const a =
            skiLockAssist(v, k_wall_n, Vec3<double>{0.0, -1.0, 0.0}, k_up, thrust, 1.0);
        EXPECT_QUANTITY_EQ(v.z, a.velocity.z);
        EXPECT_QUANTITY_EQ(v.y, a.velocity.y);
        EXPECT_QUANTITY_EQ(0.0 * m / s, a.applied);
    }
}

TEST(SkiLockAssistTest, NoFundingOrNoThrustChangesNothing) {
    Vec3<Speed> const v = ms(0.0, 4.0, -2.0);
    Vec3<double> const heading{0.0, 1.0, 0.0};
    for (SkiLockAssist const& a :
         {skiLockAssist(v, k_wall_n, heading, k_up, thrustAccel(suit::SuitType::k_medium), 0.0),
          skiLockAssist(v, k_wall_n, heading, k_up, 0.0 * m / (s * s), 1.0)}) {
        EXPECT_QUANTITY_EQ(v.z, a.velocity.z);
        EXPECT_QUANTITY_EQ(v.y, a.velocity.y);
        EXPECT_QUANTITY_EQ(0.0 * m / s, a.applied);
    }
}

// --- skiLockFaceNear ---

TEST(SkiLockFaceNearTest, IsTheWallsNormalWithinRangeAndEmptyBeyond) {
    GameMap const map = floorWithWall();
    std::optional<Vec3<double>> const near =
        skiLockFaceNear(lightAt(besideWall(100.0)), map, map.structures);
    ASSERT_TRUE(near.has_value());
    EXPECT_NEAR(near->x, -1.0, 1e-3);
    EXPECT_NEAR(near->z, 0.0, 1e-3);
    double const beyond_gap = (k_ski_range + 100.0 * mm).numerical_value_in(mm);
    EXPECT_FALSE(skiLockFaceNear(lightAt(besideWall(beyond_gap)), map, map.structures).has_value());
}

TEST(SkiLockFaceNearTest, IsEmptyOnFlatGroundAndBesideAFiftyFiveDegreeFace) {
    GameMap const flat = flatFloor();
    EXPECT_FALSE(
        skiLockFaceNear(lightAt(feetMm(0.0, 0.0, 50.0)), flat, flat.structures).has_value());
    GameMap const slope = slopeAt(55.0);
    EXPECT_FALSE(
        skiLockFaceNear(lightAt(feetMm(0.0, 0.0, 100.0)), slope, slope.structures).has_value());
    // Sanity: a field is there to be found on that slope; it just is not a lock face.
    EXPECT_TRUE(
        skiSurface(slope, slope.structures, feetMm(0.0, 0.0, 100.0), lightCapsule(), k_up).found);
}

TEST(SkiLockFaceNearTest, IsIndependentOfSkiAndLockState) {
    GameMap const map = floorWithWall();
    for (double const gap : {100.0, 900.0}) {
        PlayerState const plain = lightAt(besideWall(gap));
        PlayerState riding = plain;
        riding.live.body.skiing = true;
        riding.live.body.ski_locked = true;
        riding.live.body.ski_normal = Vec3<double>{-1.0, 0.0, 0.0};
        std::optional<Vec3<double>> const a = skiLockFaceNear(plain, map, map.structures);
        std::optional<Vec3<double>> const b = skiLockFaceNear(riding, map, map.structures);
        ASSERT_EQ(a.has_value(), b.has_value()) << gap;
        if (a) {
            EXPECT_EQ(a->x, b->x);
            EXPECT_EQ(a->y, b->y);
            EXPECT_EQ(a->z, b->z);
        }
    }
}

TEST(SkiLockFaceNearTest, AFloorNearerThanTheWallHidesIt) {
    GameMap const map = floorWithWall();
    EXPECT_FALSE(
        skiLockFaceNear(lightAt(besideWall(300.0, 100.0)), map, map.structures).has_value());
}

// --- skiSurfaceWithin ---

void expectSameSurface(SkiSurface const& a, SkiSurface const& b, char const* where) {
    EXPECT_EQ(a.found, b.found) << where;
    EXPECT_EQ(a.kind, b.kind) << where;
    EXPECT_EQ(a.normal.x, b.normal.x) << where;
    EXPECT_EQ(a.normal.y, b.normal.y) << where;
    EXPECT_EQ(a.normal.z, b.normal.z) << where;
    EXPECT_QUANTITY_EQ(a.distance, b.distance) << where;
    EXPECT_EQ(a.distance_exact, b.distance_exact) << where;
}

TEST(SkiSurfaceWithinTest, SkiSurfaceIsSkiSurfaceWithinAtTheSkiRange) {
    GameMap const flat = flatFloor();
    GameMap const wall = floorWithWall();
    GameMap const shaft = flatSlabWithShaft();
    struct Case {
        GameMap const* map;
        Vec3<Length> feet;
        char const* where;
    };
    Case const cases[] = {
        {&flat, feetMm(0.0, 0.0, 0.0), "flat on"},
        {&flat, feetMm(0.0, 0.0, 250.0), "flat 250"},
        {&flat, feetMm(0.0, 0.0, 2000.0), "flat out of range"},
        {&wall, besideWall(200.0), "wall"},
        {&wall, besideWall(300.0, 100.0), "corner floor"},
        {&wall, besideWall(50.0, 400.0), "corner wall"},
        {&shaft, feetMm(3000.0 - lightRadiusMm() - 100.0, 0.0, 3500.0), "shaft"},
    };
    for (Case const& c : cases) {
        expectSameSurface(
            skiSurface(*c.map, c.map->structures, c.feet, lightCapsule(), k_up),
            skiSurfaceWithin(*c.map, c.map->structures, c.feet, lightCapsule(), k_up, k_ski_range),
            c.where);
    }
}

TEST(SkiSurfaceWithinTest, FlatTerrainIsFoundIffItsDistanceIsWithinTheRange) {
    GameMap const map = flatFloor();
    Length const range = k_ski_prepare_range;
    double const range_mm = range.numerical_value_in(mm);
    for (double const z : {0.5 * range_mm, range_mm - 1.0, range_mm}) {
        SkiSurface const s =
            skiSurfaceWithin(map, map.structures, feetMm(0.0, 0.0, z), lightCapsule(), k_up, range);
        ASSERT_TRUE(s.found) << z;
        EXPECT_EQ(s.kind, SkiSurfaceKind::k_terrain) << z;
        EXPECT_QUANTITY_NEAR(z * mm, s.distance, 0.01 * mm);
    }
    SkiSurface const beyond = skiSurfaceWithin(
        map, map.structures, feetMm(0.0, 0.0, range_mm + 1.0), lightCapsule(), k_up, range);
    EXPECT_FALSE(beyond.found);
    EXPECT_EQ(beyond.kind, SkiSurfaceKind::k_none);
}

TEST(SkiSurfaceWithinTest, TerrainDistanceAndNormalDoNotDependOnTheRange) {
    GameMap const map = flatFloor();
    Vec3<Length> const feet = feetMm(0.0, 0.0, 700.0);
    SkiSurface const a =
        skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, 700.0 * mm);
    SkiSurface const b =
        skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, 5000.0 * mm);
    ASSERT_TRUE(a.found);
    ASSERT_TRUE(b.found);
    expectSameSurface(a, b, "terrain");
}

TEST(SkiSurfaceWithinTest, AStructureFaceBesideTheCapsuleFollowsTheRangeGate) {
    GameMap const map = floorWithWall();
    // Beyond k_ski_range, within the prepare range; the floor is far below.
    double const gap = 0.5 * (k_ski_range + k_ski_prepare_range).numerical_value_in(mm);
    Vec3<Length> const feet = besideWall(gap, 4000.0);
    SkiSurface const near =
        skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, k_ski_prepare_range);
    SkiSurface const far = skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up,
                                            2.0 * k_ski_prepare_range);
    ASSERT_TRUE(near.found);
    ASSERT_TRUE(far.found);
    EXPECT_EQ(near.kind, SkiSurfaceKind::k_structure);
    EXPECT_NEAR(near.normal.x, -1.0, 1e-6);
    EXPECT_QUANTITY_NEAR(gap * mm, near.distance, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(near.distance, far.distance, 1e-6 * mm);
    EXPECT_NEAR(near.normal.x, far.normal.x, 1e-9);
    EXPECT_NEAR(near.normal.y, far.normal.y, 1e-9);
    EXPECT_NEAR(near.normal.z, far.normal.z, 1e-9);
    EXPECT_FALSE(
        skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, (gap - 20.0) * mm).found);
}

TEST(SkiSurfaceWithinTest, ARegionBoundaryFollowsTheRangeGate) {
    GameMap const map = flatSlabWithShaft();
    double const gap = 0.5 * (k_ski_range + k_ski_prepare_range).numerical_value_in(mm);
    Vec3<Length> const feet = feetMm(3000.0 - lightRadiusMm() - gap, 0.0, 3500.0);
    SkiSurface const near =
        skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, k_ski_prepare_range);
    SkiSurface const far = skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up,
                                            2.0 * k_ski_prepare_range);
    ASSERT_TRUE(near.found);
    ASSERT_TRUE(far.found);
    EXPECT_EQ(near.kind, SkiSurfaceKind::k_region);
    EXPECT_LT(near.normal.x, -0.9);
    EXPECT_QUANTITY_NEAR(near.distance, far.distance, 1e-6 * mm);
    EXPECT_NEAR(near.normal.x, far.normal.x, 1e-9);
    EXPECT_FALSE(
        skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, (gap - 50.0) * mm).found);
}

TEST(SkiSurfaceWithinTest, NothingInRangeIsNotFound) {
    GameMap const map = flatFloor();
    SkiSurface const s = skiSurfaceWithin(map, map.structures, feetMm(0.0, 0.0, 3000.0),
                                          lightCapsule(), k_up, k_ski_prepare_range);
    EXPECT_FALSE(s.found);
    EXPECT_EQ(s.kind, SkiSurfaceKind::k_none);
}

// --- skiLockMinHeight, skiLockBoardClearance ---

TEST(SkiLockMinHeightTest, IsTheRadiusTimesTheSineOfTheBoardLean) {
    for (double const r : {1.0, 300.0, 500.0, 700.0, 1234.5}) {
        EXPECT_QUANTITY_NEAR(skiLockMinHeight(r * mm), r * std::sin(k_ski_lock_board_lean) * mm,
                             1e-9 * mm)
            << r;
    }
    EXPECT_LT(skiLockMinHeight(300.0 * mm), skiLockMinHeight(700.0 * mm));
    EXPECT_LT(skiLockMinHeight(700.0 * mm), 700.0 * mm);
}

Vec3<double> const k_face_px{-1.0, 0.0, 0.0};  // a face on +x, its normal toward -x

// The documented edge point's height over sampleGround's height under it: the floor of a
// single-layer map without regions.
Length expectedClearance(GameMap const& map, Vec3<Length> const& feet, Vec3<double> const& normal,
                         Length radius) {
    Vec3<double> const w = normalized(Vec3<double>{normal.x, normal.y, 0.0});
    Length const reach = radius * std::cos(k_ski_lock_board_lean);
    Length const ex = feet.x + reach * w.x;
    Length const ey = feet.y + reach * w.y;
    Length const ez = feet.z - skiLockMinHeight(radius);
    return ez - Length{sampleGround(map, MilliMeterF64{ex}, MilliMeterF64{ey}).height_mm};
}

TEST(SkiLockBoardClearanceTest, OnFlatGroundIsTheFeetHeightLessTheMinimum) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Length const r = suitCapsule(t).radiusMm();
        Length const h = skiLockMinHeight(r);
        for (double const extra : {-150.0, -1.0, 0.0, 1.0, 400.0}) {
            Vec3<Length> const feet{100.0 * mm, -300.0 * mm, h + extra * mm};
            EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r), extra * mm,
                                 1e-6 * mm)
                << extra;
        }
    }
}

TEST(SkiLockBoardClearanceTest, MeasuresTheGroundUnderTheOuterEdgeNotUnderTheFeet) {
    // Ground rising toward +x: under the outer edge (away from a +x face) it is lower than under
    // the feet, and higher away from a -x face.  So terrain rising toward the face clears more.
    GameMap const map = slopeAt(20.0);
    Length const r = lightCapsule().radiusMm();
    Vec3<Length> const feet = feetMm(0.0, 500.0, 2000.0);
    Length const feet_ground =
        Length{sampleGround(map, MilliMeterF64{feet.x}, MilliMeterF64{feet.y}).height_mm};
    Length const under_feet = feet.z - skiLockMinHeight(r) - feet_ground;
    Length const toward_up = skiLockBoardClearance(map, feet, k_face_px, r);
    Length const toward_down = skiLockBoardClearance(map, feet, Vec3<double>{1.0, 0.0, 0.0}, r);
    EXPECT_QUANTITY_NEAR(toward_up, expectedClearance(map, feet, k_face_px, r), 1e-3 * mm);
    EXPECT_QUANTITY_NEAR(toward_down, expectedClearance(map, feet, {1.0, 0.0, 0.0}, r), 1e-3 * mm);
    EXPECT_GT(toward_up, under_feet);
    EXPECT_LT(toward_down, under_feet);
    EXPECT_GT(toward_up, toward_down);
    // A face along the slope's level lines: the edge is at the feet's ground height.
    Length const along = skiLockBoardClearance(map, feet, Vec3<double>{0.0, -1.0, 0.0}, r);
    EXPECT_QUANTITY_NEAR(along, under_feet, 1e-3 * mm);
}

TEST(SkiLockBoardClearanceTest, IgnoresTheBodyLeanShiftAndIsConservativeOnGroundFallingToTheFace) {
    // Ground rising toward +x, the face on the -x side (outward normal +x): the ground falls
    // toward the face. The probe stays at the unshifted edge point; a sole moved toward the face
    // by the lean's shift would see lower ground, so the probe's clearance is the smaller one.
    GameMap const map = slopeAt(20.0);
    Vec3<double> const face_nx{1.0, 0.0, 0.0};
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Length const r = suitCapsule(t).radiusMm();
        Vec3<Length> const feet = feetMm(-300.0, 400.0, 2500.0);
        Length const probed = skiLockBoardClearance(map, feet, face_nx, r);
        EXPECT_QUANTITY_NEAR(probed, expectedClearance(map, feet, face_nx, r), 1e-3 * mm);
        for (double const shift_mm : {150.0, 190.0}) {
            Vec3<Length> const leaned = feet - Vec3<Length>{shift_mm * mm, 0.0 * mm, 0.0 * mm};
            EXPECT_LT(probed, expectedClearance(map, leaned, face_nx, r)) << shift_mm;
        }
    }
}

TEST(SkiLockBoardClearanceTest, OnlyTheNormalsHorizontalDirectionMatters) {
    GameMap const map = slopeAt(15.0);
    Length const r = 500.0 * mm;
    Vec3<Length> const feet = feetMm(-700.0, 200.0, 1500.0);
    double const c = std::cos(70.0 * k_deg);
    double const sn = std::sin(70.0 * k_deg);
    Vec3<double> const plumb = normalized(Vec3<double>{-0.6, -0.8, 0.0});
    Vec3<double> const tilted{-0.6 * sn, -0.8 * sn, c};
    Vec3<double> const overhang{-0.6 * sn, -0.8 * sn, -c};
    Length const a = skiLockBoardClearance(map, feet, plumb, r);
    EXPECT_QUANTITY_NEAR(a, expectedClearance(map, feet, plumb, r), 1e-3 * mm);
    EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, tilted, r), a, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, overhang, r), a, 1e-6 * mm);
}

TEST(SkiLockBoardClearanceTest, StructuresAreNotConsulted) {
    GameMap const plain = flatFloor();
    GameMap const walled = floorWithWall();
    // Feet beside the wall, so the edge point lies at the wall's foot.
    for (double const z : {50.0, 300.0, 2000.0}) {
        Vec3<Length> const feet = besideWall(20.0, z);
        Length const r = lightCapsule().radiusMm();
        EXPECT_QUANTITY_EQ(skiLockBoardClearance(walled, feet, k_face_px, r),
                           skiLockBoardClearance(plain, feet, k_face_px, r));
    }
}

TEST(SkiLockBoardClearanceTest, AMapWithoutTerrainIsInfinitelyClear) {
    GameMap const empty;
    Length const c =
        skiLockBoardClearance(empty, feetMm(0.0, 0.0, 0.0), k_face_px, lightCapsule().radiusMm());
    EXPECT_TRUE(std::isinf(c.numerical_value_in(mm)));
    EXPECT_GT(c, 0.0 * mm);
}

TEST(SkiLockBoardClearanceTest, OnASingleLayerItIsTheEdgeHeightOverTheTerrainAboveAtAndBelowIt) {
    GameMap const map = slopeAt(20.0);
    Length const r = lightCapsule().radiusMm();
    double const c = std::cos(60.0 * k_deg);
    double const sn = std::sin(60.0 * k_deg);
    for (Vec3<double> const& n :
         {k_face_px, Vec3<double>{1.0, 0.0, 0.0}, normalized(Vec3<double>{0.6, -0.8, 0.0}),
          Vec3<double>{-0.6 * sn, 0.8 * sn, c}, Vec3<double>{0.8 * sn, 0.6 * sn, -c}}) {
        for (double const above : {-400.0, 0.0, 600.0}) {
            Vec3<Length> const at_ground = feetMm(-1200.0, 700.0, 0.0);
            Length const ground =
                Length{sampleGround(map, MilliMeterF64{at_ground.x}, MilliMeterF64{at_ground.y})
                           .height_mm};
            Vec3<Length> const feet{at_ground.x, at_ground.y, ground + above * mm};
            EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, n, r),
                                 expectedClearance(map, feet, n, r), 1e-6 * mm)
                << above;
        }
    }
}

// --- skiLockBoardClearance on stacked maps ---
//
// flatSlabWithShaft: a floor at 0, a slab spanning [3000, 4000] mm, a void shaft of radius
// 3000 mm round the origin through the slab. A face on +x (normal -x) puts the board's edge point
// the reach `radius * cos(k_ski_lock_board_lean)` toward -x of the feet.
constexpr double k_slab_under_mm = 3000.0;
constexpr double k_slab_top_mm = 4000.0;
constexpr double k_shaft_radius_mm = 3000.0;

// Feet whose board edge (for a face on +x) lies at plan point (edge_x_mm, 0), at height z_mm.
Vec3<Length> feetOverEdge(double edge_x_mm, double z_mm, Length radius) {
    return Vec3<Length>{edge_x_mm * mm + radius * std::cos(k_ski_lock_board_lean), 0.0 * mm,
                        z_mm * mm};
}

// The documented result against a floor at `floor_mm`: the edge point's height over it.
Length clearanceOver(Vec3<Length> const& feet, Length radius, double floor_mm) {
    return feet.z - skiLockMinHeight(radius) - floor_mm * mm;
}

constexpr double k_floor_tol_mm = 1e-3;

TEST(SkiLockBoardClearanceTest, OnASlabTheSlabsTopIsTheFloor) {
    GameMap const map = flatSlabWithShaft();
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Length const r = suitCapsule(t).radiusMm();
        double const h = skiLockMinHeight(r).numerical_value_in(mm);
        for (double const extra : {-50.0, 0.0, 300.0}) {
            Vec3<Length> const feet = feetOverEdge(6000.0, k_slab_top_mm + h + extra, r);
            EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                                 clearanceOver(feet, r, k_slab_top_mm), k_floor_tol_mm * mm)
                << extra;
        }
    }
}

TEST(SkiLockBoardClearanceTest, InTheCaveUnderASlabTheCaveFloorIsTheFloor) {
    GameMap const map = flatSlabWithShaft();
    Length const r = lightCapsule().radiusMm();
    for (double const z : {200.0, 1500.0, k_slab_under_mm - 1.0}) {
        Vec3<Length> const feet = feetOverEdge(6000.0, z, r);
        EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                             clearanceOver(feet, r, 0.0), k_floor_tol_mm * mm)
            << z;
    }
}

TEST(SkiLockBoardClearanceTest, InsideAShaftBelowTheRimTheShaftsFloorIsTheFloor) {
    GameMap const map = flatSlabWithShaft();
    Length const r = lightCapsule().radiusMm();
    for (double const edge_x : {0.0, k_shaft_radius_mm - 1.0}) {
        for (double const z : {k_slab_under_mm, 3500.0, k_slab_top_mm - 1.0}) {
            Vec3<Length> const feet = feetOverEdge(edge_x, z, r);
            EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                                 clearanceOver(feet, r, 0.0), k_floor_tol_mm * mm)
                << edge_x << " " << z;
        }
    }
}

TEST(SkiLockBoardClearanceTest, JustOutsideAShaftTheSlabCountsOnlyFromItsUndersideUp) {
    GameMap const map = flatSlabWithShaft();
    Length const r = lightCapsule().radiusMm();
    double const outside = k_shaft_radius_mm + 1.0;
    for (double const z : {k_slab_under_mm, 3500.0, k_slab_top_mm + 200.0}) {
        Vec3<Length> const feet = feetOverEdge(outside, z, r);
        EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                             clearanceOver(feet, r, k_slab_top_mm), k_floor_tol_mm * mm)
            << z;
    }
    Vec3<Length> const below = feetOverEdge(outside, k_slab_under_mm - 1.0, r);
    EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, below, k_face_px, r),
                         clearanceOver(below, r, 0.0), k_floor_tol_mm * mm);
}

TEST(SkiLockBoardClearanceTest, ARunBeginningOneMillimetreBelowTheFeetIsTheFloorAndOneAboveIsNot) {
    GameMap const map = flatSlabWithShaft();
    Length const r = lightCapsule().radiusMm();
    Vec3<Length> const in_it = feetOverEdge(6000.0, k_slab_under_mm + 1.0, r);
    Length const counted = skiLockBoardClearance(map, in_it, k_face_px, r);
    EXPECT_QUANTITY_NEAR(counted, clearanceOver(in_it, r, k_slab_top_mm), k_floor_tol_mm * mm);
    EXPECT_LT(counted, 0.0 * mm);
    Vec3<Length> const under_it = feetOverEdge(6000.0, k_slab_under_mm - 1.0, r);
    EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, under_it, k_face_px, r),
                         clearanceOver(under_it, r, 0.0), k_floor_tol_mm * mm);
}

TEST(SkiLockBoardClearanceTest, AColumnSolidAtTheFeetsHeightMeasuresAgainstThatSolidsTop) {
    // The feet stand in the shaft, the edge reaches into the slab beside it.
    GameMap const map = flatSlabWithShaft();
    Length const r = lightCapsule().radiusMm();
    Vec3<Length> const feet = feetOverEdge(k_shaft_radius_mm + 100.0, 3500.0, r);
    Length const c = skiLockBoardClearance(map, feet, k_face_px, r);
    EXPECT_QUANTITY_NEAR(c, clearanceOver(feet, r, k_slab_top_mm), k_floor_tol_mm * mm);
    EXPECT_LT(c, 0.0 * mm);
}

// A floor at 0 and one unclosed ceiling (rock above it without end), 16 m square.
constexpr double k_open_ceiling_mm = 4000.0;
GameMap floorUnderOpenCeiling() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, k_open_ceiling_mm}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

TEST(SkiLockBoardClearanceTest, UnderAnUnclosedCeilingTheCaveFloorIsTheFloor) {
    GameMap const map = floorUnderOpenCeiling();
    Length const r = lightCapsule().radiusMm();
    for (double const z : {500.0, 2000.0}) {
        Vec3<Length> const feet = feetOverEdge(0.0, z, r);
        EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                             clearanceOver(feet, r, 0.0), k_floor_tol_mm * mm)
            << z;
    }
}

TEST(SkiLockBoardClearanceTest, AtOrAboveAnUnclosedCeilingTheHighestTopBelowCounts) {
    GameMap const map = floorUnderOpenCeiling();
    Length const r = lightCapsule().radiusMm();
    for (double const z : {k_open_ceiling_mm, k_open_ceiling_mm + 1500.0}) {
        Vec3<Length> const feet = feetOverEdge(0.0, z, r);
        EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                             clearanceOver(feet, r, 0.0), k_floor_tol_mm * mm)
            << z;
    }
}

TEST(SkiLockBoardClearanceTest, AColumnWithoutABoundedRunAtOrBelowTheFeetIsInfinitelyClear) {
    // A solid z-span fills the cave round the origin: the column is one run without either bound.
    GameMap map = floorUnderOpenCeiling();
    Region fill;
    fill.shape = RegionShape::k_circle;
    fill.sign = RegionSign::k_solid;
    fill.extent = RegionExtent::k_z_span;
    fill.z_min_mm = -1000.0;
    fill.z_max_mm = k_open_ceiling_mm + 1000.0;
    fill.radius_mm = 3000.0;
    map.regions.push_back(fill);
    buildRegionIndex(&map);
    Length const r = lightCapsule().radiusMm();
    for (double const z : {-500.0, 2000.0, k_open_ceiling_mm + 3000.0}) {
        Length const c = skiLockBoardClearance(map, feetOverEdge(0.0, z, r), k_face_px, r);
        EXPECT_TRUE(std::isinf(c.numerical_value_in(mm))) << z;
        EXPECT_GT(c, 0.0 * mm) << z;
    }
}

// A floor at 0 and a pair_bounded slab [3000, 4000] mm present only inside a circular footprint
// of radius 3000 mm round the origin.
GameMap boundedSlab() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, k_slab_under_mm, k_slab_top_mm}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    map.layers[1].pair_bounded = true;
    Region footprint;
    footprint.shape = RegionShape::k_circle;
    footprint.sign = RegionSign::k_solid;
    footprint.extent = RegionExtent::k_layer_gap;
    footprint.base_layer = 1;
    footprint.radius_mm = k_shaft_radius_mm;
    map.regions.push_back(footprint);
    buildRegionIndex(&map);
    return map;
}

TEST(SkiLockBoardClearanceTest, ABoundedPairIsTheFloorInsideItsFootprintAndLayerZeroOutside) {
    GameMap const map = boundedSlab();
    Length const r = lightCapsule().radiusMm();
    double const z = k_slab_top_mm + skiLockMinHeight(r).numerical_value_in(mm) + 100.0;
    Vec3<Length> const inside = feetOverEdge(0.0, z, r);
    EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, inside, k_face_px, r),
                         clearanceOver(inside, r, k_slab_top_mm), k_floor_tol_mm * mm);
    Vec3<Length> const outside = feetOverEdge(6000.0, z, r);
    EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, outside, k_face_px, r),
                         clearanceOver(outside, r, 0.0), k_floor_tol_mm * mm);
}

TEST(SkiLockBoardClearanceTest, OnAStackedMapStructuresDoNotChangeIt) {
    GameMap const plain = flatSlabWithShaft();
    GameMap walled = flatSlabWithShaft();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 5000.0;
    box.center_z_mm = 4500.0;
    box.half_x_mm = 2000.0;
    box.half_y_mm = 2000.0;
    box.half_z_mm = 4500.0;
    walled.structures.push_back(box);
    Length const r = lightCapsule().radiusMm();
    for (double const z : {1000.0, 3500.0, 4600.0}) {
        Vec3<Length> const feet = feetOverEdge(5000.0, z, r);
        Length const c = skiLockBoardClearance(plain, feet, k_face_px, r);
        EXPECT_QUANTITY_EQ(skiLockBoardClearance(walled, feet, k_face_px, r), c) << z;
    }
}

// --- the steered lock line ---

// A face leaning `tilt_deg` back from plumb, its plan direction out of it along -x.
Vec3<double> faceNormal(double tilt_deg) {
    return Vec3<double>{-std::cos(tilt_deg * k_deg), 0.0, std::sin(tilt_deg * k_deg)};
}
Vec3<double> const k_line{0.0, 1.0, 0.0};
constexpr double k_exact = 1e-12;

TEST(SkiLockSteerTest, ReadsHowFarTheKeyPointsIntoTheFace) {
    Vec3<double> const n = faceNormal(0.0);
    EXPECT_NEAR(skiLockSteer(n, Vec3<double>{1.0, 0.0, 0.0}), 1.0, k_exact);
    EXPECT_NEAR(skiLockSteer(n, Vec3<double>{-1.0, 0.0, 0.0}), -1.0, k_exact);
    EXPECT_NEAR(skiLockSteer(n, Vec3<double>{0.0, 1.0, 0.0}), 0.0, k_exact);
    EXPECT_NEAR(skiLockSteer(n, Vec3<double>{0.0, -1.0, 0.0}), 0.0, k_exact);
    EXPECT_EQ(skiLockSteer(n, Vec3<double>{}), 0.0);
}

TEST(SkiLockSteerTest, AnObliqueKeySteersByTheCosine) {
    Vec3<double> const n = faceNormal(0.0);
    for (double deg : {15.0, 45.0, 60.0, 120.0, 170.0}) {
        Vec3<double> const key{std::cos(deg * k_deg), std::sin(deg * k_deg), 0.0};
        EXPECT_NEAR(skiLockSteer(n, key), std::cos(deg * k_deg), k_exact) << deg;
    }
}

TEST(SkiLockSteerTest, ReadsOnlyTheFacesPlanDirection) {
    for (double deg : {0.0, 30.0, 75.0, 180.0}) {
        Vec3<double> const key{std::cos(deg * k_deg), std::sin(deg * k_deg), 0.0};
        EXPECT_NEAR(skiLockSteer(faceNormal(30.0), key), skiLockSteer(faceNormal(0.0), key),
                    k_exact)
            << deg;
    }
}

TEST(SkiLockSteerTest, StaysWithinOneEveryWayRound) {
    for (int plan = 0; plan < 360; ++plan) {
        double const a = plan * k_deg;
        Vec3<double> const o{std::cos(a), std::sin(a), 0.0};
        Vec3<double> const into{-o.x, -o.y, 0.0};
        EXPECT_LE(skiLockSteer(o, into), 1.0) << plan;
        EXPECT_GE(skiLockSteer(o, o), -1.0) << plan;
    }
}

TEST(SkiLockSteeredLineTest, NoSteerReturnsTheLevelLineExactly) {
    Vec3<Speed> const backward{0.0 * mm / s, -Speed{k_ski_min_speed}, 0.0 * mm / s};
    for (Vec3<Speed> const& velocity : {Vec3<Speed>{}, backward}) {
        Vec3<double> const line = skiLockSteeredLine(k_line, faceNormal(0.0), k_up, 0.0, velocity);
        EXPECT_EQ(line.x, k_line.x);
        EXPECT_EQ(line.y, k_line.y);
        EXPECT_EQ(line.z, k_line.z);
    }
}

TEST(SkiLockSteeredLineTest, TiltsByTheSteerTimesTheFullAngleFromTheMinimumSpeed) {
    Vec3<Speed> const along{0.0 * mm / s, Speed{k_ski_min_speed}, 0.0 * mm / s};
    for (double steer : {1.0, -1.0, 0.5, -0.5}) {
        Vec3<double> const line = skiLockSteeredLine(k_line, faceNormal(0.0), k_up, steer, along);
        EXPECT_NEAR(angleBetween(line, k_line), std::abs(steer) * k_ski_lock_steer_angle, 1e-9)
            << steer;
    }
}

TEST(SkiLockSteeredLineTest, IsAUnitLineInTheFaceAheadOfLevelOnEveryLockFace) {
    double const overhang_deg = -std::asin(k_ski_overhang_slack / 2.0) / k_deg;
    for (double tilt : {0.0, 29.5, overhang_deg}) {
        Vec3<double> const n = faceNormal(tilt);
        ASSERT_TRUE(isSkiLockFace(n, k_up)) << tilt;
        for (double steer : {1.0, -1.0, 0.5, -0.25}) {
            Vec3<double> const line = skiLockSteeredLine(k_line, n, k_up, steer, Vec3<Speed>{});
            EXPECT_NEAR(magnitude(line), 1.0, 1e-9) << tilt << " " << steer;
            EXPECT_NEAR(dot(line, n), 0.0, 1e-9) << tilt << " " << steer;
            EXPECT_GT(dot(line, k_line), 0.0) << tilt << " " << steer;
        }
    }
}

TEST(SkiLockSteeredLineTest, PositiveSteerIsLevelAtRestAndRisesAlongTheLine) {
    Vec3<Speed> const along{0.0 * mm / s, 12.0 * m / s, 0.0 * mm / s};
    Vec3<double> const n = faceNormal(0.0);
    EXPECT_NEAR(angleBetween(skiLockSteeredLine(k_line, n, k_up, 1.0, Vec3<Speed>{}), k_line), 0.0,
                1e-9);
    EXPECT_GT(dot(skiLockSteeredLine(k_line, n, k_up, 1.0, along), k_up), 0.0);
    for (Vec3<Speed> const& velocity : {Vec3<Speed>{}, along}) {
        EXPECT_LT(dot(skiLockSteeredLine(k_line, n, k_up, -1.0, velocity), k_up), 0.0);
    }
}

TEST(SkiLockSteeredLineTest, TheClimbRisesAlongBackwardTravelAndTheDescentMirrorsFromTheGate) {
    Vec3<double> const n = faceNormal(0.0);
    Speed const gate{k_ski_min_speed};
    Vec3<Speed> const at{0.0 * mm / s, -gate, 0.0 * mm / s};
    Vec3<Speed> const faster{0.0 * mm / s, -2.0 * gate, 0.0 * mm / s};
    Vec3<Speed> const slower{0.0 * mm / s, -(gate - 0.001 * mm / s), 0.0 * mm / s};
    Vec3<double> const line_at = skiLockSteeredLine(k_line, n, k_up, 1.0, at);
    EXPECT_LT(dot(line_at, k_up), 0.0);
    EXPECT_GT(dot(line_at, k_line), 0.0);
    EXPECT_LT(dot(skiLockSteeredLine(k_line, n, k_up, 1.0, faster), k_up), 0.0);
    EXPECT_LT(dot(skiLockSteeredLine(k_line, n, k_up, 1.0, slower), k_up), 0.0);
    EXPECT_GT(dot(skiLockSteeredLine(k_line, n, k_up, -1.0, at), k_up), 0.0);
    EXPECT_LT(dot(skiLockSteeredLine(k_line, n, k_up, -1.0, slower), k_up), 0.0);
}

// The plumb lock face, the 60.5-degree one and one overhanging just inside the slack.
std::vector<double> lockFaceTilts() {
    return {0.0, 29.5, -std::asin(k_ski_overhang_slack / 2.0) / k_deg};
}
Vec3<Speed> alongLine(Speed u) { return Vec3<Speed>{0.0 * mm / s, u, 0.0 * mm / s}; }
// The angle of `line` to `k_line`, positive when it rises along `k_line`, negative when it falls.
double signedTilt(Vec3<double> const& line) {
    double const a = angleBetween(line, k_line);
    return dot(line, k_up) < 0.0 ? -a : a;
}
void expectOnTheFaceAheadOfLevel(Vec3<double> const& line, Vec3<double> const& n,
                                 std::string const& what) {
    EXPECT_NEAR(magnitude(line), 1.0, 1e-9) << what;
    EXPECT_NEAR(dot(line, n), 0.0, 1e-9) << what;
    EXPECT_GT(dot(line, k_line), 0.0) << what;
}
std::string label(double tilt, Speed u, double steer) {
    return std::to_string(tilt) + " u " + std::to_string(u.numerical_value_in(mm / s)) + " steer " +
           std::to_string(steer);
}

TEST(SkiLockSteeredLineTest, AClimbAtRestEqualsTheLevelLineOnEveryLockFace) {
    for (double tilt : lockFaceTilts()) {
        Vec3<double> const n = faceNormal(tilt);
        for (double steer : {1.0, 0.5, 0.01}) {
            Vec3<double> const line = skiLockSteeredLine(k_line, n, k_up, steer, Vec3<Speed>{});
            std::string const what = label(tilt, 0.0 * mm / s, steer);
            EXPECT_NEAR(angleBetween(line, k_line), 0.0, 1e-9) << what;
            expectOnTheFaceAheadOfLevel(line, n, what);
        }
    }
}

TEST(SkiLockSteeredLineTest, ASlowClimbRisesAlongTheTravelByTheShareOfTheFullAngle) {
    Speed const gate{k_ski_min_speed};
    for (double tilt : lockFaceTilts()) {
        Vec3<double> const n = faceNormal(tilt);
        for (double share : {0.1, 0.5, 0.9}) {
            for (double steer : {1.0, 0.5}) {
                double const expected = steer * k_ski_lock_steer_angle * share;
                for (double sign : {1.0, -1.0}) {
                    Speed const u = sign * share * gate;
                    std::string const what = label(tilt, u, steer);
                    Vec3<double> const line =
                        skiLockSteeredLine(k_line, n, k_up, steer, alongLine(u));
                    EXPECT_NEAR(angleBetween(line, k_line), expected, 1e-9) << what;
                    // Rises along the travel: up along `level` forward, up along `-level` back.
                    EXPECT_GT(sign * dot(line, k_up), 0.0) << what;
                    expectOnTheFaceAheadOfLevel(line, n, what);
                }
            }
        }
    }
}

TEST(SkiLockSteeredLineTest, AClimbAtOrBeyondTheMinimumSpeedTakesTheFullAngleAlongTheTravel) {
    Speed const gate{k_ski_min_speed};
    for (double tilt : lockFaceTilts()) {
        Vec3<double> const n = faceNormal(tilt);
        for (double times : {1.0, 2.0, 10.0}) {
            for (double steer : {1.0, 0.5}) {
                for (double sign : {1.0, -1.0}) {
                    Speed const u = sign * times * gate;
                    std::string const what = label(tilt, u, steer);
                    Vec3<double> const line =
                        skiLockSteeredLine(k_line, n, k_up, steer, alongLine(u));
                    EXPECT_NEAR(angleBetween(line, k_line), steer * k_ski_lock_steer_angle, 1e-9)
                        << what;
                    EXPECT_GT(sign * dot(line, k_up), 0.0) << what;
                    expectOnTheFaceAheadOfLevel(line, n, what);
                }
            }
        }
    }
}

// The full steer angle tilts the line off level but stays below 90 degrees.
static_assert(k_ski_lock_steer_angle > 0.0 && k_ski_lock_steer_angle < std::numbers::pi / 2.0);

TEST(SkiLockSteeredLineTest, TheClimbIsContinuousAcrossTheGatesAndRest) {
    Speed const gate{k_ski_min_speed};
    Speed const eps = 0.001 * mm / s;
    for (double tilt : lockFaceTilts()) {
        Vec3<double> const n = faceNormal(tilt);
        for (Speed const at : {gate, -gate, Speed{0.0 * mm / s}}) {
            double const mid = signedTilt(skiLockSteeredLine(k_line, n, k_up, 1.0, alongLine(at)));
            for (Speed const off : {eps, -eps}) {
                double const near =
                    signedTilt(skiLockSteeredLine(k_line, n, k_up, 1.0, alongLine(at + off)));
                EXPECT_NEAR(near, mid, 1e-6) << label(tilt, at + off, 1.0);
            }
        }
    }
}

TEST(SkiLockSteeredLineTest, TheClimbsSignedTiltIsMonotoneInTheSpeedAlongTheLine) {
    double const gate_mms = Speed{k_ski_min_speed}.numerical_value_in(mm / s);
    constexpr int k_steps = 2000;
    for (double tilt : lockFaceTilts()) {
        Vec3<double> const n = faceNormal(tilt);
        for (double steer : {1.0, 0.3}) {
            double last = -std::numbers::pi;
            for (int i = 0; i <= k_steps; ++i) {
                Speed const u = (-2.0 * gate_mms + 4.0 * gate_mms * i / k_steps) * mm / s;
                Vec3<double> const line = skiLockSteeredLine(k_line, n, k_up, steer, alongLine(u));
                double const now = signedTilt(line);
                std::string const what = label(tilt, u, steer);
                EXPECT_GE(now, last - 1e-12) << what;
                expectOnTheFaceAheadOfLevel(line, n, what);
                last = now;
            }
        }
    }
}

TEST(SkiLockSteeredLineTest, ADescentFallsAlongTheLineBelowTheGateAndMirrorsAtAndBeyondIt) {
    Speed const gate{k_ski_min_speed};
    Speed const eps = 0.001 * mm / s;
    for (double tilt : lockFaceTilts()) {
        Vec3<double> const n = faceNormal(tilt);
        for (double steer : {-1.0, -0.5}) {
            double const full = -steer * k_ski_lock_steer_angle;
            for (Speed const u :
                 {2.0 * gate, gate, Speed{0.0 * mm / s}, -0.5 * gate, -(gate - eps)}) {
                Vec3<double> const line = skiLockSteeredLine(k_line, n, k_up, steer, alongLine(u));
                std::string const what = label(tilt, u, steer);
                EXPECT_LT(dot(line, k_up), 0.0) << what;
                EXPECT_NEAR(angleBetween(line, k_line), full, 1e-9) << what;
                expectOnTheFaceAheadOfLevel(line, n, what);
            }
            for (Speed const u : {-gate, -(gate + eps), -2.0 * gate}) {
                Vec3<double> const line = skiLockSteeredLine(k_line, n, k_up, steer, alongLine(u));
                std::string const what = label(tilt, u, steer);
                EXPECT_GT(dot(line, k_up), 0.0) << what;  // falls along -level
                EXPECT_NEAR(angleBetween(line, k_line), full, 1e-9) << what;
                expectOnTheFaceAheadOfLevel(line, n, what);
            }
        }
    }
}

// --- skiLockViewOpens ---

// The outward normal of a face `steep_deg` from level whose horizontal out direction is at plan
// angle `out_deg` from +x.
Vec3<double> faceNormalAt(double steep_deg, double out_deg) {
    double const s = std::sin(steep_deg * k_deg);
    return Vec3<double>{s * std::cos(out_deg * k_deg), s * std::sin(out_deg * k_deg),
                        std::cos(steep_deg * k_deg)};
}
Vec3<double> planView(double rad) { return Vec3<double>{std::cos(rad), std::sin(rad), 0.0}; }
// The plan angle of the level line `cross(up, n)` for out direction `out_deg`: o turned +90.
double levelLineRad(double out_deg) { return (out_deg + 90.0) * k_deg; }
double entryGateRad() { return std::acos(k_ski_lock_entry_view_cos); }

TEST(SkiLockViewOpensTest, AViewAlongTheLevelLineEitherWayOpens) {
    for (double out : {180.0, 90.0}) {
        Vec3<double> const n = faceNormalAt(75.0, out);
        ASSERT_TRUE(isSkiLockFace(n, k_up));
        EXPECT_TRUE(skiLockViewOpens(n, k_up, planView(levelLineRad(out)))) << out;
        EXPECT_TRUE(skiLockViewOpens(n, k_up, planView(levelLineRad(out) + std::numbers::pi)))
            << out;
    }
}

TEST(SkiLockViewOpensTest, AViewOutOfOrIntoTheFaceDoesNotOpen) {
    for (double out : {180.0, 90.0}) {
        Vec3<double> const n = faceNormalAt(75.0, out);
        EXPECT_FALSE(skiLockViewOpens(n, k_up, planView(out * k_deg))) << "out " << out;
        EXPECT_FALSE(skiLockViewOpens(n, k_up, planView(out * k_deg + std::numbers::pi)))
            << "in " << out;
    }
}

TEST(SkiLockViewOpensTest, TheResultDoesNotDependOnTheFacesSteepness) {
    for (double out : {180.0, 90.0}) {
        for (int i = 0; i < 72; ++i) {
            Vec3<double> const view = planView(i * 5.0 * k_deg + 0.01);
            bool const plumb = skiLockViewOpens(faceNormalAt(90.0, out), k_up, view);
            for (double steep : {60.5, 75.0}) {
                ASSERT_TRUE(isSkiLockFace(faceNormalAt(steep, out), k_up)) << steep;
                EXPECT_EQ(skiLockViewOpens(faceNormalAt(steep, out), k_up, view), plumb)
                    << "out " << out << " steep " << steep << " view step " << i;
            }
        }
    }
}

TEST(SkiLockViewOpensTest, TheRuleTurnsWithTheFacesPlanDirection) {
    // A face facing -x and one facing +y: the same view offset from each face's own line gives
    // the same result.
    for (int i = 0; i < 72; ++i) {
        double const offset = i * 5.0 * k_deg + 0.01;
        EXPECT_EQ(
            skiLockViewOpens(faceNormalAt(75.0, 180.0), k_up,
                             planView(levelLineRad(180.0) + offset)),
            skiLockViewOpens(faceNormalAt(75.0, 90.0), k_up, planView(levelLineRad(90.0) + offset)))
            << "offset step " << i;
    }
}

TEST(SkiLockViewOpensTest, TheGateLiesAtTheEntryCosineOnEverySideOfTheLine) {
    constexpr double k_eps = 1e-6;
    for (double out : {180.0, 90.0}) {
        Vec3<double> const n = faceNormalAt(75.0, out);
        for (double base : {levelLineRad(out), levelLineRad(out) + std::numbers::pi}) {
            for (double sign : {-1.0, 1.0}) {
                EXPECT_TRUE(
                    skiLockViewOpens(n, k_up, planView(base + sign * (entryGateRad() - k_eps))))
                    << out << " " << base << " " << sign;
                EXPECT_FALSE(
                    skiLockViewOpens(n, k_up, planView(base + sign * (entryGateRad() + k_eps))))
                    << out << " " << base << " " << sign;
            }
        }
    }
}

TEST(SkiLockViewOpensTest, AViewAndItsReflectionAcrossTheOutDirectionAgree) {
    Vec3<double> const n = faceNormalAt(75.0, 180.0);
    for (int i = 0; i < 72; ++i) {
        double const a = i * 5.0 * k_deg + 0.01;
        // Reflection across o = -x maps plan angle pi + a to pi - a.
        EXPECT_EQ(skiLockViewOpens(n, k_up, planView(std::numbers::pi + a)),
                  skiLockViewOpens(n, k_up, planView(std::numbers::pi - a)))
            << "step " << i;
    }
}

// The shared floor rule: skiLockBoardClearance is the edge point's height over
// floorUnder(map, E.x, E.y, feet.z), as its Doxygen states, on a slab, in the cave and in a shaft.
TEST(SkiLockBoardClearanceTest, IsTheEdgeHeightOverFloorUnderAtTheFeetHeight) {
    GameMap const map = flatSlabWithShaft();
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Length const r = suitCapsule(t).radiusMm();
        struct Case {
            double edge_x_mm;
            double z_mm;
        };
        for (Case const c : {Case{6000.0, k_slab_top_mm + 400.0}, Case{6000.0, 1500.0},
                             Case{0.0, 3500.0}, Case{0.0, 6000.0}}) {
            Vec3<Length> const feet = feetOverEdge(c.edge_x_mm, c.z_mm, r);
            Vec3<double> const w{-1.0, 0.0, 0.0};
            Length const ex = feet.x + r * std::cos(k_ski_lock_board_lean) * w.x;
            Length const ez = feet.z - skiLockMinHeight(r);
            std::optional<IntervalBound> const f =
                floorUnder(map, MilliMeterF64{ex}, MilliMeterF64{feet.y}, MilliMeterF64{feet.z});
            ASSERT_TRUE(f.has_value()) << c.edge_x_mm << " " << c.z_mm;
            EXPECT_QUANTITY_NEAR(skiLockBoardClearance(map, feet, k_face_px, r),
                                 ez - Length{f->height_mm}, k_floor_tol_mm * mm)
                << suit::name(t) << " " << c.edge_x_mm << " " << c.z_mm;
        }
    }
}

// --- solid_surface and skiSurfaceTakesLock ---

GameMap floorWithUnstructuredWall() {
    GameMap map = floorWithWall();
    map.structures.back().surface = StructureSurface::k_unstructured;
    return map;
}

TEST(SkiSurfaceSolidSurfaceTest, AStructureSurfaceCarriesItsSolidsSurface) {
    GameMap const built = floorWithWall();
    GameMap const rock = floorWithUnstructuredWall();
    Vec3<Length> const feet = besideWall(100.0);
    for (Length const range : {Length{k_ski_range}, Length{k_ski_range + 500.0 * mm}}) {
        SkiSurface const a =
            skiSurfaceWithin(built, built.structures, feet, lightCapsule(), k_up, range);
        SkiSurface const b =
            skiSurfaceWithin(rock, rock.structures, feet, lightCapsule(), k_up, range);
        ASSERT_EQ(a.kind, SkiSurfaceKind::k_structure);
        ASSERT_EQ(b.kind, SkiSurfaceKind::k_structure);
        EXPECT_EQ(a.solid_surface, StructureSurface::k_structured);
        EXPECT_EQ(b.solid_surface, StructureSurface::k_unstructured);
    }
    EXPECT_EQ(skiSurface(rock, rock.structures, feet, lightCapsule(), k_up).solid_surface,
              StructureSurface::k_unstructured);
}

TEST(SkiSurfaceSolidSurfaceTest, TerrainRegionAndNothingFoundAreStructured) {
    GameMap const flat = flatFloor();
    SkiSurface const terrain =
        skiSurface(flat, flat.structures, feetMm(0.0, 0.0, 50.0), lightCapsule(), k_up);
    ASSERT_EQ(terrain.kind, SkiSurfaceKind::k_terrain);
    EXPECT_EQ(terrain.solid_surface, StructureSurface::k_structured);

    GameMap const shaft = flatSlabWithShaft();
    SkiSurface const region =
        skiSurface(shaft, shaft.structures, feetMm(3000.0 - lightRadiusMm() - 100.0, 0.0, 3500.0),
                   lightCapsule(), k_up);
    ASSERT_EQ(region.kind, SkiSurfaceKind::k_region);
    EXPECT_EQ(region.solid_surface, StructureSurface::k_structured);

    SkiSurface const none =
        skiSurface(flat, flat.structures, feetMm(0.0, 0.0, 5000.0), lightCapsule(), k_up);
    ASSERT_FALSE(none.found);
    EXPECT_EQ(none.solid_surface, StructureSurface::k_structured);
}

TEST(SkiSurfaceSolidSurfaceTest, AnUnstructuredTwinFindsTheBitIdenticalSurface) {
    GameMap const built = floorWithWall();
    GameMap const rock = floorWithUnstructuredWall();
    for (Vec3<Length> const& feet :
         {besideWall(50.0), besideWall(200.0), besideWall(300.0, 100.0), besideWall(50.0, 400.0)}) {
        expectSameSurface(skiSurface(built, built.structures, feet, lightCapsule(), k_up),
                          skiSurface(rock, rock.structures, feet, lightCapsule(), k_up), "twin");
        expectSameSurface(skiSurfaceWithin(built, built.structures, feet, lightCapsule(), k_up,
                                           k_ski_range + 300.0 * mm),
                          skiSurfaceWithin(rock, rock.structures, feet, lightCapsule(), k_up,
                                           k_ski_range + 300.0 * mm),
                          "twin within");
    }
}

SkiSurface structureFace(Vec3<double> const& normal,
                         StructureSurface surface = StructureSurface::k_structured) {
    SkiSurface s;
    s.found = true;
    s.kind = SkiSurfaceKind::k_structure;
    s.normal = normal;
    s.distance = 0.0 * mm;
    s.solid_surface = surface;
    return s;
}

TEST(SkiSurfaceTakesLockTest, AFoundStructuredFaceInTheLockBandTakesALock) {
    EXPECT_TRUE(skiSurfaceTakesLock(structureFace({1.0, 0.0, 0.0}), k_up));
    EXPECT_TRUE(skiSurfaceTakesLock(structureFace(faceAt(70.0)), k_up));
}

TEST(SkiSurfaceTakesLockTest, TheSameFaceUnstructuredDoesNot) {
    EXPECT_FALSE(skiSurfaceTakesLock(
        structureFace({1.0, 0.0, 0.0}, StructureSurface::k_unstructured), k_up));
    EXPECT_FALSE(
        skiSurfaceTakesLock(structureFace(faceAt(70.0), StructureSurface::k_unstructured), k_up));
}

TEST(SkiSurfaceTakesLockTest, ASurfaceNotFoundDoesNotWhateverItsOtherFields) {
    SkiSurface s = structureFace({1.0, 0.0, 0.0});
    s.found = false;
    EXPECT_FALSE(skiSurfaceTakesLock(s, k_up));
    EXPECT_FALSE(skiSurfaceTakesLock(SkiSurface{}, k_up));
}

TEST(SkiSurfaceTakesLockTest, AFaceOutsideTheBandDoesNot) {
    EXPECT_FALSE(skiSurfaceTakesLock(structureFace(k_up), k_up));
    EXPECT_FALSE(skiSurfaceTakesLock(structureFace(faceAt(55.0)), k_up));
    double const beyond = 2.0 * k_ski_overhang_slack;
    EXPECT_FALSE(
        skiSurfaceTakesLock(structureFace({std::sqrt(1.0 - beyond * beyond), 0.0, -beyond}), k_up));
}

TEST(SkiSurfaceTakesLockTest, TerrainAndRegionSurfacesFollowIsSkiLockFaceAlone) {
    double const s = k_ski_overhang_slack;
    std::vector<Vec3<double>> const normals = {
        {1.0, 0.0, 0.0}, faceAt(70.0), faceAt(55.0), k_up, {std::sqrt(1.0 - s * s), 0.0, -s},
        {0.0, 0.0, -1.0}};
    for (SkiSurfaceKind const kind : {SkiSurfaceKind::k_terrain, SkiSurfaceKind::k_region}) {
        for (Vec3<double> const& n : normals) {
            SkiSurface surface;
            surface.found = true;
            surface.kind = kind;
            surface.normal = n;
            EXPECT_EQ(skiSurfaceTakesLock(surface, k_up), isSkiLockFace(n, k_up))
                << static_cast<int>(kind) << " " << n.x << " " << n.z;
        }
    }
}

TEST(SkiLockFaceNearTest, IsEmptyBesideAnUnstructuredWall) {
    GameMap const built = floorWithWall();
    GameMap const rock = floorWithUnstructuredWall();
    PlayerState const body = lightAt(besideWall(100.0));
    std::optional<Vec3<double>> const built_face = skiLockFaceNear(body, built, built.structures);
    ASSERT_TRUE(built_face.has_value());
    EXPECT_NEAR(built_face->x, -1.0, 1e-3);
    EXPECT_NEAR(built_face->z, 0.0, 1e-3);
    EXPECT_FALSE(skiLockFaceNear(body, rock, rock.structures).has_value());
}

// --- distance_exact ---

// The ride surface's lowest line, mm, of every trough below at y = 0: far above the floor at 0.
constexpr double k_trough_z_mm = 3000.0;

// A half pipe open upward along y, its axis rising `slope` mm per mm along +y.
StructurePrimitive trough(double slope) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 5000.0;
    s.center_z_mm = k_trough_z_mm + s.radius_mm;
    s.sweep_start_rad = -90.0 * k_deg;
    s.sweep_rad = 180.0 * k_deg;
    s.length_mm = 12'000.0;
    s.slope = slope;
    return s;
}

// A box 1 m high whose top lies at `top_mm`.
StructurePrimitive boxWithTopAt(double top_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = 800.0;
    s.half_y_mm = 800.0;
    s.half_z_mm = 500.0;
    s.center_z_mm = top_mm - s.half_z_mm;
    return s;
}

GameMap floorWith(std::vector<StructurePrimitive> const& solids) {
    GameMap map = flatFloor();
    map.structures.insert(map.structures.end(), solids.begin(), solids.end());
    return map;
}

SkiSurface surfaceAt(GameMap const& map, Vec3<Length> const& feet, Length range = k_ski_range) {
    return skiSurfaceWithin(map, map.structures, feet, lightCapsule(), k_up, range);
}

TEST(SkiDistanceExactTest, FalseBesideAnArcWithASlopeEitherWayAndTrueBesideALevelOne) {
    Vec3<Length> const feet = feetMm(0.0, 0.0, k_trough_z_mm + 200.0);
    for (double const slope : {0.375, 0.05, 0.0, -0.05, -0.375}) {
        GameMap const map = floorWith({trough(slope)});
        for (Length const range : {Length{k_ski_range}, Length{k_ski_field_depth}}) {
            SkiSurface const s = surfaceAt(map, feet, range);
            ASSERT_EQ(s.kind, SkiSurfaceKind::k_structure) << slope;
            EXPECT_EQ(s.distance_exact, slope == 0.0) << slope;
        }
        expectSameSurface(skiSurface(map, map.structures, feet, lightCapsule(), k_up),
                          surfaceAt(map, feet), "trough");
    }
}

TEST(SkiDistanceExactTest, FalseBesideASlopedArcsEndFaceToo) {
    StructurePrimitive const arc = trough(0.375);
    double const end_y = 0.5 * arc.length_mm;
    // Past the +y end, the body's height spanning the pipe wall's end face.
    Vec3<Length> const feet =
        feetMm(0.0, end_y + lightRadiusMm() + 200.0, k_trough_z_mm + arc.slope * end_y - 1000.0);
    SkiSurface const s = surfaceAt(floorWith({arc}), feet);
    ASSERT_EQ(s.kind, SkiSurfaceKind::k_structure);
    ASSERT_GT(s.normal.y, 0.9);
    EXPECT_FALSE(s.distance_exact);
}

// One solid of every kind but the sloped arc, and feet a little above it.
struct ExactSolid {
    char const* name;
    StructurePrimitive solid;
    Vec3<Length> feet;
};
std::vector<ExactSolid> exactSolids() {
    std::vector<ExactSolid> out;
    out.push_back({"level arc", trough(0.0), feetMm(300.0, 0.0, k_trough_z_mm + 200.0)});
    StructurePrimitive bowl = trough(0.0);
    bowl.kind = StructureKind::k_bend;
    bowl.sweep_start_rad = 0.0;
    bowl.sweep_rad = 90.0 * k_deg;
    bowl.bend_rad = 2.0 * std::numbers::pi;
    out.push_back({"bend", bowl, feetMm(800.0, 0.0, k_trough_z_mm + 300.0)});
    StructurePrimitive const box = boxWithTopAt(4000.0);
    out.push_back({"box", box, feetMm(0.0, 0.0, 4200.0)});
    StructurePrimitive wedge = box;
    wedge.kind = StructureKind::k_wedge;
    out.push_back({"wedge", wedge, feetMm(0.0, 0.0, 4000.0)});
    StructurePrimitive frustum = box;
    frustum.kind = StructureKind::k_frustum;
    frustum.radius_mm = 1500.0;
    frustum.top_radius_mm = 900.0;
    out.push_back({"frustum", frustum, feetMm(0.0, 0.0, 4200.0)});
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.center_z_mm = 3000.0;
    sphere.radius_mm = 1000.0;
    out.push_back({"sphere", sphere, feetMm(200.0, 0.0, 4200.0)});
    StructurePrimitive capsule = sphere;
    capsule.kind = StructureKind::k_capsule;
    capsule.half_z_mm = 600.0;
    capsule.pitch_rad = 90.0 * k_deg;
    out.push_back({"capsule", capsule, feetMm(200.0, 0.0, 4200.0)});
    return out;
}

TEST(SkiDistanceExactTest, TrueBesideEveryOtherSolidWhoseDistanceIsTheSameAtEveryRange) {
    for (ExactSolid const& c : exactSolids()) {
        GameMap const map = floorWith({c.solid});
        SkiSurface const near = surfaceAt(map, c.feet);
        ASSERT_EQ(near.kind, SkiSurfaceKind::k_structure) << c.name;
        EXPECT_TRUE(near.distance_exact) << c.name;
        for (Length const range : {1.5 * k_ski_range, Length{k_ski_field_depth}}) {
            SkiSurface const far = surfaceAt(map, c.feet, range);
            ASSERT_EQ(far.kind, SkiSurfaceKind::k_structure) << c.name;
            EXPECT_TRUE(far.distance_exact) << c.name;
            EXPECT_QUANTITY_NEAR(near.distance, far.distance, 1e-6 * mm) << c.name;
            EXPECT_NEAR(magnitude(near.normal - far.normal), 0.0, 1e-9) << c.name;
        }
    }
}

TEST(SkiDistanceExactTest, OnlyAnArcReadsTheSlopeField) {
    for (ExactSolid const& c : exactSolids()) {
        if (c.solid.kind == StructureKind::k_arc) continue;
        StructurePrimitive solid = c.solid;
        solid.slope = 0.375;
        SkiSurface const s = surfaceAt(floorWith({solid}), c.feet);
        ASSERT_EQ(s.kind, SkiSurfaceKind::k_structure) << c.name;
        EXPECT_TRUE(s.distance_exact) << c.name;
    }
}

TEST(SkiDistanceExactTest, TrueOnTerrainARegionBoundaryAndWhenNothingIsFound) {
    GameMap const flat = flatFloor();
    SkiSurface const terrain = surfaceAt(flat, feetMm(0.0, 0.0, 50.0));
    ASSERT_EQ(terrain.kind, SkiSurfaceKind::k_terrain);
    EXPECT_TRUE(terrain.distance_exact);

    SkiSurface const region =
        surfaceAt(flatSlabWithShaft(), feetMm(3000.0 - lightRadiusMm() - 100.0, 0.0, 3500.0));
    ASSERT_EQ(region.kind, SkiSurfaceKind::k_region);
    EXPECT_TRUE(region.distance_exact);

    // Nothing in range, with a sloped arc on the map but out of range.
    SkiSurface const none =
        surfaceAt(floorWith({trough(0.375)}), feetMm(0.0, 0.0, k_trough_z_mm + 1000.0));
    ASSERT_FALSE(none.found);
    EXPECT_TRUE(none.distance_exact);
}

TEST(SkiDistanceExactTest, WithABoxAndASlopedArcInRangeItIsTheWinnersInEitherOrder) {
    StructurePrimitive const arc = trough(0.375);
    Vec3<Length> const feet = feetMm(0.0, 0.0, k_trough_z_mm + 300.0);
    ASSERT_FALSE(surfaceAt(floorWith({arc}), feet).distance_exact);
    for (bool const box_wins : {true, false}) {
        // The box's top 100 mm under the feet, or below the pipe's face.
        StructurePrimitive const box = boxWithTopAt(k_trough_z_mm + (box_wins ? 200.0 : -100.0));
        ASSERT_TRUE(surfaceAt(floorWith({box}), feet).found);
        for (std::vector<StructurePrimitive> const& solids :
             {std::vector<StructurePrimitive>{arc, box},
              std::vector<StructurePrimitive>{box, arc}}) {
            SkiSurface const s = surfaceAt(floorWith(solids), feet);
            ASSERT_EQ(s.kind, SkiSurfaceKind::k_structure) << box_wins;
            EXPECT_EQ(s.distance_exact, box_wins);
        }
    }
}

}  // namespace
}  // namespace unbound
