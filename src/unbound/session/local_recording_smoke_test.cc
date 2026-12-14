/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/session/local_session.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/world.hpp"

// Local play records replays: runPhysicsThread with replay settings writes server-role files that
// decode, answers the replay keys and /record as server lines, and rolls a file per world.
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

// A fresh, empty directory under the test's temp dir, named after the running test.
std::filesystem::path freshDirectory() {
    ::testing::TestInfo const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) /
        (std::string("local_recording_") + info->test_suite_name() + "_" + info->name());
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::vector<std::filesystem::path> filesIn(std::filesystem::path const& dir) {
    std::vector<std::filesystem::path> out;
    if (!std::filesystem::exists(dir)) return out;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file()) out.push_back(entry.path());
    }
    return out;
}

bool startsWith(std::string const& text, std::string const& prefix) {
    return text.rfind(prefix, 0) == 0;
}

// Every buffer runPhysicsThread reads, and the thread itself once started.
struct LocalRig {
    GameMap map = makeFlatMap();
    PlayerState spawn =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SnapshotBuffer<ReplayRequest> replay_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    std::jthread physics;
    std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(20);

    void start(std::optional<replay::Settings> settings, int bots = 0, int simulated_ping_ms = 0) {
        physics = std::jthread(
            runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
            &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
            &sound_queue, &scene_queue, &map, std::string("maps/flat.map.ubd"), spawn, Slice{},
            PlayerIdentity{}, rulesFor(ModeKind::k_roam), /*ctf_overtime_min=*/0,
            /*respawn_delay_s=*/0.0, bots, /*bot_team=*/0, simulated_ping_ms,
            tutorial::TutorialChannels{}, nullptr, /*spawn_release_buffer=*/nullptr,
            /*profile=*/nullptr, /*voice_buffer=*/nullptr, /*poll_buffer=*/nullptr, &replay_buffer,
            std::move(settings));
    }

    // Stops and joins the thread (the recording closes with it).
    void stop() {
        physics.request_stop();
        if (physics.joinable()) physics.join();
    }

    template <typename Done>
    bool poll(Done const& done) {
        while (!done() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return done();
    }

    std::int64_t tickNow() { return toNanos(session_view_buffer.read().world_tick); }

    // Waits until `ticks` more world ticks have been published.
    bool waitTicks(std::int64_t ticks) {
        std::int64_t const from = tickNow();
        return poll([&] { return tickNow() >= from + ticks * 10'000'000; });
    }

    bool hasServerLine(auto const& matches) {
        std::shared_ptr<std::vector<ChatLineTag> const> const chat =
            session_view_buffer.read().chat;
        return chat != nullptr && std::ranges::any_of(*chat, [&](ChatLineTag const& line) {
                   return line.from_agent == k_server_chat_agent_id && matches(line.text);
               });
    }
    bool waitServerLine(std::string const& text) {
        return poll([&] { return hasServerLine([&](std::string const& t) { return t == text; }); });
    }
    bool waitServerLineStarting(std::string const& prefix) {
        return poll([&] {
            return hasServerLine([&](std::string const& t) { return startsWith(t, prefix); });
        });
    }

    bool spawnEgo() {
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(RespawnRequest{
            /*request_id=*/1, spawn, Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons},
            Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        return poll([&] { return session_view_buffer.read().local.has_body; });
    }
};

replay::DecodedReplay readReplay(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::transform(chars.begin(), chars.end(), bytes.begin(),
                   [](char c) { return static_cast<std::byte>(c); });
    return replay::decodeReplay(std::span<std::byte const>(bytes));
}

// record_on_start, bots and a spawned ego: the one file decodes with worlds, the ego as viewer
// and the convergent roster, stats and match state.
void expectARecordOnStartFileDecodes(int simulated_ping_ms) {
    std::filesystem::path const dir = freshDirectory();
    LocalRig rig;
    rig.start(replay::Settings{.record_on_start = true, .directory = dir}, /*bots=*/2,
              simulated_ping_ms);
    ASSERT_TRUE(rig.spawnEgo()) << "test setup: the ego never spawned";
    ASSERT_TRUE(rig.waitTicks(150)) << "the session never ticked";
    rig.stop();

    std::vector<std::filesystem::path> const files = filesIn(dir);
    ASSERT_EQ(files.size(), 1u);
    replay::ReplayReader reader(readReplay(files[0]));
    EXPECT_EQ(reader.header().role, replay::Role::k_server);
    ASSERT_TRUE(reader.hasWorld());
    EXPECT_LT(reader.start(), reader.end()) << "more than one world was recorded";
    EXPECT_FALSE(reader.worldAt(reader.end()).agents.empty());
    EXPECT_EQ(reader.viewerAt(reader.end()), std::optional<std::uint64_t>{k_ego_agent_id});

    std::vector<MessageType> types;
    for (std::vector<std::byte> const& dg : reader.convergentAt(reader.end())) {
        types.push_back(messageType(dg));
    }
    for (MessageType const type :
         {MessageType::k_roster, MessageType::k_stats, MessageType::k_match_state}) {
        EXPECT_NE(std::find(types.begin(), types.end(), type), types.end())
            << "convergent type " << static_cast<int>(type) << " missing";
    }
}

TEST(LocalRecordingSmokeTest, RecordOnStartWritesOneDecodableServerFile) {
    expectARecordOnStartFileDecodes(/*simulated_ping_ms=*/0);
}

TEST(LocalRecordingSmokeTest, RecordOnStartWritesOneDecodableServerFileUnderSimulatedPing) {
    expectARecordOnStartFileDecodes(/*simulated_ping_ms=*/60);
}

TEST(LocalRecordingSmokeTest, TwoTogglesWriteExactlyOneFileAndTheStatusShowsRecordingThenASave) {
    std::filesystem::path const dir = freshDirectory();
    LocalRig rig;
    rig.start(replay::Settings{.record_on_start = false, .directory = dir});
    ASSERT_TRUE(rig.waitTicks(5)) << "the session never ticked";
    EXPECT_FALSE(rig.session_view_buffer.read().replay_status.recording.has_value());
    EXPECT_TRUE(filesIn(dir).empty()) << "nothing is written before a toggle";

    rig.replay_buffer.publish(ReplayRequest{1, ReplayRequestKind::k_toggle_recording});
    bool const recording = rig.poll(
        [&] { return rig.session_view_buffer.read().replay_status.recording.has_value(); });
    EXPECT_TRUE(rig.waitServerLineStarting("recording to "));
    ASSERT_TRUE(rig.waitTicks(20));

    rig.replay_buffer.publish(ReplayRequest{2, ReplayRequestKind::k_toggle_recording});
    bool const saved = rig.poll([&] {
        replay::Status const status = rig.session_view_buffer.read().replay_status;
        return !status.recording.has_value() && status.saves >= 1;
    });
    EXPECT_TRUE(rig.waitServerLineStarting("saved "));
    replay::Status const status = rig.session_view_buffer.read().replay_status;
    rig.stop();

    EXPECT_TRUE(recording) << "the status never showed recording";
    EXPECT_TRUE(saved) << "the status never showed the save";
    EXPECT_EQ(status.saves, 1u);
    std::vector<std::filesystem::path> const files = filesIn(dir);
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files[0].filename().string(), status.last_saved);
}

TEST(LocalRecordingSmokeTest, RestartWhileRecordingOpensASecondFile) {
    std::filesystem::path const dir = freshDirectory();
    LocalRig rig;
    rig.start(replay::Settings{.record_on_start = true, .directory = dir});
    ASSERT_TRUE(rig.poll([&] { return filesIn(dir).size() == 1; })) << "no file at start";
    ASSERT_TRUE(rig.waitTicks(5));

    rig.chat_buffer.publish(ChatRequest{1, ChatScope::k_all, "/restart"});
    bool const second = rig.poll([&] { return filesIn(dir).size() == 2; });
    ASSERT_TRUE(rig.waitTicks(5));
    rig.stop();

    EXPECT_TRUE(second) << "/restart did not open a file for the new world";
    EXPECT_EQ(filesIn(dir).size(), 2u);
}

TEST(LocalRecordingSmokeTest, RecordStartAndStopCommandsGiveTheHostsLines) {
    std::filesystem::path const dir = freshDirectory();
    LocalRig rig;
    rig.start(replay::Settings{.record_on_start = false, .directory = dir});

    rig.chat_buffer.publish(ChatRequest{1, ChatScope::k_all, "/record start high"});
    EXPECT_TRUE(rig.waitServerLineStarting("recording to "));
    bool const high = rig.poll([&] {
        return rig.session_view_buffer.read().replay_status.recording ==
               std::optional{replay::Fidelity::k_high};
    });
    ASSERT_TRUE(rig.waitTicks(5));
    rig.chat_buffer.publish(ChatRequest{2, ChatScope::k_all, "/record stop"});
    EXPECT_TRUE(rig.waitServerLineStarting("saved "));
    rig.stop();

    EXPECT_TRUE(high) << "/record start high must record at high fidelity";
    EXPECT_EQ(filesIn(dir).size(), 1u);
}

TEST(LocalRecordingSmokeTest, SaveRingWithTheRingOnSavesAFile) {
    std::filesystem::path const dir = freshDirectory();
    LocalRig rig;
    rig.start(replay::Settings{.ring = true, .directory = dir});
    ASSERT_TRUE(rig.waitTicks(50)) << "the session never ticked";

    rig.replay_buffer.publish(ReplayRequest{1, ReplayRequestKind::k_save_ring});
    EXPECT_TRUE(rig.waitServerLineStarting("saved "));
    rig.stop();

    EXPECT_EQ(filesIn(dir).size(), 1u);
}

TEST(LocalRecordingSmokeTest, SaveRingWithTheRingOffIsAnsweredRingIsOff) {
    std::filesystem::path const dir = freshDirectory();
    LocalRig rig;
    rig.start(replay::Settings{.ring = false, .directory = dir});
    ASSERT_TRUE(rig.waitTicks(5)) << "the session never ticked";

    rig.replay_buffer.publish(ReplayRequest{1, ReplayRequestKind::k_save_ring});
    EXPECT_TRUE(rig.waitServerLine("replay ring is off"));
    rig.stop();

    EXPECT_TRUE(filesIn(dir).empty());
}

TEST(LocalRecordingSmokeTest, WithoutSettingsAKeyAndRecordStartAreAnsweredAndNothingRecords) {
    LocalRig rig;
    rig.start(std::nullopt);
    ASSERT_TRUE(rig.waitTicks(5)) << "the session never ticked";

    rig.replay_buffer.publish(ReplayRequest{1, ReplayRequestKind::k_toggle_recording});
    bool const key_answered = rig.waitServerLine("local play does not record");
    rig.chat_buffer.publish(ChatRequest{1, ChatScope::k_all, "/record start"});
    ASSERT_TRUE(rig.waitTicks(20));
    std::shared_ptr<std::vector<ChatLineTag> const> const chat =
        rig.session_view_buffer.read().chat;
    replay::Status const status = rig.session_view_buffer.read().replay_status;
    rig.stop();

    EXPECT_TRUE(key_answered) << "a replay key must be answered without settings";
    ASSERT_NE(chat, nullptr);
    EXPECT_EQ(std::ranges::count_if(*chat,
                                    [](ChatLineTag const& line) {
                                        return line.from_agent == k_server_chat_agent_id &&
                                               line.text == "local play does not record";
                                    }),
              2)
        << "the key and /record start each get the line";
    EXPECT_FALSE(status.recording.has_value());
    EXPECT_EQ(status.session, 0u) << "without settings the status is never set";
}

}  // namespace
}  // namespace unbound
