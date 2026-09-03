#include "src/unbound/net/messages.hpp"

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/world_state.hpp"

namespace unbound {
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
    in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    in.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};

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
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    std::vector<std::byte> const dg = encodeSpawnRequest(SpawnRequestData{loadout, 3000, -1500});
    EXPECT_EQ(messageType(dg), MessageType::k_spawn_request);
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(got.loadout.suit, SuitType::k_heavy);
    EXPECT_EQ(got.loadout.weapons, loadout.weapons);
    EXPECT_EQ(got.x_mm, 3000);
    EXPECT_EQ(got.y_mm, -1500);
}

// PLAN-weapons-balance: Loadout::grenade rides the same SpawnRequestData
// payload -- a non-default chassis/payload must survive the round trip too.
TEST(MessagesTest, SpawnRequestRoundTripsTheGrenadeChassisAndPayload) {
    Loadout loadout = defaultLoadout(SuitType::k_medium);
    loadout.grenade = GrenadeSpec{GrenadeChassis::k_sticky, GrenadePayload::k_kinetic};
    std::vector<std::byte> const dg = encodeSpawnRequest(SpawnRequestData{loadout, 0, 0});
    SpawnRequestData const got = decodeSpawnRequest(dg);
    EXPECT_EQ(got.loadout.grenade.chassis, GrenadeChassis::k_sticky);
    EXPECT_EQ(got.loadout.grenade.payload, GrenadePayload::k_kinetic);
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
    info.uid = 0xDEADBEEFCAFEF00DULL;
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
    EXPECT_EQ(round.uid, 0xDEADBEEFCAFEF00DULL);

    // Default-constructed uid (absent from config) round-trips as 0, not an
    // error -- a joiner with no stable identity must still join cleanly.
    EXPECT_EQ(decodePlayerInfo(encodePlayerInfo(PlayerInfoData{"anon", 1, 2, 3})).uid, 0u);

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
    EXPECT_EQ(roster[0].info.uid, 0xDEADBEEFCAFEF00DULL);
    EXPECT_EQ(roster[1].agent_id, 42u);
    EXPECT_EQ(roster[1].info.name, "joiner");
    EXPECT_EQ(roster[1].info.color_b, 3);
    EXPECT_EQ(roster[1].info.uid, 0u);

    EXPECT_THROW(decodeRoster(msg), std::runtime_error);  // player info is not a roster

    // Malformed: the trailing uid bytes are truncated off a well-typed
    // payload -- decode must reject it, not silently zero-fill.
    std::vector<std::byte> truncated = msg;
    truncated.resize(truncated.size() - 4);
    EXPECT_THROW(decodePlayerInfo(truncated), std::runtime_error);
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
    info.server_name = "unbound test server";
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

TEST(MessagesTest, SessionInfoCarriesTheSessionClampAndRespawnDelayAndMapName) {
    std::vector<std::byte> const free_dg =
        encodeSessionInfo(SessionInfoData{freeHeading(), 2.5, "maps/rolling_hills.fpsmap"});
    EXPECT_EQ(messageType(free_dg), MessageType::k_session_info);
    SessionInfoData const free_info = decodeSessionInfo(free_dg);
    EXPECT_FALSE(free_info.constraint.clamped());
    EXPECT_DOUBLE_EQ(free_info.respawn_delay_s, 2.5);
    EXPECT_EQ(free_info.map_name, "maps/rolling_hills.fpsmap");

    std::vector<std::byte> const clamped_dg =
        encodeSessionInfo(SessionInfoData{clampedTo(Slice{}), 0.0, ""});
    EXPECT_EQ(messageType(clamped_dg), MessageType::k_session_info);
    SessionInfoData const clamped_info = decodeSessionInfo(clamped_dg);
    EXPECT_TRUE(clamped_info.constraint.clamped());
    EXPECT_DOUBLE_EQ(clamped_info.respawn_delay_s, 0.0);
    EXPECT_TRUE(clamped_info.map_name.empty());

    EXPECT_THROW(decodeSessionInfo(encodeHello()), std::runtime_error);  // wrong type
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

TEST(MessagesTest, HitConfirmCarriesTheTargetAgent) {
    std::vector<std::byte> const dg = encodeHitConfirm(0x00FF00FF00FF00FFULL);
    EXPECT_EQ(messageType(dg), MessageType::k_hit_confirm);
    EXPECT_EQ(decodeHitConfirm(dg), 0x00FF00FF00FF00FFULL);

    EXPECT_THROW(decodeHitConfirm(encodeHello()), std::runtime_error);  // wrong type
}

TEST(MessagesTest, ReliableEnvelopeCarriesAnyInnerDatagramVerbatim) {
    std::vector<std::byte> const inner = encodeHitConfirm(4242);
    std::vector<std::byte> const dg = encodeReliable(0xDEADBEEFULL, inner);
    EXPECT_EQ(messageType(dg), MessageType::k_reliable);
    ReliableEnvelope const back = decodeReliable(dg);
    EXPECT_EQ(back.seq, 0xDEADBEEFULL);
    EXPECT_EQ(back.inner, inner);
    EXPECT_EQ(decodeHitConfirm(back.inner), 4242U);

    // An empty inner datagram is still a well-formed envelope.
    EXPECT_TRUE(decodeReliable(encodeReliable(1, {})).inner.empty());
    EXPECT_THROW(decodeReliable(encodeHello()), std::runtime_error);  // wrong type
}

TEST(MessagesTest, ReliableAckCarriesTheCumulativeSeq) {
    std::vector<std::byte> const dg = encodeReliableAck(0x0102030405060708ULL);
    EXPECT_EQ(messageType(dg), MessageType::k_reliable_ack);
    EXPECT_EQ(decodeReliableAck(dg), 0x0102030405060708ULL);

    EXPECT_THROW(decodeReliableAck(encodeHello()), std::runtime_error);  // wrong type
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

    // k_spectator_team is not a team a match event can name.
    std::vector<std::byte> bad_team = datagram;
    bad_team.back() = static_cast<std::byte>(k_spectator_team);
    EXPECT_THROW(decodeMatchEvent(bad_team), std::runtime_error);
}

// A join refusal names a reason the client can act on, and decode rejects a
// reason byte it cannot mean.
TEST(MessagesTest, JoinRefusalRoundTripsAndRejectsAnUnknownReason) {
    std::vector<std::byte> const datagram = encodeJoinRefused(JoinRefusalReason::k_server_full);
    ASSERT_EQ(messageType(datagram), MessageType::k_join_refused);
    EXPECT_EQ(decodeJoinRefused(datagram), JoinRefusalReason::k_server_full);

    EXPECT_THROW(decodeJoinRefused(encodeHello()), std::runtime_error);  // wrong type
    std::vector<std::byte> bad_reason = datagram;
    bad_reason[1] = static_cast<std::byte>(0);
    EXPECT_THROW(decodeJoinRefused(bad_reason), std::runtime_error);
    EXPECT_THROW(decodeJoinRefused({datagram[0]}), std::runtime_error);  // truncated
}

// The suicide request carries nothing but its type -- who is asking is the
// transport's PeerId.
TEST(MessagesTest, SuicideRequestIsATypeByteOnly) {
    std::vector<std::byte> const datagram = encodeSuicideRequest();
    ASSERT_EQ(messageType(datagram), MessageType::k_suicide_request);
    EXPECT_EQ(datagram.size(), 1u);
}

}  // namespace
}  // namespace unbound
