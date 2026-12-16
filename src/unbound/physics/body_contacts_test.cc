/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/body_contacts.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// resolveBodyContacts against the hand-built fixture maps: one test per surface class, asserting
// the documented relations (on the bound, no velocity into the face, energy removed or not),
// never restitution numbers.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Capsule body() { return suitCapsule(suit::SuitType::k_medium); }

Vec3<Length> feetMm(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

Vec3<Speed> ms(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

std::optional<FaceId> startFace(GameMap const& map, Vec3<Length> const& feet) {
    return classifyVolumeContact(
               map, FootprintDisc{feet.x.in(mm), feet.y.in(mm), body().radiusMm()}, feet.z.in(mm))
        .face;
}

TickPoint now() { return tickFromNanos(10'000'000); }

BodyContacts resolve(GameMap const& map, Vec3<Length> const& feet, Vec3<Speed> const& v,
                     MovementConstraint const& constraint = freeHeading(),
                     std::span<StructurePrimitive const> solids = {},
                     std::span<RubberPatch const> patches = {}) {
    return resolveBodyContacts(feet, v, body(), 100.0 * kg, startFace(map, feet), now(), map,
                               constraint, solids, patches);
}

double xyMm(Vec3<Length> const& p, int axis) {
    return (axis == 0 ? p.x : p.y).numerical_value_in(mm);
}

constexpr auto k_pos_tol = 1e-6 * mm;
constexpr auto k_speed_tol = 1e-9 * m / s;

// A flat 16 m square with a rock slab floating from 2 m to 8 m over the ground at 0.
GameMap floatingSlab() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, 2000.0, 8000.0}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

TEST(BodyContactsTest, ABodyPlacedInsideRockLeavesItToTheNearestOpenInterval) {
    GameMap const map = floatingSlab();
    double const height_mm = body().heightMm().numerical_value_in(mm);
    for (double const z : {2300.0, 5500.0, 7900.0}) {
        BodyContacts const r = resolve(map, feetMm(0, 0, z), ms(0, 0, 0));
        double const end_z = r.feet.z.numerical_value_in(mm);
        EXPECT_FALSE(insideSolid(map, r.feet.x, r.feet.y, r.feet.z, k_ground_epsilon_mm * mm))
            << z << " -> " << end_z;
        double const up = 8000.0 - z;
        double const down = z - (2000.0 - height_mm);
        EXPECT_NEAR(end_z, up <= down ? 8000.0 : 2000.0 - height_mm, 1e-6) << z;
    }
}

TEST(BodyContactsTest, ABodyInOpenAirIsNotMovedByTheSolidBackstop) {
    GameMap const map = floatingSlab();
    BodyContacts const r = resolve(map, feetMm(0, 0, 9000.0), ms(0, 0, 0));
    BodyContacts const free_fall = resolve(flatFloor(), feetMm(0, 0, 9000.0), ms(0, 0, 0));
    EXPECT_QUANTITY_NEAR(r.feet.z, free_fall.feet.z, k_pos_tol);
}

TEST(BodyContactsTest, FreeFlightIntegratesAndRemovesNothing) {
    GameMap const map = flatFloor();
    Vec3<Length> const start = feetMm(0.0, 0.0, 2000.0);
    Vec3<Speed> const v = ms(3.0, 2.0, 1.0);
    BodyContacts const r = resolve(map, start, v);
    Vec3<Length> const expected = start + v * k_physics_tick;
    EXPECT_QUANTITY_NEAR(expected.x, r.feet.x, k_pos_tol);
    EXPECT_QUANTITY_NEAR(expected.y, r.feet.y, k_pos_tol);
    EXPECT_QUANTITY_NEAR(expected.z, r.feet.z, k_pos_tol);
    EXPECT_QUANTITY_EQ(v.x, r.velocity.x);
    EXPECT_QUANTITY_EQ(v.y, r.velocity.y);
    EXPECT_QUANTITY_EQ(v.z, r.velocity.z);
    EXPECT_QUANTITY_EQ(0.0 * m / s, r.removed_normal_speed);
    EXPECT_EQ(effectivePlayBounds(map), r.bounds);
}

TEST(BodyContactsTest, FallOntoFlatTerrainStopsOnTheGroundAndRemovesEnergy) {
    GameMap const map = flatFloor();
    BodyContacts const r = resolve(map, feetMm(0.0, 0.0, 50.0), ms(0.0, 0.0, -10.0));
    ASSERT_TRUE(r.end_contact.ground.has_value());
    EXPECT_QUANTITY_NEAR(r.end_contact.ground->height_mm, r.feet.z, 1.0 * mm);
    EXPECT_GE(r.velocity.z, 0.0 * m / s);
    EXPECT_GT(r.removed_normal_speed, 0.0 * m / s);
}

TEST(BodyContactsTest, RectanglePlayAreaCrossedOnPlusXClampsXAndStopsOutwardMotion) {
    GameMap map = flatFloor();
    map.play_bounds = PlayBoundsMm{-5000.0, 5000.0, -5000.0, 5000.0};
    Vec3<Speed> const v = ms(5.0, 0.0, 1.0);
    BodyContacts const r = resolve(map, feetMm(4990.0, 0.0, 2000.0), v);
    EXPECT_QUANTITY_NEAR(5000.0 * mm, r.feet.x, k_pos_tol);
    EXPECT_LE(r.velocity.x, 0.0 * m / s);
    EXPECT_QUANTITY_EQ(v.z, r.velocity.z);
    EXPECT_GT(r.removed_normal_speed, 0.0 * m / s);
}

TEST(BodyContactsTest, CirclePlayAreaCrossedEndsOnTheCircleAlongTheRayWithNoOutwardSpeed) {
    GameMap map = flatFloor();
    map.play_bounds = circleBounds(0.0, 0.0, 5000.0);
    Vec3<Length> const start = feetMm(3500.0, 3500.0, 2000.0);
    Vec3<Speed> const v = ms(5.0, 3.0, 0.0);
    BodyContacts const r = resolve(map, start, v);
    Vec3<Length> const free = start + v * k_physics_tick;
    ASSERT_GT(std::hypot(xyMm(free, 0), xyMm(free, 1)), 5000.0) << "setup: must cross the circle";

    double const ex = xyMm(r.feet, 0);
    double const ey = xyMm(r.feet, 1);
    EXPECT_NEAR(5000.0, std::hypot(ex, ey), 1e-6);
    // On the ray from the centre through the integrated point: zero cross product, same side.
    EXPECT_NEAR(0.0, ex * xyMm(free, 1) - ey * xyMm(free, 0), 1e-3);
    EXPECT_GT(ex * xyMm(free, 0) + ey * xyMm(free, 1), 0.0);
    double const radial = (r.velocity.x.numerical_value_in(m / s) * ex +
                           r.velocity.y.numerical_value_in(m / s) * ey) /
                          std::hypot(ex, ey);
    EXPECT_LE(radial, 1e-9);
    EXPECT_QUANTITY_EQ(v.z, r.velocity.z);
}

TEST(BodyContactsTest, ClampedSessionEndsOnTheSliceLine) {
    GameMap const map = flatFloor();
    double const k = 1.0 / std::sqrt(2.0);
    Slice slice;
    slice.origin = Vec3d{0.0, 1000.0, 0.0};
    slice.direction = Vec3d{k, k, 0.0};
    BodyContacts const r =
        resolve(map, feetMm(0.0, 1000.0, 2000.0), ms(3.0, -4.0, 0.5), clampedTo(slice));
    // Perpendicular distance of the end feet from the line (x/y).
    double const dx = xyMm(r.feet, 0) - 0.0;
    double const dy = xyMm(r.feet, 1) - 1000.0;
    EXPECT_NEAR(0.0, dx * k - dy * k, 1e-6);
}

// A 50 mm thick, tall wall whose near face is 20 mm ahead of the capsule's front at tick start; a
// ski-speed body's free move carries its axis past the far face, where a pose-only push-out would
// eject it on the far side.
struct WallSetup {
    double near_face_mm = 0.0;
    std::vector<StructurePrimitive> solids;
};

WallSetup thinWall() {
    WallSetup w;
    w.near_face_mm = body().radiusMm().numerical_value_in(mm) + 20.0;
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.half_x_mm = 25.0;
    box.half_y_mm = 3000.0;
    box.half_z_mm = 3000.0;
    box.center_x_mm = w.near_face_mm + box.half_x_mm;
    box.center_y_mm = 0.0;
    box.center_z_mm = 3000.0;
    w.solids.push_back(box);
    return w;
}

constexpr double k_ski_speed_ms = 60.0;

TEST(BodyContactsTest, ThinStructureWallAtSkiSpeedStopsOnTheNearSide) {
    GameMap const map = flatFloor();
    WallSetup const w = thinWall();
    Vec3<Length> const start = feetMm(0.0, 0.0, 1000.0);
    ASSERT_GT(xyMm(start + ms(k_ski_speed_ms, 0, 0) * k_physics_tick, 0), w.near_face_mm + 50.0)
        << "setup: the free move must carry the axis past the wall";
    BodyContacts const r =
        resolve(map, start, ms(k_ski_speed_ms, 0.0, 0.0), freeHeading(), w.solids);
    EXPECT_LE(xyMm(r.feet, 0) + body().radiusMm().numerical_value_in(mm), w.near_face_mm + 1e-3);
    EXPECT_LE(r.velocity.x, k_speed_tol);
    EXPECT_GT(r.removed_normal_speed, 0.0 * m / s);
}

std::vector<RubberPatch> patchOnWall(WallSetup const& w, double feet_z_mm) {
    RubberPatch p;
    double const mid_z = feet_z_mm + body().heightMm().numerical_value_in(mm) / 2.0;
    p.center = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(w.near_face_mm - 10.0)),
                                      exactLengthFromMm(0), exactLengthFromMm(std::llround(mid_z))};
    p.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    p.spawn_tick = tickFromNanos(0);
    return {p};
}

TEST(BodyContactsTest, WallContactOnAnActivePatchReflectsAndRemovesNothing) {
    GameMap const map = flatFloor();
    WallSetup const w = thinWall();
    Vec3<Length> const start = feetMm(0.0, 0.0, 1000.0);
    Vec3<Speed> const v = ms(k_ski_speed_ms, 0.0, 0.0);
    std::vector<RubberPatch> const patches = patchOnWall(w, 1000.0);
    std::optional<Vec3<Speed>> const bounce = rubberBounce(v, Vec3<double>{-1.0, 0.0, 0.0});
    ASSERT_TRUE(bounce.has_value());
    BodyContacts const r = resolve(map, start, v, freeHeading(), w.solids, patches);
    EXPECT_QUANTITY_NEAR(bounce->x, r.velocity.x, 1e-6 * m / s);
    EXPECT_QUANTITY_NEAR(bounce->y, r.velocity.y, 1e-6 * m / s);
    EXPECT_QUANTITY_NEAR(bounce->z, r.velocity.z, 1e-6 * m / s);
    EXPECT_QUANTITY_EQ(0.0 * m / s, r.removed_normal_speed);
    EXPECT_LE(xyMm(r.feet, 0) + body().radiusMm().numerical_value_in(mm), w.near_face_mm + 1e-3);
}

TEST(BodyContactsTest, EmptyPatchSpanEqualsAPatchNowhereNearTheContact) {
    GameMap const map = flatFloor();
    WallSetup const w = thinWall();
    Vec3<Length> const start = feetMm(0.0, 0.0, 1000.0);
    Vec3<Speed> const v = ms(k_ski_speed_ms, 0.0, 0.0);
    RubberPatch far;
    far.center = Vec3Point<ExactLength>{exactLengthFromMm(-7000), exactLengthFromMm(-7000),
                                        exactLengthFromMm(0)};
    far.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    far.spawn_tick = tickFromNanos(0);
    std::vector<RubberPatch> const far_patches{far};
    BodyContacts const empty = resolve(map, start, v, freeHeading(), w.solids, {});
    BodyContacts const with_far = resolve(map, start, v, freeHeading(), w.solids, far_patches);
    EXPECT_QUANTITY_EQ(with_far.feet.x, empty.feet.x);
    EXPECT_QUANTITY_EQ(with_far.feet.y, empty.feet.y);
    EXPECT_QUANTITY_EQ(with_far.feet.z, empty.feet.z);
    EXPECT_QUANTITY_EQ(with_far.velocity.x, empty.velocity.x);
    EXPECT_QUANTITY_EQ(with_far.velocity.y, empty.velocity.y);
    EXPECT_QUANTITY_EQ(with_far.velocity.z, empty.velocity.z);
    EXPECT_QUANTITY_EQ(with_far.removed_normal_speed, empty.removed_normal_speed);
}

// --- the contact rule on flat ground (no structures) ---

constexpr KilogramF64 k_mass = 100.0 * kg;

Speed relTol(Speed v) { return std::abs(v.numerical_value_in(m / s)) * 1e-9 * (m / s); }

TEST(BodyContactsTest, StraightDownLandingDemandsTheContactRuleAndBouncesTheRestitution) {
    GameMap const map = flatFloor();
    for (double const w_ms : {20.0, 45.0, 90.0}) {
        Speed const w = w_ms * m / s;
        BodyContacts const r = resolve(map, feetMm(0.0, 0.0, 50.0), ms(0.0, 0.0, -w_ms));
        double const demand = contactHitpoints(k_mass, k_impact_bounce_fraction, w);
        EXPECT_NEAR(demand, r.impact_demand, demand * 1e-9) << w_ms;
        EXPECT_QUANTITY_NEAR(w, r.removed_normal_speed, relTol(w)) << w_ms;
        EXPECT_QUANTITY_NEAR(k_impact_bounce_fraction * w, r.velocity.z, relTol(w)) << w_ms;
        EXPECT_QUANTITY_EQ(0.0 * m / s, r.velocity.x);
        EXPECT_QUANTITY_EQ(0.0 * m / s, r.velocity.y);
    }
}

TEST(BodyContactsTest, DemandStartsJustAboveTheSafeClosingSpeed) {
    GameMap const map = flatFloor();
    double const safe = k_contact_safe_speed.numerical_value_in(m / s);
    BodyContacts const below = resolve(map, feetMm(0.0, 0.0, 50.0), ms(0.0, 0.0, -(safe - 0.001)));
    EXPECT_EQ(0.0, below.impact_demand);
    EXPECT_GT(below.removed_normal_speed, 0.0 * m / s);
    BodyContacts const above = resolve(map, feetMm(0.0, 0.0, 50.0), ms(0.0, 0.0, -(safe + 0.001)));
    EXPECT_GT(above.impact_demand, 0.0);
}

TEST(BodyContactsTest, SlidingAlongTheGroundAddsNothing) {
    GameMap const map = flatFloor();
    Vec3<Speed> const v = ms(12.0, -4.0, 0.0);
    BodyContacts const r = resolve(map, feetMm(0.0, 0.0, 0.0), v);
    EXPECT_EQ(0.0, r.impact_demand);
    EXPECT_QUANTITY_EQ(0.0 * m / s, r.removed_normal_speed);
    EXPECT_QUANTITY_EQ(v.x, r.velocity.x);
    EXPECT_QUANTITY_EQ(v.y, r.velocity.y);
}

TEST(BodyContactsTest, ObliqueLandingKeepsItsHorizontalVelocityExactly) {
    GameMap const map = flatFloor();
    Vec3<Speed> const v = ms(30.0, -17.5, -40.0);
    BodyContacts const r = resolve(map, feetMm(0.0, 0.0, 50.0), v);
    ASSERT_GT(r.removed_normal_speed, 0.0 * m / s) << "setup: must land this tick";
    EXPECT_QUANTITY_EQ(v.x, r.velocity.x);
    EXPECT_QUANTITY_EQ(v.y, r.velocity.y);
    EXPECT_QUANTITY_NEAR(40.0 * m / s, r.removed_normal_speed, relTol(40.0 * m / s));
    EXPECT_QUANTITY_NEAR(k_impact_bounce_fraction * 40.0 * m / s, r.velocity.z, 1e-9 * m / s);
}

TEST(BodyContactsTest, VerticalWallLeavesTheVerticalSpeedUnchanged) {
    GameMap const map = flatFloor();
    WallSetup const w = thinWall();
    Vec3<Speed> const v = ms(k_ski_speed_ms, 0.0, -3.0);
    BodyContacts const r = resolve(map, feetMm(0.0, 0.0, 1000.0), v, freeHeading(), w.solids);
    ASSERT_GT(r.removed_normal_speed, 0.0 * m / s) << "setup: must hit the wall";
    EXPECT_QUANTITY_EQ(v.z, r.velocity.z);
    double const demand =
        contactHitpoints(k_mass, k_impact_bounce_fraction, k_ski_speed_ms * m / s);
    EXPECT_NEAR(demand, r.impact_demand, demand * 1e-9);
}

TEST(BodyContactsTest, DemandScalesWithTheMassPassed) {
    GameMap const map = flatFloor();
    Vec3<Length> const start = feetMm(0.0, 0.0, 50.0);
    Vec3<Speed> const v = ms(0.0, 0.0, -50.0);
    BodyContacts const light = resolveBodyContacts(
        start, v, body(), 100.0 * kg, startFace(map, start), now(), map, freeHeading(), {}, {});
    BodyContacts const heavy = resolveBodyContacts(
        start, v, body(), 300.0 * kg, startFace(map, start), now(), map, freeHeading(), {}, {});
    ASSERT_GT(light.impact_demand, 0.0);
    EXPECT_NEAR(3.0 * light.impact_demand, heavy.impact_demand, heavy.impact_demand * 1e-9);
    EXPECT_QUANTITY_EQ(light.velocity.z, heavy.velocity.z);
}

TEST(BodyContactsTest, RubberWallBounceAddsNoDemand) {
    GameMap const map = flatFloor();
    WallSetup const w = thinWall();
    std::vector<RubberPatch> const patches = patchOnWall(w, 1000.0);
    BodyContacts const r = resolve(map, feetMm(0.0, 0.0, 1000.0), ms(k_ski_speed_ms, 0.0, 0.0),
                                   freeHeading(), w.solids, patches);
    EXPECT_EQ(0.0, r.impact_demand);
}

TEST(BodyContactsTest, EndContactIsTheEndColumnClassifiedAtStartZAndStartFace) {
    GameMap const map = flatSlabWithShaft();
    Vec3<Length> const start = feetMm(-5000.0, 500.0, 500.0);
    std::optional<FaceId> const face = startFace(map, start);
    BodyContacts const r = resolve(map, start, ms(6.0, 2.0, -1.0));
    VolumeContact const expected = classifyVolumeContact(
        map, FootprintDisc{r.feet.x.in(mm), r.feet.y.in(mm), body().radiusMm()}, start.z.in(mm),
        face);
    EXPECT_EQ(expected.face, r.end_contact.face);
    ASSERT_EQ(expected.ground.has_value(), r.end_contact.ground.has_value());
    if (expected.ground) {
        EXPECT_QUANTITY_EQ(expected.ground->height_mm, r.end_contact.ground->height_mm);
    }
    ASSERT_EQ(expected.ceiling.has_value(), r.end_contact.ceiling.has_value());
    if (expected.ceiling) {
        EXPECT_QUANTITY_EQ(expected.ceiling->height_mm, r.end_contact.ceiling->height_mm);
    }
}

// --- structure floor slide: a body pressed onto a walkable structure top keeps its move ---

constexpr suit::SuitType k_all_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                          suit::SuitType::k_heavy};
constexpr double k_top_mm = 1000.0;
constexpr double k_press_ms = 0.1;  // about one tick of gravity
constexpr double k_slide_tol_mm = 1.0;

double tickMm(double v_ms) { return v_ms * k_physics_tick.numerical_value_in(s) * 1000.0; }
double msForTickMm(double d_mm) { return d_mm / 1000.0 / k_physics_tick.numerical_value_in(s); }
double radiusOf(suit::SuitType t) { return suitCapsule(t).radiusMm().numerical_value_in(mm); }

BodyContacts resolveSuit(suit::SuitType t, GameMap const& map, Vec3<Length> const& feet,
                         Vec3<Speed> const& v, std::span<StructurePrimitive const> solids) {
    Capsule const c = suitCapsule(t);
    std::optional<FaceId> const face =
        classifyVolumeContact(map, FootprintDisc{feet.x.in(mm), feet.y.in(mm), c.radiusMm()},
                              feet.z.in(mm))
            .face;
    return resolveBodyContacts(feet, v, c, k_mass, face, now(), map, freeHeading(), solids, {});
}

// A box on the floor whose top is at `top_mm`, spanning x = [x0, x1], y = [-3000, 3000].
StructurePrimitive boxTop(double x0_mm, double x1_mm, double top_mm) {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.half_x_mm = (x1_mm - x0_mm) / 2.0;
    b.half_y_mm = 3000.0;
    b.half_z_mm = top_mm / 2.0;
    b.center_x_mm = (x0_mm + x1_mm) / 2.0;
    b.center_z_mm = top_mm / 2.0;
    return b;
}

void expectFloorSlide(suit::SuitType t, double advance_mm) {
    SCOPED_TRACE(::testing::Message()
                 << "suit " << static_cast<int>(t) << " advance " << advance_mm);
    GameMap const map = flatFloor();
    std::vector<StructurePrimitive> const solids{boxTop(-6000.0, 6000.0, k_top_mm)};
    Vec3<Length> const start = feetMm(-2000.0, 0.0, k_top_mm);
    double const v = msForTickMm(advance_mm);
    BodyContacts const r = resolveSuit(t, map, start, ms(v, 0.0, -k_press_ms), solids);
    EXPECT_QUANTITY_NEAR(start.x + advance_mm * mm, r.feet.x, k_slide_tol_mm * mm);
    EXPECT_QUANTITY_NEAR(k_top_mm * mm, r.feet.z, k_slide_tol_mm * mm);
    EXPECT_QUANTITY_NEAR(v * m / s, r.velocity.x, relTol(v * m / s));
    EXPECT_GE(r.velocity.z, 0.0 * m / s);
}

TEST(BodyContactsTest, FloorSlideKeepsTheWholeMoveAtOneSubstepForEverySuit) {
    for (suit::SuitType const t : k_all_suits) expectFloorSlide(t, radiusOf(t) / 4.0);
}

TEST(BodyContactsTest, FloorSlideKeepsTheWholeMoveAtSeveralSubstepsForEverySuit) {
    for (suit::SuitType const t : k_all_suits) expectFloorSlide(t, 2.0 * radiusOf(t));
}

TEST(BodyContactsTest, FloorSlideKeepsTheWholeMoveEitherSideOfHalfTheRadius) {
    for (suit::SuitType const t : k_all_suits) {
        expectFloorSlide(t, radiusOf(t) / 2.0 - 1.0);
        expectFloorSlide(t, radiusOf(t) / 2.0 + 1.0);
    }
}

TEST(BodyContactsTest, FloorSlideResolvesTheFloorContactExactlyOnce) {
    GameMap const map = flatFloor();
    std::vector<StructurePrimitive> const solids{boxTop(-6000.0, 6000.0, k_top_mm)};
    Vec3<Length> const start = feetMm(-2000.0, 0.0, k_top_mm);
    double const safe = k_contact_safe_speed.numerical_value_in(m / s);
    for (suit::SuitType const t : k_all_suits) {
        for (double const w_ms : {k_press_ms, safe + 1.0}) {
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t) << " w " << w_ms);
            Speed const w = w_ms * m / s;
            double const v = msForTickMm(2.0 * radiusOf(t));
            BodyContacts const r = resolveSuit(t, map, start, ms(v, 0.0, -w_ms), solids);
            EXPECT_QUANTITY_NEAR(w, r.removed_normal_speed, k_speed_tol + relTol(w));
            double const demand = contactHitpoints(k_mass, k_impact_bounce_fraction, w);
            EXPECT_NEAR(demand, r.impact_demand, demand * 1e-9);
        }
    }
}

TEST(BodyContactsTest, FloorSlideStillStopsAtAThinWallOnTheTop) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        for (double const gap_mm : {0.0, 0.5}) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(t) << " gap " << gap_mm);
            double const r_mm = radiusOf(t);
            double const near_face = r_mm + 100.0;
            StructurePrimitive wall;
            wall.kind = StructureKind::k_box;
            wall.half_x_mm = 25.0;
            wall.half_y_mm = 3000.0;
            wall.half_z_mm = 1000.0;
            wall.center_x_mm = near_face + wall.half_x_mm;
            wall.center_z_mm = k_top_mm + wall.half_z_mm;
            ASSERT_GT(2.0 * wall.half_z_mm, k_step_height_mm);
            std::vector<StructurePrimitive> const solids{boxTop(-6000.0, 6000.0, k_top_mm), wall};
            Vec3<Length> const start = feetMm(0.0, 0.0, k_top_mm + gap_mm);
            // At ski speed or faster: the free move carries the axis past the wall's far face.
            double const v =
                std::max(k_ski_speed_ms, msForTickMm(near_face + 2.0 * wall.half_x_mm + 100.0));
            BodyContacts const r = resolveSuit(t, map, start, ms(v, 0.0, -k_press_ms), solids);
            EXPECT_LE(xyMm(r.feet, 0) + r_mm, near_face + 1e-3);
            EXPECT_LE(r.velocity.x, k_speed_tol);
        }
    }
}

TEST(BodyContactsTest, FloorSlideStillLiftsOntoAStepOnTheTop) {
    GameMap const map = flatFloor();
    double const high_top = k_top_mm + k_step_height_mm / 2.0;
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        double const r_mm = radiusOf(t);
        double const near_face = r_mm + 50.0;
        std::vector<StructurePrimitive> const solids{boxTop(-6000.0, 6000.0, k_top_mm),
                                                     boxTop(near_face, 6000.0, high_top)};
        for (double const gap_mm : {0.0, 0.5}) {
            SCOPED_TRACE(::testing::Message() << "gap " << gap_mm);
            Vec3<Length> const start = feetMm(0.0, 0.0, k_top_mm + gap_mm);
            double const v = msForTickMm(near_face + 2.0 * r_mm);
            BodyContacts const r = resolveSuit(t, map, start, ms(v, 0.0, -k_press_ms), solids);
            EXPECT_QUANTITY_NEAR(high_top * mm, r.feet.z, k_slide_tol_mm * mm);
            EXPECT_QUANTITY_NEAR(v * m / s, r.velocity.x, relTol(v * m / s));
            EXPECT_GT(r.step_lift, 0.0 * mm);
        }
    }
}

TEST(BodyContactsTest, StartTouchOnAConvexNonBoxTopSlides) {
    GameMap const map = flatFloor();
    StructurePrimitive drum;
    drum.kind = StructureKind::k_frustum;
    drum.radius_mm = 5000.0;
    drum.top_radius_mm = 5000.0;
    drum.half_z_mm = k_top_mm / 2.0;
    drum.center_z_mm = k_top_mm / 2.0;
    std::vector<StructurePrimitive> const solids{drum};
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        Vec3<Length> const start = feetMm(-2000.0, 0.0, k_top_mm);
        double const advance = 2.0 * radiusOf(t);
        double const v = msForTickMm(advance);
        BodyContacts const r = resolveSuit(t, map, start, ms(v, 0.0, -k_press_ms), solids);
        EXPECT_QUANTITY_NEAR(start.x + advance * mm, r.feet.x, k_slide_tol_mm * mm);
        EXPECT_QUANTITY_NEAR(k_top_mm * mm, r.feet.z, k_slide_tol_mm * mm);
        EXPECT_QUANTITY_NEAR(v * m / s, r.velocity.x, relTol(v * m / s));
    }
}

TEST(BodyContactsTest, FloorSlideCrossesAFlushSeamBetweenTwoTops) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        double const r_mm = radiusOf(t);
        double const seam = r_mm;
        std::vector<StructurePrimitive> const solids{boxTop(-6000.0, seam, k_top_mm),
                                                     boxTop(seam, 6000.0, k_top_mm)};
        Vec3<Length> const start = feetMm(0.0, 0.0, k_top_mm);
        double const advance = 4.0 * r_mm;
        double const v = msForTickMm(advance);
        BodyContacts const r = resolveSuit(t, map, start, ms(v, 0.0, -k_press_ms), solids);
        EXPECT_QUANTITY_NEAR(advance * mm, r.feet.x, k_slide_tol_mm * mm);
        EXPECT_QUANTITY_NEAR(k_top_mm * mm, r.feet.z, k_slide_tol_mm * mm);
        EXPECT_QUANTITY_NEAR(v * m / s, r.velocity.x, relTol(v * m / s));
    }
}

TEST(BodyContactsTest, StartTouchOnAWallIsAnOverlapThatTakesTheEndPose) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        double const r_mm = radiusOf(t);
        StructurePrimitive wall;
        wall.kind = StructureKind::k_box;
        wall.half_x_mm = 6000.0;
        wall.half_y_mm = 500.0;
        wall.half_z_mm = 3000.0;
        wall.center_y_mm = r_mm + wall.half_y_mm;  // -y face touches the capsule at the start
        wall.center_z_mm = 3000.0;
        std::vector<StructurePrimitive> const solids{wall};
        Vec3<Length> const start = feetMm(0.0, 0.0, 1000.0);
        double const advance = 2.0 * r_mm;
        BodyContacts const r =
            resolveSuit(t, map, start, ms(msForTickMm(advance), 0.0, 0.0), solids);
        // Not stopped at the start pose (hit_t == 0): the end pose along the wall is kept.
        EXPECT_QUANTITY_NEAR(advance * mm, r.feet.x, k_slide_tol_mm * mm);
        EXPECT_LE(xyMm(r.feet, 1), 1e-3);  // not pushed into the wall
    }
}

TEST(BodyContactsTest, StartTouchOnAnArcFloorIsAnOverlapThatTakesTheEndPose) {
    GameMap const map = flatFloor();
    double const axis_z = 6000.0;
    double const ride = 5000.0;
    StructurePrimitive pipe;
    pipe.kind = StructureKind::k_arc;
    pipe.radius_mm = ride;
    pipe.thickness_mm = 300.0;
    pipe.sweep_start_rad = -0.5;
    pipe.sweep_rad = 1.0;
    pipe.length_mm = 12000.0;
    pipe.arc_concave = true;
    pipe.center_z_mm = axis_z;
    std::vector<StructurePrimitive> const solids{pipe};
    double const bottom = axis_z - ride;
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        // Along the extrusion axis (local y) the ride surface is flat, so the end pose is the
        // free move, resting on the bottom line.
        Vec3<Length> const start = feetMm(0.0, -2000.0, bottom);
        double const advance = 2.0 * radiusOf(t);
        double const v = msForTickMm(advance);
        BodyContacts const r = resolveSuit(t, map, start, ms(0.0, v, -k_press_ms), solids);
        EXPECT_QUANTITY_NEAR(start.y + advance * mm, r.feet.y, k_slide_tol_mm * mm);
        EXPECT_QUANTITY_NEAR(bottom * mm, r.feet.z, k_slide_tol_mm * mm);
        EXPECT_QUANTITY_NEAR(v * m / s, r.velocity.y, relTol(v * m / s));
    }
}

// A wedge on the floor over x = [-hx, hx] whose top rises along +x from z = 0 to 2 * hz.
StructurePrimitive rampWedge(double hx_mm, double hz_mm) {
    StructurePrimitive w;
    w.kind = StructureKind::k_wedge;
    w.half_x_mm = hx_mm;
    w.half_y_mm = 3000.0;
    w.half_z_mm = hz_mm;
    w.center_z_mm = hz_mm;
    return w;
}

TEST(BodyContactsTest, FloorSlideKeepsTheMoveDownAWalkableStructureSlope) {
    GameMap const map = flatFloor();
    double const hx = 4000.0;
    double const hz = 1000.0;
    double const slope = hz / hx;  // dz/dx of the face
    double const len = std::sqrt(1.0 + slope * slope);
    double const nx = -slope / len;
    double const nz = 1.0 / len;
    ASSERT_GE(nz, k_walk_support_cos) << "setup: the face must be walkable";
    std::vector<StructurePrimitive> const solids{rampWedge(hx, hz)};
    auto const face_z = [&](double x) { return hz + slope * x; };
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        double const r_mm = radiusOf(t);
        // The capsule's bottom sphere tangent to the face: feet sit r(1/nz - 1) above it.
        double const rest = r_mm * (1.0 / nz - 1.0);
        double const x0 = 2000.0;
        Vec3<Length> const start = feetMm(x0, 0.0, face_z(x0) + rest);
        double const speed = msForTickMm(2.0 * r_mm);
        // Down the slope (-x), plus a small press into the face.
        double const vx = -speed / len - k_press_ms * nx;
        double const vz = -speed * slope / len - k_press_ms * nz;
        BodyContacts const r = resolveSuit(t, map, start, ms(vx, 0.0, vz), solids);
        double const free_advance = tickMm(speed / len);
        double const advance = x0 - xyMm(r.feet, 0);
        EXPECT_GE(advance, 0.99 * free_advance);
        EXPECT_NEAR(face_z(xyMm(r.feet, 0)) + rest, r.feet.z.numerical_value_in(mm),
                    k_slide_tol_mm);
    }
}

TEST(BodyContactsTest, ASteepStructureFaceHitMidSweepStillStopsTheBody) {
    GameMap const map = flatFloor();
    double const hx = 1000.0;
    double const hz = 2000.0;
    double const slope = hz / hx;
    double const len = std::sqrt(1.0 + slope * slope);
    ASSERT_LT(1.0 / len, k_walk_support_cos) << "setup: the face must not be walkable";
    std::vector<StructurePrimitive> const solids{rampWedge(hx, hz)};
    double const feet_z = 1000.0;
    for (suit::SuitType const t : k_all_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(t));
        double const r_mm = radiusOf(t);
        // The axis' lowest point first touches the face at this feet x.
        double const hit_x = -hx + (feet_z + r_mm - r_mm * len) / slope;
        double const x0 = hit_x - 100.0;
        double const free_end = x0 + 4.0 * r_mm;
        Vec3<Length> const start = feetMm(x0, 0.0, feet_z);
        BodyContacts const r =
            resolveSuit(t, map, start, ms(msForTickMm(free_end - x0), 0.0, 0.0), solids);
        // The sweep's hit pose is not promised to the millimetre, so the stop is asserted as a
        // loss of at least half the travel past the first touch, against the full move a floor
        // slide would keep.
        double const advance = xyMm(r.feet, 0) - x0;
        EXPECT_LE(advance, (free_end - x0) - (free_end - hit_x) / 2.0);
        EXPECT_LE(r.velocity.x, msForTickMm(free_end - x0) * m / s * (1.0 / len) + k_speed_tol);
    }
}

}  // namespace
}  // namespace unbound
