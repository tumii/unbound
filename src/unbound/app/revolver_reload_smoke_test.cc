/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld as the app runs it: a medium suit with the revolver drawn at
// level aim fires its six rounds and the drum swap runs. Every tick of the reload the loose drum
// is one part while the progress is below 0.8, none of its points lies inside a box of the left
// hand, the drawn revolver without its seated drum has one part fewer, and the drawn parts plus
// the loose ones never hold two drum-sized cylinders; after the reload no part is loose.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/animation/baton_parts.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_agent = 7;
constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;
constexpr std::size_t k_index = static_cast<std::size_t>(k_slot);

PlayerState const* agentIn(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

PlayerState revolverDrawn() {
    suit::SuitType const suit = suit::SuitType::k_medium;
    PlayerState s;
    s.spawn.agent_id = k_agent;
    s.spawn.suit_type = suit;
    s.live.vitals.energy = suit::describe(suit).energy;
    s.live.vitals.armor = suit::describe(suit).armor;
    s.live.body.grounded = true;
    s.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    s.spawn.loadout.weapons[k_index] = weapon::WeaponType::k_revolver;
    s.live.slots.magazine_rounds[k_index] = magazineRounds(weapon::WeaponType::k_revolver);
    s.live.slots.current = static_cast<std::uint8_t>(k_slot);
    return s;
}

bool strictlyInside(WeaponBoxPose const& b, Vec3<Length> const& q) {
    Vec3<Length> const d = q - b.center;
    Length const margin = 1e-6 * mm;
    return abs(dot(d, b.right)) < b.half_extents.x - margin &&
           abs(dot(d, b.up)) < b.half_extents.y - margin &&
           abs(dot(d, b.forward)) < b.half_extents.z - margin;
}

// Points of a part whatever its shape: its centre and the centres of its six faces.
std::array<Vec3<Length>, 7> partPoints(WeaponBoxPose const& b) {
    return {b.center,
            b.center + b.right * b.half_extents.x,
            b.center - b.right * b.half_extents.x,
            b.center + b.up * b.half_extents.y,
            b.center - b.up * b.half_extents.y,
            b.center + b.forward * b.half_extents.z,
            b.center - b.forward * b.half_extents.z};
}

std::size_t drawnCount(PlayerState const& s, WeaponAim const& aim, TickPoint now, bool loose) {
    auto const boxes = weaponBoxPoses(s, aim, now);
    if (!boxes[k_index].has_value()) return 0;
    weapon::WeaponCategoryType const carrier =
        carrierClass(s.spawn.suit_type, s.spawn.loadout.weapons, k_slot);
    WeaponPartPoses const drawn =
        drawnWeaponParts(*boxes[k_index], weapon::WeaponType::k_revolver, 0.0, 0.0, 0.0, carrier);
    return loose ? withoutSeatedReloadPart(drawn, weapon::WeaponType::k_revolver, carrier).count
                 : drawn.count;
}

TEST(RevolverReloadSmokeTest, TheDrumSwapRunsLooseAndClearOfTheLeftHand) {
    GameMap const map = flatFloor();
    WorldState world;
    world.agents.push_back(revolverDrawn());
    int reload_ticks = 0;
    int loose_ticks = 0;
    bool reloaded = false;
    for (int t = 0; t < 2000 && !reloaded; ++t) {
        PlayerState const* before = agentIn(world);
        ASSERT_NE(before, nullptr);
        bool const empty = before->live.slots.magazine_rounds[k_index] == 0;
        PlayerInputState in;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.controls.view_pitch = pitchToQuantum(0.0);
        if (!empty && reload_ticks == 0 && t % 2 == 0) {
            in.controls.fire_held = true;
            in.intents.fire_pressed = true;
        }
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        PlayerState const* agent = agentIn(world);
        ASSERT_NE(agent, nullptr);
        WeaponAim const aim = weaponAimOf(*agent);
        std::optional<ReloadMotion> const motion = reloadMotion(*agent, world.tick);
        std::string const what = "tick " + std::to_string(t);
        if (!motion.has_value()) {
            if (reload_ticks > 0) {
                EXPECT_EQ(looseReloadParts(*agent, aim, world.tick).count, 0U) << what;
                EXPECT_EQ(drawnCount(*agent, aim, world.tick, false), 6U) << what;
                reloaded = true;
            }
            continue;
        }
        ++reload_ticks;
        EXPECT_EQ(motion->kind, ReloadKind::k_revolver_drum) << what;
        WeaponPartPoses const loose = looseReloadParts(*agent, aim, world.tick);
        if (motion->progress >= 0.8) {
            EXPECT_EQ(loose.count, 0U) << what;
            continue;
        }
        ++loose_ticks;
        EXPECT_EQ(loose.count, 1U) << what;
        EXPECT_EQ(drawnCount(*agent, aim, world.tick, true), 5U) << what;
        {
            auto const boxes = weaponBoxPoses(*agent, aim, world.tick);
            ASSERT_TRUE(boxes[k_index].has_value()) << what;
            weapon::WeaponCategoryType const carrier =
                carrierClass(agent->spawn.suit_type, agent->spawn.loadout.weapons, k_slot);
            WeaponPartPoses const shown = withoutSeatedReloadPart(
                drawnWeaponParts(*boxes[k_index], weapon::WeaponType::k_revolver, 0.0, 0.0, 0.0,
                                 carrier),
                weapon::WeaponType::k_revolver, carrier);
            ASSERT_EQ(loose.count, 1U) << what;
            Vec3<Length> const drum = loose.parts[0].pose.half_extents;
            auto const drum_sized = [&](WeaponPartPose const& q) {
                Vec3<Length> const d = q.pose.half_extents - drum;
                return q.shape == WeaponPartShape::k_cylinder && magnitude(d) < 1e-3 * mm;
            };
            int drums = drum_sized(loose.parts[0]) ? 1 : 0;
            for (std::size_t j = 0; j < shown.count; ++j)
                drums += drum_sized(shown.parts[j]) ? 1 : 0;
            EXPECT_EQ(drums, 1) << what;
        }
        HandPose const hand = humanHandPoses(*agent, aim, world.tick).left;
        for (std::size_t j = 0; j < loose.count; ++j) {
            for (Vec3<Length> const& q : partPoints(loose.parts[j].pose)) {
                for (std::size_t k = 0; k < k_hand_part_count; ++k) {
                    EXPECT_FALSE(strictlyInside(hand.parts[k], q))
                        << what << " loose " << j << " hand part " << k;
                }
            }
        }
    }
    EXPECT_GT(loose_ticks, 0) << "the drum swap never ran";
    EXPECT_TRUE(reloaded) << "the reload never finished";
}

}  // namespace
}  // namespace unbound
