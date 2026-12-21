/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: an agent stands and then walks on the refined rolling_hills map through stepWorld, the
// entry point the game steps, and stays on the surface; on the refined cave an agent walks into
// the rim where the cavern ceiling closes onto the floor and stays between the two.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

// The standing tolerance of the shipped-map walk smokes (rabbit_hole_map_test).
constexpr double k_on_surface_mm = 100.0;

GameMap const& rollingHills() {
    static GameMap const k_map = loadMap("maps/ubdev_rolling_hills.map.ubd");
    return k_map;
}

double xMm(PlayerState const& st) {
    return static_cast<double>(toMillimeters(st.live.body.position.x));
}
double yMm(PlayerState const& st) {
    return static_cast<double>(toMillimeters(st.live.body.position.y));
}
double zMm(PlayerState const& st) {
    return static_cast<double>(toMillimeters(st.live.body.position.z));
}

double groundMm(double x_mm, double y_mm) {
    return sampleGround(rollingHills(), x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

PlayerState makeAgent(double x_mm, double y_mm) {
    constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
    PlayerState st;
    st.spawn.agent_id = 1;
    st.spawn.suit_type = k_suit;
    st.live.vitals.energy = suit::describe(k_suit).energy;
    st.live.vitals.armor = suit::describe(k_suit).armor;
    st.live.body.position = Vec3Point<ExactLength>{
        exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(std::llround(y_mm)),
        exactLengthFromMm(std::llround(groundMm(x_mm, y_mm)))};
    st.live.body.prev_position = st.live.body.position;
    return st;
}

TEST(RefinedTerrainSmoke, AgentStandsThenWalksOnTheRefinedSurface) {
    ASSERT_DOUBLE_EQ(rollingHills().cell_size_m, 1.0);
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(makeAgent(1234.0, -2345.0));
    WorldInput input;
    input.agent_inputs = {PlayerInputState{}};
    for (int tick = 0; tick < 400; ++tick) {
        if (tick == 100) input.agent_inputs[0].controls.move_forward = true;
        world = stepWorld(world, input, rollingHills());
        ASSERT_EQ(world.agents.size(), 1u);
        PlayerState const& st = world.agents[0];
        ASSERT_NEAR(zMm(st), groundMm(xMm(st), yMm(st)), k_on_surface_mm) << "tick " << tick;
    }
    PlayerState const& st = world.agents[0];
    EXPECT_GT(std::hypot(xMm(st) - 1234.0, yMm(st) + 2345.0), 1000.0) << "never walked";
}

GameMap const& cave() {
    static GameMap const k_map = loadMap("maps/ubdev_cave_fixture.map.ubd");
    return k_map;
}

double caveLayerMm(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(cave(), layer, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

// gen_cave_fixture.py: layer 0 is the cavern floor, layer 1 its ceiling, which closes onto the
// floor in a ring around the centre. An agent starts on the floor inside the ring, where the layers
// part, and walks outward into the closing gap.
TEST(RefinedTerrainSmoke, AgentWalkingIntoTheCaveRimStaysBetweenFloorAndCeiling) {
    ASSERT_DOUBLE_EQ(cave().cell_size_m, 1.0);
    double const r0 = 150'000.0 / std::numbers::sqrt2;
    ASSERT_GT(caveLayerMm(1, r0, r0) - caveLayerMm(0, r0, r0), 3000.0) << "start is not open";
    WorldState world;
    world.rules.constraint = freeHeading();
    PlayerState st = makeAgent(r0, r0);
    st.live.body.position.z = exactLengthFromMm(std::llround(caveLayerMm(0, r0, r0)));
    st.live.body.prev_position = st.live.body.position;
    world.agents.push_back(st);
    WorldInput input;
    input.agent_inputs = {PlayerInputState{}};
    input.agent_inputs[0].controls.view_yaw = yawToQuantum(std::numbers::pi / 4.0);
    for (int tick = 0; tick < 400; ++tick) {
        input.agent_inputs[0].controls.move_forward = tick >= 50;
        world = stepWorld(world, input, cave());
        ASSERT_EQ(world.agents.size(), 1u);
        PlayerState const& a = world.agents[0];
        double const x = xMm(a), y = yMm(a), z = zMm(a);
        ASSERT_GE(z, caveLayerMm(0, x, y) - k_on_surface_mm)
            << "fell through the floor at tick " << tick << " (" << x << ", " << y << ")";
        ASSERT_LE(z, caveLayerMm(1, x, y))
            << "pushed out through the ceiling at tick " << tick << " (" << x << ", " << y << ")";
    }
    PlayerState const& a = world.agents[0];
    EXPECT_GT(std::hypot(xMm(a), yMm(a)), 150'000.0 + 1000.0) << "never walked outward";
}

}  // namespace
}  // namespace unbound
