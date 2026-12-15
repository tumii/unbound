/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/recording_session.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_sightings.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// recording_session.hpp: replayFileName and RecordingSession's file lifecycle (wanted, start,
// stop, map roll, naming collisions, directory creation, flush) and ring save.
namespace unbound::replay {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_now = 1'700'000'000;

// A fresh scratch directory per test (not created: the session creates it).
fs::path scratch() {
    ::testing::TestInfo const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    fs::path const dir = fs::path(::testing::TempDir()) / "recording_session_test" / info->name();
    fs::remove_all(dir);
    return dir;
}

std::vector<fs::path> filesIn(fs::path const& dir) {
    std::vector<fs::path> out;
    if (!fs::exists(dir)) return out;
    for (fs::directory_entry const& e : fs::directory_iterator(dir)) out.push_back(e.path());
    return out;
}

DecodedReplay readReplay(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return decodeReplay(bytes);
}

WorldState worldAt(std::int64_t n) {
    WorldState w;
    w.agents = {makeAgent(static_cast<double>(n % 1000), 5000.0, 7)};
    return w;
}

void serverTicks(RecordingSession& session, std::int64_t count) {
    for (std::int64_t n = 0; n < count; ++n) session.serverTick(worldAt(n), nullptr, {});
}

Settings settingsIn(fs::path const& dir, bool record_on_start = false, bool ring = false) {
    Settings s;
    s.directory = dir;
    s.record_on_start = record_on_start;
    s.ring = ring;
    return s;
}

// The agent id of a k_viewer payload (a little-endian u64).
std::uint64_t viewerId(Record const& r) {
    std::uint64_t id = 0;
    for (std::size_t i = 0; i < r.payload.size() && i < 8; ++i) {
        id |= static_cast<std::uint64_t>(r.payload[i]) << (8 * i);
    }
    return id;
}

// The viewer each k_world_key's keyframe group names (records at the key's time after it), in
// key order; nullopt for a group without a k_viewer.
std::vector<std::optional<std::uint64_t>> groupViewers(DecodedReplay const& file) {
    std::vector<std::optional<std::uint64_t>> out;
    for (std::size_t i = 0; i < file.records.size(); ++i) {
        if (file.records[i].kind != RecordKind::k_world_key) continue;
        std::optional<std::uint64_t> viewer;
        for (std::size_t j = i + 1;
             j < file.records.size() && file.records[j].time == file.records[i].time; ++j) {
            if (file.records[j].kind == RecordKind::k_world_key) break;
            if (file.records[j].kind == RecordKind::k_viewer) viewer = viewerId(file.records[j]);
        }
        out.push_back(viewer);
    }
    return out;
}

// --- replayFileName -----------------------------------------------------------------------------

TEST(ReplayFileNameTest, TheEpochIsFormattedInUtc) {
    EXPECT_EQ(replayFileName(Header{Role::k_server, Fidelity::k_low, "cave", 0}, false),
              "19700101-000000-cave-server-low.replay.ubd");
}

TEST(ReplayFileNameTest, AKnownSecondIsFormattedInUtc) {
    // 1700000000 s after the epoch is 20231114-221320 UTC.
    EXPECT_EQ(replayFileName(Header{Role::k_client, Fidelity::k_high, "cave", k_now}, false),
              "20231114-221320-cave-client-high.replay.ubd");
}

TEST(ReplayFileNameTest, DisallowedStemBytesBecomeUnderscores) {
    EXPECT_EQ(replayFileName(Header{Role::k_server, Fidelity::k_low, "a b/c.d-_Z9", 0}, false),
              "19700101-000000-a_b_c_d-_Z9-server-low.replay.ubd");
}

TEST(ReplayFileNameTest, AnEmptyStemBecomesMap) {
    EXPECT_EQ(replayFileName(Header{Role::k_server, Fidelity::k_low, "", 0}, false),
              "19700101-000000-map-server-low.replay.ubd");
}

TEST(ReplayFileNameTest, RingSavesAndOnlyThemCarryTheRingSuffix) {
    Header const h{Role::k_server, Fidelity::k_high, "cave", 0};
    EXPECT_EQ(replayFileName(h, true), "19700101-000000-cave-server-high-ring.replay.ubd");
    EXPECT_EQ(replayFileName(h, false), "19700101-000000-cave-server-high.replay.ubd");
}

bool endsWith(std::string const& s, std::string_view suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

TEST(ReplayFileNameTest, EveryRoleFidelityAndRingNameEndsInTheReplaySuffix) {
    for (Role const role : {Role::k_server, Role::k_client}) {
        for (Fidelity const fidelity : {Fidelity::k_low, Fidelity::k_high}) {
            for (bool const ring : {false, true}) {
                std::string const name =
                    replayFileName(Header{role, fidelity, "cave", k_now}, ring);
                EXPECT_TRUE(endsWith(name, k_replay_file_suffix)) << name;
                EXPECT_FALSE(endsWith(name, ".ubreplay")) << name;
                std::string const tail = "-cave-" + std::string(roleName(role)) + "-" +
                                         std::string(fidelityName(fidelity)) +
                                         (ring ? "-ring" : "") + std::string(k_replay_file_suffix);
                EXPECT_TRUE(endsWith(name, tail)) << name;
            }
        }
    }
}

// --- RecordingSession: lifecycle ----------------------------------------------------------------

TEST(RecordingSessionTest, EachSessionReportsItsOwnNonZeroIdThatSavesDoNotChange) {
    fs::path const dir = scratch();
    RecordingSession first(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    RecordingSession second(Role::k_server, settingsIn(dir));
    std::uint64_t const id = first.status().session;
    EXPECT_NE(id, 0u);
    EXPECT_NE(second.status().session, 0u);
    EXPECT_NE(second.status().session, id);
    first.beginMap("cave", k_now);
    serverTicks(first, 2);
    ASSERT_TRUE(first.stop().has_value());
    EXPECT_EQ(first.status().session, id);
}

TEST(RecordingSessionTest, NothingIsWrittenBeforeBeginMap) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    serverTicks(session, 3);
    EXPECT_TRUE(filesIn(dir).empty());
    EXPECT_FALSE(session.status().recording.has_value());
}

TEST(RecordingSessionTest, NothingIsWrittenWhileNotWanted) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 3);
    EXPECT_TRUE(filesIn(dir).empty());
    EXPECT_FALSE(session.status().recording.has_value());
    EXPECT_FALSE(session.stop().has_value());
}

TEST(RecordingSessionTest, RecordOnStartOpensOneFileAndStopSavesIt) {
    fs::path const dir = scratch();
    Settings settings = settingsIn(dir, /*record_on_start=*/true);
    settings.fidelity = Fidelity::k_high;
    RecordingSession session(Role::k_server, settings);
    session.beginMap("cave", k_now);
    ASSERT_EQ(filesIn(dir).size(), 1u);
    EXPECT_EQ(session.status().recording, Fidelity::k_high);
    std::uint32_t const saves = session.status().saves;
    serverTicks(session, 3);

    std::optional<std::string> const name = session.stop();
    ASSERT_TRUE(name.has_value());
    EXPECT_EQ(fs::path(filesIn(dir).at(0)).filename().string(), *name);
    EXPECT_EQ(session.status().saves, saves + 1);
    EXPECT_EQ(session.status().last_saved, *name);
    EXPECT_FALSE(session.status().recording.has_value());

    DecodedReplay const file = readReplay(dir / *name);
    EXPECT_EQ(file.header.role, Role::k_server);
    EXPECT_EQ(file.header.fidelity, Fidelity::k_high);
    EXPECT_EQ(file.header.map_stem, "cave");
    EXPECT_EQ(file.header.started_unix_s, k_now);
    EXPECT_FALSE(file.truncated);
    ASSERT_FALSE(file.records.empty());
    EXPECT_EQ(file.records.front().kind, RecordKind::k_world_key);

    EXPECT_FALSE(session.stop().has_value());
    EXPECT_EQ(session.status().saves, saves + 1);
}

TEST(RecordingSessionTest, StartWhileRecordingReturnsTheOpenFile) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    std::string const first = session.start(std::nullopt, k_now);
    std::string const again = session.start(Fidelity::k_high, k_now + 5);
    EXPECT_EQ(again, first);
    EXPECT_EQ(filesIn(dir).size(), 1u);
    EXPECT_EQ(session.status().recording, Fidelity::k_low);
}

TEST(RecordingSessionTest, StartWithAFidelityOverridesTheSettings) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));  // settings: low
    session.beginMap("cave", k_now);
    std::string const name = session.start(Fidelity::k_high, k_now);
    EXPECT_EQ(session.status().recording, Fidelity::k_high);
    ASSERT_EQ(session.stop(), name);
    EXPECT_EQ(readReplay(dir / name).header.fidelity, Fidelity::k_high);
}

TEST(RecordingSessionTest, BeginMapWithTheSameStemChangesNothing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    session.beginMap("cave", k_now + 10);
    EXPECT_EQ(filesIn(dir).size(), 1u);
    EXPECT_TRUE(session.status().recording.has_value());
}

TEST(RecordingSessionTest, BeginMapWithANewStemRollsToASecondFile) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, 2);
    std::uint32_t const saves = session.status().saves;
    session.beginMap("testbed", k_now + 1);
    EXPECT_EQ(session.status().saves, saves) << "a map roll is not a save";
    EXPECT_EQ(filesIn(dir).size(), 2u);
    std::optional<std::string> const second = session.stop();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(readReplay(dir / *second).header.map_stem, "testbed");
    for (fs::path const& p : filesIn(dir)) {
        if (p.filename() != *second) EXPECT_EQ(readReplay(p).header.map_stem, "cave");
    }
}

TEST(RecordingSessionTest, BeginMapWithANewStemWhileNotWantedOpensNothing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    session.beginMap("testbed", k_now);
    EXPECT_TRUE(filesIn(dir).empty());
}

TEST(RecordingSessionTest, TwoFilesInTheSameSecondGetDistinctNames) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    std::string const first = session.start(std::nullopt, k_now);
    ASSERT_EQ(session.stop(), first);
    std::string const second = session.start(std::nullopt, k_now);
    EXPECT_NE(second, first);
    EXPECT_EQ(first, replayFileName(Header{Role::k_server, Fidelity::k_low, "cave", k_now}, false));
    EXPECT_EQ(second, "20231114-221320-cave-server-low-2.replay.ubd");
    EXPECT_EQ(filesIn(dir).size(), 2u);
}

TEST(RecordingSessionTest, ACollidingNameGetsDashTwoBeforeTheReplaySuffix) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    std::string const first = session.start(std::nullopt, k_now);
    ASSERT_EQ(session.stop(), first);
    std::string const second = session.start(std::nullopt, k_now);
    std::string const name =
        replayFileName(Header{Role::k_server, Fidelity::k_low, "cave", k_now}, false);
    ASSERT_TRUE(endsWith(name, k_replay_file_suffix));
    std::string const base = name.substr(0, name.size() - k_replay_file_suffix.size());
    EXPECT_EQ(first, name);
    EXPECT_EQ(second, base + "-2" + std::string(k_replay_file_suffix));
    EXPECT_TRUE(fs::exists(dir / first));
    EXPECT_TRUE(fs::exists(dir / second));
}

TEST(RecordingSessionTest, ANestedMissingDirectoryIsCreated) {
    fs::path const dir = scratch() / "a" / "b";
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    std::string const name = session.start(std::nullopt, k_now);
    EXPECT_TRUE(fs::exists(dir / name));
}

TEST(RecordingSessionTest, AnUnwritableDirectoryThrowsAndLeavesItIdle) {
    fs::path const base = scratch();
    fs::create_directories(base);
    fs::path const blocker = base / "blocker";
    std::ofstream(blocker) << "a file, not a directory";
    RecordingSession session(Role::k_server, settingsIn(blocker / "sub"));
    session.beginMap("cave", k_now);
    EXPECT_THROW((void)session.start(std::nullopt, k_now), std::runtime_error);
    EXPECT_FALSE(session.status().recording.has_value());
}

TEST(RecordingSessionTest, AnUnwritableDirectoryOnRecordOnStartThrowsFromBeginMap) {
    fs::path const base = scratch();
    fs::create_directories(base);
    fs::path const blocker = base / "blocker";
    std::ofstream(blocker) << "a file, not a directory";
    RecordingSession session(Role::k_server, settingsIn(blocker / "sub", true));
    EXPECT_THROW(session.beginMap("cave", k_now), std::runtime_error);
    EXPECT_FALSE(session.status().recording.has_value());
}

// --- RecordingSession: flush and ring -----------------------------------------------------------

TEST(RecordingSessionTest, AnOpenFileIsFlushedWithinTheFlushPeriod) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, k_flush_period_ticks);
    std::vector<fs::path> const files = filesIn(dir);
    ASSERT_EQ(files.size(), 1u);
    DecodedReplay const file = readReplay(files[0]);  // still open
    bool has_key = false;
    for (Record const& r : file.records) has_key |= r.kind == RecordKind::k_world_key;
    EXPECT_TRUE(has_key);
}

TEST(RecordingSessionTest, SaveRingThrowsWhenTheRingIsOff) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 5);
    EXPECT_THROW((void)session.saveRing(k_now), std::runtime_error);
    EXPECT_TRUE(filesIn(dir).empty());
}

TEST(RecordingSessionTest, SaveRingThrowsOnAnEmptyRing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, false, /*ring=*/true));
    session.beginMap("cave", k_now);
    EXPECT_THROW((void)session.saveRing(k_now), std::runtime_error);
}

TEST(RecordingSessionTest, SaveRingWritesTheLastSpanStartingAtAWorldKey) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, false, /*ring=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, k_ring_span_ticks + k_keyframe_period_ticks + 7);
    std::uint32_t const saves = session.status().saves;
    std::string const name = session.saveRing(k_now + 70);
    EXPECT_EQ(session.status().saves, saves + 1);
    EXPECT_EQ(session.status().last_saved, name);
    EXPECT_EQ(name, replayFileName(Header{Role::k_server, Fidelity::k_high, "cave", k_now + 70},
                                   /*ring_save=*/true));

    DecodedReplay const file = readReplay(dir / name);
    EXPECT_FALSE(file.truncated);
    EXPECT_EQ(file.header.fidelity, Fidelity::k_high);
    EXPECT_EQ(file.header.role, Role::k_server);
    EXPECT_EQ(file.header.map_stem, "cave");
    ASSERT_FALSE(file.records.empty());
    EXPECT_EQ(file.records.front().kind, RecordKind::k_world_key);
    std::int64_t const span_ns =
        toNanos(file.records.back().time) - toNanos(file.records.front().time);
    EXPECT_GE(span_ns, k_ring_span_ticks * k_physics_tick_ns);
    EXPECT_LT(span_ns, (k_ring_span_ticks + k_keyframe_period_ticks) * k_physics_tick_ns);

    // The ring keeps its records: a second save works too.
    EXPECT_NO_THROW((void)session.saveRing(k_now + 71));
}

TEST(RecordingSessionTest, ANewMapClearsTheRing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, false, /*ring=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, 5);
    session.beginMap("testbed", k_now);
    EXPECT_THROW((void)session.saveRing(k_now), std::runtime_error);
}

// --- RecordingSession: client role --------------------------------------------------------------

TEST(RecordingSessionTest, AClientRecordingHoldsPresentedWorldsAndTheViewer) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_client, settingsIn(dir, /*record_on_start=*/true));
    session.clientViewer(7);
    session.beginMap("cave", k_now);
    for (std::int64_t n = 0; n < 3; ++n) {
        if (n > 0) session.clientTick();
        session.clientWorld(worldAt(n));
    }
    std::optional<std::string> const name = session.stop();
    ASSERT_TRUE(name.has_value());
    DecodedReplay const file = readReplay(dir / *name);
    EXPECT_EQ(file.header.role, Role::k_client);
    ASSERT_FALSE(file.records.empty());
    EXPECT_EQ(file.records.front().kind, RecordKind::k_world_key);
    bool has_viewer = false;
    for (Record const& r : file.records) has_viewer |= r.kind == RecordKind::k_viewer;
    EXPECT_TRUE(has_viewer);
}

TEST(RecordingSessionTest, AClearedClientViewerLeavesLaterKeyframeGroupsWithoutAViewer) {
    fs::path const dir = scratch();
    Settings settings = settingsIn(dir, /*record_on_start=*/true);
    settings.fidelity = Fidelity::k_high;
    RecordingSession session(Role::k_client, settings);
    session.beginMap("cave", k_now);
    session.clientViewer(7);
    session.clientWorld(worldAt(0));
    session.clearClientViewer();
    for (std::int64_t n = 1; n <= k_keyframe_period_ticks; ++n) {
        session.clientTick();
        session.clientWorld(worldAt(n));
    }
    std::optional<std::string> const name = session.stop();
    ASSERT_TRUE(name.has_value());
    DecodedReplay const file = readReplay(dir / *name);
    std::size_t viewer_records = 0;
    for (Record const& r : file.records) {
        if (r.kind != RecordKind::k_viewer) continue;
        ++viewer_records;
        EXPECT_EQ(viewerId(r), 7u);
        EXPECT_NE(viewerId(r), k_unspawned_agent_id);
    }
    EXPECT_GE(viewer_records, 1u) << "clientViewer writes a viewer record";
    std::vector<std::optional<std::uint64_t>> const viewers = groupViewers(file);
    ASSERT_GE(viewers.size(), 2u) << "the run spans a second keyframe";
    EXPECT_FALSE(viewers.back().has_value()) << "cleared: the group names no viewer";
}

TEST(RecordingSessionTest, AClearedClientViewerTakesEffectAtTheNextWorldNotTheNextPeriodicKey) {
    fs::path const dir = scratch();
    Settings settings = settingsIn(dir, /*record_on_start=*/true);
    settings.fidelity = Fidelity::k_high;
    RecordingSession session(Role::k_client, settings);
    session.beginMap("cave", k_now);
    session.clientViewer(7);
    session.clientWorld(worldAt(0));
    for (std::int64_t n = 1; n <= 3; ++n) {
        session.clientTick();
        session.clientWorld(worldAt(n));
    }
    session.clearClientViewer();
    for (std::int64_t n = 4; n <= 6; ++n) {
        session.clientTick();
        session.clientWorld(worldAt(n));
    }
    std::optional<std::string> const name = session.stop();
    ASSERT_TRUE(name.has_value());
    ReplayReader reader(readReplay(dir / *name));
    NanosecondI64 const before_clear = (3 * k_physics_tick_ns) * ns;
    NanosecondI64 const after_clear = (4 * k_physics_tick_ns) * ns;
    EXPECT_EQ(reader.viewerAt(before_clear), std::optional<std::uint64_t>(7));
    EXPECT_FALSE(reader.viewerAt(after_clear).has_value());
    EXPECT_FALSE(reader.viewerAt(reader.end()).has_value());
}

TEST(RecordingSessionTest, AClientMessageBeforeTheFirstClientTickIsRecordedAtTimeZero) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_client, settingsIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    session.clientMessage(encodeChatLine(ChatLine{7, ChatScope::k_all, "connecting"}));
    session.clientTick();
    session.clientWorld(worldAt(1));
    std::optional<std::string> const name = session.stop();
    ASSERT_TRUE(name.has_value());
    DecodedReplay const file = readReplay(dir / *name);
    bool found = false;
    for (Record const& r : file.records) {
        if (r.kind != RecordKind::k_message || r.payload.empty() ||
            messageType(r.payload) != MessageType::k_chat_line) {
            continue;
        }
        found = true;
        EXPECT_EQ(toNanos(r.time), 0);
    }
    EXPECT_TRUE(found);
}

TEST(RecordingSessionTest, AServerViewerFollowsEveryWorldKeyUntilCleared) {
    fs::path const dir = scratch();
    Settings settings = settingsIn(dir, /*record_on_start=*/true);
    settings.fidelity = Fidelity::k_high;
    RecordingSession session(Role::k_server, settings);
    session.setServerViewer(42);
    session.beginMap("cave", k_now);
    serverTicks(session, k_keyframe_period_ticks + 1);
    std::optional<std::string> const first = session.stop();
    ASSERT_TRUE(first.has_value());
    std::vector<std::optional<std::uint64_t>> const viewers =
        groupViewers(readReplay(dir / *first));
    ASSERT_GE(viewers.size(), 2u);
    for (std::optional<std::uint64_t> const& v : viewers)
        EXPECT_EQ(v, std::optional<std::uint64_t>(42));

    session.setServerViewer(std::nullopt);
    std::string const second = session.start(std::nullopt, k_now + 1);
    serverTicks(session, 3);
    ASSERT_EQ(session.stop(), second);
    for (Record const& r : readReplay(dir / second).records)
        EXPECT_NE(r.kind, RecordKind::k_viewer);
}

TEST(RecordingSessionTest, AClientRingSaveIsAClientFileStartingAtAWorldKey) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_client, settingsIn(dir, false, /*ring=*/true));
    session.beginMap("cave", k_now);
    for (std::int64_t n = 0; n < 10; ++n) {
        if (n > 0) session.clientTick();
        session.clientWorld(worldAt(n));
    }
    std::string const name = session.saveRing(k_now + 3);
    EXPECT_EQ(name, replayFileName(Header{Role::k_client, Fidelity::k_high, "cave", k_now + 3},
                                   /*ring_save=*/true));
    DecodedReplay const file = readReplay(dir / name);
    EXPECT_EQ(file.header.role, Role::k_client);
    EXPECT_EQ(file.header.fidelity, Fidelity::k_high);
    ASSERT_FALSE(file.records.empty());
    EXPECT_EQ(file.records.front().kind, RecordKind::k_world_key);
}

// --- RecordingSession: live buffer -----------------------------------------

Settings liveIn(fs::path const& dir, bool record_on_start = false, bool ring = false) {
    Settings s = settingsIn(dir, record_on_start, ring);
    s.live_buffer = true;
    return s;
}

TEST(RecordingSessionLiveTest, OffHasNoLiveReader) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, k_keyframe_period_ticks + 2);
    EXPECT_EQ(session.liveReader(), nullptr);
    EXPECT_QUANTITY_EQ(NanosecondI64{0 * ns}, session.liveHead());
}

TEST(RecordingSessionLiveTest, OnHasAReaderOnceAWorldIsRecordedWhoseEndFollowsTheFeeds) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    EXPECT_EQ(session.liveReader(), nullptr);
    session.beginMap("cave", k_now);
    EXPECT_EQ(session.liveReader(), nullptr) << "no world fed yet";
    serverTicks(session, 1);
    ASSERT_NE(session.liveReader(), nullptr);
    ReplayReader const& reader = *session.liveReader();
    EXPECT_TRUE(reader.hasWorld());
    EXPECT_EQ(reader.header().role, Role::k_server);
    EXPECT_EQ(reader.header().fidelity, Fidelity::k_low);
    EXPECT_EQ(reader.header().map_stem, "cave");
    EXPECT_EQ(reader.header().started_unix_s, k_now);
    NanosecondI64 const first_end = reader.end();
    serverTicks(session, 3 * k_keyframe_period_ticks);
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_GT(session.liveReader()->end(), first_end);
    EXPECT_GE(session.liveHead(), session.liveReader()->end());
    EXPECT_TRUE(filesIn(dir).empty()) << "the live buffer is never written to disk";
}

TEST(RecordingSessionLiveTest, TheLiveHeadAdvancesWithEveryTick) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2);
    NanosecondI64 const before = session.liveHead();
    serverTicks(session, 1);
    EXPECT_GT(session.liveHead(), before);
}

TEST(RecordingSessionLiveTest, TheLiveReaderRebuildsTheFedWorlds) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2 * k_keyframe_period_ticks);
    ReplayReader* reader = session.liveReader();
    ASSERT_NE(reader, nullptr);
    WorldState const first = reader->worldAt(reader->start());
    ASSERT_EQ(first.agents.size(), 1u);
    EXPECT_EQ(first.agents[0].spawn.agent_id, worldAt(0).agents[0].spawn.agent_id);
}

TEST(RecordingSessionLiveTest, ANewStemClearsTheBufferAndTheSameStemKeepsIt) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2 * k_keyframe_period_ticks);
    NanosecondI64 const head = session.liveHead();
    session.beginMap("cave", k_now + 5);
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_QUANTITY_EQ(head, session.liveHead());

    session.beginMap("testbed", k_now + 10);
    EXPECT_EQ(session.liveReader(), nullptr);
    EXPECT_LT(session.liveHead(), head);
    serverTicks(session, 1);
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveReader()->header().map_stem, "testbed");
    EXPECT_EQ(session.liveReader()->header().started_unix_s, k_now + 10);
    EXPECT_LT(session.liveReader()->end(), head) << "the timeline restarts";
}

TEST(RecordingSessionLiveTest, ClearLiveEmptiesTheBufferAndTheNextFeedsRestartIt) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_client, liveIn(dir));
    session.beginMap("cave", k_now);
    for (std::int64_t n = 0; n < 2 * k_keyframe_period_ticks; ++n) {
        if (n > 0) session.clientTick();
        session.clientWorld(worldAt(n));
    }
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveReader()->header().role, Role::k_client);
    NanosecondI64 const head = session.liveHead();
    session.clearLive();
    EXPECT_EQ(session.liveReader(), nullptr);
    // A fresh client-role live recorder has begun its first tick: a world is valid right away.
    session.clientWorld(worldAt(0));
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_LT(session.liveReader()->end(), head);
    EXPECT_EQ(session.liveReader()->header().map_stem, "cave");
}

TEST(RecordingSessionLiveTest, ClearLiveWhenOffDoesNothing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2);
    session.clearLive();
    EXPECT_EQ(session.liveReader(), nullptr);
}

// --- RecordingSession: live round sightings -----------------------------------------------------

constexpr std::uint64_t k_late_round = 41;

// worldAt(n) at tick n, holding k_late_round spawned two ticks earlier.
WorldState worldWithLateRound(std::int64_t n) {
    WorldState w = worldAt(n);
    w.tick = tickFromNanos(n * k_physics_tick_ns);
    ProjectileState p;
    p.spawn.id = k_late_round;
    p.spawn.spawn_timestamp = tickFromNanos((n - 2) * k_physics_tick_ns);
    p.live.position = Vec3Point<ExactLength>{1000 * mm, 2000 * mm, 3000 * mm};
    p.live.prev_position = p.live.position;
    w.projectiles.push_back(p);
    return w;
}

TEST(RecordingSessionLiveSightingsTest, AServerTickWorldsLateRoundIsSightedUntilClearLive) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2);
    EXPECT_FALSE(session.liveSightings().find(k_late_round).has_value());
    session.serverTick(worldWithLateRound(10), nullptr, {});
    std::optional<RoundSighting> const s = session.liveSightings().find(k_late_round);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->tick, tickFromNanos(10 * k_physics_tick_ns));
    EXPECT_QUANTITY_EQ(1000 * mm, s->position.x);
    EXPECT_QUANTITY_EQ(2000 * mm, s->position.y);
    EXPECT_QUANTITY_EQ(3000 * mm, s->position.z);
    session.clearLive();
    EXPECT_FALSE(session.liveSightings().find(k_late_round).has_value());
}

TEST(RecordingSessionLiveSightingsTest, AClientWorldsLateRoundIsSightedUntilClearLive) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_client, liveIn(dir));
    session.beginMap("cave", k_now);
    session.clientWorld(worldAt(0));
    session.clientTick();
    session.clientWorld(worldWithLateRound(10));
    std::optional<RoundSighting> const s = session.liveSightings().find(k_late_round);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->tick, tickFromNanos(10 * k_physics_tick_ns));
    EXPECT_QUANTITY_EQ(1000 * mm, s->position.x);
    session.clearLive();
    EXPECT_FALSE(session.liveSightings().find(k_late_round).has_value());
}

TEST(RecordingSessionLiveSightingsTest, ANewStemClearsThem) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    session.beginMap("cave", k_now);
    session.serverTick(worldWithLateRound(10), nullptr, {});
    ASSERT_TRUE(session.liveSightings().find(k_late_round).has_value());
    session.beginMap("testbed", k_now + 10);
    EXPECT_FALSE(session.liveSightings().find(k_late_round).has_value());
}

TEST(RecordingSessionLiveSightingsTest, WithTheLiveBufferOffNothingIsEverSighted) {
    fs::path const dir = scratch();
    RecordingSession server(Role::k_server, settingsIn(dir));
    server.beginMap("cave", k_now);
    server.serverTick(worldWithLateRound(10), nullptr, {});
    EXPECT_FALSE(server.liveSightings().find(k_late_round).has_value());

    RecordingSession client(Role::k_client, settingsIn(dir));
    client.beginMap("cave", k_now);
    client.clientWorld(worldWithLateRound(10));
    EXPECT_FALSE(client.liveSightings().find(k_late_round).has_value());
}

// --- RecordingSession: restartMap and liveClears ------------------------------------------------

// A path whose directory cannot be created: a regular file sits where a parent should be.
fs::path blockedDirectory(fs::path const& base) {
    fs::create_directories(base);
    fs::path const blocker = base / "blocker";
    std::ofstream(blocker) << "a file, not a directory";
    return blocker / "sub";
}

TEST(RecordingSessionRestartTest, BeforeAnyMapItIsBeginMap) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir, /*record_on_start=*/true));
    session.restartMap("cave", k_now);
    EXPECT_EQ(session.liveClears(), 0u) << "the first map counts no clear";
    EXPECT_EQ(filesIn(dir).size(), 1u);
    EXPECT_TRUE(session.status().recording.has_value());
    serverTicks(session, 1);
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveReader()->header().map_stem, "cave");
    EXPECT_EQ(session.liveReader()->header().started_unix_s, k_now);
    // The stem is set: beginMap with it again changes nothing.
    session.beginMap("cave", k_now + 1);
    EXPECT_EQ(filesIn(dir).size(), 1u);
    EXPECT_EQ(session.liveClears(), 0u);
}

TEST(RecordingSessionRestartTest, TheSameStemEmptiesTheLiveBufferAndCountsOneClear) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2 * k_keyframe_period_ticks);
    NanosecondI64 const head = session.liveHead();
    std::uint64_t const clears = session.liveClears();

    session.restartMap("cave", k_now + 5);

    EXPECT_EQ(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveClears(), clears + 1);
    serverTicks(session, 1);
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveReader()->header().map_stem, "cave");
    EXPECT_EQ(session.liveReader()->header().started_unix_s, k_now + 5);
    EXPECT_LT(session.liveReader()->end(), head) << "the timeline restarts";
}

TEST(RecordingSessionRestartTest, TheSameStemEmptiesTheRing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, false, /*ring=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, 5);
    session.restartMap("cave", k_now);
    EXPECT_THROW((void)session.saveRing(k_now), std::runtime_error);
}

TEST(RecordingSessionRestartTest, TheSameStemWhileRecordingClosesTheFileAndOpensANewOne) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, 3);
    std::uint32_t const saves = session.status().saves;

    session.restartMap("cave", k_now + 1);

    EXPECT_EQ(session.status().saves, saves) << "a restart is not a save";
    EXPECT_TRUE(session.status().recording.has_value());
    ASSERT_EQ(filesIn(dir).size(), 2u);
    serverTicks(session, 2);
    std::optional<std::string> const second = session.stop();
    ASSERT_TRUE(second.has_value());
    DecodedReplay const fresh = readReplay(dir / *second);
    EXPECT_EQ(fresh.header.map_stem, "cave");
    EXPECT_EQ(fresh.header.started_unix_s, k_now + 1);
    for (fs::path const& p : filesIn(dir)) {
        if (p.filename() == *second) continue;
        DecodedReplay const old = readReplay(p);
        EXPECT_EQ(old.header.started_unix_s, k_now);
        EXPECT_FALSE(old.truncated) << "the old file is closed";
        ASSERT_FALSE(old.records.empty());
        EXPECT_EQ(old.records.front().kind, RecordKind::k_world_key);
    }
}

TEST(RecordingSessionRestartTest, TheSameStemWhileNotWantedOpensNothing) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.beginMap("cave", k_now);
    serverTicks(session, 2);
    session.restartMap("cave", k_now);
    EXPECT_TRUE(filesIn(dir).empty());
    EXPECT_FALSE(session.status().recording.has_value());
}

TEST(RecordingSessionRestartTest, ADifferentStemActsAsBeginMap) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    serverTicks(session, 2);
    std::uint32_t const saves = session.status().saves;
    std::uint64_t const clears = session.liveClears();

    session.restartMap("testbed", k_now + 1);

    EXPECT_EQ(session.status().saves, saves);
    EXPECT_EQ(filesIn(dir).size(), 2u);
    EXPECT_EQ(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveClears(), clears + 1);
    serverTicks(session, 1);
    ASSERT_NE(session.liveReader(), nullptr);
    EXPECT_EQ(session.liveReader()->header().map_stem, "testbed");
    std::optional<std::string> const second = session.stop();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(readReplay(dir / *second).header.map_stem, "testbed");
}

TEST(RecordingSessionRestartTest, WithTheLiveBufferOffNoClearIsCounted) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, settingsIn(dir));
    session.restartMap("cave", k_now);
    serverTicks(session, 2);
    session.restartMap("cave", k_now);
    session.clearLive();
    session.beginMap("testbed", k_now);
    session.restartMap("cave", k_now);
    EXPECT_EQ(session.liveClears(), 0u);
    EXPECT_EQ(session.liveReader(), nullptr);
}

TEST(RecordingSessionRestartTest, AnUncreatableFileBeforeAnyMapThrowsAndLeavesItNotWanted) {
    fs::path const dir = blockedDirectory(scratch());
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    EXPECT_THROW(session.restartMap("cave", k_now), std::runtime_error);
    EXPECT_FALSE(session.status().recording.has_value());
    serverTicks(session, 2);
    EXPECT_FALSE(session.status().recording.has_value()) << "no longer wanted";
}

TEST(RecordingSessionRestartTest, AnUncreatableFileOnTheSameStemThrowsAndLeavesItNotWanted) {
    fs::path const base = scratch();
    fs::path const dir = base / "replays";
    RecordingSession session(Role::k_server, settingsIn(dir, /*record_on_start=*/true));
    session.beginMap("cave", k_now);
    ASSERT_TRUE(session.status().recording.has_value());
    serverTicks(session, 2);
    // The directory becomes a regular file: the next file cannot be created there.
    fs::remove_all(dir);
    std::ofstream(dir) << "a file, not a directory";

    EXPECT_THROW(session.restartMap("cave", k_now + 1), std::runtime_error);
    EXPECT_FALSE(session.status().recording.has_value());
    EXPECT_FALSE(session.stop().has_value());
}

TEST(RecordingSessionLiveClearsTest, CountsEveryClearButNotTheFirstMapOrTheSameStemAgain) {
    fs::path const dir = scratch();
    RecordingSession session(Role::k_server, liveIn(dir));
    EXPECT_EQ(session.liveClears(), 0u);
    session.beginMap("cave", k_now);
    EXPECT_EQ(session.liveClears(), 0u) << "the first beginMap";
    serverTicks(session, 2);
    session.beginMap("cave", k_now + 1);
    EXPECT_EQ(session.liveClears(), 0u) << "beginMap with the same stem";
    session.clearLive();
    EXPECT_EQ(session.liveClears(), 1u) << "clearLive";
    session.beginMap("testbed", k_now + 2);
    EXPECT_EQ(session.liveClears(), 2u) << "beginMap with a new stem";
    session.restartMap("testbed", k_now + 3);
    EXPECT_EQ(session.liveClears(), 3u) << "restartMap after a map";
    session.clearLive();
    EXPECT_EQ(session.liveClears(), 4u) << "clearLive on an already empty buffer";
}

// Runs the same server feeds through a recording file and a ring, with or without the live
// buffer; returns the file's and the ring save's bytes.
std::pair<std::vector<Record>, std::vector<Record>> fileAndRing(bool live) {
    fs::path const dir = scratch() / (live ? "live" : "plain");
    Settings s = settingsIn(dir, /*record_on_start=*/true, /*ring=*/true);
    s.live_buffer = live;
    RecordingSession session(Role::k_server, s);
    session.setServerViewer(3);
    session.beginMap("cave", k_now);
    std::vector<std::vector<std::byte>> const chat{
        encodeChatLine(ChatLine{7, ChatScope::k_all, "x"})};
    for (std::int64_t n = 0; n < 3 * k_keyframe_period_ticks; ++n) {
        session.serverTick(worldAt(n), nullptr,
                           n % 5 == 0 ? std::span<std::vector<std::byte> const>(chat)
                                      : std::span<std::vector<std::byte> const>{});
    }
    std::string const ring = session.saveRing(k_now + 1);
    std::optional<std::string> const file = session.stop();
    EXPECT_TRUE(file.has_value());
    return {readReplay(dir / file.value_or("")).records, readReplay(dir / ring).records};
}

bool sameRecords(std::vector<Record> const& a, std::vector<Record> const& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].kind != b[i].kind || a[i].time != b[i].time || a[i].payload != b[i].payload) {
            return false;
        }
    }
    return true;
}

TEST(RecordingSessionLiveTest, TheLiveBufferLeavesTheFileAndTheRingUnchanged) {
    auto const [plain_file, plain_ring] = fileAndRing(false);
    auto const [live_file, live_ring] = fileAndRing(true);
    EXPECT_FALSE(plain_file.empty());
    EXPECT_TRUE(sameRecords(plain_file, live_file));
    EXPECT_TRUE(sameRecords(plain_ring, live_ring));
}

}  // namespace
}  // namespace unbound::replay
