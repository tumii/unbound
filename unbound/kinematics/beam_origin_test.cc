/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/beam_origin.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_physics_tick_ns;

Vec3<ExactSpeed> speed(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{x * mm / s, y * mm / s, z * mm / s};
}

TickPoint tickAt(std::int64_t index) { return tickFromNanos(index * k_physics_tick_ns); }

// A rail-speed velocity in a non-axis direction (3, -4, 12) / 13, from the railgun row.
Vec3<ExactSpeed> railVelocity() {
    std::int64_t const v =
        weapon::describe(weapon::WeaponType::k_railgun).launch_speed.numerical_value_in(mm / s);
    return speed(v * 3 / 13, -v * 4 / 13, v * 12 / 13);
}

}  // namespace

// Component-wise equality of two exact vectors or points.
#define EXPECT_VEC_EQ(a, b)                 \
    do {                                    \
        auto const& lhs_ = (a);             \
        auto const& rhs_ = (b);             \
        EXPECT_QUANTITY_EQ(rhs_.x, lhs_.x); \
        EXPECT_QUANTITY_EQ(rhs_.y, lhs_.y); \
        EXPECT_QUANTITY_EQ(rhs_.z, lhs_.z); \
    } while (false)

TEST(BeamTravelTest, ZeroAndNegativeTicksGiveAZeroVector) {
    Vec3<ExactLength> const zero{0 * mm, 0 * mm, 0 * mm};
    EXPECT_VEC_EQ(beamTravel(railVelocity(), 0), zero);
    EXPECT_VEC_EQ(beamTravel(railVelocity(), -1), zero);
    EXPECT_VEC_EQ(beamTravel(railVelocity(), -100), zero);
}

TEST(BeamTravelTest, ZeroVelocityGivesAZeroVectorForAnyTicks) {
    Vec3<ExactLength> const zero{0 * mm, 0 * mm, 0 * mm};
    for (std::int64_t n : {0, 1, 7, 1000}) {
        SCOPED_TRACE(n);
        EXPECT_VEC_EQ(beamTravel(speed(0, 0, 0), n), zero);
    }
}

TEST(BeamTravelTest, IsLinearInTicksForWholeMillimetrePerTickTravel) {
    ASSERT_EQ(1'000'000'000 % k_physics_tick_ns, 0) << "test premise: whole ticks per second";
    Vec3<ExactSpeed> const v =
        speed(7 * k_ticks_per_second, -3 * k_ticks_per_second, 11 * k_ticks_per_second);
    Vec3<ExactLength> const one = beamTravel(v, 1);
    for (std::int64_t n : {2, 3, 10, 250}) {
        SCOPED_TRACE(n);
        Vec3<ExactLength> const expected{one.x * n, one.y * n, one.z * n};
        EXPECT_VEC_EQ(beamTravel(v, n), expected);
    }
}

TEST(BeamTravelTest, EachAxisRoundsOnItsOwnAndKeepsItsSign) {
    ASSERT_LT(k_physics_tick_ns, 500'000'000) << "test premise: 1 mm/s over a tick is under 0.5 mm";
    Vec3<ExactLength> const t =
        beamTravel(speed(1, -5 * k_ticks_per_second, 4 * k_ticks_per_second), 1);
    EXPECT_QUANTITY_EQ(0 * mm, t.x);
    EXPECT_QUANTITY_EQ(-5 * mm, t.y);
    EXPECT_QUANTITY_EQ(4 * mm, t.z);

    Vec3<ExactLength> const rail = beamTravel(railVelocity(), 1);
    EXPECT_GT(rail.x, 0 * mm);
    EXPECT_LT(rail.y, 0 * mm);
    EXPECT_GT(rail.z, 0 * mm);
}

TEST(BeamFireOriginTest, AtTheSpawnTickReturnsPrevPosition) {
    Vec3Point<ExactLength> const prev{1000 * mm, -2000 * mm, 3000 * mm};
    EXPECT_VEC_EQ(beamFireOrigin(prev, railVelocity(), tickAt(40), tickAt(40)), prev);
}

TEST(BeamFireOriginTest, BeforeTheSpawnTickReturnsPrevPosition) {
    Vec3Point<ExactLength> const prev{1000 * mm, -2000 * mm, 3000 * mm};
    EXPECT_VEC_EQ(beamFireOrigin(prev, railVelocity(), tickAt(40), tickAt(39)), prev);
    EXPECT_VEC_EQ(beamFireOrigin(prev, railVelocity(), tickAt(40), tickAt(10)), prev);
}

TEST(BeamFireOriginTest, ASubTickAgeCountsNoTickAndAWholeTickCountsOne) {
    Vec3Point<ExactLength> const prev{1000 * mm, -2000 * mm, 3000 * mm};
    Vec3<ExactSpeed> const v = railVelocity();
    TickPoint const spawn = tickAt(40);
    TickPoint const almost = tickFromNanos(toNanos(spawn) + k_physics_tick_ns - 1);
    TickPoint const one = tickFromNanos(toNanos(spawn) + k_physics_tick_ns);
    EXPECT_VEC_EQ(beamFireOrigin(prev, v, spawn, almost), prev);
    EXPECT_VEC_EQ(beamFireOrigin(prev, v, spawn, one), prev + (-beamTravel(v, 1)));
}

TEST(BeamFireOriginTest, IsTheExactInverseOfBeamTravelAtRailSpeed) {
    Vec3Point<ExactLength> const fire{12'345 * mm, -6'789 * mm, 2'001 * mm};
    Vec3<ExactSpeed> const v = railVelocity();
    TickPoint const spawn = tickAt(100);
    for (std::int64_t n : {1, 3, 10}) {
        SCOPED_TRACE(n);
        Vec3Point<ExactLength> const published = fire + beamTravel(v, n);
        EXPECT_VEC_EQ(beamFireOrigin(published, v, spawn, tickAt(100 + n)), fire);
    }
}

}  // namespace unbound
