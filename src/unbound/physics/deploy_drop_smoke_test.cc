// A ground mine placed in flight, end to end through stepWorld, the app's own entry: an agent
// flying high above a flat floor uses its ground-mine arm item; the mine appears resting on the
// floor below (not at the placer's height), and once armed a walking agent entering it sets it off.

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_placer = 1;
constexpr std::uint64_t k_walker = 2;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState agentAt(std::uint64_t id, Vec3Point<ExactLength> feet) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_medium;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = feet.z == 0 * mm;
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
    return p;
}

TEST(DeployDropSmokeTest, AMinePlacedInFlightRestsOnTheFloorAndAWalkerSetsItOff) {
    GameMap const map = flatFloor();
    constexpr std::int64_t k_flight_mm = 30'000;

    WeaponType const mine_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_impulse);
    PlayerState placer = agentAt(k_placer, pointAt(-4000, 0, k_flight_mm));
    placer.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = mine_weapon;
    placer.spawn.arm_weapon = mine_weapon;
    placer.live.arm.item = armItemForWeapon(mine_weapon);
    placer.live.arm.items_ready = armCapacity(placer.spawn.suit_type, placer.live.arm.item);

    WorldState w;
    w.agents = {placer};

    // Press and release the arm key, aiming level along +x, until the mine appears.
    std::optional<std::int64_t> feet_at_placement;
    for (int t = 0; t < 240 && w.deployables.empty(); ++t) {
        std::int64_t const feet_z = toMillimeters(w.agents.front().live.body.position.z);
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        in.controls.aim_target = pointAt(4000, 0, feet_z);
        in.intents.throw_held = t < 30;
        WorldInput wi;
        wi.agent_inputs.push_back(in);
        w = stepWorld(w, wi, map);
        feet_at_placement = toMillimeters(w.agents.front().live.body.position.z);
    }
    ASSERT_EQ(w.deployables.size(), 1U) << "the mine was never placed";
    ASSERT_TRUE(feet_at_placement.has_value());
    EXPECT_GT(*feet_at_placement, 10'000) << "the placer was not in flight high above the floor";

    DeployableState const mine = w.deployables.front();
    EXPECT_EQ(mine.spawn.kind, DeployableKind::k_mine);
    EXPECT_EQ(mine.spawn.center.z, 0 * mm + deployableHalfExtents(DeployableKind::k_mine).z)
        << "the mine should rest on the floor below the placement spot";

    // The placer leaves the scene; a walker starts on the floor well outside the mine's reach and
    // walks through it once it has armed.
    w.agents.clear();
    std::int64_t const mine_x = toMillimeters(mine.spawn.center.x);
    std::int64_t const mine_y = toMillimeters(mine.spawn.center.y);
    w.agents.push_back(agentAt(k_walker, pointAt(mine_x - 8000, mine_y, 0)));

    // The walker's input: standing still, or walking right along the default slice (+x) toward the
    // mine.
    auto const input = [mine_x, mine_y](WorldState const& at, bool walk) {
        PlayerInputState in;
        in.controls.tick = at.tick + k_physics_tick_ns * ns;
        in.controls.move_right = walk;
        in.controls.aim_target =
            pointAt(mine_x + 20'000, mine_y, toMillimeters(at.agents.front().live.body.position.z));
        WorldInput wi;
        wi.agent_inputs.push_back(in);
        return wi;
    };
    int const ticks_to_arm = static_cast<int>(toNanos(k_mine_arm_delay_ns) / k_physics_tick_ns) + 2;
    for (int t = 0; t < ticks_to_arm; ++t) w = stepWorld(w, input(w, false), map);
    ASSERT_EQ(w.deployables.size(), 1U) << "the mine went off before anyone came near";
    EXPECT_TRUE(w.deployables.front().live.mine_armed);

    bool detonated = false;
    for (int t = 0; t < 1200 && !detonated; ++t) {
        WorldInput const wi = input(w, true);
        WorldStepEvents events;
        w = stepWorld(w, wi, map, nullptr, &events);
        detonated = !events.explosions.empty();
    }
    EXPECT_TRUE(detonated) << "the walker never set the mine off";
    EXPECT_TRUE(w.deployables.empty());
}

}  // namespace
}  // namespace unbound
