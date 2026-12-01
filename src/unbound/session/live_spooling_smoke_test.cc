/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Live-spooling smoke: a GameHost with two bots feeds a client-role RecordingSession with a
// live buffer (the host world as the presented world); nextSpoolState and a SpoolPublisher are
// stepped by hand with one physics tick of wall time per iteration, as a live thread does.
namespace unbound {
namespace {

constexpr std::int64_t k_now = 1'700'000'000;
constexpr std::int64_t k_s = 1'000'000'000;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

struct LiveMatch {
    LoopbackLink link;
    GameHost host;
    replay::RecordingSession session;
    SpoolState spool;
    SpoolPublisher publisher;
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    std::uint64_t spooled_jumps = 0;
    std::int64_t wall_ns = 0;
    bool published = false;

    static replay::Settings liveSettings() {
        replay::Settings s;
        s.live_buffer = true;
        return s;
    }

    LiveMatch()
        : host(
              makeFlatMap(), WorldState{}, &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5),
          session(replay::Role::k_client, liveSettings()) {
        (void)host.addBot(makeAgent(-1500.0, 5000.0, 0, suit::SuitType::k_heavy));
        (void)host.addBot(makeAgent(1500.0, 5000.0, 0, suit::SuitType::k_light));
        host.setRecordFeed(true);
        session.beginMap("flat", k_now);
    }

    // One live-thread iteration: the match moves on one tick, the buffer records it, the spool
    // state steps with `command`, and a spooled state publishes from the live reader.
    void iterate(std::optional<PlaybackCommand> const& command = std::nullopt) {
        link.advance();
        host.poll();
        host.tick();
        if (wall_ns > 0) session.clientTick();
        for (std::vector<std::byte> const& m : host.takeRecordFeed()) session.clientMessage(m);
        session.clientWorld(host.state());
        wall_ns += k_physics_tick_ns;
        replay::ReplayReader* reader = session.liveReader();
        ASSERT_NE(reader, nullptr);
        spool = nextSpoolState(spool, command, /*watching=*/true, reader->start(),
                               session.liveHead(), at(k_physics_tick_ns));
        published = false;
        if (!spool.clock) return;
        bool const jumped = spool.clock->jumps() != spooled_jumps;
        spooled_jumps = spool.clock->jumps();
        publisher.publish(*reader, *spool.clock, jumped, /*live=*/true, /*at_live=*/false, "live",
                          wall_ns, &view, &sounds, &loops);
        published = true;
    }

    [[nodiscard]] PlaybackView playback() const { return view.current().replay_playback; }
};

std::uint64_t g_request = 0;
PlaybackCommand command(PlaybackCommandKind kind, std::int64_t ns_arg = 0) {
    return PlaybackCommand{++g_request, kind, ns_arg};
}

std::vector<std::int64_t> agentPositions(std::vector<PlayerState> const& agents) {
    std::vector<std::int64_t> out;
    for (PlayerState const& a : agents) {
        out.push_back(static_cast<std::int64_t>(a.spawn.agent_id));
        out.push_back(toMillimeters(a.live.body.position.x));
        out.push_back(toMillimeters(a.live.body.position.y));
        out.push_back(toMillimeters(a.live.body.position.z));
    }
    return out;
}

TEST(LiveSpoolingSmokeTest, PauseRewindAndCatchUpAtDoubleSpeed) {
    LiveMatch match;
    // 15 s of match: more than the 10 s rewind.
    while (match.wall_ns < 15 * k_s) {
        match.iterate();
        ASSERT_FALSE(match.spool.clock.has_value()) << "no command: live";
    }

    // Pause at the head.
    match.iterate(command(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(match.spool.clock.has_value());
    ASSERT_TRUE(match.published);
    PlaybackView p = match.playback();
    EXPECT_TRUE(p.active);
    EXPECT_TRUE(p.live);
    EXPECT_FALSE(p.at_live);
    EXPECT_TRUE(p.paused);
    EXPECT_EQ(p.position_ns, p.end_ns);
    EXPECT_QUANTITY_EQ(match.session.liveHead(), at(p.end_ns));

    // Paused, the head runs on and the position holds.
    std::int64_t const paused_at = p.position_ns;
    for (int i = 0; i < 10; ++i) match.iterate();
    p = match.playback();
    EXPECT_EQ(p.position_ns, paused_at);
    EXPECT_GT(p.end_ns, paused_at);

    // Jump back 10 s: 10 s behind the head of that iteration.
    match.iterate(command(PlaybackCommandKind::k_jump_by, -10 * k_s));
    ASSERT_TRUE(match.spool.clock.has_value());
    p = match.playback();
    std::int64_t const behind = p.end_ns - p.position_ns;
    EXPECT_GE(behind, 10 * k_s);
    EXPECT_LT(behind, 11 * k_s);
    EXPECT_TRUE(p.paused);

    // The published world is the match as it happened: the reader's world at the position.
    WorldState const world = match.session.liveReader()->worldAt(at(p.position_ns));
    ASSERT_TRUE(match.view.current().others);
    EXPECT_EQ(agentPositions(*match.view.current().others), agentPositions(world.agents));
    EXPECT_FALSE(world.agents.empty());

    // Unpause behind the head, then 200 %.
    match.iterate(command(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(match.spool.clock.has_value());
    EXPECT_FALSE(match.playback().paused);
    while (match.spool.clock && match.spool.clock->percent() < 200) {
        match.iterate(command(PlaybackCommandKind::k_faster));
    }
    ASSERT_TRUE(match.spool.clock.has_value());
    EXPECT_EQ(match.playback().percent, 200);

    // Twice as fast as the head: it catches up (10 s behind at +1 s per second) and goes live.
    std::int64_t last_position = match.playback().position_ns;
    std::int64_t const deadline = match.wall_ns + (15 * k_s);
    while (match.spool.clock && match.wall_ns < deadline) {
        match.iterate();
        if (match.published) {
            EXPECT_GE(match.playback().position_ns, last_position);
            last_position = match.playback().position_ns;
        }
    }
    EXPECT_FALSE(match.spool.clock.has_value()) << "reached the head: live";
    // The last spooled frame was close to the head (no visible jump back to live).
    PlaybackView const last = match.playback();
    EXPECT_LE(last.end_ns - last.position_ns, 2 * k_physics_tick_ns);
}

}  // namespace
}  // namespace unbound
