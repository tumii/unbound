/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdint>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/world.hpp"

// step()'s held-levels write: look.held after a tick is heldOf the controls the step used.
namespace unbound {
namespace {

HeldControls allHeld(std::int8_t thrust) {
    return HeldControls{.move_left = true,
                        .move_right = true,
                        .move_forward = true,
                        .move_back = true,
                        .jet_held = true,
                        .thrust_z = thrust,
                        .ski_held = true,
                        .attach_held = true,
                        .fire_held = true,
                        .melee_held = true};
}

/// One agent (id 1) above the flat map, stepped one tick holding `held`.
HeldControls heldAfterOneTick(HeldControls const& held, bool spawn_held) {
    GameMap const map = makeFlatMap();
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 3000.0, 1));
    if (spawn_held) w.agents[0].live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    WorldInput in;
    PlayerInputState input;
    input.controls.tick = tickFromNanos(k_test_tick_ns);
    input.controls = withHeld(input.controls, held);
    in.agent_inputs.push_back(input);
    WorldState const next = stepWorld(w, in, map);
    EXPECT_EQ(next.agents.size(), 1u);
    if (next.agents.empty()) return {};
    return next.agents[0].live.look.held;
}

TEST(HeldLookTest, RecordsTheHeldLevelsOfTheAppliedControls) {
    HeldControls thrust_up;
    thrust_up.thrust_z = 1;
    HeldControls thrust_down;
    thrust_down.thrust_z = -1;
    for (HeldControls const& h :
         {HeldControls{}, allHeld(1), allHeld(-1), thrust_up, thrust_down}) {
        EXPECT_EQ(heldAfterOneTick(h, false), h) << int{h.thrust_z} << " " << h.jet_held;
    }
}

TEST(HeldLookTest, ASpawnHeldBodyRecordsNoHeldLevels) {
    EXPECT_EQ(heldAfterOneTick(allHeld(1), true), HeldControls{});
    EXPECT_EQ(heldAfterOneTick(allHeld(-1), true), HeldControls{});
}

TEST(HeldLookTest, ReleasingAfterHoldingClearsTheLook) {
    GameMap const map = makeFlatMap();
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 3000.0, 1));
    for (int t = 1; t <= 2; ++t) {
        WorldInput in;
        PlayerInputState input;
        input.controls.tick = tickFromNanos(t * k_test_tick_ns);
        input.controls = withHeld(input.controls, t == 1 ? allHeld(1) : HeldControls{});
        in.agent_inputs.push_back(input);
        w = stepWorld(w, in, map);
        ASSERT_EQ(w.agents.size(), 1u);
        EXPECT_EQ(w.agents[0].live.look.held, t == 1 ? allHeld(1) : HeldControls{}) << t;
    }
}

}  // namespace
}  // namespace unbound
