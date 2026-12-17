/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/world.hpp"

// Voice recording smoke: a GameHost with the record feed on and one joiner, recorded by a
// server-role RecordingSession the way the dedicated server feeds it. The joiner says one voice
// call; the saved file is played through a SpoolPublisher forward and backward over the call.
namespace unbound {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_now = 1'700'000'000;
constexpr std::int64_t k_s = 1'000'000'000;
constexpr VoiceCall k_call{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

std::vector<std::byte> readFile(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

struct Recorded {
    std::vector<std::byte> file;
    std::uint64_t speaker = k_unspawned_agent_id;
};

// Records a session in which the spawned joiner says k_call once.
Recorded recordACall(fs::path const& dir) {
    LoopbackLink link;
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        makeFlatMap(), std::move(initial), &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    replay::Settings settings;
    settings.fidelity = replay::Fidelity::k_high;
    settings.record_on_start = true;
    settings.directory = dir;
    replay::RecordingSession session(replay::Role::k_server, settings);
    host.setRecordFeed(true);
    session.beginMap("flat", k_now);

    Channel& client = link.client();
    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    Recorded out;
    client.send(encodeHello());
    std::optional<std::int64_t> called_at;
    for (std::int64_t n = 0; n < 600; ++n) {
        if (out.speaker != k_unspawned_agent_id && !called_at && n > 120) {
            stream.send(encodeVoiceCall(k_call));
            called_at = n;
        }
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++stream_ticks)) {
            client.send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        session.serverTick(host.state(), host.lastAppliedInput(), feed, host.presentation());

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
                out.speaker = id;
            } else if (out.speaker == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        }
    }
    EXPECT_TRUE(called_at.has_value()) << "the joiner never spawned";
    std::optional<std::string> const name = session.stop();
    EXPECT_TRUE(name.has_value());
    if (name) out.file = readFile(dir / *name);
    return out;
}

struct Played {
    std::size_t voice_events = 0;
    std::size_t matching_voice_events = 0;
    bool chat_showed_the_call = false;
};

// Publishes `reader` from `from` to `to` at `percent`, one physics tick of wall time per step.
Played play(replay::ReplayReader& reader, NanosecondI64 from, NanosecondI64 to, int percent,
            std::uint64_t speaker) {
    replay::PlaybackClock clock(reader.start(), reader.end());
    clock.jumpTo(from);
    clock.setSpeed(percent);
    SpoolPublisher publisher;
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue scene;
    std::int64_t now_ns = 10 * k_s;
    Played out;
    auto const publish = [&](bool jumped) {
        publisher.publish(reader, clock, jumped, /*live=*/false, /*at_live=*/false, "voice", now_ns,
                          &view, &sounds, &scene);
        for (SoundEvent const& e : sounds.drain()) {
            if (e.kind != SoundKind::k_voice_line) continue;
            ++out.voice_events;
            if (e.voice_line == k_call.line) ++out.matching_voice_events;
        }
        for (ChatLineTag const& line : *view.current().chat) {
            if (line.voice_call == std::optional<VoiceCall>{k_call} && line.from_agent == speaker) {
                out.chat_showed_the_call = true;
            }
        }
    };
    publish(/*jumped=*/true);
    bool const forward = percent > 0;
    for (int i = 0; i < 100'000; ++i) {
        if (forward ? clock.position() >= to : clock.position() <= to) break;
        clock.advance(at(k_physics_tick_ns));
        now_ns += k_physics_tick_ns;
        publish(/*jumped=*/false);
    }
    return out;
}

TEST(VoiceRecordingSmokeTest, ARecordedCallShowsAndPlaysOnceForwardAndNeverBackward) {
    fs::path const dir = fs::path(::testing::TempDir()) / "voice_recording_smoke_test";
    fs::remove_all(dir);
    Recorded const recorded = recordACall(dir);
    ASSERT_FALSE(recorded.file.empty());
    replay::ReplayReader reader(replay::decodeReplay(recorded.file));
    ASSERT_TRUE(reader.hasWorld());

    std::vector<replay::TimedMessage> lines;
    for (replay::TimedMessage const& m :
         reader.oneShotsBetween(reader.start() - at(1), reader.end())) {
        if (messageType(m.datagram) == MessageType::k_voice_line) lines.push_back(m);
    }
    ASSERT_EQ(lines.size(), 1u) << "the file holds the said call once";
    EXPECT_EQ(decodeVoiceLine(lines[0].datagram), (VoiceDelivery{recorded.speaker, k_call}));
    NanosecondI64 const t = lines[0].time;
    NanosecondI64 const before = t - at(k_s / 2);
    NanosecondI64 const after = t + at(k_s / 2);
    ASSERT_GT(before, reader.start()) << "test setup: the call is too early";
    ASSERT_LT(after, reader.end()) << "test setup: the call is too late";

    Played const forward = play(reader, before, after, 100, recorded.speaker);
    EXPECT_TRUE(forward.chat_showed_the_call);
    EXPECT_EQ(forward.voice_events, 1u);
    EXPECT_EQ(forward.matching_voice_events, 1u);

    Played const backward = play(reader, after, before, -100, recorded.speaker);
    EXPECT_EQ(backward.voice_events, 0u);
}

}  // namespace
}  // namespace unbound
