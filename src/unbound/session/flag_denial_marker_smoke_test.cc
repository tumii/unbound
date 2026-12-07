/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/timeline_marker.hpp"
#include "src/unbound/replay/highlights.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/session/timeline_markers.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"

// A replay file holding one recorded k_flag_denial match event, read by findHighlights and turned
// into timeline markers the way the replay viewer does.
namespace unbound::session {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::uint64_t k_grabber = 3;
constexpr std::uint64_t k_denied = 4;

TEST(FlagDenialMarkerSmoke, ARecordedDenialBecomesOneLabelledFlagDenialMarker) {
    constexpr std::int64_t k_event_ns = 5'000 * k_ms;
    std::vector<replay::Record> records;
    for (std::int64_t t = 0; t <= 8'000 * k_ms; t += 100 * k_ms) {
        WorldState w;
        w.tick = tickFromNanos(t);
        w.agents = {makeAgent(0.0, 0.0, k_grabber), makeAgent(5'000.0, 0.0, k_denied)};
        records.push_back(replay::Record{
            replay::RecordKind::k_world_key, NanosecondI64{t * ns},
            serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
        if (t == k_event_ns) {
            MatchEventData e;
            e.kind = MatchEventKind::k_flag_denial;
            e.subject_agent = k_grabber;
            e.other_agent = k_denied;
            e.winner_team = 1;
            e.detail = 0;
            e.value = 137;
            records.push_back(replay::Record{replay::RecordKind::k_message, NanosecondI64{t * ns},
                                             encodeMatchEvent(e)});
        }
    }
    std::vector<std::byte> file = replay::encodeHeader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_high, "flat", 0});
    for (replay::Record const& r : records) {
        std::vector<std::byte> const one = replay::encodeRecord(r);
        file.insert(file.end(), one.begin(), one.end());
    }
    replay::ReplayReader reader(replay::decodeReplay(file));

    std::vector<replay::Highlight> const highlights = replay::findHighlights(reader);
    std::map<std::uint64_t, std::string> const names{{k_grabber, "ada"}, {k_denied, "bo"}};
    std::vector<TimelineMarker> const markers =
        timelineMarkersFor(highlights, names, toNanos(reader.start()));

    ASSERT_EQ(markers.size(), 1U);
    TimelineMarker const& m = markers[0];
    EXPECT_EQ(m.kind, TimelineMarkerKind::k_flag_denial);
    EXPECT_EQ(m.time_ns, k_event_ns);
    EXPECT_LT(m.start_ns, m.time_ns);
    EXPECT_NE(m.label.find("ada"), std::string::npos) << m.label;
    EXPECT_NE(m.label.find("bo"), std::string::npos) << m.label;
    EXPECT_NE(m.label.find("137 ms"), std::string::npos) << m.label;
}

}  // namespace
}  // namespace unbound::session
