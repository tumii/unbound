/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The revolver's heavy bullet flies and hits as the pistol's light bullet: through stepWorld, a
// revolver round and a pistol round spawned alike follow the same path and end on the same tick,
// and against an agent the revolver's hit differs only by its row's hit yield.

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_owner = 7;  // no agent of the world: nobody's own round
constexpr std::uint64_t k_target = 1;

ProjectileState round(WeaponType w, Vec3Point<ExactLength> at, Vec3<ExactSpeed> v) {
    ProjectileState p;
    p.spawn.id = 99;
    p.spawn.owner = k_owner;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.position = at;
    p.live.prev_position = at;
    p.live.velocity = v;
    return p;
}

// One world stepping a single round (and optionally one standing target) over a wide flat floor.
class Flight {
   public:
    Flight(ProjectileState const& p, bool with_target) : m_map(wideFlatFloor()) {
        m_world.projectiles.push_back(p);
        if (with_target) m_world.agents.push_back(makeAgent(10'000.0, 0.0, k_target));
    }

    // Steps one tick; returns the damage events of the tick.
    std::vector<DamageEvent> step() {
        ++m_t;
        WorldInput input;
        for (std::size_t i = 0; i < m_world.agents.size(); ++i) {
            PlayerInputState in;
            in.controls.tick = tickFromNanos(static_cast<std::int64_t>(m_t) * k_test_tick_ns);
            input.agent_inputs.push_back(in);
        }
        WorldStepEvents events;
        m_world = stepWorld(m_world, input, m_map, nullptr, &events);
        return events.damage;
    }

    [[nodiscard]] std::optional<Vec3Point<ExactLength>> position() const {
        if (m_world.projectiles.empty()) return std::nullopt;
        return m_world.projectiles.front().live.position;
    }

   private:
    GameMap m_map;
    WorldState m_world;
    int m_t = 0;
};

TEST(HeavyBulletFlightTest, FollowsThePistolRoundTickForTickAndEndsOnTheSameTick) {
    Vec3Point<ExactLength> const at{0 * mm, 0 * mm, 20'000 * mm};
    Vec3<ExactSpeed> const v{20'000 * mm / s, 0 * mm / s, 0 * mm / s};
    Flight revolver(round(WeaponType::k_revolver, at, v), false);
    Flight pistol(round(WeaponType::k_pistol, at, v), false);

    // Past the 1.5 s lifetime, read from the row.
    int const run = static_cast<int>(toNanos(weapon::describe(WeaponType::k_pistol).lifetime) /
                                     k_test_tick_ns) +
                    10;
    int ended = -1;
    for (int t = 0; t < run; ++t) {
        revolver.step();
        pistol.step();
        auto const a = revolver.position();
        auto const b = pistol.position();
        ASSERT_EQ(a.has_value(), b.has_value()) << "tick " << t;
        if (!a) {
            ended = t;
            break;
        }
        EXPECT_EQ(a->x, b->x) << "tick " << t;
        EXPECT_EQ(a->y, b->y) << "tick " << t;
        EXPECT_EQ(a->z, b->z) << "tick " << t;
    }
    EXPECT_GE(ended, 0) << "both rounds end within the run";
}

TEST(HeavyBulletFlightTest, AgainstAnAgentEndsOnThePistolsTickAndHitsHarderByTheYield) {
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);
    Vec3Point<ExactLength> const at{0 * mm, 0 * mm, mid * mm};
    Vec3<ExactSpeed> const v{100'000 * mm / s, 0 * mm / s, 0 * mm / s};
    Flight revolver(round(WeaponType::k_revolver, at, v), true);
    Flight pistol(round(WeaponType::k_pistol, at, v), true);

    std::int32_t revolver_hit = 0;
    std::int32_t pistol_hit = 0;
    int ended = -1;
    for (int t = 0; t < 200; ++t) {
        for (DamageEvent const& e : revolver.step()) {
            if (e.target_agent == k_target) revolver_hit += e.amount;
        }
        for (DamageEvent const& e : pistol.step()) {
            if (e.target_agent == k_target) pistol_hit += e.amount;
        }
        ASSERT_EQ(revolver.position().has_value(), pistol.position().has_value()) << "tick " << t;
        if (!revolver.position()) {
            ended = t;
            break;
        }
    }
    ASSERT_GE(ended, 0) << "both rounds end on the target";
    EXPECT_GT(pistol_hit, 0);
    EXPECT_GT(revolver_hit, pistol_hit);
}

TEST(HeavyBulletFlightTest, DirectHitDemandDiffersFromThePistolsByTheYieldDifference) {
    KilogramF64 const target = suit::describe(suit::SuitType::k_light).mass;
    Speed const closing = weapon::describe(WeaponType::k_revolver).launch_speed;
    double const yield_gap = weapon::describe(WeaponType::k_revolver).firing.hit_yield -
                             weapon::describe(WeaponType::k_pistol).firing.hit_yield;
    EXPECT_GT(yield_gap, 0.0);
    EXPECT_DOUBLE_EQ(directHitDemand(WeaponType::k_revolver, target, closing) -
                         directHitDemand(WeaponType::k_pistol, target, closing),
                     yield_gap);
}

}  // namespace
}  // namespace unbound
