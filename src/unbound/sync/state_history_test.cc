#include "src/unbound/sync/state_history.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"

// StateHistory is the rollback/rewind substrate: it must (a) bound its memory
// to `capacity`, and (b) let a rewind to any retained tick re-simulate forward
// to the exact states that were originally recorded. (b) is the property the
// server-snapshot correction path depends on.
namespace unbound {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz

GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

PlayerState makeAgent(std::uint64_t agent_id, double x_mm, double z_mm, SuitType suit) {
    PlayerState s;
    s.agent_id = agent_id;
    s.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                        exactLengthFromMm(std::llround(z_mm))};
    s.prev_position = s.position;
    s.suit_type = suit;
    return s;
}

WorldInput egoInput(int t, std::size_t agent_count) {
    PlayerInputState ego;
    ego.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    ego.move_right = (t / 15) % 2 == 0;
    ego.move_left = (t / 15) % 2 == 1;
    ego.jet_held = (t % 4) != 0;
    ego.ski_held = (t / 25) % 2 == 0;
    ego.attach_held = ego.ski_held;
    ego.fire_held = (t % 8) < 2;
    ego.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    ego.aim_target = Vec3Point<ExactLength>{40000 * mm, 0 * mm, 2000 * mm};

    WorldInput wi;
    wi.agent_inputs.push_back(ego);
    for (std::size_t a = 1; a < agent_count; ++a) wi.agent_inputs.push_back(PlayerInputState{});
    return wi;
}

// Compact integer fingerprint of the authoritative state (exact fixed-point
// fields only), for unambiguous equality.
std::vector<std::int64_t> signature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    sig.push_back(toNanos(w.tick));
    sig.push_back(static_cast<std::int64_t>(w.agents.size()));
    for (PlayerState const& a : w.agents) {
        sig.push_back(static_cast<std::int64_t>(a.agent_id));
        sig.push_back(toMillimeters(a.position.x));
        sig.push_back(toMillimeters(a.position.z));
        sig.push_back(a.velocity.x.numerical_value_in(mm / s));
        sig.push_back(a.velocity.z.numerical_value_in(mm / s));
        sig.push_back(a.armor);
        sig.push_back(a.shield);
    }
    sig.push_back(static_cast<std::int64_t>(w.projectiles.size()));
    for (ProjectileState const& p : w.projectiles) {
        sig.push_back(static_cast<std::int64_t>(p.id));
        sig.push_back(toMillimeters(p.position.x));
        sig.push_back(toMillimeters(p.position.z));
    }
    return sig;
}

WorldState makeInitialWorld() {
    WorldState w;
    w.slice = Slice{};
    PlayerState ego = makeAgent(0, 0.0, 5000.0, SuitType::k_light);
    ego.weapons[static_cast<std::size_t>(InventorySlot::k_small)] = WeaponType::k_chaingun_s;
    w.agents.push_back(ego);                                               // ego
    w.agents.push_back(makeAgent(1, 3000.0, 5000.0, SuitType::k_medium));  // bot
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
        EXPECT_EQ(signature(replay), signature(entry->state)) << "rollback diverged at tick " << t;
    }
}

}  // namespace
}  // namespace unbound
