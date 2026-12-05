/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: every suit runs onto a step-height box through stepWorld, its presentation folded with
// foldWorldPresentation; the step dip (kinematics/step_dip.hpp) is positive at the step and back to
// 0 by k_step_dip_recover_ns after the last tick that reported a step rise.

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/step_dip.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};
constexpr std::uint64_t k_id = 1;
constexpr int k_ticks = 2 * 1'000'000'000 / static_cast<int>(k_physics_tick_ns);

// A long box of top `top_mm` whose -x face is at x = 0.
StructurePrimitive boxOfTop(double top_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = 20'000.0;
    s.half_y_mm = 5000.0;
    s.half_z_mm = top_mm / 2.0;
    s.center_x_mm = s.half_x_mm;
    s.center_z_mm = top_mm / 2.0;
    return s;
}

// One agent standing on the floor 6 m short of the box, running at it along the slice (+x).
WorldState runnerWorld(suit::SuitType type) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = type;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.vitals.armor = suit::describe(type).armor;
    Vec3Point<ExactLength> const feet{exactLengthFromMm(-6000), 0 * mm, 0 * mm};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.velocity = Vec3<ExactSpeed>{8333 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    p.live.body.grounded = true;
    WorldState world;
    world.tick = tickFromNanos(0);
    world.agents.push_back(p);
    return world;
}

TEST(StepDipSmoke, EverySuitRunningOntoAStepBoxDipsAndRecovers) {
    GameMap map = wideFlatFloor();
    map.structures.push_back(boxOfTop(k_step_height_mm));
    for (suit::SuitType const type : k_suits) {
        SCOPED_TRACE(testing::Message() << "suit " << static_cast<int>(type));
        WorldState world = runnerWorld(type);
        WorldPresentation presentation;
        PlayerInputState in;
        in.controls.view_yaw = 0;
        in.controls.move_right = true;
        std::optional<TickPoint> last_rise;
        bool dipped_at_a_step_tick = false;
        for (int t = 0; t < k_ticks; ++t) {
            WorldInput input;
            input.agent_inputs.emplace_back(AgentInput{in});
            WorldStepEvents events;
            WorldState const next = stepWorld(world, input, map, nullptr, &events);
            presentation = foldWorldPresentation(presentation, world, next, events);
            world = next;
            for (PresentationSample const& sample : events.presentation) {
                if (sample.agent_id != k_id || !(sample.step_rise > 0.0 * mm)) continue;
                last_rise = world.tick;
                AgentPresentation const folded = presentationOf(presentation, k_id);
                EXPECT_GT(stepDipAt(folded, world.tick), 0.0 * mm) << "tick " << t;
                dipped_at_a_step_tick = true;
            }
        }
        ASSERT_TRUE(last_rise.has_value())
            << "setup: the run must step onto the box; end x "
            << toMillimeters(world.agents[0].live.body.position.x) << " z "
            << toMillimeters(world.agents[0].live.body.position.z);
        EXPECT_TRUE(dipped_at_a_step_tick);
        AgentPresentation const folded = presentationOf(presentation, k_id);
        TickPoint const recovered = tickFromNanos(toNanos(*last_rise) + k_step_dip_recover_ns);
        EXPECT_EQ(0.0 * mm, stepDipAt(folded, recovered));
    }
}

}  // namespace
}  // namespace unbound
