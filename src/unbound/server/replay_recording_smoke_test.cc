/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/summary.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a GameHost with two bots and one joiner over LoopbackLink, recorded
// by a server RecordingSession fed the way the dedicated server feeds it (record feed on, then per
// tick: poll, tick, serverTick with the state, the applied input and the feed).
namespace unbound {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_now = 1'700'000'000;
constexpr SnapshotSections k_world_sections =
    SnapshotSections::k_full | SnapshotSections::k_loadouts | SnapshotSections::k_presentation;

struct Outcome {
    std::vector<std::byte> file;
    std::vector<std::byte> expected_last_world;  // the host's state at the last recorded tick
    bool host_had_events = false;
    std::size_t chat_lines_sent = 0;
};

std::vector<std::byte> readFile(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

Outcome runSession(replay::Fidelity fidelity, fs::path const& dir) {
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    (void)host.addBot(makeAgent(-1500.0, 5000.0, 0, suit::SuitType::k_heavy));
    (void)host.addBot(makeAgent(1500.0, 5000.0, 0, suit::SuitType::k_light));

    replay::Settings settings;
    settings.fidelity = fidelity;
    settings.record_on_start = true;
    settings.directory = dir;
    replay::RecordingSession session(replay::Role::k_server, settings);
    host.setRecordFeed(true);
    session.beginMap("flat", k_now);

    Channel& client = link.client();
    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    client.send(encodeHello());

    Outcome out;
    std::int64_t const ticks = (2 * replay::k_keyframe_period_ticks) + replay::k_low_period_ticks;
    std::int64_t const period =
        fidelity == replay::Fidelity::k_high ? 1 : replay::k_low_period_ticks;
    bool chatted = false;
    for (std::int64_t n = 0; n < ticks; ++n) {
        if (agent_id != k_unspawned_agent_id && !chatted && n > 100) {
            stream.send(encodeChat(ChatMessage{ChatScope::k_all, "smoke says hi"}));
            chatted = true;
            ++out.chat_lines_sent;
        }
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++stream_ticks)) {
            client.send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        session.serverTick(host.state(), host.lastAppliedInput(), feed, host.presentation());
        out.host_had_events |= !toNetEvents(host.events()).empty();
        if (n % period == 0)
            out.expected_last_world =
                serializeWorldState(host.state(), k_world_sections, &host.presentation());

        link.advance();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : client.receive()) {
            try {
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) {
                agent_id = id;
            } else if (agent_id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                client.send(encodePlayerInfo(
                    AgentIdentity{.name = "joiner", .body_color = {1, 2, 3, 255}}));
                stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
            }
        }
    }
    EXPECT_NE(agent_id, k_unspawned_agent_id) << "the joiner never spawned";
    std::optional<std::string> const name = session.stop();
    EXPECT_TRUE(name.has_value());
    if (name) out.file = readFile(dir / *name);
    return out;
}

fs::path scratch(char const* leaf) {
    fs::path const dir = fs::path(::testing::TempDir()) / "replay_recording_smoke_test" / leaf;
    fs::remove_all(dir);
    return dir;
}

TEST(ReplayRecordingSmokeTest, AServerSessionRecordsADecodableFileThatRebuildsTheHostWorld) {
    Outcome const low = runSession(replay::Fidelity::k_low, scratch("low"));
    ASSERT_FALSE(low.file.empty());
    replay::Summary const summary = replay::summarize(low.file);
    EXPECT_FALSE(summary.truncated);
    EXPECT_EQ(summary.header.role, replay::Role::k_server);
    EXPECT_EQ(summary.header.fidelity, replay::Fidelity::k_low);
    EXPECT_EQ(summary.header.map_stem, "flat");
    EXPECT_EQ(summary.orphan_deltas, 0u);
    EXPECT_EQ(summary.kinds[static_cast<std::size_t>(replay::RecordKind::k_world_key)].count, 3u);
    auto const has = [&](MessageType type) {
        return summary.messages.contains(static_cast<std::uint8_t>(type));
    };
    EXPECT_EQ(low.chat_lines_sent, 1u);
    EXPECT_TRUE(has(MessageType::k_chat_line));
    EXPECT_TRUE(has(MessageType::k_match_event));
    EXPECT_EQ(has(MessageType::k_game_events), low.host_had_events);

    replay::DecodedReplay const decoded = replay::decodeReplay(low.file);
    replay::ChainDecoder decoder;
    std::optional<std::vector<std::byte>> last_world;
    for (replay::Record const& r : decoded.records) {
        std::optional<std::vector<std::byte>> full = decoder.feed(r);
        if (full && (r.kind == replay::RecordKind::k_world_key ||
                     r.kind == replay::RecordKind::k_world_delta)) {
            last_world = std::move(full);
        }
    }
    ASSERT_TRUE(last_world.has_value());
    EXPECT_EQ(*last_world, low.expected_last_world);

    Outcome const high = runSession(replay::Fidelity::k_high, scratch("high"));
    ASSERT_FALSE(high.file.empty());
    EXPECT_NO_THROW((void)replay::summarize(high.file));
    EXPECT_GT(high.file.size(), low.file.size());

    // The file carries this build's game version, and a file of the previous release is refused
    // by both readers with a message naming both versions.
    ASSERT_GT(low.file.size(), 6u);
    EXPECT_EQ(low.file[4], std::byte{k_game_version.year});
    EXPECT_EQ(low.file[5], std::byte{k_game_version.week});
    EXPECT_EQ(low.file[6], std::byte{static_cast<std::uint8_t>(k_game_version.letter)});
    static_assert(k_game_versions.size() >= 2);
    GameVersion const previous = k_game_versions.end()[-2].version;
    std::vector<std::byte> old = low.file;
    old[4] = std::byte{previous.year};
    old[5] = std::byte{previous.week};
    old[6] = std::byte{static_cast<std::uint8_t>(previous.letter)};
    std::string const expected = "replay: recorded with " + formatGameVersion(previous) +
                                 ", this build is " + formatGameVersion(k_game_version);
    auto const what_of = [&](auto const& read) -> std::string {
        try {
            (void)read(old);
        } catch (std::runtime_error const& error) {
            return error.what();
        }
        return "no throw";
    };
    EXPECT_EQ(what_of([](auto const& b) { return replay::decodeReplay(b); }), expected);
    EXPECT_EQ(what_of([](auto const& b) { return replay::scanReplay(b); }), expected);
}

TEST(ReplayRecordingSmokeTest, ARecordingStartedLateHasAllSevenConvergentTypesInItsFirstKeyframe) {
    fs::path const dir = scratch("late");
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    (void)host.addBot(makeAgent(-1500.0, 5000.0, 0, suit::SuitType::k_heavy));

    replay::Settings settings;
    settings.directory = dir;
    replay::RecordingSession session(replay::Role::k_server, settings);  // not recording yet
    host.setRecordFeed(true);
    session.beginMap("flat", k_now);
    auto const step = [&] {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        session.serverTick(host.state(), host.lastAppliedInput(), feed, host.presentation());
    };
    // Well past one re-broadcast window, ending off the cadence.
    for (std::uint64_t n = 0; n < (3 * k_roster_rebroadcast_ticks) + 37; ++n) step();

    std::string const name = session.start(std::nullopt, k_now + 10);
    step();
    ASSERT_EQ(session.stop(), name);

    replay::DecodedReplay const decoded = replay::decodeReplay(readFile(dir / name));
    ASSERT_FALSE(decoded.records.empty());
    ASSERT_EQ(decoded.records.front().kind, replay::RecordKind::k_world_key);
    std::vector<MessageType> group;
    for (std::size_t i = 1;
         i < decoded.records.size() && decoded.records[i].time == decoded.records.front().time;
         ++i) {
        if (decoded.records[i].kind == replay::RecordKind::k_message) {
            group.push_back(messageType(decoded.records[i].payload));
        }
    }
    for (MessageType type :
         {MessageType::k_roster, MessageType::k_spawn_markers, MessageType::k_stats,
          MessageType::k_session_info, MessageType::k_match_state, MessageType::k_sim_rules,
          MessageType::k_spectators}) {
        EXPECT_NE(std::find(group.begin(), group.end(), type), group.end())
            << "type " << static_cast<int>(type) << " missing from the first keyframe group";
    }
}

}  // namespace
}  // namespace unbound
