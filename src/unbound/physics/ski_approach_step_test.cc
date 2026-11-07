#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The ski approach field through stepWorld (physics_world.hpp step() item 9b): a light body
// starting 3 m over a wide flat floor, ski held every tick, compared with the same flight without
// ski. Relations only: no hitpoint amount is pinned.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 7;
constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr double k_start_x_mm = -30000.0;
constexpr double k_arrival_mm = 600.0;
constexpr int k_ticks = 40;

// A flat floor at z = 0, 80 m x 80 m, so a 60 m/s run stays far from the map edge.
GameMap wideFlatFloor() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

WorldState launch(double z_mm, double speed_ms, double below_deg) {
    double const a = below_deg * std::numbers::pi / 180.0;
    auto mms = [](double v) {
        return static_cast<std::int64_t>(std::llround(v * 1000.0)) * mm / s;
    };
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = k_suit;
    p.live.vitals.armor = suit::describe(k_suit).armor;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(k_start_x_mm)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity =
        Vec3<ExactSpeed>{mms(speed_ms * std::cos(a)), mms(0.0), mms(-speed_ms * std::sin(a))};
    WorldState w;
    w.agents = {p};
    w.rules.constraint = freeHeading();
    return w;
}

PlayerState const* findAgent(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_id) return &a;
    }
    return nullptr;
}

Speed speedOf(PlayerState const& p) {
    return magnitude(Vec3<Speed>{Speed{p.live.body.velocity.x}, Speed{p.live.body.velocity.y},
                                 Speed{p.live.body.velocity.z}});
}

struct Flight {
    Speed arrival_closing{0.0 * m / s};  // -vz on the first tick ending within k_arrival_mm
    bool arrived = false;
    double armor_lost = 0.0;  // fraction of the suit's armor
    Speed final_speed{0.0 * m / s};
};

Flight fly(double z_mm, double speed_ms, double below_deg, bool ski) {
    GameMap const map = wideFlatFloor();
    WorldState world = launch(z_mm, speed_ms, below_deg);
    Flight f;
    for (int t = 0; t < k_ticks; ++t) {
        WorldInput input;
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_physics_tick_ns);
        in.controls.ski_held = ski;
        input.agent_inputs.push_back(in);
        world = stepWorld(world, input, map, nullptr, nullptr);
        PlayerState const* a = findAgent(world);
        if (a == nullptr) break;
        if (!f.arrived && Length{a->live.body.position.z} <= k_arrival_mm * mm) {
            f.arrived = true;
            f.arrival_closing = -Speed{a->live.body.velocity.z};
        }
    }
    PlayerState const* a = findAgent(world);
    std::int32_t const armor = a != nullptr ? a->live.vitals.armor : 0;
    std::int32_t const full = suit::describe(k_suit).armor;
    f.armor_lost = static_cast<double>(full - armor) / full;
    f.final_speed = a != nullptr ? speedOf(*a) : 0.0 * m / s;
    return f;
}

TEST(SkiApproachStepTest, AShallowFastSkiLandingArrivesAtTheSafeClosingAndKeepsItsSpeed) {
    Flight const f = fly(3000.0, 60.0, 30.0, true);
    ASSERT_TRUE(f.arrived);
    EXPECT_QUANTITY_NEAR(f.arrival_closing, Speed{k_contact_safe_speed}, 0.1 * m / s);
    EXPECT_LE(f.armor_lost * suit::describe(k_suit).armor, 1.0);
    EXPECT_GT(f.final_speed, 0.9 * 60.0 * m / s);
}

TEST(SkiApproachStepTest, TheSameShallowLandingWithoutSkiLosesArmor) {
    Flight const f = fly(3000.0, 60.0, 30.0, false);
    EXPECT_GT(f.armor_lost, 0.0);
    EXPECT_GT(f.armor_lost, fly(3000.0, 60.0, 30.0, true).armor_lost);
}

TEST(SkiApproachStepTest, AStraightDownSkiLandingLosesAboutAsMuchAsWithoutSki) {
    Flight const ski = fly(3000.0, 60.0, 90.0, true);
    Flight const plain = fly(3000.0, 60.0, 90.0, false);
    ASSERT_GT(plain.armor_lost, 0.0);
    EXPECT_NEAR(ski.armor_lost, plain.armor_lost, 0.02);
}

TEST(SkiApproachStepTest, TheArrivalClosingSpeedDoesNotDependOnTheTickPhase) {
    // A quarter of one tick's vertical travel at the start.
    double const quarter_mm = 0.25 * 60.0 * std::sin(std::numbers::pi / 6.0) * 1000.0 *
                              k_physics_tick.numerical_value_in(s);
    std::vector<Speed> arrivals;
    for (int k = 0; k < 4; ++k) {
        Flight const f = fly(3000.0 + k * quarter_mm, 60.0, 30.0, true);
        ASSERT_TRUE(f.arrived) << k;
        arrivals.push_back(f.arrival_closing);
    }
    for (Speed const a : arrivals) {
        for (Speed const b : arrivals) EXPECT_QUANTITY_NEAR(a, b, 1.0 * m / s);
    }
}

// A steep approach whose closing stays above the safe speed: the arrival closing still varies
// smoothly with the tick phase (continuous band time, no per-tick step).
TEST(SkiApproachStepTest, AnUncappedSteepApproachIsAlsoTickPhaseIndependent) {
    double const quarter_mm = 0.25 * 60.0 * std::sin(std::numbers::pi / 3.0) * 1000.0 *
                              k_physics_tick.numerical_value_in(s);
    std::vector<Speed> arrivals;
    for (int k = 0; k < 4; ++k) {
        Flight const f = fly(3000.0 + k * quarter_mm, 60.0, 60.0, true);
        ASSERT_TRUE(f.arrived) << k;
        EXPECT_GT(f.arrival_closing, Speed{k_contact_safe_speed}) << k;
        arrivals.push_back(f.arrival_closing);
    }
    for (Speed const a : arrivals) {
        for (Speed const b : arrivals) EXPECT_QUANTITY_NEAR(a, b, 1.0 * m / s);
    }
}

}  // namespace
}  // namespace unbound
