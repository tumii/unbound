/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/round_sightings.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/replay/round_backfill.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::replay {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_span_ns = k_backfill_max_span_ticks * k_physics_tick_ns;
constexpr std::int64_t k_spawn_ns = 100 * k_physics_tick_ns;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

ProjectileState round(std::uint64_t id, std::int64_t spawn_ns, Vec3Point<ExactLength> pos) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.spawn_timestamp = tickFromNanos(spawn_ns);
    p.live.position = pos;
    p.live.prev_position = pos;
    return p;
}

WorldState worldAtNs(std::int64_t tick_ns, std::vector<ProjectileState> projectiles) {
    WorldState w;
    w.tick = tickFromNanos(tick_ns);
    w.projectiles = std::move(projectiles);
    return w;
}

void expectSighting(std::optional<RoundSighting> const& s, std::int64_t tick_ns,
                    Vec3Point<ExactLength> pos) {
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->tick, tickFromNanos(tick_ns));
    EXPECT_QUANTITY_EQ(pos.x, s->position.x);
    EXPECT_QUANTITY_EQ(pos.y, s->position.y);
    EXPECT_QUANTITY_EQ(pos.z, s->position.z);
}

TEST(RoundSightingsTest, ARoundHeldInItsSpawnTickHasNoSightingAndNeverGetsOne) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns, {round(7, k_spawn_ns, at(1, 2, 3))}));
    EXPECT_FALSE(s.find(7).has_value());
    s.observe(worldAtNs(k_spawn_ns + (3 * k_physics_tick_ns), {round(7, k_spawn_ns, at(9, 9, 9))}));
    EXPECT_FALSE(s.find(7).has_value());
}

TEST(RoundSightingsTest, ALateFirstHoldIsTheSightingAndLaterHoldsDoNotChangeIt) {
    RoundSightings s;
    std::int64_t const first = k_spawn_ns + (4 * k_physics_tick_ns);
    s.observe(worldAtNs(first, {round(7, k_spawn_ns, at(100, -200, 300))}));
    expectSighting(s.find(7), first, at(100, -200, 300));
    s.observe(worldAtNs(first + k_physics_tick_ns, {round(7, k_spawn_ns, at(500, 0, 0))}));
    expectSighting(s.find(7), first, at(100, -200, 300));
}

TEST(RoundSightingsTest, OneNanosecondLateIsASighting) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns + 1, {round(7, k_spawn_ns, at(1, 0, 0))}));
    expectSighting(s.find(7), k_spawn_ns + 1, at(1, 0, 0));
}

TEST(RoundSightingsTest, ExactlyOneSpanLateIsASighting) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns + k_span_ns, {round(7, k_spawn_ns, at(1, 2, 3))}));
    expectSighting(s.find(7), k_spawn_ns + k_span_ns, at(1, 2, 3));
}

TEST(RoundSightingsTest, BeyondTheSpanIsNeitherASightingNorAnObservation) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns + k_span_ns + 1, {round(7, k_spawn_ns, at(1, 2, 3))}));
    EXPECT_FALSE(s.find(7).has_value());
    // Not observed: a later-fed world within the span is still its first observation.
    s.observe(worldAtNs(k_spawn_ns + k_physics_tick_ns, {round(7, k_spawn_ns, at(4, 5, 6))}));
    expectSighting(s.find(7), k_spawn_ns + k_physics_tick_ns, at(4, 5, 6));
}

TEST(RoundSightingsTest, AWorldBeforeTheSpawnObservesWithoutASighting) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns - k_physics_tick_ns, {round(7, k_spawn_ns, at(1, 2, 3))}));
    EXPECT_FALSE(s.find(7).has_value());
    // Observed already: a later late hold adds none.
    s.observe(worldAtNs(k_spawn_ns + k_physics_tick_ns, {round(7, k_spawn_ns, at(4, 5, 6))}));
    EXPECT_FALSE(s.find(7).has_value());
}

TEST(RoundSightingsTest, EachProjectileOfOneWorldGoesByItsOwnLateness) {
    RoundSightings s;
    std::int64_t const tick = k_spawn_ns + (2 * k_physics_tick_ns);
    s.observe(worldAtNs(tick, {round(1, tick, at(1, 0, 0)), round(2, k_spawn_ns, at(2, 0, 0)),
                               round(3, tick - k_span_ns - 1, at(3, 0, 0)),
                               round(4, tick - k_span_ns, at(4, 0, 0))}));
    EXPECT_FALSE(s.find(1).has_value());
    expectSighting(s.find(2), tick, at(2, 0, 0));
    EXPECT_FALSE(s.find(3).has_value());
    expectSighting(s.find(4), tick, at(4, 0, 0));
}

TEST(RoundSightingsTest, ClearForgetsEverySightingAndTheSameIdCanBeSightedAgain) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns + k_physics_tick_ns,
                        {round(7, k_spawn_ns, at(1, 0, 0)), round(8, k_spawn_ns, at(2, 0, 0))}));
    ASSERT_TRUE(s.find(7).has_value());
    ASSERT_TRUE(s.find(8).has_value());
    s.clear();
    EXPECT_FALSE(s.find(7).has_value());
    EXPECT_FALSE(s.find(8).has_value());
    s.observe(worldAtNs(k_spawn_ns + (2 * k_physics_tick_ns), {round(7, k_spawn_ns, at(9, 0, 0))}));
    expectSighting(s.find(7), k_spawn_ns + (2 * k_physics_tick_ns), at(9, 0, 0));
}

TEST(RoundSightingsTest, ClearForgetsAnObservationWithoutSighting) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns, {round(7, k_spawn_ns, at(1, 0, 0))}));
    s.clear();
    s.observe(worldAtNs(k_spawn_ns + k_physics_tick_ns, {round(7, k_spawn_ns, at(2, 0, 0))}));
    expectSighting(s.find(7), k_spawn_ns + k_physics_tick_ns, at(2, 0, 0));
}

TEST(RoundSightingsTest, AnIdNeverHeldHasNoSighting) {
    RoundSightings s;
    EXPECT_FALSE(s.find(7).has_value());
    s.observe(worldAtNs(k_spawn_ns + k_physics_tick_ns, {round(8, k_spawn_ns, at(1, 0, 0))}));
    EXPECT_FALSE(s.find(7).has_value());
}

TEST(RoundSightingsTest, WorldsMayArriveOutOfTickOrder) {
    RoundSightings s;
    s.observe(worldAtNs(k_spawn_ns + (5 * k_physics_tick_ns), {round(8, k_spawn_ns, at(8, 0, 0))}));
    s.observe(worldAtNs(k_spawn_ns + (2 * k_physics_tick_ns), {round(7, k_spawn_ns, at(7, 0, 0))}));
    expectSighting(s.find(7), k_spawn_ns + (2 * k_physics_tick_ns), at(7, 0, 0));
    expectSighting(s.find(8), k_spawn_ns + (5 * k_physics_tick_ns), at(8, 0, 0));
}

}  // namespace
}  // namespace unbound::replay
