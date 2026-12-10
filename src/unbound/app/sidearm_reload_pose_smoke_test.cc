/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario through stepWorld: a light suit with the pistol drawn and the view pitched to -70
// degrees fires its magazine dry; the automatic reload starts. At the first tick at reload progress
// 0.5 the drawn pistol box (`weaponBoxPoses`) is the held pistol at the lower edge of its reload
// band
// (`reloadPitchBand`), and at the tick after the reload ends it is the held pistol at the view aim.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>

#include "src/unbound/animation/reload_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_id = 21;
constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;
constexpr std::size_t k_index = static_cast<std::size_t>(k_slot);
constexpr double k_view_pitch_deg = -70.0;
constexpr int k_max_ticks = 20'000;

PlayerState pistolDrawn() {
    PlayerState state;
    state.spawn.agent_id = k_id;
    state.spawn.suit_type = k_suit;
    state.live.vitals.energy = suit::describe(k_suit).energy;
    state.live.vitals.armor = suit::describe(k_suit).armor;
    state.live.body.grounded = true;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_sword;
    state.spawn.loadout.weapons[k_index] = WeaponType::k_pistol;
    state.live.slots.magazine_rounds[k_index] = magazineRounds(WeaponType::k_pistol);
    state.live.slots.current = static_cast<std::uint8_t>(k_slot);
    return state;
}

PlayerState const& agentIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_id) return a;
    }
    ADD_FAILURE() << "agent missing";
    return world.agents.front();
}

// One tick with the view at -70 degrees; the fire key pressed on even ticks while `fire`.
void step(WorldState& world, GameMap const& map, bool fire, int tick) {
    PlayerInputState in;
    in.controls.view_pitch = pitchToQuantum(k_view_pitch_deg * std::numbers::pi / 180.0);
    bool const press = fire && tick % 2 == 0;
    in.controls.fire_held = press;
    in.intents.fire_pressed = press;
    in.controls.tick = world.tick + k_physics_tick_ns * ns;
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    world = stepWorld(world, wi, map, nullptr, nullptr);
}

void expectBoxNear(WeaponBoxPose const& expected, WeaponBoxPose const& actual) {
    for (auto [e, a] : {std::pair{expected.center, actual.center},
                        std::pair{expected.half_extents, actual.half_extents}}) {
        EXPECT_QUANTITY_NEAR(e.x, a.x, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(e.y, a.y, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(e.z, a.z, 1e-6 * mm);
    }
    for (auto [e, a] :
         {std::pair{expected.forward, actual.forward}, std::pair{expected.right, actual.right},
          std::pair{expected.up, actual.up}}) {
        EXPECT_NEAR(e.x, a.x, 1e-9);
        EXPECT_NEAR(e.y, a.y, 1e-9);
        EXPECT_NEAR(e.z, a.z, 1e-9);
    }
}

TEST(SidearmReloadPoseSmokeTest, TheDrawnPistolReloadsAtItsBandEdgeAndReturnsToTheAim) {
    GameMap const map = flatFloor();
    WorldState world;
    world.agents.push_back(pistolDrawn());
    double const lo_deg = reloadPitchBand(k_suit, WeaponType::k_pistol).lo_deg;

    int tick = 0;
    for (; tick < k_max_ticks; ++tick) {
        step(world, map, true, tick);
        if (agentIn(world).live.slots.magazine_reload_remaining[k_index] > 0 * ns) break;
    }
    ASSERT_LT(tick, k_max_ticks) << "the empty pistol never started its reload";
    EXPECT_EQ(agentIn(world).live.slots.magazine_rounds[k_index], 0U);

    bool checked_mid = false;
    for (++tick; tick < k_max_ticks; ++tick) {
        step(world, map, false, tick);
        PlayerState const& agent = agentIn(world);
        WeaponAim const aim = weaponAimOf(agent);
        if (agent.live.slots.magazine_reload_remaining[k_index] <= 0 * ns) {
            ASSERT_TRUE(checked_mid);
            std::optional<WeaponBoxPose> const box =
                weaponBoxPoses(agent, aim, world.tick)[k_index];
            ASSERT_TRUE(box.has_value());
            expectBoxNear(heldWeaponPose(agent, aim), *box);
            return;
        }
        std::optional<ReloadMotion> const motion = reloadMotion(agent, world.tick);
        if (checked_mid || !motion.has_value() || motion->progress < 0.5) continue;
        checked_mid = true;
        ASSERT_LE(motion->progress, k_reload_pose_out);
        ASSERT_LT(detail::aimElevationDeg(aim.frame), lo_deg) << "the view is below the band";
        Vec3<double> const h = detail::headingBasis(aim.frame).horizontal;
        double const lo = lo_deg * std::numbers::pi / 180.0;
        WeaponAim const at_edge{h * std::cos(lo) + Vec3<double>{0.0, 0.0, std::sin(lo)}, aim.target,
                                aim.launch_frame};
        std::optional<WeaponBoxPose> const box = weaponBoxPoses(agent, aim, world.tick)[k_index];
        ASSERT_TRUE(box.has_value());
        expectBoxNear(heldWeaponPose(agent, at_edge), *box);
    }
    FAIL() << "the reload never ended";
}

}  // namespace
}  // namespace unbound
