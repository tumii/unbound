/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/free_flight.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_description.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The contact-free tick of a round, and its stored form against the round stepProjectile flies.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::ProjectileDescription;
using weapon::ProjectileType;
using weapon::WeaponType;

constexpr Length k_length_tolerance = 1e-6 * mm;
constexpr Speed k_speed_tolerance = 1e-6 * mm / s;

// A body with only the given forces.
ProjectileDescription bodyWith(bool gravity, PerMilliMeterF64 air_drag) {
    ProjectileDescription d = weapon::describe(ProjectileType::k_mortar_shell);
    d.affected_by_gravity = gravity;
    d.air_drag = air_drag;
    return d;
}

TEST(FreeFlightStepTest, WithoutGravityAndDragTheVelocityStaysAndThePositionMovesByIt) {
    Vec3<Length> const p{1.0 * m, -2.0 * m, 3.0 * m};
    Vec3<Speed> const v{30.0 * m / s, -40.0 * m / s, 5.0 * m / s};
    FlightPoint const next = freeFlightStep(p, v, bodyWith(false, 0.0 / mm));
    EXPECT_QUANTITY_EQ(next.velocity.x, v.x);
    EXPECT_QUANTITY_EQ(next.velocity.y, v.y);
    EXPECT_QUANTITY_EQ(next.velocity.z, v.z);
    EXPECT_QUANTITY_NEAR(next.position.x, p.x + v.x * k_physics_tick, k_length_tolerance);
    EXPECT_QUANTITY_NEAR(next.position.y, p.y + v.y * k_physics_tick, k_length_tolerance);
    EXPECT_QUANTITY_NEAR(next.position.z, p.z + v.z * k_physics_tick, k_length_tolerance);
}

TEST(FreeFlightStepTest, AtRestWithGravityOnlyZChangesAndThePositionUsesTheNewVelocity) {
    Vec3<Length> const p{1.0 * m, -2.0 * m, 3.0 * m};
    Vec3<Speed> const rest{};
    FlightPoint const next = freeFlightStep(p, rest, bodyWith(true, 1e-6 / mm));
    EXPECT_QUANTITY_EQ(next.velocity.x, rest.x);
    EXPECT_QUANTITY_EQ(next.velocity.y, rest.y);
    EXPECT_QUANTITY_EQ(next.position.x, p.x);
    EXPECT_QUANTITY_EQ(next.position.y, p.y);
    EXPECT_QUANTITY_NEAR(next.velocity.z, -k_gravity * k_physics_tick, k_speed_tolerance);
    EXPECT_QUANTITY_NEAR(next.position.z, p.z + next.velocity.z * k_physics_tick,
                         k_length_tolerance);
}

TEST(FreeFlightStepTest, DragTakesTheDocumentedShareOfTheVelocityAgainstItsDirection) {
    Vec3<Speed> const v{30.0 * m / s, -40.0 * m / s, 0.0 * m / s};
    PerMilliMeterF64 const drag = 1e-5 / mm;
    FlightPoint const next = freeFlightStep(Vec3<Length>{}, v, bodyWith(false, drag));
    Speed const lost = drag * magnitude(v) * magnitude(v) * k_physics_tick;
    ASSERT_GT(lost, 0.0 * m / s);
    EXPECT_QUANTITY_NEAR(magnitude(next.velocity), magnitude(v) - lost, k_speed_tolerance);
    EXPECT_QUANTITY_NEAR(next.velocity.x * 40.0, -next.velocity.y * 30.0, k_speed_tolerance);
    EXPECT_QUANTITY_EQ(next.velocity.z, v.z);
}

TEST(StoredFlightStepTest, EachComponentRoundsToTheNearestWholeValueHalvesAwayFromZero) {
    // One tick at n * 100 mm/s moves n mm, so these speeds end at and around half millimetres.
    struct Case {
        ExactSpeed speed;
        ExactLength moved;
    };
    ProjectileDescription const inert = bodyWith(false, 0.0 / mm);
    for (Case const c :
         {Case{40 * mm / s, 0 * mm}, Case{50 * mm / s, 1 * mm}, Case{140 * mm / s, 1 * mm},
          Case{160 * mm / s, 2 * mm}, Case{250 * mm / s, 3 * mm}}) {
        StoredFlightPoint const next =
            storedFlightStep({{}, {c.speed, -c.speed, 0 * mm / s}}, inert);
        EXPECT_QUANTITY_EQ(next.position.x, c.moved);
        EXPECT_QUANTITY_EQ(next.position.y, -c.moved);
        EXPECT_QUANTITY_EQ(next.velocity.x, c.speed);
        EXPECT_QUANTITY_EQ(next.velocity.y, -c.speed);
    }
}

TEST(StoredFlightStepTest, IsTheUnroundedStepWithinHalfAMillimetre) {
    ProjectileDescription const& body = weapon::describe(ProjectileType::k_mortar_shell);
    StoredFlightPoint const from{{1234 * mm, -567 * mm, 89'000 * mm},
                                 {61'234 * mm / s, -23'456 * mm / s, 34'567 * mm / s}};
    FlightPoint const exact = freeFlightStep(
        Vec3<Length>{from.position.x, from.position.y, from.position.z}, from.velocity, body);
    StoredFlightPoint const stored = storedFlightStep(from, body);
    Length const half_mm = 0.5 * mm + k_length_tolerance;
    Speed const half_mm_s = 0.5 * mm / s + k_speed_tolerance;
    EXPECT_QUANTITY_NEAR(stored.position.x, exact.position.x, half_mm);
    EXPECT_QUANTITY_NEAR(stored.position.y, exact.position.y, half_mm);
    EXPECT_QUANTITY_NEAR(stored.position.z, exact.position.z, half_mm);
    EXPECT_QUANTITY_NEAR(stored.velocity.x, exact.velocity.x, half_mm_s);
    EXPECT_QUANTITY_NEAR(stored.velocity.y, exact.velocity.y, half_mm_s);
    EXPECT_QUANTITY_NEAR(stored.velocity.z, exact.velocity.z, half_mm_s);
}

// The stored launch velocity of a `weapon` round along `direction`.
Vec3<ExactSpeed> launchVelocity(WeaponType weapon, Vec3<double> const& direction) {
    Vec3<Speed> const v = normalized(direction) * Speed{weapon::describe(weapon).launch_speed};
    auto const stored = [](Speed c) -> ExactSpeed {
        return static_cast<std::int64_t>(std::llround(c.numerical_value_in(mm / s))) * mm / s;
    };
    return {stored(v.x), stored(v.y), stored(v.z)};
}

bool outsideTheMap(GameMap const& map, Vec3Point<ExactLength> const& p) {
    Length const half_width = map.width_m / 2.0 * m;
    Length const half_depth = map.depth_m / 2.0 * m;
    Length const x = p.x;
    Length const y = p.y;
    return x > half_width || x < -half_width || y > half_depth || y < -half_depth;
}

TEST(StoredFlightStepTest, EqualsTheRoundStepProjectileFliesOnEveryTick) {
    GameMap const map = kilometreFlatFloor();
    constexpr int k_ticks = 300;
    // Gravity and drag, drag alone (the disc), neither (the rail slug).
    for (WeaponType const weapon :
         {WeaponType::k_mortar, WeaponType::k_grenade_launcher_l, WeaponType::k_chaingun_l,
          WeaponType::k_disc_launcher_s, WeaponType::k_railgun}) {
        ProjectileDescription const& body = weapon::describe(weapon::projectile(weapon));
        for (Vec3<double> const& direction :
             {Vec3<double>{1, 0, 0}, Vec3<double>{-3, 4, 5}, Vec3<double>{0.3, -0.7, -0.2},
              Vec3<double>{-0.1, -0.2, 1}, Vec3<double>{0, 0, -1}}) {
            SCOPED_TRACE(::testing::Message() << weapon::name(weapon) << " along " << direction.x
                                              << ", " << direction.y << ", " << direction.z);
            // High enough that no round reaches the floor within the run.
            StoredFlightPoint point{{17 * mm, -23 * mm, 20'000'000 * mm},
                                    launchVelocity(weapon, direction)};
            ProjectileState round;
            round.spawn.weapon = weapon;
            round.live.position = point.position;
            round.live.prev_position = point.position;
            round.live.velocity = point.velocity;
            int compared = 0;
            for (int t = 0; t < k_ticks; ++t) {
                round = stepProjectile(round, map, tickFromNanos(0), freeHeading());
                point = storedFlightStep(point, body);
                if (round.live.left_map_at) {
                    EXPECT_TRUE(outsideTheMap(map, point.position))
                        << "it left the map inside its extent at tick " << t;
                    break;
                }
                EXPECT_QUANTITY_EQ(point.position.x, round.live.position.x);
                EXPECT_QUANTITY_EQ(point.position.y, round.live.position.y);
                EXPECT_QUANTITY_EQ(point.position.z, round.live.position.z);
                EXPECT_QUANTITY_EQ(point.velocity.x, round.live.velocity.x);
                EXPECT_QUANTITY_EQ(point.velocity.y, round.live.velocity.y);
                EXPECT_QUANTITY_EQ(point.velocity.z, round.live.velocity.z);
                ASSERT_FALSE(HasFailure()) << "tick " << t;
                ++compared;
            }
            EXPECT_GT(compared, 0);
        }
    }
}

}  // namespace
}  // namespace unbound
