/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/messages.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/reliable_ack.hpp"
#include "src/unbound/net/wire_time.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/sync/actions_batch.hpp"
#include "src/unbound/sync/controls_batch.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

WorldState makeWorld() {
    WorldState w;
    w.tick = tickFromNanos(70'000'000);
    PlayerState ego;
    ego.spawn.agent_id = 0;
    ego.live.body.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 5000 * mm};
    ego.live.vitals.armor = 100;
    PlayerState bot;
    bot.spawn.agent_id = 3;
    bot.live.body.position = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
    w.agents = {ego, bot};
    return w;
}

// No message type byte collides with the fragment tag, and the tag is not the zero byte.
TEST(MessagesTest, FragmentTagIsNoMessageType) {
    EXPECT_LE(toUnderlying(MessageType::k_num_messages),
              std::to_integer<std::uint8_t>(k_fragment_tag));
    EXPECT_NE(k_fragment_tag, std::byte{0});
}

TEST(MessagesTest, ServerFullFollowsTheCountAgainstTheLimit) {
    ServerInfoData info;
    info.max_players = 0;
    for (int const count : {0, 1, 255}) {
        info.player_count = static_cast<std::uint8_t>(count);
        EXPECT_FALSE(serverFull(info)) << "no limit, count " << count;
    }
    info.max_players = 8;
    info.player_count = 7;
    EXPECT_FALSE(serverFull(info));
    info.player_count = 8;
    EXPECT_TRUE(serverFull(info));
    info.player_count = 9;
    EXPECT_TRUE(serverFull(info));
}

TEST(MessagesTest, ServerFullComparesTheSumOfPlayersAndSpectatorsWithTheSumOfPlaces) {
    ServerInfoData info;
    info.max_players = 4;
    info.max_spectators = 2;
    // Which places are taken does not matter, only how many.
    for (int const players : {0, 1, 3, 4}) {
        for (int const connections : {5, 6, 7}) {
            info.player_count = static_cast<std::uint8_t>(players);
            info.spectator_count = static_cast<std::uint8_t>(connections - players);
            EXPECT_EQ(serverFull(info), connections >= 6)
                << players << " players of " << connections << " connections";
        }
    }
    // The sums do not wrap at a byte.
    info = ServerInfoData{};
    info.player_count = 200;
    info.max_players = 200;
    info.spectator_count = 99;
    info.max_spectators = 100;
    EXPECT_FALSE(serverFull(info));
    info.spectator_count = 100;
    EXPECT_TRUE(serverFull(info));
}

TEST(MessagesTest, ServerFullIsNeverTrueWithoutAPlayerLimit) {
    ServerInfoData info;
    info.max_players = 0;
    for (int const count : {0, 1, 255}) {
        for (int const places : {0, 1, 255}) {
            info.player_count = static_cast<std::uint8_t>(count);
            info.spectator_count = static_cast<std::uint8_t>(count);
            info.max_spectators = static_cast<std::uint8_t>(places);
            EXPECT_FALSE(serverFull(info)) << count << " of each, " << places << " places";
        }
    }
}

// A Welcome for a crowded world (16 agents, each with every rope pivot live, and 128
// projectiles) carries only the recipient's agent and no projectiles.
TEST(MessagesTest, AFullWelcomeFitsTheMessageBudget) {
    WorldState w = makeWorld();
    w.agents.clear();
    for (std::uint64_t i = 0; i < 16; ++i) {
        PlayerState p;
        p.spawn.agent_id = i + 1;
        p.live.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 1000 * mm, 0 * mm, 5000 * mm};
        p.live.grapple.pivot_count = k_rope_max_pivots;
        w.agents.push_back(p);
    }
    for (std::uint64_t i = 0; i < 128; ++i) {
        ProjectileState pr;
        pr.spawn.id = (std::uint64_t{1} << 32) | i;
        pr.spawn.owner = 1;
        pr.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
        pr.live.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * mm, 0 * mm, 0 * mm};
        w.projectiles.push_back(pr);
    }
    std::vector<std::byte> const dg = encodeWelcome(1, w);
    EXPECT_LE(dg.size(), k_max_message_bytes);
    WorldState const got = decodeWelcomeWorld(dg);
    ASSERT_EQ(got.agents.size(), 1U);
    EXPECT_EQ(got.agents[0].spawn.agent_id, 1U);
    EXPECT_TRUE(got.projectiles.empty());
}

// A crowded host world: 64 agents with distinct loadouts, deployables, projectiles, explosions,
// rubber patches and `flag_count` flags.
WorldState makeCrowdedWorld(std::size_t flag_count) {
    WorldState w;
    w.tick = tickFromNanos(90'000'000);
    w.next_deployable_id = 41;
    w.rules.flag_return_ns = k_flag_return_default_ns + 5 * ns;
    for (std::uint64_t i = 0; i < 64; ++i) {
        PlayerState p;
        p.spawn.agent_id = i + 1;
        p.spawn.team_id = static_cast<std::uint8_t>(1 + (i % 2));
        p.spawn.suit_type = (i % 3 == 0) ? suit::SuitType::k_heavy : suit::SuitType::k_light;
        p.spawn.loadout.weapons[0] =
            (i % 2 == 0) ? weapon::WeaponType::k_chaingun_s : weapon::WeaponType::k_disc_launcher_s;
        p.live.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 1000 * mm, 7 * mm, 5000 * mm};
        p.live.vitals.armor = static_cast<std::int32_t>(10 + i);
        p.live.grapple.pivot_count = k_rope_max_pivots;
        p.live.look.view_yaw = static_cast<std::uint16_t>(100 * i);
        w.agents.push_back(p);
    }
    for (std::uint64_t i = 0; i < 32; ++i) {
        ProjectileState pr;
        pr.spawn.id = (std::uint64_t{1} << 32) | i;
        pr.spawn.owner = 1;
        pr.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
        w.projectiles.push_back(pr);
    }
    for (std::uint64_t i = 0; i < 8; ++i) {
        DeployableState d;
        d.spawn.id = i + 1;
        d.spawn.owner = i + 1;
        d.live.center =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 500 * mm, 0 * mm, 0 * mm};
        w.deployables.push_back(d);
    }
    w.explosions.push_back(Explosion{});
    w.rubber_patches.push_back(RubberPatch{});
    w.rubber_patches.push_back(RubberPatch{});
    for (std::size_t i = 0; i < flag_count; ++i) {
        FlagState f;
        f.spawn.team_id = static_cast<std::uint8_t>(1 + (i % 2));
        f.spawn.stand =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 3000 * mm, 0 * mm, 100 * mm};
        f.live.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 3000 * mm, 50 * mm, 100 * mm};
        f.live.launches = static_cast<std::uint32_t>(i);
        w.flags.push_back(f);
    }
    return w;
}

// The Welcome's world is the recipient's own agent (loadout included), the flags and the head
// fields; nothing else of the crowded world.
TEST(MessagesTest, WelcomeWorldHoldsOnlyTheRecipientTheFlagsAndTheHeadFields) {
    WorldState host = makeCrowdedWorld(2);
    host.flags[1].spawn.team_id = 0;  // an owned zone flag
    host.flags[1].spawn.zone_index = 3;
    host.flags[1].live.owner_team = 2;
    std::uint64_t const recipient = 22;
    PlayerState const& mine = host.agents[recipient - 1];
    ASSERT_EQ(mine.spawn.agent_id, recipient);

    WorldState const got = decodeWelcomeWorld(encodeWelcome(recipient, host, 4));

    EXPECT_EQ(toNanos(got.tick), toNanos(host.tick));
    EXPECT_EQ(got.next_deployable_id, host.next_deployable_id);
    EXPECT_EQ(got.rules.flag_return_ns, host.rules.flag_return_ns);
    ASSERT_EQ(got.agents.size(), 1U);
    PlayerState const& a = got.agents[0];
    EXPECT_EQ(a.spawn.agent_id, recipient);
    EXPECT_EQ(a.spawn.team_id, mine.spawn.team_id);
    EXPECT_EQ(a.spawn.suit_type, mine.spawn.suit_type);
    EXPECT_EQ(a.spawn.loadout.weapons, mine.spawn.loadout.weapons);
    EXPECT_EQ(a.spawn.arm_weapon, mine.spawn.arm_weapon);
    EXPECT_EQ(toMillimeters(a.live.body.position.x), toMillimeters(mine.live.body.position.x));
    EXPECT_EQ(toMillimeters(a.live.body.position.y), toMillimeters(mine.live.body.position.y));
    EXPECT_EQ(toMillimeters(a.live.body.position.z), toMillimeters(mine.live.body.position.z));
    EXPECT_EQ(a.live.vitals.armor, mine.live.vitals.armor);
    EXPECT_EQ(a.live.grapple.pivot_count, mine.live.grapple.pivot_count);
    EXPECT_EQ(a.live.look.view_yaw, mine.live.look.view_yaw);

    ASSERT_EQ(got.flags.size(), host.flags.size());
    for (std::size_t i = 0; i < host.flags.size(); ++i) {
        EXPECT_EQ(got.flags[i].spawn.team_id, host.flags[i].spawn.team_id);
        EXPECT_EQ(got.flags[i].spawn.zone_index, host.flags[i].spawn.zone_index);
        EXPECT_EQ(got.flags[i].live.owner_team, host.flags[i].live.owner_team);
        EXPECT_EQ(toMillimeters(got.flags[i].spawn.stand.x),
                  toMillimeters(host.flags[i].spawn.stand.x));
        EXPECT_EQ(toMillimeters(got.flags[i].live.position.y),
                  toMillimeters(host.flags[i].live.position.y));
        EXPECT_EQ(got.flags[i].live.launches, host.flags[i].live.launches);
    }
    EXPECT_TRUE(got.projectiles.empty());
    EXPECT_TRUE(got.explosions.empty());
    EXPECT_TRUE(got.deployables.empty());
    EXPECT_TRUE(got.rubber_patches.empty());
}

TEST(MessagesTest, UnspawnedWelcomeCarriesNoAgent) {
    WorldState const host = makeCrowdedWorld(2);
    std::vector<std::byte> const dg = encodeWelcome(k_unspawned_agent_id, host);
    EXPECT_EQ(decodeWelcomeAgentId(dg), k_unspawned_agent_id);
    WorldState const got = decodeWelcomeWorld(dg);
    EXPECT_TRUE(got.agents.empty());
    EXPECT_EQ(got.flags.size(), host.flags.size());
    EXPECT_EQ(toNanos(got.tick), toNanos(host.tick));
}

constexpr std::uint32_t k_u32_top = std::numeric_limits<std::uint32_t>::max();
constexpr std::uint64_t k_u64_max = std::numeric_limits<std::uint64_t>::max();

// The longest map name a Welcome carries, in bytes (the documented cut).
constexpr std::size_t k_longest_map_name = 64;
std::string const k_widest_map_name(k_longest_map_name, 'm');

// One datagram for a crowded world with up to 4 flags (the documented bound), at the widest
// generation, epoch, seq floor and map name.
TEST(MessagesTest, WelcomeOfACrowdedWorldIsOneDatagramUpToFourFlags) {
    for (std::size_t const flags : {std::size_t{0}, std::size_t{2}, std::size_t{4}}) {
        WorldState const host = makeCrowdedWorld(flags);
        EXPECT_LE(
            encodeWelcome(64, host, k_u32_top, k_u32_top, k_u64_max, k_widest_map_name).size(),
            k_max_whole_payload_bytes)
            << flags << " flags";
    }
}

// The same with the recipient's every optional field present.
TEST(MessagesTest, WelcomeOfACrowdedWorldWithTheRecipientsOptionalFieldsIsOneDatagramAtFourFlags) {
    WorldState host = makeCrowdedWorld(4);
    PlayerState& me = host.agents[63];
    ASSERT_EQ(me.spawn.agent_id, 64U);
    me.live.vitals.last_damage = tickFromNanos(80'000'000);
    me.live.slots.switched_at = tickFromNanos(70'000'000);
    me.live.melee.deployed_at = tickFromNanos(60'000'000);
    me.live.look.aim_target =
        Vec3Point<ExactLength>{-k_max_wire_coordinate_mm * mm, k_max_wire_coordinate_mm * mm,
                               -k_max_wire_coordinate_mm * mm};
    me.live.look.laser_mark = k_u64_max;
    std::vector<std::byte> const dg =
        encodeWelcome(64, host, k_u32_top, k_u32_top, k_u64_max, k_widest_map_name);
    EXPECT_LE(dg.size(), k_max_whole_payload_bytes);
    WorldState const got = decodeWelcomeWorld(dg);
    ASSERT_EQ(got.agents.size(), 1U);
    EXPECT_TRUE(got.agents[0].live.look.aim_target.has_value()) << "the fields are carried";
    EXPECT_TRUE(got.agents[0].live.look.laser_mark.has_value());
}

TEST(MessagesTest, WelcomeCarriesItsActionSeqFloorBesideTheOtherFields) {
    WorldState const host = makeCrowdedWorld(2);
    for (std::uint64_t const floor : {std::uint64_t{1}, std::uint64_t{127}, std::uint64_t{128},
                                      std::uint64_t{1} << 21, k_u64_max}) {
        SCOPED_TRACE(floor);
        std::vector<std::byte> const dg = encodeWelcome(22, host, 0xA1B2C3D4U, 0x0F1E2D3CU, floor);
        EXPECT_EQ(decodeWelcomeActionSeqFloor(dg), floor);
        EXPECT_EQ(decodeWelcomeAgentId(dg), 22U);
        EXPECT_EQ(decodeWelcomeMapGeneration(dg), 0xA1B2C3D4U);
        EXPECT_EQ(decodeWelcomeStreamEpoch(dg), 0x0F1E2D3CU);
        WorldState const got = decodeWelcomeWorld(dg);
        EXPECT_EQ(serializeWorldState(got),
                  serializeWorldState(decodeWelcomeWorld(encodeWelcome(22, host, 4, 5))))
            << "the world reads the same whatever the floor";
    }
}

TEST(MessagesTest, AWelcomesDefaultActionSeqFloorIsOne) {
    EXPECT_EQ(decodeWelcomeActionSeqFloor(encodeWelcome(3, makeWorld())), 1U);
    EXPECT_EQ(decodeWelcomeActionSeqFloor(encodeWelcome(3, makeWorld(), 6, 7)), 1U);
}

TEST(MessagesTest, AWelcomeCutInsideTheFloorIsRejected) {
    std::vector<std::byte> const dg = encodeWelcome(3, makeWorld(), 1, 2, k_u64_max);
    // type, agent id, generation, epoch, then the 10-byte floor varint.
    std::size_t const floor_at = 1 + 8 + 4 + 4;
    for (std::size_t len : {floor_at, floor_at + 1, floor_at + 9}) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len));
        EXPECT_THROW((void)decodeWelcomeActionSeqFloor(cut), std::runtime_error) << len;
    }
    EXPECT_THROW((void)decodeWelcomeActionSeqFloor(encodeInputs({})), std::runtime_error)
        << "another type";
}

// Where a Welcome's map name starts: behind the type, agent id, generation, epoch and the floor.
std::size_t welcomeNameAt(std::uint64_t floor) {
    std::vector<std::byte> varint;
    appendVarint(varint, floor);
    return 1 + 8 + 4 + 4 + varint.size();
}

TEST(MessagesTest, AWelcomesMapNameRoundTripsCutToItsLongest) {
    WorldState const world = makeWorld();
    for (std::string const& name :
         {std::string{}, std::string{"maps/ubd_cave.map.ubd"}, k_widest_map_name}) {
        EXPECT_EQ(decodeWelcomeMapName(encodeWelcome(3, world, 1, 2, 300, name)), name);
    }
    std::string const too_long = std::string(k_longest_map_name - 1, 'a') + "bc";
    EXPECT_EQ(decodeWelcomeMapName(encodeWelcome(3, world, 1, 2, 300, too_long)),
              too_long.substr(0, k_longest_map_name));
    EXPECT_EQ(decodeWelcomeMapName(encodeWelcome(3, world)), "") << "the default names no map";
}

TEST(MessagesTest, TheRestOfAWelcomeReadsTheSameWhateverItsMapName) {
    WorldState const host = makeCrowdedWorld(2);
    std::vector<std::byte> const nameless_world =
        serializeWorldState(decodeWelcomeWorld(encodeWelcome(22, host)));
    for (std::string const& name : {std::string{}, std::string{"flat"}, k_widest_map_name}) {
        SCOPED_TRACE(name);
        std::vector<std::byte> const dg =
            encodeWelcome(22, host, 0xA1B2C3D4U, 0x0F1E2D3CU, 300, name);
        EXPECT_EQ(decodeWelcomeAgentId(dg), 22U);
        EXPECT_EQ(decodeWelcomeMapGeneration(dg), 0xA1B2C3D4U);
        EXPECT_EQ(decodeWelcomeStreamEpoch(dg), 0x0F1E2D3CU);
        EXPECT_EQ(decodeWelcomeActionSeqFloor(dg), 300U);
        EXPECT_EQ(serializeWorldState(decodeWelcomeWorld(dg)), nameless_world);
    }
}

TEST(MessagesTest, AWelcomeCutInsideItsMapNameIsRejected) {
    std::string const name = "maps/ubd_cave.map.ubd";
    std::vector<std::byte> const dg = encodeWelcome(3, makeWorld(), 1, 2, 300, name);
    // The length byte, then the name.
    for (std::size_t kept = 0; kept <= name.size(); ++kept) {
        std::vector<std::byte> const cut(
            dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(welcomeNameAt(300) + kept));
        EXPECT_THROW((void)decodeWelcomeMapName(cut), std::runtime_error) << kept;
        EXPECT_THROW((void)decodeWelcomeWorld(cut), std::runtime_error) << kept;
    }
}

TEST(MessagesTest, AWelcomeWithATooLongMapNameLengthIsRejected) {
    std::vector<std::byte> dg = encodeWelcome(3, makeWorld(), 1, 2, 300, k_widest_map_name);
    ASSERT_EQ(dg[welcomeNameAt(300)], static_cast<std::byte>(k_longest_map_name));
    dg[welcomeNameAt(300)] = static_cast<std::byte>(k_longest_map_name + 1);
    EXPECT_THROW((void)decodeWelcomeMapName(dg), std::runtime_error);
    EXPECT_THROW((void)decodeWelcomeWorld(dg), std::runtime_error);
}

TEST(MessagesTest, AWelcomeWithAMalformedFloorHasNoMapNameAndNoWorld) {
    std::vector<std::byte> dg = encodeWelcome(3, makeWorld(), 1, 2, k_u64_max, "flat");
    // Every byte of the floor says that another one follows.
    std::fill(dg.begin() + 1 + 8 + 4 + 4,
              dg.begin() + static_cast<std::ptrdiff_t>(welcomeNameAt(k_u64_max)), std::byte{0xFF});
    EXPECT_THROW((void)decodeWelcomeMapName(dg), std::runtime_error);
    EXPECT_THROW((void)decodeWelcomeWorld(dg), std::runtime_error);
}

TEST(MessagesTest, OnlyAWelcomeHasAWelcomesMapName) {
    EXPECT_THROW((void)decodeWelcomeMapName(encodeHello()), std::runtime_error);
    EXPECT_THROW((void)decodeWelcomeMapName(encodeInputs({})), std::runtime_error);
}

TEST(MessagesTest, HelloTypeRoundTrips) {
    std::vector<std::byte> const dg = encodeHello();
    EXPECT_EQ(messageType(dg), MessageType::k_hello);
}

TEST(MessagesTest, WelcomeCarriesAgentIdAndWorld) {
    WorldState const world = makeWorld();
    std::vector<std::byte> const dg = encodeWelcome(3, world);

    EXPECT_EQ(messageType(dg), MessageType::k_welcome);
    EXPECT_EQ(decodeWelcomeAgentId(dg), 3U);

    WorldState const got = decodeWelcomeWorld(dg);
    EXPECT_EQ(toNanos(got.tick), toNanos(world.tick));
    ASSERT_EQ(got.agents.size(), 1U);
    EXPECT_EQ(got.agents[0].spawn.agent_id, 3U);
    EXPECT_EQ(toMillimeters(got.agents[0].live.body.position.x),
              toMillimeters(world.agents[1].live.body.position.x));
}

TEST(MessagesTest, InputRoundTrips) {
    PlayerControls in;
    in.tick = tickFromNanos(50'000'000);
    in.move_right = true;
    in.thrust_z = -1;
    in.view_pitch = -1200;

    PlayerControls in2;
    in2.tick = tickFromNanos(60'000'000);
    in2.jet_held = true;
    std::vector<std::byte> const dg = encodeInputs({in, in2});
    EXPECT_EQ(messageType(dg), MessageType::k_inputs);
    std::vector<PlayerControls> const got = decodeInputs(dg);
    ASSERT_EQ(got.size(), 2U);
    EXPECT_EQ(got[0].move_right, in.move_right);
    EXPECT_EQ(got[0].thrust_z, in.thrust_z);
    EXPECT_EQ(got[0].view_pitch, in.view_pitch);
    EXPECT_EQ(toNanos(got[1].tick), toNanos(in2.tick));
    EXPECT_EQ(got[1].jet_held, in2.jet_held);
}

std::vector<PlayerControls> sampleControls() {
    PlayerControls a;
    a.tick = tickFromNanos(70'000'000);
    a.fire_held = true;
    a.view_yaw = 65000;
    a.aim_target = Vec3Point<ExactLength>{1000 * mm, -2000 * mm, 3000 * mm};
    PlayerControls b = a;
    b.tick = tickFromNanos(90'000'000);
    b.thrust_z = 1;
    b.aim_target.reset();
    return {a, b};
}

// The acks of a k_inputs datagram as its documented layout spells them: the ack unit, then the
// snapshot tick as a count of physics ticks plus one, 0 for none.
std::vector<std::byte> ackBytes(UplinkAcks const& acks) {
    std::vector<std::byte> out;
    appendReliableAck(out, acks.reliable);
    appendVarint(out, acks.snapshot_tick_ns ? 1 + static_cast<std::uint64_t>(
                                                      *acks.snapshot_tick_ns / k_physics_tick_ns)
                                            : 0);
    return out;
}

// Acks that take the most bytes the format allows.
UplinkAcks largestAcks() {
    constexpr std::int64_t k_last_tick =
        std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns;
    return {.reliable = {.epoch = ~std::uint32_t{0},
                         .ack = ~std::uint64_t{0},
                         .received_mask = ~std::uint32_t{0}},
            .snapshot_tick_ns = k_last_tick * k_physics_tick_ns};
}

// Where the length of the controls batch starts in encodeInputs(controls) (default acks).
std::size_t controlsLengthAt() { return 1 + ackBytes({}).size(); }

TEST(MessagesTest, InputsAreTheTypeByteTheAcksTheSizedControlsBatchThenTheActionPart) {
    for (std::vector<PlayerControls> const& controls :
         {std::vector<PlayerControls>{}, sampleControls()}) {
        for (UplinkAcks const& acks :
             {UplinkAcks{}, UplinkAcks{.snapshot_tick_ns = 0}, largestAcks()}) {
            std::vector<std::byte> const dg = encodeInputs(controls, {}, 0, acks);
            ASSERT_FALSE(dg.empty());
            EXPECT_EQ(messageType(dg), MessageType::k_inputs);
            std::vector<std::byte> const batch = encodeControlsBatch(controls);
            std::vector<std::byte> want = ackBytes(acks);
            appendVarint(want, batch.size());
            want.insert(want.end(), batch.begin(), batch.end());
            std::vector<std::byte> const action_part = encodeActionsBatch({}, 0);
            want.insert(want.end(), action_part.begin(), action_part.end());
            EXPECT_EQ(std::vector<std::byte>(dg.begin() + 1, dg.end()), want);
        }
    }
}

TEST(MessagesTest, InputsWithAWrongTypeByteAreRejected) {
    std::vector<std::byte> dg = encodeInputs(sampleControls());
    dg[0] = encodeHello()[0];
    EXPECT_THROW((void)decodeInputs(dg), std::runtime_error);
}

TEST(MessagesTest, InputsWithAPayloadTheBatchDecoderRejectsAreRejected) {
    std::vector<std::byte> const good = encodeInputs(sampleControls());
    std::vector<std::byte> trailing = good;
    trailing.push_back(std::byte{0});
    EXPECT_THROW((void)decodeInputs(trailing), std::runtime_error);
    std::vector<std::byte> cut(good.begin(), good.end() - 1);
    EXPECT_THROW((void)decodeInputs(cut), std::runtime_error);
    std::vector<std::byte> overlong = good;
    overlong[controlsLengthAt()] = std::byte{0x7F};
    EXPECT_THROW((void)decodeInputs(overlong), std::runtime_error);
    std::vector<std::byte> type_only(good.begin(), good.begin() + 1);
    EXPECT_THROW((void)decodeInputs(type_only), std::runtime_error);
}

// --- k_inputs with an action part ---------------------------------------------------------------

AgentAction inputsAction(ActionKind kind, std::int64_t tick_count, std::uint64_t seq) {
    AgentAction a;
    a.kind = kind;
    a.tick = tickFromNanos(tick_count * 10'000'000);
    a.seq = seq;
    return a;
}

// A fire whose fields take the most bytes the wire allows: far-apart coordinates, a pid far from
// its predecessor's and a seq far from its predecessor's.
AgentAction wideFire(std::int64_t tick_count, std::uint64_t seq, std::uint64_t pid) {
    AgentAction a = inputsAction(ActionKind::k_fire, tick_count, seq);
    a.slot = 1;
    a.first_projectile_id = pid;
    std::int64_t const w = k_max_wire_coordinate_mm;
    a.basis.origin = Vec3Point<ExactLength>{w * mm, -w * mm, w * mm};
    a.basis.aim_target = Vec3Point<ExactLength>{-w * mm, w * mm, -w * mm};
    std::int64_t const v = k_max_wire_speed_mm_s;
    a.basis.shooter_velocity = Vec3<ExactSpeed>{-v * mm / s, v * mm / s, -v * mm / s};
    a.basis.yaw = 65535;
    a.basis.pitch = -16384;
    a.thrust = {1, -1, 1};
    return a;
}

void expectSameActions(std::vector<AgentAction> const& got, std::span<AgentAction const> want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(got[i].kind, want[i].kind);
        EXPECT_EQ(toNanos(got[i].tick), toNanos(want[i].tick));
        EXPECT_EQ(got[i].seq, want[i].seq);
        EXPECT_EQ(got[i].slot, want[i].slot);
        EXPECT_EQ(got[i].first_projectile_id, want[i].first_projectile_id);
        EXPECT_EQ(got[i].basis.yaw, want[i].basis.yaw);
        EXPECT_EQ(got[i].basis.pitch, want[i].basis.pitch);
        EXPECT_EQ(toMillimeters(got[i].basis.origin.x), toMillimeters(want[i].basis.origin.x));
        EXPECT_EQ(toMillimeters(got[i].basis.aim_target.z),
                  toMillimeters(want[i].basis.aim_target.z));
        EXPECT_EQ(got[i].thrust, want[i].thrust);
    }
}

void expectSameControls(std::vector<PlayerControls> const& got,
                        std::vector<PlayerControls> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        EXPECT_EQ(toNanos(got[i].tick), toNanos(want[i].tick));
        EXPECT_EQ(got[i].fire_held, want[i].fire_held);
        EXPECT_EQ(got[i].thrust_z, want[i].thrust_z);
        EXPECT_EQ(got[i].view_yaw, want[i].view_yaw);
        EXPECT_EQ(got[i].aim_target.has_value(), want[i].aim_target.has_value());
    }
}

// The datagram encodeInputs would build if it carried exactly `carried` (the documented layout).
std::size_t inputsSize(std::vector<PlayerControls> const& controls,
                       std::span<AgentAction const> carried, std::uint32_t generation,
                       UplinkAcks const& acks = {}) {
    std::vector<std::byte> const batch = encodeControlsBatch(controls);
    std::vector<std::byte> c;
    appendVarint(c, batch.size());
    return 1 + ackBytes(acks).size() + c.size() + batch.size() +
           encodeActionsBatch(carried, generation).size();
}

// Eight controls whose every field differs from its predecessor's.
std::vector<PlayerControls> wideControls() {
    std::vector<PlayerControls> out;
    for (int i = 0; i < 8; ++i) {
        PlayerControls c;
        c.tick = tickFromNanos((i % 2 == 0 ? 3'000'000 : 9) * std::int64_t{10'000'000});
        c.fire_held = c.jet_held = c.move_left = (i % 2 == 0);
        c.thrust_z = static_cast<std::int8_t>(i % 2 == 0 ? 1 : -1);
        c.view_yaw = static_cast<std::uint16_t>(i % 2 == 0 ? 0 : 32768);
        c.view_pitch = static_cast<std::int16_t>(i % 2 == 0 ? 16384 : -16384);
        std::int64_t const w = (i % 2 == 0 ? 1 : -1) * k_max_wire_coordinate_mm;
        c.aim_target = Vec3Point<ExactLength>{w * mm, -w * mm, w * mm};
        out.push_back(c);
    }
    return out;
}

TEST(MessagesTest, InputsMessageRoundTripsControlsGenerationAndActions) {
    std::vector<PlayerControls> const controls = sampleControls();
    AgentAction jump = inputsAction(ActionKind::k_jump, 8, 41);
    jump.thrust = {0, 0, 1};
    std::vector<AgentAction> const actions{jump, wideFire(8, 42, 900), wideFire(9, 50, 901)};
    std::vector<std::byte> const dg = encodeInputs(controls, actions, 0xDEADBEEFU);
    InputsMessage const got = decodeInputsMessage(dg);
    expectSameControls(got.controls, controls);
    EXPECT_EQ(got.map_generation, 0xDEADBEEFU);
    expectSameActions(got.actions, actions);
    expectSameControls(decodeInputs(dg), controls);
}

TEST(MessagesTest, InputsWithoutActionsDecodeToNoActionsAndTheDefaultsToGenerationZero) {
    InputsMessage const with_gen = decodeInputsMessage(encodeInputs(sampleControls(), {}, 12));
    EXPECT_TRUE(with_gen.actions.empty());
    EXPECT_EQ(with_gen.map_generation, 12U);
    InputsMessage const defaults = decodeInputsMessage(encodeInputs(sampleControls()));
    EXPECT_TRUE(defaults.actions.empty());
    EXPECT_EQ(defaults.map_generation, 0U);
    expectSameControls(defaults.controls, sampleControls());
}

// Runs of `per_run` wide fires on consecutive ticks, seqs and pids far apart.
std::vector<AgentAction> wideRuns(int runs, int per_run) {
    std::vector<AgentAction> out;
    std::uint64_t seq = 1;
    for (int r = 0; r < runs; ++r) {
        for (int i = 0; i < per_run; ++i) {
            std::uint64_t const pid = (out.size() % 2 == 0) ? 1 : ~std::uint64_t{0} - out.size();
            out.push_back(wideFire(100 + r, seq, pid));
            seq += std::uint64_t{1} << 40;
        }
    }
    return out;
}

TEST(MessagesTest, InputsCarryTheLongestPrefixOfWholeRunsWithinTheBudget) {
    std::vector<PlayerControls> const controls = wideControls();
    for (auto const& [per_run, acks] :
         {std::pair{1, UplinkAcks{}}, std::pair{3, UplinkAcks{}}, std::pair{7, UplinkAcks{}},
          std::pair{1, largestAcks()}, std::pair{3, largestAcks()}}) {
        SCOPED_TRACE(per_run);
        std::vector<AgentAction> const actions = wideRuns(60, per_run);
        std::vector<std::byte> const dg = encodeInputs(controls, actions, 5, acks);
        InputsMessage const got = decodeInputsMessage(dg);
        std::size_t const n = got.actions.size();
        ASSERT_GT(n, std::size_t{0});
        ASSERT_LT(n, actions.size()) << "test setup: the runs exceed the budget";
        ASSERT_EQ(n % static_cast<std::size_t>(per_run), 0U) << "whole runs only";
        expectSameActions(got.actions, std::span<AgentAction const>(actions).first(n));
        EXPECT_EQ(got.map_generation, 5U);
        EXPECT_EQ(got.acks, acks);
        if (n > static_cast<std::size_t>(per_run)) {
            EXPECT_LE(dg.size(), k_max_whole_payload_bytes);
        }
        std::span<AgentAction const> const longer =
            std::span<AgentAction const>(actions).first(n + static_cast<std::size_t>(per_run));
        EXPECT_TRUE(inputsSize(controls, longer, 5, acks) > k_max_whole_payload_bytes ||
                    longer.size() > k_max_actions_per_inputs)
            << "the next run would have fit";
    }
}

TEST(MessagesTest, InputsCarryTheFirstRunWholeEvenPastTheBudget) {
    std::vector<PlayerControls> const controls = wideControls();
    std::vector<AgentAction> const actions =
        wideRuns(3, static_cast<int>(k_max_actions_per_message));
    std::span<AgentAction const> const first =
        std::span<AgentAction const>(actions).first(k_max_actions_per_message);
    ASSERT_GT(inputsSize(controls, first, 0), k_max_whole_payload_bytes)
        << "test setup: the first run alone exceeds the budget";
    std::vector<std::byte> const dg = encodeInputs(controls, actions);
    EXPECT_GT(dg.size(), k_max_whole_payload_bytes);
    InputsMessage const got = decodeInputsMessage(dg);
    expectSameActions(got.actions, first);
    expectSameControls(got.controls, controls);
}

TEST(MessagesTest, InputsWithTheControlsLengthPastTheEndAreRejected) {
    std::vector<std::byte> const good = encodeInputs(sampleControls());
    std::vector<std::byte> const batch = encodeControlsBatch(sampleControls());
    ASSERT_LT(batch.size(), std::size_t{127}) << "test setup: c is one byte";
    EXPECT_NO_THROW((void)decodeInputsMessage(good));
    std::vector<std::byte> bad = good;
    bad[controlsLengthAt()] = static_cast<std::byte>(good.size());  // c beyond the bytes left
    EXPECT_THROW((void)decodeInputsMessage(bad), std::runtime_error);
}

TEST(MessagesTest, InputsWhoseControlsBatchTheCodecRejectsAreRejected) {
    std::vector<std::byte> const good = encodeInputs(sampleControls(), {}, 3);
    EXPECT_NO_THROW((void)decodeInputsMessage(good));
    // Behind the length: n, then the first entry's flags; set a reserved flag bit there.
    std::vector<std::byte> bad = good;
    bad[controlsLengthAt() + 2] |= std::byte{0x80};
    EXPECT_THROW((void)decodeInputsMessage(bad), std::runtime_error);
    EXPECT_THROW((void)decodeInputs(bad), std::runtime_error);
}

TEST(MessagesTest, InputsWithAValidControlsBatchAndAMalformedActionPartAreRejected) {
    std::vector<AgentAction> const one{inputsAction(ActionKind::k_jump, 3, 1)};
    std::vector<std::byte> const good = encodeInputs(sampleControls(), one, 2);
    EXPECT_NO_THROW((void)decodeInputsMessage(good));
    std::size_t const action_at = good.size() - encodeActionsBatch(one, 2).size();
    // The action part: generation 2, n 1, then the entry's kind byte.
    std::vector<std::byte> bad_kind = good;
    bad_kind[action_at + 2] = static_cast<std::byte>(k_action_kind_count);
    EXPECT_THROW((void)decodeInputsMessage(bad_kind), std::runtime_error);
    EXPECT_THROW((void)decodeInputs(bad_kind), std::runtime_error) << "the whole datagram";
    std::vector<std::byte> no_part(good.begin(),
                                   good.begin() + static_cast<std::ptrdiff_t>(action_at));
    EXPECT_THROW((void)decodeInputsMessage(no_part), std::runtime_error);
}

// --- the acks of a k_inputs ---------------------------------------------------------------------

TEST(MessagesTest, InputsRoundTripEveryClassOfAcks) {
    std::vector<UplinkAcks> cases{UplinkAcks{}, largestAcks()};
    for (std::uint32_t epoch : {0U, ~0U}) cases.push_back({.reliable = {.epoch = epoch}});
    for (std::uint64_t ack :
         {std::uint64_t{0}, std::uint64_t{127}, std::uint64_t{128}, ~std::uint64_t{0}}) {
        cases.push_back({.reliable = {.ack = ack}});
    }
    for (std::uint32_t mask : {0U, 1U, ~0U}) cases.push_back({.reliable = {.received_mask = mask}});
    for (std::int64_t tick_ns :
         {std::int64_t{0}, k_physics_tick_ns, *largestAcks().snapshot_tick_ns}) {
        cases.push_back({.snapshot_tick_ns = tick_ns});
    }
    std::vector<AgentAction> const actions{inputsAction(ActionKind::k_jump, 8, 41)};
    for (std::size_t i = 0; i < cases.size(); ++i) {
        SCOPED_TRACE(i);
        for (bool const with_controls : {false, true}) {
            for (bool const with_actions : {false, true}) {
                std::vector<PlayerControls> const controls =
                    with_controls ? sampleControls() : std::vector<PlayerControls>{};
                std::span<AgentAction const> const sent =
                    with_actions ? std::span<AgentAction const>(actions)
                                 : std::span<AgentAction const>{};
                InputsMessage const got =
                    decodeInputsMessage(encodeInputs(controls, sent, 9, cases[i]));
                EXPECT_EQ(got.acks, cases[i]);
                EXPECT_EQ(got.map_generation, 9U);
                expectSameControls(got.controls, controls);
                expectSameActions(got.actions, sent);
            }
        }
    }
}

TEST(MessagesTest, NoSnapshotTickAndTickZeroAreToldApart) {
    EXPECT_FALSE(decodeInputsMessage(encodeInputs({})).acks.snapshot_tick_ns.has_value());
    EXPECT_EQ(
        decodeInputsMessage(encodeInputs({}, {}, 0, {.snapshot_tick_ns = 0})).acks.snapshot_tick_ns,
        std::optional<std::int64_t>{0});
}

TEST(MessagesTest, TheAcksOfAnInputsTakeAtMostTheirBound) {
    std::size_t const without_acks = inputsSize({}, {}, 0) - ackBytes({}).size();
    for (UplinkAcks const& acks : {UplinkAcks{}, largestAcks()}) {
        EXPECT_LE(encodeInputs({}, {}, 0, acks).size() - without_acks, k_uplink_acks_max_bytes);
    }
}

TEST(MessagesTest, EveryProperPrefixOfAnInputsAndATrailingByteAreRejected) {
    std::vector<AgentAction> const actions{inputsAction(ActionKind::k_jump, 8, 41)};
    std::vector<std::byte> dg = encodeInputs(sampleControls(), actions, 9, largestAcks());
    ASSERT_NO_THROW((void)decodeInputsMessage(dg));
    for (std::size_t n = 1; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeInputsMessage(cut), std::runtime_error) << n << " bytes";
    }
    dg.push_back(std::byte{0});
    EXPECT_THROW((void)decodeInputsMessage(dg), std::runtime_error);
}

// A k_inputs without controls and actions whose three ack varints are the given bytes.
std::vector<std::byte> inputsWithAckVarints(std::vector<std::byte> const& ack,
                                            std::vector<std::byte> const& mask,
                                            std::vector<std::byte> const& snapshot) {
    std::vector<std::byte> const plain = encodeInputs({});
    std::vector<std::byte> dg(plain.begin(), plain.begin() + 5);  // the type byte and the epoch
    for (std::vector<std::byte> const* field : {&ack, &mask, &snapshot}) {
        dg.insert(dg.end(), field->begin(), field->end());
    }
    dg.insert(dg.end(), plain.begin() + static_cast<std::ptrdiff_t>(controlsLengthAt()),
              plain.end());
    return dg;
}

std::vector<std::byte> varintBytes(std::uint64_t v) {
    std::vector<std::byte> out;
    appendVarint(out, v);
    return out;
}

TEST(MessagesTest, InputsWithAMalformedAckVarintAreRejected) {
    std::vector<std::byte> const zero = varintBytes(0);
    std::vector<std::byte> overlong(k_max_varint_bytes, std::byte{0x80});
    overlong.push_back(std::byte{0});
    ASSERT_NO_THROW((void)decodeInputsMessage(inputsWithAckVarints(zero, zero, zero)));
    EXPECT_THROW((void)decodeInputsMessage(inputsWithAckVarints(overlong, zero, zero)),
                 std::runtime_error);
    EXPECT_THROW((void)decodeInputsMessage(inputsWithAckVarints(zero, overlong, zero)),
                 std::runtime_error);
    EXPECT_THROW((void)decodeInputsMessage(inputsWithAckVarints(zero, zero, overlong)),
                 std::runtime_error);
}

TEST(MessagesTest, InputsWithAnAckFieldPastItsRangeAreRejected) {
    std::vector<std::byte> const zero = varintBytes(0);
    std::uint64_t const widest_mask = ~std::uint32_t{0};
    EXPECT_NO_THROW(
        (void)decodeInputsMessage(inputsWithAckVarints(zero, varintBytes(widest_mask), zero)));
    EXPECT_THROW(
        (void)decodeInputsMessage(inputsWithAckVarints(zero, varintBytes(widest_mask + 1), zero)),
        std::runtime_error);

    std::uint64_t const last =
        1 +
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns);
    EXPECT_NO_THROW((void)decodeInputsMessage(inputsWithAckVarints(zero, zero, varintBytes(last))));
    for (std::uint64_t s : {last + 1, ~std::uint64_t{0}}) {
        EXPECT_THROW((void)decodeInputsMessage(inputsWithAckVarints(zero, zero, varintBytes(s))),
                     std::runtime_error)
            << s;
    }
}

TEST(MessagesTest, InputsMessageWithAWrongTypeByteIsRejected) {
    std::vector<std::byte> dg = encodeInputs(sampleControls());
    dg[0] = encodeHello()[0];
    EXPECT_THROW((void)decodeInputsMessage(dg), std::runtime_error);
}

TEST(MessagesTest, SnapshotRoundTrips) {
    WorldState const world = makeWorld();
    std::vector<std::byte> const dg = encodeSnapshot(world);
    EXPECT_EQ(messageType(dg), MessageType::k_snapshot);
    WorldState const got = decodeSnapshot(dg);
    EXPECT_EQ(got.agents.size(), world.agents.size());
    EXPECT_EQ(toNanos(got.tick), toNanos(world.tick));
}

/// \brief Three agents with owner-only fields set (prev_position away from position, drains, an
///   aim target), so the per-viewer forms differ.
WorldState perViewerWorld() {
    WorldState w;
    w.tick = tickFromNanos(250'000'000);
    for (std::uint64_t id = 1; id <= 3; ++id) {
        PlayerState p;
        p.spawn.agent_id = id;
        p.live.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(id) * 1000 * mm, 0 * mm, 4000 * mm};
        p.live.body.prev_position = Vec3Point<ExactLength>{
            static_cast<std::int64_t>(id) * 1000 * mm - 30 * mm, 0 * mm, 3990 * mm};
        p.live.body.ski_lock_drain_millis = 200;
        p.live.body.jet_drain_millis = 500;
        p.live.look.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
        w.agents.push_back(p);
    }
    return w;
}

TEST(MessagesTest, PerViewerSnapshotDecodesAsTheViewedWorldWithItsOwner) {
    WorldState const s = perViewerWorld();
    for (SnapshotSections const m :
         {SnapshotSections::k_full,
          SnapshotSections::k_agents_only | SnapshotSections::k_deployables}) {
        SnapshotSections const pv = m | SnapshotSections::k_per_viewer;
        std::vector<std::byte> const dg =
            encodeSerializedSnapshot(serializeWorldState(s, pv, nullptr, 2), 9);
        SnapshotSections sections = SnapshotSections::k_agents_only;
        std::optional<std::uint64_t> owner;
        WorldState const got = decodeSnapshot(dg, &sections, &owner);
        EXPECT_EQ(sections, pv);
        EXPECT_EQ(owner, std::optional<std::uint64_t>{2});
        EXPECT_EQ(serializeWorldState(got, m), serializeWorldState(viewedBy(s, 2), m));
    }
}

TEST(MessagesTest, SnapshotWithoutPerViewerReportsNoOwner) {
    WorldState const s = perViewerWorld();
    std::optional<std::uint64_t> owner = 2;
    (void)decodeSnapshot(encodeSnapshot(s, SnapshotSections::k_full), nullptr, &owner);
    EXPECT_EQ(owner, std::nullopt);
}

TEST(MessagesTest, SpawnRequestRoundTrips) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    std::vector<std::byte> const dg = encodeSpawnRequest(SpawnRequestData{loadout, 3000, -1500});
    EXPECT_EQ(messageType(dg), MessageType::k_spawn_request);
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(got.loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(got.loadout.weapons, loadout.weapons);
    EXPECT_EQ(got.x_mm, 3000);
    EXPECT_EQ(got.y_mm, -1500);
    EXPECT_EQ(got.dir_x_milli, 1000);
    EXPECT_EQ(got.dir_y_milli, 0);
    EXPECT_FALSE(got.reserve_only);
}

// The drag heading and the M-while-alive reserve-only flag
// ride the same request.
TEST(MessagesTest, SpawnRequestRoundTripsDirectionAndReserveOnly) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    SpawnRequestData request{loadout, -2000, 4500};
    request.dir_x_milli = -707;
    request.dir_y_milli = 707;
    request.reserve_only = true;
    std::vector<std::byte> const dg = encodeSpawnRequest(request);
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(got.x_mm, -2000);
    EXPECT_EQ(got.y_mm, 4500);
    EXPECT_EQ(got.dir_x_milli, -707);
    EXPECT_EQ(got.dir_y_milli, 707);
    EXPECT_TRUE(got.reserve_only);
}

// hold_until_release rides the request, both values, and defaults to false.
TEST(MessagesTest, SpawnRequestRoundTripsHoldUntilRelease) {
    EXPECT_FALSE(SpawnRequestData{}.hold_until_release);
    for (bool const hold : {false, true}) {
        SpawnRequestData request{defaultLoadout(suit::SuitType::k_medium), 100, 200};
        request.reserve_only = !hold;
        request.hold_until_release = hold;
        SpawnRequestData const got = decodeSpawnRequest(encodeSpawnRequest(request));
        EXPECT_EQ(got.hold_until_release, hold);
        EXPECT_EQ(got.reserve_only, !hold);
        EXPECT_EQ(got.x_mm, 100);
        EXPECT_EQ(got.y_mm, 200);
    }
}

// The hold_until_release byte (the layout's last) is 0 or 1; anything else throws,
// and so does a datagram cut short of it.
TEST(MessagesTest, SpawnRequestDecodeRejectsABadHoldByteAndAShortDatagram) {
    std::vector<std::byte> const good =
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0});
    std::vector<std::byte> bad = good;
    bad.back() = std::byte{2};
    EXPECT_THROW((void)decodeSpawnRequest(bad), std::runtime_error);
    bad.back() = std::byte{0xff};
    EXPECT_THROW((void)decodeSpawnRequest(bad), std::runtime_error);
    std::vector<std::byte> short_one = good;
    short_one.pop_back();
    EXPECT_THROW((void)decodeSpawnRequest(short_one), std::runtime_error);
}

// The spawn point is a decoded wire coordinate: +-k_max_wire_coordinate_mm decodes, one past
// it on either axis throws.
TEST(MessagesTest, SpawnRequestDecodeBoundsTheCoordinates) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    std::int64_t const k_max = k_max_wire_coordinate_mm;
    SpawnRequestData const edge =
        decodeSpawnRequest(encodeSpawnRequest(SpawnRequestData{loadout, k_max, -k_max}));
    EXPECT_EQ(edge.x_mm, k_max);
    EXPECT_EQ(edge.y_mm, -k_max);
    EXPECT_THROW(
        (void)decodeSpawnRequest(encodeSpawnRequest(SpawnRequestData{loadout, k_max + 1, 0})),
        std::runtime_error);
    EXPECT_THROW(
        (void)decodeSpawnRequest(encodeSpawnRequest(SpawnRequestData{loadout, 0, -k_max - 1})),
        std::runtime_error);
}

// Loadout::grenade rides the same SpawnRequestData
// payload -- a non-default chassis/payload must survive the round trip too.
TEST(MessagesTest, SpawnRequestRoundTripsTheGrenadeChassisAndPayload) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky,
                                               weapon::PayloadType::k_impulse));
    std::vector<std::byte> const dg = encodeSpawnRequest(SpawnRequestData{loadout, 0, 0});
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(weapon::behavior(armWeapon(got.loadout)), weapon::ImpactBehavior::k_sticky);
    EXPECT_EQ(weapon::payload(armWeapon(got.loadout)), weapon::PayloadType::k_impulse);
}

// Loadout::arm_item rides the same SpawnRequestData payload.
TEST(MessagesTest, SpawnRequestRoundTripsTheArmItem) {
    Loadout loadout =
        defaultLoadout(suit::SuitType::k_heavy);  // >= 5 grenade slots -- protector-eligible
    setArmItem(loadout, ArmItem::k_protector_turret);
    std::vector<std::byte> const dg = encodeSpawnRequest(SpawnRequestData{loadout, 0, 0});
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(armItem(got.loadout), ArmItem::k_protector_turret);
}

// The sixth (arm) weapon byte rides the same six-weapon SpawnRequestData
// payload as the other five -- a railgun in InventorySlot::k_arm with arm_item == k_weapon.
TEST(MessagesTest, SpawnRequestRoundTripsTheArmWeaponSlot) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    ASSERT_TRUE(validateLoadout(loadout));

    std::vector<std::byte> const dg = encodeSpawnRequest(SpawnRequestData{loadout, 0, 0});
    SpawnRequestData const got = decodeSpawnRequest(dg);

    EXPECT_EQ(armItem(got.loadout), ArmItem::k_weapon);
    EXPECT_EQ(got.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
    EXPECT_EQ(got.loadout.weapons, loadout.weapons);
}

TEST(MessagesTest, RejectsEmptyAndWrongType) {
    EXPECT_THROW(messageType(std::vector<std::byte>{}), std::runtime_error);
    std::vector<std::byte> const hello = encodeHello();
    EXPECT_THROW(decodeSnapshot(hello), std::runtime_error);  // hello decoded as snapshot
    EXPECT_THROW(decodeWelcomeWorld(hello), std::runtime_error);
}

TEST(MessagesTest, PlayerInfoAndRosterRoundTrip) {
    AgentIdentity info;
    info.name = "Shazbot Enjoyer";
    info.body_color.r = 255;
    info.body_color.g = 128;
    info.body_color.b = 0;
    info.effect_color.r = 0;
    info.effect_color.g = 224;
    info.effect_color.b = 255;
    info.uid = 0xDEADBEEFCAFEF00DULL;
    std::vector<std::byte> const msg = encodePlayerInfo(info);
    EXPECT_EQ(messageType(msg), MessageType::k_player_info);
    AgentIdentity const round = decodePlayerInfo(msg);
    EXPECT_EQ(round.name, info.name);
    EXPECT_EQ(round.body_color.r, 255);
    EXPECT_EQ(round.body_color.g, 128);
    EXPECT_EQ(round.body_color.b, 0);
    EXPECT_EQ(round.effect_color.r, 0);
    EXPECT_EQ(round.effect_color.g, 224);
    EXPECT_EQ(round.effect_color.b, 255);
    EXPECT_EQ(round.uid, 0xDEADBEEFCAFEF00DULL);

    // Default-constructed uid (absent from config) round-trips as 0, not an
    // error -- a joiner with no stable identity must still join cleanly.
    EXPECT_EQ(decodePlayerInfo(
                  encodePlayerInfo(AgentIdentity{.name = "anon", .body_color = {1, 2, 3, 255}}))
                  .uid,
              0u);

    // Over-long names are capped on encode, never rejected.
    AgentIdentity longname;
    longname.name = std::string(100, 'x');
    EXPECT_EQ(decodePlayerInfo(encodePlayerInfo(longname)).name.size(), k_max_player_name_bytes);

    std::vector<AgentIdentity> const entries = {
        info, AgentIdentity{.agent_id = 42, .name = "joiner", .body_color = {1, 2, 3, 255}}};
    std::vector<AgentIdentity> const roster = decodeRoster(encodeRoster(entries));
    ASSERT_EQ(roster.size(), 2u);
    EXPECT_EQ(roster[0].agent_id, 0u);
    EXPECT_EQ(roster[0].name, "Shazbot Enjoyer");
    EXPECT_EQ(roster[0].effect_color.g, 224);
    EXPECT_EQ(roster[0].uid, 0xDEADBEEFCAFEF00DULL);
    EXPECT_EQ(roster[1].agent_id, 42u);
    EXPECT_EQ(roster[1].name, "joiner");
    EXPECT_EQ(roster[1].body_color.b, 3);
    EXPECT_EQ(roster[1].uid, 0u);

    EXPECT_THROW(decodeRoster(msg), std::runtime_error);  // player info is not a roster

    // Malformed: the trailing uid bytes are truncated off a well-typed
    // payload -- decode must reject it, not silently zero-fill.
    std::vector<std::byte> truncated = msg;
    truncated.resize(truncated.size() - 4);
    EXPECT_THROW(decodePlayerInfo(truncated), std::runtime_error);
}

TEST(MessagesTest, PlayerInfoDropsAgentIdAndAlpha) {
    AgentIdentity const sent{.agent_id = 77,
                             .name = "pilot",
                             .body_color = {10, 20, 30, 40},
                             .effect_color = {50, 60, 70, 0},
                             .uid = 9};
    AgentIdentity const got = decodePlayerInfo(encodePlayerInfo(sent));
    EXPECT_EQ(got.agent_id, 0u);
    EXPECT_EQ(got.body_color.r, 10);
    EXPECT_EQ(got.body_color.g, 20);
    EXPECT_EQ(got.body_color.b, 30);
    EXPECT_EQ(got.body_color.a, 255);
    EXPECT_EQ(got.effect_color.r, 50);
    EXPECT_EQ(got.effect_color.g, 60);
    EXPECT_EQ(got.effect_color.b, 70);
    EXPECT_EQ(got.effect_color.a, 255);
    EXPECT_EQ(got.uid, 9u);
}

TEST(MessagesTest, RosterKeepsAgentIdsAndOrderButNotAlpha) {
    std::vector<AgentIdentity> const sent = {
        AgentIdentity{.agent_id = 5, .name = "b", .body_color = {1, 2, 3, 4}},
        AgentIdentity{.agent_id = 3, .name = "a", .effect_color = {7, 8, 9, 10}},
        AgentIdentity{.agent_id = 9, .name = ""}};
    std::vector<AgentIdentity> const got = decodeRoster(encodeRoster(sent));
    ASSERT_EQ(got.size(), sent.size());
    for (std::size_t i = 0; i < sent.size(); ++i) {
        EXPECT_EQ(got[i].agent_id, sent[i].agent_id) << i;
        EXPECT_EQ(got[i].name, sent[i].name) << i;
        EXPECT_EQ(got[i].body_color.r, sent[i].body_color.r) << i;
        EXPECT_EQ(got[i].effect_color.b, sent[i].effect_color.b) << i;
        EXPECT_EQ(got[i].body_color.a, 255) << i;
        EXPECT_EQ(got[i].effect_color.a, 255) << i;
    }
    EXPECT_TRUE(decodeRoster(encodeRoster({})).empty());
}

TEST(MessagesTest, PlayerInfoDecodeRejectsOverlongName) {
    // Documented layout: type, 3 body bytes, 3 effect bytes, u8 name length, name, u64 uid.
    std::vector<std::byte> msg =
        encodePlayerInfo(AgentIdentity{.name = std::string(k_max_player_name_bytes, 'n')});
    constexpr std::size_t k_length_at = 1 + 3 + 3;
    ASSERT_EQ(static_cast<std::size_t>(msg[k_length_at]), k_max_player_name_bytes);
    msg[k_length_at] = static_cast<std::byte>(k_max_player_name_bytes + 1);
    msg.insert(msg.begin() + static_cast<std::ptrdiff_t>(k_length_at + 1), std::byte{'n'});
    EXPECT_THROW(decodePlayerInfo(msg), std::runtime_error);
}

// --- gender byte in k_player_info / k_roster ---

AgentIdentity genderedInfo(Gender gender, std::string name = "pilot") {
    return AgentIdentity{.agent_id = 77,
                         .name = std::move(name),
                         .body_color = {11, 22, 33, 255},
                         .effect_color = {44, 55, 66, 255},
                         .uid = 0x0102030405060708ULL,
                         .gender = gender};
}

TEST(MessagesTest, PlayerInfoRoundTripsEitherGenderWithTheOtherFieldsUnchanged) {
    for (Gender const g : {Gender::k_male, Gender::k_female}) {
        SCOPED_TRACE(genderName(g));
        AgentIdentity const sent = genderedInfo(g);
        AgentIdentity const got = decodePlayerInfo(encodePlayerInfo(sent));
        EXPECT_EQ(got.gender, g);
        EXPECT_EQ(got.agent_id, 0U);
        EXPECT_EQ(got.name, sent.name);
        EXPECT_EQ(got.body_color, sent.body_color);
        EXPECT_EQ(got.effect_color, sent.effect_color);
        EXPECT_EQ(got.uid, sent.uid);
    }
}

TEST(MessagesTest, PlayerInfoEndsWithTheGenderByte) {
    for (Gender const g : {Gender::k_male, Gender::k_female}) {
        std::vector<std::byte> const msg = encodePlayerInfo(genderedInfo(g));
        ASSERT_FALSE(msg.empty());
        EXPECT_EQ(msg.back(), static_cast<std::byte>(toUnderlying(g))) << genderName(g);
    }
}

TEST(MessagesTest, ADefaultIdentityDecodesAsMale) {
    EXPECT_EQ(decodePlayerInfo(encodePlayerInfo(AgentIdentity{})).gender, Gender::k_male);
}

TEST(MessagesTest, PlayerInfoWithoutItsGenderByteIsRejected) {
    std::vector<std::byte> msg = encodePlayerInfo(genderedInfo(Gender::k_female));
    msg.pop_back();
    EXPECT_THROW((void)decodePlayerInfo(msg), std::runtime_error);
}

TEST(MessagesTest, PlayerInfoWithAGenderByteOutOfRangeIsRejected) {
    for (std::uint8_t const bad : {std::uint8_t{k_gender_count}, std::uint8_t{255}}) {
        std::vector<std::byte> msg = encodePlayerInfo(genderedInfo(Gender::k_female));
        msg.back() = static_cast<std::byte>(bad);
        EXPECT_THROW((void)decodePlayerInfo(msg), std::runtime_error) << int{bad};
    }
}

TEST(MessagesTest, AMaxLengthNamedFemalePlayerInfoRoundTrips) {
    AgentIdentity const sent =
        genderedInfo(Gender::k_female, std::string(k_max_player_name_bytes, 'w'));
    AgentIdentity const got = decodePlayerInfo(encodePlayerInfo(sent));
    EXPECT_EQ(got.name, sent.name);
    EXPECT_EQ(got.gender, Gender::k_female);
    EXPECT_EQ(got.uid, sent.uid);
}

std::vector<AgentIdentity> threeGenderedEntries() {
    std::vector<AgentIdentity> entries{genderedInfo(Gender::k_female, "a"),
                                       genderedInfo(Gender::k_male, "b"),
                                       genderedInfo(Gender::k_female, "c")};
    entries[0].agent_id = 12;
    entries[1].agent_id = 3;
    entries[2].agent_id = 40;
    return entries;
}

TEST(MessagesTest, RosterKeepsOrderIdsAndGenders) {
    std::vector<AgentIdentity> const sent = threeGenderedEntries();
    std::vector<AgentIdentity> const got = decodeRoster(encodeRoster(sent));
    ASSERT_EQ(got.size(), sent.size());
    for (std::size_t i = 0; i < sent.size(); ++i) {
        EXPECT_EQ(got[i].agent_id, sent[i].agent_id) << i;
        EXPECT_EQ(got[i].name, sent[i].name) << i;
        EXPECT_EQ(got[i].gender, sent[i].gender) << i;
    }
}

TEST(MessagesTest, RosterWithAnOutOfRangeGenderInTheSecondEntryIsRejected) {
    std::vector<AgentIdentity> const sent = threeGenderedEntries();
    std::vector<std::byte> msg = encodeRoster(sent);
    // The second entry's gender byte is its k_player_info body's last byte: the roster's prefix
    // (type, count) plus the first two entries (u64 id + body without the type byte) ends there.
    std::size_t const body0 = encodePlayerInfo(sent[0]).size() - 1;
    std::size_t const body1 = encodePlayerInfo(sent[1]).size() - 1;
    std::size_t const at = 1 + 1 + (8 + body0) + (8 + body1) - 1;
    ASSERT_EQ(msg.at(at), static_cast<std::byte>(toUnderlying(Gender::k_male)));
    msg.at(at) = static_cast<std::byte>(k_gender_count);
    EXPECT_THROW((void)decodeRoster(msg), std::runtime_error);
}

TEST(MessagesTest, RosterCutBeforeTheLastEntrysGenderByteIsRejected) {
    std::vector<std::byte> msg = encodeRoster(threeGenderedEntries());
    msg.pop_back();
    EXPECT_THROW((void)decodeRoster(msg), std::runtime_error);
}

// Every ScoreEntryData field round-trips with a distinct value (so a swapped field fails), a
// payload one byte short of the fixed row size is rejected outright rather than zero-filled, and
// a datagram of another type is rejected.
TEST(MessagesTest, StatsRoundTripsEveryFieldAndRejectsATruncatedRowAndAWrongType) {
    ScoreEntryData entry;
    entry.agent_id = 7;
    entry.kills = 3;
    entry.deaths = 1;
    entry.damage_dealt = 450;
    entry.damage_taken = 120;
    entry.top_speed_mm_s = 42000;
    entry.captures = 5;
    entry.returns = 2;
    entry.score = 12345;
    entry.team_id = 4;
    entry.name = "Alice";
    entry.present = false;
    ScoreEntryData second;
    second.agent_id = 9;
    second.deaths = 6;
    second.damage_taken = 500;
    std::vector<std::byte> const msg = encodeStats({entry, second});
    EXPECT_EQ(messageType(msg), MessageType::k_stats);
    std::vector<ScoreEntryData> const round = decodeStats(msg);
    ASSERT_EQ(round.size(), 2u);
    EXPECT_EQ(round[0].agent_id, 7u);
    EXPECT_EQ(round[0].kills, 3);
    EXPECT_EQ(round[0].deaths, 1);
    EXPECT_EQ(round[0].damage_dealt, 450);
    EXPECT_EQ(round[0].damage_taken, 120);
    EXPECT_EQ(round[0].top_speed_mm_s, 42000);
    EXPECT_EQ(round[0].captures, 5);
    EXPECT_EQ(round[0].returns, 2);
    EXPECT_EQ(round[0].score, 12345);
    EXPECT_EQ(round[0].team_id, 4u);
    EXPECT_EQ(round[0].name, "Alice");
    EXPECT_FALSE(round[0].present);
    EXPECT_EQ(round[1].agent_id, 9u);
    EXPECT_EQ(round[1].deaths, 6);
    EXPECT_EQ(round[1].damage_taken, 500);
    EXPECT_TRUE(round[1].present);

    std::vector<std::byte> truncated = msg;
    truncated.pop_back();
    EXPECT_THROW(decodeStats(truncated), std::runtime_error);
    EXPECT_THROW(decodeStats(encodeServerInfoRequest()), std::runtime_error);
}

/// One MatchCounts per value class: distinct neighbours, zero, negative, and both int64 ends (all
/// of one end, and the two ends alternating).
std::vector<MatchCounts> countsOfEveryClass() {
    constexpr std::int64_t k_lo = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t k_hi = std::numeric_limits<std::int64_t>::max();
    return {MatchCounts{101, 202, 303, 404, 505, 606, 707},
            MatchCounts{},
            MatchCounts{-1, -2, -3, -4, -5, -6, -7},
            MatchCounts{k_hi, k_hi, k_hi, k_hi, k_hi, k_hi, k_hi},
            MatchCounts{k_lo, k_lo, k_lo, k_lo, k_lo, k_lo, k_lo},
            MatchCounts{k_hi, k_lo, k_hi, k_lo, k_hi, k_lo, k_hi}};
}

TEST(MessagesTest, StatsRoundTripTheMatchCountsOfEveryValueClass) {
    std::vector<ScoreEntryData> rows;
    for (MatchCounts const& counts : countsOfEveryClass()) {
        ScoreEntryData row;
        row.agent_id = rows.size() + 1;
        row.score = 77;
        row.team_id = 2;
        row.name = "p";
        row.counts = counts;
        rows.push_back(row);
    }
    std::vector<ScoreEntryData> const round = decodeStats(encodeStats(rows));
    ASSERT_EQ(round.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_TRUE(round[i].counts == rows[i].counts);
        EXPECT_EQ(round[i].score, 77);
        EXPECT_EQ(round[i].team_id, 2);
        EXPECT_EQ(round[i].name, "p");
    }
}

// The documented order: score, the counts in MatchCounts' declaration order, team_id. Each field
// changed alone moves the first differing byte further back.
TEST(MessagesTest, StatsWriteTheMatchCountsInDeclarationOrderBetweenScoreAndTeam) {
    ScoreEntryData const zero;
    std::vector<ScoreEntryData> changed(9, zero);
    changed[0].score = -1;
    changed[1].counts.midairs = -1;
    changed[2].counts.assists = -1;
    changed[3].counts.capture_assists = -1;
    changed[4].counts.grabs = -1;
    changed[5].counts.carrier_kills = -1;
    changed[6].counts.carrier_assists = -1;
    changed[7].counts.spotted_carriers = -1;
    changed[8].team_id = 1;

    std::vector<std::byte> const base = encodeStats({zero});
    std::ptrdiff_t previous = -1;
    for (std::size_t i = 0; i < changed.size(); ++i) {
        SCOPED_TRACE(i);
        std::vector<std::byte> const msg = encodeStats({changed[i]});
        ASSERT_EQ(msg.size(), base.size());
        std::ptrdiff_t const at =
            std::mismatch(base.begin(), base.end(), msg.begin()).first - base.begin();
        ASSERT_LT(at, std::ssize(base)) << "the field is not in the datagram";
        EXPECT_GT(at, previous);
        previous = at;
    }
}

TEST(MessagesTest, DecodeStatsRejectsADatagramCutAnywhereInItsRow) {
    ScoreEntryData entry;
    entry.agent_id = 1;
    entry.name = "Alice";
    entry.counts = MatchCounts{101, 202, 303, 404, 505, 606, 707};
    std::vector<std::byte> const msg = encodeStats({entry});
    for (std::size_t len = 1; len < msg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeStats(std::vector<std::byte>(
                         msg.begin(), msg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
}

// ScoreEntryData carries `name`/`present`, appended after
// team_id -- each row round-trips independently, in a batch with other rows.
TEST(MessagesTest, StatsRoundTripsNameAndPresentAcrossARowBatch) {
    ScoreEntryData present_row;
    present_row.agent_id = 1;
    present_row.name = "Alice";
    present_row.present = true;

    ScoreEntryData absent_row;
    absent_row.agent_id = 2;
    absent_row.name = std::string(k_max_player_name_bytes, 'x');  // max length
    absent_row.present = false;

    ScoreEntryData empty_name_row;
    empty_name_row.agent_id = 3;
    empty_name_row.name.clear();
    empty_name_row.present = true;

    std::vector<ScoreEntryData> const round =
        decodeStats(encodeStats({present_row, absent_row, empty_name_row}));

    ASSERT_EQ(round.size(), 3u);
    EXPECT_EQ(round[0].name, "Alice");
    EXPECT_TRUE(round[0].present);
    EXPECT_EQ(round[1].name, std::string(k_max_player_name_bytes, 'x'));
    EXPECT_FALSE(round[1].present);
    EXPECT_EQ(round[2].name, "");
    EXPECT_TRUE(round[2].present);
}

TEST(MessagesTest, DecodeStatsRejectsANameLengthByteOverTheLimit) {
    ScoreEntryData entry;
    entry.agent_id = 1;
    std::vector<std::byte> msg = encodeStats({entry});
    // The very last byte is the name-length byte (the name is empty): push it out of range.
    msg.back() = std::byte{static_cast<std::uint8_t>(k_max_player_name_bytes + 1)};
    EXPECT_THROW(decodeStats(msg), std::runtime_error);
}

TEST(MessagesTest, DecodeStatsRejectsAPresentByteOfTwo) {
    ScoreEntryData entry;
    entry.agent_id = 1;
    std::vector<std::byte> msg = encodeStats({entry});
    // present is the byte right before the name-length byte (the last byte here, name empty).
    ASSERT_GE(msg.size(), 2u);
    msg[msg.size() - 2] = std::byte{2};
    EXPECT_THROW(decodeStats(msg), std::runtime_error);
}

TEST(MessagesTest, DecodeStatsRejectsTruncationInsideTheNameAndBeforePresent) {
    ScoreEntryData entry;
    entry.agent_id = 1;
    entry.name = "Alice";
    std::vector<std::byte> const msg = encodeStats({entry});

    std::vector<std::byte> inside_name = msg;
    inside_name.pop_back();
    EXPECT_THROW(decodeStats(inside_name), std::runtime_error);

    std::size_t const present_and_name_bytes = 1 /*present*/ + 1 /*len*/ + entry.name.size();
    std::vector<std::byte> const before_present(
        msg.begin(), msg.end() - static_cast<std::ptrdiff_t>(present_and_name_bytes));
    EXPECT_THROW(decodeStats(before_present), std::runtime_error);
}

TEST(MessagesTest, ServerInfoRoundTrips) {
    ServerInfoData info;
    info.server_name = "unbound test server";
    info.map_name = "maps/ubdev_rolling_hills.map.ubd";
    info.player_count = 3;
    info.max_players = 8;
    std::vector<std::byte> const request = encodeServerInfoRequest();
    EXPECT_EQ(messageType(request), MessageType::k_server_info_request);
    std::vector<std::byte> const msg = encodeServerInfo(info);
    EXPECT_EQ(messageType(msg), MessageType::k_server_info);
    ServerInfoData const round = decodeServerInfo(msg);
    EXPECT_EQ(round.server_name, info.server_name);
    EXPECT_EQ(round.map_name, info.map_name);
    EXPECT_EQ(round.player_count, 3);
    EXPECT_EQ(round.max_players, 8);
    EXPECT_THROW(decodeServerInfo(request), std::runtime_error);
}

// Times on both sides of the ends of what a client takes from a host.
constexpr std::int64_t k_good_times[] = {0, k_max_wire_time_ns};
constexpr std::int64_t k_bad_times[] = {-1, k_max_wire_time_ns + 1,
                                        std::numeric_limits<std::int64_t>::min(),
                                        std::numeric_limits<std::int64_t>::max()};

TEST(MessagesTest, APongStampOutsideTheWiresRangeIsRejected) {
    for (std::int64_t const t : k_good_times) EXPECT_EQ(decodePong(encodePong(t)), t);
    for (std::int64_t const t : k_bad_times) {
        EXPECT_THROW(decodePong(encodePong(t)), std::runtime_error) << t;
    }
}

TEST(MessagesTest, APingStampRoundTripsAtAnyValue) {
    for (std::int64_t const t : k_good_times) EXPECT_EQ(decodePing(encodePing(t)), t);
    for (std::int64_t const t : k_bad_times) EXPECT_EQ(decodePing(encodePing(t)), t);
}

TEST(MessagesTest, AWelcomeWhoseWorldTickIsOutsideTheWiresRangeIsRejected) {
    WorldState world = makeWorld();
    for (std::int64_t const t : k_good_times) {
        world.tick = tickFromNanos(t);
        EXPECT_EQ(toNanos(decodeWelcomeWorld(encodeWelcome(3, world)).tick), t);
    }
    for (std::int64_t const t : k_bad_times) {
        world.tick = tickFromNanos(t);
        EXPECT_THROW(decodeWelcomeWorld(encodeWelcome(3, world)), std::runtime_error) << t;
    }
}

TEST(MessagesTest, PingPongRoundTripsAndRejectsCrossDecoding) {
    std::vector<std::byte> const ping = encodePing(0x1122334455667788LL);
    EXPECT_EQ(messageType(ping), MessageType::k_ping);
    EXPECT_EQ(decodePing(ping), 0x1122334455667788LL);

    std::vector<std::byte> const pong = encodePong(k_max_wire_time_ns);
    EXPECT_EQ(messageType(pong), MessageType::k_pong);
    EXPECT_EQ(decodePong(pong), k_max_wire_time_ns);

    EXPECT_THROW(decodePong(ping), std::runtime_error);  // a ping is not a pong
    EXPECT_THROW(decodePing(pong), std::runtime_error);
}

TEST(MessagesTest, SessionInfoCarriesTheSessionClampAndRespawnDelayAndMapName) {
    std::vector<std::byte> const free_dg = encodeSessionInfo(
        SessionInfoData{freeHeading(), 2.5, 7.5, "maps/ubdev_rolling_hills.map.ubd"});
    EXPECT_EQ(messageType(free_dg), MessageType::k_session_info);
    SessionInfoData const free_info = decodeSessionInfo(free_dg);
    EXPECT_FALSE(free_info.constraint.clamped());
    EXPECT_DOUBLE_EQ(free_info.respawn_delay_s, 2.5);
    EXPECT_DOUBLE_EQ(free_info.spawn_reservation_distance_m, 7.5);
    EXPECT_EQ(free_info.map_name, "maps/ubdev_rolling_hills.map.ubd");

    std::vector<std::byte> const clamped_dg =
        encodeSessionInfo(SessionInfoData{clampedTo(Slice{}), 0.0, 0.0, ""});
    EXPECT_EQ(messageType(clamped_dg), MessageType::k_session_info);
    SessionInfoData const clamped_info = decodeSessionInfo(clamped_dg);
    EXPECT_TRUE(clamped_info.constraint.clamped());
    EXPECT_DOUBLE_EQ(clamped_info.respawn_delay_s, 0.0);
    EXPECT_DOUBLE_EQ(clamped_info.spawn_reservation_distance_m, 0.0);
    EXPECT_TRUE(clamped_info.map_name.empty());

    EXPECT_THROW(decodeSessionInfo(encodeHello()), std::runtime_error);  // wrong type
}

TEST(MessagesTest, SessionInfoRoundTripsSliceViewAllowedBothWays) {
    for (bool const allowed : {true, false}) {
        SessionInfoData info{freeHeading(), 2.5, 7.5, "maps/ubdev_rolling_hills.map.ubd"};
        info.slice_view_allowed = allowed;
        SessionInfoData const decoded = decodeSessionInfo(encodeSessionInfo(info));
        EXPECT_EQ(decoded.slice_view_allowed, allowed);
        // The flag does not disturb its neighbours.
        EXPECT_FALSE(decoded.constraint.clamped());
        EXPECT_DOUBLE_EQ(decoded.respawn_delay_s, 2.5);
        EXPECT_DOUBLE_EQ(decoded.spawn_reservation_distance_m, 7.5);
        EXPECT_EQ(decoded.map_name, "maps/ubdev_rolling_hills.map.ubd");
    }
}

TEST(MessagesTest, SessionInfoRejectsEveryTruncation) {
    SessionInfoData info{freeHeading(), 2.5, 7.5, "maps/ubdev_testbed.map.ubd"};
    info.slice_view_allowed = false;
    std::vector<std::byte> const full = encodeSessionInfo(info);
    for (std::size_t len = 0; len < full.size(); ++len) {
        std::vector<std::byte> const cut(full.begin(),
                                         full.begin() + static_cast<std::ptrdiff_t>(len));
        EXPECT_THROW(decodeSessionInfo(cut), std::runtime_error) << "prefix of length " << len;
    }
}

TEST(MessagesTest, SessionInfoRejectsASliceViewByteOtherThanZeroOrOne) {
    SessionInfoData on{freeHeading(), 2.5, 7.5, "maps/ubdev_testbed.map.ubd"};
    SessionInfoData off = on;
    off.slice_view_allowed = false;
    std::vector<std::byte> const on_dg = encodeSessionInfo(on);
    std::vector<std::byte> const off_dg = encodeSessionInfo(off);
    ASSERT_EQ(on_dg.size(), off_dg.size());
    // The only differing byte is the flag.
    std::vector<std::size_t> diffs;
    for (std::size_t i = 0; i < on_dg.size(); ++i) {
        if (on_dg[i] != off_dg[i]) diffs.push_back(i);
    }
    ASSERT_EQ(diffs.size(), 1u);
    EXPECT_EQ(on_dg[diffs[0]], std::byte{1});
    EXPECT_EQ(off_dg[diffs[0]], std::byte{0});

    std::vector<std::byte> bad = on_dg;
    bad[diffs[0]] = std::byte{2};
    EXPECT_THROW(decodeSessionInfo(bad), std::runtime_error);
    bad[diffs[0]] = std::byte{0xFF};
    EXPECT_THROW(decodeSessionInfo(bad), std::runtime_error);
}

TEST(MessagesTest, MatchStateRoundTrips) {
    MatchStateData state;
    state.mode = ModeKind::k_duel;
    state.phase = MatchPhase::k_intermission;
    state.phase_ends_ns = 123'456'789;
    // Index k_max_teams (team 4, the widest legal team id) must round-trip
    // too -- team_scores has k_max_teams + 1 slots, one per team id
    // [1, k_max_teams] plus bucket 0's FFA tally.
    state.team_scores = {3, 5, 0, 0, 9};
    state.round_index = 7;
    state.team_count = 2;
    state.queue = {11, 12, 13};  // the ladder, front first
    std::vector<std::byte> const msg = encodeMatchState(state);
    EXPECT_EQ(messageType(msg), MessageType::k_match_state);
    MatchStateData const round = decodeMatchState(msg);
    EXPECT_EQ(round.mode, ModeKind::k_duel);
    EXPECT_EQ(round.phase, MatchPhase::k_intermission);
    EXPECT_EQ(round.phase_ends_ns, 123'456'789);
    EXPECT_EQ(round.team_scores, state.team_scores);
    EXPECT_EQ(round.round_index, 7u);
    EXPECT_EQ(round.team_count, 2);
    EXPECT_EQ(round.queue, state.queue) << "the ladder must survive the broadcast in order";

    EXPECT_THROW(decodeMatchState(encodeHello()), std::runtime_error);  // wrong type
    std::vector<std::byte> truncated = msg;
    truncated.resize(msg.size() - 4);  // mid-ladder
    EXPECT_THROW(decodeMatchState(truncated), std::runtime_error);
}

// GameServer::zoneOwners() -- one byte per map zone, each in [0, k_max_teams] or
// game/game_mode.hpp's k_zone_closed (255) -- rides the same broadcast as the queue above.
TEST(MessagesTest, MatchStateZoneOwnersRoundTripsIncludingEmpty) {
    MatchStateData state;
    state.zone_owners = {255, 0, 2};
    MatchStateData const round = decodeMatchState(encodeMatchState(state));
    EXPECT_EQ(round.zone_owners, state.zone_owners);

    MatchStateData const empty_round = decodeMatchState(encodeMatchState(MatchStateData{}));
    EXPECT_TRUE(empty_round.zone_owners.empty()) << "a map without zones carries none";
}

// The /mode counter rides k_match_state, full u32 range included.
TEST(MessagesTest, MatchStateModeChangesRoundTrips) {
    for (std::uint32_t const count : {0u, 1u, 0xFFFFFFFFu}) {
        MatchStateData state;
        state.mode_changes = count;
        state.zone_owners = {1, 2};
        MatchStateData const round = decodeMatchState(encodeMatchState(state));
        EXPECT_EQ(round.mode_changes, count);
        EXPECT_EQ(round.zone_owners, state.zone_owners);
    }
}

// Capped at 255 entries on the wire, like the queue.
TEST(MessagesTest, MatchStateZoneOwnersCappedAt255OnTheWire) {
    MatchStateData state;
    state.zone_owners.assign(300, std::uint8_t{0});
    MatchStateData const round = decodeMatchState(encodeMatchState(state));
    EXPECT_EQ(round.zone_owners.size(), 255u);
}

// decode rejects a byte that is neither a real team id ([0, k_max_teams]) nor k_zone_closed.
TEST(MessagesTest, MatchStateDecodeRejectsAnInvalidZoneOwnerByte) {
    MatchStateData state;
    state.zone_owners = {7};
    EXPECT_THROW(decodeMatchState(encodeMatchState(state)), std::runtime_error);
}

// Every OvertimeKind rides k_match_state beside the other fields.
TEST(MessagesTest, MatchStateOvertimeRoundTripsEveryKind) {
    for (OvertimeKind const kind :
         {OvertimeKind::k_none, OvertimeKind::k_sudden_death, OvertimeKind::k_flag_held}) {
        MatchStateData state;
        state.overtime = kind;
        state.mode_changes = 3;
        state.zone_owners = {1, 2};
        MatchStateData const round = decodeMatchState(encodeMatchState(state));
        EXPECT_EQ(round.overtime, kind);
        EXPECT_EQ(round.mode_changes, 3u);
        EXPECT_EQ(round.zone_owners, state.zone_owners);
    }
}

TEST(MessagesTest, MatchStateSuitCapsAndTeamPopulationsRoundTrip) {
    MatchStateData state;
    state.suit_cap_thirds = {0, 2, 1};
    for (std::size_t t = 0; t < state.team_population.size(); ++t) {
        state.team_population[t] = static_cast<std::uint8_t>(t * 3 + 1);
    }
    state.team_population.back() = 255;
    MatchStateData const round = decodeMatchState(encodeMatchState(state));
    EXPECT_EQ(round.suit_cap_thirds, state.suit_cap_thirds);
    EXPECT_EQ(round.team_population, state.team_population);
}

// The three cap bytes sit right before the team populations; with every shootout line empty only
// one count byte per team follows.
TEST(MessagesTest, MatchStateDecodeRejectsASuitCapByteAboveThree) {
    MatchStateData state;
    state.suit_cap_thirds = {3, 3, 3};
    std::vector<std::byte> const good = encodeMatchState(state);
    std::size_t const caps_at =
        good.size() - k_max_teams - state.team_population.size() - state.suit_cap_thirds.size();
    for (std::size_t i = 0; i < 3; ++i) {
        ASSERT_EQ(good[caps_at + i], std::byte{3}) << "test setup: cap byte " << i;
        std::vector<std::byte> ok = good;
        ok[caps_at + i] = std::byte{0};
        EXPECT_NO_THROW(static_cast<void>(decodeMatchState(ok))) << i;
        for (int const bad : {4, 255}) {
            std::vector<std::byte> msg = good;
            msg[caps_at + i] = static_cast<std::byte>(bad);
            EXPECT_THROW(static_cast<void>(decodeMatchState(msg)), std::runtime_error)
                << i << " " << bad;
        }
    }
}

// The overtime byte follows mode_changes; only the suit caps, team populations and shootout line
// counts come after it.
TEST(MessagesTest, MatchStateDecodeRejectsAnOvertimeByteAtOrPastTheKindCount) {
    MatchStateData state;
    state.overtime = OvertimeKind::k_flag_held;
    std::vector<std::byte> good = encodeMatchState(state);
    std::size_t const overtime_at =
        good.size() - 1 - k_max_teams - state.suit_cap_thirds.size() - state.team_population.size();
    ASSERT_EQ(decodeMatchState(good).overtime, OvertimeKind::k_flag_held);
    ASSERT_EQ(good[overtime_at], static_cast<std::byte>(OvertimeKind::k_flag_held))
        << "test setup: the overtime byte must sit before the trailing fields";
    for (std::size_t const bad : {k_overtime_kind_count, std::size_t{255}}) {
        std::vector<std::byte> msg = good;
        msg[overtime_at] = static_cast<std::byte>(bad);
        EXPECT_THROW(decodeMatchState(msg), std::runtime_error) << bad;
    }
}

// k_overtime (13) round-trips with the kind being entered as its detail.
TEST(MessagesTest, MatchEventOvertimeRoundTripsWithItsDetail) {
    for (OvertimeKind const kind : {OvertimeKind::k_sudden_death, OvertimeKind::k_flag_held}) {
        MatchEventData const sent{MatchEventKind::k_overtime,     4, 0, 0, 0,
                                  static_cast<std::uint8_t>(kind)};
        MatchEventData const got = decodeMatchEvent(encodeMatchEvent(sent));
        EXPECT_EQ(got.kind, MatchEventKind::k_overtime);
        EXPECT_EQ(got.round_index, 4u);
        EXPECT_EQ(got.winner_team, 0);
        EXPECT_EQ(got.detail, static_cast<std::uint8_t>(kind));
    }
}

TEST(MessagesTest, SimRulesRoundTrips) {
    std::vector<std::byte> const on = encodeSimRules(SimRulesData{MatchPhase::k_warmup, true});
    EXPECT_EQ(messageType(on), MessageType::k_sim_rules);
    SimRulesData const round_on = decodeSimRules(on);
    EXPECT_EQ(round_on.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(round_on.friendly_fire);

    std::vector<std::byte> const off = encodeSimRules(SimRulesData{MatchPhase::k_live, false});
    SimRulesData const round_off = decodeSimRules(off);
    EXPECT_EQ(round_off.phase, MatchPhase::k_live);
    EXPECT_FALSE(round_off.friendly_fire);

    EXPECT_THROW(decodeSimRules(encodeHello()), std::runtime_error);  // wrong type
}

TEST(MessagesTest, SimRulesOfAnyOtherLengthThanThreeBytesIsRejected) {
    std::vector<std::byte> const full = encodeSimRules(SimRulesData{MatchPhase::k_warmup, true});
    ASSERT_EQ(full.size(), 3U);
    for (std::size_t n = 1; n < 3; ++n) {
        std::vector<std::byte> const cut(full.begin(),
                                         full.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW(decodeSimRules(cut), std::runtime_error) << n;
    }
    std::vector<std::byte> longer = full;
    longer.push_back(std::byte{0});
    EXPECT_THROW(decodeSimRules(longer), std::runtime_error);
}

TEST(MessagesTest, SimRulesWithAFriendlyFireByteAboveOneIsRejected) {
    std::vector<std::byte> bytes = encodeSimRules(SimRulesData{MatchPhase::k_live, true});
    ASSERT_EQ(bytes.size(), 3U);
    bytes[2] = std::byte{2};
    EXPECT_THROW(decodeSimRules(bytes), std::runtime_error);
}

TEST(MessagesTest, TeamRequestRoundTripsAndRejectsAnImpossibleTeam) {
    std::vector<std::byte> const join =
        encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2});
    EXPECT_EQ(messageType(join), MessageType::k_team_request);
    TeamRequestData const round_join = decodeTeamRequest(join);
    EXPECT_EQ(round_join.kind, TeamRequestKind::k_join_team);
    EXPECT_EQ(round_join.team_id, 2);

    // Spectating is its own kind, so the sentinel never travels as a team id.
    std::vector<std::byte> const spectate =
        encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0});
    EXPECT_EQ(decodeTeamRequest(spectate).kind, TeamRequestKind::k_spectate);

    // Auto-join is its own kind too, and round-trips even though team_id is
    // sent as 0 (ignored by the server).
    std::vector<std::byte> const auto_pick =
        encodeTeamRequest(TeamRequestData{TeamRequestKind::k_auto_team, 0});
    EXPECT_EQ(decodeTeamRequest(auto_pick).kind, TeamRequestKind::k_auto_team);

    // A forged team byte past the table (the spectator sentinel included) is
    // rejected at decode, before the server ever sees it.
    std::vector<std::byte> forged = join;
    forged[2] = std::byte{k_spectator_team};
    EXPECT_THROW(decodeTeamRequest(forged), std::runtime_error);
    forged[2] = std::byte{static_cast<std::uint8_t>(k_max_teams + 1)};
    EXPECT_THROW(decodeTeamRequest(forged), std::runtime_error);

    std::vector<std::byte> bad_kind = join;
    bad_kind[1] = std::byte{9};
    EXPECT_THROW(decodeTeamRequest(bad_kind), std::runtime_error);

    // One past the last legal kind (k_auto_team == 2) must be rejected too.
    std::vector<std::byte> kind_past_auto = join;
    kind_past_auto[1] = std::byte{3};
    EXPECT_THROW(decodeTeamRequest(kind_past_auto), std::runtime_error);

    EXPECT_THROW(decodeTeamRequest(encodeHello()), std::runtime_error);  // wrong type
}

// The server's answer to an auto-join: team 0 (teamless mode), 1, and
// k_max_teams round-trip; anything past k_max_teams, a truncated payload, and
// a cross-type decode are all rejected -- same discipline as TeamRequestData.
TEST(MessagesTest, TeamAssignedRoundTripsAndRejectsOutOfRangeOrMalformedPayloads) {
    std::vector<std::byte> const zero = encodeTeamAssigned(TeamAssignedData{0});
    EXPECT_EQ(messageType(zero), MessageType::k_team_assigned);
    EXPECT_EQ(decodeTeamAssigned(zero).team_id, 0);

    std::vector<std::byte> const one = encodeTeamAssigned(TeamAssignedData{1});
    EXPECT_EQ(decodeTeamAssigned(one).team_id, 1);

    std::vector<std::byte> const max = encodeTeamAssigned(TeamAssignedData{k_max_teams});
    EXPECT_EQ(decodeTeamAssigned(max).team_id, k_max_teams);

    std::vector<std::byte> over_max = max;
    over_max[1] = std::byte{static_cast<std::uint8_t>(k_max_teams + 1)};
    EXPECT_THROW(decodeTeamAssigned(over_max), std::runtime_error);

    // Truncated: the type byte with no payload at all.
    EXPECT_THROW(decodeTeamAssigned(std::vector<std::byte>{zero[0]}), std::runtime_error);

    // A team-request datagram fed to the assigned-decoder is a cross-type
    // decode, exactly like every other case in this file.
    std::vector<std::byte> const request =
        encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1});
    EXPECT_THROW(decodeTeamAssigned(request), std::runtime_error);
    EXPECT_THROW(decodeTeamRequest(zero), std::runtime_error);
}

TEST(MessagesTest, ChatRoundTripsBothDirections) {
    std::vector<std::byte> const said = encodeChat(ChatMessage{ChatScope::k_team, "on my way"});
    EXPECT_EQ(messageType(said), MessageType::k_chat);
    ChatMessage const round_said = decodeChat(said);
    EXPECT_EQ(round_said.scope, ChatScope::k_team);
    EXPECT_EQ(round_said.text, "on my way");

    std::vector<std::byte> const line = encodeChatLine(ChatLine{7, ChatScope::k_all, "good game"});
    EXPECT_EQ(messageType(line), MessageType::k_chat_line);
    ChatLine const round_line = decodeChatLine(line);
    EXPECT_EQ(round_line.from_agent, 7u);
    EXPECT_EQ(round_line.scope, ChatScope::k_all);
    EXPECT_EQ(round_line.text, "good game");

    // The encoder caps the text, so an over-long line can never even be built.
    EXPECT_EQ(decodeChat(encodeChat(ChatMessage{ChatScope::k_all,
                                                std::string(k_max_chat_text_bytes + 40, 'x')}))
                  .text.size(),
              k_max_chat_text_bytes);
}

// Chat text is the first free-form player-authored string on the wire: a
// hand-built payload claiming more bytes than the cap, a truncated one, and a
// bogus scope must all be rejected at decode -- never trusted, never read past.
TEST(MessagesTest, ChatDecodeRejectsOverLongAndMalformedPayloads) {
    std::vector<std::byte> over_long{static_cast<std::byte>(MessageType::k_chat),
                                     static_cast<std::byte>(ChatScope::k_all),
                                     static_cast<std::byte>(k_max_chat_text_bytes + 1)};
    over_long.insert(over_long.end(), k_max_chat_text_bytes + 1, std::byte{'x'});
    EXPECT_THROW(decodeChat(over_long), std::runtime_error);

    // A length byte the payload does not actually carry.
    std::vector<std::byte> const truncated{static_cast<std::byte>(MessageType::k_chat),
                                           static_cast<std::byte>(ChatScope::k_all), std::byte{16},
                                           std::byte{'h'}, std::byte{'i'}};
    EXPECT_THROW(decodeChat(truncated), std::runtime_error);

    std::vector<std::byte> bad_scope = encodeChat(ChatMessage{ChatScope::k_all, "hi"});
    bad_scope[1] = std::byte{9};
    EXPECT_THROW(decodeChat(bad_scope), std::runtime_error);

    // Nothing at all after the type byte, and the wrong type entirely.
    EXPECT_THROW(decodeChat(std::vector<std::byte>{static_cast<std::byte>(MessageType::k_chat)}),
                 std::runtime_error);
    EXPECT_THROW(decodeChatLine(encodeChat(ChatMessage{ChatScope::k_all, "hi"})),
                 std::runtime_error);
    EXPECT_THROW(decodeChat(encodeHello()), std::runtime_error);
}

// encodeChatLine/decodeChatLine with ChatLine::spotted_agent: the round trip per field across the
// spot classes, each scope and both text bounds, and the has_spot byte's rejections.
std::vector<ChatLine> chatLineClasses() {
    std::vector<ChatLine> out;
    for (std::optional<std::uint64_t> const spot :
         {std::optional<std::uint64_t>{}, std::optional<std::uint64_t>{0},
          std::optional<std::uint64_t>{std::numeric_limits<std::uint64_t>::max()}}) {
        for (ChatScope const scope : {ChatScope::k_all, ChatScope::k_team}) {
            for (std::string const& text :
                 {std::string{}, std::string(k_max_chat_text_bytes, 'x')}) {
                ChatLine line{42, scope, text};
                line.spotted_agent = spot;
                out.push_back(line);
            }
        }
    }
    return out;
}

TEST(MessagesTest, ChatLineRoundTripsEveryFieldWithAndWithoutASpot) {
    for (ChatLine const& line : chatLineClasses()) {
        std::vector<std::byte> const dg = encodeChatLine(line);
        EXPECT_EQ(messageType(dg), MessageType::k_chat_line);
        ChatLine const round = decodeChatLine(dg);
        EXPECT_EQ(round.from_agent, line.from_agent);
        EXPECT_EQ(round.scope, line.scope);
        EXPECT_EQ(round.text, line.text);
        EXPECT_EQ(round.spotted_agent, line.spotted_agent);
    }
}

TEST(MessagesTest, ChatLineSpotFlagIsOneTrailingByteAndASetSpotAddsEightMore) {
    std::size_t header = 0;
    for (std::string const& text :
         {std::string{}, std::string("Spotted"), std::string(k_max_chat_text_bytes, 'x')}) {
        ChatLine const unset{9, ChatScope::k_team, text};
        ChatLine set = unset;
        set.spotted_agent = 3;
        std::vector<std::byte> const unset_dg = encodeChatLine(unset);
        std::vector<std::byte> const set_dg = encodeChatLine(set);
        // The same fixed part around the text for every length.
        if (text.empty()) header = unset_dg.size();
        EXPECT_EQ(unset_dg.size(), header + text.size()) << text.size();
        EXPECT_EQ(set_dg.size(), unset_dg.size() + 8) << text.size();
        EXPECT_EQ(unset_dg.back(), std::byte{0}) << "has_spot 0 closes an unset line";
        EXPECT_EQ(set_dg[set_dg.size() - 9], std::byte{1}) << "has_spot 1 precedes the u64";
        EXPECT_TRUE(std::equal(unset_dg.begin(), unset_dg.end() - 1, set_dg.begin()))
            << "the spot follows the unchanged text";
    }
}

TEST(MessagesTest, ChatLineDecodeRejectsAHasSpotByteAboveOne) {
    for (std::byte const flag : {std::byte{2}, std::byte{255}}) {
        std::vector<std::byte> dg = encodeChatLine(ChatLine{1, ChatScope::k_team, "hi"});
        dg.back() = flag;  // an unset line ends with its has_spot byte
        EXPECT_THROW(decodeChatLine(dg), std::runtime_error) << static_cast<int>(flag);
    }
}

TEST(MessagesTest, ChatLineDecodeRejectsAPayloadCutRightAfterTheText) {
    std::vector<std::byte> dg = encodeChatLine(ChatLine{1, ChatScope::k_all, "hi"});
    dg.pop_back();
    EXPECT_THROW(decodeChatLine(dg), std::runtime_error);
}

TEST(MessagesTest, ChatLineDecodeRejectsASpotFlagWithoutItsEightBytes) {
    ChatLine line{1, ChatScope::k_team, "hi"};
    line.spotted_agent = 0x0102030405060708ULL;
    std::vector<std::byte> const full = encodeChatLine(line);
    for (std::ptrdiff_t const trailing : {0, 7}) {
        std::vector<std::byte> const cut(full.begin(), full.end() - (8 - trailing));
        EXPECT_THROW(decodeChatLine(cut), std::runtime_error) << trailing;
    }
}

TEST(MessagesTest, ChatLineDecodeRejectsAWrongTypeTag) {
    ChatLine line{1, ChatScope::k_team, "hi"};
    line.spotted_agent = 5;
    std::vector<std::byte> dg = encodeChatLine(line);
    dg[0] = static_cast<std::byte>(MessageType::k_chat);
    EXPECT_THROW(decodeChatLine(dg), std::runtime_error);
}

TEST(MessagesTest, SpawnMarkersRoundTrip) {
    SpawnMarkerData const marker{-123'456, 789'012, -1000, 250, suit::SuitType::k_heavy};
    std::vector<SpawnMarkerEntryData> const entries = {
        SpawnMarkerEntryData{0, /*team_id=*/1, marker},
        SpawnMarkerEntryData{42, /*team_id=*/2,
                             SpawnMarkerData{10, -20, 0, -1000, suit::SuitType::k_medium}}};
    std::vector<std::byte> const list = encodeSpawnMarkers(entries);
    EXPECT_EQ(messageType(list), MessageType::k_spawn_markers);
    std::vector<SpawnMarkerEntryData> const decoded = decodeSpawnMarkers(list);
    ASSERT_EQ(decoded.size(), entries.size());
    EXPECT_EQ(decoded[0].agent_id, 0u);
    EXPECT_EQ(decoded[0].team_id, 1u);
    EXPECT_EQ(decoded[0].marker.x_mm, marker.x_mm);
    EXPECT_EQ(decoded[0].marker.dir_x_milli, marker.dir_x_milli);
    EXPECT_EQ(decoded[0].marker.suit, marker.suit);
    EXPECT_EQ(decoded[1].agent_id, 42u);
    EXPECT_EQ(decoded[1].team_id, 2u);
    EXPECT_EQ(decoded[1].marker.dir_y_milli, -1000);
    EXPECT_EQ(decoded[1].marker.suit, suit::SuitType::k_medium);

    // Cross-type decode is rejected, and a truncated body throws rather than
    // reading past the datagram.
    EXPECT_THROW(decodeSpawnMarkers(encodeHello()), std::runtime_error);
    std::vector<std::byte> truncated(list.begin(), list.begin() + 5);
    EXPECT_THROW(decodeSpawnMarkers(truncated), std::runtime_error);
}

// A marker's point is a decoded wire coordinate: +-k_max_wire_coordinate_mm decodes, one past
// it on either axis throws.
TEST(MessagesTest, SpawnMarkersDecodeBoundsTheCoordinates) {
    std::int64_t const k_max = k_max_wire_coordinate_mm;
    auto const list_of = [](std::int64_t x_mm, std::int64_t y_mm) {
        return encodeSpawnMarkers({SpawnMarkerEntryData{
            7, /*team_id=*/1, SpawnMarkerData{x_mm, y_mm, 1000, 0, suit::SuitType::k_light}}});
    };
    std::vector<SpawnMarkerEntryData> const edge = decodeSpawnMarkers(list_of(-k_max, k_max));
    ASSERT_EQ(edge.size(), 1u);
    EXPECT_EQ(edge[0].marker.x_mm, -k_max);
    EXPECT_EQ(edge[0].marker.y_mm, k_max);
    EXPECT_THROW((void)decodeSpawnMarkers(list_of(-k_max - 1, 0)), std::runtime_error);
    EXPECT_THROW((void)decodeSpawnMarkers(list_of(0, k_max + 1)), std::runtime_error);
}

// Every type byte inside [k_hello, k_num_messages) comes back as its own type; every byte
// outside it is rejected.
TEST(MessagesTest, TypeBytesInTheDenseRangeAreAcceptedAndOthersRejected) {
    for (int raw = 0; raw < 256; ++raw) {
        std::vector<std::byte> const dg{static_cast<std::byte>(raw)};
        bool const in_range = raw >= static_cast<int>(MessageType::k_hello) &&
                              raw < static_cast<int>(MessageType::k_num_messages);
        if (in_range) {
            EXPECT_EQ(static_cast<int>(messageType(dg)), raw);
        } else {
            EXPECT_THROW((void)messageType(dg), std::runtime_error) << raw;
        }
    }
}

// What decodeMatchEvent's std::runtime_error says about `dg`, "" when it decodes.
std::string matchEventError(std::vector<std::byte> const& dg) {
    try {
        (void)decodeMatchEvent(dg);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

// Match announcements are one-shots on the reliable stream: every field must
// survive the round trip, and a corrupt kind / truncated payload must be
// rejected outright rather than decoded into a guessed announcement.
TEST(MessagesTest, MatchEventRoundTripsAndRejectsMalformedPayloads) {
    MatchEventData const sent{MatchEventKind::k_elimination, 3, 11, 4, 2};
    std::vector<std::byte> const datagram = encodeMatchEvent(sent);
    EXPECT_EQ(messageType(datagram), MessageType::k_match_event);
    MatchEventData const got = decodeMatchEvent(datagram);
    EXPECT_EQ(got.kind, MatchEventKind::k_elimination);
    EXPECT_EQ(got.round_index, 3u);
    EXPECT_EQ(got.subject_agent, 11u);
    EXPECT_EQ(got.other_agent, 4u);
    EXPECT_EQ(got.winner_team, 2);

    EXPECT_THROW(decodeMatchEvent(encodeHello()), std::runtime_error);  // wrong type

    std::vector<std::byte> truncated = datagram;
    truncated.pop_back();
    EXPECT_THROW(decodeMatchEvent(truncated), std::runtime_error);

    std::vector<std::byte> bad_kind = datagram;
    bad_kind[1] = static_cast<std::byte>(99);
    EXPECT_THROW(decodeMatchEvent(bad_kind), std::runtime_error);

    // k_spectator_team is not a team a k_elimination event can name (only k_team_joined may).
    std::vector<std::byte> bad_team = datagram;
    // winner_team sits before the trailing detail, value 0, distance 0 and zone index -1 (one byte
    // each).
    std::size_t const team_at = bad_team.size() - 1 - 1 - 1 - 1 - 1;
    ASSERT_EQ(bad_team[team_at], std::byte{2}) << "test setup: the winner_team byte";
    bad_team[team_at] = static_cast<std::byte>(k_spectator_team);
    EXPECT_THROW(decodeMatchEvent(bad_team), std::runtime_error);
}

TEST(MessagesTest, MatchEventDistanceRoundTripsForEveryKind) {
    for (std::uint8_t k = 0; k <= static_cast<std::uint8_t>(MatchEventKind::k_countdown); ++k) {
        for (std::int32_t const distance : {0, 1, std::numeric_limits<std::int32_t>::max()}) {
            MatchEventData const sent{.kind = static_cast<MatchEventKind>(k),
                                      .round_index = 2,
                                      .subject_agent = 5,
                                      .other_agent = 6,
                                      .winner_team = 1,
                                      .detail = 2,
                                      .value = 0,
                                      .distance_mm = distance};
            EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(sent)), sent)
                << "kind " << int{k} << " distance " << distance;
        }
    }
}

TEST(MessagesTest, MatchEventDistanceAboveInt32MaxIsRejected) {
    MatchEventData const sent{.kind = MatchEventKind::k_kill,
                              .subject_agent = 5,
                              .other_agent = 6,
                              .winner_team = 1,
                              .distance_mm = 1};
    // The payload ends with distance_mm as a varint and zone_index as a zigzag varint (1 and -1
    // are one byte each): write another distance there.
    auto const with_distance = [&sent](std::uint64_t distance) {
        std::vector<std::byte> datagram = encodeMatchEvent(sent);
        datagram.resize(datagram.size() - 2);
        appendVarint(datagram, distance);
        appendZigzagVarint(datagram, k_flag_no_zone);
        return datagram;
    };
    EXPECT_EQ(decodeMatchEvent(with_distance(1)), sent) << "test setup: where the distance is";
    std::uint64_t const max = std::numeric_limits<std::int32_t>::max();
    EXPECT_EQ(matchEventError(with_distance(max + 1)), "net message: bad event distance");
}

// MatchEventKind has three flag kinds (5/6/7) -- all three round-trip, and decode
// still rejects anything past the current top of the range.
TEST(MessagesTest, MatchEventRoundTripsTheThreeFlagKindsAndRejectsAKindPastTheLast) {
    MatchEventData const taken{MatchEventKind::k_flag_taken, 5, 11, 0, 2};
    EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(taken)).kind, MatchEventKind::k_flag_taken);

    MatchEventData const returned{MatchEventKind::k_flag_returned, 5, 0, 0, 2};
    EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(returned)).kind, MatchEventKind::k_flag_returned);

    MatchEventData const captured{MatchEventKind::k_flag_captured, 5, 11, 0, 2};
    std::vector<std::byte> const captured_datagram = encodeMatchEvent(captured);
    MatchEventData const got = decodeMatchEvent(captured_datagram);
    EXPECT_EQ(got.kind, MatchEventKind::k_flag_captured);
    EXPECT_EQ(got.subject_agent, 11u);
    EXPECT_EQ(got.winner_team, 2);

    std::vector<std::byte> bad_kind = captured_datagram;
    bad_kind[1] =
        static_cast<std::byte>(static_cast<std::uint8_t>(MatchEventKind::k_flag_denial) + 1);
    EXPECT_THROW(decodeMatchEvent(bad_kind), std::runtime_error);
}

// MatchEventKind has four more kinds (8-11) alongside two fields
// (detail, value) -- all four round-trip with NON-ZERO detail/value (proving the wire actually
// carries them, not just leaves them at their zero default), and decode still rejects anything
// past the top of the range.
TEST(MessagesTest, MatchEventRoundTripsKillJoinLeaveAndTeamJoinedWithNonZeroDetailAndValue) {
    MatchEventData const kill{MatchEventKind::k_kill,       3, 9, 4, 1, /*detail=*/2,
                              /*value=*/k_kill_value_midair};
    MatchEventData const kill_got = decodeMatchEvent(encodeMatchEvent(kill));
    EXPECT_EQ(kill_got.kind, MatchEventKind::k_kill);
    EXPECT_EQ(kill_got.subject_agent, 9u);
    EXPECT_EQ(kill_got.other_agent, 4u);
    EXPECT_EQ(kill_got.winner_team, 1);
    EXPECT_EQ(kill_got.detail, 2);
    EXPECT_EQ(kill_got.value, k_kill_value_midair);

    MatchEventData const joined{MatchEventKind::k_player_joined,
                                0,
                                5,
                                0,
                                0,
                                /*detail=*/9,
                                /*value=*/123};
    MatchEventData const joined_got = decodeMatchEvent(encodeMatchEvent(joined));
    EXPECT_EQ(joined_got.kind, MatchEventKind::k_player_joined);
    EXPECT_EQ(joined_got.subject_agent, 5u);
    EXPECT_EQ(joined_got.detail, 9);
    EXPECT_EQ(joined_got.value, 123);

    MatchEventData const left{MatchEventKind::k_player_left,
                              0,
                              6,
                              0,
                              0,
                              /*detail=*/10,
                              /*value=*/456};
    MatchEventData const left_got = decodeMatchEvent(encodeMatchEvent(left));
    EXPECT_EQ(left_got.kind, MatchEventKind::k_player_left);
    EXPECT_EQ(left_got.subject_agent, 6u);
    EXPECT_EQ(left_got.detail, 10);
    EXPECT_EQ(left_got.value, 456);

    MatchEventData const team_joined{MatchEventKind::k_team_joined,
                                     0,
                                     8,
                                     0,
                                     3,
                                     /*detail=*/11,
                                     /*value=*/-99};
    MatchEventData const team_got = decodeMatchEvent(encodeMatchEvent(team_joined));
    EXPECT_EQ(team_got.kind, MatchEventKind::k_team_joined);
    EXPECT_EQ(team_got.subject_agent, 8u);
    EXPECT_EQ(team_got.winner_team, 3);
    EXPECT_EQ(team_got.detail, 11);
    EXPECT_EQ(team_got.value, -99);

    std::vector<std::byte> bad_kind = encodeMatchEvent(team_joined);
    bad_kind[1] =
        static_cast<std::byte>(static_cast<std::uint8_t>(MatchEventKind::k_flag_denial) + 1);
    EXPECT_THROW(decodeMatchEvent(bad_kind), std::runtime_error);
}

// k_countdown round-trips each value it carries, and decode rejects a kind byte past the last kind.
TEST(MessagesTest, MatchEventCountdownRoundTripsEachValueAndAKindPastTheLastIsRejected) {
    for (std::int32_t const value : {3, 2, 1, 0}) {
        MatchEventData sent;
        sent.kind = MatchEventKind::k_countdown;
        sent.round_index = 4;
        sent.value = value;
        std::vector<std::byte> const datagram = encodeMatchEvent(sent);
        MatchEventData const got = decodeMatchEvent(datagram);
        EXPECT_EQ(got.kind, MatchEventKind::k_countdown);
        EXPECT_EQ(got.round_index, 4u);
        EXPECT_EQ(got.value, value);
        EXPECT_EQ(got.subject_agent, 0u);
        EXPECT_EQ(got.other_agent, 0u);
        EXPECT_EQ(got.winner_team, 0);
        EXPECT_EQ(got.detail, 0);

        std::vector<std::byte> bad_kind = datagram;
        bad_kind[1] =
            static_cast<std::byte>(static_cast<std::uint8_t>(MatchEventKind::k_flag_denial) + 1);
        EXPECT_THROW(decodeMatchEvent(bad_kind), std::runtime_error);
    }
}

TEST(MessagesTest, MatchEventRoundTripsFlagDroppedAndRejectsAKindPastTheLast) {
    MatchEventData const dropped{MatchEventKind::k_flag_dropped, 5, 11, 0, 2, /*detail=*/0};
    MatchEventData const dropped_got = decodeMatchEvent(encodeMatchEvent(dropped));
    EXPECT_EQ(dropped_got.kind, MatchEventKind::k_flag_dropped);
    EXPECT_EQ(dropped_got.subject_agent, 11u);
    EXPECT_EQ(dropped_got.winner_team, 2);
    EXPECT_EQ(dropped_got.detail, 0);

    MatchEventData const thrown{MatchEventKind::k_flag_dropped, 5, 11, 0, 2, /*detail=*/1};
    std::vector<std::byte> const thrown_datagram = encodeMatchEvent(thrown);
    MatchEventData const thrown_got = decodeMatchEvent(thrown_datagram);
    EXPECT_EQ(thrown_got.kind, MatchEventKind::k_flag_dropped);
    EXPECT_EQ(thrown_got.detail, 1);

    std::vector<std::byte> bad_kind = thrown_datagram;
    bad_kind[1] =
        static_cast<std::byte>(static_cast<std::uint8_t>(MatchEventKind::k_flag_denial) + 1);
    EXPECT_THROW(decodeMatchEvent(bad_kind), std::runtime_error);
}

// k_flag_denial: subject = grabber/returner, other = the denied enemy (0 allowed), winner_team =
// the flag's team, detail 0 denial / 1 clutch return, value = margin in ms in [0, 450].
TEST(MessagesTest, MatchEventFlagDenialRoundTripsBothDetailsAndTheMarginBounds) {
    for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}}) {
        for (std::int32_t const value : {0, 450}) {
            for (std::uint64_t const other : {std::uint64_t{0}, std::uint64_t{4}}) {
                MatchEventData const sent{.kind = MatchEventKind::k_flag_denial,
                                          .round_index = 2,
                                          .subject_agent = 9,
                                          .other_agent = other,
                                          .winner_team = 1,
                                          .detail = detail,
                                          .value = value,
                                          .distance_mm = 0};
                std::vector<std::byte> const datagram = encodeMatchEvent(sent);
                EXPECT_EQ(messageType(datagram), MessageType::k_match_event);
                EXPECT_EQ(decodeMatchEvent(datagram), sent)
                    << "detail " << int{detail} << " value " << value << " other " << other;
            }
        }
    }
}

TEST(MessagesTest, MatchEventFlagDenialWithADetailAboveOneIsRejected) {
    MatchEventData const sent{.kind = MatchEventKind::k_flag_denial,
                              .subject_agent = 9,
                              .other_agent = 4,
                              .winner_team = 1,
                              .detail = 1,
                              .value = 120};
    std::vector<std::byte> datagram = encodeMatchEvent(sent);
    // detail sits before the trailing value varint (120 zigzags to 240: 2 bytes), distance 0
    // (1 byte) and zone index -1 (1 byte).
    std::size_t const detail_at = datagram.size() - 2 - 1 - 1 - 1;
    ASSERT_EQ(datagram[detail_at], std::byte{1}) << "test setup: the detail byte";
    for (std::uint8_t const bad : {std::uint8_t{2}, std::uint8_t{255}}) {
        datagram[detail_at] = static_cast<std::byte>(bad);
        EXPECT_THROW(decodeMatchEvent(datagram), std::runtime_error) << int{bad};
    }
}

TEST(MessagesTest, MatchEventKindPastFlagDenialIsRejectedOnAFlagDenialDatagram) {
    MatchEventData const sent{.kind = MatchEventKind::k_flag_denial,
                              .subject_agent = 9,
                              .other_agent = 4,
                              .winner_team = 1};
    std::vector<std::byte> datagram = encodeMatchEvent(sent);
    ASSERT_EQ(datagram[1], static_cast<std::byte>(MatchEventKind::k_flag_denial))
        << "test setup: the kind byte";
    datagram[1] =
        static_cast<std::byte>(static_cast<std::uint8_t>(MatchEventKind::k_flag_denial) + 1);
    EXPECT_THROW(decodeMatchEvent(datagram), std::runtime_error);
}

// A join refusal names a reason the client can act on (a full server, a /kick), and decode
// rejects a reason byte it cannot mean.
TEST(MessagesTest, JoinRefusalRoundTripsAndRejectsAnUnknownReason) {
    for (JoinRefusalReason const reason :
         {JoinRefusalReason::k_server_full, JoinRefusalReason::k_kicked}) {
        std::vector<std::byte> const dg = encodeJoinRefused(reason);
        ASSERT_EQ(messageType(dg), MessageType::k_join_refused);
        EXPECT_EQ(decodeJoinRefused(dg), reason);
    }
    std::vector<std::byte> const datagram = encodeJoinRefused(JoinRefusalReason::k_server_full);

    EXPECT_THROW(decodeJoinRefused(encodeHello()), std::runtime_error);  // wrong type
    std::vector<std::byte> bad_reason = datagram;
    bad_reason[1] = static_cast<std::byte>(0);
    EXPECT_THROW(decodeJoinRefused(bad_reason), std::runtime_error);
    EXPECT_THROW(decodeJoinRefused({datagram[0]}), std::runtime_error);  // truncated
}

// A respawn refusal round-trips each of its four reasons; decode rejects a wrong tag, a missing
// or unknown reason byte, and does not read past the reason byte.
TEST(MessagesTest, RespawnRefusalRoundTripsEveryReason) {
    for (RespawnRefusalReason const reason :
         {RespawnRefusalReason::k_no_spot, RespawnRefusalReason::k_no_lives,
          RespawnRefusalReason::k_suit_full, RespawnRefusalReason::k_round}) {
        std::vector<std::byte> const dg = encodeRespawnRefused(reason);
        ASSERT_EQ(messageType(dg), MessageType::k_respawn_refused);
        EXPECT_EQ(decodeRespawnRefused(dg), reason);
    }
}

TEST(MessagesTest, RespawnRefusalDecodeRejectsWrongTagMissingAndUnknownReason) {
    std::vector<std::byte> const dg = encodeRespawnRefused(RespawnRefusalReason::k_round);
    EXPECT_THROW(decodeRespawnRefused(encodeHello()), std::runtime_error);
    EXPECT_THROW(decodeRespawnRefused(encodeJoinRefused(JoinRefusalReason::k_server_full)),
                 std::runtime_error);
    EXPECT_THROW(decodeRespawnRefused({}), std::runtime_error);
    EXPECT_THROW(decodeRespawnRefused({dg[0]}), std::runtime_error);
    std::vector<std::byte> unknown = dg;
    unknown[1] = static_cast<std::byte>(4);
    EXPECT_THROW(decodeRespawnRefused(unknown), std::runtime_error);
}

TEST(MessagesTest, RespawnRefusalDecodeIgnoresTrailingBytes) {
    std::vector<std::byte> dg = encodeRespawnRefused(RespawnRefusalReason::k_suit_full);
    dg.push_back(static_cast<std::byte>(0xFF));
    dg.push_back(static_cast<std::byte>(7));
    EXPECT_EQ(decodeRespawnRefused(dg), RespawnRefusalReason::k_suit_full);
}

// TeamAssignedData's `forced` flag round trips both ways, a forced move to
// the spectator sentinel is carried, and a forced byte other than 0/1 throws.
TEST(MessagesTest, TeamAssignedRoundTripsTheForcedFlag) {
    for (bool const forced : {false, true}) {
        TeamAssignedData const decoded = decodeTeamAssigned(
            encodeTeamAssigned(TeamAssignedData{.team_id = 2, .forced = forced}));
        EXPECT_EQ(decoded.team_id, 2);
        EXPECT_EQ(decoded.forced, forced);
    }
    TeamAssignedData const spec = decodeTeamAssigned(
        encodeTeamAssigned(TeamAssignedData{.team_id = k_spectator_team, .forced = true}));
    EXPECT_EQ(spec.team_id, k_spectator_team);
    EXPECT_TRUE(spec.forced);
}

TEST(MessagesTest, TeamAssignedRejectsAForcedByteOtherThanZeroOrOne) {
    std::vector<std::byte> datagram =
        encodeTeamAssigned(TeamAssignedData{.team_id = 1, .forced = true});
    ASSERT_GE(datagram.size(), 3u);  // type, team_id, forced
    datagram[2] = std::byte{2};
    EXPECT_THROW(decodeTeamAssigned(datagram), std::runtime_error);
}

// The suicide request carries nothing but its type -- who is asking is the
// transport's PeerId.
TEST(MessagesTest, SuicideRequestIsATypeByteOnly) {
    std::vector<std::byte> const datagram = encodeSuicideRequest();
    ASSERT_EQ(messageType(datagram), MessageType::k_suicide_request);
    EXPECT_EQ(datagram.size(), 1u);
}

// SPAWN NOW's release carries nothing but its type.
TEST(MessagesTest, SpawnReleaseIsATypeByteOnly) {
    std::vector<std::byte> const datagram = encodeSpawnRelease();
    ASSERT_EQ(messageType(datagram), MessageType::k_spawn_release);
    EXPECT_EQ(datagram.size(), 1u);
}

// -- k_overview / k_overview_terrain -----------------------------------------------------
//
// Little-endian raw-byte helpers, and hand-built (but never magic-offset) malformed datagrams --
// each corrupted datagram is assembled the same way the encoder would build it (pushing one field
// at a time), so the index of the byte under test is wherever the previous pushes left it, never
// a hardcoded number.

void appendU16LE(std::vector<std::byte>& out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFF));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
}
void appendI32LE(std::vector<std::byte>& out, std::int32_t v) {
    auto const u = static_cast<std::uint32_t>(v);
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xFF));
}
void appendI64LE(std::vector<std::byte>& out, std::int64_t v) {
    auto const u = static_cast<std::uint64_t>(v);
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xFF));
}
void appendU64LE(std::vector<std::byte>& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
}
void appendI16LE(std::vector<std::byte>& out, std::int16_t v) {
    auto const u = static_cast<std::uint16_t>(v);
    appendU16LE(out, u);
}

OverviewAgent makeOverviewAgent(std::uint64_t id, bool is_viewer) {
    OverviewAgent a;
    a.agent_id = id;
    a.x_mm = 1000 + static_cast<std::int32_t>(id);
    a.y_mm = -2000;
    a.heading_milli_x = 600;
    a.heading_milli_y = 800;
    a.team_id = 2;
    a.suit = suit::SuitType::k_medium;
    a.is_viewer = is_viewer;
    return a;
}
OverviewShot makeOverviewShot(std::int32_t x_mm, weapon::ProjectileType kind) {
    OverviewShot s;
    s.x_mm = x_mm;
    s.y_mm = -50;
    s.kind = kind;
    return s;
}
OverviewBlast makeOverviewBlast(std::int32_t x_mm, std::int64_t age_ns,
                                weapon::ProjectileType kind) {
    OverviewBlast b;
    b.x_mm = x_mm;
    b.y_mm = 30;
    b.radius_mm = 1500;
    b.age_ns = age_ns;
    b.kind = kind;
    return b;
}
OverviewFlag makeOverviewFlag(std::int32_t x_mm, std::uint8_t team_id, bool at_home) {
    OverviewFlag f;
    f.x_mm = x_mm;
    f.y_mm = -30;
    f.stand_x_mm = x_mm + 5;
    f.stand_y_mm = -25;
    f.team_id = team_id;
    f.at_home = at_home;
    return f;
}

// Header only, per overview/overview.hpp's wire layout: type | tick_ns | map_width_mm |
// map_depth_mm | agent_count -- the caller appends whatever (if anything) it wants to claim.
std::vector<std::byte> overviewHeader(std::uint8_t agent_count) {
    std::vector<std::byte> out;
    out.push_back(static_cast<std::byte>(MessageType::k_overview));
    appendI64LE(out, 0);
    appendI32LE(out, 1000);
    appendI32LE(out, 1000);
    out.push_back(static_cast<std::byte>(agent_count));
    return out;
}

TEST(MessagesTest, OverviewRequestIsATypeByteOnly) {
    std::vector<std::byte> const datagram = encodeOverviewRequest();
    EXPECT_EQ(messageType(datagram), MessageType::k_overview_request);
    EXPECT_EQ(datagram.size(), 1u);
}

TEST(MessagesTest, OverviewRoundTripsAgentsShotsAndBlastsWithIsViewerAndNegativeAge) {
    OverviewFrame frame;
    frame.tick_ns = 123'456'789;
    frame.map_width_mm = 16'000;
    frame.map_depth_mm = 16'000;
    frame.agents = {makeOverviewAgent(5, false), makeOverviewAgent(7, true)};
    frame.shots = {makeOverviewShot(10, weapon::ProjectileType::k_bullet_light),
                   makeOverviewShot(20, weapon::ProjectileType::k_mortar_shell),
                   makeOverviewShot(30, weapon::ProjectileType::k_disc)};
    // Negative age preserved; a non-default kind proves OverviewBlast::kind round-trips too.
    frame.blasts = {makeOverviewBlast(40, -250'000'000, weapon::ProjectileType::k_mortar_shell)};
    frame.flags = {makeOverviewFlag(-50, 0, true)};

    std::vector<std::byte> const dg = encodeOverview(frame);
    EXPECT_EQ(messageType(dg), MessageType::k_overview);
    EXPECT_EQ(decodeOverview(dg), frame);
}

TEST(MessagesTest, OverviewBeamsAreNotEncodedAndEverythingElseRoundTrips) {
    OverviewFrame frame;
    frame.tick_ns = 987'654'321;
    frame.map_width_mm = 16'000;
    frame.map_depth_mm = 12'000;
    frame.agents = {makeOverviewAgent(3, true)};
    frame.shots = {makeOverviewShot(10, weapon::ProjectileType::k_rail_slug)};
    frame.blasts = {makeOverviewBlast(40, 1'000, weapon::ProjectileType::k_disc)};
    frame.flags = {makeOverviewFlag(-50, 1, false)};
    OverviewBeam beam;
    beam.round_id = 77;
    beam.start_x_mm = -100;
    beam.start_y_mm = 200;
    beam.end_x_mm = 3000;
    beam.end_y_mm = -4000;
    beam.age_ns = 5'000'000;
    beam.owner = 3;
    beam.owner_team = 1;
    frame.beams = {beam, beam};

    OverviewFrame expected = frame;
    expected.beams.clear();
    EXPECT_EQ(decodeOverview(encodeOverview(frame)), expected);
    EXPECT_EQ(encodeOverview(frame), encodeOverview(expected));
}

TEST(MessagesTest, OverviewShotOwnerFieldsAreNotEncodedAndDecodeAsZero) {
    OverviewFrame frame;
    frame.tick_ns = 42'000'000;
    frame.map_width_mm = 16'000;
    frame.map_depth_mm = 12'000;
    frame.agents = {makeOverviewAgent(3, true)};
    frame.shots = {makeOverviewShot(10, weapon::ProjectileType::k_bullet_light),
                   makeOverviewShot(20, weapon::ProjectileType::k_disc)};
    frame.shots[0].owner = 3;
    frame.shots[0].owner_team = 1;
    frame.shots[1].owner = 0xFFFF'FFFF'0000'0009ULL;
    frame.shots[1].owner_team = 2;
    frame.blasts = {makeOverviewBlast(40, 1'000, weapon::ProjectileType::k_disc)};
    frame.flags = {makeOverviewFlag(-50, 1, false)};

    OverviewFrame expected = frame;
    for (OverviewShot& shot : expected.shots) {
        shot.owner = 0;
        shot.owner_team = 0;
    }
    EXPECT_EQ(decodeOverview(encodeOverview(frame)), expected);
    EXPECT_EQ(encodeOverview(frame), encodeOverview(expected));
}

TEST(MessagesTest, OverviewRoundTripsWithZeroOneAndEightFlags) {
    auto frame_with_flags = [](std::size_t count) {
        OverviewFrame frame;
        frame.tick_ns = 1;
        frame.map_width_mm = 1000;
        frame.map_depth_mm = 1000;
        for (std::size_t i = 0; i < count; ++i) {
            frame.flags.push_back(makeOverviewFlag(-static_cast<std::int32_t>(i), 0, i % 2 == 0));
        }
        return frame;
    };

    EXPECT_EQ(decodeOverview(encodeOverview(frame_with_flags(0))), frame_with_flags(0));
    EXPECT_EQ(decodeOverview(encodeOverview(frame_with_flags(1))), frame_with_flags(1));
    EXPECT_EQ(decodeOverview(encodeOverview(frame_with_flags(k_overview_flag_cap))),
              frame_with_flags(k_overview_flag_cap));
}

TEST(MessagesTest, AnOverviewKeepsTheTeamEachFlagBelongsTo) {
    auto const flag = [](std::uint8_t team, std::int32_t zone_index, std::uint8_t owner) {
        FlagState f;
        f.spawn.team_id = team;
        f.spawn.zone_index = zone_index;
        f.live.owner_team = owner;
        return f;
    };
    WorldState world;
    world.flags = {flag(0, 0, 0), flag(0, 1, 1), flag(0, 2, 2), flag(0, k_flag_no_zone, 0),
                   flag(1, k_flag_no_zone, 0)};
    OverviewFrame const frame = buildOverviewFrame(world, GameMap{}, std::nullopt);

    OverviewFrame const got = decodeOverview(encodeOverview(frame));

    std::vector<int> teams;
    for (OverviewFlag const& f : got.flags) teams.push_back(f.team_id);
    EXPECT_EQ(teams, (std::vector<int>{0, 1, 2, 0, 1}));
}

TEST(MessagesTest, OverviewRoundTripsAtEveryCap) {
    OverviewFrame frame;
    frame.tick_ns = 1;
    frame.map_width_mm = 1000;
    frame.map_depth_mm = 2000;
    for (std::uint64_t i = 0; i < k_overview_agent_cap; ++i) {
        frame.agents.push_back(makeOverviewAgent(i, i == 0));
    }
    for (std::int32_t i = 0; i < static_cast<std::int32_t>(k_overview_shot_cap); ++i) {
        frame.shots.push_back(makeOverviewShot(i, weapon::ProjectileType::k_ball));
    }
    for (std::int32_t i = 0; i < static_cast<std::int32_t>(k_overview_blast_cap); ++i) {
        frame.blasts.push_back(makeOverviewBlast(i, i, weapon::ProjectileType::k_grenade));
    }
    EXPECT_EQ(decodeOverview(encodeOverview(frame)), frame);
}

TEST(MessagesTest, OverviewEncodeTruncatesOverCapKeepingTheFirstEntries) {
    OverviewFrame frame;
    frame.tick_ns = 1;
    frame.map_width_mm = 1000;
    frame.map_depth_mm = 2000;
    for (std::uint64_t i = 0; i < k_overview_agent_cap + 3; ++i) {
        frame.agents.push_back(makeOverviewAgent(i, false));
    }
    for (std::int32_t i = 0; i < static_cast<std::int32_t>(k_overview_shot_cap) + 3; ++i) {
        frame.shots.push_back(makeOverviewShot(i, weapon::ProjectileType::k_ball));
    }
    for (std::int32_t i = 0; i < static_cast<std::int32_t>(k_overview_blast_cap) + 3; ++i) {
        frame.blasts.push_back(makeOverviewBlast(i, i, weapon::ProjectileType::k_ball));
    }

    OverviewFrame const decoded = decodeOverview(encodeOverview(frame));
    ASSERT_EQ(decoded.agents.size(), k_overview_agent_cap);
    ASSERT_EQ(decoded.shots.size(), k_overview_shot_cap);
    ASSERT_EQ(decoded.blasts.size(), k_overview_blast_cap);
    for (std::size_t i = 0; i < k_overview_agent_cap; ++i) {
        EXPECT_EQ(decoded.agents[i].agent_id, i) << "index " << i;
    }
    for (std::size_t i = 0; i < k_overview_shot_cap; ++i) {
        EXPECT_EQ(decoded.shots[i].x_mm, static_cast<std::int32_t>(i)) << "index " << i;
    }
    for (std::size_t i = 0; i < k_overview_blast_cap; ++i) {
        EXPECT_EQ(decoded.blasts[i].x_mm, static_cast<std::int32_t>(i)) << "index " << i;
    }
}

// Flags get the same encode-side truncation discipline as agents/shots/blasts (overview/
// overview.hpp's encodeOverview doc: "Each vector is truncated to its k_overview_*_cap"), checked
// here on a hand-built OverviewFrame that carries more than the cap directly (buildOverviewFrame
// already caps at 8, so this exercises the wire boundary's own defence independently of it).
TEST(MessagesTest, OverviewEncodeTruncatesFlagsOverCapKeepingTheFirstEntries) {
    OverviewFrame frame;
    frame.tick_ns = 1;
    frame.map_width_mm = 1000;
    frame.map_depth_mm = 2000;
    for (std::size_t i = 0; i < k_overview_flag_cap + 3; ++i) {
        frame.flags.push_back(makeOverviewFlag(-static_cast<std::int32_t>(i), 0, true));
    }

    OverviewFrame const decoded = decodeOverview(encodeOverview(frame));
    ASSERT_EQ(decoded.flags.size(), k_overview_flag_cap);
    for (std::size_t i = 0; i < k_overview_flag_cap; ++i) {
        EXPECT_EQ(decoded.flags[i].x_mm, -static_cast<std::int32_t>(i)) << "index " << i;
    }
}

TEST(MessagesTest, OverviewDecodeRejectsWrongTagAndTruncationAfterAgentCount) {
    EXPECT_THROW(decodeOverview(encodeHello()), std::runtime_error);

    // agent_count claims 1 agent but not one byte of agent data follows.
    std::vector<std::byte> const truncated = overviewHeader(1);
    EXPECT_THROW(decodeOverview(truncated), std::runtime_error);
}

TEST(MessagesTest, OverviewDecodeRejectsAnAgentCountByteAboveTheCap) {
    std::vector<std::byte> const over_cap =
        overviewHeader(static_cast<std::uint8_t>(k_overview_agent_cap + 1));
    EXPECT_THROW(decodeOverview(over_cap), std::runtime_error);
}

TEST(MessagesTest, OverviewDecodeRejectsAnOutOfRangeSuitByte) {
    std::vector<std::byte> bad_suit = overviewHeader(1);
    appendU64LE(bad_suit, 1);          // agent_id
    appendI32LE(bad_suit, 0);          // x_mm
    appendI32LE(bad_suit, 0);          // y_mm
    appendI16LE(bad_suit, 0);          // heading_milli_x
    appendI16LE(bad_suit, 0);          // heading_milli_y
    bad_suit.push_back(std::byte{0});  // team_id
    bad_suit.push_back(
        static_cast<std::byte>(toUnderlying(suit::SuitType::k_count)));  // suit: out of range
    bad_suit.push_back(std::byte{0});                                    // is_viewer
    bad_suit.push_back(std::byte{0});                                    // shot_count
    bad_suit.push_back(std::byte{0});                                    // blast_count
    EXPECT_THROW(decodeOverview(bad_suit), std::runtime_error);
}

// Locates the one wire byte that differs between two encodings that differ only in their suit,
// so the k_count boundary can be probed without restating the wire layout.
std::optional<std::size_t> onlyDifferingByte(std::vector<std::byte> const& a,
                                             std::vector<std::byte> const& b) {
    if (a.size() != b.size()) return std::nullopt;
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i] == b[i]) continue;
        if (found) return std::nullopt;
        found = i;
    }
    return found;
}

std::byte const k_suit_count_byte = static_cast<std::byte>(toUnderlying(suit::SuitType::k_count));
std::byte const k_last_suit_byte =
    static_cast<std::byte>(toUnderlying(suit::SuitType::k_count) - 1);

TEST(MessagesTest, SpawnRequestDecodeRejectsSuitCountAndAcceptsTheLastSuit) {
    Loadout light = defaultLoadout(suit::SuitType::k_light);
    Loadout medium = light;
    medium.suit = suit::SuitType::k_medium;
    std::vector<std::byte> const a = encodeSpawnRequest(SpawnRequestData{light, 0, 0});
    std::vector<std::byte> const b = encodeSpawnRequest(SpawnRequestData{medium, 0, 0});
    std::optional<std::size_t> const at = onlyDifferingByte(a, b);
    ASSERT_TRUE(at.has_value()) << "test setup: the suit is one wire byte";

    std::vector<std::byte> bad = a;
    bad[*at] = k_suit_count_byte;
    EXPECT_THROW(decodeSpawnRequest(bad), std::runtime_error);

    std::vector<std::byte> last = a;
    last[*at] = k_last_suit_byte;
    EXPECT_EQ(decodeSpawnRequest(last).loadout.suit,
              static_cast<suit::SuitType>(toUnderlying(suit::SuitType::k_count) - 1));
}

TEST(MessagesTest, SpawnMarkersDecodeRejectsSuitCountAndAcceptsTheLastSuit) {
    SpawnMarkerEntryData light{1, 0, SpawnMarkerData{10, -20, 0, -1000, suit::SuitType::k_light}};
    SpawnMarkerEntryData medium = light;
    medium.marker.suit = suit::SuitType::k_medium;
    std::vector<std::byte> const a = encodeSpawnMarkers({light});
    std::vector<std::byte> const b = encodeSpawnMarkers({medium});
    std::optional<std::size_t> const at = onlyDifferingByte(a, b);
    ASSERT_TRUE(at.has_value()) << "test setup: the suit is one wire byte";

    std::vector<std::byte> bad = a;
    bad[*at] = k_suit_count_byte;
    EXPECT_THROW(decodeSpawnMarkers(bad), std::runtime_error);

    std::vector<std::byte> last = a;
    last[*at] = k_last_suit_byte;
    std::vector<SpawnMarkerEntryData> const decoded = decodeSpawnMarkers(last);
    ASSERT_EQ(decoded.size(), 1u);
    EXPECT_EQ(decoded[0].marker.suit,
              static_cast<suit::SuitType>(toUnderlying(suit::SuitType::k_count) - 1));
}

// The boundary below the rejected k_count byte: the last valid suit decodes.
TEST(MessagesTest, OverviewDecodeAcceptsTheLastValidSuitByte) {
    OverviewFrame frame;
    frame.map_width_mm = 1000;
    frame.map_depth_mm = 1000;
    OverviewAgent agent = makeOverviewAgent(1, false);
    agent.suit = static_cast<suit::SuitType>(toUnderlying(suit::SuitType::k_count) - 1);
    frame.agents = {agent};
    EXPECT_EQ(decodeOverview(encodeOverview(frame)), frame);
}

TEST(MessagesTest, OverviewDecodeRejectsAnOutOfRangeTeamIdByte) {
    std::vector<std::byte> bad_team = overviewHeader(1);
    appendU64LE(bad_team, 1);
    appendI32LE(bad_team, 0);
    appendI32LE(bad_team, 0);
    appendI16LE(bad_team, 0);
    appendI16LE(bad_team, 0);
    bad_team.push_back(static_cast<std::byte>(k_max_teams + 1));  // team_id: out of range
    bad_team.push_back(std::byte{0});                             // suit (valid: k_light)
    bad_team.push_back(std::byte{0});                             // is_viewer
    bad_team.push_back(std::byte{0});                             // shot_count
    bad_team.push_back(std::byte{0});                             // blast_count
    EXPECT_THROW(decodeOverview(bad_team), std::runtime_error);
}

TEST(MessagesTest, OverviewDecodeRejectsAnOutOfRangeShotKindByte) {
    std::vector<std::byte> bad_kind = overviewHeader(0);  // no agents
    bad_kind.push_back(std::byte{1});                     // shot_count = 1
    appendI32LE(bad_kind, 0);                             // x_mm
    appendI32LE(bad_kind, 0);                             // y_mm
    bad_kind.push_back(static_cast<std::byte>(
        toUnderlying(weapon::ProjectileType::k_count)));  // kind: out of range
    bad_kind.push_back(std::byte{0});                     // blast_count
    EXPECT_THROW(decodeOverview(bad_kind), std::runtime_error);
}

// The same range check applies to a blast's own trailing kind byte, a separate decode path from
// a shot's (checked above) -- both must be rejected independently.
TEST(MessagesTest, OverviewDecodeRejectsAnOutOfRangeBlastKindByte) {
    std::vector<std::byte> bad_kind = overviewHeader(0);  // no agents
    bad_kind.push_back(std::byte{0});                     // shot_count = 0
    bad_kind.push_back(std::byte{1});                     // blast_count = 1
    appendI32LE(bad_kind, 0);                             // x_mm
    appendI32LE(bad_kind, 0);                             // y_mm
    appendI32LE(bad_kind, 1000);                          // radius_mm
    appendI64LE(bad_kind, 0);                             // age_ns
    bad_kind.push_back(static_cast<std::byte>(
        toUnderlying(weapon::ProjectileType::k_count)));  // kind: out of range
    EXPECT_THROW(decodeOverview(bad_kind), std::runtime_error);
}

// Header through an empty agent/shot/blast section, so the appended bytes land squarely in the
// flag rows -- per overview/overview.hpp's wire layout, flags are the last section.
std::vector<std::byte> overviewHeaderNoFlagsYet() {
    std::vector<std::byte> out = overviewHeader(0);  // no agents
    out.push_back(std::byte{0});                     // shot_count = 0
    out.push_back(std::byte{0});                     // blast_count = 0
    return out;
}

TEST(MessagesTest, OverviewDecodeRejectsATruncatedFlagRow) {
    std::vector<std::byte> truncated = overviewHeaderNoFlagsYet();
    truncated.push_back(std::byte{1});  // flag_count = 1, but no flag data follows
    EXPECT_THROW(decodeOverview(truncated), std::runtime_error);
}

// Same cap discipline decodeOverview applies to agent_count (see
// OverviewDecodeRejectsAnAgentCountByteAboveTheCap above) applies to flag_count too -- the doc
// names all four caps together.
TEST(MessagesTest, OverviewDecodeRejectsAFlagCountByteAboveTheCap) {
    std::vector<std::byte> over_cap = overviewHeaderNoFlagsYet();
    over_cap.push_back(static_cast<std::byte>(k_overview_flag_cap + 1));
    EXPECT_THROW(decodeOverview(over_cap), std::runtime_error);
}

TEST(MessagesTest, OverviewDecodeRejectsAnOutOfRangeAtHomeByte) {
    std::vector<std::byte> bad_flag = overviewHeaderNoFlagsYet();
    bad_flag.push_back(std::byte{1});  // flag_count = 1
    appendI32LE(bad_flag, 0);          // x_mm
    appendI32LE(bad_flag, 0);          // y_mm
    appendI32LE(bad_flag, 0);          // stand_x_mm
    appendI32LE(bad_flag, 0);          // stand_y_mm
    bad_flag.push_back(std::byte{0});  // team_id
    bad_flag.push_back(std::byte{2});  // at_home: out of range
    EXPECT_THROW(decodeOverview(bad_flag), std::runtime_error);
}

// decodeOverview's own doc: "team_id > k_max_teams (agents and flags)" -- the agent side is
// checked by OverviewDecodeRejectsAnOutOfRangeTeamIdByte above; a flag's own team_id byte gets the
// same range check independently.
TEST(MessagesTest, OverviewDecodeRejectsAnOutOfRangeFlagTeamIdByte) {
    std::vector<std::byte> bad_flag = overviewHeaderNoFlagsYet();
    bad_flag.push_back(std::byte{1});                             // flag_count = 1
    appendI32LE(bad_flag, 0);                                     // x_mm
    appendI32LE(bad_flag, 0);                                     // y_mm
    appendI32LE(bad_flag, 0);                                     // stand_x_mm
    appendI32LE(bad_flag, 0);                                     // stand_y_mm
    bad_flag.push_back(static_cast<std::byte>(k_max_teams + 1));  // team_id: out of range
    bad_flag.push_back(std::byte{0});                             // at_home (valid)
    EXPECT_THROW(decodeOverview(bad_flag), std::runtime_error);
}

TEST(MessagesTest, OverviewTerrainRequestIsATypeByteOnly) {
    std::vector<std::byte> const datagram = encodeOverviewTerrainRequest();
    EXPECT_EQ(messageType(datagram), MessageType::k_overview_terrain_request);
    EXPECT_EQ(datagram.size(), 1u);
}

TEST(MessagesTest, OverviewTerrainRoundTripsAt48x48ByteExactAndAt1x1) {
    OverviewTerrain big;
    big.cols = 48;
    big.rows = 48;
    big.map_width_mm = 48'000;
    big.map_depth_mm = 48'000;
    big.shade.resize(48u * 48u);
    for (std::size_t i = 0; i < big.shade.size(); ++i) {
        big.shade[i] = static_cast<std::uint8_t>(i % 256);
    }
    std::vector<std::byte> const dg = encodeOverviewTerrain(big);
    EXPECT_EQ(messageType(dg), MessageType::k_overview_terrain);
    OverviewTerrain const round = decodeOverviewTerrain(dg);
    EXPECT_EQ(round.cols, big.cols);
    EXPECT_EQ(round.rows, big.rows);
    EXPECT_EQ(round.map_width_mm, big.map_width_mm);
    EXPECT_EQ(round.map_depth_mm, big.map_depth_mm);
    EXPECT_EQ(round.shade, big.shade);

    OverviewTerrain one;
    one.cols = 1;
    one.rows = 1;
    one.map_width_mm = 500;
    one.map_depth_mm = 500;
    one.shade = {200};
    OverviewTerrain const round_one = decodeOverviewTerrain(encodeOverviewTerrain(one));
    EXPECT_EQ(round_one.cols, 1u);
    EXPECT_EQ(round_one.rows, 1u);
    EXPECT_EQ(round_one.shade, one.shade);
}

TEST(MessagesTest, OverviewTerrainDecodeRejectsWrongTagOutOfRangeColsAndBadLength) {
    EXPECT_THROW(decodeOverviewTerrain(encodeHello()), std::runtime_error);

    // Header only, per world/overview_terrain.hpp's wire layout: type | map_width_mm |
    // map_depth_mm | cols | rows -- the caller appends whatever shade bytes (if any) it wants.
    auto const terrain_header = [](std::uint16_t cols, std::uint16_t rows) {
        std::vector<std::byte> out;
        out.push_back(static_cast<std::byte>(MessageType::k_overview_terrain));
        appendI32LE(out, 1000);
        appendI32LE(out, 1000);
        appendU16LE(out, cols);
        appendU16LE(out, rows);
        return out;
    };

    // cols = 0 is outside [1, 128] -- no shade bytes needed for the range check to fire.
    EXPECT_THROW(decodeOverviewTerrain(terrain_header(0, 1)), std::runtime_error);

    // cols = 129 is outside [1, 128] even with a length-matching shade payload.
    std::vector<std::byte> cols_over = terrain_header(129, 1);
    cols_over.resize(cols_over.size() + 129, std::byte{0});
    EXPECT_THROW(decodeOverviewTerrain(cols_over), std::runtime_error);

    // A valid, in-range 2x2 terrain, then one byte short and one byte long.
    OverviewTerrain terrain;
    terrain.cols = 2;
    terrain.rows = 2;
    terrain.map_width_mm = 100;
    terrain.map_depth_mm = 100;
    terrain.shade = {1, 2, 3, 4};
    std::vector<std::byte> const valid = encodeOverviewTerrain(terrain);

    std::vector<std::byte> short_payload = valid;
    short_payload.pop_back();
    EXPECT_THROW(decodeOverviewTerrain(short_payload), std::runtime_error);

    std::vector<std::byte> long_payload = valid;
    long_payload.push_back(std::byte{9});
    EXPECT_THROW(decodeOverviewTerrain(long_payload), std::runtime_error);
}

constexpr DamageSource k_damage_sources[] = {DamageSource::k_projectile, DamageSource::k_explosion,
                                             DamageSource::k_melee, DamageSource::k_environment,
                                             DamageSource::k_collision};

TEST(MessagesTest, DamageTakenRoundTripsEverySource) {
    for (DamageSource const source : k_damage_sources) {
        DamageTakenData const in{.amount = 123'456, .pool_after = 0x7FFF'0001, .source = source};
        std::vector<std::byte> const dg = encodeDamageTaken(in);
        EXPECT_EQ(messageType(dg), MessageType::k_damage_taken);
        EXPECT_EQ(decodeDamageTaken(dg), in);
    }
}

TEST(MessagesTest, DamageTakenDecodeRejectsAWrongTagTruncationAndAnUnknownSource) {
    std::vector<std::byte> const dg =
        encodeDamageTaken({.amount = 5, .pool_after = 6, .source = DamageSource::k_melee});
    EXPECT_THROW((void)decodeDamageTaken(encodeHitConfirm(HitConfirmData{1, false})),
                 std::runtime_error);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeDamageTaken(cut), std::runtime_error) << n << " bytes";
    }
    std::vector<std::byte> bad = dg;
    bad.back() = std::byte{5};
    EXPECT_THROW((void)decodeDamageTaken(bad), std::runtime_error);
    std::vector<std::byte> trailing = dg;
    trailing.push_back(std::byte{0x33});
    EXPECT_EQ(decodeDamageTaken(trailing).source, DamageSource::k_melee);
}

// The k_kill value is 0 or k_kill_value_midair, and k_hit_confirm carries midair.
TEST(MessagesTest, KillRoundTripsBothLegalValues) {
    for (std::int32_t v : {std::int32_t{0}, k_kill_value_midair}) {
        MatchEventData const kill{MatchEventKind::k_kill, 3, 9, 4, 1, /*detail=*/2, v};
        EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(kill)).value, v);
    }
}

TEST(MessagesTest, KillDecodeRejectsAnyOtherValue) {
    for (std::int32_t v : {std::int32_t{2}, std::int32_t{-1}}) {
        MatchEventData const kill{MatchEventKind::k_kill, 3, 9, 4, 1, /*detail=*/2, v};
        EXPECT_THROW((void)decodeMatchEvent(encodeMatchEvent(kill)), std::runtime_error)
            << "value " << v;
    }
}

TEST(MessagesTest, NonKillMatchEventKeepsAnyValue) {
    MatchEventData const joined{MatchEventKind::k_player_joined, 0, 9, 0, 0, 0, /*value=*/2};
    EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(joined)).value, 2);
}

TEST(MessagesTest, HitConfirmRoundTripsBothMidairValuesAndHighBits) {
    for (bool midair : {false, true}) {
        HitConfirmData const sent{0xF0000000000000A5ULL, midair};
        std::vector<std::byte> const dg = encodeHitConfirm(sent);
        EXPECT_EQ(messageType(dg), MessageType::k_hit_confirm);
        EXPECT_EQ(decodeHitConfirm(dg), sent);
    }
}

TEST(MessagesTest, HitConfirmDecodeRejectsWrongTagShortAndBadMidairByte) {
    std::vector<std::byte> const dg = encodeHitConfirm(HitConfirmData{7, true});
    ASSERT_EQ(dg.size(), 1U + 8U + 1U);
    EXPECT_THROW((void)decodeHitConfirm(encodePing(1)), std::runtime_error);
    std::vector<std::byte> const nine(dg.begin(), dg.begin() + 9);
    EXPECT_THROW((void)decodeHitConfirm(nine), std::runtime_error);
    std::vector<std::byte> bad = dg;
    bad[9] = std::byte{2};
    EXPECT_THROW((void)decodeHitConfirm(bad), std::runtime_error);
}

TEST(MessagesTest, HitConfirmIgnoresTrailingBytes) {
    HitConfirmData const sent{11, true};
    std::vector<std::byte> dg = encodeHitConfirm(sent);
    dg.push_back(std::byte{0xEE});
    dg.push_back(std::byte{0x01});
    EXPECT_EQ(decodeHitConfirm(dg), sent);
}

// ---- voice calls and lines --------------------------------------------------------

std::vector<VoiceCall> everyVoiceCall() {
    std::vector<VoiceCall> calls;
    for (int l = 0; l < static_cast<int>(VoiceLineId::k_count); ++l) {
        for (int a = 0; a < static_cast<int>(VoiceAudience::k_count); ++a) {
            for (int p = 0; p < static_cast<int>(VoicePlacement::k_count); ++p) {
                calls.push_back(VoiceCall{static_cast<VoiceLineId>(l),
                                          static_cast<VoiceAudience>(a),
                                          static_cast<VoicePlacement>(p)});
            }
        }
    }
    return calls;
}

TEST(MessagesVoiceTest, VoiceCallRoundTripsEveryAudienceAndPlacement) {
    for (VoiceCall const& call : everyVoiceCall()) {
        std::vector<std::byte> const dg = encodeVoiceCall(call);
        EXPECT_EQ(messageType(dg), MessageType::k_voice_call);
        EXPECT_EQ(decodeVoiceCall(dg), call);
    }
}

TEST(MessagesVoiceTest, VoiceLineRoundTripsEveryCallAndALargeSpeaker) {
    for (VoiceCall const& call : everyVoiceCall()) {
        for (std::uint64_t speaker :
             {std::uint64_t{0}, std::uint64_t{7}, std::uint64_t{0xFEDCBA9876543210ULL}}) {
            VoiceDelivery const sent{speaker, call};
            std::vector<std::byte> const dg = encodeVoiceLine(sent);
            EXPECT_EQ(messageType(dg), MessageType::k_voice_line);
            EXPECT_EQ(decodeVoiceLine(dg), sent);
        }
    }
}

TEST(MessagesVoiceTest, VoiceDecodersRejectTheWrongType) {
    VoiceCall const call{};
    EXPECT_THROW(decodeVoiceCall(encodeVoiceLine(VoiceDelivery{1, call})), std::runtime_error);
    EXPECT_THROW(decodeVoiceLine(encodeVoiceCall(call)), std::runtime_error);
    EXPECT_THROW(decodeVoiceCall(encodeHello()), std::runtime_error);
}

TEST(MessagesVoiceTest, VoiceDecodersRejectEveryTruncation) {
    std::vector<std::byte> const call = encodeVoiceCall(VoiceCall{});
    ASSERT_EQ(call.size(), 1U + 6U);
    for (std::size_t n = 0; n < call.size(); ++n) {
        EXPECT_THROW(decodeVoiceCall(std::vector<std::byte>(call.begin(), call.begin() + n)),
                     std::runtime_error)
            << n;
    }
    std::vector<std::byte> const line = encodeVoiceLine(VoiceDelivery{5, VoiceCall{}});
    ASSERT_EQ(line.size(), 1U + 8U + 6U);
    for (std::size_t n = 0; n < line.size(); ++n) {
        EXPECT_THROW(decodeVoiceLine(std::vector<std::byte>(line.begin(), line.begin() + n)),
                     std::runtime_error)
            << n;
    }
}

TEST(MessagesVoiceTest, VoiceDecodersRejectEachEnumByteAtItsCount) {
    // Payload order: line, audience, placement, direction, direction2, time_step.
    std::array<std::byte, 6> const counts{static_cast<std::byte>(VoiceLineId::k_count),
                                          static_cast<std::byte>(VoiceAudience::k_count),
                                          static_cast<std::byte>(VoicePlacement::k_count),
                                          static_cast<std::byte>(VoiceDirection::k_count),
                                          static_cast<std::byte>(VoiceDirection::k_count),
                                          static_cast<std::byte>(k_voice_time_steps + 1)};
    for (std::size_t field = 0; field < counts.size(); ++field) {
        std::vector<std::byte> call = encodeVoiceCall(VoiceCall{});
        call[1 + field] = counts[field];
        EXPECT_THROW(decodeVoiceCall(call), std::runtime_error) << field;
        std::vector<std::byte> line = encodeVoiceLine(VoiceDelivery{5, VoiceCall{}});
        line[1 + 8 + field] = counts[field];
        EXPECT_THROW(decodeVoiceLine(line), std::runtime_error) << field;
    }
}

// Every line with a sample of argument values, the zero arguments included; shape is not checked
// on the wire, so ill-shaped samples round-trip too.
std::vector<VoiceCall> everyLineWithArguments() {
    struct Args {
        VoiceDirection d1;
        VoiceDirection d2;
        std::uint8_t step;
    };
    std::array<Args, 5> const samples{{
        {VoiceDirection::k_none, VoiceDirection::k_none, 0},
        {VoiceDirection::k_front, VoiceDirection::k_back, 1},
        {VoiceDirection::k_east, VoiceDirection::k_west, k_voice_time_steps},
        {VoiceDirection::k_left, VoiceDirection::k_none, 0},
        {VoiceDirection::k_none, VoiceDirection::k_right, 4},
    }};
    std::vector<VoiceCall> calls;
    for (int l = 0; l < static_cast<int>(VoiceLineId::k_count); ++l) {
        for (Args const& a : samples) {
            calls.push_back(VoiceCall{static_cast<VoiceLineId>(l), VoiceAudience::k_nearby,
                                      VoicePlacement::k_positional, a.d1, a.d2, a.step});
        }
    }
    return calls;
}

TEST(MessagesVoiceTest, VoiceCallAndLineRoundTripEveryLineWithArguments) {
    for (VoiceCall const& call : everyLineWithArguments()) {
        EXPECT_EQ(decodeVoiceCall(encodeVoiceCall(call)), call) << static_cast<int>(call.line);
        VoiceDelivery const sent{0xFEDCBA9876543210ULL, call};
        EXPECT_EQ(decodeVoiceLine(encodeVoiceLine(sent)), sent) << static_cast<int>(call.line);
    }
}

TEST(MessagesVoiceTest, TheLastValidArgumentBytesDecode) {
    // direction 6 (k_east), direction2 6, time_step 0 and k_voice_time_steps.
    for (std::uint8_t step : {std::uint8_t{0}, k_voice_time_steps}) {
        VoiceCall const call{VoiceLineId::k_grab_route, VoiceAudience::k_team,
                             VoicePlacement::k_radio,   VoiceDirection::k_east,
                             VoiceDirection::k_east,    step};
        std::vector<std::byte> dg = encodeVoiceCall(call);
        ASSERT_EQ(dg[1 + 3], std::byte{6});
        EXPECT_EQ(decodeVoiceCall(dg), call);
        EXPECT_EQ(decodeVoiceLine(encodeVoiceLine(VoiceDelivery{3, call})),
                  (VoiceDelivery{3, call}));
    }
}

TEST(MessagesVoiceTest, VoiceDecodersIgnoreTrailingBytes) {
    VoiceCall const call{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                         VoicePlacement::k_positional};
    std::vector<std::byte> dg = encodeVoiceCall(call);
    dg.push_back(std::byte{0xFF});
    EXPECT_EQ(decodeVoiceCall(dg), call);
    std::vector<std::byte> line = encodeVoiceLine(VoiceDelivery{42, call});
    line.push_back(std::byte{0xFF});
    line.push_back(std::byte{0x01});
    EXPECT_EQ(decodeVoiceLine(line), (VoiceDelivery{42, call}));
}

// --- k_match_summary ---------------------------------------------------------------

MatchSummary fullSummary(std::size_t rows, std::string const& name) {
    MatchSummary s;
    s.kind = MatchSummaryKind::k_map;
    s.mode = ModeKind::k_ctf;
    s.round_index = 3;
    s.tick = tickFromNanos(123'456'789);
    s.winner_agent = 7;
    s.winner_team = 2;
    s.team_scores = {0, 1, 3, 0, 0};
    for (std::size_t i = 0; i < rows; ++i) {
        SummaryRow r;
        r.agent_id = 100 + i;
        r.name = name;
        r.team_id = static_cast<std::uint8_t>(1 + i % 2);
        r.present = i % 3 != 0;
        r.base.kills = 4;
        r.base.top_speed_mm_s = 51'000;
        r.stats.grabs = 2;
        r.stats.kills_after_enemy_grab = 1;
        r.stats.fastest_grab = StatHighlight{9000, tickFromNanos(77), 0, true};
        r.stats.longest_midair_kill = StatHighlight{40'000, tickFromNanos(88), 101, true};
        // Every weapon countsForAccuracy (rules/match_stats.hpp) names as counting.
        using W = weapon::WeaponType;
        for (W const type : {W::k_pistol,
                             W::k_shotgun,
                             W::k_ball_launcher,
                             W::k_chaingun_s,
                             W::k_chaingun_m,
                             W::k_chaingun_l,
                             W::k_disc_launcher_s,
                             W::k_disc_launcher_m,
                             W::k_disc_launcher_l,
                             W::k_shuriken_launcher_s,
                             W::k_shuriken_launcher_m,
                             W::k_shuriken_launcher_l,
                             W::k_impaler_s,
                             W::k_impaler_m,
                             W::k_impaler_l,
                             W::k_imploder_s,
                             W::k_imploder_m,
                             W::k_imploder_l,
                             W::k_grenade_launcher_s,
                             W::k_grenade_launcher_m,
                             W::k_grenade_launcher_l,
                             W::k_mortar,
                             W::k_railgun,
                             W::k_grenade_impact_explosive,
                             W::k_grenade_impact_impulse,
                             W::k_grenade_impact_shock,
                             W::k_grenade_bouncy_explosive,
                             W::k_grenade_bouncy_impulse,
                             W::k_grenade_bouncy_shock,
                             W::k_grenade_sticky_explosive,
                             W::k_grenade_sticky_impulse,
                             W::k_grenade_sticky_shock}) {
            r.stats.accuracy[type] = WeaponAccuracy{10, 3};
        }
        r.role = PlayerRole::k_defense;
        s.rows.push_back(r);
    }
    for (std::size_t k = 0; k < k_award_kind_count; ++k) {
        s.awards.push_back(Award{static_cast<AwardKind>(k), 100, 5,
                                 StatHighlight{5, tickFromNanos(9), 101, k % 2 == 0}});
    }
    return s;
}

// The index of the one byte in which two equally long datagrams differ.
std::size_t differingByte(std::vector<std::byte> const& a, std::vector<std::byte> const& b) {
    EXPECT_EQ(a.size(), b.size());
    std::size_t found = a.size();
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (a[i] != b[i]) {
            EXPECT_EQ(found, a.size()) << "more than one byte differs";
            found = i;
        }
    }
    EXPECT_LT(found, a.size());
    return found;
}

void expectBad(std::vector<std::byte> dg, std::size_t at, std::uint8_t value) {
    dg[at] = std::byte{value};
    EXPECT_THROW((void)decodeMatchSummary(dg), std::runtime_error) << at;
}

TEST(MatchSummaryCodecTest, RoundTripsBothKindsAndEveryMode) {
    for (MatchSummaryKind const kind : {MatchSummaryKind::k_match, MatchSummaryKind::k_map}) {
        for (ModeKind const mode : k_all_mode_kinds) {
            MatchSummary s = fullSummary(2, "pilot");
            s.kind = kind;
            s.mode = mode;
            std::vector<std::byte> const dg = encodeMatchSummary(s);
            EXPECT_EQ(messageType(dg), MessageType::k_match_summary);
            EXPECT_EQ(decodeMatchSummary(dg), s);
        }
    }
    MatchSummary const empty;
    EXPECT_EQ(decodeMatchSummary(encodeMatchSummary(empty)), empty);
}

TEST(MatchSummaryCodecTest, ARowWithBothDenialHighlightsAndBothDenialAwardsRoundTrips) {
    MatchSummary s = fullSummary(1, "pilot");
    MatchStatsRow& r = s.rows[0].stats;
    r.closest_flag_denial = StatHighlight{50'000'000, tickFromNanos(301), 401, true};
    r.closest_clutch_return = StatHighlight{0, tickFromNanos(302), 402, true};
    s.awards = {Award{AwardKind::k_closest_flag_denial, 100, 50'000'000, r.closest_flag_denial},
                Award{AwardKind::k_closest_clutch_return, 100, 0, r.closest_clutch_return}};
    EXPECT_EQ(decodeMatchSummary(encodeMatchSummary(s)), s);
    // Only one of the two set: they must not swap on the wire.
    r.closest_clutch_return = StatHighlight{};
    EXPECT_EQ(decodeMatchSummary(encodeMatchSummary(s)), s);
}

TEST(MatchSummaryCodecTest, ARowWithAllTenHighlightsSetRoundTrips) {
    MatchSummary s = fullSummary(1, "pilot");
    MatchStatsRow& r = s.rows[0].stats;
    // Distinct values per highlight, so a swapped pair on the wire would not round-trip.
    r.fastest_grab = StatHighlight{11, tickFromNanos(101), 201, true};
    r.slowest_grab = StatHighlight{12, tickFromNanos(102), 202, true};
    r.quickest_conversion = StatHighlight{13, tickFromNanos(103), 203, true};
    r.longest_conversion = StatHighlight{14, tickFromNanos(104), 204, true};
    r.longest_pass = StatHighlight{15, tickFromNanos(105), 205, true};
    r.longest_midair_hit = StatHighlight{16, tickFromNanos(106), 206, true};
    r.longest_midair_kill = StatHighlight{17, tickFromNanos(107), 207, true};
    r.best_damage_window = StatHighlight{18, tickFromNanos(108), 208, true};
    r.closest_flag_denial = StatHighlight{19, tickFromNanos(109), 209, true};
    r.closest_clutch_return = StatHighlight{20, tickFromNanos(110), 210, true};
    EXPECT_EQ(decodeMatchSummary(encodeMatchSummary(s)), s);
}

TEST(MatchSummaryCodecTest, AnAwardOfEveryKindRoundTrips) {
    MatchSummary s = fullSummary(1, "pilot");
    s.awards.clear();
    for (std::size_t k = 0; k < k_award_kind_count; ++k) {
        s.awards.push_back(Award{static_cast<AwardKind>(k), 100, static_cast<std::int64_t>(k) + 1,
                                 StatHighlight{7, tickFromNanos(9), 101, true}});
    }
    ASSERT_NE(std::find_if(s.awards.begin(), s.awards.end(),
                           [](Award const& a) { return a.kind == AwardKind::k_longest_pass; }),
              s.awards.end());
    EXPECT_EQ(decodeMatchSummary(encodeMatchSummary(s)), s);
}

TEST(MatchSummaryCodecTest, AWorstCaseSummaryFitsOneMessage) {
    MatchSummary const s =
        fullSummary(k_max_summary_rows, std::string(k_max_player_name_bytes, 'x'));
    std::vector<std::byte> const dg = encodeMatchSummary(s);
    EXPECT_LE(dg.size(), k_max_message_bytes);
    EXPECT_EQ(decodeMatchSummary(dg), s);
}

TEST(MatchSummaryCodecTest, RejectsAnotherTypeAndTruncation) {
    std::vector<std::byte> dg = encodeMatchSummary(fullSummary(1, "a"));
    std::vector<std::byte> const cut(dg.begin(), dg.end() - 1);
    EXPECT_THROW((void)decodeMatchSummary(cut), std::runtime_error);
    dg[0] = static_cast<std::byte>(MessageType::k_stats);
    EXPECT_THROW((void)decodeMatchSummary(dg), std::runtime_error);
}

TEST(MatchSummaryCodecTest, EveryWinnerAgentPresenceRoundTrips) {
    for (std::optional<std::uint64_t> const winner :
         {std::optional<std::uint64_t>{}, std::optional<std::uint64_t>{0},
          std::optional<std::uint64_t>{7}}) {
        MatchSummary s = fullSummary(2, "pilot");
        s.winner_team = 0;
        s.winner_agent = winner;
        MatchSummary const back = decodeMatchSummary(encodeMatchSummary(s));
        EXPECT_EQ(back.winner_agent, winner);
        EXPECT_EQ(back, s);
    }
}

TEST(MatchSummaryCodecTest, AWinnerPresenceByteOfTwoIsBad) {
    MatchSummary absent = fullSummary(1, "a");
    absent.winner_agent = std::nullopt;
    MatchSummary ego = absent;
    ego.winner_agent = 0;
    std::vector<std::byte> dg = encodeMatchSummary(absent);
    dg[differingByte(dg, encodeMatchSummary(ego))] = std::byte{2};
    try {
        (void)decodeMatchSummary(dg);
        ADD_FAILURE() << "a presence byte of 2 decoded";
    } catch (std::runtime_error const& e) {
        EXPECT_STREQ(e.what(), "net message: bad match summary");
    }
}

TEST(MatchSummaryCodecTest, ADatagramEndingAtTheWinnerPresenceByteIsTruncated) {
    MatchSummary absent = fullSummary(1, "a");
    absent.winner_agent = std::nullopt;
    MatchSummary ego = absent;
    ego.winner_agent = 0;
    std::vector<std::byte> const dg = encodeMatchSummary(absent);
    std::size_t const presence = differingByte(dg, encodeMatchSummary(ego));
    for (std::size_t const size : {presence, presence + 1}) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<long>(size));
        try {
            (void)decodeMatchSummary(cut);
            ADD_FAILURE() << "a datagram of " << size << " bytes decoded";
        } catch (std::runtime_error const& e) {
            EXPECT_STREQ(e.what(), "net message: truncated match summary") << size;
        }
    }
}

TEST(MatchSummaryCodecTest, RejectsOutOfRangeKindModeRoleWeaponAndAwardBytes) {
    MatchSummary base = fullSummary(1, "a");
    base.rows[0].stats.accuracy = {{weapon::WeaponType::k_pistol, WeaponAccuracy{2, 1}}};
    base.awards = {Award{AwardKind::k_fastest_grab, 100, 1, {}}};
    std::vector<std::byte> const dg = encodeMatchSummary(base);

    MatchSummary other = base;
    other.kind = MatchSummaryKind::k_match;
    expectBad(dg, differingByte(dg, encodeMatchSummary(other)), 2);
    other = base;
    other.mode = ModeKind::k_roam;
    expectBad(dg, differingByte(dg, encodeMatchSummary(other)),
              static_cast<std::uint8_t>(k_all_mode_kinds.size()));
    other = base;
    other.rows[0].role = PlayerRole::k_flex;
    expectBad(dg, differingByte(dg, encodeMatchSummary(other)),
              static_cast<std::uint8_t>(k_player_role_count));
    other = base;
    other.rows[0].stats.accuracy = {{weapon::WeaponType::k_shotgun, WeaponAccuracy{2, 1}}};
    expectBad(dg, differingByte(dg, encodeMatchSummary(other)),
              static_cast<std::uint8_t>(weapon::WeaponType::k_count));
    other = base;
    other.awards[0].kind = AwardKind::k_slowest_grab;
    expectBad(dg, differingByte(dg, encodeMatchSummary(other)),
              static_cast<std::uint8_t>(k_award_kind_count));
}

TEST(MatchSummaryCodecTest, EveryRoleRoundTrips) {
    for (std::size_t r = 0; r < k_player_role_count; ++r) {
        MatchSummary s = fullSummary(2, "pilot");
        for (auto& row : s.rows) {
            row.role = static_cast<PlayerRole>(r);
        }
        EXPECT_EQ(decodeMatchSummary(encodeMatchSummary(s)), s) << r;
    }
}

TEST(MatchSummaryCodecTest, RejectsMoreHitsThanFiredTooManyRowsAndALongName) {
    MatchSummary base = fullSummary(1, "a");
    base.rows[0].stats.accuracy = {{weapon::WeaponType::k_pistol, WeaponAccuracy{2, 2}}};
    std::vector<std::byte> const dg = encodeMatchSummary(base);
    MatchSummary other = base;
    other.rows[0].stats.accuracy.begin()->second.fired = 3;
    expectBad(dg, differingByte(dg, encodeMatchSummary(other)), 1);  // fired 1 < hit 2

    other = base;
    other.rows[0].name = "b";
    std::size_t const name_byte = differingByte(dg, encodeMatchSummary(other));
    expectBad(dg, name_byte - 1, static_cast<std::uint8_t>(k_max_player_name_bytes + 1));

    // Without rows and awards the datagram ends on the u8 row count and the u8 award count.
    MatchSummary bare = base;
    bare.rows.clear();
    bare.awards.clear();
    std::vector<std::byte> const empty = encodeMatchSummary(bare);
    expectBad(empty, empty.size() - 2, static_cast<std::uint8_t>(k_max_summary_rows + 1));
}

TEST(MatchSummaryCodecTest, RowScoresRoundTripOverTheFullInt64Range) {
    for (std::int64_t const score :
         {std::int64_t{0}, std::int64_t{1}, std::int64_t{-1},
          std::numeric_limits<std::int64_t>::max(), std::numeric_limits<std::int64_t>::min()}) {
        MatchSummary s = fullSummary(2, "pilot");
        s.rows[0].score = score;
        s.rows[1].score = -score / 2;  // a second, different score per datagram
        MatchSummary const decoded = decodeMatchSummary(encodeMatchSummary(s));
        EXPECT_EQ(decoded, s) << score;
        ASSERT_EQ(decoded.rows.size(), 2U);
        EXPECT_EQ(decoded.rows[0].score, score);
    }
}

TEST(MatchSummaryCodecTest, ADatagramCutInsideTheLastRowsScoreThrows) {
    // Without awards the datagram ends "... u8 role, i64 score" of the last row, then the u8
    // award count; every cut from the score's first byte up to its last is truncated.
    MatchSummary s = fullSummary(2, "pilot");
    s.rows[1].score = -123'456'789'012;
    s.awards.clear();
    std::vector<std::byte> const dg = encodeMatchSummary(s);
    ASSERT_EQ(decodeMatchSummary(dg), s);
    std::size_t const score_begin = dg.size() - 1 - 8;
    for (std::size_t len = score_begin; len < score_begin + 8; ++len) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len));
        EXPECT_THROW((void)decodeMatchSummary(cut), std::runtime_error) << len;
    }
}

// --- k_snapshot_part ---

std::vector<std::byte> someDelta() {
    std::vector<std::byte> d;
    for (int i = 0; i < 37; ++i) d.push_back(static_cast<std::byte>(i * 7 + 1));
    return d;
}

TEST(SnapshotPartTest, HeaderRoundTripsAcrossItsClasses) {
    std::vector<SnapshotPartHeader> const headers{
        {.tick_ns = 150'000'000,
         .base_tick_ns = std::nullopt,
         .actions_received = 9,
         .index = 0,
         .count = 1},
        {.tick_ns = 150'000'000,
         .base_tick_ns = 100'000'000,
         .actions_received = 9,
         .index = 0,
         .count = 1},
        {.tick_ns = 0, .base_tick_ns = 1, .actions_received = 0, .index = 254, .count = 255},
        {.tick_ns = 7,
         .base_tick_ns = std::nullopt,
         .actions_received = 1,
         .index = 0,
         .count = 255},
        {.tick_ns = 7,
         .base_tick_ns = 3,
         .actions_received = k_every_action_received,
         .index = 2,
         .count = 3},
    };
    for (SnapshotPartHeader const& h : headers) {
        std::vector<std::byte> const dg = encodeSnapshotPart(h, someDelta());
        EXPECT_EQ(decodeSnapshotPartHeader(dg), h);
        EXPECT_EQ(static_cast<MessageType>(dg.at(0)), MessageType::k_snapshot_part);
    }
}

TEST(SnapshotPartTest, RejectsATickOrABaseOutsideTheWiresRange) {
    std::vector<std::byte> const delta{std::byte{7}, std::byte{8}};
    auto const headers = [](std::int64_t t) {
        return std::vector<SnapshotPartHeader>{
            {.tick_ns = t}, {.tick_ns = t, .base_tick_ns = 5}, {.tick_ns = 5, .base_tick_ns = t}};
    };
    for (std::int64_t const t : k_good_times) {
        for (SnapshotPartHeader const& h : headers(t)) {
            std::vector<std::byte> const dg = encodeSnapshotPart(h, delta);
            EXPECT_EQ(decodeSnapshotPartHeader(dg), h) << t;
            EXPECT_EQ(decodeSnapshotPartDelta(dg), delta) << t;
        }
    }
    for (std::int64_t const t : k_bad_times) {
        for (SnapshotPartHeader const& h : headers(t)) {
            SCOPED_TRACE(h.tick_ns == t ? "the tick" : "the base");
            std::vector<std::byte> const dg = encodeSnapshotPart(h, delta);
            EXPECT_THROW((void)decodeSnapshotPartHeader(dg), std::runtime_error) << t;
            EXPECT_THROW((void)decodeSnapshotPartDelta(dg), std::runtime_error) << t;
        }
    }
}

TEST(SnapshotPartTest, DeltaRoundTripsAndFollowsTheHeader) {
    SnapshotPartHeader const h{.tick_ns = 20, .base_tick_ns = 10, .index = 1, .count = 2};
    for (std::vector<std::byte> const& delta : {someDelta(), std::vector<std::byte>{}}) {
        std::vector<std::byte> const dg = encodeSnapshotPart(h, delta);
        EXPECT_EQ(dg.size(), snapshotPartHeaderBytes(h) + delta.size());
        EXPECT_EQ(decodeSnapshotPartDelta(dg), delta);
        EXPECT_EQ(decodeSnapshotPartHeader(dg), h);
    }
}

/// A valid part datagram with byte `at` replaced by `value`.
std::vector<std::byte> partWithByte(std::size_t at, int value) {
    std::vector<std::byte> dg = encodeSnapshotPart(
        {.tick_ns = 20, .base_tick_ns = 10, .index = 1, .count = 3}, someDelta());
    dg.at(at) = static_cast<std::byte>(value);
    return dg;
}

void expectPartRejected(std::vector<std::byte> const& dg) {
    EXPECT_THROW((void)decodeSnapshotPartHeader(dg), std::runtime_error);
    EXPECT_THROW((void)decodeSnapshotPartDelta(dg), std::runtime_error);
}

// Offsets from the documented layout for partWithByte's header (every varint one byte): type 0,
// flags 1, tick 2, base difference 3, actions_received + 1 4, index 5, count 6, map_generation 7.
TEST(SnapshotPartTest, RejectsAnotherTypeByte) {
    expectPartRejected(partWithByte(0, static_cast<int>(MessageType::k_snapshot)));
}

TEST(SnapshotPartTest, RejectsADatagramOneByteShortOfTheHeader) {
    SnapshotPartHeader const h{.tick_ns = 20, .index = 0, .count = 1};
    std::vector<std::byte> dg = encodeSnapshotPart(h, std::vector<std::byte>{});
    dg.resize(snapshotPartHeaderBytes(h) - 1);
    expectPartRejected(dg);
}

// The header has no base and is otherwise well formed.
TEST(SnapshotPartTest, RejectsFlagsBitOneWithoutBitZero) {
    std::vector<std::byte> dg =
        encodeSnapshotPart({.tick_ns = 20, .index = 1, .count = 3}, someDelta());
    ASSERT_NO_THROW((void)decodeSnapshotPartHeader(dg));
    dg.at(1) |= std::byte{2};
    expectPartRejected(dg);
}

TEST(SnapshotPartTest, RejectsCountZero) { expectPartRejected(partWithByte(6, 0)); }

TEST(SnapshotPartTest, RejectsAnIndexEqualToCount) { expectPartRejected(partWithByte(5, 3)); }

TEST(SnapshotPartTest, MapGenerationRoundTripsAtZeroOneAndTheMaximum) {
    for (std::uint32_t const generation : {std::uint32_t{0}, std::uint32_t{1}, UINT32_MAX}) {
        SCOPED_TRACE(generation);
        SnapshotPartHeader const h{.tick_ns = 20,
                                   .base_tick_ns = 10,
                                   .index = 1,
                                   .count = 2,
                                   .map_generation = generation};
        std::vector<std::byte> const dg = encodeSnapshotPart(h, someDelta());
        EXPECT_EQ(dg.size(), snapshotPartHeaderBytes(h) + someDelta().size());
        EXPECT_EQ(decodeSnapshotPartHeader(dg), h);
        EXPECT_EQ(decodeSnapshotPartDelta(dg), someDelta());
    }
}

/// Headers across the classes of every field: ticks at and beside both ends of the wire's range;
/// base absent, equal to the tick, beside it and at the opposite end; actions_received at 0, all
/// and UINT64_MAX - 1; generation at 0 and UINT32_MAX; index and count at their extremes.
std::vector<SnapshotPartHeader> partHeaderMatrix() {
    constexpr std::int64_t k_hi = k_max_wire_time_ns;
    constexpr std::uint64_t k_almost_all = std::numeric_limits<std::uint64_t>::max() - 1;
    std::vector<SnapshotPartHeader> out;
    for (std::int64_t const tick : {std::int64_t{0}, std::int64_t{1}, k_hi - 1, k_hi}) {
        std::vector<std::optional<std::int64_t>> const bases{std::nullopt, tick,
                                                             tick == k_hi ? tick - 1 : tick + 1,
                                                             tick <= 1 ? k_hi : std::int64_t{0}};
        for (std::optional<std::int64_t> const& base : bases) {
            for (std::uint64_t const actions :
                 {std::uint64_t{0}, k_every_action_received, k_almost_all}) {
                for (std::uint32_t const generation : {std::uint32_t{0}, UINT32_MAX}) {
                    out.push_back({.tick_ns = tick,
                                   .base_tick_ns = base,
                                   .actions_received = actions,
                                   .index = 254,
                                   .count = 255,
                                   .map_generation = generation});
                    out.push_back({.tick_ns = tick,
                                   .base_tick_ns = base,
                                   .actions_received = actions,
                                   .index = 0,
                                   .count = 1,
                                   .map_generation = generation});
                }
            }
        }
    }
    return out;
}

TEST(SnapshotPartTest, EveryFieldRoundTripsAtItsExtremes) {
    for (SnapshotPartHeader const& h : partHeaderMatrix()) {
        SCOPED_TRACE(testing::Message() << h.tick_ns << " " << h.base_tick_ns.value_or(-1) << " "
                                        << h.actions_received << " " << h.map_generation);
        std::vector<std::byte> const dg = encodeSnapshotPart(h, someDelta());
        EXPECT_EQ(decodeSnapshotPartHeader(dg), h);
        EXPECT_EQ(decodeSnapshotPartDelta(dg), someDelta());
    }
}

TEST(SnapshotPartTest, HeaderBytesAreTheDatagramMinusTheDeltaAndWithinTheMaximum) {
    for (SnapshotPartHeader const& h : partHeaderMatrix()) {
        std::size_t const bytes = snapshotPartHeaderBytes(h);
        EXPECT_EQ(bytes, encodeSnapshotPart(h, someDelta()).size() - someDelta().size());
        EXPECT_EQ(bytes, encodeSnapshotPart(h, {}).size());
        EXPECT_LE(bytes, k_snapshot_part_header_max_bytes);
    }
}

TEST(SnapshotPartTest, HeaderBytesDoNotDependOnIndexOrCount) {
    for (SnapshotPartHeader h : partHeaderMatrix()) {
        std::size_t const bytes = snapshotPartHeaderBytes(h);
        for (auto const [index, count] :
             {std::pair{0, 1}, std::pair{0, 255}, std::pair{7, 9}, std::pair{254, 255}}) {
            h.index = static_cast<std::uint8_t>(index);
            h.count = static_cast<std::uint8_t>(count);
            EXPECT_EQ(snapshotPartHeaderBytes(h), bytes);
            EXPECT_EQ(encodeSnapshotPart(h, {}).size(), bytes);
        }
    }
}

/// Every varint at its longest: zigzag tick and base difference of 10 bytes,
/// actions_received + 1 of 10 bytes, generation of 5 bytes, uplink slack of 2 bytes.
SnapshotPartHeader extremePartHeader() {
    return {.tick_ns = k_max_wire_time_ns,
            .base_tick_ns = 0,
            .actions_received = std::numeric_limits<std::uint64_t>::max() - 1,
            .index = 254,
            .count = 255,
            .map_generation = UINT32_MAX,
            .uplink_slack_ticks = -127};
}

TEST(SnapshotPartTest, AnExtremeHeaderAttainsTheMaximum) {
    SnapshotPartHeader const h = extremePartHeader();
    EXPECT_EQ(snapshotPartHeaderBytes(h), k_snapshot_part_header_max_bytes);
    EXPECT_EQ(decodeSnapshotPartHeader(encodeSnapshotPart(h, {})), h);
}

TEST(SnapshotPartTest, RejectsEachUndefinedFlagsBit) {
    for (int bit : {1, 3, 4, 5, 6, 7}) {
        SCOPED_TRACE(bit);
        // partWithByte's header has a base, so bit 0 stays set.
        expectPartRejected(partWithByte(1, 1 | (1 << bit)));
    }
}

TEST(SnapshotPartTest, RejectsAHeaderCutAtEveryByte) {
    for (SnapshotPartHeader const& h :
         {extremePartHeader(), SnapshotPartHeader{.tick_ns = 20, .index = 0, .count = 1}}) {
        std::vector<std::byte> const dg = encodeSnapshotPart(h, {});
        for (std::size_t len = 0; len < dg.size(); ++len) {
            SCOPED_TRACE(len);
            expectPartRejected(
                std::vector<std::byte>(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len)));
        }
    }
}

TEST(SnapshotPartTest, RejectsAGenerationAboveUint32Max) {
    // With no delta, map_generation is the datagram's last varint; generation 0 is the one byte 0.
    std::vector<std::byte> dg =
        encodeSnapshotPart({.tick_ns = 20, .index = 0, .count = 1, .map_generation = 0}, {});
    ASSERT_EQ(dg.back(), std::byte{0});
    dg.pop_back();
    appendVarint(dg, std::uint64_t{UINT32_MAX} + 1);
    expectPartRejected(dg);
}

TEST(SnapshotPartTest, RejectsAnElevenByteVarint) {
    // The tick varint at offset 2 (tick 0 is the one byte 0) grown to eleven bytes.
    std::vector<std::byte> dg = encodeSnapshotPart({.tick_ns = 0, .index = 0, .count = 1}, {});
    ASSERT_EQ(dg.at(2), std::byte{0});
    dg.insert(dg.begin() + 2, 10, std::byte{0x80});
    expectPartRejected(dg);
}

// --- shootout_lines -----------------------------------------------------------

TEST(MessagesTest, MatchStateShootoutLinesRoundTrip) {
    MatchStateData state;
    state.mode = ModeKind::k_shootout;
    state.shootout_lines[1] = {11, 12, 0};
    state.shootout_lines[2] = {0xFFFF'FFFF'FFFF'FFFFull};
    state.shootout_lines[k_max_teams] = {7};
    MatchStateData const round = decodeMatchState(encodeMatchState(state));
    EXPECT_EQ(round.shootout_lines, state.shootout_lines);
}

TEST(MessagesTest, MatchStateDefaultRoundTripsWithEveryLineEmpty) {
    MatchStateData const round = decodeMatchState(encodeMatchState(MatchStateData{}));
    for (auto const& line : round.shootout_lines) EXPECT_TRUE(line.empty());
}

TEST(MessagesTest, MatchStateShootoutLineIndexZeroIsNeverEncoded) {
    MatchStateData state;
    state.shootout_lines[0] = {5, 6};
    state.shootout_lines[1] = {11};
    MatchStateData const round = decodeMatchState(encodeMatchState(state));
    EXPECT_TRUE(round.shootout_lines[0].empty());
    EXPECT_EQ(round.shootout_lines[1], (std::vector<std::uint64_t>{11}));
}

TEST(MessagesTest, MatchStateShootoutLineLongerThan255IsCutToItsFirst255) {
    MatchStateData state;
    for (std::uint64_t id = 1; id <= 300; ++id) state.shootout_lines[2].push_back(id);
    state.shootout_lines[1] = {42};
    MatchStateData const round = decodeMatchState(encodeMatchState(state));
    std::vector<std::uint64_t> const first255(state.shootout_lines[2].begin(),
                                              state.shootout_lines[2].begin() + 255);
    EXPECT_EQ(round.shootout_lines[2], first255);
    EXPECT_EQ(round.shootout_lines[1], (std::vector<std::uint64_t>{42}));
}

TEST(MessagesTest, MatchStateTruncatedInsideTheShootoutLinesThrows) {
    MatchStateData state;
    state.shootout_lines[1] = {11, 12};
    state.shootout_lines[2] = {21};
    std::vector<std::byte> const good = encodeMatchState(state);
    for (std::size_t cut = 1; cut <= 9; ++cut) {
        std::vector<std::byte> bad = good;
        bad.resize(good.size() - cut);
        EXPECT_THROW(decodeMatchState(bad), std::runtime_error) << "cut " << cut;
    }
}

// --- k_poll_state / k_poll_action -------------------------------------------------------------

std::uint32_t const k_idle_bound_ms = static_cast<std::uint32_t>(k_vote_idle_close_ns / 1'000'000);

VotePoll aVote() {
    return VotePoll{.question = "map cave (tdm)",
                    .yes = 1,
                    .no = 2,
                    .eligible = 5,
                    .needed = 3,
                    .own = PollBallot::k_no,
                    .idle_remaining_ms = 12'345};
}

ReadyPoll aReady() {
    return ReadyPoll{.rows = {{1, 3, 1}, {2, 2, 2}}, .own_ready = false, .own_counts = true};
}

PollState roundTrip(PollState const& s) { return decodePollState(encodePollState(s)); }

TEST(PollStateCodecTest, CountsZeroAndSaturatedRoundTrip) {
    for (std::uint8_t const n : {std::uint8_t{0}, std::uint8_t{255}}) {
        PollState s;
        s.vote = aVote();
        s.vote->yes = s.vote->no = s.vote->eligible = s.vote->needed = n;
        s.ready = ReadyPoll{.rows = {{0, n, n}}, .own_ready = true, .own_counts = false};
        EXPECT_EQ(roundTrip(s), s) << int{n};
    }
}

TEST(PollStateCodecTest, EveryOwnBallotAndTheMostRowsRoundTrip) {
    for (PollBallot const own : {PollBallot::k_none, PollBallot::k_yes, PollBallot::k_no}) {
        PollState s;
        s.vote = aVote();
        s.vote->own = own;
        s.ready = ReadyPoll{};
        for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
            s.ready->rows.push_back({team, 4, team});
        }
        EXPECT_EQ(roundTrip(s), s);
    }
}

TEST(PollStateCodecTest, QuestionEmptyAndAtTheLimitRoundTrip) {
    for (std::size_t const len : {std::size_t{0}, k_max_chat_text_bytes}) {
        PollState s;
        s.vote = aVote();
        s.vote->question = std::string(len, 'q');
        EXPECT_EQ(roundTrip(s), s) << len;
    }
}

TEST(PollStateCodecTest, ALongerQuestionIsCutToTheLimit) {
    PollState s;
    s.vote = aVote();
    s.vote->question = std::string(k_max_chat_text_bytes, 'a') + "overflow";
    PollState const back = roundTrip(s);
    ASSERT_TRUE(back.vote.has_value());
    EXPECT_EQ(back.vote->question, std::string(k_max_chat_text_bytes, 'a'));
}

TEST(PollStateCodecTest, IdleRemainingRoundTripsUpToTheBoundAndIsRefusedAbove) {
    for (std::uint32_t const ms : {std::uint32_t{0}, k_idle_bound_ms}) {
        PollState s;
        s.vote = aVote();
        s.vote->idle_remaining_ms = ms;
        EXPECT_EQ(roundTrip(s), s) << ms;
    }
    PollState over;
    over.vote = aVote();
    over.vote->idle_remaining_ms = k_idle_bound_ms + 1;
    EXPECT_THROW((void)decodePollState(encodePollState(over)), std::runtime_error);
}

TEST(PollStateCodecTest, TrailingBytesAreIgnored) {
    PollState s;
    s.vote = aVote();
    s.ready = aReady();
    std::vector<std::byte> dg = encodePollState(s);
    dg.push_back(std::byte{0x7f});
    EXPECT_EQ(decodePollState(dg), s);
}

TEST(PollStateCodecTest, AWrongTypeAndATruncatedPayloadAreRefused) {
    EXPECT_THROW((void)decodePollState(encodePollAction(PollAction::k_vote_yes)),
                 std::runtime_error);
    PollState s;
    s.vote = aVote();
    s.ready = aReady();
    std::vector<std::byte> const dg = encodePollState(s);
    for (std::size_t cut = 1; cut < dg.size(); ++cut) {
        std::vector<std::byte> const shorter(dg.begin(), dg.begin() + static_cast<long>(cut));
        EXPECT_THROW((void)decodePollState(shorter), std::runtime_error) << cut;
    }
}

TEST(PollStateCodecTest, AFlagsByteWithUnknownBitsIsRefused) {
    std::vector<std::byte> dg = encodePollState(PollState{});
    ASSERT_GE(dg.size(), 2u);
    for (std::byte const bit : {std::byte{0x08}, std::byte{0x80}}) {
        std::vector<std::byte> flagged = dg;
        flagged[1] |= bit;
        EXPECT_THROW((void)decodePollState(flagged), std::runtime_error);
    }
}

MapSwitchPoll aSwitch() {
    return MapSwitchPoll{.map = "drop", .mode = "ctf", .remaining_ms = 2'500};
}

TEST(PollStateCodecTest, AllEightPresenceCombinationsRoundTrip) {
    for (int mask = 0; mask < 8; ++mask) {
        PollState s;
        if ((mask & 1) != 0) s.vote = aVote();
        if ((mask & 2) != 0) s.ready = aReady();
        if ((mask & 4) != 0) s.map_switch = aSwitch();
        std::vector<std::byte> const dg = encodePollState(s);
        EXPECT_EQ(messageType(dg), MessageType::k_poll_state) << mask;
        EXPECT_EQ(decodePollState(dg), s) << mask;
    }
}

TEST(PollStateCodecTest, MapSwitchStringsEmptyAndAtTheLimitRoundTrip) {
    for (std::size_t const len : {std::size_t{0}, k_max_chat_text_bytes}) {
        PollState s;
        s.map_switch = MapSwitchPoll{
            .map = std::string(len, 'm'), .mode = std::string(len, 'o'), .remaining_ms = 1};
        EXPECT_EQ(roundTrip(s), s) << len;
    }
}

TEST(PollStateCodecTest, ALongerMapOrModeIsCutToTheLimit) {
    PollState s;
    s.vote = aVote();
    s.map_switch = MapSwitchPoll{.map = std::string(k_max_chat_text_bytes, 'm') + "x",
                                 .mode = std::string(k_max_chat_text_bytes, 'o') + "y",
                                 .remaining_ms = 7};
    PollState const back = roundTrip(s);
    ASSERT_TRUE(back.map_switch.has_value());
    EXPECT_EQ(back.map_switch->map, std::string(k_max_chat_text_bytes, 'm'));
    EXPECT_EQ(back.map_switch->mode, std::string(k_max_chat_text_bytes, 'o'));
    EXPECT_EQ(back.map_switch->remaining_ms, 7u);
    EXPECT_EQ(back.vote, s.vote);
}

TEST(PollStateCodecTest, MapSwitchRemainingRoundTripsAtZeroAndTheMaximum) {
    for (std::uint32_t const ms : {std::uint32_t{0}, std::numeric_limits<std::uint32_t>::max()}) {
        PollState s;
        s.map_switch = aSwitch();
        s.map_switch->remaining_ms = ms;
        EXPECT_EQ(roundTrip(s), s) << ms;
    }
}

TEST(PollStateCodecTest, ATruncatedMapSwitchSectionIsRefused) {
    for (bool const with_others : {false, true}) {
        PollState s;
        if (with_others) {
            s.vote = aVote();
            s.ready = aReady();
        }
        s.map_switch = aSwitch();
        std::vector<std::byte> const dg = encodePollState(s);
        PollState before = s;
        before.map_switch.reset();
        std::size_t const section_at = encodePollState(before).size();
        ASSERT_GT(dg.size(), section_at);
        for (std::size_t cut = section_at; cut < dg.size(); ++cut) {
            std::vector<std::byte> const shorter(dg.begin(), dg.begin() + static_cast<long>(cut));
            EXPECT_THROW((void)decodePollState(shorter), std::runtime_error) << cut;
        }
    }
}

// A map-switch-only state: type, flags, map (length byte, bytes), mode (same), the u32.
TEST(PollStateCodecTest, AMapOrModeLengthRunningPastTheDatagramIsRefused) {
    PollState s;
    s.map_switch = MapSwitchPoll{.map = "", .mode = "", .remaining_ms = 0};
    std::vector<std::byte> const empty = encodePollState(s);
    ASSERT_EQ(empty.size(), 2u + 1u + 1u + 4u);
    for (std::size_t const at : {std::size_t{2}, std::size_t{3}}) {
        std::vector<std::byte> dg = empty;
        dg[at] = std::byte{static_cast<std::uint8_t>(k_max_chat_text_bytes)};
        EXPECT_THROW((void)decodePollState(dg), std::runtime_error) << at;
    }
}

// A vote-only state ends in: yes, no, eligible, needed, own, idle_remaining_ms (u32 LE).
TEST(PollStateCodecTest, AnOwnBallotAboveTwoIsRefused) {
    PollState s;
    s.vote = aVote();
    std::vector<std::byte> dg = encodePollState(s);
    std::size_t const own_at = dg.size() - 5;
    ASSERT_EQ(dg[own_at], std::byte{static_cast<std::uint8_t>(PollBallot::k_no)});
    dg[own_at] = std::byte{3};
    EXPECT_THROW((void)decodePollState(dg), std::runtime_error);
}

TEST(PollStateCodecTest, AnIdleRemainingAboveTheBoundIsRefusedOnTheWire) {
    PollState s;
    s.vote = aVote();
    s.vote->idle_remaining_ms = k_idle_bound_ms;
    std::vector<std::byte> dg = encodePollState(s);
    std::uint32_t const over = k_idle_bound_ms + 1;
    for (std::size_t i = 0; i < 4; ++i) {
        dg[dg.size() - 4 + i] = std::byte{static_cast<std::uint8_t>(over >> (8 * i))};
    }
    EXPECT_THROW((void)decodePollState(dg), std::runtime_error);
}

// The documented layout: type, flags, the question (one length byte, then the bytes), five vote
// bytes, the u32.
TEST(PollStateCodecTest, AQuestionLongerThanTheLimitIsRefused) {
    PollState s;
    s.vote = aVote();
    s.vote->question = "";
    std::vector<std::byte> const empty = encodePollState(s);
    ASSERT_EQ(empty.size(), 2u + 1u + 5u + 4u);
    ASSERT_EQ(empty[2], std::byte{0}) << "the empty question's length byte";
    auto const splice = [&](std::size_t len) {
        std::vector<std::byte> dg(empty.begin(), empty.begin() + 2);
        dg.push_back(std::byte{static_cast<std::uint8_t>(len)});
        dg.insert(dg.end(), len, std::byte{'x'});
        dg.insert(dg.end(), empty.begin() + 3, empty.end());
        return dg;
    };
    EXPECT_THROW((void)decodePollState(splice(k_max_chat_text_bytes + 1)), std::runtime_error);
    // The same splice at the limit decodes, so the refusal above is the length.
    EXPECT_NO_THROW((void)decodePollState(splice(k_max_chat_text_bytes)));
}

// A ready-only state: type, flags, own_ready, own_counts, row count, then 3 bytes per row.
std::vector<std::byte> readyOnlyBytes(ReadyPoll const& ready) {
    PollState s;
    s.ready = ready;
    return encodePollState(s);
}

TEST(PollStateCodecTest, ABoolByteAboveOneIsRefused) {
    for (std::size_t const at : {std::size_t{2}, std::size_t{3}}) {
        std::vector<std::byte> dg = readyOnlyBytes(aReady());
        dg[at] = std::byte{2};
        EXPECT_THROW((void)decodePollState(dg), std::runtime_error) << at;
    }
}

TEST(PollStateCodecTest, ARowCountOfZeroOrAboveTheTeamsIsRefused) {
    std::vector<std::byte> none = readyOnlyBytes(ReadyPoll{.rows = {{1, 1, 0}}});
    none[4] = std::byte{0};
    none.resize(5);
    EXPECT_THROW((void)decodePollState(none), std::runtime_error);

    ReadyPoll most;
    for (std::uint8_t team = 0; team <= k_max_teams; ++team) most.rows.push_back({team, 1, 0});
    std::vector<std::byte> over = readyOnlyBytes(most);
    over[4] = std::byte{static_cast<std::uint8_t>(k_max_teams + 2)};
    over.insert(over.end(), {std::byte{1}, std::byte{1}, std::byte{0}});
    EXPECT_THROW((void)decodePollState(over), std::runtime_error);
}

TEST(PollStateCodecTest, ATeamIdAboveTheTeamsIsRefused) {
    std::vector<std::byte> dg = readyOnlyBytes(ReadyPoll{.rows = {{k_max_teams, 1, 0}}});
    dg[5] = std::byte{static_cast<std::uint8_t>(k_max_teams + 1)};
    EXPECT_THROW((void)decodePollState(dg), std::runtime_error);
}

TEST(PollStateCodecTest, MoreReadyThanHumansIsRefused) {
    std::vector<std::byte> dg = readyOnlyBytes(ReadyPoll{.rows = {{1, 2, 2}}});
    dg[7] = std::byte{3};
    EXPECT_THROW((void)decodePollState(dg), std::runtime_error);
}

TEST(PollActionCodecTest, EachActionRoundTrips) {
    for (PollAction const a :
         {PollAction::k_vote_yes, PollAction::k_vote_no, PollAction::k_toggle_ready}) {
        std::vector<std::byte> const dg = encodePollAction(a);
        EXPECT_EQ(messageType(dg), MessageType::k_poll_action);
        EXPECT_EQ(decodePollAction(dg), a);
        std::vector<std::byte> trailing = dg;
        trailing.push_back(std::byte{9});
        EXPECT_EQ(decodePollAction(trailing), a);
    }
}

TEST(PollActionCodecTest, AnOutOfRangeByteAMissingByteAndAWrongTypeAreRefused) {
    std::vector<std::byte> dg = encodePollAction(PollAction::k_toggle_ready);
    std::vector<std::byte> const empty(dg.begin(), dg.end() - 1);
    EXPECT_THROW((void)decodePollAction(empty), std::runtime_error);
    dg.back() = std::byte{static_cast<std::uint8_t>(PollAction::k_toggle_ready) + 1};
    EXPECT_THROW((void)decodePollAction(dg), std::runtime_error);
    EXPECT_THROW((void)decodePollAction(encodePollState(PollState{})), std::runtime_error);
}

// --- roles on team requests and stats rows --------------------------------------------

constexpr std::array<PlayerRole, k_player_role_count> k_every_role{
    PlayerRole::k_flex, PlayerRole::k_capper, PlayerRole::k_offense, PlayerRole::k_defense,
    PlayerRole::k_on_flag};

// The decoder's std::runtime_error message for `datagram`, or "" when it does not throw.
template <typename Decode>
std::string decodeError(Decode decode, std::vector<std::byte> const& datagram) {
    try {
        (void)decode(datagram);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

TEST(MessagesTest, TeamRequestRoundTripsEveryRole) {
    for (PlayerRole const role : k_every_role) {
        TeamRequestData const round =
            decodeTeamRequest(encodeTeamRequest({TeamRequestKind::k_join_team, 1, role}));
        EXPECT_EQ(round.kind, TeamRequestKind::k_join_team);
        EXPECT_EQ(round.team_id, 1);
        EXPECT_EQ(round.role, role);
    }
}

TEST(MessagesTest, TeamRequestRejectsARoleByteAtTheRoleCount) {
    std::vector<std::byte> msg =
        encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense});
    ASSERT_EQ(msg.size(), 4u) << "type byte, then kind, team and role";
    msg[3] = std::byte{static_cast<std::uint8_t>(k_player_role_count)};
    EXPECT_NE(decodeError(decodeTeamRequest, msg).find("net message: bad team request role"),
              std::string::npos);
}

TEST(MessagesTest, TeamRequestOfTwoPayloadBytesIsTruncated) {
    std::vector<std::byte> msg =
        encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense});
    msg.pop_back();
    EXPECT_NE(decodeError(decodeTeamRequest, msg).find("net message: truncated team request"),
              std::string::npos);
}

TEST(MessagesTest, StatsRowRoundTripsEveryRole) {
    std::vector<ScoreEntryData> rows;
    for (PlayerRole const role : k_every_role) {
        ScoreEntryData entry;
        entry.agent_id = rows.size() + 1;
        entry.role = role;
        entry.name = "p";
        rows.push_back(entry);
    }
    std::vector<ScoreEntryData> const round = decodeStats(encodeStats(rows));
    ASSERT_EQ(round.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        EXPECT_EQ(round[i].agent_id, rows[i].agent_id);
        EXPECT_EQ(round[i].role, rows[i].role);
        EXPECT_EQ(round[i].name, rows[i].name);
    }
}

TEST(MessagesTest, DecodeStatsRejectsARoleByteAtTheRoleCount) {
    ScoreEntryData entry;
    entry.agent_id = 1;
    std::vector<std::byte> msg = encodeStats({entry});
    // With an empty name the row ends role, present, name length.
    ASSERT_GE(msg.size(), 3u);
    msg[msg.size() - 3] = std::byte{static_cast<std::uint8_t>(k_player_role_count)};
    EXPECT_NE(decodeError(decodeStats, msg).find("net message: stats: bad role"),
              std::string::npos);
}

// The version handshake. "Another version" is the release before this build's.
GameVersion anotherGameVersion() { return k_game_versions.end()[-2].version; }

std::vector<std::byte> withVersionBytes(std::vector<std::byte> dg, std::size_t at, int year,
                                        int week, char letter) {
    dg[at] = static_cast<std::byte>(year);
    dg[at + 1] = static_cast<std::byte>(week);
    dg[at + 2] = static_cast<std::byte>(letter);
    return dg;
}

TEST(MessagesVersionTest, AHelloCarriesItsVersionInItsFirstFourBytes) {
    std::vector<std::byte> const current = encodeHello();
    EXPECT_EQ(messageType(current), MessageType::k_hello);
    EXPECT_EQ(current.size(), 8U);
    EXPECT_TRUE(decodeHelloVersion(current) == std::optional<GameVersion>(k_game_version));

    std::vector<std::byte> const other = encodeHello(anotherGameVersion());
    EXPECT_EQ(messageType(other), MessageType::k_hello);
    EXPECT_EQ(other.size(), 8U);
    EXPECT_TRUE(decodeHelloVersion(other) == std::optional<GameVersion>(anotherGameVersion()));
}

TEST(MessagesVersionTest, AHelloWithoutAFullVersionNamesNone) {
    std::vector<std::byte> const hello = encodeHello();
    for (std::size_t const keep : {1U, 2U, 3U}) {
        std::vector<std::byte> const cut(hello.begin(),
                                         hello.begin() + static_cast<std::ptrdiff_t>(keep));
        EXPECT_FALSE(decodeHelloVersion(cut).has_value()) << keep << " bytes";
    }
}

TEST(MessagesVersionTest, AHelloWithAnInvalidVersionNamesNone) {
    std::vector<std::byte> const hello = encodeHello();
    EXPECT_FALSE(decodeHelloVersion(withVersionBytes(hello, 1, 26, 0, 'A')).has_value());
    EXPECT_FALSE(decodeHelloVersion(withVersionBytes(hello, 1, 26, 54, 'A')).has_value());
    EXPECT_FALSE(decodeHelloVersion(withVersionBytes(hello, 1, 26, 10, 'a')).has_value());
    EXPECT_FALSE(decodeHelloVersion(withVersionBytes(hello, 1, 26, 10, '[')).has_value());
    EXPECT_FALSE(decodeHelloVersion(withVersionBytes(hello, 1, 100, 10, 'A')).has_value());
}

TEST(MessagesVersionTest, BytesAfterTheHelloVersionAreIgnored) {
    std::vector<std::byte> hello = encodeHello(anotherGameVersion());
    hello.push_back(std::byte{0xff});
    hello.push_back(std::byte{0x00});
    EXPECT_TRUE(decodeHelloVersion(hello) == std::optional<GameVersion>(anotherGameVersion()));
}

TEST(MessagesVersionTest, DecodeHelloVersionThrowsOnAnotherType) {
    EXPECT_THROW(decodeHelloVersion(encodeServerInfoRequest()), std::runtime_error);
    EXPECT_THROW(decodeHelloVersion(encodeJoinRefused(JoinRefusalReason::k_kicked)),
                 std::runtime_error);
}

// --- The Hello nonce, the Welcome stream epoch and k_leave ---

constexpr std::uint32_t k_u32_max = std::numeric_limits<std::uint32_t>::max();

TEST(MessagesHelloNonceTest, ANonceRoundTripsAtZeroOneAndMax) {
    for (std::uint32_t const nonce : {0U, 1U, k_u32_max}) {
        std::vector<std::byte> const dg = encodeHello(k_game_version, nonce);
        EXPECT_EQ(decodeHelloNonce(dg), std::optional<std::uint32_t>(nonce)) << nonce;
        EXPECT_TRUE(decodeHelloVersion(dg) == std::optional<GameVersion>(k_game_version));
    }
}

TEST(MessagesHelloNonceTest, AFourByteHelloHasNoNonceButStillItsVersion) {
    std::vector<std::byte> const hello = encodeHello(anotherGameVersion(), 9);
    std::vector<std::byte> const old(hello.begin(), hello.begin() + 4);
    EXPECT_FALSE(decodeHelloNonce(old).has_value());
    EXPECT_TRUE(decodeHelloVersion(old) == std::optional<GameVersion>(anotherGameVersion()));
}

TEST(MessagesHelloNonceTest, ASevenByteHelloHasNoNonce) {
    std::vector<std::byte> const hello = encodeHello(k_game_version, 9);
    std::vector<std::byte> const cut(hello.begin(), hello.begin() + 7);
    EXPECT_FALSE(decodeHelloNonce(cut).has_value());
}

TEST(MessagesHelloNonceTest, BytesAfterTheNonceAreIgnored) {
    std::vector<std::byte> hello = encodeHello(k_game_version, 0x01020304U);
    hello.push_back(std::byte{0xff});
    hello.push_back(std::byte{0x7f});
    EXPECT_EQ(decodeHelloNonce(hello), std::optional<std::uint32_t>(0x01020304U));
}

TEST(MessagesHelloNonceTest, TheVersionBytesAreNotCheckedForTheNonce) {
    std::vector<std::byte> const bad =
        withVersionBytes(encodeHello(k_game_version, 5), 1, 26, 0, 'A');
    EXPECT_FALSE(decodeHelloVersion(bad).has_value());
    EXPECT_EQ(decodeHelloNonce(bad), std::optional<std::uint32_t>(5U));
}

TEST(MessagesHelloNonceTest, DecodeHelloNonceThrowsOnAnotherType) {
    EXPECT_THROW((void)decodeHelloNonce(encodeServerInfoRequest()), std::runtime_error);
    EXPECT_THROW((void)decodeHelloNonce(encodeLeave(1)), std::runtime_error);
}

TEST(MessagesWelcomeEpochTest, AStreamEpochRoundTripsAndLeavesTheRestUnchanged) {
    WorldState const host = makeCrowdedWorld(2);
    for (std::uint32_t const epoch : {0U, k_u32_max}) {
        std::vector<std::byte> const dg = encodeWelcome(22, host, 4, epoch);
        EXPECT_EQ(decodeWelcomeStreamEpoch(dg), epoch);
        EXPECT_EQ(decodeWelcomeAgentId(dg), 22U);
        EXPECT_EQ(decodeWelcomeMapGeneration(dg), 4U);
        WorldState const got = decodeWelcomeWorld(dg);
        EXPECT_EQ(toNanos(got.tick), toNanos(host.tick));
        EXPECT_EQ(got.next_deployable_id, host.next_deployable_id);
        ASSERT_EQ(got.agents.size(), 1U);
        EXPECT_EQ(got.agents[0].spawn.agent_id, 22U);
        EXPECT_EQ(got.flags.size(), host.flags.size());
    }
}

TEST(MessagesWelcomeEpochTest, ADefaultWelcomeNamesEpochZero) {
    EXPECT_EQ(decodeWelcomeStreamEpoch(encodeWelcome(1, makeWorld())), 0U);
}

TEST(MessagesWelcomeEpochTest, AHeaderCutInsideTheEpochThrows) {
    std::vector<std::byte> const dg = encodeWelcome(1, makeWorld(), 2, 7);
    // Type byte, u64 agent id, u32 generation: the epoch starts at byte 13.
    for (std::size_t const keep : {13U, 14U, 16U}) {
        std::vector<std::byte> const cut(dg.begin(),
                                         dg.begin() + static_cast<std::ptrdiff_t>(keep));
        EXPECT_THROW((void)decodeWelcomeStreamEpoch(cut), std::runtime_error) << keep << " bytes";
    }
}

TEST(MessagesWelcomeEpochTest, DecodeWelcomeStreamEpochThrowsOnAnotherType) {
    EXPECT_THROW((void)decodeWelcomeStreamEpoch(encodeHello(k_game_version, 1)),
                 std::runtime_error);
}

TEST(MessagesLeaveTest, AnEpochRoundTripsAtZeroAndMax) {
    for (std::uint32_t const epoch : {0U, k_u32_max}) {
        std::vector<std::byte> const dg = encodeLeave(epoch);
        EXPECT_EQ(messageType(dg), MessageType::k_leave);
        EXPECT_EQ(decodeLeave(dg), epoch);
    }
}

TEST(MessagesLeaveTest, FourBytesThrow) {
    std::vector<std::byte> const dg = encodeLeave(3);
    std::vector<std::byte> const cut(dg.begin(), dg.begin() + 4);
    EXPECT_THROW((void)decodeLeave(cut), std::runtime_error);
}

TEST(MessagesLeaveTest, TrailingBytesAreIgnored) {
    std::vector<std::byte> dg = encodeLeave(0xa1b2c3d4U);
    dg.push_back(std::byte{0x55});
    EXPECT_EQ(decodeLeave(dg), 0xa1b2c3d4U);
}

TEST(MessagesLeaveTest, DecodeLeaveThrowsOnAnotherType) {
    EXPECT_THROW((void)decodeLeave(encodeHello(k_game_version, 3)), std::runtime_error);
}

TEST(MessagesVersionTest, EveryRefusalReasonAndVersionRoundTrip) {
    for (JoinRefusalReason const reason :
         {JoinRefusalReason::k_server_full, JoinRefusalReason::k_kicked,
          JoinRefusalReason::k_version_mismatch}) {
        std::vector<std::byte> const dg = encodeJoinRefused(reason);
        ASSERT_EQ(messageType(dg), MessageType::k_join_refused);
        EXPECT_EQ(decodeJoinRefused(dg), reason);
        EXPECT_TRUE(decodeJoinRefusedVersion(dg) == k_game_version);
        std::vector<std::byte> const other = encodeJoinRefused(reason, anotherGameVersion());
        EXPECT_EQ(decodeJoinRefused(other), reason);
        EXPECT_TRUE(decodeJoinRefusedVersion(other) == anotherGameVersion());
    }
}

TEST(MessagesVersionTest, DecodeJoinRefusedRejectsReasonsOutsideTheEnum) {
    std::vector<std::byte> dg = encodeJoinRefused(JoinRefusalReason::k_version_mismatch);
    for (int const reason : {0, 4}) {
        dg[1] = static_cast<std::byte>(reason);
        EXPECT_THROW(decodeJoinRefused(dg), std::runtime_error) << reason;
    }
    EXPECT_THROW(decodeJoinRefused({dg[0]}), std::runtime_error);
}

TEST(MessagesVersionTest, DecodeJoinRefusedVersionThrowsOnACutInvalidOrForeignDatagram) {
    std::vector<std::byte> const dg = encodeJoinRefused(JoinRefusalReason::k_server_full);
    for (std::size_t const keep : {2U, 3U, 4U}) {
        std::vector<std::byte> const cut(dg.begin(),
                                         dg.begin() + static_cast<std::ptrdiff_t>(keep));
        EXPECT_THROW(decodeJoinRefusedVersion(cut), std::runtime_error) << keep << " bytes";
    }
    EXPECT_THROW(decodeJoinRefusedVersion(withVersionBytes(dg, 2, 26, 0, 'A')), std::runtime_error);
    EXPECT_THROW(decodeJoinRefusedVersion(withVersionBytes(dg, 2, 26, 10, 'a')),
                 std::runtime_error);
    EXPECT_THROW(decodeJoinRefusedVersion(encodeHello()), std::runtime_error);
}

TEST(MessagesVersionTest, DecodeJoinRefusedVersionDoesNotReadTheReason) {
    std::vector<std::byte> dg =
        encodeJoinRefused(JoinRefusalReason::k_kicked, anotherGameVersion());
    dg[1] = std::byte{0};
    EXPECT_TRUE(decodeJoinRefusedVersion(dg) == anotherGameVersion());
}

ServerInfoData sampleServerInfo() {
    ServerInfoData info;
    info.server_name = "versioned";
    info.map_name = "maps/somewhere.map.ubd";
    info.player_count = 3;
    info.max_players = 8;
    info.version = anotherGameVersion();
    info.spectator_count = 5;
    info.max_spectators = 6;
    return info;
}

TEST(MessagesVersionTest, ServerInfoRoundTripsAllSevenFields) {
    ServerInfoData const info = sampleServerInfo();
    ServerInfoData const round = decodeServerInfo(encodeServerInfo(info));
    EXPECT_EQ(round.server_name, info.server_name);
    EXPECT_EQ(round.map_name, info.map_name);
    EXPECT_EQ(round.player_count, info.player_count);
    EXPECT_EQ(round.max_players, info.max_players);
    EXPECT_TRUE(round.version == info.version);
    EXPECT_EQ(round.spectator_count, info.spectator_count);
    EXPECT_EQ(round.max_spectators, info.max_spectators);

    EXPECT_TRUE(decodeServerInfo(encodeServerInfo(ServerInfoData{})).version ==
                std::optional<GameVersion>(k_game_version));
}

TEST(MessagesVersionTest, ServerInfoWithoutAVersionIsFiveBytesShorterAndDecodesNone) {
    ServerInfoData with = sampleServerInfo();
    ServerInfoData without = with;
    without.version = std::nullopt;
    std::vector<std::byte> const a = encodeServerInfo(with);
    std::vector<std::byte> const b = encodeServerInfo(without);
    EXPECT_EQ(a.size(), b.size() + 5);
    ServerInfoData const round = decodeServerInfo(b);
    EXPECT_FALSE(round.version.has_value());
    EXPECT_EQ(round.player_count, with.player_count);
    EXPECT_EQ(round.max_players, with.max_players);
    EXPECT_EQ(round.spectator_count, 0);
    EXPECT_EQ(round.max_spectators, 0);
}

TEST(MessagesVersionTest, AServerInfoCutInsideTheVersionKeepsTheCountsAndNamesNone) {
    ServerInfoData const info = sampleServerInfo();
    std::vector<std::byte> const dg = encodeServerInfo(info);
    for (std::ptrdiff_t const cut : {3, 4}) {
        ServerInfoData const round = decodeServerInfo({dg.begin(), dg.end() - cut});
        EXPECT_FALSE(round.version.has_value()) << cut;
        EXPECT_EQ(round.player_count, info.player_count);
        EXPECT_EQ(round.max_players, info.max_players);
        EXPECT_EQ(round.spectator_count, 0) << cut;
        EXPECT_EQ(round.max_spectators, 0) << cut;
    }
    // 5 bytes cut is the versionless form; 6 reaches max_players.
    EXPECT_THROW(decodeServerInfo({dg.begin(), dg.end() - 6}), std::runtime_error);
}

TEST(MessagesVersionTest, AServerInfoWithInvalidVersionBytesNamesNone) {
    std::vector<std::byte> const dg = encodeServerInfo(sampleServerInfo());
    std::size_t const at = dg.size() - 5;
    EXPECT_FALSE(decodeServerInfo(withVersionBytes(dg, at, 26, 0, 'A')).version.has_value());
    EXPECT_FALSE(decodeServerInfo(withVersionBytes(dg, at, 26, 10, 'a')).version.has_value());
    EXPECT_FALSE(decodeServerInfo(withVersionBytes(dg, at, 100, 10, 'A')).version.has_value());
}

// A server from before the spectator places ends its reply behind the version.
TEST(MessagesVersionTest, AServerInfoWithoutBothSpectatorBytesReadsNoSpectatorsAndKeepsTheRest) {
    ServerInfoData const info = sampleServerInfo();
    std::vector<std::byte> const dg = encodeServerInfo(info);
    for (std::ptrdiff_t const cut : {2, 1}) {
        SCOPED_TRACE(cut);
        ServerInfoData const round = decodeServerInfo({dg.begin(), dg.end() - cut});
        EXPECT_EQ(round.spectator_count, 0);
        EXPECT_EQ(round.max_spectators, 0);
        EXPECT_EQ(round.server_name, info.server_name);
        EXPECT_EQ(round.map_name, info.map_name);
        EXPECT_EQ(round.player_count, info.player_count);
        EXPECT_EQ(round.max_players, info.max_players);
        EXPECT_TRUE(round.version == info.version);
    }
}

TEST(MessagesVersionTest, BytesBehindTheSpectatorPlacesOfAServerInfoAreIgnored) {
    ServerInfoData const info = sampleServerInfo();
    std::vector<std::byte> dg = encodeServerInfo(info);
    dg.insert(dg.end(), {std::byte{0xAA}, std::byte{0xBB}, std::byte{0xCC}});
    EXPECT_EQ(encodeServerInfo(decodeServerInfo(dg)), encodeServerInfo(info));
}

TEST(MessagesVersionTest, TheSpectatorBytesAreReadBehindAnInvalidVersionToo) {
    ServerInfoData const info = sampleServerInfo();
    std::vector<std::byte> const dg = encodeServerInfo(info);
    ServerInfoData const round = decodeServerInfo(withVersionBytes(dg, dg.size() - 5, 26, 0, 'A'));
    ASSERT_FALSE(round.version.has_value()) << "setup";
    EXPECT_EQ(round.spectator_count, info.spectator_count);
    EXPECT_EQ(round.max_spectators, info.max_spectators);
}

// --- varint match state and match event ---

void expectSameMatchState(MatchStateData const& got, MatchStateData const& want) {
    EXPECT_EQ(got.mode, want.mode);
    EXPECT_EQ(got.phase, want.phase);
    EXPECT_EQ(got.phase_ends_ns, want.phase_ends_ns);
    EXPECT_EQ(got.team_scores, want.team_scores);
    EXPECT_EQ(got.queue, want.queue);
    EXPECT_EQ(got.round_index, want.round_index);
    EXPECT_EQ(got.team_count, want.team_count);
    EXPECT_EQ(got.zone_owners, want.zone_owners);
    EXPECT_EQ(got.mode_changes, want.mode_changes);
    EXPECT_EQ(got.overtime, want.overtime);
    EXPECT_EQ(got.suit_cap_thirds, want.suit_cap_thirds);
    EXPECT_EQ(got.team_population, want.team_population);
    EXPECT_EQ(got.shootout_lines, want.shootout_lines);
}

/// A match state whose every field sits at an extreme: lists of 255 entries.
MatchStateData extremeMatchState(bool low) {
    constexpr std::int64_t k_lo = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t k_hi = std::numeric_limits<std::int64_t>::max();
    MatchStateData state;
    state.mode = ModeKind::k_duel;
    state.phase = MatchPhase::k_intermission;
    state.phase_ends_ns = low ? k_lo : k_hi;
    for (std::size_t i = 0; i < state.team_scores.size(); ++i) {
        state.team_scores[i] = (i % 2 == 0) == low ? k_lo : k_hi;
    }
    state.round_index = low ? 0 : std::numeric_limits<std::uint32_t>::max();
    state.mode_changes = low ? 0 : std::numeric_limits<std::uint32_t>::max();
    state.team_count = k_max_teams;
    state.queue.assign(255, std::numeric_limits<std::uint64_t>::max());
    for (std::size_t i = 0; i < 255; ++i) {
        state.zone_owners.push_back(i % 2 == 0 ? k_zone_closed
                                               : static_cast<std::uint8_t>(i % (k_max_teams + 1)));
    }
    for (std::uint8_t t = 1; t <= k_max_teams; ++t) {
        state.shootout_lines[t].assign(255, std::numeric_limits<std::uint64_t>::max());
    }
    state.team_population = {255, 0, 255, 1, 255};
    state.suit_cap_thirds = {0, 3, 1};
    state.overtime = OvertimeKind::k_flag_held;
    return state;
}

TEST(MatchStateVarintTest, ExtremesRoundTrip) {
    for (bool const low : {true, false}) {
        SCOPED_TRACE(low);
        MatchStateData const state = extremeMatchState(low);
        expectSameMatchState(decodeMatchState(encodeMatchState(state)), state);
    }
}

TEST(MatchStateVarintTest, LongerListsAreCutToTheirFirst255) {
    MatchStateData state;
    for (std::uint64_t i = 0; i < 300; ++i) state.queue.push_back(i + 1);
    for (std::size_t i = 0; i < 300; ++i)
        state.zone_owners.push_back(static_cast<std::uint8_t>(i % 3));
    MatchStateData const got = decodeMatchState(encodeMatchState(state));
    EXPECT_EQ(got.queue,
              std::vector<std::uint64_t>(state.queue.begin(), state.queue.begin() + 255));
    EXPECT_EQ(got.zone_owners, std::vector<std::uint8_t>(state.zone_owners.begin(),
                                                         state.zone_owners.begin() + 255));
}

TEST(MatchStateVarintTest, ADatagramCutAtAnyByteIsRejected) {
    MatchStateData state = extremeMatchState(false);
    state.queue.resize(3);
    state.zone_owners.resize(2);
    for (auto& line : state.shootout_lines) line.resize(line.empty() ? 0 : 2);
    std::vector<std::byte> const dg = encodeMatchState(state);
    for (std::size_t len = 0; len < dg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeMatchState(std::vector<std::byte>(
                         dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
    std::vector<std::byte> longer = dg;
    longer.push_back(std::byte{0xAB});
    expectSameMatchState(decodeMatchState(longer), state);
}

/// A default k_match_state built from the documented layout, with round_index and mode_changes
/// given as raw varint bytes.
std::vector<std::byte> rawMatchState(std::vector<std::byte> const& round_index,
                                     std::vector<std::byte> const& mode_changes) {
    MatchStateData const d;
    std::vector<std::byte> dg{static_cast<std::byte>(MessageType::k_match_state),
                              static_cast<std::byte>(d.mode), static_cast<std::byte>(d.phase)};
    appendZigzagVarint(dg, 0);                                         // phase_ends_ns
    for (int i = 0; i <= k_max_teams; ++i) appendZigzagVarint(dg, 0);  // team_scores
    dg.insert(dg.end(), round_index.begin(), round_index.end());
    dg.push_back(std::byte{0});  // team_count
    dg.push_back(std::byte{0});  // queue count
    dg.push_back(std::byte{0});  // zone count
    dg.insert(dg.end(), mode_changes.begin(), mode_changes.end());
    dg.push_back(static_cast<std::byte>(d.overtime));
    for (std::uint8_t const cap : d.suit_cap_thirds) dg.push_back(static_cast<std::byte>(cap));
    for (int i = 0; i <= k_max_teams; ++i) dg.push_back(std::byte{0});  // team_population
    for (int t = 1; t <= k_max_teams; ++t) dg.push_back(std::byte{0});  // shown lines
    return dg;
}

TEST(MatchStateVarintTest, TheDocumentedLayoutIsWhatEncodeWrites) {
    EXPECT_EQ(rawMatchState(varintBytes(0), varintBytes(0)), encodeMatchState(MatchStateData{}));
}

TEST(MatchStateVarintTest, ShownLineIdsAreVarints) {
    MatchStateData state;
    state.shootout_lines[1] = {300, std::numeric_limits<std::uint64_t>::max()};
    std::vector<std::byte> want = rawMatchState(varintBytes(0), varintBytes(0));
    want.resize(want.size() - k_max_teams);  // the shown lines, rebuilt below
    want.push_back(std::byte{2});
    appendVarint(want, 300);
    appendVarint(want, std::numeric_limits<std::uint64_t>::max());
    for (int t = 2; t <= k_max_teams; ++t) want.push_back(std::byte{0});
    EXPECT_EQ(encodeMatchState(state), want);
    expectSameMatchState(decodeMatchState(want), state);
}

TEST(MatchStateVarintTest, RoundIndexOrModeChangesAboveUint32MaxIsRejected) {
    std::uint64_t const max = std::numeric_limits<std::uint32_t>::max();
    EXPECT_NO_THROW((void)decodeMatchState(rawMatchState(varintBytes(max), varintBytes(max))));
    EXPECT_THROW((void)decodeMatchState(rawMatchState(varintBytes(max + 1), varintBytes(0))),
                 std::runtime_error);
    EXPECT_THROW((void)decodeMatchState(rawMatchState(varintBytes(0), varintBytes(max + 1))),
                 std::runtime_error);
}

TEST(MatchStateVarintTest, AnElevenByteVarintIsRejected) {
    std::vector<std::byte> eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0});
    EXPECT_THROW((void)decodeMatchState(rawMatchState(eleven, varintBytes(0))), std::runtime_error);
    EXPECT_THROW((void)decodeMatchState(rawMatchState(varintBytes(0), eleven)), std::runtime_error);
}

std::vector<std::byte> zigzagBytes(std::int64_t v) {
    std::vector<std::byte> out;
    appendZigzagVarint(out, v);
    return out;
}

/// A k_match_event built from the documented layout, with value, distance and zone index as raw
/// varints.
std::vector<std::byte> rawMatchEvent(
    MatchEventKind kind, std::vector<std::byte> const& round_index,
    std::vector<std::byte> const& value, std::vector<std::byte> const& distance,
    std::vector<std::byte> const& zone_index = zigzagBytes(k_flag_no_zone)) {
    std::vector<std::byte> dg{static_cast<std::byte>(MessageType::k_match_event),
                              static_cast<std::byte>(kind)};
    dg.insert(dg.end(), round_index.begin(), round_index.end());
    appendVarint(dg, 7);         // subject
    appendVarint(dg, 8);         // other
    dg.push_back(std::byte{1});  // winner_team
    dg.push_back(std::byte{0});  // detail
    dg.insert(dg.end(), value.begin(), value.end());
    dg.insert(dg.end(), distance.begin(), distance.end());
    dg.insert(dg.end(), zone_index.begin(), zone_index.end());
    return dg;
}

TEST(MatchEventVarintTest, TheDocumentedLayoutIsWhatEncodeWrites) {
    MatchEventData const e{.kind = MatchEventKind::k_player_joined,
                           .round_index = 300,
                           .subject_agent = 7,
                           .other_agent = 8,
                           .winner_team = 1,
                           .value = -5,
                           .distance_mm = 9};
    EXPECT_EQ(rawMatchEvent(e.kind, varintBytes(300), zigzagBytes(-5), varintBytes(9)),
              encodeMatchEvent(e));

    MatchEventData zone_flag = e;
    zone_flag.kind = MatchEventKind::k_flag_taken;
    zone_flag.zone_index = 200;
    EXPECT_EQ(rawMatchEvent(zone_flag.kind, varintBytes(300), zigzagBytes(-5), varintBytes(9),
                            zigzagBytes(200)),
              encodeMatchEvent(zone_flag));
}

// The zones of a map that k_match_state can carry owners for: 255, so 254 is the last index.
constexpr std::int32_t k_last_zone_index = 254;

TEST(MatchEventVarintTest, TheZoneIndexRoundTripsForEveryFlagKind) {
    for (MatchEventKind const kind :
         {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_returned,
          MatchEventKind::k_flag_captured, MatchEventKind::k_flag_dropped}) {
        for (std::int32_t const zone : {k_flag_no_zone, 0, k_last_zone_index}) {
            MatchEventData const e{.kind = kind,
                                   .subject_agent = 4,
                                   .winner_team = 2,
                                   .distance_mm = 9,
                                   .zone_index = zone};
            EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(e)), e)
                << "kind " << static_cast<int>(kind) << " zone " << zone;
        }
    }
}

// The far values are the ones that would turn into a legal index if cut to 32 or 8 bits.
TEST(MatchEventVarintTest, AZoneIndexOutsideTheLegalRangeIsRejected) {
    std::int64_t const two32 = std::int64_t{1} << 32;
    for (std::int64_t const bad :
         {std::int64_t{k_flag_no_zone} - 1, std::int64_t{k_last_zone_index} + 1, std::int64_t{256},
          two32, two32 - 1, -two32, std::numeric_limits<std::int64_t>::min(),
          std::numeric_limits<std::int64_t>::max()}) {
        EXPECT_EQ(matchEventError(rawMatchEvent(MatchEventKind::k_flag_taken, varintBytes(0),
                                                zigzagBytes(0), varintBytes(0), zigzagBytes(bad))),
                  "net message: bad event zone")
            << bad;
    }
}

TEST(MatchEventVarintTest, ADatagramWithoutItsWholeZoneIndexIsTruncated) {
    std::vector<std::byte> const whole = zigzagBytes(k_last_zone_index);
    ASSERT_EQ(whole.size(), 2u) << "test setup: a zone index that can be cut in half";
    for (std::size_t keep = 0; keep < whole.size(); ++keep) {
        std::vector<std::byte> const part(whole.begin(),
                                          whole.begin() + static_cast<std::ptrdiff_t>(keep));
        EXPECT_EQ(matchEventError(rawMatchEvent(MatchEventKind::k_flag_taken, varintBytes(0),
                                                zigzagBytes(0), varintBytes(0), part)),
                  "net message: truncated match event")
            << keep << " bytes";
    }
}

TEST(MatchEventVarintTest, EveryKindRoundTripsWithExtremeAllowedValues) {
    constexpr std::uint64_t k_max_id = std::numeric_limits<std::uint64_t>::max();
    constexpr std::int32_t k_lo = std::numeric_limits<std::int32_t>::min();
    constexpr std::int32_t k_hi = std::numeric_limits<std::int32_t>::max();
    for (int k = 0; k <= static_cast<int>(MatchEventKind::k_flag_denial); ++k) {
        auto const kind = static_cast<MatchEventKind>(k);
        SCOPED_TRACE(k);
        for (bool const low : {true, false}) {
            MatchEventData e{.kind = kind,
                             .round_index = low ? 0 : std::numeric_limits<std::uint32_t>::max(),
                             .subject_agent = low ? 0 : k_max_id,
                             .other_agent = low ? k_max_id : 0,
                             .winner_team = low ? std::uint8_t{0} : k_max_teams,
                             .detail = low ? std::uint8_t{0} : std::uint8_t{1},
                             .value = low ? k_lo : k_hi,
                             .distance_mm = low ? 0 : k_hi};
            if (kind == MatchEventKind::k_kill) e.value = low ? 0 : k_kill_value_midair;
            if (kind == MatchEventKind::k_team_joined && !low) e.winner_team = k_spectator_team;
            EXPECT_EQ(decodeMatchEvent(encodeMatchEvent(e)), e);
        }
    }
}

TEST(MatchEventVarintTest, BytesAfterTheZoneIndexAreIgnored) {
    MatchEventData const e{.kind = MatchEventKind::k_player_left, .subject_agent = 4};
    std::vector<std::byte> dg = encodeMatchEvent(e);
    dg.push_back(std::byte{0x80});
    dg.push_back(std::byte{0xFF});
    EXPECT_EQ(decodeMatchEvent(dg), e);
}

TEST(MatchEventVarintTest, ADistanceAboveInt32MaxOrNegativeIsRejected) {
    auto const ev = [](std::uint64_t distance) {
        return rawMatchEvent(MatchEventKind::k_player_joined, varintBytes(0), zigzagBytes(0),
                             varintBytes(distance));
    };
    std::uint64_t const max = std::numeric_limits<std::int32_t>::max();
    EXPECT_EQ(decodeMatchEvent(ev(max)).distance_mm, std::numeric_limits<std::int32_t>::max());
    EXPECT_THROW((void)decodeMatchEvent(ev(max + 1)), std::runtime_error);
    // A negative distance as its 64-bit two's-complement value.
    EXPECT_THROW((void)decodeMatchEvent(ev(static_cast<std::uint64_t>(std::int64_t{-1}))),
                 std::runtime_error);
}

TEST(MatchEventVarintTest, AValueOutsideInt32IsRejected) {
    std::int64_t const lo = std::numeric_limits<std::int32_t>::min();
    std::int64_t const hi = std::numeric_limits<std::int32_t>::max();
    for (std::int64_t const bad : {hi + 1, lo - 1}) {
        SCOPED_TRACE(bad);
        EXPECT_THROW(
            (void)decodeMatchEvent(rawMatchEvent(MatchEventKind::k_player_joined, varintBytes(0),
                                                 zigzagBytes(bad), varintBytes(0))),
            std::runtime_error);
    }
}

TEST(MatchEventVarintTest, ARoundIndexAboveUint32MaxIsRejected) {
    std::uint64_t const max = std::numeric_limits<std::uint32_t>::max();
    EXPECT_EQ(decodeMatchEvent(rawMatchEvent(MatchEventKind::k_overtime, varintBytes(max),
                                             zigzagBytes(0), varintBytes(0)))
                  .round_index,
              max);
    EXPECT_THROW(
        (void)decodeMatchEvent(rawMatchEvent(MatchEventKind::k_overtime, varintBytes(max + 1),
                                             zigzagBytes(0), varintBytes(0))),
        std::runtime_error);
}

TEST(MatchEventVarintTest, AMalformedVarintIsRejected) {
    std::vector<std::byte> eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0});
    EXPECT_THROW((void)decodeMatchEvent(rawMatchEvent(MatchEventKind::k_player_joined, eleven,
                                                      zigzagBytes(0), varintBytes(0))),
                 std::runtime_error);
}

TEST(MatchEventVarintTest, ADatagramCutAtAnyByteIsRejected) {
    MatchEventData const e{.kind = MatchEventKind::k_flag_taken,
                           .round_index = 70000,
                           .subject_agent = std::numeric_limits<std::uint64_t>::max(),
                           .other_agent = 300,
                           .winner_team = 2,
                           .detail = 2,
                           .value = -123456,
                           .distance_mm = 99999};
    std::vector<std::byte> const dg = encodeMatchEvent(e);
    for (std::size_t len = 0; len < dg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeMatchEvent(std::vector<std::byte>(
                         dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
}

// --- Snapshot part uplink slack (optional field 2) ---

/// The uplink slack's classes: absent, 0, the one-byte edges 63 and -64, the two-byte edges 64 and
/// -65, and the wire bound +-127.
std::vector<std::optional<std::int8_t>> uplinkSlackValues() {
    return {std::nullopt,    std::int8_t{0},   std::int8_t{63},  std::int8_t{-64},
            std::int8_t{64}, std::int8_t{-65}, std::int8_t{127}, std::int8_t{-127}};
}

/// The slack's documented size: absent 0 bytes, one byte within -64..63, two bytes otherwise.
std::size_t uplinkSlackFieldBytes(std::optional<std::int8_t> slack) {
    if (!slack.has_value()) return 0;
    return *slack >= -64 && *slack <= 63 ? 1 : 2;
}

/// Bases for the slack matrix: the other fields at their extremes, with and without a base.
std::vector<SnapshotPartHeader> uplinkSlackBaseHeaders() {
    SnapshotPartHeader const extreme = extremePartHeader();
    SnapshotPartHeader no_base = extreme;
    no_base.base_tick_ns.reset();
    SnapshotPartHeader const small{.tick_ns = 20, .base_tick_ns = 10, .index = 0, .count = 1};
    SnapshotPartHeader const plain{.tick_ns = 0, .index = 0, .count = 1};
    return {extreme, no_base, small, plain};
}

TEST(SnapshotPartUplinkSlackTest, RoundTripsWithAndWithoutABaseAndExtremeFields) {
    for (SnapshotPartHeader h : uplinkSlackBaseHeaders()) {
        for (std::optional<std::int8_t> const slack : uplinkSlackValues()) {
            h.uplink_slack_ticks = slack;
            SCOPED_TRACE(testing::Message() << h.tick_ns << " base " << h.base_tick_ns.has_value()
                                            << " slack " << (slack ? int{*slack} : 999));
            std::vector<std::byte> const dg = encodeSnapshotPart(h, someDelta());
            EXPECT_EQ(decodeSnapshotPartHeader(dg), h);
            EXPECT_EQ(decodeSnapshotPartDelta(dg), someDelta());
        }
    }
}

TEST(SnapshotPartUplinkSlackTest, TheFieldTakesZeroOneOrTwoBytes) {
    for (SnapshotPartHeader h : uplinkSlackBaseHeaders()) {
        h.uplink_slack_ticks.reset();
        std::size_t const without = snapshotPartHeaderBytes(h);
        for (std::optional<std::int8_t> const slack : uplinkSlackValues()) {
            h.uplink_slack_ticks = slack;
            SCOPED_TRACE(slack ? int{*slack} : 999);
            std::size_t const with = snapshotPartHeaderBytes(h);
            EXPECT_EQ(with - without, uplinkSlackFieldBytes(slack));
            EXPECT_EQ(encodeSnapshotPart(h, {}).size(), with);
            EXPECT_LE(with, k_snapshot_part_header_max_bytes);
        }
    }
}

TEST(SnapshotPartUplinkSlackTest, EveryFieldAtItsLargestStaysWithinTheMaximum) {
    for (std::int8_t const slack : {std::int8_t{127}, std::int8_t{-127}}) {
        SnapshotPartHeader h = extremePartHeader();
        h.uplink_slack_ticks = slack;
        EXPECT_LE(snapshotPartHeaderBytes(h), k_snapshot_part_header_max_bytes) << int{slack};
    }
}

/// A header with no delta whose last field is map_generation, with flags bit 2 set and
/// `slack_varint` (already zigzagged) appended as the slack field.
std::vector<std::byte> partWithRawSlack(std::optional<std::uint64_t> slack_varint) {
    std::vector<std::byte> dg = encodeSnapshotPart({.tick_ns = 20, .index = 0, .count = 1}, {});
    dg.at(1) |= std::byte{1 << 2};
    if (slack_varint.has_value()) appendVarint(dg, *slack_varint);
    return dg;
}

TEST(SnapshotPartUplinkSlackTest, AHandBuiltFieldDecodesAsTheZigzagValue) {
    // zigzag(-127) = 253, zigzag(127) = 254: the documented wire bound decodes.
    EXPECT_EQ(decodeSnapshotPartHeader(partWithRawSlack(253)).uplink_slack_ticks,
              std::optional<std::int8_t>{-127});
    EXPECT_EQ(decodeSnapshotPartHeader(partWithRawSlack(254)).uplink_slack_ticks,
              std::optional<std::int8_t>{127});
}

TEST(SnapshotPartUplinkSlackTest, RejectsAValueOutsideTheWireBound) {
    // zigzag(128) = 256, zigzag(-128) = 255, and a far larger one.
    for (std::uint64_t const raw : {std::uint64_t{256}, std::uint64_t{255}, std::uint64_t{4096}}) {
        SCOPED_TRACE(raw);
        expectPartRejected(partWithRawSlack(raw));
    }
}

TEST(SnapshotPartUplinkSlackTest, RejectsFlagsBitTwoWithTheFieldMissing) {
    expectPartRejected(partWithRawSlack(std::nullopt));
}

TEST(SnapshotPartUplinkSlackTest, AnUndefinedBitBesideTheSlackStillThrows) {
    SnapshotPartHeader const h{.tick_ns = 20, .index = 0, .count = 1, .uplink_slack_ticks = 3};
    std::vector<std::byte> dg = encodeSnapshotPart(h, {});
    ASSERT_EQ(decodeSnapshotPartHeader(dg), h);
    dg.at(1) |= std::byte{1 << 3};
    expectPartRejected(dg);
}

}  // namespace
}  // namespace unbound
