/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/beam_hit.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
namespace {

ProjectileState roundOf(weapon::WeaponType weapon) {
    ProjectileState round;
    round.spawn.weapon = weapon;
    return round;
}

TEST(IsBeamHitTest, ARailgunRoundThatEndedOnAnAgentIsAHitForEveryAgentId) {
    ProjectileState round = roundOf(weapon::WeaponType::k_railgun);
    for (std::uint64_t const agent : {std::uint64_t{0}, std::uint64_t{7}}) {
        round.scratch.struck_agent = agent;
        EXPECT_TRUE(isBeamHit(round)) << "agent " << agent;
    }
}

TEST(IsBeamHitTest, ARailgunRoundWithoutAStruckAgentIsNoHitFlyingOrEnded) {
    ProjectileState round = roundOf(weapon::WeaponType::k_railgun);
    EXPECT_FALSE(isBeamHit(round));
    round.live.should_despawn = true;
    EXPECT_FALSE(isBeamHit(round));
}

TEST(IsBeamHitTest, AStruckAgentCountsForBeamBodiesOnly) {
    int others = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.type == weapon::WeaponType::k_none) continue;
        ProjectileState round = roundOf(d.type);
        round.scratch.struck_agent = 7;
        bool const beam = isBeamProjectile(weapon::projectile(d.type));
        EXPECT_EQ(isBeamHit(round), beam) << d.name;
        if (!beam) ++others;
    }
    EXPECT_GT(others, 0);
    ProjectileState disc = roundOf(weapon::WeaponType::k_disc_launcher_m);
    disc.scratch.struck_agent = 7;
    EXPECT_FALSE(isBeamHit(disc));
}

TEST(BeamHitMessageTest, RoundTripsTheProjectileId) {
    for (std::uint64_t const id : {std::uint64_t{0}, (std::uint64_t{3} << 32) | 12U,
                                   std::numeric_limits<std::uint64_t>::max()}) {
        std::vector<std::byte> const datagram = encodeBeamHit(id);
        EXPECT_EQ(messageType(datagram), MessageType::k_beam_hit);
        EXPECT_EQ(decodeBeamHit(datagram), id);
    }
}

TEST(BeamHitMessageTest, IsTheTypeByteThenTheIdLittleEndian) {
    std::vector<std::byte> const datagram = encodeBeamHit(0x0807060504030201ULL);
    ASSERT_EQ(datagram.size(), 9U);
    for (std::size_t i = 1; i < datagram.size(); ++i) {
        EXPECT_EQ(std::to_integer<std::size_t>(datagram[i]), i);
    }
}

TEST(BeamHitMessageTest, BytesAfterTheIdAreIgnored) {
    std::vector<std::byte> datagram = encodeBeamHit(42);
    datagram.push_back(std::byte{0xFF});
    datagram.push_back(std::byte{0x01});
    EXPECT_EQ(decodeBeamHit(datagram), 42U);
}

TEST(BeamHitMessageTest, EveryShorterDatagramThrows) {
    std::vector<std::byte> datagram = encodeBeamHit(42);
    while (!datagram.empty()) {
        datagram.pop_back();
        EXPECT_THROW((void)decodeBeamHit(datagram), std::runtime_error) << datagram.size();
    }
}

TEST(BeamHitMessageTest, AnotherMessageTypeThrows) {
    std::vector<std::byte> datagram = encodeBeamHit(42);
    datagram[0] = static_cast<std::byte>(MessageType::k_hello);
    EXPECT_THROW((void)decodeBeamHit(datagram), std::runtime_error);
}

}  // namespace
}  // namespace unbound
