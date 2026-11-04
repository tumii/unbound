#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// Smoke test: two agents in a stepped world fire a disc launcher and a shotgun, throw sticky
// grenades at each other and swing melee; every tick's toNetEvents, sent in live
// k_game_events_per_datagram batches, decodes to the same events, and the compact encoding takes
// at most a third of the fixed 106-byte-per-event size.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_fixed_event_bytes = 106;

void putInSlot(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
}

PlayerState duelist(std::uint64_t id, std::int64_t x_mm, WeaponType hand) {
    constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    p.live.vitals.armor = suit::describe(k_suit).armor;
    p.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    putInSlot(p, InventorySlot::k_weapon_1, hand);
    putInSlot(p, InventorySlot::k_weapon_2, WeaponType::k_shotgun);
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    WeaponType const arm = WeaponType::k_grenade_sticky_explosive;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm;
    p.spawn.arm_weapon = arm;
    p.live.arm.item = armItemForWeapon(arm);
    p.live.arm.items_ready = armCapacity(k_suit, p.live.arm.item);
    return p;
}

// Each agent alternates its two guns, fires on a cycle, throws its arm grenade and swings melee,
// aiming above the other agent (a throw arcs). The second agent runs it 15 ticks ahead so the two
// grenades do not meet in the air.
PlayerInputState script(int t, Vec3Point<ExactLength> const& target) {
    PlayerInputState in;
    if (t % 40 == 20) {
        in.intents.select_slot = static_cast<std::uint8_t>(
            (t / 40) % 2 == 0 ? InventorySlot::k_weapon_2 : InventorySlot::k_weapon_1);
    }
    in.intents.fire_pressed = t % 9 == 0;
    in.controls.fire_held = t % 40 < 18;
    in.intents.throw_held = t % 60 >= 30 && t % 60 < 40;
    in.intents.melee_pressed = t % 50 == 45;
    in.controls.melee_held = in.intents.melee_pressed;
    in.controls.aim_target = target + Vec3<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    return in;
}

bool sameEvent(NetGameEvent const& a, NetGameEvent const& b) {
    return a.kind == b.kind && a.tick == b.tick && a.owner == b.owner &&
           a.projectile_id == b.projectile_id && a.weapon == b.weapon &&
           a.position.x == b.position.x && a.position.y == b.position.y &&
           a.position.z == b.position.z && a.velocity.x == b.velocity.x &&
           a.velocity.y == b.velocity.y && a.velocity.z == b.velocity.z &&
           a.attached_agent == b.attached_agent && a.attach_offset.x == b.attach_offset.x &&
           a.attach_offset.y == b.attach_offset.y && a.attach_offset.z == b.attach_offset.z;
}

TEST(GameEventsSmoke, ADuelsEventsRoundTripInLiveBatchesAtAThirdOfTheFixedSize) {
    GameMap const map = flatFloor();
    WorldState world;
    world.agents.push_back(duelist(1, -1500, WeaponType::k_disc_launcher_m));
    world.agents.push_back(duelist(2, 1500, WeaponType::k_shotgun));

    std::vector<NetGameEvent> all;
    for (int t = 0; t < 600; ++t) {
        WorldInput input;
        input.agent_inputs.resize(world.agents.size());
        for (std::size_t i = 0; i < world.agents.size(); ++i) {
            PlayerState const& other = world.agents[(i + 1) % world.agents.size()];
            PlayerInputState in = script(t + static_cast<int>(i) * 15, other.live.body.position);
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            input.agent_inputs[i] = AgentInput(in);
        }
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        std::vector<NetGameEvent> const net = toNetEvents(events);
        all.insert(all.end(), net.begin(), net.end());
        if (world.agents.size() < 2) break;
    }

    std::set<NetEventKind> kinds;
    std::set<WeaponType> fired;
    for (NetGameEvent const& e : all) {
        kinds.insert(e.kind);
        if (e.kind == NetEventKind::k_fire) fired.insert(e.weapon);
    }
    EXPECT_TRUE(fired.contains(WeaponType::k_disc_launcher_m)) << "setup: no disc fired";
    EXPECT_TRUE(fired.contains(WeaponType::k_shotgun)) << "setup: no shotgun fired";
    EXPECT_TRUE(kinds.contains(NetEventKind::k_attach)) << "setup: no grenade stuck to an agent";
    EXPECT_TRUE(kinds.contains(NetEventKind::k_melee_swing)) << "setup: no melee swing";

    std::size_t total_bytes = 0;
    std::size_t batches = 0;
    for (std::size_t begin = 0; begin < all.size(); begin += k_game_events_per_datagram) {
        std::size_t const end = std::min(all.size(), begin + k_game_events_per_datagram);
        std::vector<NetGameEvent> const batch(all.begin() + static_cast<std::ptrdiff_t>(begin),
                                              all.begin() + static_cast<std::ptrdiff_t>(end));
        std::vector<std::byte> const dg = encodeGameEvents(batch);
        total_bytes += dg.size();
        ++batches;
        std::vector<NetGameEvent> const out = decodeGameEvents(dg);
        ASSERT_EQ(out.size(), batch.size());
        for (std::size_t i = 0; i < batch.size(); ++i) {
            EXPECT_TRUE(sameEvent(out[i], batch[i])) << "event " << begin + i;
        }
    }
    ASSERT_GT(batches, 0U);
    std::size_t const fixed_bytes =
        k_fixed_event_bytes * all.size() + k_game_events_header_bytes * batches;
    EXPECT_LE(3 * total_bytes, fixed_bytes) << total_bytes << " of " << fixed_bytes;
}

}  // namespace
}  // namespace unbound
