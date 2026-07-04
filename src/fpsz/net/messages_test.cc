#include "src/fpsz/net/messages.hpp"

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"

namespace fpsz {
namespace {

WorldState makeWorld() {
    WorldState w;
    w.tick = tickFromNanos(70'000'000);
    PlayerState ego;
    ego.agent_id = 0;
    ego.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 5000 * mm};
    ego.armor = 100;
    PlayerState bot;
    bot.agent_id = 3;
    bot.position = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
    w.agents = {ego, bot};
    return w;
}

TEST(MessagesTest, HelloTypeRoundTrips) {
    std::vector<std::byte> const dg = encodeHello();
    EXPECT_EQ(messageType(dg), MessageType::k_hello);
}

TEST(MessagesTest, WelcomeCarriesAgentIdAndWorld) {
    WorldState const world = makeWorld();
    std::vector<std::byte> const dg = encodeWelcome(42, world);

    EXPECT_EQ(messageType(dg), MessageType::k_welcome);
    EXPECT_EQ(decodeWelcomeAgentId(dg), 42U);

    WorldState const got = decodeWelcomeWorld(dg);
    EXPECT_EQ(toNanos(got.tick), toNanos(world.tick));
    ASSERT_EQ(got.agents.size(), world.agents.size());
    EXPECT_EQ(got.agents[0].agent_id, 0U);
    EXPECT_EQ(got.agents[1].agent_id, 3U);
    EXPECT_EQ(toMillimeters(got.agents[1].position.x), toMillimeters(world.agents[1].position.x));
}

TEST(MessagesTest, InputRoundTrips) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(50'000'000);
    in.move_right = true;
    in.fire_held = true;
    in.desired_weapon = WeaponType::k_chaingun;
    in.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    in.dash_double_tap_window = 250'000'000 * ns;

    PlayerInputState in2;
    in2.timestamp = tickFromNanos(60'000'000);
    in2.fire_held = false;
    std::vector<std::byte> const dg = encodeInputs({in, in2});
    EXPECT_EQ(messageType(dg), MessageType::k_inputs);
    std::vector<PlayerInputState> const got = decodeInputs(dg);
    ASSERT_EQ(got.size(), 2U);
    EXPECT_EQ(got[0].move_right, in.move_right);
    EXPECT_EQ(got[0].fire_held, in.fire_held);
    EXPECT_EQ(toMillimeters(got[0].aim_target.x), toMillimeters(in.aim_target.x));
    EXPECT_EQ(toNanos(got[1].timestamp), toNanos(in2.timestamp));
    EXPECT_EQ(got[1].fire_held, in2.fire_held);
}

TEST(MessagesTest, SnapshotRoundTrips) {
    WorldState const world = makeWorld();
    std::vector<std::byte> const dg = encodeSnapshot(world);
    EXPECT_EQ(messageType(dg), MessageType::k_snapshot);
    WorldState const got = decodeSnapshot(dg);
    EXPECT_EQ(got.agents.size(), world.agents.size());
    EXPECT_EQ(toNanos(got.tick), toNanos(world.tick));
}

TEST(MessagesTest, SpawnRequestRoundTrips) {
    std::vector<std::byte> const dg =
        encodeSpawnRequest(SpawnRequestData{SuitType::k_heavy, 3000, -1500});
    EXPECT_EQ(messageType(dg), MessageType::k_spawn_request);
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(got.suit, SuitType::k_heavy);
    EXPECT_EQ(got.x_mm, 3000);
    EXPECT_EQ(got.y_mm, -1500);
}

TEST(MessagesTest, RejectsEmptyAndWrongType) {
    EXPECT_THROW(messageType(std::vector<std::byte>{}), std::runtime_error);
    std::vector<std::byte> const hello = encodeHello();
    EXPECT_THROW(decodeSnapshot(hello), std::runtime_error);  // hello decoded as snapshot
    EXPECT_THROW(decodeWelcomeWorld(hello), std::runtime_error);
}

TEST(MessagesTest, PingPongRoundTripsAndRejectsCrossDecoding) {
    std::vector<std::byte> const ping = encodePing(0x1122334455667788LL);
    EXPECT_EQ(messageType(ping), MessageType::k_ping);
    EXPECT_EQ(decodePing(ping), 0x1122334455667788LL);

    std::vector<std::byte> const pong = encodePong(-42);
    EXPECT_EQ(messageType(pong), MessageType::k_pong);
    EXPECT_EQ(decodePong(pong), -42);

    EXPECT_THROW(decodePong(ping), std::runtime_error);  // a ping is not a pong
    EXPECT_THROW(decodePing(pong), std::runtime_error);
}

}  // namespace
}  // namespace fpsz
