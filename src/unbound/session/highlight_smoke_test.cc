/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Highlight smoke: a GameHost with the host's ego feeds a client-role RecordingSession with a live
// buffer (the scaffold of killcam_smoke_test). A highlight of the ego is started over that buffer
// with startHighlight, then nextSpoolState and a SpoolPublisher are stepped by hand with one
// physics tick of wall time per iteration, as a live thread does.
namespace unbound {
namespace {

constexpr std::int64_t k_now = 1'700'000'000;
constexpr std::int64_t k_s = 1'000'000'000;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

struct HighlightMatch {
    LoopbackLink link;
    GameHost host;
    replay::RecordingSession session;
    SpoolPublisher publisher;
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    std::int64_t wall_ns = 0;

    static replay::Settings liveSettings() {
        replay::Settings s;
        s.live_buffer = true;
        return s;
    }

    static WorldState withEgo() {
        WorldState w;
        w.agents = {makeAgent(3000.0, 5000.0, k_ego_agent_id)};
        return w;
    }

    HighlightMatch()
        : host(
              makeFlatMap(), withEgo(), &link.server(),
              [](Loadout const& /*loadout*/, double x, double /*y*/) {
                  return makeAgent(x, 5000.0, 0);
              },
              256, 5),
          session(replay::Role::k_client, liveSettings()) {
        host.setRecordFeed(true);
        session.beginMap("flat", k_now);
    }

    // One live-thread iteration without a spool: the match moves on one tick and is recorded.
    void record() {
        link.advance();
        host.poll();
        host.tick();
        if (wall_ns > 0) session.clientTick();
        for (std::vector<std::byte> const& m : host.takeRecordFeed()) session.clientMessage(m);
        session.clientWorld(host.state());
        wall_ns += k_physics_tick_ns;
    }

    replay::ReplayReader& reader() { return *session.liveReader(); }

    void publish(SpoolState const& spool, bool jumped) {
        publisher.publish(reader(), *spool.clock, jumped, /*live=*/true, /*at_live=*/false, "live",
                          wall_ns, &view, &sounds, &loops);
    }

    [[nodiscard]] bool publishedHas(std::uint64_t id) const {
        auto const& others = *view.current().others;
        return std::any_of(others.begin(), others.end(),
                           [&](PlayerState const& a) { return a.spawn.agent_id == id; });
    }
};

// Plays `seconds` and returns the world tick seen `mark_s` seconds in.
TickPoint play(HighlightMatch& match, std::int64_t seconds, std::int64_t mark_s) {
    TickPoint mark = tickFromNanos(0);
    std::int64_t const ticks = seconds * k_s / k_physics_tick_ns;
    std::int64_t const mark_tick = mark_s * k_s / k_physics_tick_ns;
    for (std::int64_t i = 0; i < ticks; ++i) {
        match.record();
        if (i == mark_tick) mark = match.host.state().tick;
    }
    return mark;
}

NanosecondI64 momentOf(replay::ReplayReader& reader, NanosecondI64 head, TickPoint tick) {
    return recordingTimeOfTick(reader.start(), head, tick,
                               [&](NanosecondI64 t) { return reader.worldAt(t).tick; });
}

// ---- startHighlight ----

TEST(StartHighlightTest, AnEmptyReaderGivesNothing) {
    replay::ReplayReader reader{replay::Header{}};
    EXPECT_FALSE(startHighlight(reader, at(k_s), k_ego_agent_id, tickFromNanos(0)).has_value());
}

TEST(StartHighlightTest, ATickOutsideTheBufferGivesNothing) {
    HighlightMatch match;
    (void)play(match, 2, 1);
    replay::ReplayReader& reader = match.reader();
    NanosecondI64 const head = match.session.liveHead();
    TickPoint const first = reader.worldAt(reader.start()).tick;
    TickPoint const last = reader.worldAt(head).tick;
    EXPECT_FALSE(
        startHighlight(reader, head, k_ego_agent_id, first - NanosecondI64{k_physics_tick_ns * ns})
            .has_value());
    EXPECT_FALSE(
        startHighlight(reader, head, k_ego_agent_id, last + NanosecondI64{k_physics_tick_ns * ns})
            .has_value());
}

TEST(StartHighlightTest, AnAgentWithoutABodyGivesNothing) {
    HighlightMatch match;
    TickPoint const mark = play(match, 2, 1);
    EXPECT_FALSE(
        startHighlight(match.reader(), match.session.liveHead(), 999'999, mark).has_value());
}

TEST(StartHighlightTest, AValidTickIsAKillCamFromTheMomentWithTheHighlightLead) {
    HighlightMatch match;
    TickPoint const mark = play(match, 6, 4);
    replay::ReplayReader& reader = match.reader();
    NanosecondI64 const head = match.session.liveHead();
    NanosecondI64 const m = momentOf(reader, head, mark);
    std::optional<SpoolState> const got = startHighlight(reader, head, k_ego_agent_id, mark);
    ASSERT_TRUE(got.has_value());
    SpoolState const expected = startKillCam(reader.start(), head, m, app::k_highlight_lead_ns, m);
    ASSERT_TRUE(got->clock.has_value());
    ASSERT_TRUE(got->killcam.has_value());
    EXPECT_QUANTITY_EQ(got->clock->position(), expected.clock->position());
    EXPECT_EQ(got->clock->percent(), expected.clock->percent());
    EXPECT_QUANTITY_EQ(got->killcam->end, expected.killcam->end);
    EXPECT_FALSE(got->killcam_ended);
}

// ---- smoke ----

TEST(HighlightSmokeTest, AHighlightReplaysTheLeadThenEndsItselfAndALeaveGoesLive) {
    HighlightMatch match;
    TickPoint const mark = play(match, 6, 4);
    replay::ReplayReader& reader = match.reader();
    NanosecondI64 const head = match.session.liveHead();
    NanosecondI64 const m = momentOf(reader, head, mark);

    std::optional<SpoolState> started = startHighlight(reader, head, k_ego_agent_id, mark);
    ASSERT_TRUE(started.has_value());
    SpoolState spool = *started;
    EXPECT_QUANTITY_EQ(spool.clock->position(), m - app::k_highlight_lead_ns);
    match.publish(spool, /*jumped=*/true);
    EXPECT_TRUE(match.publishedHas(k_ego_agent_id));

    NanosecondI64 const limit =
        m + NanosecondI64{(app::k_killcam_tail_ns + k_physics_tick_ns) * ns};
    NanosecondI64 last = spool.clock->position();
    bool ended = false;
    for (int i = 0; i < 20 * 120 && !ended; ++i) {
        spool = nextSpoolState(std::move(spool), std::nullopt, /*watching=*/true, reader.start(),
                               head, at(k_physics_tick_ns));
        if (spool.killcam_ended) {
            ended = true;
            break;
        }
        ASSERT_TRUE(spool.clock.has_value());
        EXPECT_GE(spool.clock->position(), last);
        EXPECT_LE(spool.clock->position(), limit);
        last = spool.clock->position();
    }
    EXPECT_TRUE(ended);

    std::optional<SpoolState> again = startHighlight(reader, head, k_ego_agent_id, mark);
    ASSERT_TRUE(again.has_value());
    SpoolState const left = leaveKillCam(*again);
    EXPECT_FALSE(left.clock.has_value());
    EXPECT_FALSE(left.killcam.has_value());
    EXPECT_FALSE(left.killcam_ended);
}

}  // namespace
}  // namespace unbound
