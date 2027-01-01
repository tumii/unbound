/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/client_session.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/beam_shots.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/input_timing.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

/// \brief The game events `stream` delivers from every datagram `channel` received (each
///   through the stream, which owes the acks), with the stream's outgoing datagrams sent back out
///   through `channel` at stream time `now_ticks` -- a joining client's k_game_events path.
std::vector<NetGameEvent> receiveGameEvents(Channel& channel, ReliableStream& stream,
                                            std::int64_t now_ticks) {
    std::vector<std::vector<std::byte>> inner;
    for (auto& [from, dg] : channel.receive()) {
        if (!dg.empty()) stream.unwrap(std::move(dg), &inner);
    }
    std::vector<NetGameEvent> delivered;
    for (std::vector<std::byte> const& dg : inner) {
        if (messageType(dg) != MessageType::k_game_events) continue;
        std::vector<NetGameEvent> const events = decodeGameEvents(dg);
        delivered.insert(delivered.end(), events.begin(), events.end());
    }
    for (std::vector<std::byte>& out : stream.drainOutgoing(now_ticks)) {
        channel.send(std::move(out));
    }
    return delivered;
}

/// \brief Predicts one tick of `client` from `input` and sends what a joining client sends for it
///   through `channel`: one k_inputs carrying the stamped controls and the tick's actions.
void sendPredicted(GameClient& client, PlayerInputState const& input, Channel& channel) {
    PredictedTick const predicted = client.predict(input);
    channel.send(encodeInputs({predicted.controls}, predicted.actions));
}

using namespace mp_units::si::unit_symbols;

/// \brief The GameHost history capacity every session test runs with.
constexpr std::size_t k_test_history_capacity = 256;
/// \brief The GameHost snapshot period, in ticks, every session test runs with.
constexpr int k_test_snapshot_period_ticks = 5;
/// \brief The wall-clock budget a session test waits for the session threads to reach a state.
constexpr std::chrono::seconds k_session_wait_deadline{2};

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// THE join-funnel-bypass regression net: drives the REAL session
// threads (not just the pure funnel logic) in DUEL mode -- round-based, the one life kind where a
// promotion can auto-spawn a client -- and asserts has_body stays false for a session
// that never sends a single TeamRequest/RespawnRequest. Any path that lets
// the ladder's own queue bookkeeping (or a stale placeholder spawn) hand the
// ego a body before the funnel confirms one fails this test.
constexpr int k_regression_net_wait_ms = 300;  // ~30 ticks at 100Hz: warmup never elapses (10s)

// Same scenario, on a REMOTE joiner's own predicted ego: a --connect client's very first stamped
// input after its spawning Welcome is input_buffer's untouched (never-published-to) default --
// its select_slot is empty, so it never re-equips melee, this time over a real
// UDP socket. Drives the REAL runClientThread against a REAL GameHost
// (over loopback UDP, like net/udp_session_test.cc), with input_buffer never touched.
TEST(JoinFunnelBypassRegressionTest, RemoteJoinerSpawnsOnTheLoadoutsDefaultSlotNotMelee) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;  // no host ego needed for this test
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    // Published before the client thread's own loop ever reads it (SnapshotBuffer is latest-wins,
    // not a queue) -- picked up as soon as the handshake's pre-loop Welcome hands it a body to
    // spawn into. input_buffer is never touched, matching the local/host regressions above.
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

        // Pumps the host (nothing else drives it) while the client thread handshakes and spawns.
        auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (session_view_buffer.read().local.has_body) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body) << "the joiner never spawned";
    EXPECT_EQ(view.state.live.slots.current, defaultSpawnSlot(loadout.weapons))
        << "a stale bodiless-ego input mirror must not re-equip melee on a remote joiner's spawn";
}

// A listen host's ego looks a quarter turn round with a raised pitch; a REAL runClientThread
// joiner over loopback UDP publishes that ego among its `others` with the host's view yaw and
// pitch (carried from the newest snapshot, not reset by the joiner's default-control prediction).
TEST(JoinFunnelBypassRegressionTest, RemoteJoinerSeesTheListenHostsLook) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState initial_world;
    PlayerState host_ego = makeSpawnState(map, 500.0, 0.0, loadout, 0 * ns);
    host_ego.spawn.agent_id = k_ego_agent_id;
    initial_world.agents.push_back(host_ego);
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    std::uint16_t const host_yaw = yawToQuantum(std::numbers::pi / 2.0);
    std::int16_t const host_pitch = 3000;
    PlayerInputState host_input;
    host_input.controls.view_yaw = host_yaw;
    host_input.controls.view_pitch = host_pitch;

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

        auto pump = [&] {
            host.setLocalInput(host_input);
            host.poll();
            host.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < deadline) {
            pump();
            if (session_view_buffer.read().local.has_body) break;
        }
        auto const settle =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(k_regression_net_wait_ms);
        while (std::chrono::steady_clock::now() < settle) pump();
    }  // jthread's destructor requests stop and joins

    SessionView const view = session_view_buffer.read();
    ASSERT_TRUE(view.local.has_body) << "the joiner never spawned";
    ASSERT_NE(view.others, nullptr);
    PlayerState const* seen = nullptr;
    for (PlayerState const& other : *view.others) {
        if (other.spawn.agent_id == k_ego_agent_id) seen = &other;
    }
    ASSERT_NE(seen, nullptr) << "the joiner never saw the host's ego";
    EXPECT_EQ(seen->live.look.view_yaw, host_yaw);
    EXPECT_EQ(seen->live.look.view_pitch, host_pitch);
}

// The listen host's ego turns once by a quarter turn after the joiner has seen it: the joiner
// smooths the remote look between snapshots, and its last published look for the host then equals
// the new yaw and pitch exactly.
TEST(JoinFunnelBypassRegressionTest, RemoteJoinerSettlesOnTheListenHostsTurnedLookExactly) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState initial_world;
    PlayerState host_ego = makeSpawnState(map, 500.0, 0.0, loadout, 0 * ns);
    host_ego.spawn.agent_id = k_ego_agent_id;
    initial_world.agents.push_back(host_ego);
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    std::uint16_t const first_yaw = yawToQuantum(std::numbers::pi / 4.0);
    std::uint16_t const turned_yaw = yawToQuantum(3.0 * std::numbers::pi / 4.0);  // +90 deg
    std::int16_t const host_pitch = 3000;
    PlayerInputState host_input;
    host_input.controls.view_yaw = first_yaw;
    host_input.controls.view_pitch = host_pitch;

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    auto host_look = [&]() -> std::optional<AgentLook> {
        SessionView const view = session_view_buffer.read();
        if (view.others == nullptr) return std::nullopt;
        for (PlayerState const& other : *view.others) {
            if (other.spawn.agent_id == k_ego_agent_id) return other.live.look;
        }
        return std::nullopt;
    };
    bool saw_first_look = false;
    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

        auto pump = [&] {
            host.setLocalInput(host_input);
            host.poll();
            host.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < deadline) {
            pump();
            std::optional<AgentLook> const look = host_look();
            if (session_view_buffer.read().local.has_body && look && look->view_yaw == first_yaw &&
                look->view_pitch == host_pitch) {
                saw_first_look = true;
                break;
            }
        }
        if (saw_first_look) {
            host_input.controls.view_yaw = turned_yaw;
            // 22 publishes plus a snapshot period plus scheduling slack.
            auto const settle = std::chrono::steady_clock::now() + std::chrono::milliseconds(800);
            while (std::chrono::steady_clock::now() < settle) pump();
        }
    }  // jthread's destructor requests stop and joins

    ASSERT_TRUE(saw_first_look) << "the joiner never spawned and saw the host's first look";
    std::optional<AgentLook> const look = host_look();
    ASSERT_TRUE(look.has_value()) << "the joiner lost the host's ego";
    EXPECT_EQ(look->view_yaw, turned_yaw);
    EXPECT_EQ(look->view_pitch, host_pitch);
}

// A server-administered map change (GameHost::changeMap) re-Welcomes a
// connected joiner over its KEPT id but with no body. The client thread must notice the announced
// SessionInfo::map_name change, drop its predicting GameClient (publishing a bodiless
// LocalPlayerView immediately), and rebuild it from the fresh k_welcome on the newly reloaded
// map -- after which a fresh spawn request must still work. Drives a REAL runClientThread against
// a REAL GameHost over loopback UDP, like the test above.
TEST(JoinFunnelBypassRegressionTest, AServerMapChangeDropsThenRebuildsThePredictingClientBodiless) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    // Matches the client's own initial_map_name below, so the very first announcement is not
    // itself a "map changed" edge -- only the changeMap call further down is.
    host.configureServerInfo("test", "maps/ubdev_testbed.map.ubd", 8, false);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                        &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
                        &scene_queue, &map, std::string("maps/ubdev_testbed.map.ubd"),
                        std::string("127.0.0.1"), host_link->localPort(), identity,
                        /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                        nullptr);

    // Pump the host until the joiner has spawned once on the original map.
    auto const pump_until = [&](auto&& done, std::chrono::seconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until([&] { return session_view_buffer.read().local.has_body; },
                           k_session_wait_deadline))
        << "the joiner never spawned on the original map";

    // A server-administered map change: every joiner (this one included) goes bodiless, keeping
    // its own id, and is re-Welcomed on the freshly loaded map.
    GameMap const cave = loadMap("maps/ubd_cave.map.ubd");
    host.changeMap("ubd_cave", cave, WorldState{});

    EXPECT_TRUE(pump_until([&] { return !session_view_buffer.read().local.has_body; },
                           k_session_wait_deadline))
        << "the client never dropped its old body after the announced map change";

    // Back at the picker on the new map: a fresh spawn request must still work.
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/2, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    EXPECT_TRUE(pump_until([&] { return session_view_buffer.read().local.has_body; },
                           k_session_wait_deadline))
        << "the rebuilt client never spawned again on the new map";

    std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
}

// Smoke: a host's /force map is held; the joined client's published poll carries the pending
// switch during the hold and none after the map-change Welcome. Drives a REAL runClientThread
// against a REAL GameHost over loopback UDP; the test plays the app's part of releasing the held
// ChangeMapCommand into changeMap.
TEST(PollMapSwitchSmokeTest, AJoinersPollShowsTheHeldSwitchAndClearsAfterTheMapChange) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    GameHost host(
        map, WorldState{}, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    host.configureServerInfo("test", "flat", 8, false);
    host.setMapCatalog(MapCatalog{.listed = {"ubd_drop", "flat"}, .all = {"ubd_drop", "flat"}});

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SnapshotBuffer<PollActionRequest> poll_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(RespawnRequest{/*request_id=*/1, initial_state, loadout, Slice{},
                                          Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    std::jthread client(runClientThread, &input_buffer, &view, &respawn_buffer, &identity_buffer,
                        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue,
                        &map, std::string("flat"), std::string("127.0.0.1"), host_link->localPort(),
                        identity, /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr,
                        /*spawn_release_buffer=*/nullptr, /*killcam_requests=*/nullptr,
                        /*kill_cam=*/false, nullptr, nullptr, &poll_buffer);

    auto const pump_until = [&](auto&& done, std::chrono::seconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until([&] { return view.read().local.has_body; }, std::chrono::seconds(3)))
        << "the joiner never spawned";
    ASSERT_FALSE(view.read().poll.state.map_switch.has_value());

    host.postLocalChat(ChatScope::k_all, "/force map drop");
    ASSERT_TRUE(host.pendingMapSwitch().has_value()) << "/force map was not held";
    ASSERT_TRUE(pump_until([&] { return view.read().poll.state.map_switch.has_value(); },
                           k_session_wait_deadline))
        << "the held switch never reached the joiner's view";
    ASSERT_TRUE(host.pendingMapSwitch().has_value()) << "the hold ended before the view saw it";
    std::optional<MapSwitchPoll> const seen = view.read().poll.state.map_switch;
    ASSERT_TRUE(seen.has_value());
    EXPECT_EQ(seen->map, "ubd_drop");
    EXPECT_EQ(seen->map, host.pendingMapSwitch()->map_stem);
    EXPECT_EQ(seen->mode, std::string(modeName(host.pendingMapSwitch()->mode)));

    // The hold runs out (driven tick by tick, without wall-clock pacing), then the app's part.
    for (int t = 0; t < 100'000 && host.pendingMapSwitch().has_value(); ++t) host.tick();
    ASSERT_FALSE(host.pendingMapSwitch().has_value());
    std::vector<PendingCommand> const released = host.takePendingCommands();
    ASSERT_EQ(released.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(released[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(released[0].command).stem, "ubd_drop");
    host.changeMap("ubd_drop", makeFlatMap(), WorldState{});

    EXPECT_TRUE(pump_until([&] { return !view.read().local.has_body; }, std::chrono::seconds(3)))
        << "the client never took the map-change Welcome";
    EXPECT_TRUE(pump_until([&] { return !view.read().poll.state.map_switch.has_value(); },
                           k_session_wait_deadline))
        << "the joiner's view still shows the switch after the map change";
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (int i = 0; i < 20; ++i) {
        host.poll();
        host.tick();
    }
    EXPECT_FALSE(view.read().poll.state.map_switch.has_value()) << "a switch came back";
    EXPECT_TRUE(pump_until([&] { return view.read().session.map_name == "maps/ubd_drop.map.ubd"; },
                           k_session_wait_deadline))
        << "the client never got onto the new map";
    EXPECT_EQ(view.read().connect.refusal, ConnectRefusal::k_none) << "the client left";
    EXPECT_EQ(host.joinerCount(), 1u);
}

// A joined client's MatchViewState::mode_announced: true once a k_match_state arrived, false from
// a SessionInfo with a new map name until the next k_match_state, then true again. Drives a REAL
// runClientThread against a REAL GameHost over loopback UDP.
TEST(ModeAnnouncedTest, AJoinersModeIsAnnouncedAgainAfterAMapChange) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    GameHost host(
        map, WorldState{}, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    host.configureServerInfo("test", "flat", 8, false);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    std::jthread client(runClientThread, &input_buffer, &view, &respawn_buffer, &identity_buffer,
                        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue,
                        &map, std::string("flat"), std::string("127.0.0.1"), host_link->localPort(),
                        identity, /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                        nullptr);

    auto const pump_until = [&](auto&& done, std::chrono::seconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(
        pump_until([&] { return view.read().match.mode_announced; }, std::chrono::seconds(3)))
        << "the joiner's mode was never announced";

    host.changeMap("ubd_cave", loadMap("maps/ubd_cave.map.ubd"), WorldState{});
    EXPECT_TRUE(
        pump_until([&] { return view.read().session.map_name != "flat"; }, std::chrono::seconds(3)))
        << "the joiner never saw the new map name";
    EXPECT_TRUE(pump_until(
        [&] {
            SessionView const v = view.read();
            return v.session.map_name != "flat" && v.match.mode_announced;
        },
        std::chrono::seconds(3)))
        << "the mode was never announced again for the new map";
}

// The stems of every replay file in `dir`, as their headers name them.
std::vector<std::string> recordedStems(std::filesystem::path const& dir) {
    std::vector<std::string> stems;
    if (!std::filesystem::exists(dir)) return stems;
    for (std::filesystem::directory_entry const& e : std::filesystem::directory_iterator(dir)) {
        std::ifstream in(e.path(), std::ios::binary);
        std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                      std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(chars.size());
        for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
        stems.push_back(replay::decodeReplay(bytes).header.map_stem);
    }
    return stems;
}

// A recording joiner (record_on_start) spawns on "ubdev_testbed"; the host then changes its map to
// `next_stem` with GameHost::changeMap. Returns the stems of the files the joiner recorded, read
// after the client thread has stopped.
std::vector<std::string> joinerRecordingsAcrossAMapChange(std::string const& next_stem) {
    std::optional<UdpChannel> host_link;
    host_link.emplace(0);
    ::testing::TestInfo const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "client_session_replays" / info->name();
    std::filesystem::remove_all(dir);

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    GameHost host(
        map, WorldState{}, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    host.configureServerInfo("test", "maps/ubdev_testbed.map.ubd", 8, false);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    auto const pump_until = [&](auto&& done, std::chrono::milliseconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("maps/ubdev_testbed.map.ubd"), std::string("127.0.0.1"),
            host_link->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{.record_on_start = true, .directory = dir},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        EXPECT_TRUE(pump_until([&] { return session_view_buffer.read().local.has_body; },
                               std::chrono::milliseconds(2000)))
            << "the joiner never spawned on the original map";
        pump_until([] { return false; }, std::chrono::milliseconds(k_regression_net_wait_ms));

        GameMap const next =
            next_stem == "ubdev_testbed" ? map : loadMap("maps/" + next_stem + ".map.ubd");
        host.changeMap(next_stem, next, WorldState{});
        EXPECT_TRUE(pump_until([&] { return !session_view_buffer.read().local.has_body; },
                               std::chrono::milliseconds(2000)))
            << "the joiner never adopted the map change";
        pump_until([] { return false; }, std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins
    return recordedStems(dir);
}

TEST(ClientReplayRecordingTest, ARebuildUnderTheSameMapNameRestartsTheRecordingOnce) {
    std::vector<std::string> const stems = joinerRecordingsAcrossAMapChange("ubdev_testbed");
    ASSERT_EQ(stems.size(), 2U) << "one file before the rebuild, exactly one after";
    for (std::string const& s : stems) EXPECT_EQ(s, "ubdev_testbed");
}

TEST(ClientReplayRecordingTest, AMapChangeToANewNameBeginsExactlyOneRecordingOfIt) {
    std::vector<std::string> const stems = joinerRecordingsAcrossAMapChange("ubd_cave");
    EXPECT_EQ(std::count(stems.begin(), stems.end(), std::string("ubd_cave")), 1)
        << "the new map is recorded once";
    EXPECT_GE(std::count(stems.begin(), stems.end(), std::string("ubdev_testbed")), 1);
    // At most one extra old-stem file: a Welcome adopted before its SessionInfo restarts once.
    EXPECT_LE(stems.size(), 3U);
}

// Drives one client's Hello -> Welcome -> SpawnRequest -> spawned Welcome and
// returns the agent id it was given (k_unspawned_agent_id on timeout).
// Mirrors server/game_host_test.cc's handshakeOn -- duplicated here (not
// shared) since this is the one wire-protocol test in an otherwise pure-logic
// file.
std::uint64_t handshakeOn(GameHost& host, LoopbackLink& link, Channel& client) {
    client.send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                // Medium's small slot holds a chaingun (automatic, ~67ms cooldown) -- these
                // tests need the same fast, held-fire pacing a single chaingun
                // weapon::WeaponType gave every suit.
                client.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

// Projectiles must be rendered on a CLIENT:
// a real GameHost serving two real joiners over a LoopbackLink. Joiner A
// fires; joiner B -- who never fires -- must reconstruct A's shot as a remote
// projectile through its reliable stream and decodeGameEvents, the EXACT path
// runClientThread takes for a k_game_events datagram. The datagram is decoded
// with its leading MessageType byte stripped; keeping it would desync the wire-format parse and
// every batch would silently decode to nothing, so b_reconstructor would stay empty for the whole
// run.
TEST(SessionNetTest, AJoinersFireReachesAnotherJoinersRemoteReconstructor) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // no host ego: two pure joiners is the whole scenario
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = freshAgent();
            p.spawn.agent_id = 0;
            p.live.body.position = Vec3Point<ExactLength>{
                exactLengthFromMm(std::llround(x)), 0 * mm, exactLengthFromMm(std::llround(y))};
            p.live.body.prev_position = p.live.body.position;
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    std::uint64_t const a_id = handshakeOn(host, link, link.client());
    std::uint64_t const b_id = handshakeOn(host, link, second_link);
    ASSERT_NE(a_id, k_unspawned_agent_id);
    ASSERT_NE(b_id, k_unspawned_agent_id);
    ASSERT_NE(a_id, b_id);

    ReliableStream b_stream;
    RemoteProjectileReconstructor b_reconstructor(b_id);
    bool b_ever_saw_a_remote_projectile = false;

    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, a_id, host.state(), 256);
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim
    for (int t = 1; t <= 150; ++t) {
        link.advance();

        // A fires continuously (a chaingun held down); B sends nothing -- it
        // only ever watches.
        PlayerInputState a_in;
        a_in.controls.tick = tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_tick_ns);
        a_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        a_in.controls.fire_held = true;
        a_in.intents.fire_pressed = true;  // medium's small-slot weapon (a chaingun) is automatic
                                           // and only reads fire_held, but setting the edge too is
                                           // harmless and keeps this input shape uniform with the
                                           // semi-auto fixtures below.
        a_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, a_in, link.client());

        host.poll();
        host.tick();

        // B's own view of the wire -- exactly what runClientThread does for
        // every arriving datagram: unwrap it through its reliable stream, and
        // for k_game_events, hand the decoded events to the reconstructor.
        b_reconstructor.ingest(receiveGameEvents(second_link, b_stream, t), MovementConstraint{});
        b_reconstructor.step(host.state().tick, map, MovementConstraint{}, {}, {});
        if (!b_reconstructor.projectiles().empty()) b_ever_saw_a_remote_projectile = true;
    }

    EXPECT_TRUE(b_ever_saw_a_remote_projectile)
        << "B never reconstructed A's shot -- the k_game_events wire path is broken again";
}

// A joiner that spawns a body and gives GameHost's spawn factory below.
PlayerState makeSessionTestAgent(Loadout const& loadout, double x_mm, double y_mm) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = 0;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                                  exactLengthFromMm(std::llround(y_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.spawn.suit_type = loadout.suit;
    p.spawn.loadout.weapons = loadout.weapons;
    return p;
}

// A SPECTATING joiner sees projectiles and explosions: GameHost::tick() feeds every joiner's
// reliable event backlog (sent as k_game_events) regardless of body. A joiner
// that picks "spectate" before ever spawning (server/game_host.cpp's
// k_team_request case holds the pick in `pending_team` and returns before
// ever calling addAgent) keeps agent_id == nullopt for the rest of the
// session, so the feed must not be gated on `joiner.agent_id`; the client's
// RemoteProjectileReconstructor is fed by the event stream, while the ordinary snapshot loop
// (agent positions) isn't agent_id-gated.
TEST(SessionNetTest, ABodilessSpectatorStillReceivesReliableGameEvents) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // two pure joiners: a shooter and a spectator
    LoopbackLink link;
    Channel& spectator_link = link.addClient();
    GameHost host(map, initial, &link.server(), &makeSessionTestAgent, k_test_history_capacity,
                  k_test_snapshot_period_ticks);

    std::uint64_t const shooter_id = handshakeOn(host, link, link.client());
    ASSERT_NE(shooter_id, k_unspawned_agent_id);

    // The spectator connects and picks "watch" -- never a SpawnRequest, so it
    // never gets an agent_id.
    spectator_link.send(encodeHello());
    bool spectate_sent = false;
    for (int t = 0; t < 50 && !spectate_sent; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : spectator_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            spectator_link.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
            spectate_sent = true;
        }
    }
    ASSERT_TRUE(spectate_sent);

    ReliableStream spectator_stream;
    bool spectator_saw_a_fire_event = false;
    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, shooter_id, host.state(), 256);
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim
    for (int t = 1; t <= 100 && !spectator_saw_a_fire_event; ++t) {
        link.advance();
        PlayerInputState shooter_in;
        shooter_in.controls.tick =
            tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_tick_ns);
        shooter_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shooter_in.controls.fire_held = true;
        shooter_in.intents.fire_pressed = true;  // medium's small-slot weapon (a chaingun) is
                                                 // automatic and only reads fire_held, but setting
                                                 // the edge too is harmless here.
        shooter_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, shooter_in, link.client());

        host.poll();
        host.tick();

        for (NetGameEvent const& e : receiveGameEvents(spectator_link, spectator_stream, t)) {
            if (e.kind == NetEventKind::k_fire) spectator_saw_a_fire_event = true;
        }
    }

    EXPECT_TRUE(spectator_saw_a_fire_event)
        << "a bodiless spectator never received a single reliable game event";
}

// Explosions do not blink: a joined client's snapshots carry none, so remote
// explosions ride the reliable k_explosion event stream into the client's
// RemoteExplosionFeed. This proves the explosion stays renderable across a
// long stretch where no snapshot ever arrives.
TEST(SessionNetTest, EventDeliveredExplosionStaysRenderableWithNoSnapshots) {
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim

    NetGameEvent boom;
    boom.kind = NetEventKind::k_explosion;
    boom.tick = tickFromNanos(0);
    boom.owner = 1;
    boom.projectile_id = 1;
    boom.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    boom.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    RemoteExplosionFeed feed;
    feed.ingest({boom});
    ASSERT_EQ(feed.explosions().size(), 1u)
        << "test setup: the explosion event never reached the feed";

    // Many ticks pass -- no snapshot of any kind is ever applied here --
    // and the explosion stays renderable the whole way.
    for (int t = 1; t <= 20; ++t) {
        feed.prune(tickFromNanos(t * k_tick_ns));
        EXPECT_EQ(feed.explosions().size(), 1u)
            << "explosion vanished with no snapshot ever touching the feed";
    }
}

// Remote shots are not re-inserted over and over: session/client_session.cpp does not rebuild the
// event receiver (and RemoteProjectileReconstructor) on an ordinary respawn's Welcome, only on a
// reconnect. An ordinary respawn also sends a fresh Welcome (same agent
// id, server/game_host.cpp's k_spawn_request case), and the host's reliable
// stream for that joiner is keyed by a seq counter that only resets on Hello
// (GameHost::onHello), never on respawn. Resetting the client's delivered seq
// on every such Welcome would desync it from the host's still-advancing (and
// ack-retired) counter and permanently stall the stream for the rest of the
// session. Demonstrated here against a REAL GameHost: a
// stream reset at the moment of an ordinary respawn
// never delivers another game event again, even though the host keeps sending;
// a stream kept across the respawn keeps receiving normally.
TEST(SessionNetTest, RespawnMustNotResetTheReliableStream) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // two pure joiners: a shooter and a watcher
    LoopbackLink link;
    Channel& watcher_link = link.addClient();
    GameHost host(map, initial, &link.server(), &makeSessionTestAgent, k_test_history_capacity,
                  k_test_snapshot_period_ticks);

    std::uint64_t const shooter_id = handshakeOn(host, link, link.client());
    std::uint64_t const watcher_id = handshakeOn(host, link, watcher_link);
    ASSERT_NE(shooter_id, k_unspawned_agent_id);
    ASSERT_NE(watcher_id, k_unspawned_agent_id);

    ReliableStream kept_stream;  // never reset
    std::int64_t stream_ticks = 0;
    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, shooter_id, host.state(), 256);
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim
    int t = 1;  // matches AJoinersFireReachesAnotherJoinersRemoteReconstructor's convention:
                // base_ns is the tick BEFORE this loop starts, so the first tagged input must
                // be base_ns + 1 tick (the next tick about to be produced), not base_ns itself
                // (already past by the time host.tick() below runs).
    auto const fire_one_tick = [&] {
        link.advance();
        PlayerInputState shooter_in;
        shooter_in.controls.tick =
            tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_tick_ns);
        shooter_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shooter_in.controls.fire_held = true;
        shooter_in.intents.fire_pressed = true;  // medium's small-slot weapon (a chaingun) is
                                                 // automatic and only reads fire_held, but setting
                                                 // the edge too is harmless here.
        shooter_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, shooter_in, link.client());
        host.poll();
        host.tick();
        ++t;
    };

    // Phase 1: the shooter fires; the watcher ingests and ACKs every message --
    // acking is what lets the host retire its stream's outbox, which is what
    // makes a delivered-seq reset actually fatal below (an un-acked outbox
    // would still resend seq 1 for a reset stream to re-find).
    // The chaingun spins up (its fire rate ramps rather than firing at full
    // rate immediately), so this needs real time to accumulate a healthy
    // seq count -- otherwise the respawn below lands too early for the ring
    // to have actually pruned anything, and the differential check at the
    // bottom would pass FOR THE WRONG REASON.
    for (int i = 0; i < 400; ++i) {
        fire_one_tick();
        (void)receiveGameEvents(watcher_link, kept_stream, ++stream_ticks);
    }
    ASSERT_GT(kept_stream.deliveredSeq(), 20u)
        << "test setup: too few game-event messages delivered before the respawn to stress the "
           "stream";

    // Phase 2: the watcher suicides and respawns -- a SECOND Welcome, same
    // agent id, an ordinary in-session respawn (not a reconnect).
    watcher_link.send(encodeSuicideRequest());
    bool respawned = false;
    for (int i = 0; i < 50 && !respawned; ++i) {
        fire_one_tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : watcher_link.receive()) {
            if (!dg.empty()) kept_stream.unwrap(std::move(dg), &inner);
        }
        for (std::vector<std::byte>& out : kept_stream.drainOutgoing(++stream_ticks)) {
            watcher_link.send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_welcome &&
                decodeWelcomeAgentId(dg) == watcher_id) {
                respawned = true;
            }
        }
        if (!respawned) {
            watcher_link.send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 500, 0}));
        }
    }
    ASSERT_TRUE(respawned) << "test setup: the watcher never got a second (respawn) Welcome";

    // A stream freshly reset at the exact
    // moment of that second Welcome.
    ReliableStream reset_at_respawn_stream;

    // Phase 3: the shooter keeps firing; feed BOTH receivers the same
    // subsequent datagrams.
    std::uint64_t const kept_seq_before = kept_stream.deliveredSeq();
    bool reset_stream_ever_delivered_again = false;
    for (int i = 0; i < 150; ++i) {
        fire_one_tick();
        std::vector<std::vector<std::byte>> kept_inner;
        std::vector<std::vector<std::byte>> reset_inner;
        for (auto& [from, dg] : watcher_link.receive()) {
            if (dg.empty()) continue;
            reset_at_respawn_stream.unwrap(dg, &reset_inner);
            kept_stream.unwrap(std::move(dg), &kept_inner);
        }
        for (std::vector<std::byte>& out : kept_stream.drainOutgoing(++stream_ticks)) {
            watcher_link.send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : reset_inner) {
            if (messageType(dg) == MessageType::k_game_events) {
                reset_stream_ever_delivered_again = true;
            }
        }
    }

    EXPECT_GT(kept_stream.deliveredSeq(), kept_seq_before)
        << "a stream kept across an ordinary respawn must keep receiving events";
    EXPECT_FALSE(reset_stream_ever_delivered_again)
        << "a stream reset at respawn should stay stuck (proves the desync is real) -- if this "
           "fails, the acked-outbox setup above no longer reproduces it "
           "and this differential check should be revisited";
}

// Smoke test: a real runClientThread against a real GameHost over loopback
// UDP -- the same entry points main.cpp uses -- ends up publishing a SessionView that carries the
// roster, the scoreboard stats and a chat line the host posted, exactly what the render thread
// reads every frame.
TEST(SessionViewSmokeTest, AJoinedClientsViewCarriesRosterStatsAndAHostPostedChatLine) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity identity;
    identity.name = "tester";

    // Published before the client thread's own loop ever reads it (SnapshotBuffer is
    // latest-wins), picked up as soon as the handshake's pre-loop Welcome hands it a body.
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

        // Pumps the host while the client thread handshakes, announces its identity and spawns.
        auto const spawn_deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < spawn_deadline) {
            host.poll();
            host.tick();
            if (session_view_buffer.read().local.has_body) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(session_view_buffer.read().local.has_body) << "the joiner never spawned";

        // The host's own roster/stats bookkeeping needs a few more ticks (set the tick the
        // joiner's id and identity are BOTH known) before either broadcasts -- pump until this
        // client's published view actually carries both, rather than a fixed tick count.
        auto const roster_deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < roster_deadline) {
            host.poll();
            host.tick();
            std::shared_ptr<SessionView const> const view = session_view_buffer.readShared();
            if (!view->roster->empty() && !view->stats->empty()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        host.postLocalChat(ChatScope::k_all, "hello from host");

        auto const chat_deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < chat_deadline) {
            host.poll();
            host.tick();
            if (!session_view_buffer.readShared()->chat->empty()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }  // jthread's destructor requests stop and joins

    std::shared_ptr<SessionView const> const view = session_view_buffer.readShared();
    EXPECT_FALSE(view->roster->empty()) << "the joiner's own roster entry never arrived";
    EXPECT_FALSE(view->stats->empty()) << "the joiner's own scoreboard row never arrived";
    ASSERT_FALSE(view->chat->empty()) << "the host's chat line never reached the joiner";
    EXPECT_EQ(view->chat->back().text, "hello from host");
}

/// \brief The match counts per agent id of `rows` (ScoreEntryData or PlayerScore).
template <class Rows>
std::map<std::uint64_t, MatchCounts> countsById(Rows const& rows) {
    std::map<std::uint64_t, MatchCounts> out;
    for (auto const& row : rows) out[row.agent_id] = row.counts;
    return out;
}

// Smoke: in a live CTF match the host's ego grabs the enemy flag, and a real runClientThread
// joiner's SessionView::stats rows then carry the match counts of GameHost::scores().
TEST(SessionViewSmokeTest, AJoinedClientsStatsRowsCarryTheHostsMatchCounts) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    constexpr double k_enemy_stand_mm = 20'000.0;
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_enemy_stand_mm, 0.0, 0.0});
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    GameHost host(
        map, WorldState{}, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.score_limit = 0;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    auto const spawn_ego = [&](double x_mm) {
        host.respawnLocal(makeSpawnState(map, x_mm, 0.0, loadout, 0 * ns), Vec3d{1.0, 0.0, 0.0},
                          /*reserve_only=*/false);
    };
    spawn_ego(-k_enemy_stand_mm);  // away from both stands

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity identity;
    identity.name = "tester";
    team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/2});
    std::jthread client(
        runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
        std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
        /*replay_buffer=*/nullptr, replay::Settings{},
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

    auto const pump_until = [&](auto&& done) {
        auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until([&] {
        return host.match().phase == MatchPhase::k_live &&
               !session_view_buffer.readShared()->stats->empty();
    })) << "test setup: a live match and a joiner that shows its stats";
    respawn_buffer.publish(RespawnRequest{
        /*request_id=*/1, makeSpawnState(map, 2.0 * k_enemy_stand_mm, 0.0, loadout, 0 * ns),
        loadout, Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    ASSERT_TRUE(pump_until([&] {
        return session_view_buffer.read().local.has_body && host.scores().size() == 2;
    })) << "test setup: the joiner spawns and has a row";

    spawn_ego(k_enemy_stand_mm);
    ASSERT_TRUE(pump_until([&] { return countsById(host.scores())[k_ego_agent_id].grabs > 0; }))
        << "test setup: the ego grabs the flag it stands on";
    PlayerStats staged;
    staged.midairs = 5;
    ASSERT_TRUE(host.stageAgentStats(k_ego_agent_id, staged, std::nullopt));

    std::map<std::uint64_t, MatchCounts> const want = countsById(host.scores());
    ASSERT_GT(want.at(k_ego_agent_id).grabs, 0);
    ASSERT_EQ(want.at(k_ego_agent_id).midairs, 5);
    EXPECT_TRUE(pump_until([&] {
        return countsById(*session_view_buffer.readShared()->stats) == want;
    })) << "the joiner's rows never carried the host's counts";
    EXPECT_TRUE(countsById(host.scores()) == want) << "test setup: the counts stood still";
}

// Test contract: the joining client's own ConnectProgress,
// published on SessionView::connect, must say "not yet" while its retry-Hello loop
// (session/client_session.hpp's runClientThread, 500ms cadence) is answered by nobody, and "yes"
// once a real host appears on the very same port -- the data the connecting box's checklist keys
// off. Drives a REAL runClientThread against a bound-but-unpolled UdpChannel first (no GameHost
// ever reads it, so no Welcome can arrive), then a real GameHost on that same socket.
TEST(ConnectProgressSmokeTest, ReportsNotConnectedThenConnectedAsAHostAppears) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    std::uint16_t const port = host_link->localPort();
    GameMap const map = makeFlatMap();

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    std::jthread client(
        runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
        std::string("test"), std::string("127.0.0.1"), port, identity,
        /*replay_buffer=*/nullptr, replay::Settings{},
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

    // host_link is bound but nothing polls it: every Hello the client sends goes unanswered --
    // exactly "no host exists" from the joiner's own point of view.
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    ConnectProgress const before = session_view_buffer.read().connect;
    EXPECT_FALSE(before.connected) << "connected before any host ever answered";
    EXPECT_GE(before.hellos_sent, 2U) << "fewer than the ~2.4 Hellos a 500ms cadence sends by 1.2s";

    // A real host now answers on the exact same socket.
    WorldState const initial_world;  // no host ego needed for this test
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    bool connected = false;
    auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
    while (std::chrono::steady_clock::now() < deadline) {
        host.poll();
        host.tick();
        if (session_view_buffer.read().connect.connected) {
            connected = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(connected) << "ConnectProgress never reported connected after a host appeared";
}  // jthread's destructor requests stop and joins

// Test contract: a host of another version answers every Hello with a k_version_mismatch join
// refusal carrying its version. The joiner's published ConnectProgress must name that refusal and
// that version and stay not connected, and its client thread must stop on its own (a refusal is
// final). Drives a REAL runClientThread against a bound UdpChannel this test polls by hand.
TEST(ConnectProgressSmokeTest, AnotherVersionsRefusalReachesTheViewAndEndsTheClient) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
    std::uint16_t const port = host_link->localPort();
    GameVersion const another_version = k_game_versions.end()[-2].version;
    GameMap const map = makeFlatMap();

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    std::jthread client(
        runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
        std::string("test"), std::string("127.0.0.1"), port, identity,
        /*replay_buffer=*/nullptr, replay::Settings{},
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

    bool refused = false;
    auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
    while (std::chrono::steady_clock::now() < deadline) {
        for (Datagram const& d : host_link->receive()) {
            if (messageType(d.bytes) == MessageType::k_hello) {
                host_link->sendTo(d.from, encodeJoinRefused(JoinRefusalReason::k_version_mismatch,
                                                            another_version));
            }
        }
        if (session_view_buffer.read().connect.refusal != ConnectRefusal::k_none) {
            refused = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(refused) << "the version refusal never reached the published view";
    ConnectProgress const progress = session_view_buffer.read().connect;
    EXPECT_EQ(progress.refusal, ConnectRefusal::k_version_mismatch);
    EXPECT_EQ(progress.server_version, another_version);
    EXPECT_FALSE(progress.connected);

    // A refusal stops the client thread by itself: join without requesting a stop. A thread that
    // kept running would hang here until the test's timeout.
    client.join();
}

// The joiner's poll through runClientThread against a playing GameHost: a vote the host calls
// shows in the joiner's view with no ballot of its own, the joiner's k_vote_yes request counts on
// the host, and a map change leaves the view with no vote and no map switch.
TEST(RunClientThreadPollTest, AHostVoteShowsTheJoinersBallotCountsAndAMapChangeEndsIt) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState host_world;
    PlayerState host_ego = makeSpawnState(map, 10.0, 0.0, loadout, 0 * ns);
    host_ego.spawn.agent_id = k_ego_agent_id;
    host_world.agents = {host_ego};
    GameHost host(
        map, host_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    host.configureServerInfo("test", "test", 8, /*local_player_is_playing=*/true);
    host.setLocalIdentity(AgentIdentity{.name = "hosty"});

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SnapshotBuffer<PollActionRequest> poll_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity identity;
    identity.name = "tester";

    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    std::jthread client(
        runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
        std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
        /*replay_buffer=*/nullptr, replay::Settings{},
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, &poll_buffer);

    auto const pump_until = [&](auto&& done, std::chrono::seconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until(
        [&] {
            std::shared_ptr<SessionView const> const v = session_view_buffer.readShared();
            return v->local.has_body && !v->roster->empty();
        },
        k_session_wait_deadline))
        << "the joiner never spawned";
    EXPECT_EQ(session_view_buffer.read().poll.state.vote, std::nullopt) << "no vote runs yet";

    host.postLocalChat(ChatScope::k_all, "/vote spec tester");
    ASSERT_TRUE(host.voteRunning()) << "test setup: the host and the joiner must both be eligible";
    std::uint8_t const host_yes_before = host.pollStateFor(k_ego_agent_id).vote.value().yes;

    ASSERT_TRUE(pump_until([&] { return session_view_buffer.read().poll.state.vote.has_value(); },
                           k_session_wait_deadline))
        << "the host's vote never reached the joiner's view";
    VotePoll const seen = session_view_buffer.read().poll.state.vote.value();
    EXPECT_EQ(seen.own, PollBallot::k_none);
    EXPECT_EQ(seen.yes, host_yes_before);
    EXPECT_FALSE(seen.question.empty());

    poll_buffer.publish(PollActionRequest{.request_id = 1, .action = PollAction::k_vote_yes});
    EXPECT_TRUE(pump_until(
        [&] {
            return !host.voteRunning() ||
                   host.pollStateFor(k_ego_agent_id).vote.value().yes > host_yes_before;
        },
        k_session_wait_deadline))
        << "the joiner's k_vote_yes never counted on the host";

    // A fresh vote, then a map change: the re-Welcomed joiner has no vote and no map switch.
    host.postLocalChat(ChatScope::k_all, "/vote spec hosty");
    if (host.voteRunning()) {
        ASSERT_TRUE(
            pump_until([&] { return session_view_buffer.read().poll.state.vote.has_value(); },
                       k_session_wait_deadline));
    }
    GameMap const cave = loadMap("maps/ubd_cave.map.ubd");
    host.changeMap("ubd_cave", cave, WorldState{});
    EXPECT_TRUE(pump_until(
        [&] {
            PollState const state = session_view_buffer.read().poll.state;
            return !state.vote.has_value() && !state.map_switch.has_value();
        },
        k_session_wait_deadline))
        << "a map change must leave the joiner with no vote and no map switch";
}

// A joiner in a tdm warmup through runClientThread against a GameHost over loopback UDP: it asks
// for team 1 and a body, so its published poll shows the ready panel.
class WarmupPollTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_link.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        m_host.emplace(
            m_map, WorldState{}, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            k_test_history_capacity, k_test_snapshot_period_ticks);
        m_host->configureServerInfo("test", "flat", 8, /*local_player_is_playing=*/false);
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        rules.warmup_s = 600;
        m_host->setModeRules(rules);
        m_host->setMapCatalog(
            MapCatalog{.listed = {"ubd_cave", "flat"}, .all = {"ubd_cave", "flat"}});
        m_team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1});
        m_client = std::jthread(
            runClientThread, &m_input_buffer, &m_view, &m_respawn_buffer, &m_identity_buffer,
            &m_team_buffer, &m_suicide_buffer, &m_chat_buffer, &m_sound_queue, &m_scene_queue,
            &m_map, std::string("flat"), std::string("127.0.0.1"), m_link->localPort(),
            PlayerIdentity{}, /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, &m_poll_buffer);
    }

    void TearDown() override {
        m_client.request_stop();
        if (m_client.joinable()) m_client.join();
    }

    // Connects on team 1, then asks for a body; true once the body and a ready standing show.
    bool joinWithReadyPanel() {
        (void)pumpUntil([] { return false; }, std::chrono::milliseconds(300));
        m_respawn_buffer.publish(respawn(1));
        return pumpUntil([&] { return hasBody() && poll().ready.has_value(); },
                         std::chrono::seconds(3));
    }

    [[nodiscard]] RespawnRequest respawn(std::uint64_t request_id) const {
        Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
        return RespawnRequest{request_id,
                              makeSpawnState(m_map, 0.0, 0.0, loadout, 0 * ns),
                              loadout,
                              Slice{},
                              Vec3d{1.0, 0.0, 0.0},
                              /*reserve_only=*/false};
    }

    template <class Done>
    bool pumpUntil(Done&& done, std::chrono::milliseconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            m_host->poll();
            m_host->tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }

    // Pumps for `budget`; false as soon as `held` stops holding.
    template <class Held>
    bool holdsFor(Held&& held, std::chrono::milliseconds budget) {
        return !pumpUntil([&] { return !held(); }, budget);
    }

    [[nodiscard]] PollState poll() const { return m_view.read().poll.state; }
    [[nodiscard]] bool hasBody() const { return m_view.read().local.has_body; }

    GameMap const m_map = makeFlatMap();
    std::optional<UdpChannel> m_link;
    std::optional<GameHost> m_host;
    LatchedInputBuffer m_input_buffer;
    SnapshotBuffer<SessionView> m_view;
    SnapshotBuffer<RespawnRequest> m_respawn_buffer;
    SnapshotBuffer<IdentityRequest> m_identity_buffer;
    SnapshotBuffer<TeamRequest> m_team_buffer;
    SnapshotBuffer<SuicideRequest> m_suicide_buffer;
    SnapshotBuffer<ChatRequest> m_chat_buffer;
    SnapshotBuffer<PollActionRequest> m_poll_buffer;
    SoundQueue m_sound_queue;
    SoundSceneQueue m_scene_queue;
    std::jthread m_client;
};

constexpr std::chrono::milliseconds k_poll_budget{2000};

// A respawn Welcome in warmup keeps the published ready standing.
TEST_F(WarmupPollTest, ARespawnInWarmupKeepsTheReadyPanel) {
    ASSERT_TRUE(joinWithReadyPanel()) << "the joiner never spawned with a ready standing";
    ASSERT_EQ(m_host->match().phase, MatchPhase::k_warmup);

    m_suicide_buffer.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(pumpUntil([&] { return m_view.read().local.state.spawn.hold_until_release; },
                          std::chrono::seconds(3)))
        << "the joiner never died into its held death-respawn body";
    m_respawn_buffer.publish(respawn(2));
    ASSERT_TRUE(pumpUntil([&] { return hasBody(); }, std::chrono::seconds(3)))
        << "the joiner never respawned";
    EXPECT_TRUE(pumpUntil([&] { return poll().ready.has_value(); }, k_poll_budget))
        << "the ready panel did not come back after the respawn";
    EXPECT_TRUE(holdsFor([&] { return poll().ready.has_value(); }, std::chrono::milliseconds(300)))
        << "the ready panel went away after the respawn";
}

// Smoke: a held map change to a real map ends with the ready panel shown and no switch, and the
// switch never comes back.
TEST_F(WarmupPollTest, SmokeAMapChangeInWarmupShowsTheReadyPanelAndNoSwitch) {
    ASSERT_TRUE(joinWithReadyPanel()) << "the joiner never spawned with a ready standing";

    m_host->postLocalChat(ChatScope::k_all, "/force map ubd_cave");
    ASSERT_TRUE(m_host->pendingMapSwitch().has_value()) << "/force map was not held";
    ASSERT_TRUE(pumpUntil([&] { return poll().map_switch.has_value(); }, k_poll_budget))
        << "the held switch never reached the joiner's view";
    for (int t = 0; t < 100'000 && m_host->pendingMapSwitch().has_value(); ++t) m_host->tick();
    ASSERT_FALSE(m_host->pendingMapSwitch().has_value());
    std::vector<PendingCommand> const released = m_host->takePendingCommands();
    ASSERT_EQ(released.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(released[0].command));
    GameMap const cave = loadMap("maps/ubd_cave.map.ubd");
    m_host->changeMap(std::get<ChangeMapCommand>(released[0].command).stem, cave, WorldState{});

    ASSERT_TRUE(pumpUntil([&] { return !hasBody(); }, std::chrono::seconds(3)))
        << "the client never took the map-change Welcome";
    EXPECT_TRUE(pumpUntil(
        [&] {
            PollState const s = poll();
            return s.ready.has_value() && !s.map_switch.has_value();
        },
        k_poll_budget))
        << "after the map change the view lacks the ready panel or still shows the switch";
    EXPECT_TRUE(
        holdsFor([&] { return !poll().map_switch.has_value(); }, std::chrono::milliseconds(300)))
        << "a switch came back after the map change";
}

// --- spawnRequestFor ----------------------------

// A respawn for `loadout` at (x, y) mm, built the way the spawn screen builds one.
RespawnRequest respawnFor(Loadout const& loadout, double x_mm, double y_mm) {
    RespawnRequest respawn;
    respawn.request_id = 1;
    respawn.initial_state = makeSpawnState(makeFlatMap(), x_mm, y_mm, loadout, 0 * ns);
    respawn.loadout = loadout;
    return respawn;
}

// `defaultLoadout(suit)` with `arm` in the arm slot.
Loadout withArm(suit::SuitType suit, weapon::WeaponType arm) {
    Loadout loadout = defaultLoadout(suit);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm;
    return loadout;
}

TEST(SpawnRequestForTest, CarriesThePickedArmWeaponForEveryLegalArmOnEverySuit) {
    int checked = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.type == weapon::WeaponType::k_none || !fitsArmSlot(d.type)) continue;
        for (int s = 0; s < static_cast<int>(suit::SuitType::k_count); ++s) {
            Loadout const loadout = withArm(static_cast<suit::SuitType>(s), d.type);
            if (!validateLoadout(loadout)) continue;
            SpawnRequestData const result =
                spawnRequestFor(respawnFor(loadout, 0.0, 0.0), /*clamped=*/false);
            EXPECT_EQ(result.loadout.suit, loadout.suit) << weapon::describe(d.type).name;
            EXPECT_EQ(result.loadout.weapons, loadout.weapons) << weapon::describe(d.type).name;
            EXPECT_EQ(armWeapon(result.loadout), d.type) << weapon::describe(d.type).name;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0) << "no legal arm weapon found";
}

TEST(SpawnRequestForTest, ArmSlotComesFromTheLoadoutNotTheSpawnedStatesClearedSlot) {
    Loadout const loadout = withArm(suit::SuitType::k_light, weapon::WeaponType::k_grapple);
    ASSERT_TRUE(validateLoadout(loadout));
    RespawnRequest respawn = respawnFor(loadout, 0.0, 0.0);
    respawn.initial_state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_none;
    SpawnRequestData const result = spawnRequestFor(respawn, /*clamped=*/false);
    EXPECT_EQ(armWeapon(result.loadout), weapon::WeaponType::k_grapple);
}

TEST(SpawnRequestForTest, ClampedZeroesYAndUnclampedKeepsTheStatesPosition) {
    RespawnRequest const respawn =
        respawnFor(defaultLoadout(suit::SuitType::k_light), 1234.0, -567.0);
    SpawnRequestData const clamped = spawnRequestFor(respawn, /*clamped=*/true);
    SpawnRequestData const free = spawnRequestFor(respawn, /*clamped=*/false);
    std::int64_t const x = toMillimeters(respawn.initial_state.live.body.position.x);
    std::int64_t const y = toMillimeters(respawn.initial_state.live.body.position.y);
    ASSERT_NE(y, 0) << "test setup: pick a non-zero y";
    EXPECT_EQ(clamped.x_mm, x);
    EXPECT_EQ(clamped.y_mm, 0);
    EXPECT_EQ(free.x_mm, x);
    EXPECT_EQ(free.y_mm, y);
}

TEST(SpawnRequestForTest, DirectionIsQuantizedToThousandths) {
    RespawnRequest respawn = respawnFor(defaultLoadout(suit::SuitType::k_light), 0.0, 0.0);
    respawn.direction = Vec3d{0.6, 0.8, 0.0};
    SpawnRequestData const diagonal = spawnRequestFor(respawn, /*clamped=*/false);
    EXPECT_EQ(diagonal.dir_x_milli, 600);
    EXPECT_EQ(diagonal.dir_y_milli, 800);
    respawn.direction = Vec3d{-1.0, 0.0, 0.0};
    SpawnRequestData const back = spawnRequestFor(respawn, /*clamped=*/false);
    EXPECT_EQ(back.dir_x_milli, -1000);
    EXPECT_EQ(back.dir_y_milli, 0);
}

TEST(SpawnRequestForTest, CopiesReserveOnlyBothWays) {
    RespawnRequest respawn = respawnFor(defaultLoadout(suit::SuitType::k_light), 0.0, 0.0);
    respawn.reserve_only = true;
    EXPECT_TRUE(spawnRequestFor(respawn, /*clamped=*/false).reserve_only);
    respawn.reserve_only = false;
    EXPECT_FALSE(spawnRequestFor(respawn, /*clamped=*/false).reserve_only);
}

// Smoke: a joiner whose k_spawn_request is spawnRequestFor of its respawn spawns on the host with
// the arm it picked, through a host whose spawn factory is makeSpawnState (what the session
// threads' host uses).
PlayerState joinerBodyOnHost(Loadout const& loadout) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns)};
    initial.agents.front().spawn.agent_id = k_ego_agent_id;
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    SpawnRequestData const request =
        spawnRequestFor(respawnFor(loadout, 1000.0, 0.0), /*clamped=*/true);
    Channel& client = link.client();
    client.send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(request));
            } else {
                my_id = id;
            }
        }
    }
    for (PlayerState const& a : host.state().agents) {
        if (my_id != k_unspawned_agent_id && a.spawn.agent_id == my_id) return a;
    }
    ADD_FAILURE() << "the joiner never got a body";
    return PlayerState{};
}

// The joiner's body on a real GameHost after a real runClientThread published `loadout` as
// `RespawnRequest::loadout` with an initial_state whose arm slot is empty (runClientThread's doc:
// the loadout comes from respawn.loadout, never initial_state). nullopt without loopback UDP.
std::optional<PlayerState> clientThreadJoinerBody(Loadout const& loadout) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const&) {
        return std::nullopt;
    }
    GameMap const map = makeFlatMap();
    PlayerState initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    initial_state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_none;
    WorldState const initial_world;
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(RespawnRequest{/*request_id=*/1, initial_state, loadout, Slice{},
                                          Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("test"), std::string("127.0.0.1"), host_link->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        auto const deadline = std::chrono::steady_clock::now() + k_session_wait_deadline;
        while (std::chrono::steady_clock::now() < deadline && host.state().agents.empty()) {
            host.poll();
            host.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    if (host.state().agents.empty()) {
        ADD_FAILURE() << "the joiner never got a body on the host";
        return PlayerState{};
    }
    return host.state().agents.front();
}

TEST(RunClientThreadSpawnTest, JoinerGetsThePickedGrappleEvenWithAClearedInitialStateArm) {
    Loadout const loadout = withArm(suit::SuitType::k_light, weapon::WeaponType::k_grapple);
    ASSERT_TRUE(validateLoadout(loadout));
    std::optional<PlayerState> const body = clientThreadJoinerBody(loadout);
    if (!body) GTEST_SKIP() << "no loopback UDP here";
    EXPECT_EQ(body->spawn.arm_weapon, weapon::WeaponType::k_grapple);
    EXPECT_EQ(body->live.arm.item, ArmItem::k_grapple);
}

TEST(RunClientThreadSpawnTest, JoinerGetsThePickedNonDefaultThrowable) {
    weapon::WeaponType const sticky_shock =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_shock);
    ASSERT_NE(sticky_shock, weapon::k_default_arm_throw);
    Loadout const loadout = withArm(suit::SuitType::k_light, sticky_shock);
    ASSERT_TRUE(validateLoadout(loadout));
    std::optional<PlayerState> const body = clientThreadJoinerBody(loadout);
    if (!body) GTEST_SKIP() << "no loopback UDP here";
    EXPECT_EQ(body->spawn.arm_weapon, sticky_shock);
    EXPECT_EQ(body->live.arm.item, ArmItem::k_grenade);
}

TEST(SpawnRequestForSmokeTest, JoinerSpawnsOnTheHostWithTheGrappleArm) {
    Loadout const loadout = withArm(suit::SuitType::k_light, weapon::WeaponType::k_grapple);
    ASSERT_TRUE(validateLoadout(loadout));
    PlayerState const body = joinerBodyOnHost(loadout);
    EXPECT_EQ(body.spawn.arm_weapon, weapon::WeaponType::k_grapple);
    EXPECT_EQ(body.live.arm.item, ArmItem::k_grapple);
}

TEST(SpawnRequestForSmokeTest, JoinerSpawnsOnTheHostWithANonDefaultThrowable) {
    weapon::WeaponType const sticky_shock =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_shock);
    ASSERT_NE(sticky_shock, weapon::WeaponType::k_none);
    ASSERT_NE(sticky_shock, weapon::k_default_arm_throw);
    Loadout const loadout = withArm(suit::SuitType::k_light, sticky_shock);
    ASSERT_TRUE(validateLoadout(loadout));
    PlayerState const body = joinerBodyOnHost(loadout);
    EXPECT_EQ(body.spawn.arm_weapon, sticky_shock);
    EXPECT_EQ(body.live.arm.item, ArmItem::k_grenade);
}

// Marker reproduction: the host's own ego places a marker while a REAL
// runClientThread joiner (over loopback UDP) is alive, spawn-held after a death, bodiless on the
// spawn screen, or spectating. The marker's id must reach the joiner's PUBLISHED
// SessionView::deployables (what it renders) within k_marker_snapshots cadence snapshots. An apply
// must not restore the joiner's predicted deployables, or the marker would not show until a
// respawn's Welcome arrived.
constexpr int k_marker_snapshots = 8;
enum class JoinerState { k_alive, k_spawn_held, k_no_body, k_spectating };

void expectJoinerSeesHostMarker(JoinerState joiner_state) {
    std::optional<UdpChannel> udp;
    try {
        udp.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const joiner_spawn = makeSpawnState(map, -20'000.0, 0.0, loadout, 0 * ns);
    WorldState initial_world;
    PlayerState ego = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    ego.spawn.agent_id = k_ego_agent_id;
    ego.live.arm.item = ArmItem::k_marker_turret;
    ego.spawn.arm_weapon = weapon::WeaponType::k_marker;
    ego.live.arm.items_ready = armCapacity(ego.spawn.suit_type, ArmItem::k_marker_turret);
    initial_world.agents = {ego};
    GameHost host(
        map, initial_world, &*udp,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, k_test_snapshot_period_ticks);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    RespawnRequest const spawn{
        /*request_id=*/1,
        joiner_spawn,
        Loadout{joiner_spawn.spawn.suit_type, joiner_spawn.spawn.loadout.weapons},
        Slice{},
        Vec3d{1.0, 0.0, 0.0},
        /*reserve_only=*/false};
    if (joiner_state == JoinerState::k_alive || joiner_state == JoinerState::k_spawn_held) {
        respawn_buffer.publish(spawn);
    }
    if (joiner_state == JoinerState::k_spectating) {
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/true});
    }

    auto const pump_until = [&](auto done, int max_ticks) {
        for (int i = 0; i < max_ticks; ++i) {
            if (done()) return true;
            host.poll();
            host.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return static_cast<bool>(done());
    };
    auto const has_body = [&] { return session_view_buffer.read().local.has_body; };
    auto const sees = [&](std::uint64_t id) {
        SessionView const view = session_view_buffer.read();
        return view.deployables != nullptr &&
               std::ranges::any_of(*view.deployables,
                                   [id](DeployableState const& d) { return d.spawn.id == id; });
    };

    std::jthread client(
        runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
        std::string("test"), std::string("127.0.0.1"), udp->localPort(), identity,
        /*replay_buffer=*/nullptr, replay::Settings{},
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

    if (joiner_state == JoinerState::k_no_body || joiner_state == JoinerState::k_spectating) {
        (void)pump_until([] { return false; }, 150);
        ASSERT_FALSE(has_body());
    } else {
        ASSERT_TRUE(pump_until(has_body, 1000)) << "the joiner never spawned";
    }
    if (joiner_state == JoinerState::k_spawn_held) {
        suicide_buffer.publish(SuicideRequest{/*request_id=*/1});
        ASSERT_TRUE(pump_until(
            [&] {
                LocalPlayerView const local = session_view_buffer.read().local;
                return local.has_body && local.state.spawn.hold_until_release;
            },
            1000))
            << "the joiner never died into its held death-respawn body";
        RespawnRequest held = spawn;
        held.request_id = 2;
        held.hold_until_release = true;
        respawn_buffer.publish(held);
        ASSERT_TRUE(pump_until(
            [&] {
                LocalPlayerView const local = session_view_buffer.read().local;
                return local.has_body && local.state.spawn.hold_until_release;
            },
            2000))
            << "the joiner never respawned held";
    }

    PlayerInputState held_throw;
    held_throw.intents.throw_held = true;
    held_throw.controls.aim_target =
        Vec3Point<ExactLength>{ego.live.body.position.x + 5000 * mm, ego.live.body.position.y,
                               ego.live.body.position.z + 900 * mm};
    PlayerInputState released = held_throw;
    released.intents.throw_held = false;
    std::optional<std::uint64_t> marker_id;
    for (int i = 0; i < 400 && !marker_id.has_value(); ++i) {
        host.setLocalInput(i < 60 ? held_throw : released);
        host.poll();
        host.tick();
        for (DeployableState const& d : host.state().deployables) {
            if (d.spawn.kind == DeployableKind::k_marker_turret) marker_id = d.spawn.id;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_TRUE(marker_id.has_value()) << "test setup: the host's ego placed no marker";
    host.setLocalInput(released);

    EXPECT_TRUE(pump_until([&] { return sees(*marker_id); },
                           k_marker_snapshots * k_test_snapshot_period_ticks))
        << "the joiner's published view never showed the host's marker from snapshots";
}

TEST(JoinerSeesHostDeployablesTest, AliveJoiner) {
    expectJoinerSeesHostMarker(JoinerState::k_alive);
}

TEST(JoinerSeesHostDeployablesTest, SpawnHeldJoinerAfterDeath) {
    expectJoinerSeesHostMarker(JoinerState::k_spawn_held);
}

TEST(JoinerSeesHostDeployablesTest, BodilessJoinerOnTheSpawnScreen) {
    expectJoinerSeesHostMarker(JoinerState::k_no_body);
}

TEST(JoinerSeesHostDeployablesTest, SpectatingJoiner) {
    expectJoinerSeesHostMarker(JoinerState::k_spectating);
}

/// A host link that adds `k_delay` in each direction: datagrams received from the wrapped
/// UdpChannel are held for the delay before `receive()` returns them, and every send is held
/// for the delay before `flush()` passes it on.
class DelayingChannel final : public Channel {
   public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::milliseconds k_delay{50};

    explicit DelayingChannel(UdpChannel& inner) : m_inner(inner) {}

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        m_out.push_back({Clock::now() + k_delay, peer, false, std::move(payload)});
    }
    void broadcast(std::vector<std::byte> payload) override {
        m_out.push_back({Clock::now() + k_delay, PeerId::k_none, true, std::move(payload)});
    }
    std::vector<Datagram> receive() override {
        auto const now = Clock::now();
        for (Datagram& d : m_inner.receive()) m_in.push_back({now + k_delay, std::move(d)});
        std::vector<Datagram> due;
        while (!m_in.empty() && m_in.front().due <= now) {
            due.push_back(std::move(m_in.front().datagram));
            m_in.erase(m_in.begin());
        }
        return due;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

    /// Passes on every held send whose delay has elapsed, in send order.
    void flush() {
        auto const now = Clock::now();
        while (!m_out.empty() && m_out.front().due <= now) {
            Outgoing& o = m_out.front();
            if (o.all) {
                m_inner.broadcast(std::move(o.payload));
            } else {
                m_inner.sendTo(o.peer, std::move(o.payload));
            }
            m_out.erase(m_out.begin());
        }
    }

   private:
    struct Incoming {
        Clock::time_point due;
        Datagram datagram;
    };
    struct Outgoing {
        Clock::time_point due;
        PeerId peer;
        bool all;
        std::vector<std::byte> payload;
    };
    UdpChannel& m_inner;
    std::vector<Incoming> m_in;
    std::vector<Outgoing> m_out;
};

// Smoke: a REAL runClientThread joins a REAL GameHost whose link adds 50 ms each way, the host
// paced at one tick per 10 ms of wall time. Once the first round-trip samples are in, the
// joiner's controls must reach the host before it produces the tick they are stamped for
// (runClientThread's \detail: the host applies each tick's controls at that tick).
TEST(ClientInputLeadSmokeTest, JoinerControlsArriveOnTimeBehindAFiftyMsEachWayLink) {
    std::optional<UdpChannel> udp;
    try {
        udp.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    DelayingChannel link(*udp);

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;  // empty: the joiner is agents[0]
    GameHost host(
        map, initial_world, &link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        k_test_history_capacity, k_test_snapshot_period_ticks);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    constexpr int k_measured_ticks = 200;
    int on_time = 0;
    int measured = 0;
    bool spawned = false;
    std::vector<JoinerInputTiming> measured_timings;
    {
        std::jthread client(
            runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue, &map,
            std::string("test"), std::string("127.0.0.1"), udp->localPort(), identity,
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

        using Clock = std::chrono::steady_clock;
        auto const period = std::chrono::milliseconds(10);
        auto const spawn_deadline = Clock::now() + std::chrono::seconds(5);
        Clock::time_point measure_from{};
        auto next = Clock::now();
        while (measured < k_measured_ticks) {
            std::this_thread::sleep_until(next);
            next += period;
            host.poll();
            host.tick();
            link.flush();
            auto const now = Clock::now();
            if (!spawned) {
                if (session_view_buffer.read().local.has_body) {
                    spawned = true;
                    measure_from = now + std::chrono::seconds(1);
                } else if (now > spawn_deadline) {
                    break;
                }
                continue;
            }
            if (now < measure_from) continue;
            if (measured == 0) (void)host.takeJoinerInputTimings();  // open the measured window
            WorldInput const* applied = host.lastAppliedInput();
            ++measured;
            if (applied != nullptr && !applied->agent_inputs.empty() &&
                applied->agent_inputs[0].controls.tick == host.state().tick) {
                ++on_time;
            }
        }
        if (measured == k_measured_ticks) measured_timings = host.takeJoinerInputTimings();
    }  // jthread's destructor requests stop and joins

    ASSERT_TRUE(spawned) << "the joiner never spawned behind the delaying link";
    double const fraction = static_cast<double>(on_time) / k_measured_ticks;
    RecordProperty("on_time_fraction", std::to_string(fraction));
    std::cout << "[input-lead] on-time fraction " << fraction << " (" << on_time << "/"
              << k_measured_ticks << ")\n";
    EXPECT_GE(fraction, 0.8) << on_time << " of " << k_measured_ticks
                             << " ticks applied the joiner's controls stamped for that tick";
    // The host's own view of the measured window: the joiner's input datagrams arrive with slack.
    ASSERT_EQ(measured_timings.size(), 1u);
    InputSlackStats const& slack = measured_timings[0].window.slack;
    EXPECT_GT(slack.count, 0);
    std::optional<std::int64_t> const p50 = slackPercentileTicks(slack, 0.5);
    ASSERT_TRUE(p50.has_value());
    EXPECT_GE(*p50, 0) << "median uplink slack in ticks";
}

/// \brief A host Channel that notes the k_beam_hit messages it receives, by their stream seq.
class BeamReportChannel final : public Channel {
   public:
    explicit BeamReportChannel(Channel& inner) : m_inner(inner) {}
    std::set<std::uint64_t> beam_hits;

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(std::vector<std::byte> payload) override {
        m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override {
        std::vector<Datagram> got = m_inner.receive();
        for (Datagram const& d : got) {
            if (d.bytes.empty() || messageType(d.bytes) != MessageType::k_reliable) continue;
            for (ReliableEntry const& e : decodeReliableBundle(d.bytes).entries) {
                if (!e.bytes.empty() && messageType(e.bytes) == MessageType::k_beam_hit) {
                    beam_hits.insert(e.seq);
                }
            }
        }
        return got;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

   private:
    Channel& m_inner;
};

/// \brief A REAL runClientThread joiner that shoots its arm weapon once at the host's ego, which
///   stands still 20 m away; the host is paced at one tick per 10 ms.
class BeamHitReportSmokeTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        m_link.emplace(*m_udp);
    }

    /// \brief Runs the host until `done()` or for `max_ticks`; returns done().
    template <typename Done>
    bool pumpUntil(Done done, int max_ticks) {
        for (int i = 0; i < max_ticks; ++i) {
            if (done()) return true;
            std::this_thread::sleep_until(m_next);
            m_next += std::chrono::milliseconds(10);
            m_host->poll();
            m_host->tick();
            for (FireEvent const& f : m_host->events().fires) {
                if (f.weapon == m_weapon) ++m_fired;
            }
            for (std::uint64_t const id : m_host->clientIds()) {
                if (hitConfirmFor(m_host->events(), id)) ++m_hits;
            }
        }
        return static_cast<bool>(done());
    }

    /// \brief The joiner spawns with `weapon` in its arm slot, draws it and fires once at the ego.
    void shootOnceAtTheEgo(weapon::WeaponType weapon) {
        m_weapon = weapon;
        Loadout const loadout = withArm(suit::SuitType::k_medium, weapon);
        ASSERT_TRUE(validateLoadout(loadout));
        WorldState initial_world;
        PlayerState ego = makeSpawnState(m_map, 20'000.0, 0.0, loadout, 0 * ns);
        ego.spawn.agent_id = k_ego_agent_id;
        initial_world.agents = {ego};
        m_host.emplace(
            m_map, initial_world, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            k_test_history_capacity, k_test_snapshot_period_ticks);
        m_respawn.publish(RespawnRequest{/*request_id=*/1,
                                         makeSpawnState(m_map, 0.0, 0.0, loadout, 0 * ns), loadout,
                                         Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        m_client = std::jthread(
            runClientThread, &m_input, &m_view, &m_respawn, &m_identity, &m_team, &m_suicide,
            &m_chat, &m_sounds, &m_scenes, &m_map, std::string("test"), std::string("127.0.0.1"),
            m_udp->localPort(), PlayerIdentity{},
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);

        m_next = std::chrono::steady_clock::now();
        auto const slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        ASSERT_TRUE(pumpUntil([&] { return m_view.read().local.has_body; }, 500))
            << "the joiner never spawned";
        PlayerInputState in;
        in.intents.select_slot = slot;
        m_input.publish(in);
        in.intents.select_slot.reset();
        // Long enough to land from the flying start and to draw the arm weapon.
        (void)pumpUntil([] { return false; }, 300);
        ASSERT_EQ(m_view.read().local.state.live.slots.current, slot) << "test setup";

        ASSERT_EQ(m_host->state().agents.front().spawn.agent_id, k_ego_agent_id) << "test setup";
        Vec3Point<ExactLength> target = m_host->state().agents.front().live.body.position;
        target.z += 900 * mm;
        in.controls.aim_target = target;
        in.controls.fire_held = true;
        in.intents.fire_pressed = true;
        m_input.publish(in);
        in.controls.fire_held = false;
        in.intents.fire_pressed = false;
        m_input.publish(in);
        ASSERT_TRUE(pumpUntil([&] { return m_fired > 0; }, 200)) << "the host never fired the shot";
    }

    GameMap const m_map = makeFlatMap();
    std::optional<UdpChannel> m_udp;
    std::optional<BeamReportChannel> m_link;
    std::optional<GameHost> m_host;
    weapon::WeaponType m_weapon = weapon::WeaponType::k_none;
    // The host's shots of m_weapon.
    int m_fired = 0;
    // The ticks in which the host confirmed a hit of the joiner.
    int m_hits = 0;
    std::chrono::steady_clock::time_point m_next;
    LatchedInputBuffer m_input;
    SnapshotBuffer<SessionView> m_view;
    SnapshotBuffer<RespawnRequest> m_respawn;
    SnapshotBuffer<IdentityRequest> m_identity;
    SnapshotBuffer<TeamRequest> m_team;
    SnapshotBuffer<SuicideRequest> m_suicide;
    SnapshotBuffer<ChatRequest> m_chat;
    SoundQueue m_sounds;
    SoundSceneQueue m_scenes;
    // Last: joined (stop requested) before the buffers it reads die.
    std::jthread m_client;
};

// The host counts the one shot as a hit on both sides, so the session sent its predicted hit.
TEST_F(BeamHitReportSmokeTest, AJoinersRailgunHitOnTheHostsEgoCountsAsSeenByBoth) {
    ASSERT_NO_FATAL_FAILURE(shootOnceAtTheEgo(weapon::WeaponType::k_railgun));
    EXPECT_TRUE(pumpUntil([&] { return m_host->beamTally() != BeamTally{}; },
                          static_cast<int>(k_beam_settle_ticks) + 100))
        << "the shot was never judged";

    BeamBin sum;
    for (BeamBin const& bin : m_host->beamTally().bins) {
        sum.both += bin.both;
        sum.client_only += bin.client_only;
        sum.server_only += bin.server_only;
        sum.neither += bin.neither;
    }
    EXPECT_EQ(m_fired, 1);
    EXPECT_EQ(sum, (BeamBin{.both = 1}));
    EXPECT_EQ(m_host->beamTally().refused, 0U);
    EXPECT_EQ(m_link->beam_hits.size(), 1U);
}

// The test above is the control: there the same channel sees the report.
TEST_F(BeamHitReportSmokeTest, AHitOfAnotherArmWeaponIsNotReported) {
    ASSERT_NO_FATAL_FAILURE(shootOnceAtTheEgo(weapon::WeaponType::k_disc_launcher_s));
    ASSERT_TRUE(pumpUntil([&] { return m_hits > 0; }, 300)) << "test setup: it missed the ego";
    (void)pumpUntil([] { return false; }, static_cast<int>(k_beam_settle_ticks) + 100);
    EXPECT_TRUE(m_link->beam_hits.empty());
    EXPECT_EQ(m_host->beamTally(), BeamTally{});
}

/// \brief A host Channel that counts every k_welcome it sends naming a real agent id and drops
///   the first `drop_real_welcomes` of them; remembers the last peer it heard from.
class WelcomeCountingChannel final : public Channel {
   public:
    explicit WelcomeCountingChannel(Channel& inner) : m_inner(inner) {}
    int drop_real_welcomes = 0;
    int real_welcomes = 0;
    PeerId last_peer = PeerId::k_none;

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        if (isRealWelcome(payload)) {
            ++real_welcomes;
            if (drop_real_welcomes > 0) {
                --drop_real_welcomes;
                return;
            }
        }
        m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(std::vector<std::byte> payload) override {
        if (isRealWelcome(payload)) ++real_welcomes;
        m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override {
        std::vector<Datagram> got = m_inner.receive();
        for (Datagram const& d : got) last_peer = d.from;
        return got;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }
    /// \brief Sends straight through the wrapped channel, as a plain datagram.
    void sendRaw(PeerId peer, std::vector<std::byte> payload) {
        m_inner.sendTo(peer, std::move(payload));
    }

   private:
    static bool isRealWelcome(std::vector<std::byte> const& payload) {
        return !payload.empty() && messageType(payload) == MessageType::k_welcome &&
               decodeWelcomeAgentId(payload) != k_unspawned_agent_id;
    }
    Channel& m_inner;
};

/// \brief A real runClientThread joined to a GameHost over loopback UDP through a
///   WelcomeCountingChannel, with one non-reserve spawn pick published before the thread starts.
class SpawnWelcomeTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        m_link.emplace(*m_udp);
    }

    void start(int drop_real_welcomes, std::string const& map_name = "test") {
        m_link->drop_real_welcomes = drop_real_welcomes;
        m_host.emplace(
            m_map, WorldState{}, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            k_test_history_capacity, k_test_snapshot_period_ticks);
        Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
        PlayerState const spawn = makeSpawnState(m_map, 0.0, 0.0, loadout, 0 * ns);
        m_respawn.publish(RespawnRequest{/*request_id=*/1, spawn, loadout, Slice{},
                                         Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        m_client = std::jthread(
            runClientThread, &m_input, &m_view, &m_respawn, &m_identity_buf, &m_team, &m_suicide,
            &m_chat, &m_sounds, &m_scenes, &m_map, map_name, std::string("127.0.0.1"),
            m_udp->localPort(), PlayerIdentity{},
            /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
    }

    /// \brief Pumps the host every ~1 ms until `done()` or `for_time` passes; returns done().
    template <typename Done>
    bool pumpUntil(Done done, std::chrono::milliseconds for_time) {
        auto const deadline = std::chrono::steady_clock::now() + for_time;
        while (std::chrono::steady_clock::now() < deadline) {
            if (done()) return true;
            m_host->poll();
            m_host->tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return static_cast<bool>(done());
    }
    void pumpFor(std::chrono::milliseconds for_time) {
        (void)pumpUntil([] { return false; }, for_time);
    }
    bool hasBody() { return m_view.read().local.has_body; }

    GameMap const m_map = makeFlatMap();
    std::optional<UdpChannel> m_udp;
    std::optional<WelcomeCountingChannel> m_link;
    std::optional<GameHost> m_host;
    LatchedInputBuffer m_input;
    SnapshotBuffer<SessionView> m_view;
    SnapshotBuffer<RespawnRequest> m_respawn;
    SnapshotBuffer<IdentityRequest> m_identity_buf;
    SnapshotBuffer<TeamRequest> m_team;
    SnapshotBuffer<SuicideRequest> m_suicide;
    SnapshotBuffer<ChatRequest> m_chat;
    SoundQueue m_sounds;
    SoundSceneQueue m_scenes;
    std::jthread m_client;  // last: joined (stop requested) before the buffers it reads die
};

TEST_F(SpawnWelcomeTest, SmokeALostSpawnWelcomeIsRecoveredWithoutASecondPick) {
    start(/*drop_real_welcomes=*/1);
    EXPECT_TRUE(pumpUntil([&] { return hasBody(); }, std::chrono::seconds(2)))
        << "the joiner never got its body after its first Welcome was lost";
    EXPECT_GE(m_link->real_welcomes, 2) << "test setup: the dropped Welcome was never sent";
}

TEST_F(SpawnWelcomeTest, OnALossFreeLinkOnePickDrawsExactlyOneWelcome) {
    start(/*drop_real_welcomes=*/0);
    ASSERT_TRUE(pumpUntil([&] { return hasBody(); }, std::chrono::seconds(1)))
        << "the joiner never got its body";
    pumpFor(std::chrono::milliseconds(1000));
    EXPECT_EQ(m_link->real_welcomes, 1) << "a premature retry drew a second Welcome";
}

TEST_F(SpawnWelcomeTest, AnAdmittedClientIgnoresARawRefusalButNotAKick) {
    start(/*drop_real_welcomes=*/0);
    ASSERT_TRUE(pumpUntil([&] { return hasBody(); }, k_session_wait_deadline))
        << "the joiner never got its body";
    ASSERT_EQ(m_host->state().agents.size(), 1u);
    std::uint64_t const id = m_host->state().agents.front().spawn.agent_id;
    ASSERT_NE(m_link->last_peer, PeerId::k_none);

    m_link->sendRaw(m_link->last_peer, encodeJoinRefused(JoinRefusalReason::k_kicked));
    pumpFor(std::chrono::milliseconds(500));
    ConnectProgress const after_raw = m_view.read().connect;
    EXPECT_EQ(after_raw.refusal, ConnectRefusal::k_none) << "a raw refusal ended the session";
    EXPECT_TRUE(after_raw.connected);
    EXPECT_TRUE(hasBody());

    ASSERT_TRUE(m_host->kickAgent(id));
    EXPECT_TRUE(pumpUntil([&] { return m_view.read().connect.refusal != ConnectRefusal::k_none; },
                          k_session_wait_deadline))
        << "the kick never reached the joiner's view";
    EXPECT_EQ(m_view.read().connect.refusal, ConnectRefusal::k_kicked);
    // A refusal is final: the thread ends by itself.
    m_client.join();
}

// Outside a delay a k_delay_batch, well-formed or not, changes nothing: the client keeps its body,
// its world and its session and goes on taking what the host sends.
TEST_F(SpawnWelcomeTest, APlayingClientIgnoresADelayBatch) {
    start(/*drop_real_welcomes=*/0);
    ASSERT_TRUE(pumpUntil([&] { return hasBody(); }, k_session_wait_deadline))
        << "the joiner never got its body";
    ASSERT_NE(m_link->last_peer, PeerId::k_none);
    pumpFor(std::chrono::milliseconds(100));
    SessionView const before = m_view.read();

    WorldPresentation const presentation;
    DelayBatch batch{.key = true};
    batch.world_delta = encodeRecordDelta(
        SnapshotRecords{}, snapshotRecords(WorldState{}, k_delay_world_sections, &presentation),
        AgentEntryCoding::k_fields);
    batch.messages = {{0, encodeChatLine(ChatLine{1, ChatScope::k_all, "from a batch", {}})}};
    m_link->sendRaw(m_link->last_peer, encodeDelayBatch(batch));
    std::vector<std::byte> cut = encodeDelayBatch(batch);
    cut.resize(cut.size() / 2);
    m_link->sendRaw(m_link->last_peer, cut);
    m_host->postLocalChat(ChatScope::k_all, "still here");
    EXPECT_TRUE(
        pumpUntil([&] { return !m_view.readShared()->chat->empty(); }, k_session_wait_deadline))
        << "the client stopped taking the host's messages";
    pumpFor(std::chrono::milliseconds(100));
    SessionView const after = m_view.read();
    ASSERT_EQ(after.chat->size(), 1u);
    EXPECT_EQ(after.chat->back().text, "still here");
    EXPECT_TRUE(after.connect.connected);
    EXPECT_EQ(after.connect.refusal, ConnectRefusal::k_none);
    EXPECT_EQ(after.delay, DelayView{});
    EXPECT_TRUE(after.local.has_body);
    EXPECT_GT(toNanos(after.world_tick), toNanos(before.world_tick));
    EXPECT_EQ(after.world_epoch, before.world_epoch);
    EXPECT_EQ(after.round_epoch, before.round_epoch);
}

// A k_delay_state{delayed = false} outside a delay only tells the server's delay.
TEST_F(SpawnWelcomeTest, APlayingClientTakesOnlyTheSecondsOfADelayStateThatEndsNothing) {
    start(/*drop_real_welcomes=*/0);
    ASSERT_TRUE(pumpUntil([&] { return hasBody(); }, k_session_wait_deadline))
        << "the joiner never got its body";
    pumpFor(std::chrono::milliseconds(100));
    SessionView const before = m_view.read();
    m_link->sendRaw(m_link->last_peer, encodeDelayState({.delayed = false, .delay_s = 9}));
    ASSERT_TRUE(pumpUntil([&] { return m_view.read().delay.delay_s == 9; }, k_poll_budget));
    pumpFor(std::chrono::milliseconds(100));
    SessionView const after = m_view.read();
    EXPECT_EQ(after.delay, (DelayView{.delayed = false, .delay_s = 9}));
    EXPECT_TRUE(after.local.has_body);
    EXPECT_EQ(after.world_epoch, before.world_epoch);
    EXPECT_EQ(after.round_epoch, before.round_epoch);
}

/// \brief The joiner's published epochs across what the host does to it: `world_epoch` changes when
///   the world is replaced, `round_epoch` then and at every respawn too.
class JoinerEpochTest : public SpawnWelcomeTest {
   protected:
    /// \brief The joiner's view once it has its first body.
    SessionView spawned() {
        // The host announces the map the client starts on, so nothing is a map change yet.
        std::string const map_name = "maps/ubdev_testbed.map.ubd";
        start(/*drop_real_welcomes=*/0, map_name);
        m_host->configureServerInfo("test", map_name, 8, false);
        EXPECT_TRUE(pumpUntil([&] { return hasBody(); }, k_session_wait_deadline))
            << "the joiner never got its body";
        pumpFor(std::chrono::milliseconds(100));
        return m_view.read();
    }
};

TEST_F(JoinerEpochTest, ARespawnChangesOnlyTheRoundEpoch) {
    SessionView const first = spawned();
    m_suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(pumpUntil(
        [&] {
            SessionView const v = m_view.read();
            return v.local.has_body && v.local.state.spawn.hold_until_release &&
                   v.round_epoch != first.round_epoch;
        },
        k_session_wait_deadline))
        << "the held body a death is answered with must change the round epoch";
    EXPECT_EQ(m_view.read().world_epoch, first.world_epoch);
}

TEST_F(JoinerEpochTest, ANewMapAndARebuildOfTheSameOneChangeBothEpochs) {
    SessionView before = spawned();
    for (std::string const stem : {"ubdev_testbed", "ubd_cave"}) {
        SCOPED_TRACE(stem);
        m_host->changeMap(stem, stem == "ubd_cave" ? loadMap("maps/ubd_cave.map.ubd") : m_map,
                          WorldState{});
        ASSERT_TRUE(pumpUntil([&] { return m_view.read().world_epoch != before.world_epoch; },
                              std::chrono::seconds(3)));
        EXPECT_NE(m_view.read().round_epoch, before.round_epoch);
        pumpFor(std::chrono::milliseconds(300));
        before = m_view.read();
    }
}

TEST_F(JoinerEpochTest, AReconnectChangesBothEpochs) {
    SessionView const first = spawned();
    // The host goes silent until the joiner, its connection declared lost, says Hello again.
    bool hello = false;
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!hello && std::chrono::steady_clock::now() < deadline) {
        for (Datagram const& d : m_udp->receive()) {
            hello = hello || (!d.bytes.empty() && messageType(d.bytes) == MessageType::k_hello);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_TRUE(hello) << "test setup: the joiner never declared its connection lost";
    EXPECT_EQ(m_view.read().world_epoch, first.world_epoch) << "the outage alone replaces nothing";
    EXPECT_TRUE(pumpUntil([&] { return m_view.read().world_epoch != first.world_epoch; },
                          std::chrono::seconds(5)))
        << "the Welcome that ends the outage must change the world epoch";
    EXPECT_NE(m_view.read().round_epoch, first.round_epoch);
}

}  // namespace
}  // namespace unbound
