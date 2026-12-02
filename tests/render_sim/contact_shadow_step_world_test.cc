/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/contact_shadow.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// An agent stepped through stepWorld jets up beyond the shadow range and
// lands; the contact shadow is on the ground, fades and widens with height, vanishes beyond the
// range and returns under the feet at landing. Lives outside //src so no render target depends on
// the simulation kernel.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

struct Sample {
    double feet_z_mm;
    std::optional<render::ContactShadow> shadow;
};

TEST(ContactShadowStepWorldTest, ShadowFollowsAnAgentJettingAboveTheRangeAndLanding) {
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.constraint = freeHeading();
    PlayerState agent;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.grounded = true;
    world.agents.push_back(agent);

    std::vector<Sample> samples;
    bool rose_beyond_range = false;
    bool landed_after = false;
    for (int tick = 0; tick < 3000 && !landed_after; ++tick) {
        double const z_now = world.agents.front().live.body.position.z.numerical_value_in(mm);
        if (z_now > render::k_contact_shadow_range_mm + 500.0) rose_beyond_range = true;
        PlayerInputState in;
        in.controls.jet_held = !rose_beyond_range;
        in.controls.thrust_z = rose_beyond_range ? 0 : 1;
        WorldInput input;
        input.agent_inputs.push_back(in);
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), 1u);
        PlayerState const& state = world.agents.front();
        double const z = state.live.body.position.z.numerical_value_in(mm);
        samples.push_back({z, render::contactShadow(state, map)});
        if (rose_beyond_range && state.live.body.grounded) landed_after = true;
    }
    ASSERT_TRUE(rose_beyond_range) << "the agent never jetted above the shadow range, max z "
                                   << std::max_element(samples.begin(), samples.end(),
                                                       [](Sample const& a, Sample const& b) {
                                                           return a.feet_z_mm < b.feet_z_mm;
                                                       })
                                          ->feet_z_mm
                                   << " after " << samples.size();
    ASSERT_TRUE(landed_after) << "the agent never landed";

    bool saw_none = false;
    for (Sample const& s : samples) {
        bool const in_range = s.feet_z_mm < render::k_contact_shadow_range_mm - 50.0;
        bool const out_of_range = s.feet_z_mm > render::k_contact_shadow_range_mm + 50.0;
        if (in_range) {
            ASSERT_TRUE(s.shadow.has_value()) << s.feet_z_mm;
            EXPECT_NEAR(s.shadow->center_mm.z, render::k_contact_shadow_lift_mm, 1.0);
        }
        if (out_of_range) {
            EXPECT_FALSE(s.shadow.has_value()) << s.feet_z_mm;
            saw_none = true;
        }
    }
    EXPECT_TRUE(saw_none);

    // Fades and widens monotonically with height.
    std::vector<Sample> lit;
    for (Sample const& s : samples) {
        if (s.shadow) lit.push_back(s);
    }
    std::sort(lit.begin(), lit.end(),
              [](Sample const& a, Sample const& b) { return a.feet_z_mm < b.feet_z_mm; });
    for (std::size_t i = 1; i < lit.size(); ++i) {
        EXPECT_GE(lit[i].shadow->radius_mm, lit[i - 1].shadow->radius_mm) << lit[i].feet_z_mm;
        EXPECT_LE(lit[i].shadow->alpha, lit[i - 1].shadow->alpha) << lit[i].feet_z_mm;
    }

    // Back under the feet at landing, darkest and smallest.
    PlayerState const& landed = world.agents.front();
    ASSERT_TRUE(samples.back().shadow.has_value());
    render::ContactShadow const& s = *samples.back().shadow;
    EXPECT_DOUBLE_EQ(s.center_mm.x, landed.live.body.position.x.numerical_value_in(mm));
    EXPECT_DOUBLE_EQ(s.center_mm.y, landed.live.body.position.y.numerical_value_in(mm));
    EXPECT_FLOAT_EQ(s.alpha, render::k_contact_shadow_alpha);
    EXPECT_NEAR(s.radius_mm, suit::describe(landed.spawn.suit_type).radius.numerical_value_in(mm),
                1e-6);
}

}  // namespace
}  // namespace unbound
