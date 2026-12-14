/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_replay.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/chat.hpp"

namespace unbound {
namespace {

// A fresh, empty directory under the test's temp dir, named after the running test.
std::filesystem::path freshDirectory() {
    ::testing::TestInfo const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) /
        (std::string("session_replay_") + info->test_suite_name() + "_" + info->name());
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

// The chat sanitizer's own promise for a returned line: no control bytes, bounded length.
void expectChatSafe(std::string const& line) {
    EXPECT_LE(line.size(), k_max_chat_text_bytes) << line;
    for (char const c : line) {
        auto const byte = static_cast<unsigned char>(c);
        EXPECT_FALSE(byte < 0x20 || byte == 0x7F) << "control byte in: " << line;
    }
}

bool startsWith(std::string const& line, std::string const& prefix) {
    return line.rfind(prefix, 0) == 0;
}

TEST(RunReplayRequestTest, ToggleWhenIdleStartsARecording) {
    replay::RecordingSession session(replay::Role::k_server,
                                     replay::Settings{.directory = freshDirectory()});
    session.beginMap("cave", 0);

    std::string const line = runReplayRequest(session, ReplayRequestKind::k_toggle_recording);

    EXPECT_TRUE(startsWith(line, "recording to ")) << line;
    EXPECT_TRUE(session.status().recording.has_value());
    expectChatSafe(line);
}

TEST(RunReplayRequestTest, ASecondToggleSavesAndStops) {
    replay::RecordingSession session(replay::Role::k_server,
                                     replay::Settings{.directory = freshDirectory()});
    session.beginMap("cave", 0);
    (void)runReplayRequest(session, ReplayRequestKind::k_toggle_recording);

    std::string const line = runReplayRequest(session, ReplayRequestKind::k_toggle_recording);

    EXPECT_TRUE(startsWith(line, "saved ")) << line;
    EXPECT_FALSE(session.status().recording.has_value());
    expectChatSafe(line);
}

TEST(RunReplayRequestTest, SaveRingWithTheRingOffReturnsTheSessionsOwnRefusalUnprefixed) {
    std::filesystem::path const dir = freshDirectory();
    std::string refusal;
    {
        replay::RecordingSession probe(replay::Role::k_server, replay::Settings{.directory = dir});
        probe.beginMap("cave", 0);
        try {
            (void)probe.saveRing(0);
        } catch (std::runtime_error const& e) {
            refusal = e.what();
        }
    }
    ASSERT_FALSE(refusal.empty()) << "saveRing with the ring off must refuse";

    replay::RecordingSession session(replay::Role::k_server, replay::Settings{.directory = dir});
    session.beginMap("cave", 0);

    std::string const line = runReplayRequest(session, ReplayRequestKind::k_save_ring);

    EXPECT_EQ(line, refusal);
    expectChatSafe(line);
}

std::size_t filesIn(std::filesystem::path const& dir) {
    std::size_t n = 0;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file()) ++n;
    }
    return n;
}

RecordCommand recordStart(std::optional<replay::Fidelity> fidelity) {
    return RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = fidelity};
}

RecordCommand const k_record_stop{.action = RecordCommand::Action::k_stop, .fidelity = {}};

TEST(RunRecordCommandTest, StartWhileIdleRecordsAtTheCommandsFidelity) {
    replay::RecordingSession session(
        replay::Role::k_server,
        replay::Settings{.fidelity = replay::Fidelity::k_low, .directory = freshDirectory()});
    session.beginMap("cave", 0);

    std::string const line = runRecordCommand(session, recordStart(replay::Fidelity::k_high));

    EXPECT_TRUE(startsWith(line, "recording to ")) << line;
    EXPECT_EQ(session.status().recording, std::optional{replay::Fidelity::k_high});
    expectChatSafe(line);
}

TEST(RunRecordCommandTest, StartWithoutAFidelityUsesTheConfiguredOne) {
    replay::RecordingSession session(
        replay::Role::k_server,
        replay::Settings{.fidelity = replay::Fidelity::k_high, .directory = freshDirectory()});
    session.beginMap("cave", 0);

    std::string const line = runRecordCommand(session, recordStart(std::nullopt));

    EXPECT_TRUE(startsWith(line, "recording to ")) << line;
    EXPECT_EQ(session.status().recording, std::optional{replay::Fidelity::k_high});
}

TEST(RunRecordCommandTest, StartWhileRecordingNamesTheOpenFileAndOpensNoOther) {
    std::filesystem::path const dir = freshDirectory();
    replay::RecordingSession session(replay::Role::k_server, replay::Settings{.directory = dir});
    session.beginMap("cave", 0);
    std::string const first = runRecordCommand(session, recordStart(std::nullopt));
    ASSERT_TRUE(startsWith(first, "recording to ")) << first;

    std::string const second = runRecordCommand(session, recordStart(std::nullopt));

    EXPECT_EQ(second, first);
    EXPECT_TRUE(session.status().recording.has_value());
    EXPECT_EQ(session.status().saves, 0u);
    EXPECT_EQ(filesIn(dir), 1u);
}

TEST(RunRecordCommandTest, StopWhileRecordingSavesTheFile) {
    replay::RecordingSession session(replay::Role::k_server,
                                     replay::Settings{.directory = freshDirectory()});
    session.beginMap("cave", 0);
    std::string const started = runRecordCommand(session, recordStart(std::nullopt));
    std::string const name = started.substr(std::string("recording to ").size());

    std::string const line = runRecordCommand(session, k_record_stop);

    EXPECT_EQ(line, "saved " + name);
    EXPECT_FALSE(session.status().recording.has_value());
    EXPECT_EQ(session.status().saves, 1u);
    EXPECT_EQ(session.status().last_saved, name);
    expectChatSafe(line);
}

TEST(RunRecordCommandTest, StopWhileIdleIsAnEmptyLine) {
    replay::RecordingSession session(replay::Role::k_server,
                                     replay::Settings{.directory = freshDirectory()});
    session.beginMap("cave", 0);

    EXPECT_EQ(runRecordCommand(session, k_record_stop), "");
    EXPECT_FALSE(session.status().recording.has_value());
    EXPECT_EQ(session.status().saves, 0u);
}

TEST(RunRecordCommandTest, AnUncreatableDirectoryIsAFailureLineAndNoRecording) {
    std::filesystem::path const dir = freshDirectory();
    std::filesystem::path const blocker = dir / "not_a_directory";
    std::ofstream(blocker) << "a file where the directory would go";
    replay::RecordingSession session(replay::Role::k_server,
                                     replay::Settings{.directory = blocker / "replays"});
    session.beginMap("cave", 0);

    std::string line;
    EXPECT_NO_THROW(line = runRecordCommand(session, recordStart(std::nullopt)));

    EXPECT_TRUE(startsWith(line, "recording failed: ")) << line;
    EXPECT_FALSE(session.status().recording.has_value());
    expectChatSafe(line);
}

TEST(ClientReplayKeyLineTest, AFailedRecordingStartIsAServerChatLine) {
    std::filesystem::path const dir = freshDirectory();
    std::filesystem::path const blocker = dir / "not_a_directory";
    std::ofstream(blocker) << "a file where the directory would go";
    replay::RecordingSession session(replay::Role::k_client,
                                     replay::Settings{.directory = blocker / "replays"});
    session.beginMap("cave", 0);

    ChatLine const line =
        clientReplayKeyLine(session, ReplayRequestKind::k_toggle_recording, /*map_begun=*/true);

    EXPECT_EQ(line.from_agent, k_server_chat_agent_id);
    EXPECT_EQ(line.scope, ChatScope::k_all);
    EXPECT_TRUE(startsWith(line.text, "recording failed: ")) << line.text;
    EXPECT_FALSE(session.status().recording.has_value());
    expectChatSafe(line.text);
}

TEST(ClientReplayKeyLineTest, ARingSaveRefusalIsAServerChatLine) {
    replay::RecordingSession session(replay::Role::k_client,
                                     replay::Settings{.directory = freshDirectory()});
    session.beginMap("cave", 0);

    ChatLine const line =
        clientReplayKeyLine(session, ReplayRequestKind::k_save_ring, /*map_begun=*/true);

    EXPECT_EQ(line.from_agent, k_server_chat_agent_id);
    EXPECT_FALSE(line.text.empty());
    EXPECT_EQ(session.status().saves, 0u);
}

TEST(ClientReplayKeyLineTest, BeforeAnyMapTheKeyIsAnsweredWithoutTouchingTheRecording) {
    replay::RecordingSession session(replay::Role::k_client,
                                     replay::Settings{.directory = freshDirectory()});

    ChatLine const line =
        clientReplayKeyLine(session, ReplayRequestKind::k_toggle_recording, /*map_begun=*/false);

    EXPECT_EQ(line.from_agent, k_server_chat_agent_id);
    EXPECT_EQ(line.text, "no map announced yet");
    EXPECT_FALSE(session.status().recording.has_value());
}

TEST(BeginReplayMapTest, AnUncreatableAutoRecordDirectoryDoesNotThrowAndDoesNotRecord) {
    std::filesystem::path const dir = freshDirectory();
    std::filesystem::path const blocker = dir / "not_a_directory";
    std::ofstream(blocker) << "a file where the directory would go";
    replay::RecordingSession session(
        replay::Role::k_server,
        replay::Settings{.record_on_start = true, .directory = blocker / "replays"});

    EXPECT_NO_THROW(beginReplayMap(session, "cave", "test"));

    EXPECT_FALSE(session.status().recording.has_value());
}

TEST(RestartReplayMapTest, AnUncreatableRecordingDirectoryDoesNotThrowAndDoesNotRecord) {
    std::filesystem::path const dir = freshDirectory();
    std::filesystem::path const blocker = dir / "not_a_directory";
    std::ofstream(blocker) << "a file where the directory would go";
    replay::RecordingSession session(
        replay::Role::k_server,
        replay::Settings{.record_on_start = true, .directory = blocker / "replays"});

    EXPECT_NO_THROW(restartReplayMap(session, "cave", "test"));

    EXPECT_FALSE(session.status().recording.has_value());
}

TEST(RestartReplayMapTest, TheSameStemRestartsTheRecording) {
    replay::Settings settings{.record_on_start = true, .directory = freshDirectory()};
    settings.live_buffer = true;
    replay::RecordingSession session(replay::Role::k_server, settings);
    beginReplayMap(session, "cave", "test");
    std::uint64_t const clears = session.liveClears();

    restartReplayMap(session, "cave", "test");

    EXPECT_EQ(session.liveClears(), clears + 1);
    EXPECT_TRUE(session.status().recording.has_value());
}

}  // namespace
}  // namespace unbound
