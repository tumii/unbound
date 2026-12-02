/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

// render/visuals.hpp's beamSegment against a real stepWorld tick, moved verbatim from
// render/visuals_test.cc. It lives outside //src so that no render target depends on the
// simulation kernel (scripts/check_structural_deps.sh assertion 5).
namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
// ISSUE 26-09-13-06 Share duplicated test fixtures and helpers
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

// End-to-end: a railgun fired dead level at a 40m box through a real stepWorld tick lands within
// one grapple hook's own radius (the nearest "small tolerance" concept this codebase names,
// weapon::describe(weapon::ProjectileType::k_grapple_hook).radius) of
// the box's near face -- the physical ground truth beamSegment's own `position_at_despawn` argument
// is supposed to reproduce almost exactly (a structure hit is a clean swept-sphere stop, not a
// map-edge wall clamp). The box is 2 m deep: a slug covers 50 m per tick and the structure sweep
// samples at most 64 points, about 0.8 m apart, so a shallower box can put the first sample past
// its centre and the push-out then exits through the far face (a sweep limit, not beamSegment's).
TEST(BeamSegmentTest, EndLiesWithinOneHookRadiusOfTheBoxFaceAtFortyMetresInAStepWorldFixture) {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);

    PlayerState agent = freshAgent();
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    agent.live.arm.item = ArmItem::k_weapon;

    Length const eye_height = eyePoint(agent).z;
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 40'000.0;
    box.center_y_mm = 0.0;
    box.center_z_mm = eye_height.numerical_value_in(mm);
    box.half_x_mm = 1000.0;
    box.half_y_mm = 1000.0;
    box.half_z_mm = 1000.0;
    map.structures.push_back(box);

    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(agent);

    PlayerInputState in;
    in.intents.select_slot = agent.live.slots.current;
    in.controls.aim_target = Vec3Point<ExactLength>{
        40'000 * mm, 0 * mm,
        exactLengthFromMm(
            static_cast<std::int64_t>(std::llround(eye_height.numerical_value_in(mm))))};
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;

    WorldInput input;
    input.agent_inputs.push_back(in);
    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);

    ASSERT_EQ(events.fires.size(), 1u);
    ASSERT_EQ(world.projectiles.size(), 1u);
    ProjectileState const& round = world.projectiles.front();
    ASSERT_EQ(projectileBody(round), weapon::ProjectileType::k_rail_slug);

    Vec3<Length> const start{round.live.prev_position.x, round.live.prev_position.y,
                             round.live.prev_position.z};
    Vec3<Length> const despawn_position{round.live.position.x, round.live.position.y,
                                        round.live.position.z};
    BeamSegment const segment = beamSegment(start, despawn_position, round.live.velocity);

    double const box_face_x_mm = box.center_x_mm - box.half_x_mm;
    double const tolerance_mm =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    EXPECT_NEAR(segment.end.x.numerical_value_in(mm), box_face_x_mm, tolerance_mm);
    EXPECT_NEAR(segment.end.y.numerical_value_in(mm), box.center_y_mm, tolerance_mm);
    EXPECT_NEAR(segment.end.z.numerical_value_in(mm), box.center_z_mm, tolerance_mm);
}

}  // namespace
}  // namespace unbound
