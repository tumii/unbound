/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: every suit walks at an upright unstructured capsule rock through stepWorld. The body's
// axis never enters the rock, no ski lock forms, and the body ends standing short of the rock.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};
constexpr std::uint64_t k_id = 1;
constexpr int k_ticks = 300;
constexpr double k_rock_x_mm = 6000.0;
constexpr double k_rock_radius_mm = 1000.0;
constexpr double k_rock_half_z_mm = 1500.0;

// Wide flat ground plus one upright capsule rock standing on it, named by a rock feature.
GameMap rockMap() {
    GameMap map = wideFlatFloor();
    StructurePrimitive rock;
    rock.kind = StructureKind::k_capsule;
    rock.surface = StructureSurface::k_unstructured;
    rock.center_x_mm = k_rock_x_mm;
    rock.center_z_mm = k_rock_half_z_mm + k_rock_radius_mm;
    rock.radius_mm = k_rock_radius_mm;
    rock.half_z_mm = k_rock_half_z_mm;
    map.features.push_back(
        MapFeature{.look = FeatureLook::k_rock,
                   .first_structure = static_cast<std::uint32_t>(map.structures.size()),
                   .structure_count = 1,
                   .seed = 0});
    map.structures.push_back(rock);
    return map;
}

// One agent standing on the ground 5 m short of the rock's surface, facing it along +x.
WorldState walkerWorld(suit::SuitType type) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = type;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.vitals.armor = suit::describe(type).armor;
    Vec3Point<ExactLength> const feet{
        exactLengthFromMm(static_cast<std::int64_t>(k_rock_x_mm - k_rock_radius_mm - 5000.0)),
        0 * mm, 0 * mm};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = true;
    WorldState world;
    world.tick = tickFromNanos(0);
    world.agents.push_back(p);
    return world;
}

// Distance between the body's vertical axis segment and the rock's vertical axis segment.
Length axisGap(PlayerState const& p, suit::SuitType type) {
    double const r = suitCapsule(type).radiusMm().numerical_value_in(mm);
    double const h = suitCapsule(type).heightMm().numerical_value_in(mm);
    double const x = static_cast<double>(p.live.body.position.x.numerical_value_in(mm));
    double const y = static_cast<double>(p.live.body.position.y.numerical_value_in(mm));
    double const z = static_cast<double>(p.live.body.position.z.numerical_value_in(mm));
    double const body_lo = z + r;
    double const body_hi = z + h - r;
    double const rock_lo = k_rock_radius_mm;
    double const rock_hi = k_rock_radius_mm + 2.0 * k_rock_half_z_mm;
    double const vertical = std::max({0.0, rock_lo - body_hi, body_lo - rock_hi});
    return std::hypot(std::hypot(x - k_rock_x_mm, y), vertical) * mm;
}

TEST(UnstructuredRockSmoke, EverySuitWalkingAtACapsuleRockStopsOutsideItWithoutALock) {
    GameMap const map = rockMap();
    for (suit::SuitType const type : k_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(type));
        WorldState world = walkerWorld(type);
        PlayerInputState in;
        in.controls.view_yaw = 0;
        in.controls.move_right = true;
        for (int t = 0; t < k_ticks; ++t) {
            WorldInput input;
            input.agent_inputs.emplace_back(AgentInput{in});
            world = stepWorld(world, input, map);
            ASSERT_EQ(world.agents.size(), 1u);
            PlayerState const& p = world.agents[0];
            EXPECT_GE(axisGap(p, type), k_rock_radius_mm * mm) << "tick " << t;
            EXPECT_FALSE(p.live.body.ski_locked) << "tick " << t;
        }
        PlayerState const& end = world.agents[0];
        EXPECT_LT(Length{end.live.body.position.x}, (k_rock_x_mm - k_rock_radius_mm) * mm);
        // Setup: the walk reached the rock rather than stopping on its own.
        EXPECT_GT(Length{end.live.body.position.x},
                  (k_rock_x_mm - k_rock_radius_mm -
                   2.0 * suitCapsule(type).radiusMm().numerical_value_in(mm) - 500.0) *
                      mm);
    }
}

}  // namespace
}  // namespace unbound
