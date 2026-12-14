/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld as the server and client run it: a light agent stands still
// on a flat floor and a disc bursts on the floor 1 m beside it. Under the feet rule the push is
// near-horizontal; under the Tribes 2 rule (push toward the capsule centre) the agent rises.
// Relations only: no speed or angle literal is pinned. The rule is restored to k_feet.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/blast_push_rule.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_firer = 1;
constexpr std::uint64_t k_target = 2;
constexpr WeaponType k_round = WeaponType::k_disc_launcher_s;

class BlastPushT2SmokeTest : public ::testing::Test {
   protected:
    void TearDown() override { setBlastPushRule(BlastPushRule::k_feet); }
};

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

PlayerState bot(std::uint64_t id, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.shield = k_shield_max_hitpoints;
    p.live.body.position = pointAt(x_mm, 0.0, 0.0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    return p;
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

ProjectileState discDown(double x_mm, double z_mm, TickPoint now, std::uint64_t id) {
    auto const speed = static_cast<std::int64_t>(std::llround(
                           weapon::describe(k_round).launch_speed.numerical_value_in(mm / s))) *
                       mm / s;
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_firer;
    p.spawn.weapon = k_round;
    p.spawn.spawn_timestamp = now - 20 * k_physics_tick_ns * ns;
    p.live.position = pointAt(x_mm, 0.0, z_mm);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -speed};
    return p;
}

struct Push {
    bool exploded = false;
    double vx = 0.0;
    double vy = 0.0;
    double vz = 0.0;
};

// A light target settled at x = 0, the firer far off; a disc driven into the floor 1 m beside the
// target. Returns the target's velocity after the tick in which the disc bursts.
Push burstBeside(BlastPushRule rule) {
    setBlastPushRule(rule);
    GameMap const map = flatFloor();
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {bot(k_firer, suit::SuitType::k_medium, -20000.0),
                bot(k_target, suit::SuitType::k_light, 0.0)};
    for (int t = 0; t < 50; ++t) w = stepOnce(w, map, nullptr);
    w.projectiles.push_back(discDown(1000.0, 300.0, w.tick, 31));
    Push r;
    for (int t = 0; t < 5 && !r.exploded; ++t) {
        WorldStepEvents events;
        w = stepOnce(w, map, &events);
        r.exploded = !events.explosions.empty();
    }
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id != k_target) continue;
        r.vx = static_cast<double>(a.live.body.velocity.x.numerical_value_in(mm / s));
        r.vy = static_cast<double>(a.live.body.velocity.y.numerical_value_in(mm / s));
        r.vz = static_cast<double>(a.live.body.velocity.z.numerical_value_in(mm / s));
    }
    return r;
}

TEST_F(BlastPushT2SmokeTest, FloorBurstBesideALightPushesFlatUnderFeetAndLiftsUnderTribes2) {
    Push const feet = burstBeside(BlastPushRule::k_feet);
    ASSERT_TRUE(feet.exploded);
    double const feet_h = std::hypot(feet.vx, feet.vy);
    EXPECT_LT(feet.vx, 0.0) << "pushed away from the burst";
    EXPECT_LT(std::abs(feet.vz), feet_h) << "near-horizontal under k_feet";

    Push const t2 = burstBeside(BlastPushRule::k_tribes2);
    ASSERT_TRUE(t2.exploded);
    EXPECT_LT(t2.vx, 0.0) << "pushed away from the burst";
    EXPECT_GT(t2.vz, 0.0) << "rises under k_tribes2";
}

}  // namespace
}  // namespace unbound
