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

TEST(MessagesTest, SnapshotAckAndDeltaSnapshotRoundTrip) {
    std::vector<std::byte> const ack = encodeSnapshotAck(5'550'000'000LL);
    EXPECT_EQ(messageType(ack), MessageType::k_snapshot_ack);
    EXPECT_EQ(decodeSnapshotAck(ack), 5'550'000'000LL);

    std::vector<std::byte> const delta_bytes{std::byte{0xDE}, std::byte{0xAD}, std::byte{0xBE}};
    std::vector<std::byte> const msg = encodeDeltaSnapshot(1'230'000'000LL, delta_bytes);
    EXPECT_EQ(messageType(msg), MessageType::k_delta_snapshot);
    EXPECT_EQ(decodeDeltaSnapshotBaseTick(msg), 1'230'000'000LL);
    EXPECT_EQ(decodeDeltaSnapshotDelta(msg), delta_bytes);

    EXPECT_THROW(decodeSnapshotAck(msg), std::runtime_error);
    EXPECT_THROW(decodeDeltaSnapshotBaseTick(ack), std::runtime_error);
}

TEST(MessagesTest, PlayerInfoAndRosterRoundTrip) {
    PlayerInfoData info;
    info.name = "Shazbot Enjoyer";
    info.color_r = 255;
    info.color_g = 128;
    info.color_b = 0;
    info.effect_r = 0;
    info.effect_g = 224;
    info.effect_b = 255;
    std::vector<std::byte> const msg = encodePlayerInfo(info);
    EXPECT_EQ(messageType(msg), MessageType::k_player_info);
    PlayerInfoData const round = decodePlayerInfo(msg);
    EXPECT_EQ(round.name, info.name);
    EXPECT_EQ(round.color_r, 255);
    EXPECT_EQ(round.color_g, 128);
    EXPECT_EQ(round.color_b, 0);
    EXPECT_EQ(round.effect_r, 0);
    EXPECT_EQ(round.effect_g, 224);
    EXPECT_EQ(round.effect_b, 255);

    // Over-long names are capped on encode, never rejected.
    PlayerInfoData longname;
    longname.name = std::string(100, 'x');
    EXPECT_EQ(decodePlayerInfo(encodePlayerInfo(longname)).name.size(), k_max_player_name_bytes);

    std::vector<RosterEntryData> const entries = {
        RosterEntryData{0, info}, RosterEntryData{42, PlayerInfoData{"joiner", 1, 2, 3}}};
    std::vector<RosterEntryData> const roster = decodeRoster(encodeRoster(entries));
    ASSERT_EQ(roster.size(), 2u);
    EXPECT_EQ(roster[0].agent_id, 0u);
    EXPECT_EQ(roster[0].info.name, "Shazbot Enjoyer");
    EXPECT_EQ(roster[0].info.effect_g, 224);
    EXPECT_EQ(roster[1].agent_id, 42u);
    EXPECT_EQ(roster[1].info.name, "joiner");
    EXPECT_EQ(roster[1].info.color_b, 3);

    EXPECT_THROW(decodeRoster(msg), std::runtime_error);  // player info is not a roster
}

TEST(MessagesTest, StatsRoundTrip) {
    std::vector<ScoreEntryData> const scores = {ScoreEntryData{7, 3, 1, 450, 120, 42000},
                                                ScoreEntryData{2, 0, 2, 10, 500, 8500}};
    std::vector<std::byte> const msg = encodeStats(scores);
    EXPECT_EQ(messageType(msg), MessageType::k_stats);
    std::vector<ScoreEntryData> const round = decodeStats(msg);
    ASSERT_EQ(round.size(), 2u);
    EXPECT_EQ(round[0].agent_id, 7u);
    EXPECT_EQ(round[0].kills, 3);
    EXPECT_EQ(round[0].damage_dealt, 450);
    EXPECT_EQ(round[0].top_speed_mm_s, 42000);
    EXPECT_EQ(round[1].agent_id, 2u);
    EXPECT_EQ(round[1].deaths, 2);
    EXPECT_EQ(round[1].damage_taken, 500);
    EXPECT_THROW(decodeStats(encodeServerInfoRequest()), std::runtime_error);
}

TEST(MessagesTest, ServerInfoRoundTrips) {
    ServerInfoData info;
    info.server_name = "fpsz test server";
    info.map_name = "maps/rolling_hills_1600x1600.fpsmap";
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

TEST(MessagesTest, SessionInfoCarriesTheSessionClamp) {
    std::vector<std::byte> const free_dg = encodeSessionInfo(freeHeading());
    EXPECT_EQ(messageType(free_dg), MessageType::k_session_info);
    EXPECT_FALSE(decodeSessionInfo(free_dg).clamped());

    std::vector<std::byte> const clamped_dg = encodeSessionInfo(clampedTo(Slice{}));
    EXPECT_EQ(messageType(clamped_dg), MessageType::k_session_info);
    EXPECT_TRUE(decodeSessionInfo(clamped_dg).clamped());

    EXPECT_THROW(decodeSessionInfo(encodeHello()), std::runtime_error);  // wrong type
}

TEST(MessagesTest, HitConfirmCarriesTheTargetAgent) {
    std::vector<std::byte> const dg = encodeHitConfirm(0x00FF00FF00FF00FFULL);
    EXPECT_EQ(messageType(dg), MessageType::k_hit_confirm);
    EXPECT_EQ(decodeHitConfirm(dg), 0x00FF00FF00FF00FFULL);

    EXPECT_THROW(decodeHitConfirm(encodeHello()), std::runtime_error);  // wrong type
}

TEST(MessagesTest, SpawnMarkerAndSpawnMarkersRoundTrip) {
    SpawnMarkerData const marker{-123'456, 789'012, -1000, 250, SuitType::k_heavy, true};
    std::vector<std::byte> const single = encodeSpawnMarker(marker);
    EXPECT_EQ(messageType(single), MessageType::k_spawn_marker);
    SpawnMarkerData const back = decodeSpawnMarker(single);
    EXPECT_EQ(back.x_mm, marker.x_mm);
    EXPECT_EQ(back.y_mm, marker.y_mm);
    EXPECT_EQ(back.dir_x_milli, marker.dir_x_milli);
    EXPECT_EQ(back.dir_y_milli, marker.dir_y_milli);
    EXPECT_EQ(back.suit, marker.suit);
    EXPECT_TRUE(back.spawning_now);

    std::vector<SpawnMarkerEntryData> const entries = {
        SpawnMarkerEntryData{0, marker},
        SpawnMarkerEntryData{42, SpawnMarkerData{10, -20, 0, -1000, SuitType::k_medium, false}}};
    std::vector<std::byte> const list = encodeSpawnMarkers(entries);
    EXPECT_EQ(messageType(list), MessageType::k_spawn_markers);
    std::vector<SpawnMarkerEntryData> const decoded = decodeSpawnMarkers(list);
    ASSERT_EQ(decoded.size(), entries.size());
    EXPECT_EQ(decoded[0].agent_id, 0u);
    EXPECT_EQ(decoded[0].marker.x_mm, marker.x_mm);
    EXPECT_EQ(decoded[1].agent_id, 42u);
    EXPECT_EQ(decoded[1].marker.dir_y_milli, -1000);
    EXPECT_EQ(decoded[1].marker.suit, SuitType::k_medium);
    EXPECT_TRUE(decoded[0].marker.spawning_now);
    EXPECT_FALSE(decoded[1].marker.spawning_now);

    // Cross-type decode is rejected, and a truncated body throws rather than
    // reading past the datagram.
    EXPECT_THROW(decodeSpawnMarker(encodeHello()), std::runtime_error);
    EXPECT_THROW(decodeSpawnMarkers(single), std::runtime_error);
    std::vector<std::byte> truncated(single.begin(), single.begin() + 5);
    EXPECT_THROW(decodeSpawnMarker(truncated), std::runtime_error);
}

}  // namespace
}  // namespace fpsz
