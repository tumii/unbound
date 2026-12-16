/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a light and a heavy agent jet and ski along the top of a large box through stepWorld; on
// every tick the body covers at least nine tenths of the horizontal distance its start-of-tick
// velocity carries it, so a structure top is no slower to cross than open ground.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 1;
constexpr int k_ticks = 20;
constexpr double k_top_mm = 2000.0;
constexpr std::int64_t k_speed_mm_s = 50'000;

// A long box well above the floor, running along y.
StructurePrimitive deck() {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = 5000.0;
    s.half_y_mm = 30'000.0;
    s.half_z_mm = k_top_mm / 2.0;
    s.center_z_mm = k_top_mm / 2.0;
    return s;
}

// One agent with its feet on the deck's top near its -y end, moving along +y at 50 m/s.
WorldState deckWorld(suit::SuitType type) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = type;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.vitals.armor = suit::describe(type).armor;
    Vec3Point<ExactLength> const feet{0 * mm, exactLengthFromMm(-25'000),
                                      exactLengthFromMm(static_cast<std::int64_t>(k_top_mm))};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), k_speed_mm_s * (mm / s), 0 * (mm / s)};
    p.live.body.grounded = true;
    WorldState world;
    world.tick = tickFromNanos(0);
    world.agents.push_back(p);
    return world;
}

TEST(StructureFloorSlideSmoke, JettingAlongABoxTopKeepsTheHorizontalAdvanceEveryTick) {
    GameMap map = wideFlatFloor();
    map.structures.push_back(deck());
    for (suit::SuitType const type : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(type));
        WorldState world = deckWorld(type);
        PlayerInputState in;
        in.controls.view_yaw = 0;  // view along +y, the motion
        in.controls.move_forward = true;
        in.controls.jet_held = true;
        in.controls.ski_held = true;
        for (int t = 0; t < k_ticks; ++t) {
            SCOPED_TRACE(::testing::Message() << "tick " << t);
            auto const& before = world.agents[0].live.body;
            double const vx = before.velocity.x.numerical_value_in(mm / s);
            double const vy = before.velocity.y.numerical_value_in(mm / s);
            double const expected_mm = std::hypot(vx, vy) * k_physics_tick.numerical_value_in(s);
            double const x0 = toMillimeters(before.position.x);
            double const y0 = toMillimeters(before.position.y);
            WorldInput input;
            input.agent_inputs.emplace_back(AgentInput{in});
            WorldStepEvents events;
            world = stepWorld(world, input, map, nullptr, &events);
            auto const& after = world.agents[0].live.body;
            double const advance_mm = std::hypot(toMillimeters(after.position.x) - x0,
                                                 toMillimeters(after.position.y) - y0);
            EXPECT_GE(advance_mm, 0.9 * expected_mm);
        }
        EXPECT_GE(toMillimeters(world.agents[0].live.body.position.z), k_top_mm - 1.0)
            << "setup: the run must stay on the deck";
    }
}

}  // namespace
}  // namespace unbound
