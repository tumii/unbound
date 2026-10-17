// Smoke scenario, through stepWorld as the server and client run it: one
// light and one heavy bot at rest on a flat floor, and a firer standing well clear.
//   1. One chaingun round reaches each bot: equal hitpoints, velocity changes in the inverse mass
//      ratio.
//   2. A disc detonates at each bot's feet: equal hitpoints, pushes in the inverse mass ratio.
//   3. Each bot lands straight at the same speed, between 0.6 and 0.9 of k_landing_lethal_speed
//: equal armor fraction, some armor lost but not all.
// Relations only: no hitpoint, speed or impulse literal is pinned.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_firer = 1;
constexpr std::uint64_t k_light = 2;
constexpr std::uint64_t k_heavy = 3;
constexpr double k_light_y_mm = -6000.0;
constexpr double k_heavy_y_mm = 6000.0;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

PlayerState bot(std::uint64_t id, suit::SuitType suit, double y_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.shield = k_shield_max_hitpoints;
    p.live.body.position = pointAt(0.0, y_mm, 0.0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    return p;
}

WorldState restingWorld() {
    WorldState w;
    w.agents = {bot(k_firer, suit::SuitType::k_medium, 0.0),
                bot(k_light, suit::SuitType::k_light, k_light_y_mm),
                bot(k_heavy, suit::SuitType::k_heavy, k_heavy_y_mm)};
    w.rules.constraint = freeHeading();  // free 3D movement, so the bots keep their own y
    w.agents[0].live.body.position = pointAt(-7000.0, 0.0, 0.0);
    w.agents[0].live.body.prev_position = w.agents[0].live.body.position;
    return w;
}

PlayerState const& agent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "agent " << id << " missing";
    return w.agents.front();
}

WorldState stepOnce(WorldState const& w, GameMap const& map, WorldStepEvents* events) {
    WorldInput input;
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        input.agent_inputs.push_back(AgentInput(in));
    }
    return stepWorld(w, input, map, nullptr, events);
}

// Settles the bots on the floor so the scenario starts from rest.
WorldState settled(GameMap const& map) {
    WorldState w = restingWorld();
    for (int t = 0; t < 50; ++t) w = stepOnce(w, map, nullptr);
    return w;
}

std::int32_t hitpoints(PlayerState const& p) { return p.live.vitals.shield + p.live.vitals.armor; }

double speedMs(Vec3<ExactSpeed> const& v) {
    double const x = static_cast<double>(v.x.numerical_value_in(mm / s));
    double const y = static_cast<double>(v.y.numerical_value_in(mm / s));
    double const z = static_cast<double>(v.z.numerical_value_in(mm / s));
    return std::sqrt(x * x + y * y + z * z) / 1000.0;
}

double massRatioLightOverHeavy() {
    return (suit::describe(suit::SuitType::k_light).mass /
            suit::describe(suit::SuitType::k_heavy).mass)
        .numerical_value_in(mp_units::one);
}

ProjectileState roundAimedAt(PlayerState const& target, WeaponType w, std::uint64_t id,
                             TickPoint now, double from_x_mm, double z_mm, Vec3<ExactSpeed> v) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_firer;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = now - 20 * k_physics_tick_ns * ns;
    p.live.position = pointAt(from_x_mm, toMillimetersF64(target.live.body.position.y), z_mm);
    p.live.prev_position = p.live.position;
    p.live.velocity = v;
    return p;
}

TEST(ForceDamageSmokeTest, ChaingunRoundRemovesEqualHitpointsAndPushesInInverseMassRatio) {
    GameMap const map = flatFloor();
    WorldState w = settled(map);
    PlayerState const light0 = agent(w, k_light);
    PlayerState const heavy0 = agent(w, k_heavy);
    auto const speed =
        static_cast<std::int64_t>(std::llround(
            weapon::describe(WeaponType::k_chaingun_s).launch_speed.numerical_value_in(mm / s))) *
        mm / s;
    Vec3<ExactSpeed> const v{speed, 0 * mm / s, 0 * mm / s};
    // Each round starts just short of its bot's chest, flying +x into it.
    w.projectiles = {roundAimedAt(light0, WeaponType::k_chaingun_s, 11, w.tick, -800.0, 1000.0, v),
                     roundAimedAt(heavy0, WeaponType::k_chaingun_s, 12, w.tick, -900.0, 1000.0, v)};
    WorldStepEvents events;
    WorldState const after = stepOnce(w, map, &events);
    ASSERT_EQ(events.damage.size(), 2U) << "both rounds must land this tick";

    PlayerState const& light1 = agent(after, k_light);
    PlayerState const& heavy1 = agent(after, k_heavy);
    std::int32_t const light_loss = hitpoints(light0) - hitpoints(light1);
    ASSERT_GT(light_loss, 0);
    EXPECT_EQ(light_loss, hitpoints(heavy0) - hitpoints(heavy1));

    double const light_dvx = static_cast<double>(
        (light1.live.body.velocity.x - light0.live.body.velocity.x).numerical_value_in(mm / s));
    double const heavy_dvx = static_cast<double>(
        (heavy1.live.body.velocity.x - heavy0.live.body.velocity.x).numerical_value_in(mm / s));
    ASSERT_GT(light_dvx, 0.0) << "the round pushes along its flight";
    EXPECT_NEAR(heavy_dvx, light_dvx * massRatioLightOverHeavy(), 0.05 * light_dvx + 2.0);
}

TEST(ForceDamageSmokeTest, DiscAtTheFeetRemovesEqualHitpointsAndPushesInInverseMassRatio) {
    GameMap const map = flatFloor();
    WorldState w = settled(map);
    PlayerState const light0 = agent(w, k_light);
    PlayerState const heavy0 = agent(w, k_heavy);
    auto const speed =
        static_cast<std::int64_t>(std::llround(weapon::describe(WeaponType::k_disc_launcher_s)
                                                   .launch_speed.numerical_value_in(mm / s))) *
        mm / s;
    Vec3<ExactSpeed> const down{0 * mm / s, 0 * mm / s, -speed};
    // A disc driven straight into the floor beside each bot's feet.
    double const beside_mm =
        toMillimetersF64(suit::describe(suit::SuitType::k_heavy).radius) + 600.0;
    w.projectiles = {
        roundAimedAt(light0, WeaponType::k_disc_launcher_s, 21, w.tick, beside_mm, 300.0, down),
        roundAimedAt(heavy0, WeaponType::k_disc_launcher_s, 22, w.tick, beside_mm, 300.0, down)};

    WorldState after = w;
    bool exploded = false;
    for (int t = 0; t < 5 && !exploded; ++t) {
        WorldStepEvents events;
        after = stepOnce(after, map, &events);
        exploded = !events.explosions.empty();
    }
    ASSERT_TRUE(exploded);

    PlayerState const& light1 = agent(after, k_light);
    PlayerState const& heavy1 = agent(after, k_heavy);
    std::int32_t const light_loss = hitpoints(light0) - hitpoints(light1);
    ASSERT_GT(light_loss, 0);
    EXPECT_EQ(light_loss, hitpoints(heavy0) - hitpoints(heavy1));
    EXPECT_LT(light1.live.vitals.shield, light0.live.vitals.shield) << "shield first";
    EXPECT_LT(heavy1.live.vitals.shield, heavy0.live.vitals.shield) << "shield first";

    double const light_dv = speedMs(light1.live.body.velocity - light0.live.body.velocity);
    double const heavy_dv = speedMs(heavy1.live.body.velocity - heavy0.live.body.velocity);
    ASSERT_GT(light_dv, 0.0);
    EXPECT_NEAR(heavy_dv, light_dv * massRatioLightOverHeavy(), 0.05 * light_dv);
}

TEST(ForceDamageSmokeTest, LandingStraightAtTheSameSpeedCostsEqualArmorFractions) {
    GameMap const map = flatFloor();
    WorldState w = settled(map);
    double const landing_ms = 0.75 * k_landing_lethal_speed.numerical_value_in(m / s);
    auto const vz = -static_cast<std::int64_t>(std::llround(landing_ms * 1000.0)) * mm / s;
    for (PlayerState& p : w.agents) {
        if (p.spawn.agent_id == k_firer) continue;
        p.live.body.position.z = exactLengthFromMm(200);
        p.live.body.prev_position = p.live.body.position;
        p.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, vz};
        p.live.body.grounded = false;
    }
    PlayerState const light0 = agent(w, k_light);
    PlayerState const heavy0 = agent(w, k_heavy);
    WorldState after = w;
    for (int t = 0; t < 10; ++t) after = stepOnce(after, map, nullptr);

    auto const fraction = [](PlayerState const& before, PlayerState const& now) {
        return static_cast<double>(before.live.vitals.armor - now.live.vitals.armor) /
               before.live.vitals.armor;
    };
    double const light_fraction = fraction(light0, agent(after, k_light));
    double const heavy_fraction = fraction(heavy0, agent(after, k_heavy));
    ASSERT_GT(light_fraction, 0.0);
    ASSERT_LT(light_fraction, 1.0) << "setup: the landing must hurt, not kill";
    // ±1 hp of flooring on each side.
    double const tolerance = 1.0 / light0.live.vitals.armor + 1.0 / heavy0.live.vitals.armor;
    EXPECT_NEAR(light_fraction, heavy_fraction, tolerance);
}

}  // namespace
}  // namespace unbound
