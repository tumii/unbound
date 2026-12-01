/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: the buckler block sounds end to end. Agent A holds a raised buckler, agent B fires one
// pistol round at A through stepWorld on the flat floor, and the impact tick's events go through
// the authoritative sound producers the session paths call.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <unordered_set>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/session/sound_feed.hpp"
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
constexpr std::int64_t k_epoch_ns = 5;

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

struct ImpactTick {
    bool found = false;
    WorldStepEvents events;
    std::vector<PlayerState> agents;
};

// B fires one pistol round at A's raised buckler; returns the first tick whose events hold a
// buckler block or a damage event on A.
ImpactTick impactTick(bool a_faces_b) {
    GameMap const map = flatFloor();
    WorldState w;
    w.agents = {agentOf(k_a, WeaponType::k_buckler, 1, 0),
                agentOf(k_b, WeaponType::k_sword, 2, k_apart_mm)};
    for (int i = 0; i < k_ticks; ++i) {
        WorldInput input;
        for (PlayerState const& p : w.agents) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_tick;
            if (p.spawn.agent_id == k_a) {
                in.controls.view_yaw = a_faces_b ? k_yaw_plus_x : k_yaw_minus_x;
                in.intents.melee_pressed = i == k_raise_tick;
                in.controls.melee_held = i >= k_raise_tick;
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
        bool hit_a = !events.buckler_blocks.empty();
        for (DamageEvent const& d : events.damage) hit_a = hit_a || d.target_agent == k_a;
        if (hit_a) return ImpactTick{.found = true, .events = events, .agents = w.agents};
    }
    return {};
}

std::size_t countKind(std::vector<SoundEvent> const& sounds, SoundKind kind) {
    std::size_t n = 0;
    for (SoundEvent const& e : sounds) n += e.kind == kind ? 1U : 0U;
    return n;
}

std::vector<SoundEvent> eventSounds(ImpactTick const& t) {
    std::unordered_set<std::uint64_t> scheduled;
    return authoritativeEventSounds(t.events, t.agents, k_now_ns, k_epoch_ns, &scheduled);
}

TEST(BucklerBlockSoundsSmokeTest, ARoundIntoARaisedFacingBucklerSoundsTheBlockAndTheBlockedCue) {
    ImpactTick const t = impactTick(/*a_faces_b=*/true);
    ASSERT_TRUE(t.found);
    ASSERT_FALSE(t.events.buckler_blocks.empty());

    std::vector<SoundEvent> const sounds = eventSounds(t);
    ASSERT_EQ(countKind(sounds, SoundKind::k_buckler_block), 1U);
    for (SoundEvent const& e : sounds) {
        if (e.kind != SoundKind::k_buckler_block) continue;
        EXPECT_EQ(e.source_id, std::optional<std::uint64_t>{k_a});
        SoundVec3 const want = toSoundVec3(t.events.buckler_blocks.front().position);
        EXPECT_DOUBLE_EQ(e.source_position.x, want.x);
        EXPECT_DOUBLE_EQ(e.source_position.y, want.y);
        EXPECT_DOUBLE_EQ(e.source_position.z, want.z);
    }

    std::vector<SoundEvent> const for_b =
        authoritativeHitSounds(t.events, k_b, k_now_ns, k_epoch_ns);
    ASSERT_EQ(for_b.size(), 1U);
    EXPECT_EQ(for_b[0].kind, SoundKind::k_hit_blocked);
    EXPECT_TRUE(authoritativeHitSounds(t.events, k_a, k_now_ns, k_epoch_ns).empty());
}

TEST(BucklerBlockSoundsSmokeTest, TheSameRoundIntoTheBackSoundsNoBlockAndTheDuo) {
    ImpactTick const t = impactTick(/*a_faces_b=*/false);
    ASSERT_TRUE(t.found);
    EXPECT_EQ(countKind(eventSounds(t), SoundKind::k_buckler_block), 0U);
    std::vector<SoundEvent> const for_b =
        authoritativeHitSounds(t.events, k_b, k_now_ns, k_epoch_ns);
    ASSERT_EQ(for_b.size(), 2U);
    EXPECT_EQ(for_b[0].kind, SoundKind::k_hit_local);
    EXPECT_EQ(for_b[1].kind, SoundKind::k_hit_confirmed);
}

}  // namespace
}  // namespace unbound
