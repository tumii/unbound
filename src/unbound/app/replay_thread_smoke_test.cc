#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/app/replay_thread.hpp"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/audio/sound.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"

// PLAN-replay-playback smoke: a low server file recorded from a GameHost with two bots, played by
// runReplayThread under commands. Wall-time assertions are loose: order and direction only.
namespace unbound {
namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

constexpr std::int64_t k_now = 1'700'000'000;

std::vector<std::byte> readFile(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

replay::DecodedReplay recordLowServerFile() {
    fs::path const dir = fs::path(::testing::TempDir()) / "replay_thread_smoke_test";
    fs::remove_all(dir);
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    (void)host.addBot(makeAgent(-1500.0, 5000.0, 0, suit::SuitType::k_heavy));
    (void)host.addBot(makeAgent(1500.0, 5000.0, 0, suit::SuitType::k_light));

    replay::Settings settings;
    settings.fidelity = replay::Fidelity::k_low;
    settings.record_on_start = true;
    settings.directory = dir;
    replay::RecordingSession session(replay::Role::k_server, settings);
    host.setRecordFeed(true);
    session.beginMap("flat", k_now);
    for (std::int64_t n = 0; n < 3 * replay::k_keyframe_period_ticks; ++n) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        session.serverTick(host.state(), host.lastAppliedInput(), feed);
    }
    std::optional<std::string> const name = session.stop();
    EXPECT_TRUE(name.has_value());
    return replay::decodeReplay(readFile(dir / name.value_or("")));
}

struct Player {
    SnapshotBuffer<SessionView> views;
    SnapshotBuffer<PlaybackCommand> commands;
    SoundQueue sounds;
    LoopQueue loops;
    std::uint64_t next_request = 1;

    [[nodiscard]] PlaybackView playback() const { return views.readShared()->replay_playback; }

    void send(PlaybackCommandKind kind, std::int64_t ns = 0) {
        commands.publish(PlaybackCommand{next_request++, kind, ns});
    }

    // Polls the published playback until `done` holds (generous timeout for loaded CI).
    [[nodiscard]] bool waitFor(std::function<bool(PlaybackView const&)> const& done) const {
        auto const deadline = std::chrono::steady_clock::now() + 20s;
        while (std::chrono::steady_clock::now() < deadline) {
            PlaybackView const p = playback();
            if (p.active && done(p)) return true;
            std::this_thread::sleep_for(2ms);
        }
        return false;
    }
};

std::vector<std::int64_t> agentPositions(std::vector<PlayerState> const& agents) {
    std::vector<std::int64_t> out;
    for (PlayerState const& a : agents) {
        out.push_back(static_cast<std::int64_t>(a.agent_id));
        out.push_back(toMillimeters(a.body.position.x));
        out.push_back(toMillimeters(a.body.position.y));
        out.push_back(toMillimeters(a.body.position.z));
    }
    return out;
}

// The published others (a spectator view: every agent) match the reader's world at the published
// position.
void expectWorldMatchesReader(SessionView const& view, replay::ReplayReader* reader) {
    WorldState const world = reader->worldAt(NanosecondI64{view.replay_playback.position_ns * ns});
    std::vector<PlayerState> expected = world.agents;
    EXPECT_EQ(agentPositions(*view.others), agentPositions(expected));
}

TEST(ReplayThreadSmokeTest, PlaysPausesJumpsAndRunsBackward) {
    replay::DecodedReplay const file = recordLowServerFile();
    ASSERT_FALSE(file.records.empty());
    replay::ReplayReader check(file);
    std::int64_t const start = toNanos(check.start());
    std::int64_t const end = toNanos(check.end());
    ASSERT_LT(start, end);

    Player player;
    std::jthread thread([&](std::stop_token stop) {
        runReplayThread(std::move(stop), replay::ReplayReader(file), "smoke.ubreplay",
                        &player.views, &player.commands, &player.sounds, &player.loops);
    });

    // Plays forward from start at 100 %.
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return p.position_ns > p.start_ns; }));
    {
        PlaybackView const p = player.playback();
        EXPECT_EQ(p.file_name, "smoke.ubreplay");
        EXPECT_EQ(p.start_ns, start);
        EXPECT_EQ(p.end_ns, end);
        EXPECT_EQ(p.percent, 100);
        EXPECT_FALSE(p.paused);
    }
    expectWorldMatchesReader(*player.views.readShared(), &check);

    // Pause holds the position.
    player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return p.paused; }));
    std::int64_t const held = player.playback().position_ns;
    std::this_thread::sleep_for(200ms);
    EXPECT_EQ(player.playback().position_ns, held);
    EXPECT_TRUE(player.playback().paused);

    // Jump to the end keeps the pause.
    player.send(PlaybackCommandKind::k_jump_to, end);
    ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.position_ns == end; }));
    EXPECT_TRUE(player.playback().paused);
    expectWorldMatchesReader(*player.views.readShared(), &check);

    // Slower until the speed is negative: from 100 that is 100 / k_speed_step_percent presses.
    for (int i = 0; i < 100 / replay::k_speed_step_percent; ++i) {
        int const before = player.playback().percent;
        player.send(PlaybackCommandKind::k_slower);
        ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.percent < before; }));
    }
    EXPECT_LT(player.playback().percent, 0);
    EXPECT_EQ(player.playback().position_ns, end);

    // Unpaused at the end with a negative speed, it runs backward.
    player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(
        player.waitFor([&](PlaybackView const& p) { return !p.paused && p.position_ns < end; }));
    std::int64_t const first = player.playback().position_ns;
    ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.position_ns < first; }));
    expectWorldMatchesReader(*player.views.readShared(), &check);

    thread.request_stop();
}

}  // namespace
}  // namespace unbound
