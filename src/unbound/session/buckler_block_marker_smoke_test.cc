/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: the blocked hit marker end to end. Agent A holds a buckler, agent B fires one pistol
// round at A through stepWorld on the flat floor, and every tick's events go through
// publishHitConfirmation for B, the way the authoritative session paths publish the marker.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/session/session_sounds.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
constexpr std::uint64_t k_a = 1;
constexpr std::uint64_t k_b = 2;
constexpr std::int64_t k_apart_mm = 2'500;
constexpr int k_raise_tick = 5;
constexpr int k_fire_tick = k_raise_tick + 30 + 1;  // after the buckler is up
constexpr int k_ticks = 300;
constexpr std::int64_t k_now_ns = 777;

std::uint16_t const k_yaw_plus_x = yawToQuantum(0.0);
std::uint16_t const k_yaw_minus_x = yawToQuantum(std::numbers::pi);

PlayerState agentOf(std::uint64_t id, WeaponType melee, std::uint8_t team, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_heavy;
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_melee] = melee;
    p.spawn.loadout.weapons[k_side] = WeaponType::k_pistol;
    p.live.slots.magazine_rounds[k_side] = magazineRounds(WeaponType::k_pistol);
    p.live.slots.current = static_cast<std::uint8_t>(k_side);
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.grounded = true;
    p.live.body.position.x = exactLengthFromMm(x_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// B fires one pistol round at A; returns B's hit confirmation as published after the run.
HitConfirmation publishedForB(bool a_raises, bool a_faces_b) {
    GameMap const map = flatFloor();
    WorldState w;
    w.agents = {agentOf(k_a, WeaponType::k_buckler, 1, 0),
                agentOf(k_b, WeaponType::k_sword, 2, k_apart_mm)};
    SessionViewBuilder builder;
    for (int i = 0; i < k_ticks; ++i) {
        WorldInput input;
        for (PlayerState const& p : w.agents) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_tick;
            if (p.spawn.agent_id == k_a) {
                in.controls.view_yaw = a_faces_b ? k_yaw_plus_x : k_yaw_minus_x;
                in.intents.melee_pressed = a_raises && i == k_raise_tick;
                in.controls.melee_held = a_raises && i >= k_raise_tick;
            } else {
                in.controls.view_yaw = k_yaw_minus_x;
                bool const fire = i == k_fire_tick;
                in.intents.fire_pressed = fire;
                in.controls.fire_held = fire;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldStepEvents events;
        w = stepWorld(w, input, map, nullptr, &events);
        publishHitConfirmation(events, k_b, k_now_ns, &builder);
    }
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    return buffer.read().hit;
}

TEST(BucklerBlockMarkerSmokeTest, ARoundIntoARaisedFacingBucklerPublishesABlockedHit) {
    HitConfirmation const hit = publishedForB(/*a_raises=*/true, /*a_faces_b=*/true);
    ASSERT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, k_now_ns);
    EXPECT_TRUE(hit.blocked);
}

TEST(BucklerBlockMarkerSmokeTest, TheSameRoundIntoTheBackPublishesAnUnblockedHit) {
    HitConfirmation const hit = publishedForB(/*a_raises=*/true, /*a_faces_b=*/false);
    ASSERT_TRUE(hit.available);
    EXPECT_FALSE(hit.blocked);
}

TEST(BucklerBlockMarkerSmokeTest, WithTheBucklerDownTheRoundPublishesAnUnblockedHit) {
    HitConfirmation const hit = publishedForB(/*a_raises=*/false, /*a_faces_b=*/true);
    ASSERT_TRUE(hit.available);
    EXPECT_FALSE(hit.blocked);
}

}  // namespace
}  // namespace unbound
