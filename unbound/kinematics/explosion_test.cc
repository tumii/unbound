/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/explosion.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>

#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// The first catalogue weapon with a blast of positive radius.
std::optional<weapon::WeaponType> blastWeapon() {
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        weapon::Explosion const* const blast = extension<weapon::Explosion>(w);
        if (blast != nullptr && blast->radius > 0.0 * mm) return w;
    }
    return std::nullopt;
}

Explosion blastAtOrigin() {
    std::optional<weapon::WeaponType> const w = blastWeapon();
    EXPECT_TRUE(w.has_value());
    Explosion e;
    e.source_weapon = w.value_or(weapon::WeaponType::k_none);
    e.position =
        Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0), exactLengthFromMm(0)};
    return e;
}

TEST(ExplosionRadiusTest, IsTheSourceWeaponsBlastRadius) {
    Explosion const e = blastAtOrigin();
    EXPECT_QUANTITY_EQ(extension<weapon::Explosion>(e.source_weapon)->radius, explosionRadius(e));
}

TEST(ExplosionPayloadTest, IsTheSourceWeaponsPayload) {
    Explosion const e = blastAtOrigin();
    EXPECT_EQ(explosionPayload(e), weapon::payload(e.source_weapon));
}

TEST(ExplosionPayloadTest, NoneSourceGivesNonePayload) {
    Explosion e;
    e.source_weapon = weapon::WeaponType::k_none;
    EXPECT_EQ(explosionPayload(e), weapon::PayloadType::k_none);
}

/// \brief The distance out to which a blast of `radius_mm` deals its full falloff.
double fullFalloffDistance(double radius_mm) {
    return radius_mm * k_explosion_full_falloff_fraction;
}

/// \brief The distance `share` of the way from the full-falloff distance to `radius_mm`.
double taperDistance(double radius_mm, double share) {
    double const full = fullFalloffDistance(radius_mm);
    return full + (radius_mm - full) * share;
}

TEST(ExplosionFalloffTest, FullOutToTheFullFalloffDistance) {
    Explosion const e = blastAtOrigin();
    double const full = fullFalloffDistance(explosionRadius(e).numerical_value_in(mm));
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{0.0, 0.0, 0.0}), 1.0);
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{0.0, full * 0.5, 0.0}), 1.0);
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{0.0, 0.0, full}), 1.0);
}

TEST(ExplosionFalloffTest, LinearTaperBetweenFullFalloffDistanceAndRadius) {
    Explosion const e = blastAtOrigin();
    double const r = explosionRadius(e).numerical_value_in(mm);
    EXPECT_NEAR(explosionFalloff(e, Vec3d{taperDistance(r, 0.5), 0.0, 0.0}), 0.5, 1e-9);
    double const a = explosionFalloff(e, Vec3d{taperDistance(r, 0.2), 0.0, 0.0});
    double const b = explosionFalloff(e, Vec3d{taperDistance(r, 0.8), 0.0, 0.0});
    EXPECT_GT(a, b);
    EXPECT_GT(b, 0.0);
    EXPECT_LT(a, 1.0);
}

TEST(ExplosionFalloffTest, ZeroAtAndBeyondTheRadius) {
    Explosion const e = blastAtOrigin();
    double const r = explosionRadius(e).numerical_value_in(mm);
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{r, 0.0, 0.0}), 0.0);
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{0.0, -2.0 * r, 0.0}), 0.0);
}

TEST(ExplosionFalloffTest, MeasuredFromTheExplosionPosition) {
    Explosion e = blastAtOrigin();
    e.position = Vec3Point<ExactLength>{exactLengthFromMm(10'000), exactLengthFromMm(0),
                                        exactLengthFromMm(0)};
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{10'000.0, 0.0, 0.0}), 1.0);
    double const r = explosionRadius(e).numerical_value_in(mm);
    EXPECT_NEAR(explosionFalloff(e, Vec3d{10'000.0 + taperDistance(r, 0.5), 0.0, 0.0}), 0.5, 1e-9);
    EXPECT_DOUBLE_EQ(explosionFalloff(e, Vec3d{10'000.0, 2.0 * r, 0.0}), 0.0);
}

constexpr double k_radius_mm = 6000.0;

double falloffAt(double radius_mm, double distance_mm) {
    return explosionFalloffAt(radius_mm * mm, distance_mm * mm);
}

TEST(ExplosionFalloffAtTest, NonPositiveRadiusIsZeroEverywhere) {
    for (double const radius : {0.0, -1000.0}) {
        for (double const distance : {0.0, 1.0, 500.0, 10'000.0}) {
            EXPECT_DOUBLE_EQ(falloffAt(radius, distance), 0.0) << radius << " " << distance;
        }
    }
}

TEST(ExplosionFalloffAtTest, FullFromTheCentreToTheFullFalloffDistance) {
    double const full = k_explosion_full_falloff_fraction * k_radius_mm;
    EXPECT_DOUBLE_EQ(falloffAt(k_radius_mm, 0.0), 1.0);
    EXPECT_DOUBLE_EQ(falloffAt(k_radius_mm, full * 0.5), 1.0);
    EXPECT_DOUBLE_EQ(falloffAt(k_radius_mm, full), 1.0);
}

TEST(ExplosionFalloffAtTest, StrictlyDecreasingInsideTheTaper) {
    double const full = k_explosion_full_falloff_fraction * k_radius_mm;
    double previous = 1.0;
    for (int i = 1; i < 10; ++i) {
        double const distance = full + (k_radius_mm - full) * i / 10.0;
        double const f = falloffAt(k_radius_mm, distance);
        EXPECT_GT(f, 0.0) << distance;
        EXPECT_LT(f, previous) << distance;
        previous = f;
    }
}

TEST(ExplosionFalloffAtTest, TaperIsLinear) {
    double const full = k_explosion_full_falloff_fraction * k_radius_mm;
    double const span = k_radius_mm - full;
    for (double const t : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        EXPECT_NEAR(falloffAt(k_radius_mm, full + span * t), 1.0 - t, 1e-12) << t;
    }
}

TEST(ExplosionFalloffAtTest, ZeroAtAndBeyondTheRadius) {
    EXPECT_DOUBLE_EQ(falloffAt(k_radius_mm, k_radius_mm), 0.0);
    EXPECT_DOUBLE_EQ(falloffAt(k_radius_mm, k_radius_mm + 1.0), 0.0);
    EXPECT_DOUBLE_EQ(falloffAt(k_radius_mm, 3.0 * k_radius_mm), 0.0);
}

TEST(ExplosionFalloffAtTest, FalloffIsFalloffAtTheEuclideanDistanceOnEveryAxis) {
    Explosion const e = blastAtOrigin();
    double const r = explosionRadius(e).numerical_value_in(mm);
    for (double const fraction : {0.0, 0.3, 0.5, 0.6, 0.8, 0.99, 1.0, 1.5}) {
        double const d = r * fraction;
        double const expected = explosionFalloffAt(explosionRadius(e), d * mm);
        EXPECT_NEAR(explosionFalloff(e, Vec3d{d, 0.0, 0.0}), expected, 1e-12) << fraction;
        EXPECT_NEAR(explosionFalloff(e, Vec3d{0.0, d, 0.0}), expected, 1e-12) << fraction;
        EXPECT_NEAR(explosionFalloff(e, Vec3d{0.0, 0.0, -d}), expected, 1e-12) << fraction;
    }
}

TEST(ExplosionFalloffAtTest, FalloffCombinesTheAxesIntoTheEuclideanDistance) {
    Explosion const e = blastAtOrigin();
    double const r = explosionRadius(e).numerical_value_in(mm);
    double const d = r * (1.0 + k_explosion_full_falloff_fraction) / 2.0;
    double const expected = explosionFalloffAt(explosionRadius(e), d * mm);
    EXPECT_NEAR(explosionFalloff(e, Vec3d{d * 0.6, d * 0.8, 0.0}), expected, 1e-9);
    EXPECT_NEAR(explosionFalloff(e, Vec3d{0.0, d * 0.6, -d * 0.8}), expected, 1e-9);
}

}  // namespace
}  // namespace unbound
