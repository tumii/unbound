/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The energy regen end to end through stepWorld, the app's own entry: an agent of each suit stands
// idle on a flat floor with an empty pool and holds its suit's rate one second later.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

TEST(EnergyRegenSmokeTest, AnIdleSecondFromAnEmptyPoolGainsTheSuitRate) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& suit : suit::k_suits) {
        PlayerState p;
        p.spawn.agent_id = 1;
        p.spawn.suit_type = suit.type;
        p.live.vitals.energy = 0;
        p.live.vitals.armor = suit.armor;
        WorldState w;
        w.agents = {p};
        WorldInput input;
        input.agent_inputs = {PlayerInputState{}};
        for (std::int64_t t = 0; t < 1'000'000'000 / k_physics_tick_ns; ++t) {
            w = stepWorld(w, input, map);
            ASSERT_EQ(w.agents.size(), 1u) << suit.name;
        }
        EXPECT_EQ(w.agents[0].live.vitals.energy,
                  std::min(suit.energy, suit.energy_regen_per_second))
            << suit.name;
    }
}

}  // namespace
}  // namespace unbound
