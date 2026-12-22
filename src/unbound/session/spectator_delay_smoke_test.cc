/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ServeSettings::spectator_delay_s end to end through the app's own thread mains: a listen host
// (runHostThread) and one joiner (runClientThread) over loopback UDP. The joiner spectates and
// types /ready; with a delay the host refuses the command, without one it runs it.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/host_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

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

// Waits up to `budget` for `done()`.
template <typename Done>
bool waitFor(Done done, std::chrono::milliseconds budget) {
    auto const deadline = std::chrono::steady_clock::now() + budget;
    while (std::chrono::steady_clock::now() < deadline) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done();
}

// One session thread's request and view buffers.
struct Buffers {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<ConstraintRequest> constraint;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SoundQueue sounds;
    SoundSceneQueue scenes;

    std::ptrdiff_t serverLines(std::string_view text) const {
        auto const lines = view.read().chat;
        return std::count_if(lines->begin(), lines->end(), [&](ChatLineTag const& line) {
            return line.from_agent == k_server_chat_agent_id && line.text == text;
        });
    }
};

// GameHost::toggleReady's two private refusals: a spectator's /ready that ran gets one of them.
constexpr std::string_view k_not_warmup_line = "ready is only in warmup";
constexpr std::string_view k_no_team_line = "only players on a team ready up";

std::optional<std::uint16_t> freePort() {
    try {
        UdpChannel probe(0);
        return probe.localPort();
    } catch (std::exception const&) {
        return std::nullopt;
    }
}

// A tdm listen host with `spectator_delay_s = delay_s` and a joiner that spawned once and then went
// to spectators.
struct SpectatedHost {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    Buffers h;
    Buffers j;
    std::jthread host;
    std::jthread joiner;

    RespawnRequest respawnAt(double x_m, std::uint64_t id) const {
        return RespawnRequest{id,
                              makeSpawnState(map, x_m, 0.0, loadout, 0 * ns),
                              loadout,
                              Slice{},
                              Vec3d{1.0, 0.0, 0.0},
                              /*reserve_only=*/false};
    }

    void start(std::uint16_t port, int delay_s) {
        ServeSettings settings{"test", "test", 8};
        settings.spectator_delay_s = delay_s;
        PlayerIdentity host_identity;
        host_identity.name = "hosty";
        PlayerIdentity joiner_identity;
        joiner_identity.name = "watcher";
        host = std::jthread(
            runHostThread, &h.input, &h.view, &h.respawn, &h.identity, &h.constraint, &h.team,
            &h.suicide, &h.chat, &h.sounds, &h.scenes, &map, respawnAt(0.0, 1).initial_state,
            Slice{}, host_identity, settings, port, MovementConstraint{}, rulesFor(ModeKind::k_tdm),
            /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0,
            /*bots=*/0, /*bot_team=*/0, /*upnp_enabled=*/false, /*replay_buffer=*/nullptr,
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));

        j.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/2, /*spectate=*/false});
        j.respawn.publish(respawnAt(20.0, 1));
        joiner = std::jthread(runClientThread, &j.input, &j.view, &j.respawn, &j.identity, &j.team,
                              &j.suicide, &j.chat, &j.sounds, &j.scenes, &map, std::string("test"),
                              std::string("127.0.0.1"), port, joiner_identity,
                              /*replay_buffer=*/nullptr, replay::Settings{},
                              /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                              /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                              nullptr);
        ASSERT_TRUE(
            waitFor([&] { return j.view.read().connect.connected; }, std::chrono::seconds(5)))
            << "the joiner never connected";
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        j.respawn.publish(respawnAt(20.0, 2));
        ASSERT_TRUE(waitFor([&] { return j.view.read().local.has_body; }, std::chrono::seconds(5)))
            << "the joiner never spawned";
        j.team.publish(TeamRequest{/*request_id=*/2, /*team_id=*/0, /*spectate=*/true});
        // Asked of the host: a delayed joiner is not told its own team's rows.
        std::optional<std::uint64_t> const joiner_id = j.view.read().local.agent_id;
        ASSERT_TRUE(waitFor(
            [&] {
                auto const rows = h.view.read().stats;
                return std::any_of(rows->begin(), rows->end(), [&](auto const& row) {
                    return row.agent_id == joiner_id && row.team_id == k_spectator_team;
                });
            },
            std::chrono::seconds(5)))
            << "the joiner never reached the spectators";
    }

    ~SpectatedHost() {
        joiner = {};  // joiner first, as in the app
        host = {};
    }
};

TEST(SpectatorDelaySmokeTest, AHostWithADelayRefusesASpectatorsReady) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    SpectatedHost s;
    ASSERT_NO_FATAL_FAILURE(s.start(*port, 60));

    s.j.chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, "/ready"});
    EXPECT_TRUE(waitFor([&] { return s.j.serverLines(k_delayed_spectator_command_line) > 0; },
                        std::chrono::seconds(5)))
        << "no refusal line reached the joiner";
    EXPECT_EQ(s.j.serverLines(k_delayed_spectator_command_line), 1);
    EXPECT_EQ(s.j.serverLines(k_not_warmup_line) + s.j.serverLines(k_no_team_line), 0)
        << "the refused command ran";
    EXPECT_EQ(s.h.serverLines(k_delayed_spectator_command_line), 0) << "the refusal is private";
}

TEST(SpectatorDelaySmokeTest, AHostWithoutADelayRunsASpectatorsReady) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    SpectatedHost s;
    ASSERT_NO_FATAL_FAILURE(s.start(*port, 0));

    s.j.chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, "/ready"});
    // The command's own answer shows the host handled the line, so the absence below means
    // something.
    EXPECT_TRUE(waitFor(
        [&] { return s.j.serverLines(k_not_warmup_line) + s.j.serverLines(k_no_team_line) > 0; },
        std::chrono::seconds(5)))
        << "the host never answered /ready";
    EXPECT_EQ(s.j.serverLines(k_delayed_spectator_command_line), 0);
}

}  // namespace
}  // namespace unbound
