/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The k_round_listing codec, hostile datagrams included.
#include "src/unbound/net/round_listing.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

/// The type byte and the map generation.
constexpr std::size_t k_header_bytes = 5;

ProjectileState roundOf(std::uint64_t id, weapon::WeaponType w) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = 7;
    p.spawn.owner_team = 2;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(1'230'000'000);
    p.spawn.origin = Vec3Point<ExactLength>{1 * mm, -2 * mm, 3 * mm};
    p.live.prev_position = Vec3Point<ExactLength>{100 * mm, 200 * mm, 300 * mm};
    p.live.position = Vec3Point<ExactLength>{110 * mm, 190 * mm, 290 * mm};
    p.live.velocity = Vec3<ExactSpeed>{1'000 * mm / s, -1'001 * mm / s, -999 * mm / s};
    return p;
}

/// One round per motion, a shockwave part that pushed and bounced, and one with a countdown that
/// left the map.
RoundListing everyKind() {
    ProjectileState const free = roundOf(1, weapon::WeaponType::k_disc_launcher_m);
    ProjectileState stuck = roundOf(2, weapon::WeaponType::k_imploder_s);
    stuck.live.motion = ProjectileMotion::k_stuck;
    stuck.live.armed_remaining_ns = 770'000'000 * ns;
    ProjectileState attached = roundOf(3, weapon::WeaponType::k_imploder_s);
    attached.live.motion = ProjectileMotion::k_attached;
    attached.live.armed_remaining_ns = 550'000'000 * ns;
    attached.live.attached_agent = 12;
    attached.live.attach_offset = Vec3<ExactLength>{5 * mm, -6 * mm, 900 * mm};
    ProjectileState wave = roundOf(4, referenceWeapon(weapon::ProjectileType::k_shockwave));
    wave.live.shockwave_hits.agents[0] = 12;
    wave.live.shockwave_hits.agents[1] = 13;
    wave.live.shockwave_hits.agent_count = 2;
    wave.live.shockwave_hits.flags[0] = 99;
    wave.live.shockwave_hits.flag_count = 1;
    wave.live.shockwave_hits.bounces = 3;
    ProjectileState loose = roundOf(5, weapon::WeaponType::k_imploder_s);
    loose.live.armed_remaining_ns = 330'000'000 * ns;
    loose.live.left_map_at = tickFromNanos(1'500'000'000);
    return RoundListing{.map_generation = 3,
                        .tick = tickFromNanos(2'000'000'000),
                        .rounds = {free, stuck, attached, wave, loose}};
}

Bytes worldBytes(RoundListing const& listing) {
    WorldState w;
    w.tick = listing.tick;
    w.projectiles = listing.rounds;
    return serializeWorldState(w, SnapshotSections::k_projectiles);
}

/// \brief A datagram of generation 0 around `world`.
Bytes datagramAround(Bytes const& world) {
    Bytes out(k_header_bytes);
    out[0] = static_cast<std::byte>(MessageType::k_round_listing);
    out.insert(out.end(), world.begin(), world.end());
    return out;
}

TEST(RoundListingTest, EveryFieldOfEveryKindOfRoundSurvivesTheRoundTrip) {
    RoundListing const sent = everyKind();
    RoundListing const got = decodeRoundListing(encodeRoundListing(sent));
    EXPECT_EQ(got.map_generation, sent.map_generation);
    EXPECT_EQ(got.tick, sent.tick);
    ASSERT_EQ(got.rounds.size(), sent.rounds.size());
    EXPECT_TRUE(worldBytes(got) == worldBytes(sent));
    EXPECT_EQ(got.rounds[2].live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(got.rounds[2].live.attached_agent, 12U);
    EXPECT_EQ(got.rounds[3].live.shockwave_hits, sent.rounds[3].live.shockwave_hits);
    EXPECT_EQ(got.rounds[4].live.armed_remaining_ns, sent.rounds[4].live.armed_remaining_ns);
    EXPECT_EQ(got.rounds[4].live.left_map_at, sent.rounds[4].live.left_map_at);
}

TEST(RoundListingTest, AnEmptyListOfAnyGenerationSurvivesTheRoundTrip) {
    for (std::uint32_t const generation : {0U, 1U, std::numeric_limits<std::uint32_t>::max()}) {
        RoundListing const got = decodeRoundListing(encodeRoundListing(
            RoundListing{.map_generation = generation, .tick = tickFromNanos(40'000'000)}));
        EXPECT_EQ(got.map_generation, generation);
        EXPECT_EQ(got.tick, tickFromNanos(40'000'000));
        EXPECT_TRUE(got.rounds.empty());
    }
}

TEST(RoundListingTest, TheDatagramIsTheTypeTheGenerationAndTheWorldsProjectileSection) {
    RoundListing listing = everyKind();
    listing.map_generation = 0x04030201U;
    Bytes const datagram = encodeRoundListing(listing);
    ASSERT_GT(datagram.size(), k_header_bytes);
    EXPECT_EQ(messageType(datagram), MessageType::k_round_listing);
    for (std::size_t i = 1; i < k_header_bytes; ++i) {
        EXPECT_EQ(std::to_integer<std::size_t>(datagram[i]), i) << "little-endian generation";
    }
    EXPECT_TRUE(Bytes(datagram.begin() + std::ptrdiff_t{k_header_bytes}, datagram.end()) ==
                worldBytes(listing));
}

TEST(RoundListingTest, ADatagramCutAnywhereThrows) {
    Bytes const datagram = encodeRoundListing(everyKind());
    for (std::size_t n = 0; n < datagram.size(); ++n) {
        Bytes const cut(datagram.begin(), std::next(datagram.begin(), static_cast<long>(n)));
        EXPECT_THROW((void)decodeRoundListing(cut), std::runtime_error) << n << " bytes";
    }
}

TEST(RoundListingTest, BytesAfterTheWorldAreIgnored) {
    Bytes const datagram = encodeRoundListing(everyKind());
    Bytes longer = datagram;
    longer.insert(longer.end(), 9, std::byte{0xFF});
    EXPECT_TRUE(encodeRoundListing(decodeRoundListing(longer)) == datagram);
}

TEST(RoundListingTest, ATickOutsideItsRangeThrows) {
    constexpr std::int64_t k_last_ns = std::int64_t{1} << 62;
    RoundListing listing = everyKind();
    for (std::int64_t const tick_ns : {std::int64_t{0}, k_last_ns}) {
        listing.tick = tickFromNanos(tick_ns);
        EXPECT_EQ(decodeRoundListing(encodeRoundListing(listing)).tick, listing.tick);
    }
    for (std::int64_t const tick_ns : {std::numeric_limits<std::int64_t>::min(), std::int64_t{-1},
                                       k_last_ns + 1, std::numeric_limits<std::int64_t>::max()}) {
        listing.tick = tickFromNanos(tick_ns);
        EXPECT_THROW((void)decodeRoundListing(encodeRoundListing(listing)), std::runtime_error)
            << tick_ns << " ns";
    }
}

TEST(RoundListingTest, AnotherTypeByteThrows) {
    Bytes datagram = encodeRoundListing(everyKind());
    datagram[0] = static_cast<std::byte>(MessageType::k_game_events);
    EXPECT_THROW((void)decodeRoundListing(datagram), std::runtime_error);
}

TEST(RoundListingTest, OtherSectionsThanTheProjectilesThrow) {
    WorldState const empty;
    ASSERT_NO_THROW((void)decodeRoundListing(
        datagramAround(serializeWorldState(empty, SnapshotSections::k_projectiles))));
    for (SnapshotSections const sections :
         {SnapshotSections::k_agents_only, SnapshotSections::k_full,
          SnapshotSections::k_projectiles | SnapshotSections::k_loadouts,
          SnapshotSections::k_projectiles | SnapshotSections::k_per_viewer}) {
        EXPECT_THROW((void)decodeRoundListing(datagramAround(serializeWorldState(empty, sections))),
                     std::runtime_error)
            << "sections " << static_cast<int>(sections);
    }
}

TEST(RoundListingTest, AWorldWithAnythingButRoundsThrows) {
    WorldState with_agent;
    with_agent.agents.emplace_back();
    WorldState with_flag;
    with_flag.flags.emplace_back();
    WorldState with_patch;
    RubberPatch patch;
    patch.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    with_patch.rubber_patches = {patch};
    for (WorldState const* w : {&with_agent, &with_flag, &with_patch}) {
        Bytes const world = serializeWorldState(*w, SnapshotSections::k_projectiles);
        ASSERT_NO_THROW((void)deserializeWorldState(world)) << "test setup: rejected as a world";
        EXPECT_THROW((void)decodeRoundListing(datagramAround(world)), std::runtime_error)
            << w->agents.size() << " agents, " << w->flags.size() << " flags";
    }
}

}  // namespace
}  // namespace unbound
