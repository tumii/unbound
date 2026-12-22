/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The spectator list end to end: a recording GameHost with two real client threads over loopback
// UDP, one playing and one that never spawns. The player's view names the other, and so does the
// recording, played by runReplayThread.
#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/replay_thread.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

std::string const k_map_name = "maps/flat.map.ubd";

struct Client {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> views;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    std::jthread thread;  // last: joined before the buffers it reads die

    void start(GameMap const& map, std::uint16_t port, std::string name) {
        PlayerIdentity me;
        me.name = std::move(name);
        thread = std::jthread(runClientThread, &input, &views, &respawn, &identity, &team, &suicide,
                              &chat, &sounds, &scenes, &map, k_map_name, std::string("127.0.0.1"),
                              port, me, /*replay_buffer=*/nullptr, replay::Settings{},
                              /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                              /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                              nullptr);
    }
};

// A dedicated host in a long warmup, recorded from its first tick.
struct RecordedHost {
    GameMap const map = makeFlatMap();
    UdpChannel& udp;
    GameHost host;
    replay::RecordingSession recording;
    fs::path const directory;
    Clock::time_point next = Clock::now();

    RecordedHost(UdpChannel& channel, fs::path const& into)
        : udp(channel),
          host(
              map, WorldState{}, &udp,
              [this](Loadout const& l, double x, double y) {
                  return makeSpawnState(map, x, y, l, 0 * ns);
              },
              256, 5),
          recording(replay::Role::k_server, settingsFor(into)),
          directory(into) {
        host.configureServerInfo("test", k_map_name, 8, /*local_player_is_playing=*/false);
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.warmup_s = 600;
        host.setModeRules(rules);
        host.setRecordFeed(true);
        recording.beginMap("flat", 1'700'000'000);
    }
    static replay::Settings settingsFor(fs::path const& into) {
        replay::Settings settings;
        settings.record_on_start = true;
        settings.directory = into;
        return settings;
    }

    // One tick at its wall time.
    void step() {
        next += milliseconds(10);
        std::this_thread::sleep_until(next);
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        recording.serverTick(host.state(), host.lastAppliedInput(), feed);
    }
    template <typename Done>
    [[nodiscard]] bool until(Done done) {
        for (int t = 0; t < 1000; ++t) {
            if (done()) return true;
            step();
        }
        return done();
    }
    replay::DecodedReplay finish() {
        std::optional<std::string> const name = recording.stop();
        EXPECT_TRUE(name.has_value()) << "setup: no recording";
        std::ifstream in(directory / name.value_or(""), std::ios::binary);
        std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                      std::istreambuf_iterator<char>()};
        return replay::decodeReplay(std::as_bytes(std::span<char const>(chars)));
    }
};

// Plays `file`, jumps to its end and returns the list shown there.
SpectatorList listAtTheEndOf(replay::DecodedReplay file) {
    replay::ReplayReader reader(std::move(file));
    std::int64_t const end = toNanos(reader.end());
    SnapshotBuffer<SessionView> views;
    SnapshotBuffer<PlaybackCommand> commands;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    std::jthread const thread([&](std::stop_token stop) {
        runReplayThread(std::move(stop), std::move(reader), "smoke.replay.ubd", &views, &commands,
                        &sounds, &scenes);
    });
    commands.publish(PlaybackCommand{/*request_id=*/1, PlaybackCommandKind::k_jump_to, end});
    auto const deadline = Clock::now() + std::chrono::seconds(10);
    while (Clock::now() < deadline) {
        SessionView const v = views.read();
        if (v.replay_playback.active && v.replay_playback.position_ns == end) return *v.spectators;
        std::this_thread::sleep_for(milliseconds(2));
    }
    ADD_FAILURE() << "setup: the replay never reached its end";
    return {};
}

TEST(SpectatorListSmokeTest, APlayerSeesWhoWatchesLiveAndInTheRecording) {
    std::optional<UdpChannel> udp;
    try {
        udp.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    fs::path const directory = fs::path(::testing::TempDir()) / "spectator_list_smoke_test";
    fs::remove_all(directory);
    RecordedHost server(*udp, directory);
    Client player;
    Client watcher;

    player.start(server.map, udp->localPort(), "player");
    player.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1});
    ASSERT_TRUE(server.until([&] { return player.views.read().connect.connected; }));
    for (int t = 0; t < 20; ++t) server.step();  // the pick has reached the host
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    player.respawn.publish(RespawnRequest{/*request_id=*/1,
                                          makeSpawnState(server.map, 0.0, 0.0, loadout, 0 * ns),
                                          loadout, Slice{}, Vec3d{1.0, 0.0, 0.0},
                                          /*reserve_only=*/false});
    ASSERT_TRUE(server.until([&] { return player.views.read().local.has_body; }));

    watcher.start(server.map, udp->localPort(), "lurker");
    SpectatorList const expected{.total = 1, .names = {"lurker"}};
    EXPECT_TRUE(server.until([&] { return *player.views.read().spectators == expected; }));
    EXPECT_TRUE(server.until([&] { return *watcher.views.read().spectators == expected; }));
    EXPECT_TRUE(player.views.read().local.has_body) << "it plays on";
    for (int t = 0; t < 20; ++t) server.step();

    // The recording ends while the lurker watches.
    replay::DecodedReplay file = server.finish();
    player.thread = {};
    watcher.thread = {};
    ASSERT_FALSE(file.records.empty()) << "setup";
    EXPECT_TRUE(listAtTheEndOf(std::move(file)) == expected);
}

}  // namespace
}  // namespace unbound
