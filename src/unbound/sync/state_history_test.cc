/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/state_history.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/controls.hpp"

// StateHistory is the rollback/rewind substrate: it must (a) bound its memory
// to `capacity`, and (b) let a rewind to any retained tick re-simulate forward
// to the exact states that were originally recorded. (b) is the property the
// server-snapshot correction path depends on.
namespace unbound {
namespace {

constexpr std::int64_t k_tick_ns = k_test_tick_ns;  // 100 Hz

WorldInput egoInput(int t, std::size_t agent_count) {
    PlayerInputState ego;
    ego.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    ego.controls.move_right = (t / 15) % 2 == 0;
    ego.controls.move_left = (t / 15) % 2 == 1;
    ego.controls.jet_held = (t % 4) != 0;
    ego.controls.ski_held = (t / 25) % 2 == 0;
    ego.controls.attach_held = ego.controls.ski_held;
    ego.controls.fire_held = (t % 8) < 2;
    ego.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    ego.controls.aim_target = Vec3Point<ExactLength>{40000 * mm, 0 * mm, 2000 * mm};

    WorldInput wi;
    wi.agent_inputs.push_back(ego);
    for (std::size_t a = 1; a < agent_count; ++a) wi.agent_inputs.push_back(PlayerInputState{});
    return wi;
}

WorldState makeInitialWorld() {
    WorldState w;
    w.rules.slice = Slice{};
    w.agents.push_back(makeAgent(0.0, 5000.0, 0, suit::SuitType::k_light));      // ego
    w.agents.push_back(makeAgent(3000.0, 5000.0, 1, suit::SuitType::k_medium));  // bot
    return w;
}

TEST(StateHistoryTest, DropsOldestBeyondCapacity) {
    GameMap const map = makeFlatMap();
    WorldState world = makeInitialWorld();
    StateHistory history(50);
    history.record(world, WorldInput{});  // baseline at tick 0
    for (int t = 1; t <= 100; ++t) {
        WorldInput const in = egoInput(t, world.agents.size());
        world = stepWorld(world, in, map);
        history.record(world, in);
    }
    EXPECT_EQ(history.size(), 50u);
    // 101 entries recorded (tick 0..100); the last 50 are ticks 51..100.
    EXPECT_EQ(toNanos(history.oldest().state.tick), 51 * k_tick_ns);
    EXPECT_EQ(toNanos(history.newest().state.tick), 100 * k_tick_ns);
    EXPECT_EQ(history.at(tickFromNanos(51 * k_tick_ns)), &history.oldest());
    EXPECT_EQ(history.at(tickFromNanos(50 * k_tick_ns)), nullptr);  // evicted
}

TEST(StateHistoryTest, RewindAndReplayReproducesRecordedStates) {
    GameMap const map = makeFlatMap();
    WorldState world = makeInitialWorld();
    int const ticks = 120;
    StateHistory history(ticks + 1);
    history.record(world, WorldInput{});
    for (int t = 1; t <= ticks; ++t) {
        WorldInput const in = egoInput(t, world.agents.size());
        world = stepWorld(world, in, map);
        history.record(world, in);
    }

    // Rewind to a mid-run tick and re-simulate forward from its stored state,
    // using each following tick's recorded input -- every step must reproduce
    // the state originally recorded there.
    int const rewind_tick = 40;
    HistoryEntry const* start = history.at(tickFromNanos(rewind_tick * k_tick_ns));
    ASSERT_NE(start, nullptr);

    WorldState replay = start->state;
    for (int t = rewind_tick + 1; t <= ticks; ++t) {
        HistoryEntry const* entry =
            history.at(tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns));
        ASSERT_NE(entry, nullptr);
        replay = stepWorld(replay, entry->input, map);
        EXPECT_EQ(worldSignature(replay), worldSignature(entry->state))
            << "rollback diverged at tick " << t;
    }
}

}  // namespace
}  // namespace unbound
