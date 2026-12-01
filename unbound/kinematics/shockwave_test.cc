/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// shockwaveDistance, projectileRadius, shockwavePush and shockwaveFade of
// unbound/kinematics/projectile.hpp against their contracts, and the gap-free formation of a shot's
// seven parts.

#include "unbound/common/weapon/shockwave.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr WeaponType k_w = WeaponType::k_boom_blaster;

weapon::Shockwave const& row() { return *extension<weapon::Shockwave>(k_w); }

std::int64_t lifetimeNs() { return weapon::describe(k_w).lifetime.numerical_value_in(ns); }

ProjectileState part(std::int64_t spawn_ns = 1'000'000) {
    ProjectileState p;
    p.spawn.weapon = k_w;
    p.spawn.spawn_timestamp = tickFromNanos(spawn_ns);
    p.live.velocity = Vec3<ExactSpeed>{69'444 * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

TickPoint after(ProjectileState const& p, std::int64_t age_ns) {
    return p.spawn.spawn_timestamp + age_ns * ns;
}

MomentumF64 perPart() {
    return row().peak_impulse / static_cast<double>(weapon::describe(k_w).firing.pellets);
}

TEST(ShockwaveKinematicsTest, AtTheMuzzleDistanceIsZeroRadiusIsStartAndPushIsThePeaksShare) {
    ProjectileState const p = part();
    TickPoint const t = after(p, 0);
    EXPECT_QUANTITY_EQ(0.0 * mm, shockwaveDistance(p, t));
    EXPECT_QUANTITY_NEAR(row().start_radius, projectileRadius(p, t), 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(perPart(), shockwavePush(p, t), 1e-6 * kg * mm / s);
    EXPECT_DOUBLE_EQ(shockwaveFade(p, t), 1.0);
}

TEST(ShockwaveKinematicsTest, AllPartsAtTheMuzzleSumToThePeak) {
    ProjectileState const p = part();
    double const pellets = static_cast<double>(weapon::describe(k_w).firing.pellets);
    EXPECT_QUANTITY_NEAR(row().peak_impulse, shockwavePush(p, after(p, 0)) * pellets,
                         1e-3 * kg * mm / s);
}

TEST(ShockwaveKinematicsTest, AtAndAfterTheLifetimeDistanceIsRangeRadiusIsEndAndPushIsZero) {
    ProjectileState const p = part();
    for (std::int64_t age : {lifetimeNs(), lifetimeNs() * 2}) {
        TickPoint const t = after(p, age);
        EXPECT_QUANTITY_NEAR(row().range, shockwaveDistance(p, t), 1.0 * mm);
        EXPECT_QUANTITY_NEAR(row().end_radius, projectileRadius(p, t), 0.1 * mm);
        EXPECT_QUANTITY_NEAR(0.0 * kg * mm / s, shockwavePush(p, t), perPart() * 1e-4);
        EXPECT_NEAR(shockwaveFade(p, t), 0.0, 1e-4);
    }
    // Strictly past the clamp everything is exactly the end state.
    TickPoint const late = after(p, lifetimeNs() * 2);
    EXPECT_QUANTITY_EQ(row().range, shockwaveDistance(p, late));
    EXPECT_QUANTITY_EQ(0.0 * kg * mm / s, shockwavePush(p, late));
}

TEST(ShockwaveKinematicsTest, LinearBetweenMuzzleAndRange) {
    ProjectileState const p = part();
    TickPoint const half = after(p, lifetimeNs() / 2);
    EXPECT_QUANTITY_NEAR(row().range / 2.0, shockwaveDistance(p, half), 1.0 * mm);
    EXPECT_QUANTITY_NEAR((row().start_radius + row().end_radius) / 2.0, projectileRadius(p, half),
                         0.1 * mm);
    EXPECT_QUANTITY_NEAR(perPart() / 2.0, shockwavePush(p, half), perPart() * 1e-4);
    EXPECT_NEAR(shockwaveFade(p, half), 0.5, 1e-4);
}

TEST(ShockwaveKinematicsTest, DistanceAndRadiusGrowAndPushShrinksMonotonically) {
    ProjectileState const p = part();
    std::int64_t const step = lifetimeNs() / 40;
    for (std::int64_t age = 0; age < lifetimeNs() + 4 * step; age += step) {
        TickPoint const a = after(p, age);
        TickPoint const b = after(p, age + step);
        EXPECT_LE(shockwaveDistance(p, a), shockwaveDistance(p, b)) << age;
        EXPECT_LE(projectileRadius(p, a), projectileRadius(p, b)) << age;
        EXPECT_GE(shockwavePush(p, a), shockwavePush(p, b)) << age;
        EXPECT_GE(shockwaveFade(p, a), shockwaveFade(p, b)) << age;
    }
}

TEST(ShockwaveKinematicsTest, BounceOrVelocityDoesNotChangeTheGrowth) {
    ProjectileState const p = part();
    ProjectileState bounced = p;
    bounced.live.velocity = Vec3<ExactSpeed>{-10'000 * mm / s, 50'000 * mm / s, 3'000 * mm / s};
    bounced.live.shockwave_hits.bounces = 3;
    bounced.live.position = Vec3Point<ExactLength>{5000 * mm, -200 * mm, 40 * mm};
    TickPoint const t = after(p, lifetimeNs() / 3);
    EXPECT_QUANTITY_EQ(shockwaveDistance(p, t), shockwaveDistance(bounced, t));
    EXPECT_QUANTITY_EQ(projectileRadius(p, t), projectileRadius(bounced, t));
    EXPECT_QUANTITY_EQ(shockwavePush(p, t), shockwavePush(bounced, t));
}

TEST(ShockwaveKinematicsTest, EveryOtherBodyHasItsRowRadiusAndNoPush) {
    for (std::size_t i = 1; i < static_cast<std::size_t>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (hasExtension<weapon::Shockwave>(w)) continue;
        ProjectileState p;
        p.spawn.weapon = w;
        p.spawn.spawn_timestamp = tickFromNanos(0);
        for (std::int64_t age : {std::int64_t{0}, std::int64_t{200'000'000}}) {
            TickPoint const t = tickFromNanos(age);
            EXPECT_QUANTITY_EQ(weapon::describe(weapon::projectile(w)).radius,
                               projectileRadius(p, t))
                << weapon::name(w);
            EXPECT_QUANTITY_EQ(0.0 * kg * mm / s, shockwavePush(p, t)) << weapon::name(w);
            EXPECT_QUANTITY_EQ(0.0 * mm, shockwaveDistance(p, t)) << weapon::name(w);
        }
    }
}

// Geometric: the seven parts fly along aim + mix (normalised) at the same speed, so a ring part
// lags the centre. At sample distances, every point of a grid over the hexagon of the six ring
// centres is inside some part's sphere.
TEST(ShockwaveFormationTest, TheClusterHasNoGapAtSampleDistances) {
    ProjectileState const p = part();
    double const speed = weapon::describe(k_w).launch_speed.numerical_value_in(mm / s);
    for (double d_m : {0.5, 5.0, 12.5, 25.0}) {
        double const d = d_m * 1000.0;
        auto const age = static_cast<std::int64_t>(std::llround(d / speed * 1e9));
        double const r =
            projectileRadius(p, after(p, std::min(age, lifetimeNs()))).numerical_value_in(mm);
        // Centres as (x along aim, y right, z up).
        std::array<std::array<double, 3>, 7> c{};
        for (std::size_t k = 0; k < 7; ++k) {
            ShotgunPelletMix const m = weapon::k_shockwave_pattern[k];
            double const n = std::sqrt(1.0 + m.right_mix * m.right_mix + m.up_mix * m.up_mix);
            c[k] = {d / n, d * m.right_mix / n, d * m.up_mix / n};
        }
        // Grid over the hexagon: points p = c0 + a*(c_i - c0) + b*(c_{i+1} - c0) for each of the
        // six triangles fanning from the centre.
        int const steps = 24;
        for (std::size_t i = 1; i <= 6; ++i) {
            std::size_t const j = i == 6 ? 1 : i + 1;
            for (int ia = 0; ia <= steps; ++ia) {
                for (int ib = 0; ia + ib <= steps; ++ib) {
                    double const a = static_cast<double>(ia) / steps;
                    double const b = static_cast<double>(ib) / steps;
                    std::array<double, 3> q{};
                    for (int x = 0; x < 3; ++x) {
                        q[x] = c[0][x] + a * (c[i][x] - c[0][x]) + b * (c[j][x] - c[0][x]);
                    }
                    bool covered = false;
                    for (auto const& ck : c) {
                        double const dist = std::hypot(q[0] - ck[0], q[1] - ck[1], q[2] - ck[2]);
                        if (dist <= r) covered = true;
                    }
                    EXPECT_TRUE(covered)
                        << "d " << d_m << " m, triangle " << i << " a " << a << " b " << b;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
